# Keypad with its own value band (design)

Date: 2026-12-12. Mockups (not in git): `.claude/mockups/kp.png`, `.claude/mockups/kp.html`.

## Why

On a 480x320 panel the on-screen keyboard (number pad and letters) shares the screen with four things that each look
for their own place and do not know about each other (`src/ui_input.cpp`):

- the keyboard itself (`place_keyboard`: bottom edge, moved to the top edge when it hides the field; `near_field` on
  large screens),
- the echo bar (`kb_echo`: the typed text, shown when the keyboard hides the field either way),
- the range note (`show_note(..., avoid = keyboard)`: above the field, below it when the keyboard is there - #645),
- the badge (`src/badge.cpp`: top-right corner of the top layer; avoids nothing).

Every new case adds branches, and on 480x320 the keyboard takes about half the screen, leaving no room for the rest.
The user also mistakes the number pad's "Close" key for a delete key: the right column is backspace, Clear, Close, OK -
three grey keys that all read as "remove something".

What the operator needs while typing on a small screen is the value of the field they pressed, not the rest of the
screen (user). So the keyboard carries that value itself, and its position stops mattering.

## Goals

- One keyboard object with a **band** on top: the field's name, an input box with the value, a close button (✕).
  Under it one line: the range (number fields), or an error in red.
- The input box starts with the current value, selected (the first key replaces it - as now). No "now -> new" pair
  (user).
- Close moves out of the keys into the band (✕ at its right end). The number pad's freed cell makes OK two rows high.
- Letters keyboard: the same band; its bottom row becomes ◀, space, ▶, OK (plus the accents key when the font has
  them). "ABC"/"abc" becomes a **shift key ⇧** that works as on an iPhone (user):
  - one tap: the next letter only is a capital, then back to small letters; ⇧ shown lit (white);
  - two quick taps: caps lock, ⇧ lit with an underline, until ⇧ is tapped again;
  - tapped while capitals are on: back to small letters.
- The badge is hidden while a keyboard is open and comes back when it closes (my call, proposed to the user and not
  objected to; see "Left to the builder" if it turns out otherwise).

## Non-goals

- No new layouts or new keys beyond the above (no Japanese input, no key-size changes on purpose).
- The date/time rollers (`datetime_view`) and the recipe dialog keep their own UI (the recipe dialog shows its field
  and has its own Cancel: no band there; it gets the new key maps, which are global in LVGL, and the key handler).
- No change to what is written or refused (write pipeline, range check). What changes: a value refused at OK keeps
  the keyboard open (see "Decided").

## Anti-goals

- Two ways of drawing input (one for small, one for large screens). One keyboard, one band, every size.
- Anything that covers the band (the badge, a note).
- A keyboard whose band hides the field's name: the operator must see which value they type.

## Approaches (picked: A)

- **A. Band on every keyboard, every screen size (picked by the user).** Small screens: the keyboard stays at its edge
  (bottom, or wherever the screen JSON puts it); it no longer moves to avoid the field, because the band shows the
  value. Large screens: it still opens next to the field (`near_field`, with its keep-clear areas), band included, so
  the plant drawing stays visible. The echo bar and the range note next to the field are removed.
- B. Band only on small screens, the echo bar and the note kept on large ones. Two behaviours to test and fix
  (#645 would have needed both): rejected.
- C. A full-screen input page on small screens. Hides everything and is another widget beside the keyboard: rejected.

## Decided

- Band layout (number pad, 480x320, see mockup ①②): `name [ value ] ✕`, then `range 0.0 - 100.0`; on a refused value
  the box border turns red and the line under it reads the reason in red (`範囲外です：0.0 〜 100.0`).
- Number pad keys: `1 2 3 ⌫ / 4 5 6 Clear / 7 8 9 OK / +/- 0 . OK` (OK spans rows 3-4).
- **A value refused at OK keeps the keyboard open** (user, 2026-12-12). The typed text stays in the box, the box border
  and the line under it turn red with the reason; the next key clears the red; ✕ closes without writing. Today OK
  hides the keyboard (READY -> `on_keyboard_done`) before the binding refuses (`ui_binding.cpp`, ~259/300/342/378) and
  resets the field: the check has to run before the keyboard closes. Refusals known at OK go to the band: out of range,
  not a number, whole numbers only. A refusal that comes later (the device's write fails) arrives after the keyboard
  closed: it stays a note next to the field, as now.
- The band's box mirrors the field (my call): the keys still type into the screen's field, as now, so selection
  replace, edit marks and ◀▶ keep working; the band draws the field's text, selection and cursor.
- The recipe dialog's keyboard also gets `kb_value_changed` (my call), so ⇧ and the other keys behave the same there.
- ✕ discards what was typed, as Close does now (LV_EVENT_CANCEL path, `on_widget_cancel`); a press outside the
  keyboard still does the same (#385, `test_keypad_outside.cpp`).
- The band's name is the label beside the field in its row (the logic `update_echo` uses now); no name -> no name text,
  the box takes the width.
- The band's text follows the keyboard's theme (`s_kb_light`). Password fields show `*` in the band.
- "Not written: confirm with OK" (shown after the focus leaves a field with unconfirmed text) stays a note next to the
  field: the keyboard is closed by then, nothing to avoid.

## Left to the builder (my calls, can be changed)

- **Size.** The screen JSON `keyboard` (`align`, `w`, `h`, default `bottom_mid`, `100%`, `45%`; system screens set `h`
  so rows are ~43 px at 480x320) keeps meaning the **keys**; the band is added above them (below them when the keyboard
  sits at the top edge). If keys + band do not fit the screen, the keys give up height, never the band. No new project
  keys.
- **Shift timing.** Double tap = second tap within 400 ms. The accent layouts' case key ("äé"/"ÄÉ") gets the same ⇧
  behaviour, so one rule holds for every letter layout. "1#" / "abc" (symbols) stay as they are.
- **⇧ glyph.** The built-in font has no ⇧: draw it in `kb_draw` (an outlined arrow; filled when lit; underline when
  locked) or use `LV_SYMBOL_UP` - whichever looks right at 480x320.
- **Badge.** Hidden (not deleted) while any screen keyboard is open; the badge's own timers keep running.
- **Files.** Most of the change is `src/ui_input.cpp` (band, maps, shift), `src/ui_widget.cpp` (keyboard creation),
  `src/badge.cpp` (hide/show hook), `src/ui_internal.hpp` / `Screen` (drop `kb_echo`). Tests next to
  `tests/test_keypad_outside.cpp`; screenshots with the test fixture (320x240) and `--render` for showcase35.
- **Docs.** README (both, line-parallel), the manual, the skill if it says anything about the keyboard's look, one
  `changelog.d/` piece. The designer's canvas draws the keyboard widget (`canvas_widgets.js`): draw the band there too
  so the screen shows the real height.
