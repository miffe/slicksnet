# Porting instructions: Open Watcom source → DJGPP (32-bit DPMI) in src/djgpp/

Read `/home/miffe/ai/Slicks n Slide/AGENTS.md` first. Repo root = `/home/miffe/ai/Slicks n Slide`.

## Goal
`src/watcom/` is a working, faithful 16-bit Open Watcom reconstruction of the DOS game Slicks 'N' Slide 1.30D
(large model, runs identically to the original). Port it to **DJGPP** (i386-pc-msdosdjgpp-gcc 14, 32-bit
protected mode under a DPMI host – CWSDPMI) in `src/djgpp/`, so that the DJGPP build **behaves exactly like the
original game** with the original data files. Keep the code clean and readable, same module structure,
same function names. Behaviour must not change: same game logic, timing, file formats, sound, graphics.

## Starting point
`src/djgpp/` already contains copies of all `src/watcom/*.c/*.h`, unmodified except:
- `types.h`: fixed-width types. **`i16`/`u16` = the original's 16-bit int/unsigned**; `uint`/`word` are now
  16-bit `uint16_t`; `long`/`ulong` 32-bit as before. Struct fields converted to `i16`. `#pragma pack(push,1)`.
- all module headers: mechanically converted `int` → `i16`, `unsigned` → `u16`; `isr_t` → `DosxIsr`.
- `bcompat.*` removed; **`dosx.h`/`dosx.c`** is the new support layer (read it fully – verified working in
  DOSBox-X + CWSDPMI): `REAL_PTR(seg,off)`, `VGA_MEM`, `TEXT_MEM`, `BIOS_PTR`, `BIOS_TICKS`, `dosx_int()` +
  transfer buffer, `dosx_dos_alloc()` for conventional-memory (DMA) buffers, `dosx_isr_install()/restore()`
  for protected-mode interrupt handlers (all memory is locked at startup; near pointers enabled),
  `farmalloc`/`farcoreleft`/`getw` replacements, Watcom keyword macros (`__far` etc. expand to nothing).
  DJGPP's libc already has Borland-compatible conio (gotoxy, clrscr, textattr, cputs, putch, getch, kbhit,
  wherex), dos.h (getdate/gettime/struct date/time, sound/nosound/delay, int86 for register-only calls,
  enable/disable) and dir.h (findfirst/findnext/ffblk), pc.h (inportb/outportb).
- `xlib.c` is a placeholder; `src/watcom/xlib/*.asm` must be rewritten (see xlib package).
- `startup.c` is converted by the coordinator.

## Rules
1. **Your modules only**: edit `src/djgpp/M.c` and `src/djgpp/M.h` for the modules of your package (given in
   your prompt). Don't edit other modules, `dosx.*`, `types.h`, `slicks.h`, `CMakeLists.txt`. If you need
   something there, write it in your notes file as a request (or add a static helper in your module).
2. **Integer widths – the most important rule.** The original's `int` was 16-bit; DJGPP's is 32-bit.
   - Every variable/global/parameter/return/field that was `int`/`unsigned` in src/watcom becomes `i16`/`u16`
     (or `int` only where it's clearly a small local counter/index whose range never exceeds 16 bits AND
     no overflow/wrap/truncation behaviour depends on it). `long` stays `long` (32-bit).
   - **Expressions**: in 16-bit code, `a * b`, `a + b`, `a << n` on ints wrapped at 16 bits *before* being
     used further (e.g. divided, compared, used as an index). In 32-bit C they are computed in 32 bits.
     Wherever the original intermediate could exceed 16 bits, cast the intermediate back:
     `(i16)(a * b) / c`. Check every multiplication, shift, addition of ints, and every mixed int/long
     expression (16-bit `int*int` then widened to long is different from 32-bit `int*int`). Also
     `sizeof(int)`-dependent code, `%d` with i16 (fine via promotion), file I/O writing ints (`fwrite(&x,
     sizeof(int))` must write 2 bytes).
   - Signed/unsigned char: plain `char` is signed in DJGPP (same as -j before).
   - `-fwrapv` is on, so signed overflow wraps (no UB optimisation).
3. **Pointers**: all pointers are 32-bit flat. Remove `__far/__near/__huge` (the macros already expand to
   nothing, but clean them out of your code). `MK_FP(seg, off)` for real-mode memory → `REAL_PTR(seg, off)`.
   `MK_FP(0xA000, x)` → `VGA_MEM + x`. `FP_SEG/FP_OFF` arithmetic must be rewritten (e.g. normalised
   pointers, segment comparisons, DMA address computation: use DosBlock.seg / linear addresses).
   Huge-pointer or 64 KB-wrap tricks: write the plain flat equivalent – but if the original **relied** on a
   16-bit offset wrap for its behaviour, keep that behaviour explicitly.
4. **Real-mode services**: `int86()` with register-only arguments works as-is in DJGPP (dos.h). For calls
   with seg:off buffers (int86x, intdosx, segread, INT 10h VBE info, INT 33h cursor, INT 2Fh XMS, INT 21h with
   DS:DX) use `__dpmi_regs` + `dosx_int()` + the transfer buffer.
5. **Interrupt handlers**: `void __interrupt __far h(void)` → plain `static void h(void)` installed with
   `dosx_isr_install(vec, h, chain, &save)`; `_chain_intr(old)` at the end → install with `chain = 1`
   (or call `dosx_isr_call_old`); EOIs (`outportb(0x20, 0x20)`) stay as in the original. Restore with
   `dosx_isr_restore`. Handlers must stay fast; no stack-check issues in DJGPP.
6. **Memory**: `malloc/free/realloc/farmalloc` are plain 32-bit heap (no 64 KB limit). Code that depended on
   Borland `seg:0000` normalised pointers just uses normal pointers now. Buffers that real-mode code or DMA
   must see (SB DMA buffers, VBE info, buffers passed to INT 21h/33h…) must live in conventional memory:
   `dosx_dos_alloc()`.
7. **Inline asm**: Watcom `_asm {}` / `#pragma aux` → GCC inline asm (AT&T syntax) or plain C. Prefer plain C
   where the asm only did port I/O or memory moves. Keep exact port I/O sequences.
8. **Strings/data/initialisers, names, comments**: keep as in src/watcom (original addresses in comments).
9. **Compile**: `cd src/djgpp && ./build.sh check M1 M2 ...` (compile-only per module, -Wall). Zero errors;
   fix warnings unless harmless. Other modules may not compile yet – that's fine, only yours must.
10. **Notes**: write `src/djgpp/notes/<package>.md`: what changed beyond mechanical conversion, every place
    where 16-bit semantics had to be emulated, DPMI-specific decisions, requests for other modules / dosx,
    anything untested or risky. Reply with a short summary when done.

## Environment-dependent checks
The original checks conventional memory (≥350 KB), XMS presence/size, CPU type. In protected mode:
`farcoreleft()` reports free memory capped at 600 KB; XMS is emulated with ordinary memory by the engine
package (`xms_*` keep their API and report a plausible free size); `detect_cpu_type` really detects 386/486+.
Keep the game's checks and messages unchanged.
