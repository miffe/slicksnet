/* resfile.h - resource archive (SLICKS.000) file access, segment 265a. */
#ifndef RESFILE_H
#define RESFILE_H

/* globals owned by resfile.c (DS offset in original) */
extern int g_res_dir_count; /* DS:1d9c archive entry count (-1 initially, 0 if the archive is invalid) */
extern long g_res_archive_base; /* DS:1d9e file offset of archive header (EXE image size if appended) */
extern long g_res_saved_pos; /* DS:1da2 saved file position for '+'/'=' opens; -1 = none */
extern int g_res_seq_index; /* DS:1da6 sequential directory index for empty-name opens */
extern byte g_res_sequential; /* DS:1da8 if set, plain opens continue at saved position */
extern char g_res_archive_name[70]; /* DS:1da9 archive file name */

/* functions (original address) */
FILE * res_fopen(const char * name); /* 265a:0006 */
long res_init_archive(const char * name); /* 265a:0460 */

#endif
