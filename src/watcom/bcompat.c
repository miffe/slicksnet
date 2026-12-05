/*
 * bcompat.c - implementations of the Borland-only runtime calls listed in bcompat.h.
 */
#include <string.h>
#include "bcompat.h"

unsigned char bc_textattr = 0x07;

/* ---- memory --------------------------------------------------------------- */
/* bcompat.h redirects malloc/free/realloc for game code; use the DOS calls here. */
void *bc_farmalloc(unsigned long size)
{
    unsigned seg;

    if (size == 0 || size > 0xFFFF0UL)
        return NULL;
    if (_dos_allocmem((unsigned)((size + 15) >> 4), &seg) != 0)
        return NULL;
    return MK_FP(seg, 0);
}

void bc_farfree(void *block)
{
    if (block != NULL)
        _dos_freemem(FP_SEG(block));
}

void *bc_farrealloc(void *block, unsigned long size)
{
    unsigned paras, seg, maxsize;
    unsigned oldparas;
    void *nb;

    if (block == NULL)
        return bc_farmalloc(size);
    if (size == 0) {
        bc_farfree(block);
        return NULL;
    }
    paras = (unsigned)((size + 15) >> 4);
    if (_dos_setblock(paras, FP_SEG(block), &maxsize) == 0)
        return block;                           /* resized in place */
    nb = bc_farmalloc(size);
    if (nb == NULL)
        return NULL;
    /* old size from the block's MCB (paragraph before the block) */
    oldparas = *(unsigned __far *)MK_FP(FP_SEG(block) - 1, 3);
    seg = oldparas < paras ? oldparas : paras;
    {
        unsigned char __huge *d = (unsigned char __huge *)nb;
        unsigned char __huge *s = (unsigned char __huge *)block;
        unsigned long n = (unsigned long)seg * 16UL;
        while (n--)
            *d++ = *s++;
    }
    bc_farfree(block);
    return nb;
}

unsigned long farcoreleft(void)
{
    union REGS r;
    r.h.ah = 0x48;              /* DOS allocate: ask for too much, BX returns largest free block */
    r.x.bx = 0xFFFF;
    intdos(&r, &r);
    return (unsigned long)r.x.bx * 16UL;
}

/* ---- date/time -------------------------------------------------------------- */
void getdate(struct date *d)
{
    struct dosdate_t dd;
    _dos_getdate(&dd);
    d->da_year = dd.year;
    d->da_day = (char)dd.day;
    d->da_mon = (char)dd.month;
}

void gettime(struct time *t)
{
    struct dostime_t dt;
    _dos_gettime(&dt);
    t->ti_hour = dt.hour;
    t->ti_min = dt.minute;
    t->ti_sec = dt.second;
    t->ti_hund = dt.hsecond;
}

/* ---- directory search ---------------------------------------------------------- */
/* Borland's ffblk and DOS's DTA have the same layout, so let DOS fill it directly. */
static int bc_find(unsigned char fn, const char *path, struct ffblk *ff, int attrib)
{
    union REGS r;
    struct SREGS s;
    void __far *olddta;

    segread(&s);
    r.h.ah = 0x2F;                              /* get DTA */
    intdosx(&r, &r, &s);
    olddta = MK_FP(s.es, r.x.bx);

    r.h.ah = 0x1A;                              /* set DTA = ff */
    s.ds = FP_SEG(ff);
    r.x.dx = FP_OFF(ff);
    intdosx(&r, &r, &s);

    r.h.ah = fn;
    r.x.cx = (unsigned)attrib;
    s.ds = FP_SEG(path);
    r.x.dx = FP_OFF(path);
    intdosx(&r, &r, &s);
    {
        int err = r.x.cflag ? -1 : 0;
        r.h.ah = 0x1A;                          /* restore DTA */
        s.ds = FP_SEG(olddta);
        r.x.dx = FP_OFF(olddta);
        intdosx(&r, &r, &s);
        return err;
    }
}

int findfirst(const char *path, struct ffblk *ff, int attrib)
{
    return bc_find(0x4E, path, ff, attrib);
}

int findnext(struct ffblk *ff)
{
    return bc_find(0x4F, "", ff, 0);
}

/* ---- text console via BIOS ------------------------------------------------------ */
void gotoxy(int x, int y)
{
    union REGS r;
    r.h.ah = 0x02;
    r.h.bh = 0;
    r.h.dh = (unsigned char)(y - 1);
    r.h.dl = (unsigned char)(x - 1);
    int86(0x10, &r, &r);
}

static void bc_getcursor(int *x, int *y)
{
    union REGS r;
    r.h.ah = 0x03;
    r.h.bh = 0;
    int86(0x10, &r, &r);
    *x = r.h.dl + 1;
    *y = r.h.dh + 1;
}

int wherex(void) { int x, y; bc_getcursor(&x, &y); return x; }
int wherey(void) { int x, y; bc_getcursor(&x, &y); return y; }

void clrscr(void)
{
    union REGS r;
    r.x.ax = 0x0600;            /* scroll window up, 0 = clear */
    r.h.bh = bc_textattr;
    r.x.cx = 0x0000;
    r.x.dx = 0x184F;            /* 80x25 */
    int86(0x10, &r, &r);
    gotoxy(1, 1);
}

void textattr(int attr) { bc_textattr = (unsigned char)attr; }
void textcolor(int c) { bc_textattr = (unsigned char)((bc_textattr & 0xF0) | (c & 0x0F)); }
void textbackground(int c) { bc_textattr = (unsigned char)((bc_textattr & 0x0F) | ((c & 0x07) << 4)); }

/* ---- misc ------------------------------------------------------------------------- */
int getw(FILE *fp)
{
    int lo = fgetc(fp);
    int hi;
    if (lo == EOF) return EOF;
    hi = fgetc(fp);
    if (hi == EOF) return EOF;
    return lo | (hi << 8);
}
