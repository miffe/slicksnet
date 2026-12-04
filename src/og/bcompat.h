/*
 * bcompat.h - Borland C++ 3.x runtime functions/types used by the original game that
 * Open Watcom's C library doesn't provide (or provides under another name).
 * Only what the game actually calls. Implementations in bcompat.c.
 */
#ifndef BCOMPAT_H
#define BCOMPAT_H

#include <stdio.h>
#include <dos.h>
#include <i86.h>
#include <conio.h>
#include <malloc.h>

/* ---- heap: Borland large-model semantics --------------------------------
 * Borland's malloc/farmalloc returned normalized, paragraph-aligned far pointers
 * (tiny offset) and farmalloc could allocate more than 64K. Game code relies on
 * both (pointer arithmetic within a block, DMA address math, big buffers), while
 * Watcom's _fmalloc takes a 16-bit size and returns arbitrary offsets.
 * So all game allocations come straight from DOS memory (offset 0).
 * The Watcom C library itself keeps using its own heap internally. */
void *bc_farmalloc(unsigned long size);
void  bc_farfree(void *block);
void *bc_farrealloc(void *block, unsigned long size);
unsigned long farcoreleft(void);            /* largest free DOS block in bytes */
#define farmalloc(n)        bc_farmalloc((unsigned long)(n))
#define farfree(p)          bc_farfree(p)
#define farrealloc(p, n)    bc_farrealloc((p), (unsigned long)(n))
#undef  malloc
#undef  free
#undef  realloc
#define malloc(n)           bc_farmalloc((unsigned long)(unsigned)(n))
#define free(p)             bc_farfree(p)
#define realloc(p, n)       bc_farrealloc((p), (unsigned long)(unsigned)(n))
#define setmem(p, n, c)     memset((p), (c), (n))

/* ---- port I/O (Borland dos.h names) -------------------------------------- */
#define inportb(p)          ((unsigned char)inp(p))
#define outportb(p, v)      outp((p), (v))
#define inport(p)           inpw(p)
#define outport(p, v)       outpw((p), (v))

/* ---- interrupt vectors ---------------------------------------------------- */
typedef void (__interrupt __far *isr_t)(void);
#define getvect(n)          _dos_getvect(n)
#define setvect(n, h)       _dos_setvect((n), (h))

/* ---- date/time ------------------------------------------------------------ */
struct date { int da_year; char da_day; char da_mon; };
struct time { unsigned char ti_min, ti_hour, ti_hund, ti_sec; };
typedef struct date date;
typedef struct time dostime;
void getdate(struct date *d);
void gettime(struct time *t);

/* ---- directory search ------------------------------------------------------ */
struct ffblk {
    char     ff_reserved[21];
    char     ff_attrib;
    unsigned ff_ftime;
    unsigned ff_fdate;
    long     ff_fsize;
    char     ff_name[13];
};
typedef struct ffblk ffblk;
#ifndef FA_RDONLY
#define FA_RDONLY  0x01
#define FA_HIDDEN  0x02
#define FA_SYSTEM  0x04
#define FA_LABEL   0x08
#define FA_DIREC   0x10
#define FA_ARCH    0x20
#endif
int findfirst(const char *path, struct ffblk *ff, int attrib);
int findnext(struct ffblk *ff);

/* ---- text-mode console (conio) ---------------------------------------------- */
void gotoxy(int x, int y);                  /* 1-based like Borland */
int  wherex(void);
int  wherey(void);
void clrscr(void);
void textattr(int attr);
void textcolor(int c);
void textbackground(int c);
extern unsigned char bc_textattr;           /* current attribute used by clrscr/cputs */

/* ---- misc --------------------------------------------------------------------- */
int  getw(FILE *fp);                        /* reads a little-endian 16-bit word */
#define bc_sleep(s)         sleep(s)
/* sound()/nosound()/delay() come from Watcom's i86.h with the same semantics */

#endif
