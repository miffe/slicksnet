/*
 * blaster.c - BIOS date checksum (original segment 2703). blaster.cfg / slicks.cfg store
 * this value so a config written on another machine is rejected.
 */
#include "slicks.h"

#define BIOS_DATE_SEG   0xf000
#define BIOS_DATE_OFF   0xfff5  /* "MM/DD/YY" */

/* 2703:000d  hash the three digit pairs of the BIOS date: sum of (pair value << 4*i) */
int bios_date_checksum(void)
{
    const char __far *date = MK_FP(BIOS_DATE_SEG, BIOS_DATE_OFF);
    int sum = 0;
    char i;
    int idx;
    int pair;

    for (i = 0; i < 3; i++) {
        idx = i * 3;
        pair = (date[idx] - '0') * 10 + date[idx + 1] - '0';
        sum += pair << (byte)(i << 2);
    }
    return sum;
}
