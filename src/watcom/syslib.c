/*
 * syslib.c - small system helpers: critical-error handler (2963), international toupper
 * (29c0), EXE image size (29c4), far realloc + file lists (2d02/2d08), fatal error
 * (3060) and video reset (3094).
 */
#include "slicks.h"

/* DOS critical-error codes (low byte of DI in the INT 24h handler) */
#define CRIT_WRITE_PROTECT  0x00
#define CRIT_NOT_READY      0x02
#define CRIT_WRITE_FAULT    0x0a
#define CRIT_READ_FAULT     0x0b
#define CRIT_GENERAL        0x0c

/* DOS error codes handed back to the failing call */
#define DOSERR_FILE_NOT_FOUND   2
#define DOSERR_PATH_NOT_FOUND   3

#define EXE_PAGE_SHIFT      9       /* 512-byte pages */
#define FILE_LIST_GROW      100     /* buffer grows in steps of 100 bytes */
#define FILE_LIST_ENTRY     9       /* 8.0 name + NUL (strip_ext) */

#pragma off (check_stack)
/* 2963:0008 - INT 24h handler (via harderr): never asks "Abort, Retry, Fail?", the failing
 * DOS call just returns an error: "path not found" for disk errors such as write protect /
 * not ready / read-write faults, "file not found" for everything else.
 * The Watcom RTL calls the handler with register arguments, hence __watcall. */
static int __watcall __far critical_error_handler(unsigned deverr, unsigned errcode,
                                                  unsigned __far *devhdr)
{
    (void)devhdr;
    if (!(deverr & 0x8000)) {           /* disk error */
        switch (errcode & 0xff) {
        case CRIT_WRITE_PROTECT:
        case CRIT_NOT_READY:
        case CRIT_WRITE_FAULT:
        case CRIT_READ_FAULT:
        case CRIT_GENERAL:
            _hardretn(DOSERR_PATH_NOT_FOUND);
            break;
        default:
            _hardretn(DOSERR_FILE_NOT_FOUND);
            break;
        }
    } else {
        _hardretn(DOSERR_FILE_NOT_FOUND);
    }
    return _HARDERR_ABORT;              /* not reached */
}
#pragma pop (check_stack)

/* 2963:0042 - install the critical-error handler. */
void install_critical_error_handler(void)
{
    _harderr((int (__far *)(unsigned, unsigned, unsigned __far *))critical_error_handler);
}

/* 29c0:000a - upper-case a-z and the CP437 Nordic letters a-ring, a-umlaut, o-umlaut, e-acute. */
uchar char_toupper_intl(uchar c)
{
    if (c >= 'a' && c <= 'z')
        return c ^ 0x20;
    switch (c) {
    case 0x86: return 0x8f;     /* a-ring   -> A-ring   */
    case 0x84: return 0x8e;     /* a-umlaut -> A-umlaut */
    case 0x94: return 0x99;     /* o-umlaut -> O-umlaut */
    case 0x82: return 0x90;     /* e-acute  -> E-acute  */
    }
    return c;
}

/* 29c4:0008 - load-image size of an MZ executable (where data appended to it starts):
 * (pages - 1) * 512 + bytes in last page. 0 if the file is missing or not an EXE. */
long exe_get_image_size(const char *filename)
{
    FILE *fp;
    uint last_page_bytes, pages;
    long size;

    fp = fopen(filename, "rb");
    if (fp == NULL)
        return 0;
    if (fgetc(fp) != 'M' || fgetc(fp) != 'Z') {
        fclose(fp);
        return 0;
    }
    last_page_bytes = fgetc(fp);
    last_page_bytes += fgetc(fp) << 8;
    pages = fgetc(fp);
    pages += fgetc(fp) << 8;
    /* 16-bit (pages - 1) zero-extended, then shifted as a long */
    size = ((long)(uint)(pages - 1) << EXE_PAGE_SHIFT) + (long)last_page_bytes;
    fclose(fp);
    return size;
}

/* 2d02:0002 - *pptr = *pptr ? farrealloc(*pptr, size) : farmalloc(size).
 * Returns 1 if the allocation failed (*pptr is then NULL). */
bool far_realloc_ptr(void **pptr, ulong size)
{
    void *p;

    if (*pptr == NULL)
        p = farmalloc(size);
    else
        p = farrealloc(*pptr, size);
    *pptr = p;
    return p == NULL;
}

/* 2d08:0008 - collect file names matching pattern (normal files only) into a growing
 * buffer of fixed-size NUL-terminated entries: 13 bytes ("NAME.EXT"), or 9 bytes with the
 * extension stripped. Stops after max files. Returns the count and stores the buffer in
 * *list (left untouched and 0 returned on out of memory). */
int build_file_list(const char *pattern, char **list, char strip_ext, int max)
{
    struct ffblk ff;
    char *buf = NULL;
    int buf_size = 0;
    int used = 0;
    int count = 0;
    signed char name_len;
    signed char i;
    char done;
    char ended;

    name_len = strip_ext ? 8 : 12;
    done = (char)findfirst(pattern, &ff, 0);
    while (!done) {
        if (strip_ext) {
            for (i = 0; i < name_len; i++)
                if (ff.ff_name[i] == '.')
                    ff.ff_name[i] = '\0';
        }
        /* clear everything after the first NUL */
        ended = 0;
        for (i = 0; i < 13; i++) {
            if (ff.ff_name[i] == '\0')
                ended = 1;
            else if (ended)
                ff.ff_name[i] = '\0';
        }
        if (used + name_len >= buf_size) {
            buf_size += FILE_LIST_GROW;
            if (far_realloc_ptr((void **)&buf, (long)buf_size))
                return 0;
        }
        for (i = 0; i < name_len; i++)
            buf[used++] = ff.ff_name[i];
        buf[used++] = '\0';

        done = (char)findnext(&ff);
        count++;
        if (count >= max)
            done = 1;
    }
    *list = buf;
    return count;
}

/* 2d08:013d - address of entry index in a 9-byte-per-entry name list (offset-only
 * far pointer arithmetic, as in the original). */
char *file_list_entry(char *list, int index)
{
    return list + index * FILE_LIST_ENTRY;
}

/* 3060:000e - switch back to text mode 3 if necessary, print msg and exit(1). */
void fatal_error(const char *msg)
{
    union REGS r;

    r.h.ah = 0x0f;                      /* get video mode */
    int86(0x10, &r, &r);
    if (r.h.al != 3) {
        r.x.ax = 0x0003;                /* set text mode 3 */
        int86(0x10, &r, &r);
    }
    printf("%s\n", msg);
    exit(1);
}

/* 3094:000c - black palette, clear VGA and text memory, wait, then set the Mode X video mode
 * and double buffering. */
void gfx_reset_mode(int mode, int width)
{
    uint i;

    for (i = 0; i < 256; i++)
        vga_set_palette_entry((uchar)i, 0, 0, 0);
    outp(0x3c4, 2);                     /* sequencer index: map mask (value left as is) */
    memset(MK_FP(0xa000, 0), 0, 0xffff);
    memset(MK_FP(0xb800, 0), 0, 13000);
    delay_ms(500);
    x_set_mode(mode, width);
    x_set_doublebuffer(g_x_logical_height);
}
