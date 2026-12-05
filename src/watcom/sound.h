/* sound.h - sound driver (segment 2793): Gravis UltraSound, Sound Blaster (DMA + IRQ software
 * mixer), AdLib register writes, WAV loading and the sample/channel API.
 *
 * Channels are 1-based in the public API (snd_*); GUS voices / priority slots are 0-based
 * (voice = channel - 1). Sample handles are 1..g_snd_sample_count. */
#ifndef SOUND_H
#define SOUND_H

#define SND_MAX_SAMPLES     50      /* sample handle limit (tables sized 50) */
#define SND_MAX_VOICES      32      /* GUS voices / priority slots */
#define SB_MAX_CHANNELS     16      /* SB mixer channels (g_snd_num_channels default) */

#define SND_PRIO_FREE       0       /* g_snd_channel_priority: voice free */
#define SND_PRIO_LOOP       ((char)0xfe)  /* g_snd_channel_priority: looping sample */

/* snd_play_sample flags */
#define SND_PLAY_LOOP       0x01    /* loop the sample */
#define SND_PLAY_ONCE       0x02    /* don't start if a voice with the same priority is playing */

/* globals owned by sound.c (DS offset in original) */
extern byte g_snd_enabled; /* DS:1e58 nonzero = sound on (1 = SB, 2 = GUS) */
extern byte g_sb_enabled; /* DS:1e59 */
extern uint g_snd_mix_rate; /* DS:1e5a 4100..44100 */
extern byte g_snd_master_volume; /* DS:1e5c 0..100 */
extern char g_snd_num_channels; /* DS:1e5d */
extern byte g_fm_enabled; /* DS:1e5e */
extern uint g_snd_next_rate; /* DS:1e5f rate override for the next snd_play_sample (0 = sample's own rate) */
extern int g_snd_sample_count; /* DS:1e61 */
extern char g_snd_channel_priority[SND_MAX_VOICES]; /* DS:1e63 per voice (channel-1); 0 = free, 0xfe = looping */
extern byte g_gus_present; /* DS:1e84 */
extern int g_gus_port; /* DS:1e85 */
extern char g_gus_num_banks; /* DS:1e87 256K DRAM banks found (1..4) */
extern byte g_gus_active_voices; /* DS:1e88 */
extern ulong g_gus_bank_free[4]; /* DS:1e89 next free DRAM address per bank */
extern int g_sb_port; /* DS:1edf DSP write/status port = base + 0Ch */
extern byte g_sb_irq; /* DS:1ee1 */
extern byte g_sb_irq_vector; /* DS:1ee2 */
extern byte g_sb_dma; /* DS:1ee3 */
extern byte g_sb_dma_cmd; /* DS:1ee4 DSP output command in use */
extern byte g_sb_dma_cmd_a; /* DS:1ee5 */
extern byte g_sb_dma_cmd_b; /* DS:1ee6 */
extern byte g_sb_dma_cmd_hs; /* DS:1ee7 high-speed start command sent after the block size (0x91) */
extern byte g_sb_dma_mode; /* DS:1ee8 DMA mode byte written to port 0Bh by sb_init */
extern byte g_sb_dma_addr_port; /* DS:1ee9 */
extern byte g_dma_page_ports[8]; /* DS:1eea DMA page register port per channel */
extern byte g_sb_pic_mask; /* DS:1ef2 */
extern byte g_sb_pic_port; /* DS:1ef3 0x20 or 0xa0 */
extern byte *g_sb_volume_table; /* DS:1ef5 256-entry 8-bit volume lookup */
extern SbSample **g_sb_samples; /* DS:1ef9 sample buffer table indexed by handle */
extern byte g_snd_load_volume; /* DS:1efd volume scale applied when loading samples (0xff = none) */
extern void (__interrupt __far *g_sb_old_isr)(void); /* DS:1efe previous handler of the SB IRQ vector */
extern byte g_snd_saved_volume; /* DS:1f02 */
extern byte g_snd_paused; /* DS:1f03 */
extern byte g_blaster_cfg_loaded; /* DS:1f04 */
extern int g_sample_rate[SND_MAX_SAMPLES]; /* DS:646e playback rate per sample handle */
extern int g_voice_sample[SND_MAX_VOICES]; /* DS:64d2 sample playing on voice (channel-1) */
extern ulong g_gus_sample_addr[SND_MAX_SAMPLES]; /* DS:6514 GUS DRAM address of each sample header */
extern ulong g_gus_loop_start; /* DS:65dc */
extern ulong g_gus_loop_end; /* DS:65e0 */

/* functions (original address) */
void gus_poke(ulong addr, byte value); /* 2793:000d */
byte gus_peek(ulong addr); /* 2793:0050 */
ulong gus_peek_addr(ulong addr); /* 2793:0090 */
void gus_poke_addr(ulong addr, ulong value); /* 2793:00f2 */
void gus_select_voice(byte voice); /* 2793:0145 */
void gus_set_volume(char channel, byte volume); /* 2793:015c */
void gus_set_pan(char channel, byte pan); /* 2793:0211 */
void gus_start_voice(int sample, char voice, char priority, byte mode); /* 2793:023f */
byte gus_stop_voice(char voice); /* 2793:03c2 */
void gus_reset(void); /* 2793:0463 */
void gus_poll_voices(void); /* 2793:050f */
void gus_detect(void); /* 2793:056e */
void gus_set_frequency(char channel, uint freq); /* 2793:068b */
char gus_upload_sample(FILE *fp, ulong length, int rate, byte flags); /* 2793:0729 */
void gus_free_all_samples(void); /* 2793:097f */
void adlib_write(byte reg, byte value); /* 2793:09a3 */
void sb_dsp_wait_write(void); /* 2793:09d7 */
void sb_speaker_on(void); /* 2793:09f4 */
void sb_speaker_off(void); /* 2793:0a07 */
void sb_set_sample_rate(uint rate); /* 2793:0a1a */
byte snd_init(uint mix_rate); /* 2793:0aa6 */
int snd_load_sample_data(FILE *fp, ulong length, int rate, byte flags, byte volume); /* 2793:0ad2 */
int snd_load_wav(char *filename, byte flags); /* 2793:0c71 */
void sb_start_dma(byte page, uint offset, uint length); /* 2793:0f97 */
void __interrupt __far sb_irq_handler(void); /* 2793:1054 */
void sb_reset_dsp(void); /* 2793:127f */
extern char *g_sb_dma_buf[2]; /* DS:65e4 the two SB DMA buffer halves (F3 debug view in race.c) */
void snd_shutdown(void); /* 2793:1293 exit routine (atexit, see startup.c) */
void sb_parse_blaster_env(void); /* 2793:12e7 */
void snd_set_master_volume(byte volume); /* 2793:147e */
void sb_init(void); /* 2793:14c2 also a startup routine (prio 100) */
void snd_set_channel_pan(char channel, char pan); /* 2793:171e */
void snd_set_channel_freq(char channel, uint freq); /* 2793:173c */
void snd_set_channel_volume(char channel, byte percent); /* 2793:1822 */
void snd_pause(void); /* 2793:1846 */
void snd_resume(void); /* 2793:1897 */
char snd_stop_channel(char channel); /* 2793:18e2 */
char snd_stop_all(void); /* 2793:191c */
char snd_free_sample(char handle); /* 2793:1952 */
char snd_free_all_samples(void); /* 2793:19cd */
char snd_play_sample(int sample, byte flags, char priority); /* 2793:1a10 */
void snd_load_blaster_cfg(void); /* 2793:1bf4 startup routine (prio 90) */

#endif
