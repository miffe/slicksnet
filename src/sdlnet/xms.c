/*
 * xms.c - XMS (eXtended Memory Specification) wrappers (original segment 2f7c).
 *
 * SDL port: the extended-memory blocks (EMBs) are emulated with ordinary heap memory. The API,
 * the handle/error-code conventions and the semantics of the XMS functions the game uses (00h,
 * 08h, 09h, 0Ah, 0Bh, 0Fh) are kept:
 *   - handles are nonzero 16-bit values that look like HIMEM.SYS handles (never small numbers,
 *     so help_show's xms_free(<image slot>) keeps failing harmlessly with A2h, as it did);
 *   - xms_move()/xms_move_raw() move between two EMBs only. The original's "handle 0 =
 *     conventional memory, offset = seg:off pointer" can't carry a 64-bit pointer, so moves
 *     to/from memory are done with the added xms_read() / xms_write() (pointer + EMB offset);
 *   - g_xms_error gets the XMS error code (BL) like the original.
 * The emulated pool is EMU_POOL_KB in total.
 */
#include "slicks.h"

/* XMS error codes (BL) */
#define XMS_ERR_OUT_OF_MEMORY   0xA0    /* all extended memory is allocated */
#define XMS_ERR_NO_HANDLES      0xA1    /* all available handles are allocated */
#define XMS_ERR_BAD_HANDLE      0xA2    /* invalid handle */
#define XMS_ERR_BAD_SRC_HANDLE  0xA3
#define XMS_ERR_BAD_SRC_OFFSET  0xA4
#define XMS_ERR_BAD_DST_HANDLE  0xA5
#define XMS_ERR_BAD_DST_OFFSET  0xA6
#define XMS_ERR_BAD_LENGTH      0xA7

/* emulation parameters */
#define EMU_MAX_HANDLES     32          /* HIMEM.SYS default (/NUMHANDLES=32) */
#define EMU_HANDLE_BASE     0x4C10u     /* handle of slot i = base + i * step (HIMEM-like values) */
#define EMU_HANDLE_STEP     10u
#define EMU_POOL_KB         16384u      /* total emulated extended memory (a 16 MB machine) */

typedef struct {
    byte *mem;          /* NULL = handle not allocated */
    u32 size;         /* block size in bytes (size_kb * 1024) */
    uint size_kb;
} EmuBlock;

static EmuBlock s_blocks[EMU_MAX_HANDLES];
static u32 s_used_kb;                 /* sum of the allocated block sizes */

/* ---- globals owned by this module --------------------------------------- */
byte g_xms_present = 0;                 /* DS:22c6 */
byte g_xms_error = 0;                   /* DS:22c8 last XMS error code (BL) */
i16 g_xms_max_slots = 1000;             /* DS:22ca */
i16 g_xms_slot_count = 0;               /* DS:22cc */
i32 g_xms_store_capacity = 0;          /* DS:22ce */
u32 g_xms_store_write_ofs = 0;        /* DS:22d2 */
uint g_xms_store_size_kb;               /* DS:6f88 */
uint g_xms_store_handle;                /* DS:6f8a */

/* block of an XMS handle, NULL if the handle is invalid */
static EmuBlock *emu_block(uint handle)
{
    uint i;

    if (handle < EMU_HANDLE_BASE || (handle - EMU_HANDLE_BASE) % EMU_HANDLE_STEP != 0)
        return NULL;
    i = (handle - EMU_HANDLE_BASE) / EMU_HANDLE_STEP;
    if (i >= EMU_MAX_HANDLES || s_blocks[i].mem == NULL)
        return NULL;
    return &s_blocks[i];
}

/* largest block that could be allocated now, in KB */
static uint emu_largest_free_kb(void)
{
    return (uint)(EMU_POOL_KB - s_used_kb);
}

/* resolve a move address in an EMB (bounds-checked); handle 0 is not supported (see above) */
static byte *emu_move_addr(uint handle, u32 offset, u32 length, byte err_handle,
                           byte err_offset)
{
    EmuBlock *blk;

    blk = emu_block(handle);
    if (blk == NULL) {
        g_xms_error = err_handle;
        return NULL;
    }
    if (offset > blk->size) {
        g_xms_error = err_offset;
        return NULL;
    }
    if (length > blk->size - offset) {
        g_xms_error = XMS_ERR_BAD_LENGTH;
        return NULL;
    }
    return blk->mem + offset;
}

/* 2f7c:0006  Detect the XMS driver. The original did INT 2Fh AX=4300h/4310h and XMS 00h (the
 * version info it stored was never read); the emulation is always present. */
void xms_init(void)
{
    g_xms_present = 1;
}

/* 2f7c:0033  XMS 08h: size of the largest free extended-memory block in KB (0 without XMS). */
uint xms_query_free(void)
{
    uint largest_kb;

    if (!g_xms_present)
        return 0;
    largest_kb = emu_largest_free_kb();
    g_xms_error = largest_kb == 0 ? XMS_ERR_OUT_OF_MEMORY : 0;
    return largest_kb;
}

/* 2f7c:0048  XMS 09h: allocate an extended-memory block; returns its handle or 0. */
uint xms_alloc(uint size_kb)
{
    uint i;
    byte *mem;

    if (!g_xms_present)
        return 0;
    for (i = 0; i < EMU_MAX_HANDLES; i++) {
        if (s_blocks[i].mem == NULL)
            break;
    }
    if (i == EMU_MAX_HANDLES) {
        g_xms_error = XMS_ERR_NO_HANDLES;
        return 0;
    }
    if (size_kb > emu_largest_free_kb()
        || (mem = calloc(size_kb != 0 ? (size_t)size_kb << 10 : 1, 1)) == NULL) {
        g_xms_error = XMS_ERR_OUT_OF_MEMORY;
        return 0;
    }
    s_blocks[i].mem = mem;
    s_blocks[i].size = (u32)size_kb << 10;
    s_blocks[i].size_kb = size_kb;
    s_used_kb += size_kb;
    g_xms_error = 0;
    return (uint)(EMU_HANDLE_BASE + i * EMU_HANDLE_STEP);
}

/* 2f7c:0066  XMS 0Fh: resize an extended-memory block (contents kept); nonzero on success. */
i16 xms_realloc(uint handle, uint size_kb)
{
    EmuBlock *blk;
    byte *mem;

    if (!g_xms_present)
        return 0;
    blk = emu_block(handle);
    if (blk == NULL) {
        g_xms_error = XMS_ERR_BAD_HANDLE;
        return 0;
    }
    if ((size_kb > blk->size_kb && size_kb - blk->size_kb > emu_largest_free_kb())
        || (mem = realloc(blk->mem, size_kb != 0 ? (size_t)size_kb << 10 : 1)) == NULL) {
        g_xms_error = XMS_ERR_OUT_OF_MEMORY;
        return 0;
    }
    if (size_kb > blk->size_kb)
        memset(mem + blk->size, 0, ((u32)size_kb << 10) - blk->size);
    s_used_kb = s_used_kb - blk->size_kb + size_kb;
    blk->mem = mem;
    blk->size = (u32)size_kb << 10;
    blk->size_kb = size_kb;
    g_xms_error = 0;
    return 1;
}

/* 2f7c:008a  XMS 0Ah: free an extended-memory block; returns AL (1 = ok, 0 = error,
 * 2 without XMS). */
byte xms_free(uint handle)
{
    EmuBlock *blk;
    byte result;

    if (!g_xms_present)
        return 2;
    blk = emu_block(handle);
    if (blk == NULL) {
        result = 0;     /* AX = 0, BL = A2h (invalid handle) */
    } else {
        s_used_kb -= blk->size_kb;
        free(blk->mem);
        blk->mem = NULL;
        blk->size = 0;
        blk->size_kb = 0;
        result = 1;
    }
    /* the original stores AL (not BL) as the error code here */
    g_xms_error = result;
    return result;
}

/* 2f7c:00a4  XMS 0Bh: move a block described by an XMS move structure; 1 on success.
 * Like the real function the length must be even; overlapping moves are allowed. */
byte xms_move_raw(XmsMove *move)
{
    byte *src, *dst;

    if (!g_xms_present)
        return 0;   /* original returns whatever AL held; only reached via xms_move */
    if (move->length & 1) {
        g_xms_error = XMS_ERR_BAD_LENGTH;
        return 0;
    }
    src = emu_move_addr(move->src_handle, move->src_offset, move->length,
                        XMS_ERR_BAD_SRC_HANDLE, XMS_ERR_BAD_SRC_OFFSET);
    if (src == NULL)
        return 0;
    dst = emu_move_addr(move->dst_handle, move->dst_offset, move->length,
                        XMS_ERR_BAD_DST_HANDLE, XMS_ERR_BAD_DST_OFFSET);
    if (dst == NULL)
        return 0;
    memmove(dst, src, move->length);
    return 1;
}

/* 2f7c:00c4  Copy 'length' bytes (rounded up to even) between two XMS handles.
 * Returns 0 without XMS. */
byte xms_move(u32 length, uint src_handle, u32 src_offset, uint dst_handle, u32 dst_offset)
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

/* port: XMS 0Bh from an EMB to conventional memory (the original's xms_move with dst handle 0).
 * Copies exactly 'length' bytes (the original rounded up to even; callers never rely on the
 * extra byte). Returns 1 on success. */
byte xms_read(void *dst, uint src_handle, u32 src_offset, u32 length)
{
    byte *src;

    if (!g_xms_present)
        return 0;
    src = emu_move_addr(src_handle, src_offset, length, XMS_ERR_BAD_SRC_HANDLE,
                        XMS_ERR_BAD_SRC_OFFSET);
    if (src == NULL)
        return 0;
    memcpy(dst, src, length);
    return 1;
}

/* port: XMS 0Bh from conventional memory to an EMB (the original's xms_move with src handle 0). */
byte xms_write(uint dst_handle, u32 dst_offset, const void *src, u32 length)
{
    byte *dst;

    if (!g_xms_present)
        return 0;
    dst = emu_move_addr(dst_handle, dst_offset, length, XMS_ERR_BAD_DST_HANDLE,
                        XMS_ERR_BAD_DST_OFFSET);
    if (dst == NULL)
        return 0;
    memcpy(dst, src, length);
    return 1;
}
