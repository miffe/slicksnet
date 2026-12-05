# Package `ui` – notes (modules help, ui, lang)

All three files compile cleanly with `./cc.sh help.c ui.c lang.c` (now with `-j`; every byte that
must be signed is also declared `signed char`, so they are correct with or without `-j`).

## Status

| Function | Status | Notes |
|---|---|---|
| help_init 2afd:0006 | done | file name kept in static `g_help_filename[96]` (was far segment 3102:0000) |
| help_copy_link_name 2afd:002c | done | stops at '>', chars < 0x0E **or >= 0x80** (signed compare), max `maxlen` chars |
| help_decode_markup 2afd:0063 | done | quirk kept: `<<>` also becomes a page break |
| help_skip_tag 2afd:010f | done | |
| help_parse_number 2afd:0134 | done | |
| help_draw_text_segment 2afd:0186 | done | |
| help_draw_line 2afd:024f | done | CS jump table 2afd:0680 (keys `/ a c d h i n o p w`, targets 036c..05c5) ported as a `switch` |
| help_load_page 2afd:06a8 | done | |
| help_render_page 2afd:079d | done | |
| help_index_putc / help_index_add_entry / help_build_index / help_find_topic / help_show | done | |
| text_input_dialog 2a62:0005 | done | |
| draw_menu_items 2ec3:0009 | done | |
| list_select_dialog 2ec3:0142 | done (from asm) | key jump table CS:2ec3:0b09 (14 scancodes) ported as a `switch` |
| message_popup 3000:0002 | done | |
| show_busy_icon 30af:0000 | done | |
| text_input_line 30bc:000a | done (from asm) | INT 16h AH=1 → `_bios_keybrd(_KEYBRD_READY)`, INT 21h AH=7 → `intdos` helper `dos_getch` |
| load_language_file 309b:000d | done | |

Help markup tags (after `<`), as found in HELP.TXT and the jump table:
`/c` end centre, `/a` end link, `a`/`ai` link (`ai` = not followable), `color n r g b` (n<4),
`center`, `dist n` (line spacing), `distx n` (font extra spacing, low byte only), `hr n`,
`next name`, `prev name`, `option link n`, `option country code prefix` (compared with `g_22be`),
`window x1 y1 x2 y2`; unknown tags (e.g. `<-...>` comments) are skipped.

## Signature changes (callers in other modules)

- `help_init(const char *helpfile, void *font)` – font still `void *` (stored as `FontHeader *`).
- `help_show(const char *topic)`; `help_load_page`/`help_build_index` now return `void` (the
  original returned fclose garbage, never used; only called inside help.c).
- `help_find_topic`: `const char *name`; returns 0 found / 1 not found.
- `text_input_dialog(int x, int y, const char *prompt, char *buffer, signed char maxlen, FontHeader *font, uint flags)`
- `draw_menu_items(char *items, int x, int y, FontHeader *font, signed char selected, byte sel_color)`
- `list_select_dialog(int x1, int y1, int x2, int y2, char *menu, char *list, signed char stride, int count, int sel, FontHeader *font, int flags)`
  – the 7th parameter (was named `visible`) is really the **byte stride between list strings**
  (entry i is at `list + i*stride`). Return = selected index (or -1 on cancel / out of memory)
  plus `menu_item << 12`. A negative `sel` preselects menu item `-1-sel`. `menu` is modified
  temporarily (commas replaced by NUL while drawing), so it must be writable.
- `message_popup(const char *text, int cx, int cy, FontHeader *font, byte flags)`
- `text_input_line(... signed char maxlen, FontHeader *font, uint flags)` returns `int`
  (1 = out of memory, 0 = ok) instead of `void`.
- `load_language_file(const char *filename, char **strings, int max)`.
- New flag constants in ui.h: `TI_*` (text input), `LS_*` (list select), `MP_*` (popup).

## Globals

- `g_22a1` (DS:22a1, owned by help per globals.tsv) is the **keyboard ISR mode** read by the INT 9
  handler in kbd (<0: keys go to BIOS, used by help_show with 0xFF; text_input_line sets 1).
  Declared `signed char` in help.h. Would better live in kbd.c – feel free to move it.
- `g_2050` is now `signed char` (tint percent, init 0x42) – hud uses it.
- `g_cur_palette` stays `uchar *` (definition in ui.c, no initializer).
- All other help globals (`g_208e..g_2098`, `g_6cf2..g_6dc9`, `g_help_*`) and `g_2334/g_2335`
  are private: now `static` in help.c / ui.c with descriptive names and removed from the
  headers. Private buffers without a globals.tsv entry: DS:209a topic prefix, DS:20a0..20af
  default colours, DS:69f2 palette copy (768), DS:6f8c busy-icon background (64 bytes).

## Faithfulness notes / original bugs kept

- help_show: the original copied 5 bytes of each default colour table but computed 6 colours;
  the 6th (unused) came from uninitialised stack – now a defined 0.
- help_show: plain key `'K'` (not extended Left) selects the previous link – kept. The
  "Esc while history empty" branch inside the Backspace handler is dead code – kept.
  Links whose target starts with `$` (`$s`, `$p`) do nothing.
- help_show: on a page with zero links the redraw loop would spin forever (sel >= link_count
  re-triggers a redraw that skips getch); never happens with the shipped HELP.TXT because the
  header has links. Kept.
- help_render_page: a line of exactly 200 chars was left unterminated in the original; now
  terminated at 200. In help_draw_line the `<color>` locals are zero-initialised (original:
  uninitialised if numbers are missing).
- help_find_topic: if the match is in the last topic, both passes run and it returns 1 although
  the outputs were set (index always ends with a topic entry, so harmless) – kept.
- list_select_dialog: an item starting with '-' sets the menu selection to the item *count*,
  which is then reset to 0 – kept. The BIOS tick "last value" starts at 0 (uninitialised in
  the original).
- text_input_dialog never frees its background buffer (leak) – kept.
- load_language_file: `;;x` keeps the first ';' and cuts at the second – kept.

## Requests

- kbd: `g_22a1` semantics as above (kbd.c already uses it).
- Callers (savegame_file_dialog, tracklist_menu, load_saved_game, title_show_help,
  load_language, sprite_load, music_load_play) should pass `FontHeader *` fonts and use the
  corrected list_select_dialog parameter meaning (stride).
