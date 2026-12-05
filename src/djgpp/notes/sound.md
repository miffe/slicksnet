# DJGPP port – package "sound": sound.c (2793), music.c (2aee), blaster.c (2703)

`./build.sh check sound music blaster`: compiles with no errors or warnings.
The original-bug list and the signature changes in `src/watcom/notes/sound.md` still apply. They are
kept unchanged here.

## Integer widths
- All of the original's `int`/`unsigned` globals, params, returns and locals are now `i16`/`u16`:
  - Globals: `g_snd_sample_count`, `g_gus_port`, `g_sb_port`, `g_sample_rate[]`,
    `g_voice_sample[]`, `g_music_sample`.
  - The static mixer arrays (`g_sb_chan_*`, `g_sb_dma_page/offset`). `uint` is already `u16`
    in types.h.
- **Mixer (sb_irq_handler)**:
  - The mix buffer is `i16 *`, so `*mix += *src` wraps at 16 bits as in the original.
  - `room`, `count`, `step_acc` and `ratio` are `u16`. The 8.8 step accumulator wraps as in the
    original.
  - The `src_pos` update is `(u16)((ulong)ratio*count >> 8)`.
  - Clipping and the volume-table lookup are unchanged.
- **Channel lengths are 16-bit**: `g_sb_chan_length = (u16)smp->length`, so samples over 64K
  play only `length mod 65536` bytes, as in the original. `out_total`, `out_left` and `ratio`
  are truncated to u16 the same way (snd_set_channel_freq).
- **Explicit 16-bit truncation casts**:
  - gus_set_volume (`level`, `gus_vol`)
  - gus_set_frequency (`fc = (i16)((i16)(…/divisor) << 1)`)
  - gus_start_voice / gus_stop_voice (register words, including the `& 0x127` bug, whose
    `<<8` is truncated to 16 bits)
  - snd_load_wav (`rate`, `lo`, `(u16)fgetc` for the high bytes, where EOF becomes 0xFFFF as
    in 16-bit)
  - snd_set_master_volume, snd_set_channel_volume, music_load_play
  - bios_date_checksum: the sum and `pair << 4i` wrap in i16. The function now returns `i16`
    to match blaster.h.

## Memory / DMA
- **SB DMA buffer**:
  - It lives in conventional memory, allocated with `dosx_dos_alloc(0x41a)` (static
    `g_sb_dma_block`).
  - sb_init really checks for 64K physical-page crossing. It allocates up to 4 blocks until
    one doesn't cross, then frees the rejected ones. The original intended this with a buffer
    swap, but its check could never fire.
  - DMA page = `linear >> 16`; DMA offset = `(u16)linear`, with linear = `seg << 4`, for each
    half (+0x20b). That equals the original's `seg>>12` / `(seg<<4)+off` whenever the buffer
    doesn't cross.
  - CWSDPMI identity-maps the first MB, so linear = physical.
- **Mix buffer**: it is now plain `malloc` (the CPU only touches it).
- **Sample buffers**:
  - Plain `malloc(length+12)` / `free` (no 64K limit). The 4K far-pointer renormalisation in
    the load loop is gone, and so are `snd_farmalloc`/`snd_farfree`.
  - The `farcoreleft() - length > 20000` check is unchanged. It now uses dosx's capped DPMI
    free memory, so loading samples doesn't reduce it the way it did in real mode.
  - **Not emulated**: in the original, the playback source pointer was a far pointer whose
    offset wrapped at 64K. That would only matter for a sample where `length mod 65536` is
    within ~10 bytes of 0xFFFF. It is negligible, so it is not reproduced.
- **Detect loop**: the loop in sb_init reads the marker through a `volatile char *` and
  `BIOS_TICKS` (volatile), so GCC can't hoist the read out of the loop.

## Interrupts
- sb_irq_handler is a plain `void fn(void)` installed with
  `dosx_isr_install(g_sb_irq_vector, sb_irq_handler, 0, &g_sb_old_isr)`.
  - It is not chained. The EOI goes only to `g_sb_pic_port`, as in the original.
  - `_disable/_enable` became DJGPP's `disable()/enable()`.
- `g_sb_old_isr` is a `DosxIsr`; the type was already changed in sound.h.
  - "Installed" (the original's `!= NULL`) is now `.installed`.
  - snd_shutdown calls `dosx_isr_restore`, which clears it.
  - If `dosx_isr_install` fails, the SB detection test simply times out and disables SB.
- sb_start_dma: PUSHF/CLI/POPF now uses `dosx_save_flags_cli`/`dosx_restore_flags`.
- Removed the Watcom pragmas: `check_stack` and `disable_message(400)`. The second is replaced
  by `#pragma GCC diagnostic ignored "-Wchar-subscripts"`, because signed char indices are
  intentional.
- There are no other main-code busy-waits on ISR-written globals in the code base (grepped).
  `g_snd_channel_priority` is therefore not volatile.

## Environment
- **gus_detect**: an empty `ULTRASND` value is now treated as unset.
  - snd_load_blaster_cfg clears it with `putenv("ULTRASND=")`. Borland's putenv removes the
    variable. DJGPP's may leave it as `""`, and then `env[1]` would read past the terminator.
  - Empty `BLASTER` behaves the same as unset, so nothing was needed there.
- **blaster.c**: reads the BIOS date with `REAL_PTR(0xF000, 0xFFF5)`.

## Untested / risky
- Everything here is compile-only so far. SB output (IRQ reflection under CWSDPMI, DMA from the
  DOS block) and the GUS path have not been run in DOSBox-X yet.
- `sb_init` runs twice (startup + snd_init), as in the original. The second run reuses the
  installed handler and the DMA block.

## Requests
- None. (startup.c must still call `snd_load_blaster_cfg` and `sb_init` at startup and
  `atexit(snd_shutdown)`, as in the Watcom port.)
