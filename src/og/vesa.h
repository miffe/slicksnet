/* vesa.h - VESA mode setup / banks, SVGA start image PCX. */
#ifndef VESA_H
#define VESA_H

/* functions (original address) */
void vesa_next_bank(void); /* 264d:0017 */
int vesa_init_mode(int vesa_mode, byte * info_buf); /* 264d:0037 */
int pcx_show_svga(const char * filename); /* 3063:000c */

#endif
