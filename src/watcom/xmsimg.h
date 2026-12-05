/* xmsimg.h - XMS image store (original segments 2ea1, 2f8e, 2ff2). */
#ifndef XMSIMG_H
#define XMSIMG_H

/* Slots are numbered from 1 (0 = none). Directory and counters live in xms.c
 * (g_xms_store_handle, g_xms_slot_count, g_xms_max_slots, g_xms_store_write_ofs). */

/* functions (original address) */
int xms_store_converted_image(byte * img, char mode); /* 2ea1:000b */
int xms_copy_image_converted(int slot, char mode); /* 2ea1:0161 */
byte xms_store_reserve(ulong bytes); /* 2f8e:0016 */
void xms_image_get_size(int slot, int * w, int * h); /* 2f8e:00c4 w,h are far pointers */
int xms_save_screen_rect(int x, int y, int w, uint h); /* 2f8e:0118 */
int xms_put_image(int slot, int x, int y, int src_x, int src_y, int src_x2, int src_y2, uint page); /* 2f8e:0267 */
int xms_free_slots_from(int slot); /* 2f8e:03c6 (no callers) */
int xms_load_image_file(char * filename, char mode); /* 2f8e:0491 */
int xms_get_image(byte * dst, int slot); /* 2f8e:05b0 */
int xms_draw_image(int slot, int x, int y, uint page); /* 2ff2:000a returns 1 for a bad slot */

#endif
