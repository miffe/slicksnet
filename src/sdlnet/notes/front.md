# front / ui / gameA / gameB (SDL port notes)

Modules: main config help ui profiles race mainmenu controls tracklist ai hud image lang loadgfx savegame
sprite spriteio top10 track tuning weapons. All compile with zero warnings on host/djgpp/mingw
(`./check.sh ...`). Behaviour identical to src/djgpp apart from the items below.

## Changes beyond mechanical
- main.c: `main` renamed `game_main(int, char **)` (main.h). plat_main.c owns the real `main`.
- ui.c: `<bios.h>`/`_bios_keybrd(_KEYBRD_READY)` -> `plat_bios_kbhit()` (polls). `intdos` AH=07h
  (`dos_getch`) -> `getch()` (plat_getch: ASCII, or 0 then scancode; same semantics).
- mainmenu.c: `<unistd.h>`/`sleep(100)` -> `plat_delay(100 * 1000)` (Borland sleep takes seconds).
- track.c draw_track_preview: `plat_poll()` per object so the "key pressed: stop drawing" check can fire.
- Comments mentioning DJGPP/DPMI updated where they described removed code (config.c, main.c); the
  NULL-page notes in race.c/spriteio.c are kept (still valid reasoning for the NULL guards).
- 64-bit audit: nothing needed. Sprite table, g_sprite_images, g_special_object_images are pointer
  arrays indexed by element; pixel sprites already use uintptr_t; no fread/fwrite of structs with
  pointers; no pointer<->int casts; `sizeof(i32)` used in help.c history; printf args are int/uint-sized
  (no %ld of i32).

## plat_idle() insertions (every wait on interrupt-updated state)
kbd_get_key() only polls when no key is held / repeating, so every menu loop got `plat_idle()` before it:
- ui.c: list_select_dialog (before kbd_get_key)
- config.c: both options menus (2 loops, before kbd_get_key)
- profiles.c: colour editor, profile list, profile menu (3 loops)
- mainmenu.c: main_menu loop; wait_key_or_joystick (release wait, final wait)
- hud.c: 2 menus; tracklist.c: track list main loop and the preview "noise" loop (`while (!kbd_get_key(7))`)
- tuning.c: shop loop; race.c: wait_frame (`g_timer_ticks == s_last_ticks`), F12 pause (3 scancode loops),
  the two race menus (pause/quit menu and results menu).
Loops already polling: ui.c text_input_line (BIOS_TICKS + plat_bios_kbhit), help.c (getch/kbhit),
config.c language choice (getch), main.c (getch).

## Requests for other modules (not mine)
- kbd.c `kbd_wait_key`: three spin loops (`while (g_last_scancode < KEY_NONE) ;`,
  `while (g_last_scancode > 0x7f) { ... *g_bios_ticks ... }`) need `plat_idle()`. It is called from
  main.c, race.c, savegame.c, ui.c, config.c, profiles.c: they WILL hang without it.
- timer.c `delay_ms`: `while ((i32)*g_bios_ticks < (i32)end)` needs `plat_idle()` (g_bios_ticks reads
  don't poll). Same for any other loop on `*g_bios_ticks`.
