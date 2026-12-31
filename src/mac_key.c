/*
 * SPDX-License-Identifier: MIT
 *
 * &mac KEY: Windows-style shortcuts on a Mac host.
 *
 * The left column follows the caps, so on the Mac layer
 *   the Ctrl cap (bottom left) sends Cmd (GUI),
 *   the Win cap (one above) sends Ctrl   (CTL),
 *   the Alt cap sends Option             (ALT).
 * Ctrl+letter on the caps is therefore the normal Cmd shortcut of the Mac. The
 * rules below cover what differs and send the Mac shortcut for what the same
 * caps do on Windows. Anything not listed is sent unchanged.
 *
 * &mac LCTRL is the Win key itself: Ctrl while held, Cmd+Space (Spotlight) when
 * tapped alone, as the Win key opens search on Windows.
 */

#define DT_DRV_COMPAT cornix_behavior_mac_key

#include <zephyr/device.h>
#include <zephyr/sys/util.h>
#include <drivers/behavior.h>
#include <zephyr/logging/log.h>

#include <zmk/behavior.h>
#include <zmk/hid.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>

LOG_MODULE_REGISTER(cornix_mac_key, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define M_CTL MOD_LCTL
#define M_SFT MOD_LSFT
#define M_ALT MOD_LALT
#define M_GUI MOD_LGUI
#define BOTH_SIDES(m) ((m) | ((m) << 4))

#define WIN_KEY_TAP_MS 200
#define MAX_HELD 8
#define NOTHING 0 /* swallow the key */

/* Shortcuts that keep a modifier down until the held key is let go. */
enum hold {
    HOLD_NONE,
    HOLD_APPS, /* Alt+Tab  -> Cmd stays down until Alt is released */
    HOLD_TABS, /* Ctrl+Tab -> Ctrl stays down until the Ctrl cap (Cmd) is released */
    HOLD_CLIP, /* Win+V    -> Cmd+Shift stay down until the Win cap (Ctrl) is released */
};

struct rule {
    uint32_t key;
    zmk_mod_flags_t mods; /* held modifiers, left/right alike, nothing else held */
    bool shift_ok;        /* also applies with Shift, which is passed on */
    zmk_mod_flags_t hide; /* held modifiers the Mac must not see */
    uint32_t send;
    enum hold hold;
};

static const struct rule rules[] = {
    /* Switching */
    {TAB, M_ALT, true, M_ALT, TAB, HOLD_APPS},
    {TAB, M_GUI, true, M_GUI, TAB, HOLD_TABS},
    {TAB, M_CTL, false, 0, LC(UP)}, /* Mission Control */
    /* Ctrl+arrow: by word / paragraph */
    {LEFT, M_GUI, true, M_GUI, LA(LEFT)},
    {RIGHT, M_GUI, true, M_GUI, LA(RIGHT)},
    {UP, M_GUI, true, M_GUI, LA(UP)},
    {DOWN, M_GUI, true, M_GUI, LA(DOWN)},
    /* Ctrl+Home / Ctrl+End (the Home / End keys send Cmd+Left / Cmd+Right) */
    {LG(LEFT), M_GUI, true, 0, LG(UP)},
    {LG(RIGHT), M_GUI, true, 0, LG(DOWN)},
    /* Alt+arrow: back / forward */
    {LEFT, M_ALT, false, M_ALT, LG(LBKT)},
    {RIGHT, M_ALT, false, M_ALT, LG(RBKT)},
    /* Win+arrow: Magnet */
    {UP, M_CTL, false, 0, LC(LA(RET))},
    {DOWN, M_CTL, false, 0, LC(LA(BSPC))},
    {LEFT, M_CTL, false, 0, LC(LA(LEFT))},
    {RIGHT, M_CTL, false, 0, LC(LA(RIGHT))},
    /* Alt+F4 / Ctrl+F4 */
    {F4, M_ALT, false, M_ALT, LG(Q)},
    {F4, M_GUI, false, 0, LG(W)},
    /* Editing */
    {BSPC, M_GUI, false, M_GUI, LA(BSPC)},
    {DEL, M_GUI, false, M_GUI, LA(DEL)},
    /* Shift+Backspace: Delete, without the Shift */
    {BSPC, M_SFT, false, M_SFT, DEL},
    {BSPC, M_GUI | M_SFT, false, M_GUI | M_SFT, LA(DEL)},
    {BSPC, M_ALT | M_SFT, false, M_SFT, DEL},
    {BSPC, M_CTL | M_SFT, false, M_SFT, DEL},
    {Y, M_GUI, false, 0, LG(LS(Z))},
    {V, M_GUI | M_SFT, false, 0, LA(LG(LS(V)))}, /* paste without formatting */
    {V, M_CTL, false, M_CTL, V, HOLD_CLIP},      /* clipboard history (Paco) */
    /* Win+... */
    {S, M_CTL | M_SFT, false, M_CTL, LG(LS(N4))}, /* area screenshot */
    {L, M_CTL, false, 0, LC(LG(Q))},          /* lock */
    {BSPC, M_CTL, false, M_CTL, LG(BSPC)},    /* Cmd+Backspace: Finder moves to the Bin */
    {DOT, M_CTL, false, 0, LC(LG(SPACE))},    /* emoji */
    /* Ctrl+H (replace) and Ctrl+M would hide or minimize the window on a Mac */
    {H, M_GUI, false, 0, NOTHING},
    {M, M_GUI, false, 0, NOTHING},
};

static const struct {
    zmk_mod_flags_t hide;
    uint8_t release_usage; /* left-hand usage of the key that ends it */
    uint32_t down[2];
} holds[] = {
    [HOLD_APPS] = {M_ALT, HID_USAGE_KEY_KEYBOARD_LEFTALT, {LGUI}},
    [HOLD_TABS] = {M_GUI, HID_USAGE_KEY_KEYBOARD_LEFT_GUI, {LCTRL}},
    [HOLD_CLIP] = {M_CTL, HID_USAGE_KEY_KEYBOARD_LEFTCONTROL, {LGUI, LSHFT}},
};

static struct {
    bool used;
    uint32_t position;
    uint32_t code;
    zmk_mod_flags_t hide;
} held[MAX_HELD];

static enum hold hold;
static zmk_mod_flags_t hidden;
static bool sending;

static bool win_down;
static bool win_alone;
static uint32_t win_position;
static int64_t win_since;

static void send(uint32_t code, bool pressed, int64_t ts) {
    if (code == NOTHING) {
        return;
    }
    bool before = sending;
    sending = true;
    raise_zmk_keycode_state_changed_from_encoded(code, pressed, ts);
    sending = before;
}

static void update_hidden(void) {
    zmk_mod_flags_t want = hold != HOLD_NONE ? holds[hold].hide : 0;
    for (int i = 0; i < MAX_HELD; i++) {
        if (held[i].used) {
            want |= held[i].hide;
        }
    }
    if (want != hidden) {
        hidden = want;
        zmk_hid_masked_modifiers_set(BOTH_SIDES(want));
    }
}

/* A new key must see the real modifiers, even if a converted key is still down. */
static void forget_hidden_of_held_keys(void) {
    for (int i = 0; i < MAX_HELD; i++) {
        held[i].hide = 0;
    }
    update_hidden();
}

static void hold_start(enum hold h, int64_t ts) {
    hold = h;
    update_hidden();
    for (int i = 0; i < ARRAY_SIZE(holds[h].down); i++) {
        if (holds[h].down[i]) {
            send(holds[h].down[i], true, ts);
        }
    }
}

static void hold_end(int64_t ts) {
    enum hold h = hold;
    for (int i = 0; i < ARRAY_SIZE(holds[h].down); i++) {
        if (holds[h].down[i]) {
            send(holds[h].down[i], false, ts);
        }
    }
    hold = HOLD_NONE;
    update_hidden();
}

static bool hold_goes_on(uint32_t key) {
    switch (hold) {
    case HOLD_APPS:
        return true;
    case HOLD_TABS:
        return key == TAB;
    case HOLD_CLIP:
        return key == V || key == LEFT || key == RIGHT || key == UP || key == DOWN;
    default:
        return false;
    }
}

static const struct rule *find_rule(uint32_t key) {
    zmk_mod_flags_t mods = zmk_hid_get_explicit_mods();
    mods = (mods | (mods >> 4)) & 0x0F;

    for (int i = 0; i < ARRAY_SIZE(rules); i++) {
        zmk_mod_flags_t m = rules[i].shift_ok ? (mods & ~M_SFT) : mods;
        if (rules[i].key == key && rules[i].mods == m) {
            return &rules[i];
        }
    }
    return NULL;
}

static int win_pressed(struct zmk_behavior_binding_event event) {
    win_down = true;
    win_alone = zmk_hid_get_explicit_mods() == 0;
    win_position = event.position;
    win_since = event.timestamp;
    raise_zmk_keycode_state_changed_from_encoded(LCTRL, true, event.timestamp);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int win_released(struct zmk_behavior_binding_event event) {
    bool tap = win_down && win_alone && event.timestamp - win_since < WIN_KEY_TAP_MS;
    win_down = false;
    raise_zmk_keycode_state_changed_from_encoded(LCTRL, false, event.timestamp);
    if (tap) {
        send(LG(SPACE), true, event.timestamp);
        send(LG(SPACE), false, event.timestamp);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_pressed(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    uint32_t key = binding->param1;

    if (key == LCTRL) {
        return win_pressed(event);
    }
    win_alone = false;

    if (hold != HOLD_NONE && !hold_goes_on(key)) {
        hold_end(event.timestamp);
    }
    forget_hidden_of_held_keys();

    const struct rule *rule = hold == HOLD_NONE ? find_rule(key) : NULL;
    uint32_t code = rule ? rule->send : key;

    for (int i = 0; i < MAX_HELD; i++) {
        if (!held[i].used) {
            held[i].used = true;
            held[i].position = event.position;
            held[i].code = code;
            held[i].hide = rule && rule->hold == HOLD_NONE ? rule->hide : 0;
            break;
        }
    }

    if (rule && rule->hold != HOLD_NONE) {
        hold_start(rule->hold, event.timestamp);
    } else {
        update_hidden();
    }

    send(code, true, event.timestamp);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_released(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    if (binding->param1 == LCTRL) {
        return win_released(event);
    }

    for (int i = 0; i < MAX_HELD; i++) {
        if (held[i].used && held[i].position == event.position) {
            send(held[i].code, false, event.timestamp);
            held[i].used = false;
            held[i].hide = 0;
            update_hidden();
            break;
        }
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api mac_key_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
};

/* Runs before the key reaches the report, for every key that is not sent from here. */
static int keycode_listener(const struct zmk_keycode_state_changed *ev) {
    if (sending) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    bool is_key = ev->usage_page == HID_USAGE_KEY;
    bool is_modifier = is_key && ev->keycode >= HID_USAGE_KEY_KEYBOARD_LEFTCONTROL &&
                       ev->keycode <= HID_USAGE_KEY_KEYBOARD_RIGHT_GUI;

    if (ev->state && !is_modifier) {
        win_alone = false;
        if (is_key) {
            if (hold == HOLD_TABS || hold == HOLD_CLIP) {
                hold_end(ev->timestamp);
            }
            forget_hidden_of_held_keys();
        }
    } else if (!ev->state && is_modifier && hold != HOLD_NONE &&
               (ev->keycode == holds[hold].release_usage ||
                ev->keycode == holds[hold].release_usage + 4)) {
        hold_end(ev->timestamp);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

static int mac_key_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *pos = as_zmk_position_state_changed(eh);
    if (pos != NULL) {
        if (win_down && pos->position != win_position) {
            win_alone = false;
        }
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);
    return ev != NULL ? keycode_listener(ev) : ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(cornix_mac_key, mac_key_listener);
ZMK_SUBSCRIPTION(cornix_mac_key, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(cornix_mac_key, zmk_position_state_changed);

#define MAC_KEY_INST(n)                                                                            \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &mac_key_api);

DT_INST_FOREACH_STATUS_OKAY(MAC_KEY_INST)

#endif
