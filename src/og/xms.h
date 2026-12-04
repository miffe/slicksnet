/* xms.h - XMS driver wrappers (original segment 2f7c). */
#ifndef XMS_H
#define XMS_H

/* XMS driver entry point: far procedure, function number in AH */
typedef void (__far *XmsDriver)(void);

/* globals owned by xms.c (DS offset in original) */
extern byte g_xms_present; /* DS:22c6 set by xms_init when an XMS driver is installed */
extern byte g_xms_error; /* DS:22c8 last XMS error code (BL) */
extern int g_xms_max_slots; /* DS:22ca size of the XMS image store directory (entries) */
extern int g_xms_slot_count; /* DS:22cc used XMS image slots */
extern long g_xms_store_capacity; /* DS:22ce bytes allocated in the EMB */
extern ulong g_xms_store_write_ofs; /* DS:22d2 next free byte in the EMB; starts at max_slots*8 (after the directory) */
extern XmsDriver g_xms_driver; /* DS:6f84 XMS driver entry point (INT 2Fh AX=4310h) */
extern uint g_xms_store_size_kb; /* DS:6f88 current size of the image store EMB in KB */
extern uint g_xms_store_handle; /* DS:6f8a XMS handle of the image store (directory of XmsImageEntry at offset 0) */

/* functions (original address) */
void xms_init(void); /* 2f7c:0006 startup routine (Borland #pragma startup, priority 0x59): main must call it first */
uint xms_query_free(void); /* 2f7c:0033 */
uint xms_alloc(uint size_kb); /* 2f7c:0048 */
int xms_realloc(uint handle, uint size_kb); /* 2f7c:0066 */
byte xms_free(uint handle); /* 2f7c:008a */
bool xms_move_raw(XmsMove * move); /* 2f7c:00a4 */
bool xms_move(ulong length, uint src_handle, ulong src_offset, uint dst_handle, ulong dst_offset); /* 2f7c:00c4 */

#endif
