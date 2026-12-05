/* help.h - in-game help viewer (original segment 2afd). */
#ifndef HELP_H
#define HELP_H

/* globals owned by help.c (DS offset in original) */
extern signed char g_22a1; /* DS:22a1 keyboard ISR mode: <0 = keys go to the BIOS (getch), 0 = game handling */

/* functions (original address) */
void help_init(const char *helpfile, void *font); /* 2afd:0006 */
void help_copy_link_name(char *dst, const char *src, int maxlen); /* 2afd:002c */
void help_decode_markup(char *text); /* 2afd:0063 */
int help_skip_tag(const char *text, int pos); /* 2afd:010f */
int help_parse_number(const char *text, int pos, int *out); /* 2afd:0134 */
int help_draw_text_segment(char *text, int len, int x, int y, int link_id); /* 2afd:0186 */
int help_draw_line(char *line, int y); /* 2afd:024f */
void help_load_page(const char *filename, long offset); /* 2afd:06a8 */
void help_render_page(int subpage); /* 2afd:079d */
void help_index_putc(uchar b); /* 2afd:0901 */
void help_index_add_entry(char type, FILE *fp); /* 2afd:0918 */
void help_build_index(const char *filename); /* 2afd:0a52 */
int help_find_topic(const char *name, long *offset, int *subpage, int *link); /* 2afd:0c0c */
int help_show(const char *topic); /* 2afd:0da5 */

#endif
