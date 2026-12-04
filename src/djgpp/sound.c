/*
 * sound.c - sound driver (original segment 2793).
 *
 *  - Gravis UltraSound: samples are uploaded to on-board DRAM with a 10-byte header
 *    (end / loop start / loop end as 24-bit addresses + voice mode byte) and played on
 *    hardware voices.
 *  - Sound Blaster: 8-bit mono output via auto-restarted single-cycle DMA on two ping-pong
 *    halves of a buffer. The IRQ handler (2793:1054, sb_irq_handler) restarts the DMA on
 *    the half just filled and software-mixes up to 16 channels into the other half.
 *  - AdLib: only a raw register write helper (used by the engine-sound code).
 *
 * Channel numbers in the snd_* API are 1-based; the priority table and GUS voices are
 * 0-based (voice = channel - 1).
 */
#include "slicks.h"

/* channel/voice/handle indices are signed bytes (CBW-indexed) like in the original */
#pragma GCC diagnostic ignored "-Wchar-subscripts"

/* ---- hardware constants -------------------------------------------------- */

/* GUS (offsets from the base port g_gus_port, e.g. 0x240) */
#define GUS_MIX_CTRL        0x000   /* mixer control */
#define GUS_VOICE_SEL       0x102   /* 3X2 voice select */
#define GUS_REG_SEL         0x103   /* 3X3 global register select */
#define GUS_DATA_LO         0x104   /* 3X4 16-bit data */
#define GUS_DATA_HI         0x105   /* 3X5 8-bit data */
#define GUS_DRAM_IO         0x107   /* 3X7 DRAM data */

#define GUS_R_VOICE_CTRL    0x00
#define GUS_R_FREQ          0x01
#define GUS_R_START_HI      0x02
#define GUS_R_START_LO      0x03
#define GUS_R_END_HI        0x04
#define GUS_R_END_LO        0x05
#define GUS_R_VOLUME        0x09
#define GUS_R_ADDR_HI       0x0a
#define GUS_R_ADDR_LO       0x0b
#define GUS_R_PAN           0x0c
#define GUS_R_ACTIVE_VOICES 0x0e
#define GUS_R_DRAM_LO       0x43
#define GUS_R_DRAM_HI       0x44
#define GUS_R_RESET         0x4c
#define GUS_R_READ_VCTRL    0x80

/* GUS DRAM sample header (at g_gus_sample_addr[handle]) */
#define GUS_HDR_END         0       /* 24-bit address after the last sample byte */
#define GUS_HDR_LOOP_START  3
#define GUS_HDR_LOOP_END    6
#define GUS_HDR_MODE        9       /* voice control byte (8 = loop, 0x18 = bidirectional loop) */
#define GUS_HDR_SIZE        10

#define GUS_BANK_SIZE_PROBE 0x41eb0L /* bank stride used by the DRAM probe (sic: not 0x40000) */

/* Sound Blaster DSP (g_sb_port is the write/status port = base + 0Ch) */
#define SB_RESET_OFS        (-6)    /* base + 6 */
#define SB_ACK8_OFS         2       /* base + 0Eh: read to acknowledge the 8-bit IRQ */
#define DSP_SET_TIME_CONST  0x40
#define DSP_SPEAKER_ON      0xd1
#define DSP_SPEAKER_OFF     0xd3
#define DSP_DMA8_OUT        0x14    /* 8-bit single-cycle output */
#define DSP_DMA8_IN         0x24
#define DSP_SET_BLOCK_SIZE  0x48
#define DSP_HS_DMA8_OUT     0x91    /* high-speed 8-bit output start */
#define SB_HIGH_SPEED_RATE  0x5622  /* above 22050 Hz the high-speed commands are used */

/* SB mixer buffers */
#define SB_DMA_ALLOC        0x41a   /* bytes allocated for the two halves (and for the mix buffer) */
#define SB_HALF_STRIDE      0x20b   /* second half starts here */
#define SB_HALF_SAMPLES     0x20a   /* samples mixed per IRQ */
#define SB_DMA_COUNT        0x207   /* DMA length - 1 programmed per IRQ (sic: < SB_HALF_SAMPLES) */
#define SB_DETECT_MARK      0x2b

#define PIC_EOI             0x20

#define SB_PROBE_DELAY      0x1770  /* DSP reset hold loop */
#define SB_WAIT_TIMEOUT     30000

/* ---- globals (DS offsets of the original) ---------------------------------- */

byte g_snd_enabled;                     /* DS:1e58 */
byte g_sb_enabled;                      /* DS:1e59 */
uint g_snd_mix_rate = 11025;            /* DS:1e5a */
byte g_snd_master_volume = 100;         /* DS:1e5c */
char g_snd_num_channels = SB_MAX_CHANNELS; /* DS:1e5d */
byte g_fm_enabled = 1;                  /* DS:1e5e */
uint g_snd_next_rate;                   /* DS:1e5f */
i16 g_snd_sample_count;                 /* DS:1e61 */
char g_snd_channel_priority[SND_MAX_VOICES]; /* DS:1e63 */
byte g_gus_present;                     /* DS:1e84 */
i16 g_gus_port = 0x220;                 /* DS:1e85 */
char g_gus_num_banks;                   /* DS:1e87 */
byte g_gus_active_voices = 32;          /* DS:1e88 */
ulong g_gus_bank_free[4];               /* DS:1e89 */

/* DS:1e99 GUS volume curve (copied to the stack by gus_set_volume in the original). The
 * interpolation reads one entry past the end; on the original stack that byte was the
 * local holding the table index, which is always 31 when entry 32 is read. */
static const byte g_gus_volume_curve[33] = {
    0x00, 0xaf, 0xbf, 0xc8, 0xcf, 0xd4, 0xd8, 0xdc, 0xdf, 0xe2, 0xe4, 0xe6, 0xe8, 0xea, 0xec, 0xee,
    0xef, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
    31
};

/* DS:1eb9 GUS output rate for 14..32 active voices (frequency-control divisor) */
static const uint g_gus_voice_rates[19] = {
    44100, 41160, 38587, 36317, 34300, 32494, 30870, 29400, 28063, 26843,
    25725, 24696, 23746, 22866, 22050, 21289, 20580, 19916, 19293
};

i16 g_sb_port = 0x22c;                  /* DS:1edf */
byte g_sb_irq = 7;                      /* DS:1ee1 */
byte g_sb_irq_vector = 0x0f;            /* DS:1ee2 */
byte g_sb_dma = 1;                      /* DS:1ee3 */
byte g_sb_dma_cmd = DSP_DMA8_OUT;       /* DS:1ee4 */
byte g_sb_dma_cmd_a = DSP_DMA8_IN;      /* DS:1ee5 */
byte g_sb_dma_cmd_b = DSP_DMA8_OUT;     /* DS:1ee6 */
byte g_sb_dma_cmd_hs = DSP_HS_DMA8_OUT; /* DS:1ee7 */
byte g_sb_dma_mode = 0x59;              /* DS:1ee8 */
byte g_sb_dma_addr_port = 0x02;         /* DS:1ee9 */
byte g_dma_page_ports[8] = { 0x87, 0x83, 0x81, 0x82, 0x8f, 0x8b, 0x89, 0x8a }; /* DS:1eea */
byte g_sb_pic_mask = 0x80;              /* DS:1ef2 */
byte g_sb_pic_port = 0x20;              /* DS:1ef3 */
static byte g_sb_dma_half;              /* DS:1ef4 DMA buffer half being played (0/1) */
byte *g_sb_volume_table;                /* DS:1ef5 */
SbSample **g_sb_samples;                /* DS:1ef9 */
byte g_snd_load_volume = 0xff;          /* DS:1efd */
DosxIsr g_sb_old_isr;                   /* DS:1efe (.installed = SB IRQ hooked) */
byte g_snd_saved_volume = 100;          /* DS:1f02 */
byte g_snd_paused;                      /* DS:1f03 */
byte g_blaster_cfg_loaded;              /* DS:1f04 */

i16 g_sample_rate[SND_MAX_SAMPLES];     /* DS:646e */
i16 g_voice_sample[SND_MAX_VOICES];     /* DS:64d2 */
ulong g_gus_sample_addr[SND_MAX_SAMPLES]; /* DS:6514 */
ulong g_gus_loop_start;                 /* DS:65dc */
ulong g_gus_loop_end;                   /* DS:65e0 */

/* SB mixer state. The per-channel arrays are indexed by the 1-based channel number
 * (entry 0 unused), as in the original. */
char *g_sb_dma_buf[2];                  /* DS:65e4 the two DMA halves (8-bit unsigned) */
static DosBlock g_sb_dma_block;         /* conventional memory holding g_sb_dma_buf[0..1] */
static i16 *g_sb_mix_buf;               /* DS:65ec 16-bit mix accumulators */
static u16 g_sb_dma_page[2];           /* DS:65f0 DMA page of each half */
static u16 g_sb_dma_offset[2];         /* DS:65f4 DMA offset (low 16 bits of linear address) */
static char *g_sb_chan_pos[SB_MAX_CHANNELS + 1];        /* DS:65f4 sample data start */
static u16 g_sb_chan_length[SB_MAX_CHANNELS + 1];      /* DS:6636 sample length in bytes */
static u16 g_sb_chan_out_total[SB_MAX_CHANNELS + 1];   /* DS:6656 output samples for the whole sample */
static u16 g_sb_chan_src_pos[SB_MAX_CHANNELS + 1];     /* DS:6676 current source byte offset */
static u16 g_sb_chan_out_left[SB_MAX_CHANNELS + 1];    /* DS:6696 output samples still to mix */
static u16 g_sb_chan_ratio[SB_MAX_CHANNELS + 1];       /* DS:66b6 source step per output sample, 8.8 */

/* ---- helpers --------------------------------------------------------------- */

/* PUSHF/CLI ... POPF as in sb_start_dma: dosx_save_flags_cli / dosx_restore_flags (dosx.h) */

static void gus_reg_byte(byte reg, byte value)
{
    outp(g_gus_port + GUS_REG_SEL, reg);
    outp(g_gus_port + GUS_DATA_HI, value);
}

static void gus_reg_word(byte reg, u16 value)
{
    outp(g_gus_port + GUS_REG_SEL, reg);
    outpw(g_gus_port + GUS_DATA_LO, value);
}

/* ---- GUS ---------------------------------------------------------------------- */

/* 2793:000d  write a byte to GUS DRAM (20-bit address) */
void gus_poke(ulong addr, byte value)
{
    outp(g_gus_port + GUS_REG_SEL, GUS_R_DRAM_LO);
    outpw(g_gus_port + GUS_DATA_LO, (uint)addr);
    outp(g_gus_port + GUS_REG_SEL, GUS_R_DRAM_HI);
    outp(g_gus_port + GUS_DATA_HI, (byte)(addr >> 16) & 0x0f);
    outp(g_gus_port + GUS_DRAM_IO, value);
}

/* 2793:0050  read a byte from GUS DRAM */
byte gus_peek(ulong addr)
{
    outp(g_gus_port + GUS_REG_SEL, GUS_R_DRAM_LO);
    outpw(g_gus_port + GUS_DATA_LO, (uint)addr);
    outp(g_gus_port + GUS_REG_SEL, GUS_R_DRAM_HI);
    outp(g_gus_port + GUS_DATA_HI, (byte)(addr >> 16) & 0x0f);
    return (byte)inp(g_gus_port + GUS_DRAM_IO);
}

/* 2793:0090  read a 24-bit little-endian value (a DRAM address) from GUS DRAM */
ulong gus_peek_addr(ulong addr)
{
    ulong value;

    value = gus_peek(addr);
    value += (ulong)gus_peek(addr + 1) << 8;
    value += (ulong)gus_peek(addr + 2) << 16;
    return value;
}

/* 2793:00f2  write a 24-bit little-endian value into GUS DRAM */
void gus_poke_addr(ulong addr, ulong value)
{
    gus_poke(addr, (byte)value);
    gus_poke(addr + 1, (byte)(value >> 8));
    gus_poke(addr + 2, (byte)(value >> 16));
}

/* 2793:0145  select the active GUS voice (written three times as a delay) */
void gus_select_voice(byte voice)
{
    i16 port = g_gus_port + GUS_VOICE_SEL;

    outp(port, voice);
    outp(port, voice);
    outp(port, voice);
}

/* 2793:015c  set a voice's volume (0..255, scaled by the master volume) via the log curve */
void gus_set_volume(char channel, byte volume)
{
    u16 level;
    char index;
    i16 frac;
    u16 gus_vol;

    if (!g_gus_present)
        return;
    level = (u16)((i16)volume * (i16)g_snd_master_volume / 100);
    if (level > 0xff)
        level = 0xff;
    frac = (byte)level & 7;
    index = (char)(level >> 3);
    /* weights are reversed (frac weights the lower entry) - kept as in the original */
    gus_vol = (u16)(((i16)g_gus_volume_curve[index] * frac
                     + (i16)g_gus_volume_curve[index + 1] * (7 - frac)) / 7 << 8);
    gus_select_voice(channel - 1);
    gus_reg_word(GUS_R_VOLUME, gus_vol);
}

/* 2793:0211  set a voice's pan position (0..15) */
void gus_set_pan(char channel, byte pan)
{
    if (g_gus_present) {
        gus_select_voice(channel - 1);
        gus_reg_byte(GUS_R_PAN, pan);
    }
}

/* 2793:023f  program a voice with a sample's addresses/loop points and start it */
void gus_start_voice(i16 sample, char voice, char priority, byte mode)
{
    ulong header;
    ulong addr;

    if (!g_gus_present || sample <= 0)
        return;
    header = g_gus_sample_addr[sample];

    addr = gus_peek_addr(header + GUS_HDR_LOOP_START);
    gus_select_voice(voice);
    /* current position = start of the sample data */
    gus_reg_word(GUS_R_ADDR_HI, (u16)((header + GUS_HDR_SIZE) >> 7) & 0x1fff);
    gus_reg_word(GUS_R_ADDR_LO, (u16)((((u16)header + GUS_HDR_SIZE) & 0x127) << 8)); /* sic: 0x127 */
    /* loop start */
    gus_reg_word(GUS_R_START_HI, (u16)(addr >> 7) & 0x1fff);
    gus_reg_word(GUS_R_START_LO, (u16)(((u16)addr & 0x7f) << 8));
    /* loop end */
    addr = gus_peek_addr(header + GUS_HDR_LOOP_END);
    gus_reg_word(GUS_R_END_HI, (u16)(addr >> 7) & 0x1fff);
    gus_reg_word(GUS_R_END_LO, (u16)(((u16)addr & 0x7f) << 8));
    gus_reg_byte(GUS_R_VOICE_CTRL, mode);
    outp(g_gus_port + GUS_MIX_CTRL, 1);
    gus_reg_byte(GUS_R_RESET, 3);

    g_snd_channel_priority[voice] = priority;
    g_voice_sample[voice] = sample;
}

/* 2793:03c2  stop a voice: set its end address to the sample end and clear loop/IRQ bits */
byte gus_stop_voice(char voice)
{
    i16 sample = g_voice_sample[voice];
    ulong end;
    byte ctrl;

    gus_select_voice(voice);
    end = gus_peek_addr(g_gus_sample_addr[sample] + GUS_HDR_END);
    gus_reg_word(GUS_R_END_HI, (u16)(end >> 7) & 0x1fff);
    gus_reg_word(GUS_R_END_LO, (u16)(((u16)end & 0x7f) << 8));
    outp(g_gus_port + GUS_REG_SEL, GUS_R_READ_VCTRL);
    ctrl = (byte)inp(g_gus_port + GUS_DATA_HI);
    outp(g_gus_port + GUS_REG_SEL, GUS_R_VOICE_CTRL);
    outp(g_gus_port + GUS_DATA_HI, ctrl & 0x61);
    return 1;
}

/* 2793:0463  reset the GUS and initialise all 32 voices */
void gus_reset(void)
{
    char channel;

    if (!g_gus_present)
        return;
    for (channel = 1; channel <= SND_MAX_VOICES; channel++) {
        gus_set_volume(channel, 0);
        gus_set_pan(channel, 7);
        g_snd_channel_priority[channel - 1] = SND_PRIO_FREE;
        gus_select_voice(channel - 1);
        gus_reg_byte(GUS_R_VOICE_CTRL, 2);      /* voice stopped */
    }
    gus_reg_byte(GUS_R_RESET, 1);
    gus_io_delay();     /* 2793:0000, ported in font.c (see notes) */
    gus_reg_byte(GUS_R_RESET, 7);
    gus_reg_byte(GUS_R_ACTIVE_VOICES, (byte)((g_gus_active_voices - 1) | 0xc0));
}

/* 2793:050f  mark voices whose playback has stopped as free */
void gus_poll_voices(void)
{
    char voice;

    if (!g_gus_present)
        return;
    for (voice = 0; voice < (char)g_gus_active_voices; voice++) {
        if (g_snd_channel_priority[voice] != (char)0xff) {
            gus_select_voice(voice);
            outp(g_gus_port + GUS_REG_SEL, GUS_R_READ_VCTRL);
            if (inp(g_gus_port + GUS_DATA_HI) & 1)
                g_snd_channel_priority[voice] = SND_PRIO_FREE;
        }
    }
}

/* 2793:056e  detect a GUS from ULTRASND, probe its DRAM banks and reset it */
void gus_detect(void)
{
    char *env;
    char bank;
    i16 port;

    env = getenv("ULTRASND");
    /* snd_load_blaster_cfg disables the GUS with putenv("ULTRASND="), which removed the
     * variable in Borland's RTL; DJGPP may leave it set to "" - treat that as unset. */
    if (env == NULL || *env == '\0')
        return;
    g_gus_port = (env[1] - '0') * 16 + 0x200;
    for (bank = 0; bank < 4; bank++) {
        gus_poke((long)bank * GUS_BANK_SIZE_PROBE + 10, 0x49);
        if (gus_peek((long)bank * GUS_BANK_SIZE_PROBE + 10) != 0x49)
            break;
        g_gus_num_banks = bank + 1;
    }
    if (g_gus_num_banks > 0) {
        g_gus_present = 1;
        g_sb_enabled = 0;
        g_snd_enabled = 2;
        g_fm_enabled = 0;
        g_snd_num_channels = g_gus_active_voices;
        gus_reset();
        gus_select_voice(0);
        port = g_gus_port + GUS_REG_SEL;
        outp(port, GUS_R_ADDR_HI);
        outpw(g_gus_port + GUS_DATA_LO, 0);
        outp(port, GUS_R_END_HI);
        outpw(g_gus_port + GUS_DATA_LO, 0);
        outp(port, GUS_R_VOICE_CTRL);
        outp(g_gus_port + GUS_DATA_HI, 0);
        outp(g_gus_port + GUS_MIX_CTRL, 1);
        outp(port, GUS_R_RESET);
        outp(g_gus_port + GUS_DATA_HI, 3);
        printf("GUS detected.\n");
    } else {
        g_gus_present = 0;
    }
}

/* 2793:068b  set a voice's playback rate in Hz (frequency control for the active voice count) */
void gus_set_frequency(char channel, uint freq)
{
    u16 index;
    long divisor;
    i16 fc;

    if (!g_gus_present)
        return;
    index = (u16)((i16)(char)g_gus_active_voices - 14);
    if (index > 18)
        index = 0;
    divisor = (long)g_gus_voice_rates[index];
    fc = (i16)((i16)((((long)freq << 9) + (divisor >> 1)) / divisor) << 1);
    gus_select_voice(channel - 1);
    gus_reg_word(GUS_R_FREQ, fc);
}

/* 2793:0729  upload 8-bit unsigned sample data from a file into the emptiest DRAM bank.
 * flags: 1 = stereo (skip every other byte), 2 = loop (g_gus_loop_start/end), 4 = bidirectional.
 * Returns 0 on success, 1 if there is no GUS. */
char gus_upload_sample(FILE *fp, ulong length, i16 rate, byte flags)
{
    long best_free;
    char bank;
    int i;
    ulong header;
    ulong pos;
    long count;

    if (!g_gus_present)
        return 1;

    best_free = 0x3ffffL;
    bank = 0;
    for (i = 0; i < g_gus_num_banks; i++) {
        if ((long)g_gus_bank_free[i] < best_free) {
            best_free = (long)g_gus_bank_free[i];
            bank = (char)i;
        }
    }
    header = g_gus_bank_free[bank] + ((long)bank << 18);
    g_snd_sample_count++;
    g_gus_sample_addr[g_snd_sample_count] = header;
    gus_poke_addr(header + GUS_HDR_LOOP_START, header + GUS_HDR_SIZE);
    gus_poke(header + GUS_HDR_MODE, 0);

    pos = header + GUS_HDR_SIZE;
    for (count = 0; count < (long)length; count++) {
        if (flags & 1)
            fgetc(fp);
        gus_poke(pos++, (byte)(fgetc(fp) - 0x80));
    }
    /* repeat the first sample after the end for the interpolator */
    gus_poke(pos, gus_peek(header + GUS_HDR_SIZE));
    gus_poke_addr(header + GUS_HDR_END, pos);
    gus_poke_addr(header + GUS_HDR_LOOP_END, pos);
    if (flags & 2) {
        gus_poke(header + GUS_HDR_MODE, (flags & 4) ? 0x18 : 0x08);
        gus_poke_addr(header + GUS_HDR_LOOP_START, header + g_gus_loop_start + GUS_HDR_SIZE);
        gus_poke_addr(header + GUS_HDR_LOOP_END, header + g_gus_loop_end + GUS_HDR_SIZE);
    }
    g_gus_bank_free[bank] = (pos + 2) & 0x3ffffL;
    g_sample_rate[g_snd_sample_count] = rate;
    return 0;
}

/* 2793:097f  forget all GUS samples (reset the DRAM allocation pointers) */
void gus_free_all_samples(void)
{
    char bank;

    for (bank = 0; bank < 4; bank++)
        g_gus_bank_free[bank] = 0;
    g_snd_sample_count = 0;
}

/* ---- AdLib ---------------------------------------------------------------------- */

/* 2793:09a3  write an OPL2 register with the usual status-read delays */
void adlib_write(byte reg, byte value)
{
    char i;

    if (!g_fm_enabled)
        return;
    outp(0x388, reg);
    for (i = 0; i < 6; i++)
        inp(0x388);
    outp(0x389, value);
    for (i = 0; i < 36; i++)
        inp(0x388);
}

/* ---- Sound Blaster ---------------------------------------------------------------- */

/* sb_dsp_wait_write and sb_start_dma also run inside the IRQ handler. */

/* 2793:09d7  wait (with timeout) until the DSP accepts a write */
void sb_dsp_wait_write(void)
{
    u16 timeout;

    if (!g_sb_enabled)
        return;
    timeout = SB_WAIT_TIMEOUT;
    while (--timeout != 0) {
        if (!(inp(g_sb_port) & 0x80))
            break;
    }
}

/* 2793:0f97  program the DMA controller for one block and start DSP output */
void sb_start_dma(byte page, u16 offset, u16 length)
{
    unsigned flags = dosx_save_flags_cli();

    if ((char)g_sb_dma < 4) {
        outp(0x0a, g_sb_dma + 4);               /* mask channel */
        outp(0x0c, 0);                          /* clear flip-flop */
        outp(0x0b, g_sb_dma + 0x48);            /* single mode, read */
        outp(g_sb_dma_addr_port, (byte)offset);
        outp(g_sb_dma_addr_port, (byte)(offset >> 8));
        outp((byte)(g_sb_dma_addr_port + 1), (byte)length);
        outp((byte)(g_sb_dma_addr_port + 1), (byte)(length >> 8));
        outp(g_dma_page_ports[g_sb_dma], page);
        outp(0x0a, g_sb_dma);                   /* unmask channel */
    } else {
        /* 16-bit controller; kept as in the original (byte offset, mask value = channel) */
        outp(0xd4, g_sb_dma);
        outp(0xd8, 0);
        outp(0xd6, g_sb_dma + 0x44);
        outp(g_sb_dma_addr_port, (byte)offset);
        outp(g_sb_dma_addr_port, (byte)(offset >> 8));
        outp((byte)(g_sb_dma_addr_port + 2), (byte)length);
        outp((byte)(g_sb_dma_addr_port + 2), (byte)(length >> 8));
        outp(g_dma_page_ports[g_sb_dma], page);
        outp(0xd4, g_sb_dma);
    }
    sb_dsp_wait_write();
    outp(g_sb_port, g_sb_dma_cmd);
    sb_dsp_wait_write();
    outp(g_sb_port, (byte)length);
    sb_dsp_wait_write();
    outp(g_sb_port, (byte)(length >> 8));
    if (g_snd_mix_rate > SB_HIGH_SPEED_RATE) {
        sb_dsp_wait_write();
        sb_dsp_wait_write();
        outp(g_sb_port, g_sb_dma_cmd_hs);
    }
    dosx_restore_flags(flags);
}

/* 2793:1054  SB IRQ: restart DMA on the freshly mixed half, then mix all channels into the
 * other half. Installed by sb_init (protected-mode handler via dosx_isr_install, not
 * chained; it sends the EOI itself); not recognised as a function by Ghidra.
 * All mixer arithmetic is 16-bit (i16 accumulators, u16 counters/8.8 step) as in the original. */
void sb_irq_handler(void)
{
    int voice;
    int channel;
    char more;
    char finished;
    u16 room;
    u16 count;
    u16 step_acc;
    u16 ratio;
    char *src;
    i16 *mix;
    byte *out;
    int i;

    disable();
    sb_start_dma((byte)g_sb_dma_page[g_sb_dma_half], g_sb_dma_offset[g_sb_dma_half],
                 SB_DMA_COUNT);
    g_sb_dma_half ^= 1;
    memset(g_sb_mix_buf, 0, SB_HALF_SAMPLES * sizeof(i16));

    for (voice = 0; voice < g_snd_num_channels; voice++) {
        if (g_snd_channel_priority[voice] == SND_PRIO_FREE)
            continue;
        channel = voice + 1;
        mix = g_sb_mix_buf;
        more = 1;
        room = SB_HALF_SAMPLES - 1;
        while (more > 0) {
            count = g_sb_chan_out_left[channel];
            finished = 0;
            if (count > room) {
                count = room;
                more = 0;
            } else {
                finished = 1;
            }
            src = g_sb_chan_pos[channel] + g_sb_chan_src_pos[channel];
            g_sb_chan_src_pos[channel] += (u16)(((ulong)g_sb_chan_ratio[channel] * count) >> 8);
            g_sb_chan_out_left[channel] -= count;
            room -= count;
            ratio = g_sb_chan_ratio[channel];
            step_acc = 0;
            for (; count > 0; count--) {
                *mix++ += *src;
                step_acc += ratio;
                while (step_acc & 0xff00) {
                    step_acc -= 0x100;
                    src++;
                }
            }
            if (finished) {
                if (g_snd_channel_priority[voice] == SND_PRIO_LOOP) {
                    g_sb_chan_src_pos[channel] = 0;
                    g_sb_chan_out_left[channel] = g_sb_chan_out_total[channel];
                } else {
                    g_snd_channel_priority[voice] = SND_PRIO_FREE;
                    more = 0;
                }
            }
        }
    }

    /* clip to 8 bit unsigned and apply the master volume table */
    out = (byte *)g_sb_dma_buf[g_sb_dma_half];
    mix = g_sb_mix_buf;
    for (i = SB_HALF_SAMPLES - 1; i >= 0; i--) {
        if (*mix < -0x80)
            *out = 0x00;
        else if (*mix > 0x80)
            *out = 0xff;
        else
            *out = (byte)(*mix + 0x80);         /* +0x80 wraps to 0x00 (sic) */
        *out = g_sb_volume_table[*out];
        out++;
        mix++;
    }

    inp(g_sb_port + SB_ACK8_OFS);
    outp(g_sb_pic_port, PIC_EOI);
    enable();
}

/* 2793:09f4  DSP: speaker on */
void sb_speaker_on(void)
{
    if (g_sb_enabled) {
        sb_dsp_wait_write();
        outp(g_sb_port, DSP_SPEAKER_ON);
    }
}

/* 2793:0a07  DSP: speaker off */
void sb_speaker_off(void)
{
    if (g_sb_enabled) {
        sb_dsp_wait_write();
        outp(g_sb_port, DSP_SPEAKER_OFF);
    }
}

/* 2793:0a1a  set the DSP time constant and pick the normal/high-speed output command */
void sb_set_sample_rate(u16 rate)
{
    byte time_const = (byte)(0x100 - (u16)(1000000UL / rate));

    g_sb_dma_cmd_b = DSP_SET_BLOCK_SIZE;
    g_sb_dma_cmd_a = DSP_SET_BLOCK_SIZE;
    if (rate <= SB_HIGH_SPEED_RATE) {
        g_sb_dma_cmd_b = DSP_DMA8_OUT;
        g_sb_dma_cmd_a = DSP_DMA8_IN;
    }
    if (g_sb_dma_cmd_hs == DSP_HS_DMA8_OUT)
        g_sb_dma_cmd = g_sb_dma_cmd_b;
    else
        g_sb_dma_cmd = g_sb_dma_cmd_a;
    sb_dsp_wait_write();
    outp(g_sb_port, DSP_SET_TIME_CONST);
    sb_dsp_wait_write();
    outp(g_sb_port, time_const);
}

/* 2793:0a71  DMA channel reset used at shutdown (not a Ghidra function). 8-bit: mask, clear
 * flip-flop, then write the bare channel number to the mask register (= unmask again);
 * 16-bit: mask, clear flip-flop, write channel & 3 (also unmask). Kept as in the original. */
static void sb_dma_reset(void)
{
    if ((char)g_sb_dma < 4) {
        outp(0x0a, g_sb_dma + 4);
        outp(0x0c, 0);
        outp(0x0a, g_sb_dma);
    } else {
        outp(0xd4, g_sb_dma);
        outp(0xd8, 0);
        outp(0xd4, g_sb_dma & 3);
    }
}

/* 2793:1293  exit routine (#pragma exit 100 in the original): if the SB IRQ handler is
 * installed, silence the DSP, reset DMA, mask the IRQ and restore the old vector; then
 * reset the GUS. Registered with atexit by startup.c. */
void snd_shutdown(void)
{
    i16 port;

    if (g_sb_old_isr.installed) {
        sb_speaker_off();
        sb_dma_reset();
        sb_dsp_wait_write();
        port = g_sb_pic_port + 1;
        outp(port, inp(port) | g_sb_pic_mask);
        dosx_isr_restore(&g_sb_old_isr);     /* also clears .installed */
    }
    gus_reset();
}

/* 2793:127f  reset the DSP (no wait for the 0AAh ready byte) */
void sb_reset_dsp(void)
{
    volatile u16 delay;

    outp(g_sb_port + SB_RESET_OFS, 1);
    for (delay = SB_PROBE_DELAY; --delay != 0; )
        ;
    outp(g_sb_port + SB_RESET_OFS, 0);
}

/* 2793:12e7  parse the BLASTER variable (A/I/D) and derive DMA ports and IRQ vector/PIC */
void sb_parse_blaster_env(void)
{
    char *env;
    char *p;
    i16 i;
    i16 digit;
    byte shift;

    env = getenv("BLASTER");
    if (env != NULL) {
        for (i = 0; env[i] != '\0'; i++) {
            p = env + i;
            switch (*p) {
            case 'A':
            case 'a':
                digit = p[2] - '0';
                if (p[1] == '2' && p[3] == '0' && digit >= 0 && digit <= 9) {
                    g_sb_port = digit * 16 + 0x20c;
                } else {
                    printf("[SB_detect: invalid PORT]\n");
                    g_sb_enabled = 0;
                }
                break;
            case 'D':
            case 'd':
                digit = p[1] - '0';
                if (digit >= 0 && digit < 8) {
                    g_sb_dma = (byte)digit;
                } else {
                    printf("[SB_detect: invalid DMA]\n");
                    g_sb_enabled = 0;
                }
                break;
            case 'I':
            case 'i':
                if (p[2] >= '0' && p[2] <= '5')
                    g_sb_irq = (byte)(p[2] - '0' + 10);     /* I10..I15 */
                else
                    g_sb_irq = (byte)(p[1] - '0');
                if ((char)g_sb_irq > 15) {
                    printf("[SB_detect: invalid IRQ]\n");
                    g_sb_enabled = 0;
                }
                break;
            }
        }
    }

    g_sb_dma_addr_port = (byte)(g_sb_dma << 1);
    if ((char)g_sb_dma >= 4)
        g_sb_dma_addr_port = (byte)(g_sb_dma * 4 + 0xb0);
    if ((char)g_sb_irq > 7) {
        g_sb_irq_vector = (byte)(g_sb_irq + 0x68);
        g_sb_pic_port = 0xa0;
        shift = (byte)(g_sb_irq - 8);
    } else {
        g_sb_irq_vector = (byte)(g_sb_irq + 8);
        shift = g_sb_irq;
    }
    shift &= 0x1f;      /* 8-bit SHL AL,CL */
    g_sb_pic_mask = (shift < 8) ? (byte)(1 << shift) : 0;

    /* sic: tests the mask bit against (IMR == 0), so this practically never triggers */
    if (g_sb_enabled && (g_sb_pic_mask & (inp(g_sb_pic_port + 1) == 0))) {
        printf("[SB_detect: irq already in use]\n");
        g_sb_enabled = 0;
    }
}

/* 2793:147e  set the master volume 0..100 and rebuild the SB volume table */
void snd_set_master_volume(byte volume)
{
    int i;

    if (volume > 100)
        volume = 100;
    g_snd_master_volume = volume;
    if (g_sb_enabled) {
        for (i = 0; i < 0x100; i++)
            g_sb_volume_table[i] = (byte)((i16)(i - 0x80) * (i16)volume / 100 + 0x80);
    }
}

/* 2793:14c2  initialise the sound hardware: GUS or SB (buffers, IRQ, DSP, test transfer).
 * Runs at startup (#pragma startup 100) and again from snd_init; the second run skips the
 * allocations and the vector install, but redoes the DSP setup and test transfer. */
void sb_init(void)
{
    DosBlock tries[4];
    int ntries;
    ulong lin;
    volatile char *mark;
    long deadline;
    byte ok;

    g_sb_enabled = 1;
    gus_detect();
    sb_parse_blaster_env();

    if (g_sb_enabled) {
        if (g_sb_volume_table == NULL) {
            g_sb_samples = malloc((SND_MAX_SAMPLES + 4) * sizeof(SbSample *));
            g_sb_volume_table = malloc(0x100);
            g_sb_mix_buf = malloc(SB_DMA_ALLOC);
            /* The DMA halves must be in conventional memory and must not cross a 64K physical
             * page (the original intended this with a buffer swap whose check never fired).
             * Allocate until a block doesn't cross, then free the rejected ones. */
            g_sb_dma_buf[0] = NULL;
            for (ntries = 0; ntries < 4; ntries++) {
                if (dosx_dos_alloc(SB_DMA_ALLOC, &tries[ntries]) != 0)
                    break;
                lin = (ulong)tries[ntries].seg << 4;
                if ((lin >> 16) == ((lin + SB_DMA_ALLOC - 1) >> 16)) {
                    g_sb_dma_block = tries[ntries];
                    g_sb_dma_buf[0] = g_sb_dma_block.ptr;
                    break;
                }
            }
            while (--ntries >= 0)
                dosx_dos_free(&tries[ntries]);
            if (g_sb_dma_buf[0] == NULL || g_sb_mix_buf == NULL || g_sb_samples == NULL
                || g_sb_volume_table == NULL) {
                printf("[SB_Alloc: out of memory]\n");
                g_sb_enabled = 0;
            } else {
                g_sb_dma_buf[1] = g_sb_dma_buf[0] + SB_HALF_STRIDE;
                memset(g_sb_dma_buf[0], 0, SB_HALF_SAMPLES);
            }
        }
        if (g_sb_enabled) {
            snd_set_master_volume(100);
            /* DMA page / offset = linear address >> 16 / & 0xffff (seg 0-based block) */
            lin = (ulong)g_sb_dma_block.seg << 4;
            g_sb_dma_page[0] = (u16)(lin >> 16);
            g_sb_dma_page[1] = (u16)((lin + SB_HALF_STRIDE) >> 16);
            g_sb_dma_offset[0] = (u16)lin;
            g_sb_dma_offset[1] = (u16)(lin + SB_HALF_STRIDE);
            if (!g_sb_old_isr.installed)
                dosx_isr_install(g_sb_irq_vector, sb_irq_handler, 0, &g_sb_old_isr);
            outp(g_sb_pic_port + 1, inp(g_sb_pic_port + 1) & (byte)~g_sb_pic_mask);
            sb_speaker_off();
            sb_reset_dsp();
            sb_speaker_on();
            g_sb_dma_mode = (byte)(g_sb_dma + 0x58);    /* auto-init, read (never used again) */
            g_sb_dma_cmd_hs = DSP_HS_DMA8_OUT;
            g_sb_dma_cmd = g_sb_dma_cmd_b;
            outp(0x0b, g_sb_dma_mode);
            sb_dsp_wait_write();
            sb_set_sample_rate(g_snd_mix_rate);

            /* play a 2-byte block; the IRQ handler overwrites the marker in the other half */
            g_sb_dma_buf[0][0] = 0x7f;
            g_sb_dma_buf[0][1] = 0x7f;
            g_sb_dma_buf[0][2] = 0x7f;
            g_sb_dma_buf[1][0] = SB_DETECT_MARK;
            sb_start_dma((byte)g_sb_dma_page[0], g_sb_dma_offset[0], 1);

            mark = g_sb_dma_buf[1];
            deadline = (long)BIOS_TICKS + 8;
            ok = 0;
            while ((long)BIOS_TICKS <= deadline) {
                if (*mark != SB_DETECT_MARK) {
                    ok = 1;
                    break;
                }
            }
            g_sb_enabled = ok;
        }
    }
    if (g_sb_enabled) {
        g_snd_enabled = 1;
        printf("[SB detected: %x %d %d]\n", g_sb_port - 0x0c, (int)(char)g_sb_irq,
               (int)(char)g_sb_dma);
    }
}

/* ---- API ---------------------------------------------------------------------------- */

/* 2793:0aa6  clamp the mixing rate and initialise the sound system if enabled */
byte snd_init(u16 mix_rate)
{
    if (g_sb_enabled) {
        if (mix_rate < 4100)
            mix_rate = 4100;
        if (mix_rate > 44100U)
            mix_rate = 44100U;          /* u16 can't exceed 44100 + 21435; kept */
        g_snd_mix_rate = mix_rate;
        sb_init();
    }
    return 0;
}

/* 2793:0ad2  load raw 8-bit unsigned sample data into an SB buffer (signed, volume scaled) or
 * upload it to the GUS. Returns the sample handle, -2 when out of memory/handles, -1 when
 * there is no sound device. */
i16 snd_load_sample_data(FILE *fp, ulong length, i16 rate, byte flags, byte volume)
{
    SbSample *smp;
    char *dst;
    long count;
    i16 value;

    if (flags & 1)
        length = (ulong)((long)length / 2);

    if (g_gus_present) {
        if (gus_upload_sample(fp, length, rate, flags) != 0)
            return -1;
        return g_snd_sample_count;
    }
    if (!g_sb_enabled)
        return -1;

    smp = NULL;
    if (g_snd_sample_count < SND_MAX_SAMPLES) {
        /* sic: unsigned wrap - also allocates when length exceeds the free memory */
        if (farcoreleft() - length > 20000UL)
            smp = malloc(length + 12);    /* flat heap: no 64K limit */
        g_sb_samples[g_snd_sample_count + 1] = smp;
    }
    if (smp == NULL)
        return -2;

    smp->length = length;
    dst = (char *)smp + sizeof(SbSample);
    for (count = 0; count < (long)length; count++) {
        if (flags & 1)
            fgetc(fp);
        value = fgetc(fp) - 0x80;
        if (volume != 0xff)
            value = value * (i16)volume / 0xff;
        *dst++ = (char)value;       /* (the original renormalised dst every 4K here) */
    }
    g_snd_sample_count++;
    g_sample_rate[g_snd_sample_count] = rate;
    return g_snd_sample_count;
}

/* 2793:0c71  open a sound file (via the resource archive), parse its RIFF/WAVE header (or
 * the short 'tS' header) and load it. flags bit 0 = sequential resource open.
 * Returns the sample handle or a negative value. */
i16 snd_load_wav(char *filename, byte flags)
{
    FILE *fp;
    byte saved_sequential;
    byte channels_minus_1 = 0;
    byte valid = 0;
    long riff_end = 0;
    ulong length = 0;
    i16 rate = 0;
    i16 hi;
    u16 lo;
    char c0, c1;
    char tag;
    char i;
    i16 result;

    saved_sequential = g_res_sequential;
    g_res_sequential = flags & 1;
    fp = res_fopen(filename);
    g_res_sequential = saved_sequential;

    c0 = (char)fgetc(fp);
    c1 = (char)fgetc(fp);

    if (c0 == 't' && c1 == 'S') {
        /* 'tS' x LEN2 LEN1 LEN0 [0 VOLUME] RATEHI RATELO */
        fgetc(fp);
        length = (ulong)(u16)fgetc(fp) << 16;
        length += (long)fgetc(fp) << 8;
        length += (long)fgetc(fp);
        hi = fgetc(fp);
        if (hi == 0) {
            g_snd_load_volume = (byte)fgetc(fp);
            hi = fgetc(fp);
        }
        rate = (i16)((hi << 8) + fgetc(fp));
        valid = 1;
    }

    if (c0 == 'R' && c1 == 'I') {
        valid = 1;
        fgetc(fp);                              /* "FF" */
        fgetc(fp);
        riff_end = ftell(fp);                   /* end of file = here + riff size + 4 */
        riff_end += (long)fgetc(fp);
        riff_end += (u16)(fgetc(fp) << 8);
        riff_end += (ulong)(u16)fgetc(fp) << 16;   /* top byte not read */
        riff_end += 4;
        for (i = 0; i < 15; i++)                /* up to the channel count (offset 22) */
            fgetc(fp);
        channels_minus_1 = (byte)(fgetc(fp) - 1);
        fgetc(fp);
        rate = (i16)fgetc(fp);                  /* low word of the sample rate */
        rate += (i16)(fgetc(fp) << 8);
        for (i = 0; i < 13; i++)                /* up to the 4th byte of the next chunk tag */
            fgetc(fp);
        tag = (char)fgetc(fp);
        if (tag == 't') {                       /* "fact" chunk: skip it */
            for (i = 0; i < 12; i++)
                fgetc(fp);
            tag = 'a';
        }
        if (tag != 'a' || channels_minus_1 != 0)
            valid = 0;
        lo = (u16)fgetc(fp);                    /* data size (low 24 bits) */
        lo += (u16)(fgetc(fp) << 8);
        length = (ulong)lo + ((ulong)(u16)fgetc(fp) << 16);
        fgetc(fp);
    }

    if (valid)
        result = snd_load_sample_data(fp, length, rate, channels_minus_1, g_snd_load_volume);
    else
        result = -1;

    if (riff_end == 0)
        g_res_saved_pos = ftell(fp);
    else
        g_res_saved_pos = riff_end;
    fclose(fp);
    return result;
}

/* 2793:171e  set a channel's pan (-128..127 -> 0..15, GUS only) */
void snd_set_channel_pan(char channel, char pan)
{
    if (channel > 0)
        gus_set_pan(channel, (byte)((pan >> 4) + 8));
}

/* 2793:173c  set a channel's playback rate (SB mixer step or GUS frequency) */
void snd_set_channel_freq(char channel, u16 freq)
{
    u16 rate;
    u16 scaled;

    if (channel <= 0)
        return;
    if (g_sb_enabled) {
        rate = (u16)g_sample_rate[g_voice_sample[channel - 1]];
        /* freq * rate / rate - a no-op scaling kept from the original */
        scaled = (u16)((long)((ulong)freq * rate) / (long)rate);
        g_sb_chan_ratio[channel] = (u16)(((long)scaled << 8) / (long)g_snd_mix_rate);
        if (g_sb_chan_ratio[channel] != 0) {
            g_sb_chan_out_total[channel] =
                (u16)(((long)g_sb_chan_length[channel] << 8) / (long)g_sb_chan_ratio[channel]);
            g_sb_chan_out_left[channel] = g_sb_chan_out_total[channel]
                - (u16)(((long)g_sb_chan_src_pos[channel] << 8) / (long)g_sb_chan_ratio[channel]);
        }
    }
    if (g_gus_present)
        gus_set_frequency(channel, freq);
}

/* 2793:1822  set a channel's volume in percent (GUS only) */
void snd_set_channel_volume(char channel, byte percent)
{
    if (channel > 0)
        gus_set_volume(channel, (byte)((i16)percent * 0xff / 100));
}

/* 2793:1846  mute all sound (saves the master volume) */
void snd_pause(void)
{
    char voice;

    if (g_snd_paused)
        return;
    g_snd_saved_volume = g_snd_master_volume;
    snd_set_master_volume(0);
    if (g_gus_present) {
        for (voice = 0; voice < (char)g_gus_active_voices; voice++)
            gus_set_volume(voice + 1, 0xff);
    }
    g_snd_paused = 1;
}

/* 2793:1897  restore the master volume saved by snd_pause */
void snd_resume(void)
{
    char voice;

    if (!g_snd_paused)
        return;
    snd_set_master_volume(g_snd_saved_volume);
    if (g_gus_present) {
        for (voice = 0; voice < (char)g_gus_active_voices; voice++)
            gus_set_volume(voice + 1, 0xff);
    }
    g_snd_paused = 0;
}

/* 2793:18e2  stop a channel; returns 1 if it was playing */
char snd_stop_channel(char channel)
{
    if (channel <= 0 || g_snd_channel_priority[channel - 1] == SND_PRIO_FREE)
        return 0;
    g_snd_channel_priority[channel - 1] = SND_PRIO_FREE;
    if (g_gus_present)
        gus_stop_voice(channel - 1);
    return 1;
}

/* 2793:191c  stop all channels and undo a pause; returns the number stopped.
 * sic: loops over 0..num_channels-1, so channel 0 is a no-op and the last channel is skipped. */
char snd_stop_all(void)
{
    char stopped = 0;
    char channel;

    for (channel = 0; channel < g_snd_num_channels; channel++)
        stopped += snd_stop_channel(channel);
    snd_resume();
    return stopped;
}

/* 2793:1952  free an SB sample buffer and shrink the sample count; 1 = invalid handle */
char snd_free_sample(char handle)
{
    i16 count;

    if (handle <= 0 || handle > g_snd_sample_count)
        return 1;
    if (g_sb_enabled) {
        free(g_sb_samples[handle]);
        g_sb_samples[handle] = NULL;
        for (count = g_snd_sample_count; count > 0; count--) {
            if (g_sb_samples[count] != NULL)
                break;
            g_snd_sample_count = count - 1;
        }
    }
    return 0;
}

/* 2793:19cd  free all samples (SB) or reset the GUS DRAM allocation; 1 = nothing to do */
char snd_free_all_samples(void)
{
    i16 handle;

    if (g_gus_present) {
        gus_free_all_samples();
        return 0;
    }
    if (!g_sb_enabled || g_snd_sample_count == 0)
        return 1;
    for (handle = 0; handle <= g_snd_sample_count; handle++)
        snd_free_sample((char)handle);
    return 0;
}

/* 2793:1a10  play a sample on a free (or lower/equal priority) channel.
 * flags: SND_PLAY_LOOP, SND_PLAY_ONCE. Returns the channel number (1-based) or 0. */
char snd_play_sample(i16 sample, byte flags, char priority)
{
    char channel = 0;
    char voice;
    SbSample *smp;

    if (priority == 0)
        priority = 1;
    if (sample <= 0 || sample > g_snd_sample_count || !g_snd_enabled)
        return 0;

    gus_poll_voices();
    if (flags & SND_PLAY_ONCE) {
        for (voice = 0; voice < g_snd_num_channels; voice++)
            if (g_snd_channel_priority[voice] == priority)
                return 0;
    }
    for (voice = 0; voice < g_snd_num_channels; voice++) {
        if (g_snd_channel_priority[voice] == SND_PRIO_FREE) {
            channel = voice + 1;
            break;
        }
    }
    if (channel == 0) {
        for (voice = 0; voice < g_snd_num_channels; voice++) {
            if (g_snd_channel_priority[voice] <= priority && g_snd_channel_priority[voice] >= 0) {
                channel = voice + 1;
                break;
            }
        }
    }
    if (channel <= 0)
        return 0;

    snd_set_channel_pan(channel, 0);
    g_voice_sample[channel - 1] = sample;
    if (g_snd_next_rate == 0)
        g_snd_next_rate = g_sample_rate[sample];
    snd_set_channel_freq(channel, g_snd_next_rate);
    if (g_gus_present) {
        gus_set_volume(channel, 0xff);
        gus_start_voice(sample, channel - 1, priority, (flags & SND_PLAY_LOOP) ? 8 : 0);
    } else if (g_sb_enabled) {
        smp = g_sb_samples[sample];
        g_sb_chan_pos[channel] = (char *)smp + sizeof(SbSample);
        g_sb_chan_length[channel] = (u16)smp->length;   /* 16-bit: > 64K samples wrap */
        g_sb_chan_src_pos[channel] = 0;
        snd_set_channel_freq(channel, g_snd_next_rate);
        g_sb_chan_out_left[channel] = g_sb_chan_out_total[channel];
    }
    g_snd_next_rate = 0;
    if (flags & SND_PLAY_LOOP)
        g_snd_channel_priority[channel - 1] = SND_PRIO_LOOP;
    else
        g_snd_channel_priority[channel - 1] = priority;
    return channel;
}

/* 2793:1bf4  read blaster.cfg (only if written on this machine: BIOS date checksum) and
 * override the BLASTER/ULTRASND settings. Startup routine (#pragma startup 90 in the
 * original; called from startup.c before sb_init). */
void snd_load_blaster_cfg(void)
{
    FILE *fp;

    fp = fopen("blaster.cfg", "rb");
    if (fp == NULL)
        return;
    if (getw(fp) == bios_date_checksum()) {
        g_sb_enabled = (byte)fgetc(fp);
        if ((char)g_sb_enabled == 0)
            putenv("ULTRASND=");
        g_sb_port = getw(fp);
        g_sb_irq = (byte)fgetc(fp);
        g_sb_dma = (byte)fgetc(fp);
        g_blaster_cfg_loaded = 1;
        printf("[SB: blaster.cfg loaded]\n");
        putenv("BLASTER=");
    }
    fclose(fp);
}
