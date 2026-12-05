/*
 * xmsimg.c - XMS image store (original segments 2ea1, 2f8e, 2ff2).
 *
 * SDL port: moves between the store and memory use xms_read/xms_write, VGA memory goes through
 * vga_rd()/vga_write_block().
 *
 * All images live in one extended-memory block (handle g_xms_store_handle). It starts with a
 * directory of g_xms_max_slots XmsImageEntry records (8 bytes each; slot n at (n-1)*8),
 * followed by the image data appended at g_xms_store_write_ofs. Image data is the PBM body:
 * 4 planes of width*height bytes (width = bytes per plane row = pixels/4) plus 2 trailing
 * bytes. Slots are numbered from 1; 0 means "no image".
 */
#include "slicks.h"

#define DIR_ENTRY_SIZE      8           /* sizeof(XmsImageEntry) */
#define STORE_SLACK         30000L      /* extra bytes allocated when the EMB has to grow */

/* offset of a slot's directory entry in the store (16-bit int arithmetic, sign-extended like
 * the original) */
#define DIR_OFS(slot)       ((i32)(i16)(((slot) - 1) * DIR_ENTRY_SIZE))

/* image data size in the store for a w (bytes per plane row) x h image: 4 planes + 2 bytes */
static u32 image_data_size(u16 w, u16 h)
{
    return ((u32)w << 2) * (u32)h + 2;
}

/* read the directory entry of 'slot' */
static void read_dir_entry(i16 slot, XmsImageEntry *entry)
{
    xms_read(entry, g_xms_store_handle, (u32)DIR_OFS(slot), DIR_ENTRY_SIZE);
}

/* write the directory entry of the next free slot (g_xms_slot_count + 1) */
static void write_next_dir_entry(XmsImageEntry *entry)
{
    xms_write(g_xms_store_handle, (u32)(i32)(i16)(g_xms_slot_count * DIR_ENTRY_SIZE), entry,
              DIR_ENTRY_SIZE);
}

#define VGA_CHUNK       256

/* port: copy 'count' bytes of VGA memory (read through the emulated read map) at the 16-bit
 * offset vga_ofs into the store (the original's xms_move from A000:vga_ofs) */
static void xms_store_from_vga(u16 vga_ofs, u16 count, u32 store_ofs)
{
    byte tmp[VGA_CHUNK];

    while (count != 0) {
        u16 n = count < VGA_CHUNK ? count : VGA_CHUNK;
        u16 i;

        for (i = 0; i < n; i++)
            tmp[i] = vga_rd((u16)(vga_ofs + i));
        xms_write(g_xms_store_handle, store_ofs, tmp, n);
        vga_ofs += n;
        store_ofs += n;
        count -= n;
    }
}

/* port: copy 'count' bytes from the store to VGA memory at vga_ofs (through the write logic:
 * map mask etc.) */
static void xms_load_to_vga(u16 vga_ofs, u16 count, u32 store_ofs)
{
    byte tmp[VGA_CHUNK];

    while (count != 0) {
        u16 n = count < VGA_CHUNK ? count : VGA_CHUNK;

        if (!xms_read(tmp, g_xms_store_handle, store_ofs, n))
            return;
        vga_write_block(vga_ofs, tmp, n);
        vga_ofs += n;
        store_ofs += n;
        count -= n;
    }
}

/* 2ea1:000b  Convert an image with sprite_transform(mode) and append it to the store.
 * Returns the new slot number or 0. */
i16 xms_store_converted_image(byte *img, char mode)
{
    byte *buf;
    u32 size;
    XmsImageEntry entry;

    if (g_xms_slot_count >= g_xms_max_slots)
        return 0;
    /* buffer for the transformed image: header + 4 planes of w x (h+3) + slack */
    buf = malloc((size_t)(((i32)img[0] << 2) * ((i32)img[1] + 3) + 6));
    if (buf == NULL)
        return 0;
    sprite_transform(img, buf, mode);
    size = image_data_size(buf[0], buf[1]);
    if (xms_store_reserve(size) != 0) {
        free(buf);
        return 0;
    }
    entry.width = buf[0];
    entry.height = buf[1];
    entry.data_offset = g_xms_store_write_ofs;
    write_next_dir_entry(&entry);
    xms_write(g_xms_store_handle, g_xms_store_write_ofs, buf + 2, size);
    g_xms_store_write_ofs += size;
    free(buf);
    return ++g_xms_slot_count;
}

/* 2ea1:0161  Store a converted (sprite_transform(mode)) copy of an existing slot as a new
 * slot. Returns the new slot number or 0. */
i16 xms_copy_image_converted(i16 slot, char mode)
{
    XmsImageEntry entry;
    u32 size;
    byte *buf;
    i16 new_slot;

    if (slot <= 0)
        return 0;
    read_dir_entry(slot, &entry);
    size = ((u32)(u16)entry.width << 2) * (u32)(u16)entry.height + 4;
    buf = malloc((size_t)size + 2);
    if (buf == NULL)
        return 0;
    /* read 2 bytes before the data so the PBM header lands at buf[0..1], then overwrite it */
    xms_read(buf, g_xms_store_handle, entry.data_offset - 2, size);
    buf[0] = (byte)entry.width;
    buf[1] = (byte)entry.height;
    new_slot = xms_store_converted_image(buf, mode);
    free(buf);
    return new_slot;
}

/* 2f8e:0016  Make room for 'bytes' more in the store, allocating or growing the EMB
 * (with 30000 bytes slack). Returns 0 = ok, 1 = alloc failed, 2 = realloc failed. */
byte xms_store_reserve(u32 bytes)
{
    i32 new_capacity;
    u16 size_kb;

    if (g_xms_store_write_ofs == 0)
        g_xms_store_write_ofs = (i32)g_xms_max_slots << 3;     /* data starts after the directory */
    if ((i32)(g_xms_store_write_ofs + bytes) >= g_xms_store_capacity) {
        new_capacity = g_xms_store_write_ofs + bytes + STORE_SLACK;
        size_kb = (u16)((u16)(new_capacity >> 10) + 2);
        if (g_xms_slot_count == 0) {
            g_xms_store_handle = xms_alloc(size_kb);
            if (g_xms_store_handle == 0)
                return 1;
        } else {
            if (xms_realloc(g_xms_store_handle, size_kb) == 0)
                return 2;
        }
        g_xms_store_capacity = new_capacity;
        g_xms_store_size_kb = size_kb;
    }
    return 0;
}

/* 2f8e:00c4  Get the pixel width and height of a slot (0,0 for slot <= 0). */
void xms_image_get_size(i16 slot, i16 *w, i16 *h)
{
    XmsImageEntry entry;

    if (slot <= 0) {
        *w = 0;
        *h = 0;
        return;
    }
    read_dir_entry(slot, &entry);
    *w = entry.width << 2;
    *h = entry.height;
}

/* 2f8e:0118  Copy a rectangle of the visible Mode X page into a new slot.
 * Returns the slot number or 0. */
i16 xms_save_screen_rect(i16 x, i16 y, i16 w, uint h)
{
    XmsImageEntry entry;
    i16 width = (i16)(w + 3) / 4;   /* original: ((x + w) - x + 3) / 4 */
    u16 height = h;                 /* original: (y + h) - y */
    u16 vga_ofs;
    u16 row;
    i16 plane_x;
    i16 zero;

    if (g_xms_slot_count >= g_xms_max_slots)
        return 0;
    if (xms_store_reserve(image_data_size(width, height)) != 0)
        return 0;
    entry.data_offset = g_xms_store_write_ofs;
    entry.width = width;
    entry.height = height;
    write_next_dir_entry(&entry);

    for (plane_x = x; plane_x < x + 4; plane_x++) {
        vga_ofs = (u16)(plane_x / 4 + (u16)(y * g_x_logical_byte_width) + g_x_visible_page_offs);
        x_set_read_plane((byte)plane_x);
        for (row = 0; row < height; row++) {
            xms_store_from_vga(vga_ofs, (u16)width, g_xms_store_write_ofs);
            vga_ofs += g_x_logical_byte_width;
            g_xms_store_write_ofs += (u16)width;
        }
    }
    /* 2 trailing PBM bytes */
    zero = 0;
    xms_write(g_xms_store_handle, g_xms_store_write_ofs, &zero, 2);
    g_xms_store_write_ofs += 2;
    return ++g_xms_slot_count;
}

/* 2f8e:0267  Blit (a part of) a slot straight into planar VGA memory at (x,y) on the page at
 * offset 'page'. src_x/src_x2 are pixels (rounded to 4), src_y/src_y2 rows; src_x2 or
 * src_y2 of 0 mean full width/height. Returns 1 for an invalid slot, else 0. */
i16 xms_put_image(i16 slot, i16 x, i16 y, i16 src_x, i16 src_y, i16 src_x2, i16 src_y2, uint page)
{
    XmsImageEntry entry;
    byte odd_bytes[2];
    char odd;
    i16 cols, rows;
    i16 plane_x, row;
    u16 vga_ofs;

    if (slot <= 0)
        return 1;
    read_dir_entry(slot, &entry);

    src_x >>= 2;
    cols = (i16)(src_x2 + 3) >> 2;
    if (cols == 0)
        cols = entry.width;
    if (src_y2 == 0)
        src_y2 = entry.height;
    rows = src_y2 - src_y;
    cols -= src_x;
    entry.data_offset += (u16)(src_y * entry.width + src_x);
    /* XMS moves are rounded up to an even length: copy an odd last column separately */
    if (cols & 1) {
        odd = 1;
        cols--;
    } else {
        odd = 0;
    }

    for (plane_x = x; plane_x < x + 4; plane_x++) {
        vga_ofs = (u16)(plane_x / 4 + (u16)((y + src_y) * g_x_logical_byte_width) + page + src_x);
        x_set_write_plane((byte)plane_x);
        for (row = 0; row < rows; row++) {
            if (cols > 0)
                xms_load_to_vga(vga_ofs, (u16)cols, entry.data_offset);
            if (odd && xms_read(odd_bytes, g_xms_store_handle, entry.data_offset + (i32)cols, 1))
                vga_wr((u16)(vga_ofs + cols), odd_bytes[0]);
            vga_ofs += g_x_logical_byte_width;
            entry.data_offset += (u16)entry.width;
        }
        /* skip the rest of this plane */
        entry.data_offset += (u16)((entry.height - rows) * entry.width);
    }
    return 0;
}

/* 2f8e:03c6  Discard slot 'slot' (marks its directory offset negative) and rewind the store
 * over all trailing discarded slots. Returns 1 if slot is out of range, else 0. Unused. */
i16 xms_free_slots_from(i16 slot)
{
    i32 data_offset;
    i16 i;

    if (slot > g_xms_slot_count)
        return 1;
    data_offset = 0;
    xms_read(&data_offset, g_xms_store_handle, (u32)DIR_OFS(slot), 4);
    data_offset = -data_offset;
    xms_write(g_xms_store_handle, (u32)DIR_OFS(slot), &data_offset, 4);
    for (i = g_xms_slot_count - 1; i >= 0; i--) {
        xms_read(&data_offset, g_xms_store_handle, (u32)(i32)(i16)(i * DIR_ENTRY_SIZE), 4);
        if (data_offset >= 0)
            break;
        g_xms_slot_count = i;
        g_xms_store_write_ofs = -data_offset;
    }
    return 0;
}

/* 2f8e:0491  Load an image file with sprite_load(mode) and append it to the store.
 * Returns the slot number or 0. */
i16 xms_load_image_file(char *filename, char mode)
{
    byte *img;
    u32 size;
    XmsImageEntry entry;

    if (g_xms_slot_count >= g_xms_max_slots)
        return 0;
    img = NULL;
    if ((char)sprite_load(filename, (void **)&img, mode) != 0)
        return 0;
    if (img == NULL)
        return 0;
    size = image_data_size(img[0], img[1]);
    if (xms_store_reserve(size) != 0)
        return 0;       /* original leaks img here */
    entry.width = img[0];
    entry.height = img[1];
    entry.data_offset = g_xms_store_write_ofs;
    write_next_dir_entry(&entry);
    xms_write(g_xms_store_handle, g_xms_store_write_ofs, img + 2, size);
    g_xms_store_write_ofs += size;
    free(img);
    return ++g_xms_slot_count;
}

/* 2f8e:05b0  Copy a slot into a conventional-memory PBM buffer (header w,h + data).
 * Returns 0 = ok, 1 = bad slot, 2 = NULL buffer. */
i16 xms_get_image(byte *dst, i16 slot)
{
    XmsImageEntry entry;

    if (slot <= 0 || slot > g_xms_slot_count)
        return 1;
    if (dst == NULL)
        return 2;
    read_dir_entry(slot, &entry);
    xms_read(dst + 2, g_xms_store_handle, entry.data_offset,
             image_data_size(entry.width, entry.height));
    dst[0] = (byte)entry.width;
    dst[1] = (byte)entry.height;
    return 0;
}

/* 2ff2:000a  Draw a slot with x_put_masked_pbm at (x,y) on the page at offset 'page' via a
 * temporary buffer. Returns 1 for an invalid slot, else 0 (also if out of memory). */
i16 xms_draw_image(i16 slot, i16 x, i16 y, uint page)
{
    XmsImageEntry entry;
    u32 size;
    byte *buf;

    if (slot <= 0 || slot > g_xms_slot_count)
        return 1;
    read_dir_entry(slot, &entry);
    size = ((u32)(u16)entry.width << 2) * (u32)(u16)entry.height + 4;
    buf = malloc(size);
    if (buf != NULL) {
        xms_read(buf + 2, g_xms_store_handle, entry.data_offset, size - 2);
        buf[0] = (byte)entry.width;
        buf[1] = (byte)entry.height;
        x_put_masked_pbm(x, y, buf, page);
        free(buf);
    }
    return 0;
}
