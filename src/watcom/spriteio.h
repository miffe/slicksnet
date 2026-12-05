/* spriteio.h - planar sprite loading, transform, rotated/scaled draw, get/set pixel. */
#ifndef SPRITEIO_H
#define SPRITEIO_H

/* sprite_load flags */
#define SPR_SEQUENTIAL  0x01    /* continue reading the archive sequentially */
#define SPR_ALLOC       0x02    /* always allocate a new buffer (ignore *dest) */
#define SPR_LINEAR      0x04    /* store pixels linearly instead of planar */

/* functions (original address) */
int sprite_load(const char * filename, void * * dest, uchar flags); /* 2971:0000 */
void * sprite_load_alloc(const char * filename, uchar flags); /* 2971:04cc */
int sprite_load_multi(const char * filename, void * * dests, int count, uchar flags, char clear_first); /* 29e6:000e */
void sprite_transform(uchar * src, uchar * dst, uchar mode); /* 2aa3:0005 */
void draw_sprite_rotated_scaled(int x, int y, uchar * sprite, uchar rotation, uchar step, uint page); /* 2acb:000c */
uchar sprite_get_pixel(int x, int y, uchar * sprite); /* 2af5:000b */
void sprite_set_pixel(int x, int y, uchar color, uchar * sprite); /* 2af5:0048 */

#endif
