/* screenshot.h - BMP screenshots (SCREEN00.BMP). */
#ifndef SCREENSHOT_H
#define SCREENSHOT_H

/* globals owned by screenshot.c (DS offset in original) */
extern BmpHeader g_bmp_header; /* DS:1df3 */

/* functions (original address) */
int save_bmp_screenshot(const char * filename); /* 2709:0007 */
int take_screenshot(const char * name_prefix); /* 2709:011f */

#endif
