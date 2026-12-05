/* spriteio.h - planar sprite loading, transform, rotated/scaled draw, get/set pixel. */
#ifndef SPRITEIO_H
#define SPRITEIO_H

/* sprite_load flags */
#define SPR_SEQUENTIAL  0x01    /* continue reading the archive sequentially */
#define SPR_ALLOC       0x02    /* always allocate a new buffer (ignore *dest) */
#define SPR_LINEAR      0x04    /* store pixels linearly instead of planar */

/* functions (original address) */
i16 sprite_load(const char * filename, void * * dest, uchar flags); /* 2971:0000 */
void * sprite_load_alloc(const char * filename, uchar flags); /* 2971:04cc */
i16 sprite_load_multi(const char * filename, void * * dests, i16 count, uchar flags, char clear_first); /* 29e6:000e */
void sprite_transform(uchar * src, uchar * dst, uchar mode); /* 2aa3:0005 */
void draw_sprite_rotated_scaled(i16 x, i16 y, uchar * sprite, uchar rotation, uchar step, uint page); /* 2acb:000c */
uchar sprite_get_pixel(i16 x, i16 y, uchar * sprite); /* 2af5:000b */
void sprite_set_pixel(i16 x, i16 y, uchar color, uchar * sprite); /* 2af5:0048 */

#endif
