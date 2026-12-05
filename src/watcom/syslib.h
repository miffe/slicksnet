/* syslib.h - critical-error handler, file lists, fatal error, misc (segments 2963..3094). */
#ifndef SYSLIB_H
#define SYSLIB_H

/* functions (original address) */
void install_critical_error_handler(void); /* 2963:0042 */
uchar char_toupper_intl(uchar c); /* 29c0:000a */
long exe_get_image_size(const char * filename); /* 29c4:0008 */
bool far_realloc_ptr(void * * pptr, ulong size); /* 2d02:0002 */
int build_file_list(const char * pattern, char * * list, char strip_ext, int max); /* 2d08:0008 */
char * file_list_entry(char * list, int index); /* 2d08:013d */
void fatal_error(const char * msg); /* 3060:000e */
void gfx_reset_mode(int mode, int width); /* 3094:000c */

#endif
