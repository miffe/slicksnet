/*
 * syslib.c - small system helpers: critical-error handler (2963), international toupper
 * (29c0), EXE image size (29c4), far realloc + file lists (2d02/2d08), fatal error
 * (3060) and video reset (3094). (The critical-error handler is a no-op in the SDL port.)
 */
#include "slicks.h"

/* DOS critical-error codes (low byte of DI in the INT 24h handler) */
#define CRIT_WRITE_PROTECT  0x00
#define CRIT_NOT_READY      0x02
#define CRIT_WRITE_FAULT    0x0a
#define CRIT_READ_FAULT     0x0b
#define CRIT_GENERAL        0x0c

#define EXE_PAGE_SHIFT      9       /* 512-byte pages */
#define EXE_PAGE_SIZE       512
#define COFF_I386_MAGIC     0x014c  /* DJGPP COFF image after the stub */
#define COFF_FILEHDR_SIZE   20
#define COFF_SCNHDR_SIZE    40
#define COFF_SYMENT_SIZE    18
#define FILE_LIST_GROW      100     /* buffer grows in steps of 100 bytes */
#define FILE_LIST_ENTRY     9       /* 8.0 name + NUL (strip_ext) */

/* 2963:0008 - INT 24h handler (via Borland harderr) in the original: it never asked
 * "Abort, Retry, Fail?"; the failing DOS call just returned an error ("path not found" for
 * write protect / not ready / read-write faults, "file not found" for everything else
 * via hardretn). Callers only test for failure.
 *
 * SDL port: there is no DOS and no hardware error: file calls just fail with an errno, which
 * is what the callers test. The function is kept (called at startup) and does nothing. */
void install_critical_error_handler(void)
{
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

/* Little-endian reads for the EXE header parsing below. */
static u16 read_le16(FILE *fp)
{
    u16 v = (u16)fgetc(fp);

    return (u16)(v + ((u16)fgetc(fp) << 8));
}

static u32 read_le32(FILE *fp)
{
    u32 v = read_le16(fp);

    return v + ((u32)read_le16(fp) << 16);
}

/* port: end of a DJGPP COFF image that starts at file offset base (after the MZ stub):
 * the furthest section data, symbol table and string table. 0 if there is no COFF image. */
static i32 coff_image_end(FILE *fp, i32 base)
{
    u16 nsections, opt_size;
    u32 symptr, nsyms, end = 0;
    u16 i;

    if (fseek(fp, base, SEEK_SET) != 0 || read_le16(fp) != COFF_I386_MAGIC)
        return 0;
    nsections = read_le16(fp);
    read_le32(fp);                              /* time stamp */
    symptr = read_le32(fp);
    nsyms = read_le32(fp);
    opt_size = read_le16(fp);
    for (i = 0; i < nsections; i++) {
        u32 size, scnptr;

        fseek(fp, base + COFF_FILEHDR_SIZE + opt_size + (i32)i * COFF_SCNHDR_SIZE + 16,
              SEEK_SET);
        size = read_le32(fp);
        scnptr = read_le32(fp);
        if (scnptr != 0 && scnptr + size > end)
            end = scnptr + size;
    }
    if (symptr != 0) {
        u32 sym_end = symptr + nsyms * COFF_SYMENT_SIZE;

        fseek(fp, base + (i32)sym_end, SEEK_SET);
        sym_end += read_le32(fp);               /* string table size (includes itself) */
        if (sym_end > end)
            end = sym_end;
    }
    return base + (i32)end;
}

/* 29c4:0008 - load-image size of an MZ executable (where data appended to it starts):
 * (pages - 1) * 512 + bytes in last page. 0 if the file is missing or not an EXE.
 * Only used by res_fopen for archives appended to an EXE ("NAME.EXE/entry"); the game itself
 * opens "SLICKS.000/", so this is not reached with the original data.
 * port: a DJGPP executable is a 2 KB MZ stub followed by a COFF image; the MZ header only
 * describes the stub. If a COFF image follows the stub, the end of the COFF image is
 * returned instead, so data appended to a DJGPP EXE is found. Plain MZ files keep the
 * original formula (including its ignoring of the "last page bytes = 0" rule). */
i32 exe_get_image_size(const char *filename)
{
    FILE *fp;
    u16 last_page_bytes, pages;
    i32 size, stub_size, coff_end;

    fp = fopen(filename, "rb");
    if (fp == NULL)
        return 0;
    if (fgetc(fp) != 'M' || fgetc(fp) != 'Z') {
        fclose(fp);
        return 0;
    }
    last_page_bytes = read_le16(fp);
    pages = read_le16(fp);
    /* 16-bit (pages - 1) zero-extended, then shifted as a i32 */
    size = ((i32)(u16)(pages - 1) << EXE_PAGE_SHIFT) + (i32)last_page_bytes;

    /* port: DJGPP stub + COFF (the stub has last_page_bytes = 0, i.e. full pages) */
    stub_size = ((i32)(u16)(pages - (last_page_bytes != 0)) << EXE_PAGE_SHIFT)
                + (i32)last_page_bytes;
    coff_end = coff_image_end(fp, stub_size);
    if (coff_end != 0)
        size = coff_end;
    fclose(fp);
    return size;
}

/* 2d02:0002 - *pptr = *pptr ? farrealloc(*pptr, size) : farmalloc(size).
 * Returns 1 if the allocation failed (*pptr is then NULL). */
byte far_realloc_ptr(void **pptr, u32 size)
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
i16 build_file_list(const char *pattern, char **list, char strip_ext, i16 max)
{
    struct ffblk ff;
    char *buf = NULL;
    i16 buf_size = 0;
    i16 used = 0;
    i16 count = 0;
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
            if (far_realloc_ptr((void **)&buf, (i32)buf_size))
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
char *file_list_entry(char *list, i16 index)
{
    return list + (u16)(index * FILE_LIST_ENTRY);  /* 16-bit offset arithmetic */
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
void gfx_reset_mode(i16 mode, i16 width)
{
    u16 i;

    for (i = 0; i < 256; i++)
        vga_set_palette_entry((uchar)i, 0, 0, 0);
    outp(0x3c4, 2);                     /* sequencer index: map mask (value left as is) */
    vga_fill(0, 0, 0xffff);             /* port: through the emulated VGA write logic (map mask) */
    memset(TEXT_MEM, 0, 13000);
    delay_ms(500);
    x_set_mode(mode, width);
    x_set_doublebuffer(g_x_logical_height);
}
