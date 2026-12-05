# Package "system" – DJGPP port notes

Modules: `kbd`, `joymouse`, `timer`, `syslib`, `mathutil`, `resfile`. All compile with
`./build.sh check kbd joymouse timer syslib mathutil resfile`: 0 errors, 0 warnings.
Not run-tested yet (needs the full link). See `src/watcom/notes/system.md` for the original-port notes; the
kept original bugs listed there are still kept.

## Interrupt handlers (kbd, timer)
- Both are plain `static void` functions installed with `dosx_isr_install(vec, fn, 0, &save)` – **no
  automatic chaining** (IRET wrapper), because both originals decide per interrupt:
  - **INT 9 `kbd_isr`**: `g_22a1 >= 0` → game processing (scancode, key table, `g_controls_callback`);
    then `g_22a1 == 0` → acknowledge keyboard (port 61h bit 7 pulse) + EOI itself; otherwise
    `dosx_isr_call_old(&g_old_int9)`. The old PM handler is the host's default (or DJGPP libc's
    Ctrl-C hook, which chains on), which reflects to the real-mode BIOS INT 9: it reads port 60h again,
    fills the BIOS keyboard buffer and EOIs. So help/text input (getch, `_bios_keybrd`, INT 21h/07)
    get their keys exactly as in the original (request from the ui package).
  - **INT 8 `timer_isr`**: counts `g_timer_ticks`, accumulates the PIT divisor; at ≥ 65536 calls the
    old handler (BIOS INT 8 → 0040:006C, INT 1Ch, EOI), else EOI itself.
- `timer_set_rate`: the original did `if (g_timer_hz == 0) old = getvect(8); setvect(8, timer_isr);`.
  Re-setting the vector while installed was a no-op; with DosxIsr a second install would save our own
  wrapper as "old", so the install is done only when `g_timer_hz == 0` (same behaviour).
  `_disable/_enable` → DJGPP `disable()/enable()`.
- `g_old_int9.installed` replaces the `g_old_int9 == NULL` test in `kbd_wait_key`/`kbd_remove_handler`.
- The `#pragma exit` routines stay registered with `atexit()` (now plain functions). If the program dies
  from a signal/exception, atexit handlers don't run; the DPMI host (CWSDPMI) restores the PM vectors
  when the client terminates, but the PIT rate stays fast – same risk as a crash in the original.

## BIOS data area
- `g_bios_ticks` (was a far-pointer global initialised to 0040:006C) is now a **macro in kbd.h**:
  `((volatile ulong *)BIOS_PTR(0x6c))`, because the address depends on `__djgpp_conventional_base`
  (run-time value, can't be a static initialiser) and the pointer was never reassigned. Users
  (`*g_bios_ticks`, e.g. hud.c) are unchanged. `kbd_get_key` uses `BIOS_TICKS` directly.
- BIOS shift flags 0040:0017 and LPT table 0000:0408 via `BIOS_PTR`/`REAL_PTR`.

## syslib
- **Critical-error handler**: DJGPP has no `harderr`, and DOS calls are reflected to real mode, so a
  protected-mode handler would never see INT 24h. `install_critical_error_handler` puts a 3-byte
  real-mode stub (`mov al,3; iret` = "Fail") into conventional memory (`dosx_dos_alloc`) and sets the
  real-mode INT 24h vector to it; an atexit routine restores the old vector and frees the block.
  Observable behaviour = original: no "Abort, Retry, Fail?" prompt, the DOS call fails with carry set.
  Difference: the error code is 53h (fail on INT 24) instead of the original's 2/3 (Borland `hardretn`);
  callers only test for failure. (Watcom's port also lost the 2/3 codes.) Deterministic regardless of
  the DPMI host's own INT 24h policy.
- **exe_get_image_size**: only used by `res_fopen` for archive names ending in `.EXE/` (archive appended
  to an executable); the game opens `"SLICKS.000/"`, so it is not reached with the original data.
  A DJGPP EXE = 2 KB MZ stub (header: 4 pages, last-page bytes 0) + COFF image. If a COFF i386 image
  (magic 014Ch) follows the stub, the function returns the end of the COFF image (max of section data
  ends and symbol table + string table end) – i.e. where appended data would start. For any other MZ
  file the original formula is kept (including ignoring the "last page bytes = 0" rule).
- `gfx_reset_mode`: `MK_FP(0xa000/0xb800)` → `VGA_MEM`/`TEXT_MEM`.
- `file_list_entry`: `list + (u16)(index * 9)` – 16-bit offset arithmetic as in the original.
- `build_file_list`: DJGPP's `ffblk.ff_name` is `char[260]`; the code only looks at the first 13 bytes.

## 16-bit semantics emulated
- mathutil: all helpers/results `i16`; the `(i16)` casts reproduce the 16-bit truncation of the long
  intermediate results (`atan2_dist` length/angle helpers, `*dist` sums stored to `uint`), `angle_diff_to`
  difference, `direction16_from_vector` slope (`(i16)((u16)dx << 6) / dy`, then truncated to i16).
  `isqrt_long` root is `i16` (wraps above 32767 as the original), product in 32 bits.
- joymouse: `joy_scale_axis` difference `(i16)(value - center)`; gameport counter `u16`; mouse cursor
  size computations truncated to 16 bits.
- resfile: `(i16)(g_res_seq_index * 19)` and the BE entry-count assembly in 16 bits.
- `kbd_wait_key` BIOS path: byte swap truncated to i16.

## Other changes
- `mouse_int33(func)` (unused): via `int86` with AX = func and all other registers 0 (the original passed
  the caller's other registers through; impossible from protected mode).
- `joystick_read` still writes the LPT select byte to I/O port 1..3 (original bug) – under DPMI port
  access is direct, so this behaves as before.

## Requests / risks for other modules
- **dosx / coordinator – long file names**: DJGPP uses LFN functions when the DOS (e.g. DOSBox-X with
  LFN, Windows) provides them; `findfirst` in `build_file_list` could then return long / mixed-case
  names, unlike the original's 8.3 upper-case names (track list, profiles). Suggest adding
  `_CRT0_FLAG_NO_LFN` to `_crt0_startup_flags` in dosx.c.
- **coordinator – Ctrl-C**: DJGPP's libc hooks the keyboard IRQ for Ctrl-C/Ctrl-Break → SIGINT. In
  game mode (`g_22a1 == 0`) our INT 9 handler doesn't chain, so nothing happens (as in the original);
  while chaining (help/text input) Ctrl-C could raise SIGINT (default: abort with traceback, atexit
  not run → fast timer left on). The original's equivalent was DOS INT 23h. Consider
  `__djgpp_set_ctrl_c(0)` / `signal(SIGINT, SIG_IGN)` at startup if that matters.
- **main**: `g_controls_callback` (keyboard_to_controls and callees) runs inside the INT 9 handler –
  fine under DJGPP since all memory is locked, but it must stay reentrancy-safe as before.
