# SDL port – package "sound": sound.c (2793), music.c (2aee), blaster.c (2703)

`./check.sh sound music blaster`: no errors/warnings on host, djgpp, mingw. Compile-only so far (untested at runtime).
The djgpp notes (16-bit arithmetic, channel lengths wrapping at 16 bits, etc.) still apply unchanged.

## Design
- No sound hardware. The SB software mixer is kept (same mixing math, same block sizes) and feeds
  `plat_audio_open(g_snd_mix_rate, sb_audio_fill)` (u8 mono).
- `sb_irq_handler()` now means "mix one block": toggles `g_sb_dma_half`, mixes 16 channels into
  `g_sb_dma_buf[half]` (0x20a samples, `room` = 0x209 per channel, as before), clips + volume table.
  No DMA start, no EOI, no `disable()/enable()` inside (it runs on the audio thread, which is already excluded
  from disable() sections).
- `sb_audio_fill(buf, len)` (static): when its FIFO is empty it calls `sb_irq_handler()` and queues the first
  0x208 bytes of the block just mixed (DMA count 0x207 + 1: the original played 520 of the 522 mixed bytes,
  so the sound/pitch quirk is identical), then copies out exactly `len` bytes. Outputs 0x80 silence if SB is
  disabled/not allocated.
- `g_sb_dma_buf[0..1]` are plain `malloc` memory (one 0x41a block, halves 0x20b apart), kept because race.c's F3
  debug view reads `g_sb_dma_buf[0]`. Mix buffer, sample table (now `calloc`), volume table: `malloc`.

## Device selection
- `gus_detect()`: sets `g_gus_present = 0` and returns (no ULTRASND parsing). All other GUS functions are kept
  unchanged and are unreachable (each is guarded by `g_gus_present`); `snd_load_blaster_cfg` still does
  `putenv("ULTRASND=")`.
- `sb_init()`: BLASTER env / blaster.cfg values (`g_sb_port`, irq, dma, derived DMA port / IRQ vector / PIC
  mask) are parsed/stored as before but unused. SB is "present" iff `plat_audio_open` succeeds; a second run
  (snd_init, new rate) closes and reopens the stream at the new mixing rate. Invalid BLASTER values still print
  the original message and disable SB. The "irq already in use" PIC probe was dropped (never triggered).
- Removed: `sb_dsp_wait_write`, `sb_speaker_on/off`, `sb_start_dma`, `sb_reset_dsp`, `sb_dma_reset`, DMA page/offset
  tables, `dosx_dos_alloc` buffer, the IRQ vector install, detection loop (so no new plat_idle() needed).
  `sb_set_sample_rate` only keeps the command bookkeeping globals. `adlib_write` is a no-op.
- `snd_shutdown()` → `plat_audio_close()` (+ gus_reset no-op). Pause/resume unchanged (master-volume mute, as in
  the original), not `plat_audio_pause`.
- blaster.c: `plat_bios_date()`.

## Thread safety (disable()/enable() = plat_disable/plat_enable, lock the audio stream)
- Kept/added around state shared with the mixer: `snd_set_master_volume` (volume table rewrite),
  `snd_set_channel_freq` (ratio/out_total/out_left updated together), `snd_play_sample` (channel setup, whole
  body after the channel is chosen), `snd_free_sample`.
- `snd_free_sample`: under disable() it first frees (priority = free) any channel still playing that sample
  handle, then frees the buffer, so the mixer can't read freed memory (small addition vs. the original).
- music.c: unchanged (stop channel, then free).
- `g_snd_channel_priority` is written by `snd_stop_channel`/play without a lock (single byte stores; harmless).

## plat_idle()
None needed in these files. (Other modules that wait for a sound to finish must poll with plat_idle()/delay.)

## Requests
- None. startup.c must still call `snd_load_blaster_cfg`, `sb_init` and register `snd_shutdown` with atexit
  (after plat_init, which opens SDL audio).

## 16-bit mixing and stream-gain master volume (fix for bit-crushed sound)
- The original scaled the clipped 8-bit mix through a 256-entry master volume table (at 20 % only ~50
  levels left) and scaled the music sample's 8-bit data by the music volume at load time. Both made
  everything below 100 % sound bit-crushed (on a real SB too).
- Now: samples are stored as signed 16-bit (`value << 8`, the load volume applied at 16-bit precision),
  mixed into 32-bit accumulators, clipped to 16 bit and sent to SDL as S16
  (`plat_audio_open(rate, fill(i16 *, n))`). The master volume is `plat_audio_set_volume()` = a float
  gain on the SDL stream; the old table is the identity. At 100 % volumes the output equals the
  original's 8-bit data.
- The original's clip let a mix sum of exactly +0x80 wrap to 0x00 (a full-scale click); fixed.
- `g_sb_dma_buf` still gets an 8-bit copy of each block for race.c's F3 waveform view.
- Verified with SDL's disk audio driver: same level at 100 % as before, exact 10 % level at 10 %.
