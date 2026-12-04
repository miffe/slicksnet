# Reverse-engineering task: name functions + fix signatures in SLICKS.EXE

## Background
- Program: "Slicks 'N' Slide" v1.30D (1993-1997, Timo Kauppinen), a top-down DOS racing game
  (cars, tracks, weapons, tuning, top10 lists, XMS memory, PCX images, WAV samples, Sound Blaster).
  Game docs (README.DOC etc.) are in `/home/miffe/ai/Slicks n Slide/data/` if you want context.
- 16-bit real-mode MS-DOS EXE compiled with **Borland C++ (1991 RTL)**, probably the **large memory model**
  (far code, far data pointers). Inline asm / 386 instructions likely in graphics code.
- Segment layout (guesses, verify yourself):
  - `1000:xxxx` = Borland C0 startup (`entry`) + Borland C runtime library (malloc, printf, fopen, string funcs,
    exit, signal, etc.). Try hard to identify the real Borland RTL names (e.g. `_fopen`, `strcpy`, `__IOERROR`,
    `farmalloc`, `_exit`, `__vprinter`, `int86`, `outportb`...). Use the standard Borland names without
    leading underscore where they're the public C API (e.g. `strcpy`, `fopen`, `printf`), and with `__`/`_` for internal helpers (e.g. `__exit`, `__vprinter`, `__LDIV__`).
  - `1413:xxxx`, `1fcc:xxxx` = big game modules. `1413:aee6` is called from `entry` -> this is `main`.
  - `2566:..`-`30bc:..` = many small segments, one per source module (game modules such as XMS/sound/PCX/keyboard/
    timer handlers, and/or more RTL).
- Data segment DS = `3108`. Strings are referenced by plain 16-bit DS offsets in the decompiled code
  (e.g. `FUN_xxx(0x988, 0x3108)` or `&DAT_3108_0988`, or just `0x988`). The file
  `export/ds_strings.txt` maps DS offsets -> strings. **Use it heavily** – it is the best source of meaning.
  (Strings don't always start exactly at a listed offset; a reference may point inside one.)

## Files (all under /tmp/claude-1000/-home-miffe-ai-Slicks-n-Slide/ca701d96-c9bf-4fab-bb8d-88f1e1437eba/scratchpad/)
- `export/<seg>_<off>.c` – one file per function: header comments (ENTRY, NAME, current SIGNATURE, SIZE,
  CALLERS, CALLEES, STRINGS) followed by Ghidra's decompiled C.
- `export/index.tsv` – all 484 functions (entry, name, size, #callers, #callees, signature).
- `export/ds_strings.txt` – data segment strings.
- `batches/<X>` – list of function files assigned to YOU. Only produce output for those functions,
  but you may read ANY other export file (callers/callees) to understand context – looking at how
  callers pass arguments is the best way to decide parameter count/types.

Do NOT open or modify the Ghidra project (it is locked/applied separately). Read-only work on the export files.
Use shell tools (grep, etc.) freely. Don't write anything outside the scratchpad `names/` dir.

## Output
Write a JSON array to `names/<X>.json` (X = your batch letter), one object per function in your batch:

```json
[
  {
    "entry": "1413:aee6",
    "name": "main",
    "convention": "__cdecl16far",
    "return": "int",
    "params": [
      {"name": "argc", "type": "int"},
      {"name": "argv", "type": "char far * far *"}
    ],
    "comment": "Program entry: parses args, checks XMS/CPU, loads SLICKS.DAT, runs menu loop.",
    "confidence": "high"
  }
]
```

Rules:
- `name`: a C identifier, descriptive, snake_case or Borland RTL name. Must be unique (if unsure about uniqueness
  across the program, add a module-ish prefix, e.g. `xms_alloc`, `snd_play_sample`, `pcx_load`, `menu_options`).
  If you really cannot tell what something does, give a best-effort descriptive name based on what it touches
  (e.g. `update_sub_1413_1234`) and set confidence "low". Leave `entry` as `entry`.
- `convention`: one of `__cdecl16far`, `__cdecl16near`, `__stdcall16far`, `__stdcall16near`. Keep the current one
  from the SIGNATURE header unless clearly wrong (`stdcall` here = Pascal-style callee-pops). `ret` vs `retf`
  determines near/far; check callers if in doubt.
- `return`: a type (see types below), `void` if nothing is returned.
- `params`: in order, stack parameters. Count each 2-byte stack slot carefully: a far pointer or long = 4 bytes
  (one param), int/char = 2 bytes. Check the call sites in callers' decompilation to confirm the count.
  Use `[]` for no params. Register-passed params (e.g. RTL helpers using AX/DX) – just describe in the comment
  and give `[]` params.
- Allowed types: `void char uchar byte short ushort int uint long ulong word dword bool float double
  undefined1 undefined2 undefined4`, plus pointers written as `T *` (near, 2 bytes) or `T far *` (far, 4 bytes),
  nestable: `char far * far *`, `void far *`. FILE pointers: use `void far *`. Do not invent struct types.
- `comment`: one or two sentences describing what the function does (mention important globals by address
  if helpful, e.g. "uses player array at DS:2a40").
- `confidence`: `high`, `medium` or `low`.

Work through EVERY function in your batch. When done, verify the JSON parses
(`python3 -c 'import json;print(len(json.load(open("names/X.json"))))'`) and that the count equals the number
of lines in `batches/X`. Reply with a brief summary (counts per confidence level, notable discoveries such
as key globals or module purposes that would help other analysts).
