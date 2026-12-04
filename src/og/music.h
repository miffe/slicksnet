/* music.h - background music (segment 2aee): one looping WAV sample. */
#ifndef MUSIC_H
#define MUSIC_H

/* globals owned by music.c (DS offset in original) */
extern int g_music_sample; /* DS:2084 sample handle of the looping music track (0 = none) */
extern char g_music_channel; /* DS:69ec channel the music plays on */

/* functions (original address) */
void music_stop(void); /* 2aee:0003 */
char music_load_play(char *filename, uchar volume); /* 2aee:0025 */

#endif
