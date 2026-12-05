/* xms.h - XMS wrappers (original segment 2f7c), emulated with ordinary memory (SDL port). */
#ifndef XMS_H
#define XMS_H

/* globals owned by xms.c (DS offset in original) */
extern byte g_xms_present; /* DS:22c6 set by xms_init when an XMS driver is installed (always, emulated) */
extern byte g_xms_error; /* DS:22c8 last XMS error code (BL) */
extern i16 g_xms_max_slots; /* DS:22ca size of the XMS image store directory (entries) */
extern i16 g_xms_slot_count; /* DS:22cc used XMS image slots */
extern i32 g_xms_store_capacity; /* DS:22ce bytes allocated in the EMB */
extern u32 g_xms_store_write_ofs; /* DS:22d2 next free byte in the EMB; starts at max_slots*8 (after the directory) */
extern uint g_xms_store_size_kb; /* DS:6f88 current size of the image store EMB in KB */
extern uint g_xms_store_handle; /* DS:6f8a XMS handle of the image store (directory of XmsImageEntry at offset 0) */

/* functions (original address) */
void xms_init(void); /* 2f7c:0006 startup routine (Borland #pragma startup, priority 0x59) */
uint xms_query_free(void); /* 2f7c:0033 */
uint xms_alloc(uint size_kb); /* 2f7c:0048 */
i16 xms_realloc(uint handle, uint size_kb); /* 2f7c:0066 */
byte xms_free(uint handle); /* 2f7c:008a */
byte xms_move_raw(XmsMove * move); /* 2f7c:00a4 */
byte xms_move(u32 length, uint src_handle, u32 src_offset, uint dst_handle, u32 dst_offset); /* 2f7c:00c4 EMB -> EMB only */
/* port: moves between an EMB and conventional memory (the original used handle 0 + seg:off) */
byte xms_read(void *dst, uint src_handle, u32 src_offset, u32 length);
byte xms_write(uint dst_handle, u32 dst_offset, const void *src, u32 length);

#endif
