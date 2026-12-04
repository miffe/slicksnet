# Reverse-engineering task, pass 2: define STRUCTURES in SLICKS.EXE

## Background
- "Slicks 'N' Slide" v1.30D, DOS top-down racing game. Borland C++ (1991 RTL), **large memory model**
  (far code, far data pointers, single data segment DS = 3108).
- Pass 1 already named all 484 functions and fixed their signatures. Each function's plate comment
  (with what it does) is NOT in the export, but names are.
- int = 2 bytes, long = 4 bytes, near pointer = 2 bytes, far pointer = 4 bytes. Default packing is
  byte-aligned (Borland default `-a-`), so don't assume padding unless the offsets show it.

## Files (under /tmp/claude-1000/-home-miffe-ai-Slicks-n-Slide/ca701d96-c9bf-4fab-bb8d-88f1e1437eba/scratchpad/)
- `export2/<seg>_<off>.c` – one file per function (header: ENTRY, NAME, SIGNATURE, CALLERS, CALLEES, then
  decompiled C) **with pass-1 names applied**. `export2/index.tsv` lists them all.
- `export2/ds_strings.txt` – strings in the data segment by DS offset.
- `names/*.json` – pass-1 results incl. a `comment` per function describing what it does and often which
  globals (DS:xxxx) it uses. **Grep these comments**, they contain a lot of knowledge about globals/layouts.
- Globals appear in decompiled code as `DAT_3108_xxxx`, `_DAT_3108_xxxx`, `s_..._3108_xxxx`, or as raw
  offsets in arithmetic like `*(int *)(i * 0x36 + 0x28b1)` (= array of 0x36-byte records with field at
  0x28b1 - base). Struct pointer field accesses look like `*(int *)((int)p + 0x1c)` or `p[0xe]` etc.

Read-only: do NOT open/modify the Ghidra project. Only write your output file.

## Your job
For your assigned domain (see your prompt), find every relevant structure, determine its size and as many
fields as possible (offset, type, name), by examining ALL code that accesses it (grep for the base
addresses / offsets / function names across all export2 files, not just one function). Then say
where the struct is used: which globals are instances/arrays/pointers of it, and which function
parameters/return values point to it.

Quality over quantity: only define a struct when there's real evidence of a record layout (fixed stride
array, pointer+offset accesses, file record read in one block). Fields you can't identify: leave them out
(gaps become undefined bytes) or name them `unk_XX` if their size/type is clear.

## Output
Write `structs/<X>.json` (X = your letter):

```json
{
  "structs": [
    {
      "name": "Sprite",
      "size": 64,
      "comment": "Sprite engine entry; table is far ptr DS:2226, capacity DS:2216.",
      "fields": [
        {"offset": 0,  "name": "x",     "type": "int",  "comment": "x position * 64"},
        {"offset": 12, "name": "image", "type": "byte far *"},
        {"offset": 38, "name": "frames","type": "byte far *[5]"}
      ]
    }
  ],
  "globals": [
    {"address": "3108:2226", "name": "g_sprites", "type": "Sprite far *", "comment": "sprite table"},
    {"address": "3108:2897", "name": "g_players", "type": "Player[4]"}
  ],
  "params": [
    {"entry": "2d1d:018f", "index": 0, "name": "spr", "type": "Sprite far *"}
  ],
  "returns": [
    {"entry": "1000:298c", "type": "FILE far *"}
  ]
}
```

Type syntax (used for fields, globals, params, returns):
- base types: `void char uchar byte short ushort int uint long ulong word dword bool float double
  undefined1 undefined2 undefined4`
- any struct name defined by you (or by another domain if mentioned in your prompt)
- pointers: `T *` = near (2 bytes), `T far *` = far (4 bytes). Nestable: `char far * far *`
- arrays: suffix `[n]`, e.g. `char[21]`, `int[10]`, `Player[4]`, `byte far *[5]` (array of 5 far ptrs).
  Multi-dim `int[4][13]` = 4 rows of 13.
- Struct names: CamelCase, no spaces. Field names: snake_case. Global names: `g_` prefix + snake_case.
- `params.index` is 0-based index into the function's current parameter list (see SIGNATURE line in its
  export2 file); include `name` to rename it too. Only list params/returns that should become a struct
  pointer (or struct-related type). Double-check index against the SIGNATURE line.
- Globals: `address` is `3108:xxxx` (DS offset) or `SEG:OFF` for code-segment data. Type size must cover
  exactly the region the data occupies; don't make arrays that overlap other known globals.
- Field offsets must not overlap; offset+size of each field must be <= struct size.

When done, validate: JSON parses; for each struct, fields sorted, non-overlapping, within size. Reply with a
short summary: structs defined (name, size, #fields, confidence), globals/params typed, and anything uncertain.
