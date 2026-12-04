/* xmsimg.h - XMS image store (original segments 2ea1, 2f8e, 2ff2). */
#ifndef XMSIMG_H
#define XMSIMG_H

/* Slots are numbered from 1 (0 = none). Directory and counters live in xms.c
 * (g_xms_store_handle, g_xms_slot_count, g_xms_max_slots, g_xms_store_write_ofs). */

/* functions (original address) */
i16 xms_store_converted_image(byte * img, char mode); /* 2ea1:000b */
i16 xms_copy_image_converted(i16 slot, char mode); /* 2ea1:0161 */
byte xms_store_reserve(ulong bytes); /* 2f8e:0016 */
void xms_image_get_size(i16 slot, i16 * w, i16 * h); /* 2f8e:00c4 w,h are far pointers */
i16 xms_save_screen_rect(i16 x, i16 y, i16 w, uint h); /* 2f8e:0118 */
i16 xms_put_image(i16 slot, i16 x, i16 y, i16 src_x, i16 src_y, i16 src_x2, i16 src_y2, uint page); /* 2f8e:0267 */
i16 xms_free_slots_from(i16 slot); /* 2f8e:03c6 (no callers) */
i16 xms_load_image_file(char * filename, char mode); /* 2f8e:0491 */
i16 xms_get_image(byte * dst, i16 slot); /* 2f8e:05b0 */
i16 xms_draw_image(i16 slot, i16 x, i16 y, uint page); /* 2ff2:000a returns 1 for a bad slot */

#endif
