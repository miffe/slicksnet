# plat core (plat.c, plat_con.c, plat_main.c)

Implements everything in plat.h except what plat_vga.c owns. `./check.sh plat plat_con plat_main` is clean on host/djgpp/mingw. Untested at runtime (needs plat_vga.c).

## Decisions
- **Poll model**: `plat_poll()` (re-entrancy guarded) pumps SDL events at most every 1 ms, runs IRQ0 once per elapsed PIT period (catch-up capped at 100, rest dropped), delivers all queued IRQ1 bytes, then `vga_poll()`. IRQs are deferred while `plat_disable()` count > 0. `plat_idle()` sleeps first (<=1 ms, never past the next IRQ0 due time) and then polls, so a due tick is delivered with no extra latency.
- **IRQ0**: PIT ch0 via ports 43h/40h (lo/hi, counter latch, readable count). Default handler = BIOS tick at BDA 6Ch with midnight rollover; tick counter starts at local time of day. `plat_isr_install` keeps one previous handler per vector (single-level chain/restore).
- **IRQ1/BIOS INT 9**: SDL scancodes -> set-1 bytes (E0 prefixes, Pause E1.., PrintScreen E0 2A E0 37), SDL key repeat = repeated make codes, all held keys released on focus loss. Alt+Enter and F11 toggle fullscreen and are not forwarded (neither is their release). Emulated BIOS: shift flags BDA 17h/18h, US layout translation (shift/caps/ctrl/alt/numlock, F1-F12 with modifiers, grey keys carry an E0 flag returned by INT 16h 10h/11h), 16-entry buffer mirrored to BDA 1Ah/1Ch/1Eh...
- **Ports**: 20h/21h/A0h/A1h, 40-43h, 60h/61h (bit 4 of 61h toggles per read), 201h (reads F0h), 3C0-3DFh -> vga_port_*. Others: reads FFh, writes ignored; each port logged once with SLICKS_DEBUG.
- **int86**: INT 10h 00/01/02/03/0F, INT 16h 00/01/02/10/11/12, INT 33h 0-4,7,8. INT 33h AX=4 (set position) is ignored (host pointer can't be moved); position is always the real pointer mapped via `vga_window_to_screen` (x*2 when video mode is 13h).
- **Audio**: U8 mono stream with a pull callback (2 KB chunks); `plat_disable()` locks the stream while count>0 (no-op when called from a non-main thread). Speaker: separate S16 22050 Hz stream opened lazily on first `plat_speaker(hz>0)`, square wave, silent at 0.
- **Joystick**: gamepads and plain joysticks opened on add events (and by an initial scan); dead zone ~9%; D-pad overrides. `plat_joy_read` polls first.
- **Files**: `plat_fopen` tries the name with `/` first for "r" modes, then a case-insensitive per-component resolve; "w"/"a" modes always resolve first (reuse existing file with other case). findfirst: DOS 8.3 component-wise wildcards, names > 12 chars skipped, regular files only, sorted case-insensitively, dates in DOS packed format. Search state lives in a table of 8 slots; starting a 9th search frees the oldest (small bounded leak otherwise freed on exhaustion).
- **Exit**: atexit handler registered in `plat_init` (runs last): on desktop, if text mode is active and `con_dirty()`, presents the text screen until key/close (env `SLICKS_NOWAIT` skips this). Window close calls `exit(0)`.
- **conio**: `\n` acts as CR+LF in both putch and teletype. getch returns 0 then scancode for extended keys. printf/puts/putchar write to the text screen (teletype keeps the cell attribute, 7 if empty) and the real stdout (flushed).
- Env `SLICKS_DEBUG`: log unhandled ports/interrupts.

## Requests / notes for others
- `con_reset()` is only called from `int86(0x10, AH=00)` with mode 3. If game code or plat_vga calls `plat_set_video_mode(3)` directly it should call `con_reset()` itself (or tell me).
- plat_vga.c must define neither `g_con_cursor_*` nor `g_plat_window`/`g_plat_debug` (defined in plat_con.c / plat.c). `plat_vga.c` should draw the cursor from `g_con_cursor_*` and `plat_get_video_mode()` must return 3 for text mode (used by the exit wait and INT 10h AH=0Fh).
- No plat.h/plat_int.h changes needed.
