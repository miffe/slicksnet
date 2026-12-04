/*
 * lang.c - language file loader (original segment 309b).
 * A language file (langN.txt in SLICKS.000) has one string per line; ';' starts a comment
 * and trailing blanks/control characters are stripped. Empty lines are skipped.
 */
#include "slicks.h"

#define LANG_LINE_MAX   200

/* 309b:000d  Load up to max non-empty lines of a language file into strings[] (malloc'd).
   Returns 0 = ok, 1 = file not found, 2 = fewer than max lines. */
i16 load_language_file(const char *filename, char **strings, i16 max)
{
    FILE *fp;
    char line[LANG_LINE_MAX];
    char *copy;
    i16 n;
    i16 i;
    signed char done;   /* 1 = all strings read, -1 = end of file */

    fp = res_fopen((char *)filename);
    if (fp == NULL)
        return 1;

    n = 0;
    done = 0;
    while (!done) {
        if (fgets(line, LANG_LINE_MAX - 1, fp) == NULL) {
            done = -1;
            continue;
        }
        /* cut at ';' (a ';' directly followed by another ';' is skipped over, so ";;x"
           still cuts at the second ';') */
        i = 0;
        while (line[i] != '\0') {
            if (line[i] == ';' && line[i + 1] != ';')
                line[i] = '\0';
            else
                i++;
        }
        /* strip trailing spaces and control characters */
        for (; i >= 0 && (line[i] == ' ' || (uchar)line[i] <= '\r'); i--)
            line[i] = '\0';

        if (line[0] != '\0') {
            copy = malloc(strlen(line) + 1);
            if (copy == NULL)
                fatal_error("Out of memory [lang]");
            strcpy(copy, line);
            strings[n] = copy;
            n++;
            if (n >= max)
                done = 1;
        }
    }
    fclose(fp);
    return done < 0 ? 2 : 0;
}
