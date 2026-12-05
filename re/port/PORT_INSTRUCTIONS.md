# Porting instructions: Slicks 'N' Slide → Open Watcom C source

Read `/home/miffe/ai/Slicks n Slide/AGENTS.md` first (binary facts, segment map, pitfalls).
Repo root below = `/home/miffe/ai/Slicks n Slide`.

## Goal
Recreate the original game's source as clean, readable **C89 for Open Watcom v2** (16-bit DOS, large model) in
`src/watcom/`, so that all modules together build into a SLICKS.EXE that **behaves exactly like the original**
(same game logic, file formats, timing, hardware handling) when run with the original data files.
It does not need to be byte-identical, but it must be faithful: no simplifications, no "improvements",
no dropped features (keep shareware/registered logic, version checks, error messages).

## Inputs (read-only)
- `re/port/modules.tsv` – every game function → module file → work package. **Your package is given in your prompt.**
- `re/export/c/<seg>_<off>.c` – Ghidra decompilation per function (names/types applied, plate comment with
  description). Header lines: PROTO, CALLERS, CALLEES.
- `re/export/asm/<seg>_<off>.asm` – disassembly per function. **Use it whenever the decompiled C is unclear**
  (CONCAT/SUB/extraout/unaff_* artifacts, inline asm, port I/O, interrupt code, segment tricks) and for the
  4 functions that don't decompile: 2793:14c2 sb_init, 2e14:000c kbd_get_key, 2ec3:0142 list_select_dialog,
  30bc:000a text_input_line.
- `re/functions.md`, `re/globals.md`, `re/structs.md` – overview tables. `re/data/ds_strings.txt` – strings by DS offset.
- `re/port/globals.tsv` – every DS global used by game code: offset, name, type, size, max_len (gap to next
  global), **owner module**, users.
- `re/scripts/dsinfo.py` (run `python3 -I re/scripts/dsinfo.py ...` from repo root):
  - `dsinfo.py 4425 15ea` – which global contains a DS offset (decompiled code often uses raw offsets like
    `*(int *)(i * 2 + 0x4423)` → that's `g_player_car[i]`-style access; resolve every such number!)
  - `dsinfo.py --init g_part_names` – ready-made C initializer from the original data (strings, ints,
    relocated far pointers shown as the string/global/function they point to)
  - `dsinfo.py --dump OFF LEN`, `dsinfo.py --code SEG:OFF LEN` – raw bytes (e.g. CS-resident tables).
- The game data in `data/` (e.g. `data/*.SS`, `data/SLICKS.000`) may be inspected read-only to confirm formats.

Do NOT open or modify the Ghidra project. Do not edit files outside your own modules except where stated.

## Files you own
For each module `M` in your package: `src/watcom/M.c` (you create it) and `src/watcom/M.h` (generated stub – you own it
and should fix it up). Everything includes `"slicks.h"` (umbrella: Watcom CRT headers, `types.h`,
`bcompat.h`, all module headers). Shared files you must NOT edit: `slicks.h`, `types.h`, `bcompat.[ch]`,
`makefile` (exception: the XLIB package edits `ASM_OBJS`), other packages' modules.

## Rules
1. **One function per original function**, same name as in modules.tsv (it's the cross-module contract).
   Above each function a short comment: original address + one line of purpose. Static helpers are fine.
   The function `frag_1fcc_0340` / `input_query_2f8e_0417` style non-functions: fold into their real parent
   or drop, and say so in your notes.
2. **Signatures**: start from the header prototype; fix types to what the code really does (int vs uint,
   char vs uchar, real struct pointers, `const char *`). If you change the signature of a function other
   modules call (see CALLERS), keep the parameter count/order meaning identical unless the old prototype was
   plainly wrong – and record every signature change in your notes file.
3. **Types**: `int` is 16-bit, `long` 32-bit, plain `char` is SIGNED (built with `-j`, like Borland) – preserve the original widths and signedness exactly (overflow,
   wraparound, fixed-point math and `/`,`%` on negatives must behave like the original). Default data pointers
   are far in the large model, so plain `T *` = far. Use `T __near *` only for real near pointers, `__huge`
   only where the original did huge-pointer arithmetic (`__PADD__`/`__PSBP__` helpers).
   Borland long helpers (`__LXMUL__`, `__LDIV__`, `__LXLSH__`, `__LXRSH__`…) are just normal `long`
   arithmetic in C. `__SCOPY__` is a struct/array copy (use struct assignment or `memcpy`).
4. **Globals**: define every global your module OWNS (globals.tsv owner column, also listed as externs in your
   header) in your .c, with the original initial value (`dsinfo.py --init NAME`; omit initializer for BSS/zero).
   You may rename/retype/resize your owned globals to something more accurate (update your header and note it,
   because other modules use the name). Use other modules' globals via their headers. If you need a DS location
   that has **no** global in globals.tsv, and it's private to your code, define it `static` in your module;
   if other modules use it too, define it in your module, declare it in your header, and note it.
5. **Strings**: write string literals inline at the use site (look them up in ds_strings.txt). Only strings
   the program modifies at runtime, or that are referenced at an offset into the middle, become named
   `char` arrays in the owning module.
6. **No Borland CRT**: call the Watcom C library directly (stdio, string, stdlib, `inp/outp`, `int86/int86x`,
   `intdos`, `_dos_getvect/_dos_setvect`, `_chain_intr`, `MK_FP/FP_SEG/FP_OFF`, `delay`, `sound/nosound`…).
   Borland-only calls already mapped in `bcompat.h` (farmalloc, farcoreleft, getvect/setvect, getdate,
   findfirst/ffblk, gotoxy/wherex/clrscr/textattr, getw, inportb…). If you need another one, implement it as a
   `static` helper in your module and note it (so it can be moved into bcompat later).
6b. **Heap**: `malloc/free/realloc/farmalloc/farfree/farrealloc` are redirected by `bcompat.h` to DOS memory
    allocation (normalized `seg:0000` pointers, >64K allowed) – Borland large-model semantics. Just call them
    normally; no private allocators needed.
7. **Low-level code**: interrupt handlers are `void __interrupt __far name(void)`; inline assembly with Watcom
   `_asm { ... }` or `#pragma aux` is fine (keep 386 instructions as `db`/`.386` where the original used them).
   Port I/O sequences, DMA programming, timer reprogramming, XMS far calls (driver entry is a far pointer called
   with registers set – use inline asm) must follow the disassembly exactly.
8. **Calling convention**: the project compiles with `-ecc` (cdecl default, like Borland). Asm routines are
   cdecl far procs with a leading underscore (`_x_put_pix`).
9. **Random numbers**: the original used Borland `rand()`/`random()`. Use the helpers in the `main` module
   (`rnd`, `randomize_seed`) everywhere; the gameA package implements them with Borland's LCG
   (seed = seed*0x015A4E35+1, return (seed>>16)&0x7FFF) so sequences match.
10. **Quality**: readable C – meaningful local names, `for`/`switch` instead of goto spaghetti, named constants
    (`#define`/`enum` at the top of your .c, or in your header if shared) for magic numbers you understand.
    No decompiler artifacts (`CONCAT22`, `extraout_`, `unaff_`, `in_DX`, `(char *)0x31080782` …) may remain.
11. **Compile**: every .c you write must compile cleanly: `cd src/watcom && ./cc.sh M.c` (zero errors; fix warnings
    unless they're genuinely harmless). Unresolved calls into other modules are fine at this stage (no link).
    Compile often while working.

## Notes file (required)
Write `src/watcom/notes/<package>.md` with:
- status per function (done / partial / TODO and why), anything you could not port faithfully,
- signature changes of functions other modules call, new/renamed/resized shared globals,
- requests for other modules / bcompat (missing functions, wrong prototypes you noticed in their headers),
- open questions and suspected original bugs you preserved on purpose.

When finished, reply with a short summary: modules written, line counts, compile status, notable issues.
