# Porting instructions: DJGPP source → SDL3 (src/sdl/)

Read `/home/miffe/ai/Slicks n Slide/AGENTS.md` first (sections "Source reconstruction" and "DJGPP port").
Repo root = `/home/miffe/ai/Slicks n Slide`. Work dir = `src/sdl/`.

## Goal
`src/djgpp/` is a working, faithful 32-bit DJGPP port of the DOS game Slicks 'N' Slide. It talks to the PC
hardware directly (ports, interrupts, VGA memory, DPMI). `src/sdl/` is a copy that must instead run on
**SDL3** on three targets from the same source:
- **DOS**: DJGPP + SDL3's DOS backend (SDL main branch, downloaded to `src/sdl/build/_sdl3-src`).
- **Linux host** (x86_64, gcc, system SDL3 3.4).
- **Windows** x86_64 (x86_64-w64-mingw32-gcc).

The game must behave exactly like the original (same logic, timing, file formats, graphics, sound).
Keep the code clean, the same module structure, the same function names, the original-address comments.

## Approach: emulated PC hardware (read `src/sdl/plat.h` fully – it's the contract)
The platform layer (`plat.h`, implemented in `plat.c`, `plat_vga.c`, `plat_con.c`, `plat_main.c`)
emulates exactly the PC pieces the game uses, on SDL3. Game modules keep their hardware-style code where
plat.h supports it:
- `outp/inp/outportb/inportb/outpw` → `plat_outp/plat_inp` (macros): VGA registers incl. DAC and 3DAh
  retrace, PIT, PIC, keyboard 60h/61h are emulated. Other ports read 0xFF / writes are ignored.
- Interrupt handlers: `DosxIsr` → `PlatIsr`, `dosx_isr_install/restore/call_old` →
  `plat_isr_install/restore/call_old`. Only vectors 8 (timer) and 9 (keyboard) exist.
- `int86()` → emulated INT 10h/16h/33h subset (see plat.h). `dosx_int`, `__dpmi_regs`, transfer buffer,
  `dosx_dos_alloc`, `REAL_PTR`, `LINEAR_PTR`, `VGA_MEM`, `_go32*`, `__djgpp*`, `<dpmi.h>`, `<go32.h>`,
  `<pc.h>`, `<dos.h>`, `<conio.h>`, `<dir.h>`, `<bios.h>`, `<unistd.h>` are all gone. Use plat.h.
- VGA memory: **no pointer to A000**. Use `vga_wr(offs, v)` / `vga_rd(offs)` (full VGA write logic),
  `vga_fill`, `vga_write_block`, or `vga_planes[plane][offs]` for direct plane access.
- Text screen B800: `TEXT_MEM` (= `plat_text_mem`, u16 cells). BIOS data area: `BIOS_PTR(off)`,
  `BIOS_TICKS`. conio (gotoxy, cputs, getch, kbhit...), printf/puts, delay, sound/nosound, getdate,
  findfirst, fopen (case-insensitive, `\` separators), stricmp, random... are provided as macros.

### THE critical rule: busy-wait loops
In the original, interrupts changed variables behind a waiting loop's back. Here, emulated interrupts
(timer, keyboard) only run inside `plat_poll()`, which is called by `plat_inp()`, `BIOS_TICKS`
(`plat_bios_ticks()`), conio input, `plat_delay()` and `plat_idle()`. **Every loop that waits for an
interrupt-updated value and doesn't already call one of those must call `plat_idle()` in its body**
(e.g. `while (g_timer_ticks == last) plat_idle();`, `while (g_last_scancode < 0x80) plat_idle();`,
loops on `*g_bios_ticks`, sound state, mouse...). Search your modules for every `while`/`for`/`do` that
could spin and check it. A missed one = the game hangs. Also loops that run for a long time without any
I/O (long loading loops are fine; waits are not).

### Integer widths and 64-bit
- `types.h`: `i16/u16` = the original 16-bit int/unsigned (`uint`/`word` are 16-bit; `uint` is a macro, so
  **all system headers must be included before types.h** – put any extra `#include <...>` before
  `#include "slicks.h"`, or better, add it to slicks.h's system header list). `i32/u32` = the original
  `long` (all `long` were already converted mechanically; never use plain `long`: it's 64-bit on Linux).
  `bool` was replaced by `byte` (SDL's stdbool clashes).
- The DJGPP port already emulates 16-bit wrap semantics – keep it.
- **64-bit pointers on Linux/Windows**: no pointer ↔ `i32/u32/int` casts (use `uintptr_t` or keep
  pointers), no assumption that a struct with pointers has the original size (Sprite, VbeModeInfo), no
  `fread/fwrite` of structs that contain pointers, no hard-coded pointer sizes (e.g. `4` for `sizeof(char *)`,
  `n * 4` offsets into pointer tables). Fix what you find.
- printf of `i32`: `int32_t` is `long` on DJGPP but `int` elsewhere → cast: `printf("%ld", (long)x)`.
- `-fwrapv -fno-strict-aliasing` are on.

## Rules
1. **Your files only** (given in your prompt). Don't edit other modules, `plat.h`, `plat_int.h`,
   `types.h`, `slicks.h`, `CMakeLists.txt`. If you need something there, write it in your notes file as a
   request (or add a static helper in your module). The coordinator merges requests.
2. **Compile**: `cd src/sdl && ./check.sh MOD1 MOD2 ...` (compile-only, all three targets, -Wall, safe to run
   in parallel with other agents; don't use ninja/build.sh while other agents are working).
   Zero errors and zero warnings on all three targets for your files.
   Other modules may not compile yet – that's fine.
3. Keep behaviour identical to src/djgpp (which equals the original). Keep comments, original addresses,
   kept-bug notes. Update file header comments that describe DJGPP/DPMI specifics.
4. **Notes**: write `src/sdl/notes/<package>.md`: what changed beyond mechanical conversion, every
   emulation decision, all `plat_idle()` insertions (file:function), requests for plat/other modules,
   anything untested or risky. Be concise. Reply with a short summary when done.
