/*
 * music.c - background music (original segment 2aee). The "music" is a single WAV
 * sample played in a loop on one sound channel.
 */
#include "slicks.h"

int g_music_sample;         /* DS:2084 sample handle of the looping music track (0 = none) */
char g_music_channel;       /* DS:69ec channel it plays on */

/* 2aee:0003  stop and free the current music sample */
void music_stop(void)
{
    if (g_music_sample != 0) {
        snd_stop_channel(g_music_channel);
        snd_free_sample((char)g_music_sample);
        g_music_sample = 0;
    }
}

/* 2aee:0025  if no music is loaded, load filename and start it looping at volume*2.5
 * (volume 0..100 -> load scale 0..250). Returns the sample handle (low byte). */
char music_load_play(char *filename, uchar volume)
{
    if (g_music_sample <= 0) {
        show_busy_icon(1);
        music_stop();
        g_snd_load_volume = (byte)((int)volume * 5 / 2);
        g_music_sample = snd_load_wav(filename, 0);
        g_music_channel = snd_play_sample(g_music_sample, SND_PLAY_LOOP, 1);
        show_busy_icon(0);
    }
    return (char)g_music_sample;
}
