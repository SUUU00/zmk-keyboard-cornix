/*
 * SPDX-License-Identifier: MIT
 *
 * &win_cmd: Mac-style shortcuts on a Windows host.
 * On the Win layer the Mac Cmd key sends Ctrl, so "Cmd held" == Ctrl held.
 *
 *   WC_TAB   : Cmd+Tab        -> Alt+Tab (Alt stays held until Cmd is released,
 *                                so repeated Tab cycles like on the Mac)
 *   WC_BSPC  : Cmd+Backspace  -> Shift+Home, Backspace (delete to line start)
 *              Opt+Backspace  -> Ctrl+Backspace (delete word)
 *   WC_SPACE : Cmd+Space      -> Win key (Start / search, like Spotlight)
 *   WC_V     : Cmd+Shift+V    -> Win+V (clipboard history, like Paco on the Mac)
 *              Opt+Cmd+Shift+V -> Ctrl+Shift+V (paste without formatting)
 *              Any other combination sends V with the held modifiers unchanged.
 *   Without those modifiers each key sends Tab / Backspace / Space / V.
 */

#define DT_DRV_COMPAT cornix_behavior_win_cmd

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zephyr/logging/log.h>

#include <zmk/behavior.h>
#include <zmk/hid.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>
#include <dt-bindings/cornix/win_cmd.h>

LOG_MODULE_REGISTER(cornix_win_cmd, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define CTRL_MODS (MOD_LCTL | MOD_RCTL)
#define ALT_MODS (MOD_LALT | MOD_RALT)
#define SHIFT_MODS (MOD_LSFT | MOD_RSFT)
#define GUI_MODS (MOD_LGUI | MOD_RGUI)
#define PARAM_COUNT 4

static bool alt_tab_active;
static uint32_t pressed_code[PARAM_COUNT];
static bool masked[PARAM_COUNT];

static void send(uint32_t code, bool pressed, int64_t ts) {
    raise_zmk_keycode_state_changed_from_encoded(code, pressed, ts);
}

static int on_pressed(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    uint32_t p = binding->param1;
    if (p >= PARAM_COUNT) {
        return -EINVAL;
    }

    zmk_mod_flags_t mods = zmk_hid_get_explicit_mods();
    bool cmd = mods & CTRL_MODS;
    bool opt = mods & ALT_MODS;
    uint32_t code;

    masked[p] = false;

    switch (p) {
    case WC_TAB:
        code = TAB;
        if (cmd) {
            zmk_hid_masked_modifiers_set(CTRL_MODS);
            if (!alt_tab_active) {
                send(LALT, true, event.timestamp);
                alt_tab_active = true;
            }
        }
        break;
    case WC_BSPC:
        code = BSPC;
        if (cmd) {
            zmk_hid_masked_modifiers_set(CTRL_MODS);
            masked[p] = true;
            send(LS(HOME), true, event.timestamp);
            send(LS(HOME), false, event.timestamp);
        } else if (opt) {
            zmk_hid_masked_modifiers_set(ALT_MODS);
            masked[p] = true;
            code = LC(BSPC);
        }
        break;
    case WC_V:
        code = V;
        if (cmd && (mods & SHIFT_MODS) && !(mods & GUI_MODS) && !alt_tab_active) {
            masked[p] = true;
            if (opt) {
                /* Ctrl and Shift are already held, so only Alt has to go. */
                zmk_hid_masked_modifiers_set(ALT_MODS);
            } else {
                zmk_hid_masked_modifiers_set(CTRL_MODS | SHIFT_MODS);
                code = LG(V);
            }
        }
        break;
    default: /* WC_SPACE */
        code = SPACE;
        if (cmd) {
            zmk_hid_masked_modifiers_set(CTRL_MODS);
            masked[p] = true;
            code = LGUI;
        }
        break;
    }

    pressed_code[p] = code;
    send(code, true, event.timestamp);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_released(struct zmk_behavior_binding *binding, struct zmk_behavior_binding_event event) {
    uint32_t p = binding->param1;
    if (p >= PARAM_COUNT || pressed_code[p] == 0) {
        return ZMK_BEHAVIOR_OPAQUE;
    }

    send(pressed_code[p], false, event.timestamp);
    pressed_code[p] = 0;

    if (masked[p]) {
        masked[p] = false;
        if (!alt_tab_active) {
            zmk_hid_masked_modifiers_clear();
        }
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api win_cmd_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
};

/* Releasing Cmd (Ctrl) ends the Alt+Tab switcher. */
static int win_cmd_listener(const zmk_event_t *eh) {
    const struct zmk_keycode_state_changed *ev = as_zmk_keycode_state_changed(eh);

    if (ev == NULL || ev->state || !alt_tab_active || ev->usage_page != HID_USAGE_KEY) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (ev->keycode == HID_USAGE_KEY_KEYBOARD_LEFTCONTROL ||
        ev->keycode == HID_USAGE_KEY_KEYBOARD_RIGHTCONTROL) {
        alt_tab_active = false;
        send(LALT, false, ev->timestamp);
        zmk_hid_masked_modifiers_clear();
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(cornix_win_cmd, win_cmd_listener);
ZMK_SUBSCRIPTION(cornix_win_cmd, zmk_keycode_state_changed);

#define WC_INST(n)                                                                                 \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &win_cmd_api);

DT_INST_FOREACH_STATUS_OKAY(WC_INST)

#endif
