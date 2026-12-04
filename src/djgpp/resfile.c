/*
 * resfile.c - data file access through the resource archive (segment 265a).
 *
 * All game data lives in SLICKS.000, an archive with a 5-byte header ('M','F',0x1a,
 * entry count big-endian) followed by 19-byte directory entries (15-char name, 1 unused
 * byte, 24-bit big-endian offset relative to the archive start). The archive may also be
 * appended to an .EXE, in which case its base is the EXE load-image size.
 *
 * res_fopen() name syntax:
 *   "FILE"           plain fopen (if g_res_sequential is set: continue at g_res_saved_pos)
 *   "ARCHIVE/"       opens/initialises the archive and returns the next entry in order
 *   "ARCHIVE/ENTRY"  opens the archive, seeks to ENTRY (case-insensitive, '?' wildcard)
 *   "/ENTRY", "/"    same, using the archive opened before
 *   "+NAME"          plain file: seek to g_res_saved_pos (then reset it to -1)
 *   "=NAME"          archive entry: only remember its position in g_res_saved_pos, return NULL
 *   ""               next archive entry (g_res_saved_pos if >= 0, else sequential index)
 */
#include "slicks.h"

#define RES_MAGIC0          'M'
#define RES_MAGIC1          'F'
#define RES_MAGIC2          0x1a
#define RES_NAME_LEN        15                              /* ResArchiveDirEntry.name */
#define RES_ENTRY_SIZE      ((int)sizeof(ResArchiveDirEntry))   /* 19 */
#define RES_HEADER_SIZE     ((long)sizeof(ResArchiveHeader))    /* 5 */
#define RES_OFFSET_FIELD    (RES_HEADER_SIZE + RES_NAME_LEN + 1) /* offset of entry 0's offset */

i16  g_res_dir_count = -1;          /* DS:1d9c archive entry count; <= 0 = archive not read */
long g_res_archive_base;            /* DS:1d9e file offset of the archive header */
long g_res_saved_pos = -1;          /* DS:1da2 */
i16  g_res_seq_index;               /* DS:1da6 */
byte g_res_sequential;              /* DS:1da8 */
char g_res_archive_name[70];        /* DS:1da9 */

/* Reads a 24-bit big-endian offset (high byte of the long stays 0). */
static long read_offset24(FILE *fp)
{
    uchar b[4];

    b[3] = 0;
    b[2] = (uchar)fgetc(fp);
    b[1] = (uchar)fgetc(fp);
    b[0] = (uchar)fgetc(fp);
    return (long)b[0] | ((long)b[1] << 8) | ((long)b[2] << 16) | ((long)b[3] << 24);
}

static char upcase_ascii(char c)
{
    if (c >= 'a' && c <= 'z')
        c -= 'a' - 'A';
    return c;
}

/* 265a:0006 - open a data file directly or from the resource archive (see top of file). */
FILE *res_fopen(const char *name)
{
    signed char entry_pos = 0;  /* 0 = plain file, -1 = "next entry", n = entry name at name[n] */
    signed char mode = 0;       /* 1 = '+' (seek to saved pos), -1 = '=' (remember pos only) */
    const char *entry = name;
    FILE *fp;
    long offset;
    char ent_name[RES_NAME_LEN + 1];
    i16 i, j;
    bool match;

    if (*name == '\0') {
        entry_pos = -1;
    } else {
        signed char k;

        if (*name == '+') {
            name++;
            mode = 1;
        } else if (*name == '=') {
            name++;
            mode = -1;
        }
        for (k = 0; name[k] != '\0'; k++) {
            if (name[k] == '/') {
                entry_pos = k + 1;
                break;
            }
        }
        entry = name + entry_pos;
        if (g_res_sequential && entry_pos == 0)
            mode = 1;
    }

    if (entry_pos == 0) {
        /* plain file */
        fp = fopen(name, "rb");
        if (mode > 0) {
            if (fp != NULL)     /* original called fseek even on NULL */
                fseek(fp, g_res_saved_pos, SEEK_SET);
            g_res_saved_pos = -1;
        }
        return fp;
    }

    if (g_res_dir_count <= 0) {
        /* archive not initialised yet: needs "ARCHIVE/..." */
        if (entry_pos <= 1)
            return NULL;
        i = 0;
        if (name[0] != '\0') {
            do {
                g_res_archive_name[i] = name[i];
                i++;
            } while (name[i] != '\0' && name[i] != '/');
            g_res_archive_name[i] = '\0';
            /* "*.EXE/": the archive is appended to an executable */
            if (name[i - 4] == '.' &&
                (name[i - 2] == 'X' || name[i - 2] == 'x') &&
                (name[i - 1] == 'E' || name[i - 1] == 'e'))
                g_res_archive_base = exe_get_image_size(name);
        }
        g_res_dir_count = 0;
        fp = fopen(g_res_archive_name, "rb");
        if (fp != NULL) {
            fseek(fp, g_res_archive_base, SEEK_SET);
            if (fgetc(fp) != RES_MAGIC0 || fgetc(fp) != RES_MAGIC1 || fgetc(fp) != RES_MAGIC2) {
                fclose(fp);
                return NULL;
            }
            i = (i16)(fgetc(fp) << 8);
            g_res_dir_count = (i16)(i + (uchar)fgetc(fp));
            fclose(fp);
        }
        /* (original also called fclose(NULL) when the open failed) */
    }

    fp = fopen(g_res_archive_name, "rb");
    if (fp == NULL)
        return NULL;

    if (*entry == '\0') {
        /* next entry: the remembered position, else the sequential directory index */
        if (g_res_saved_pos >= 0) {
            offset = g_res_saved_pos;
            g_res_saved_pos = -1;
        } else {
            fseek(fp, g_res_archive_base + (long)(i16)(g_res_seq_index * RES_ENTRY_SIZE)
                      + RES_OFFSET_FIELD, SEEK_SET);
            offset = read_offset24(fp);
        }
        g_res_seq_index++;
        if (g_res_seq_index > g_res_dir_count)
            g_res_seq_index = 0;
        /* note: a saved position is relative to the file start, but base is added again */
        fseek(fp, g_res_archive_base + offset, SEEK_SET);
        return fp;
    }

    /* search the directory for the entry name */
    fseek(fp, g_res_archive_base + RES_HEADER_SIZE, SEEK_SET);
    ent_name[RES_NAME_LEN] = '\0';
    for (i = 0; i < g_res_dir_count; i++) {
        for (j = 0; j < RES_NAME_LEN; j++)
            ent_name[j] = upcase_ascii((char)fgetc(fp));
        fgetc(fp);                              /* unused byte */
        offset = read_offset24(fp);

        match = 1;
        for (j = 0; j < RES_NAME_LEN; j++) {
            char c = upcase_ascii(entry[j]);

            if (ent_name[j] != c && c != '?') {
                match = 0;
                break;
            }
            if (entry[j] == '\0')
                break;
        }
        if (match) {
            if (mode < 0) {
                g_res_saved_pos = g_res_archive_base + offset;
                break;                          /* '=': remember only, return NULL */
            }
            fseek(fp, g_res_archive_base + offset, SEEK_SET);
            return fp;
        }
    }
    fclose(fp);
    return NULL;
}

/* 265a:0460 - open the archive (e.g. "SLICKS.000/") to read its directory; returns the
 * position of the first entry. */
long res_init_archive(const char *name)
{
    FILE *fp;
    long pos;

    fp = res_fopen(name);
    if (fp == NULL)             /* original: ftell/fclose on NULL (garbage, no crash) */
        return -1L;
    pos = ftell(fp);
    fclose(fp);
    return pos;
}
