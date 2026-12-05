/*
 * blaster.c - BIOS date checksum (original segment 2703). blaster.cfg / slicks.cfg store
 * this value so a config written on another machine is rejected.
 */
#include "slicks.h"

/* 2703:000d  hash the three digit pairs of the BIOS date: sum of (pair value << 4*i),
 * computed in 16 bits like the original */
i16 bios_date_checksum(void)
{
    const char *date = plat_bios_date()  /* "MM/DD/YY" */;
    i16 sum = 0;
    char i;
    i16 idx;
    i16 pair;

    for (i = 0; i < 3; i++) {
        idx = i * 3;
        pair = (i16)((date[idx] - '0') * 10 + date[idx + 1] - '0');
        sum = (i16)(sum + (i16)(pair << (byte)(i << 2)));
    }
    return sum;
}
