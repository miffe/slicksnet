# Package "sound": sound.c (2793), music.c (2aee), blaster.c (2703)

All compile cleanly with `./cc.sh sound.c music.c blaster.c` (with `-j`). I turned off W400
("array subscript is plain char") in sound.c with `#pragma disable_message(400)`, because the
original indexes with sign-extended (CBW) byte channel numbers.

## Status
Every function in modules.tsv is ported in full: 40 in sound, 2 in music, 1 in blaster.
- **sb_init (2793:14c2)**: Ghidra couldn't decompile it, so it is ported from the asm, including
  the 2-byte test DMA. The detect marker 0x2b in the second half must change within 8 BIOS ticks.
- **sb_irq_handler (2793:1054)**: new function. It is the SB IRQ handler that sb_init installs
  with setvect, and Ghidra never recognised it as a function. I disassembled 1054..127e with
  capstone and ported it as `void __interrupt __far`. It restarts the DMA on the current half
  (length 0x207), toggles the half (DS:1ef4), zeroes the 16-bit mix buffer, and mixes every busy
  channel with 8.8 fixed-point resampling. Then it clips the result, maps it through the volume
  table, acks the DSP (base+0Eh) and sends EOI to the IRQ's PIC only.
- **sb_parse_blaster_env**: the CS jump table at 2793:1466 has these cases (also disassembled
  by hand):
  - A/a: port = digit*16 + 0x20C. It needs "2x0".
  - D/d: DMA must be 0..7.
  - I/i: a second digit 0..5 gives IRQ 10..15. IRQs above 15 are rejected.
- **snd_load_blaster_cfg** has no direct callers. In the original it is a `#pragma startup`
  routine (prio 90); startup.c now calls it before sb_init.
- **sb_init** is also a startup routine (prio 100), and snd_init calls it again later. On the
  second call it skips the allocations and the vector install (both guarded by NULL checks),
  but it repeats the DSP reset, rate setup and test transfer. Both functions are exported and
  only use the C runtime, so they are safe to run before main's own init.
  - Note: sb_init starts by setting `g_sb_enabled = 1`. That overrides an `sb_enabled = 0`
    read from blaster.cfg. The cfg's 0 then only has an effect by clearing ULTRASND, which
    disables the GUS. This matches the original.
- **snd_shutdown (2793:1293)**: new exported function. It is the `#pragma exit` prio-100
  routine (Ghidra didn't mark it as a function) and is ported from a raw disassembly.
  startup.c registers it with atexit.
  - If an old ISR is saved, it turns the speaker off, calls the helper below, waits for the
    DSP, masks the IRQ in the PIC, restores the vector with setvect and clears
    `g_sb_old_isr`.
  - It always calls gus_reset at the end.
- **sb_dma_reset (2793:0a71)**: a new `static` helper that is not a Ghidra function. For 8-bit
  DMA it masks the channel, clears the flip-flop, then writes the bare channel number to the
  mask register, which unmasks it again. 16-bit DMA does the same with channel & 3. Kept as in
  the original.
- The startup table's prio-150 entry, 2793:1d07, is a bare RETF and is not ported.
- **gus_io_delay (2793:0000)** physically sits in the sound segment. modules.tsv assigns it to
  `font` and font.c already implements it, so gus_reset calls that.

## Things kept on purpose (suspected original bugs)
- gus_set_volume reads entry 32 of the 32-byte volume curve. On the original stack that byte
  was the local index, always 31, so the table has a 33rd entry of 31. The interpolation
  weights are also reversed.
- gus_start_voice masks the low address with `& 0x127` (should be 0x7f).
- gus_detect probes DRAM banks at a stride of 0x41eb0 (270000) instead of 0x40000.
- gus_poll_voices skips priority 0xff, not the looping marker 0xfe.
- snd_stop_all loops channel 0..n-1: channel 0 does nothing and the last channel is never
  stopped.
- sb_parse_blaster_env's "irq already in use" test is `mask & (IMR == 0)`, so it practically
  never fires.
- sb_init's 64K-boundary check can never be true, so the buffer swap never happens. The DMA
  page/offset use `seg>>12` and `(seg<<4)+off` with no carry.
- 16-bit DMA (channels 4–7) keeps the original's errors: byte addresses, and the unmask writes
  the channel number, which actually masks it.
- For a value of exactly +0x80 the clip wraps to 0x00. The EOI only goes to the slave PIC for
  IRQ ≥ 8.
- snd_load_sample_data's free-memory check is an unsigned-wrapping `farcoreleft()-len > 20000`.
- snd_set_channel_freq computes freq*rate/rate, which is a no-op.
- music_load_play leaves `g_snd_load_volume` set after loading.

## Deviations needed for Watcom
- Sample buffers and the SB DMA and mix buffers are allocated straight from DOS by static
  helpers `snd_farmalloc`/`snd_farfree`, built on `_dos_allocmem`/`_dos_freemem`.
  - This gives offset 0, like Borland's paragraph-aligned farmalloc.
  - The mixer only adds to the pointer offset, and the DMA address math ignores the carry, so
    the large offsets `_fmalloc` can return would break both.
  - The bcompat `farmalloc` macro also truncates sizes over 64K.
  - The small tables (sample pointer table, volume table) still use malloc.
- `#pragma off (check_stack)` covers sb_dsp_wait_write, sb_start_dma and the IRQ handler.
- PUSHF/CLI/POPF in sb_start_dma uses `#pragma aux` helpers.

## Signature changes (sound.h)
These were garbage-register returns in the original. Callers outside the package only use the
low byte or ignore the value:
- Now `void`: gus_poke, gus_select_voice, gus_set_volume, sb_dsp_wait_write,
  sb_set_sample_rate, sb_reset_dsp.
- `char` instead of `int`/`uint`: gus_upload_sample, snd_stop_channel, snd_stop_all,
  snd_free_sample, snd_free_all_samples.
- `char` instead of `int`: **snd_play_sample** returns the channel (AL only). Callers in
  race/main get the same value, 0..32.
- `byte` instead of `uint`: gus_stop_voice.
- gus_start_voice: `priority` is now `char` (it was `byte`).
- New prototypes: `sb_irq_handler` and `snd_shutdown` (2793:1293).

## Global changes
- Renamed in sound.h:
  - `g_1ee7` → `g_sb_dma_cmd_hs` (0x91)
  - `g_1ee8` → `g_sb_dma_mode`
  - `g_1efe`/`g_1f00` → `g_sb_old_isr` (far ISR pointer)
- `g_sb_volume_table` is now `byte *`.
- These are now **static** and renamed. Only sound used them:
  - 65e4/65e8 → `g_sb_dma_buf[2]`
  - 65ec → `g_sb_mix_buf`
  - 65f0 → `g_sb_dma_page[2]`
  - 65f4 → `g_sb_dma_offset[2]`
- The per-channel mixer arrays are now static and 1-based with 17 entries. In the original
  they overlapped by one entry at DS:65f4..66d7.
  - 65f4 → `g_sb_chan_pos`
  - 6636 → `g_sb_chan_length` (was "remaining")
  - 6656 → `g_sb_chan_out_total` (was "step")
  - 6676 → `g_sb_chan_src_pos` (was "frac")
  - 6696 → `g_sb_chan_out_left` (was "step_acc")
  - 66b6 → `g_sb_chan_ratio`
- DS:1ef4 (current DMA half) is a new static. The GUS tables at DS:1e99 and DS:1eb9 are static
  const arrays.
- New constants in sound.h: `SND_PLAY_LOOP`/`SND_PLAY_ONCE` (snd_play_sample flags),
  `SND_PRIO_*`, `SND_MAX_*`.

## Requests
- bcompat: `farmalloc` truncates sizes over 64K (`size_t` cast). Other users of large far
  blocks may need a DOS-alloc based version like `snd_farmalloc`.
- font: gus_io_delay belongs to segment 2793. Keep it exported, because sound calls it.
