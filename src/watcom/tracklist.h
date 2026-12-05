/* tracklist.h - track playlist, track select menu, SLICKS.TRK (front package) */
#ifndef TRACKLIST_H
#define TRACKLIST_H

/* globals owned by tracklist.c (DS offset in original) */
extern int *g_playlist; /* DS:05ca track playlist (count = g_settings.playlist_count) */
extern GameSettings g_settings; /* DS:144c */
extern char *g_track_names; /* DS:4648 (far ptr, was g_4648/g_464a) track file list, 9 bytes per name (file_list_entry) */
extern int g_track_count; /* DS:464c (was g_464c) number of tracks */
/* old generated names */
#define g_464c g_track_count
#define g_4648 FP_OFF(g_track_names)
#define g_464a FP_SEG(g_track_names)

/* functions (original address) */
int tracklist_find(int track); /* 1fcc:0396 */
void tracklist_add(int track); /* 1fcc:03c3 */
void tracklist_remove(int track); /* 1fcc:041a */
void tracklist_toggle(int track); /* 1fcc:0466 */
void tracklist_select_all(void); /* 1fcc:0487 */
void tracklist_shuffle(void); /* 1fcc:04b5 */
int scan_tracks(char *pattern); /* 1fcc:3e7f */
void sort_track_names(void); /* 1fcc:40df */
int tracklist_file_read(int index, char **names_out); /* 1fcc:4d85 */
char tracklist_file_write(int del_index, char *new_name); /* 1fcc:4f80 */
char tracklist_menu(int x, int y); /* 1fcc:51ba */
/* not in the Ghidra function list (found in unanalysed code): */
char track_info_screen(int track, char animate); /* 1fcc:00d4 */
char track_select_menu(void); /* 1fcc:0510 */

#endif
