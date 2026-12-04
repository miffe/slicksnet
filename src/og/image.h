/* image.h - BE word I/O, PCX decoding, 16-bit hicolor images, z-masked sprites, bevel panel. */
#ifndef IMAGE_H
#define IMAGE_H

/* load_image16 flags */
#define IMG16_SEQUENTIAL    0x01    /* continue reading the archive sequentially */
#define IMG16_CACHE         0x02    /* convert to a planar sprite on first draw (format B3) */

/* functions (original address) */
int fread_word_be(FILE * fp); /* 2c45:0002 */
void fwrite_word_be(int value, FILE * fp); /* 2c45:002e */
byte * pcx_decode_body(FILE * fp, char nplanes); /* 2c4a:00de */
byte * pcx_load_sprite(const char * filename); /* 2c4a:051a */
Image16 * load_image16(const char * filename, byte flags); /* 2ca2:0009 */
void put_image16(int x, int y, Image16 * img, uint page); /* 2ca2:01ae */
void draw_sprite_zmasked(int x, int y, byte * sprite, byte depth, byte * zbuf, char direct, uint page); /* 2cdf:0006 */
void draw_bevel_panel(int x, int y, int w, int h, signed char r, signed char g, signed char b, uint page); /* 2cec:0003 */

#endif
