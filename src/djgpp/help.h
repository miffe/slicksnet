/* help.h - in-game help viewer (original segment 2afd). */
#ifndef HELP_H
#define HELP_H

/* globals owned by help.c (DS offset in original) */
extern signed char g_22a1; /* DS:22a1 keyboard ISR mode: <0 = keys go to the BIOS (getch), 0 = game handling */

/* functions (original address) */
void help_init(const char *helpfile, void *font); /* 2afd:0006 */
void help_copy_link_name(char *dst, const char *src, i16 maxlen); /* 2afd:002c */
void help_decode_markup(char *text); /* 2afd:0063 */
i16 help_skip_tag(const char *text, i16 pos); /* 2afd:010f */
i16 help_parse_number(const char *text, i16 pos, i16 *out); /* 2afd:0134 */
i16 help_draw_text_segment(char *text, i16 len, i16 x, i16 y, i16 link_id); /* 2afd:0186 */
i16 help_draw_line(char *line, i16 y); /* 2afd:024f */
void help_load_page(const char *filename, long offset); /* 2afd:06a8 */
void help_render_page(i16 subpage); /* 2afd:079d */
void help_index_putc(uchar b); /* 2afd:0901 */
void help_index_add_entry(char type, FILE *fp); /* 2afd:0918 */
void help_build_index(const char *filename); /* 2afd:0a52 */
i16 help_find_topic(const char *name, long *offset, i16 *subpage, i16 *link); /* 2afd:0c0c */
i16 help_show(const char *topic); /* 2afd:0da5 */

#endif
