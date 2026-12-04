# Package "system" – port notes

Modules: `kbd.c`, `joymouse.c`, `timer.c`, `syslib.c`, `mathutil.c`, `resfile.c` (+ their headers).
All compile with `./cc.sh` with zero errors and zero warnings (`-j`, signed `char`, taken into account).

## Status per function

| Addr | Function | Status |
|---|---|---|
| 265a:0006 | res_fopen | done (from asm; all `+`/`=`/`/`/empty-name paths, globals as in the original) |
| 265a:0460 | res_init_archive | done |
| 26a3:000d | long_abs | done |
| 26a3:0035 | isqrt_long | done (linear search, 32-bit wrapping product) |
| 26a3:0073 | atan2_dist | done (from asm; all 12 branches, constants checked) |
| 26a3:05d6 | angle_diff_to | done |
| 2a55:0003 | direction16_from_vector | done |
| 2963:0008 | critical_error_handler (static) | done – **not in modules.tsv**, the harderr callback |
| 2963:0042 | install_critical_error_handler | done (`_harderr`) |
| 29c0:000a | char_toupper_intl | done |
| 29c4:0008 | exe_get_image_size | done |
| 2a80:000f | bios_ticks_elapsed | done – **not in modules.tsv**, never called in the original (uses DS:2068, now static) |
| 2a80:0057 | timer_isr (static) | done, from raw disassembly |
| 2a80:00bd | delay_ms | done |
| 2a80:00fa | timer_restore (static) | done – **not in modules.tsv**, `#pragma exit` routine (see below) |
| 2a80:0103 | timer_set_rate | done |
| 2d02:0002 | far_realloc_ptr | done |
| 2d08:0008 | build_file_list | done |
| 2d08:013d | file_list_entry | done |
| 2e14:000c | kbd_get_key | done, from asm (key auto-repeat) |
| 2e14:0086 | kbd_wait_key | done |
| 2e14:0103 | kbd_isr (static) | done, from raw disassembly |
| 2e14:01e3 | kbd_remove_handler (static) | done – **not in modules.tsv**, `#pragma exit` routine |
| 2e14:0215 | kbd_install_handler | done |
| 2e39:0004 | joystick_read | done |
| 2e39:0244 | mouse_detect | done |
| 2e5d:000e | mouse_get_state | done – **not in modules.tsv**, never called |
| 2e5d:0049 | mouse_int33 | done (inline asm), never called |
| 2e5d:0053 | mouse_set_cursor | done, never called (whole mouse code is dead in the original) |
| 3060:000e | fatal_error | done |
| 3094:000c | gfx_reset_mode | done |

## Borland `#pragma exit` routines → atexit()
The original's exit table (DS:27c0..2805, 6-byte entries {type, priority, far fn}) contains
`#pragma exit` routines: 2793:1293 (sound, prio 100), **2a80:00fa timer_restore (80)**,
**2e14:01e3 kbd_remove_handler (100)**, 2e9f:0003 (65), 2f8e:0004 (xms image store, 100), plus
`#pragma startup` 2f7c:0006 etc. Watcom has no `#pragma exit`, so I register my two with `atexit()`:
- `timer_restore` (= `timer_set_rate(0)`) on the first `timer_set_rate()` call,
- `kbd_remove_handler` (restore INT 9, `0040:0017 &= 0xB0`) in `kbd_install_handler()`.
The exit order differs slightly (LIFO of registrations vs. Borland priority order) and an exit before
installation skips these (harmless). atexit needs `__watcall` functions under `-ecc`. The owners of the
sound/xms/2e9f/2f7c entries should do the same. Suggest moving a common mechanism into bcompat later.

## Signature / global changes (affect other modules)
- `res_fopen(const char *)`, `res_init_archive(const char *)`, `exe_get_image_size(const char *)`,
  `build_file_list(const char *pattern, ...)`, `fatal_error(const char *)`: only `const` added.
- `kbd_get_key(uchar repeat_ticks)` (was `int mode`): the parameter is the repeat delay in BIOS ticks;
  only its low byte was used. Callers passing an int are unaffected.
- `timer_set_rate(int rate)`: parameter renamed – it is a **percentage of 18.2 Hz**, not Hz
  (divisor = 65536*100/rate; 100 = normal BIOS rate). `g_timer_hz` keeps its name but holds that rate.
- `gfx_reset_mode(int mode, int width)`: 2nd parameter renamed (it is XLIB's x_set_mode width).
- `mouse_int33(int func)` (was `void`): the original takes AX from the stack argument.
- New: `bios_ticks_elapsed(int)`, `mouse_get_state(...)` (both unused).
- Globals: `g_old_int9`, `g_old_int8` are now `isr_t`. `g_2244`/`g_2246` → `ulong g_kbd_repeat_ticks`
  (DS:2244), `g_2248` → `g_kbd_repeating`. `g_last_scancode` is `volatile int`, `g_bios_ticks` is
  `volatile ulong __far *`, `g_timer_ticks`/`g_timer_ticks2` are `volatile ulong` (changed by ISRs).
- Private statics (no globals.tsv entry): DS:2242 scancode counter, DS:2249 previous raw scancode,
  3107:0000 16-byte key-down bit table (only ever written by kbd, a separate far segment in the
  original), DS:2068 mark for bios_ticks_elapsed. `g_res_dir_count` initial value is **-1**.

## Requests for other modules
- **main**: `g_223e`/`g_2240` (DS:223e) are one far function pointer, the keyboard hook called by the
  INT 9 handler (main sets it to `keyboard_to_controls` 1413:0ef8). I call it via
  `MK_FP(g_2240, g_223e)`; nicer would be `void (__far *g_kbd_hook)(void)` owned by kbd or main.
  `keyboard_to_controls` (and anything it calls) runs inside the ISR on the interrupted stack:
  compile it with `#pragma off (check_stack)`.
- **help**: `g_22a1` (DS:22a1) is tested as a signed byte by the INT 9 handler
  (<0: BIOS only; 0: game only; >0: game, then chain to the BIOS). Declaring it `char` would be clearer.

## Faithfulness notes / deviations
- Critical-error handler: the Watcom RTL calls it with registers (AX=deverr, DX=DI, CX:BX=devhdr –
  checked in clibl.lib), so it is declared `__watcall __far` and cast for `_harderr`. Watcom's
  `_hardretn()` **ignores its error-code argument** (the DOS call just fails with carry set), while
  Borland's `hardretn(2/3)` returned "file/path not found". Callers only check for failure.
- ISRs are `__interrupt __far` with stack checking off; chaining uses `_chain_intr` (the original did
  `pushf; call far` then `iret`, which comes to the same thing since nothing follows).
- res_fopen/res_init_archive: added NULL checks where the original called fseek/ftell/fclose on a NULL
  FILE* (harmless in Borland, would crash in Watcom). res_init_archive returns -1 then.

## Original bugs kept on purpose
- joystick_read (LPT joystick): the select byte is written to I/O port *n* (n = LPT number 1..3, i.e.
  DMA controller registers) instead of the LPT data port.
- joystick_read (game port): buttons of the last read are always stored in `g_joy_buttons[0]`/`[1]`;
  an axis bit already clear at count 0 decrements the pending counter repeatedly.
- kbd_wait_key: timeout is converted with ms/5 instead of ms/55.
- res_fopen: a saved position (`g_res_saved_pos`, absolute) gets the archive base added again for
  empty-name opens (no effect with SLICKS.000, base 0). `=name` returns NULL after remembering.
- direction16_from_vector: when |dx| > 900 both components are shifted by 6, so dy can become 0 →
  divide error, as in the original. `dx << 6` wraps in 16 bits.
- exe_get_image_size: ignores the "last page bytes = 0 means full page" rule of the MZ format.
- gfx_reset_mode writes only the sequencer index (map mask) without a value.

## Open questions
- None blocking. The 4-player key-state table at 3107:0000 is write-only in the whole binary.
