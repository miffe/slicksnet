/*
 * Toolchain smoke test. Will be replaced by the reconstructed main()
 * (original: 1413:aee6, see re/functions.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <malloc.h>

int main(int argc, char *argv[])
{
    void __far *p;

    (void)argv;
    printf("Slicks 'N' Slide / SPP edition  1.30D\n");
    printf("Copyright (C) 1993-1997  Timo Kauppinen\n");
    printf("[Open Watcom build - toolchain test]\n");

    p = _fmalloc(32000u);
    printf("argc=%d, far alloc %s, sizeof(int)=%u, sizeof(void far *)=%u\n",
           argc, p ? "ok" : "FAILED", (unsigned)sizeof(int), (unsigned)sizeof(p));
    _ffree(p);
    return 0;
}
