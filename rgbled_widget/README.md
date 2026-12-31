# LED status widget

Taken from https://github.com/hitsmaxft/zmk-rgbled-widget (MIT, see LICENSE),
commit a2b29334b859 of 2026-08-19, which is based on
https://github.com/caksoylar/zmk-rgbled-widget. Kept here as a copy because the
Cornix setup needs a few changes to `src/widget.c`; they are in the commit after
the one that added this folder. `Kconfig`, `widget.h` and the behavior are as
they were.

Changes to `src/widget.c`, marked "Cornix" where they add something:

- A key press no longer keeps a light on. Upstream renews the timer at every
  press, so the LEDs stay lit for as long as you type.
- Typing again after 30 seconds of idle shows nothing unless the connection has
  changed since it was last shown. Upstream lights both LEDs every time.
- While idle, a new connection and a cable plugged in or out still show. A lost
  connection waits for the next key press.
- Searching breathes slowly (2 s) and a lost connection blinks at 1 s.
- Charging breathes in the colour of the level, once when the cable goes in,
  instead of green for as long as it is plugged in.
- The USB colour is really shown (upstream sends black).
- The first battery light waits for a reading.
