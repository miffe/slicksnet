/*
 * xms.c - XMS (eXtended Memory Specification) driver wrappers (original segment 2f7c).
 *
 * The driver entry point is obtained with INT 2Fh AX=4310h by xms_init (a Borland
 * "#pragma startup" routine in the original, see notes/engine.md) and called as a far
 * procedure with the function number in AH and the arguments in registers.
 */
#include "slicks.h"

/* XMS driver function numbers (AH) */
#define XMS_GET_VERSION     0x00
#define XMS_QUERY_FREE      0x08
#define XMS_ALLOC_EMB       0x09
#define XMS_FREE_EMB        0x0A
#define XMS_MOVE_EMB        0x0B
#define XMS_REALLOC_EMB     0x0F

/* ---- globals owned by this module --------------------------------------- */
byte g_xms_present = 0;                 /* DS:22c6 */
byte g_xms_error = 0;                   /* DS:22c8 last XMS error code (BL) */
int g_xms_max_slots = 1000;             /* DS:22ca */
int g_xms_slot_count = 0;               /* DS:22cc */
long g_xms_store_capacity = 0;          /* DS:22ce */
ulong g_xms_store_write_ofs = 0;        /* DS:22d2 */
XmsDriver g_xms_driver;                 /* DS:6f84 */
uint g_xms_store_size_kb;               /* DS:6f88 */
uint g_xms_store_handle;                /* DS:6f8a */

/* results of XMS function 00h, stored by xms_init but never read by the game */
static byte s_xms_hma_exists;           /* DS:22c7 (DL) */
static byte s_xms_version_lo;           /* DS:6f82 (AL, minor XMS version) */
static byte s_xms_revision_lo;          /* DS:6f83 (BL, minor driver revision) */

/* 2f7c:0006  Detect the XMS driver (INT 2Fh AX=4300h/4310h) and get its version. */
void xms_init(void)
{
    XmsDriver drv = 0;
    byte installed = 0, ver = 0, rev = 0, hma = 0;

    _asm {
        mov     ax, 4300h
        int     2Fh
        mov     installed, al
    }
    if (installed != 0x80)
        return;
    g_xms_present = 1;
    _asm {
        mov     ax, 4310h
        int     2Fh
        mov     word ptr drv, bx
        mov     word ptr drv+2, es
    }
    g_xms_driver = drv;
    _asm {
        mov     ah, XMS_GET_VERSION
        call    dword ptr drv
        mov     ver, al
        mov     rev, bl
        mov     hma, dl
    }
    s_xms_version_lo = ver;
    s_xms_revision_lo = rev;
    s_xms_hma_exists = hma;
}

/* 2f7c:0033  XMS 08h: size of the largest free extended-memory block in KB (0 without XMS). */
uint xms_query_free(void)
{
    XmsDriver drv = g_xms_driver;
    uint largest_kb = 0;
    byte err = 0;

    if (!g_xms_present)
        return 0;
    _asm {
        mov     ah, XMS_QUERY_FREE
        call    dword ptr drv
        mov     largest_kb, ax
        mov     err, bl
    }
    g_xms_error = err;
    return largest_kb;
}

/* 2f7c:0048  XMS 09h: allocate an extended-memory block; returns its handle or 0. */
uint xms_alloc(uint size_kb)
{
    XmsDriver drv = g_xms_driver;
    uint handle = 0;
    byte err = 0;

    if (!g_xms_present)
        return 0;
    _asm {
        mov     ah, XMS_ALLOC_EMB
        mov     dx, size_kb
        call    dword ptr drv
        mov     handle, dx
        mov     err, bl
    }
    g_xms_error = err;
    return handle;
}

/* 2f7c:0066  XMS 0Fh: resize an extended-memory block; nonzero on success. */
int xms_realloc(uint handle, uint size_kb)
{
    XmsDriver drv = g_xms_driver;
    int ok = 0;
    byte err = 0;

    if (!g_xms_present)
        return 0;
    _asm {
        mov     ah, XMS_REALLOC_EMB
        mov     bx, size_kb
        mov     dx, handle
        call    dword ptr drv
        mov     ok, ax
        mov     err, bl
    }
    g_xms_error = err;
    return ok;
}

/* 2f7c:008a  XMS 0Ah: free an extended-memory block; returns AL (2 without XMS). */
byte xms_free(uint handle)
{
    XmsDriver drv = g_xms_driver;
    byte result = 0;

    if (!g_xms_present)
        return 2;
    _asm {
        mov     ah, XMS_FREE_EMB
        mov     dx, handle
        call    dword ptr drv
        mov     result, al
    }
    /* the original stores AL (not BL) as the error code here */
    g_xms_error = result;
    return result;
}

/* 2f7c:00a4  XMS 0Bh: move a block described by an XMS move structure; AL = 1 on success. */
bool xms_move_raw(XmsMove *move)
{
    XmsDriver drv = g_xms_driver;
    byte ok = 0;

    if (!g_xms_present)
        return 0;   /* original returns whatever AL held; only reached via xms_move */
    _asm {
        push    si
        push    ds
        mov     ax, ds
        mov     es, ax
        mov     ah, XMS_MOVE_EMB
        mov     al, 0
        lds     si, move
        call    dword ptr drv
        pop     ds
        pop     si
        mov     ok, al
    }
    return ok;
}

/* 2f7c:00c4  Copy 'length' bytes (rounded up to even) between XMS handles / real-mode
 * memory (handle 0 = offset is a seg:off far pointer). Returns 0 without XMS. */
bool xms_move(ulong length, uint src_handle, ulong src_offset, uint dst_handle, ulong dst_offset)
{
    XmsMove mv;

    if (!g_xms_present)
        return 0;
    if (length & 1)
        length++;
    mv.length = length;
    mv.src_handle = src_handle;
    mv.src_offset = src_offset;
    mv.dst_handle = dst_handle;
    mv.dst_offset = dst_offset;
    return xms_move_raw(&mv);
}
