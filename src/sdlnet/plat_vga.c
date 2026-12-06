/*
 * plat_vga.c - emulated VGA (planar / chain-4 / text) + VESA linear 8-bit framebuffer, presented
 * through SDL3. See notes/plat_vga.md for the decode rules and the DOS presentation path.
 */
#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define PLAT_IMPL
#include "plat.h"
#include "plat_int.h"
#include "plat_font.h"

#if defined(SDL_PLATFORM_DOS) || defined(__DJGPP__)
#define VGA_ON_DOS 1
#else
#define VGA_ON_DOS 0
#endif

#define FRAME_NS        14285714ull     /* 70 Hz */
#define RETRACE_NS      1400000ull      /* vertical retrace = last 1.4 ms of the frame */
#define TITLE           "Slicks 'N' Slide"
#define LOGICAL_W       640             /* 4:3 presentation space */
#define LOGICAL_H       480
#define MAX_W           1280
#define MAX_H           1024

/* Video memory, the 4 planes interleaved: byte a*4+p = plane p at address a (see plat.h). With this
 * layout a Mode X row and chain-4 memory are contiguous, so presenting is a plain copy, and the 4
 * latches / a masked planar write are one 32-bit load / read-modify-write. */
u8  vga_mem[4 * 65536];
u16 plat_text_mem[0x4000];

/* ---- register state ------------------------------------------------------------------------- */
enum { K_TEXT, K_GFX, K_SVGA };
static int s_kind = K_TEXT;
static int s_bios_mode = 3;
static int s_vbe_mode;

static u8  seq[8], seq_idx;
static u8  gc[16], gc_idx;
static u8  crtc[32], crtc_idx;
static u8  ac[32], ac_idx, ac_flip;     /* ac[0..15] palette, 0x10.. as the registers */
static u8  misc_out;
static u8  dac[256][3];
static u8  dac_rd_idx, dac_wr_idx, dac_phase, dac_mode;     /* dac_mode 3 = read, 0 = write */
static u8  dac_tmp[3];
static u8  pel_mask = 0xFF;
static u32 dac_version = 1;
static u32 latch;                       /* the 4 latches, byte p = plane p */
#define LATCH(p) ((u8)(latch >> ((p) * 8)))

/* map-mask nibble -> byte mask over the 4 interleaved planes */
static const u32 s_mask32[16] = {
    0x00000000u, 0x000000FFu, 0x0000FF00u, 0x0000FFFFu, 0x00FF0000u, 0x00FF00FFu, 0x00FFFF00u, 0x00FFFFFFu,
    0xFF000000u, 0xFF0000FFu, 0xFF00FF00u, 0xFF00FFFFu, 0xFFFF0000u, 0xFFFF00FFu, 0xFFFFFF00u, 0xFFFFFFFFu };

static inline u32 mem_get32(u16 a)
{
    u32 q;
    memcpy(&q, vga_mem + ((u32)a << 2), 4);
    return q;
}

static inline void mem_put32(u16 a, u32 q, u32 m)
{
    u8 *d = vga_mem + ((u32)a << 2);
    u32 old;

    if (m == 0xFFFFFFFFu) {
        memcpy(d, &q, 4);
        return;
    }
    memcpy(&old, d, 4);
    old = (old & ~m) | (q & m);
    memcpy(d, &old, 4);
}

/* write logic shortcuts, recomputed when the sequencer/GC registers change */
static u8  w_simple;                    /* write mode 0, no set/reset, no rotate/function, bit mask FF */
static u8  w_chain4;

/* registers latched at the vertical retrace (start address, panning, line compare) */
static struct { u16 start; u8 pan; u16 lc; u8 ppm; } lat;

/* SVGA */
static u8 *s_svga_fb;
static int s_svga_w, s_svga_h, s_svga_bank;
static size_t s_svga_size;

/* retrace timing */
static u64 fr_start;
static int fr_latched;

/* ---- presentation state --------------------------------------------------------------------- */
static SDL_Window   *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture  *s_tex;
static int s_tex_w, s_tex_h;
static u32 pal32[256];
static u32 pal32_version;
static u8  *s_frame;                    /* composed 8-bit frame */
static size_t s_frame_cap;
/* Set by everything that can change the picture (VGA memory writes, register/DAC writes, latched
 * display registers). Graphics frames are only composed and presented when it is set: the game
 * flips pages at its own frame rate, so most 70 Hz refreshes would present an identical picture. */
static int s_dirty = 1;
static int s_disp_w = 320, s_disp_h = 200;     /* last presented size */
static u64 s_next_present;
static u64 s_last_cost;

/* DOS: INDEX8 surface path */
static int s_log_w = LOGICAL_W, s_log_h = LOGICAL_H;   /* renderer logical size (DOS: picture size) */
static int s_dos_surface;               /* 1 = use the window surface (INDEX8) */
static SDL_DisplayMode **s_dos_modes;   /* all fullscreen modes (INDEX8 ones are used) */
static int s_dos_nmodes;
static const SDL_DisplayMode *s_dos_cur;
static int s_dos_scale = 1, s_dos_ox, s_dos_oy;
static u32 s_dos_pal_version;
static int s_dos_border_w, s_dos_border_h, s_dos_border_pic;

/* ---- helpers --------------------------------------------------------------------------------- */
static void update_wflags(void)
{
    w_chain4 = (seq[4] & 8) != 0;
    w_simple = ((gc[5] & 3) == 0 && gc[1] == 0 && (gc[3] & 0x1F) == 0 && gc[8] == 0xFF);
}

static void latch_regs(void)
{
    u16 old_start = lat.start, old_lc = lat.lc;
    u8 old_pan = lat.pan, old_ppm = lat.ppm;

    lat.start = (u16)((crtc[0x0C] << 8) | crtc[0x0D]);
    lat.pan = (u8)(ac[0x13] & 0x0F);
    lat.lc = (u16)(crtc[0x18] | ((crtc[7] & 0x10) << 4) | ((crtc[9] & 0x40) << 3));
    lat.ppm = (u8)((ac[0x10] >> 5) & 1);
    if (lat.start != old_start || lat.lc != old_lc || lat.pan != old_pan || lat.ppm != old_ppm)
        s_dirty = 1;
}

/* advance the emulated 70 Hz frame clock; latch the display registers at retrace start */
static void frame_tick(u64 t, u64 *phase)
{
    if (t - fr_start >= FRAME_NS) {
        if (!fr_latched)
            latch_regs();
        fr_latched = 0;
        if (t - fr_start >= 64 * FRAME_NS)
            fr_start = t - (t - fr_start) % FRAME_NS;
        else
            while (t - fr_start >= FRAME_NS)
                fr_start += FRAME_NS;
    }
    *phase = t - fr_start;
    if (!fr_latched && *phase >= FRAME_NS - RETRACE_NS) {
        latch_regs();
        fr_latched = 1;
    }
}

static void dac_set_default(void)
{
    static const u8 cga[16][3] = {
        {0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
        {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};
    static const u8 gray[16] = {0,5,8,11,14,17,20,24,28,32,36,40,45,50,56,63};
    static const u8 ramp[9][5] = {
        {0,16,31,47,63},{31,39,47,55,63},{45,49,54,58,63},
        {0,7,14,21,28},{14,17,21,24,28},{20,22,24,26,28},
        {0,4,8,12,16},{8,10,12,14,16},{11,12,13,15,16}};
    int i, g, k;

    memset(dac, 0, sizeof dac);
    for (i = 0; i < 16; i++) {
        memcpy(dac[i], cga[i], 3);
        dac[16 + i][0] = dac[16 + i][1] = dac[16 + i][2] = gray[i];
    }
    for (g = 0; g < 9; g++) {
        const u8 *r = ramp[g];
        u8 lo = r[0], hi = r[4];
        u8 (*e)[3] = &dac[32 + g * 24];
        static const int seqn[24][3] = {   /* indices into {lo,r1,r2,r3,hi}: r g b */
            {0,0,4},{1,0,4},{2,0,4},{3,0,4},{4,0,4},{4,0,3},{4,0,2},{4,0,1},{4,0,0},{4,1,0},{4,2,0},{4,3,0},
            {4,4,0},{3,4,0},{2,4,0},{1,4,0},{0,4,0},{0,4,1},{0,4,2},{0,4,3},{0,4,4},{0,3,4},{0,2,4},{0,1,4}};
        (void)lo; (void)hi;
        for (k = 0; k < 24; k++) {
            e[k][0] = r[seqn[k][0]];
            e[k][1] = r[seqn[k][1]];
            e[k][2] = r[seqn[k][2]];
        }
    }
    dac_version++;
}

/* text mode: the 16 attribute colours use DAC entries 0-5, 20, 7, 56-63 (EGA palette mapping) */
static void dac_set_text(void)
{
    static const u8 cga[16][3] = {
        {0,0,0},{0,0,42},{0,42,0},{0,42,42},{42,0,0},{42,0,42},{42,21,0},{42,42,42},
        {21,21,21},{21,21,63},{21,63,21},{21,63,63},{63,21,21},{63,21,63},{63,63,21},{63,63,63}};
    static const u8 map[16] = {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F};
    int i;

    dac_set_default();
    for (i = 0; i < 16; i++)
        memcpy(dac[map[i]], cga[i], 3);
    dac_version++;
}

static void regs_defaults(int mode)
{
    static const u8 crtc13[25] = {0x5F,0x4F,0x50,0x82,0x54,0x80,0xBF,0x1F,0x00,0x41,0x00,0x00,0x00,0x00,0x00,0x00,
                                  0x9C,0x8E,0x8F,0x28,0x40,0x96,0xB9,0xA3,0xFF};
    static const u8 crtc03[25] = {0x5F,0x4F,0x50,0x82,0x55,0x81,0xBF,0x1F,0x00,0x4F,0x0D,0x0E,0x00,0x00,0x00,0x00,
                                  0x9C,0x8E,0x8F,0x28,0x1F,0x96,0xB9,0xA3,0xFF};
    static const u8 egapal[16] = {0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F};
    int i;

    memset(seq, 0, sizeof seq);
    memset(gc, 0, sizeof gc);
    memset(crtc, 0, sizeof crtc);
    memset(ac, 0, sizeof ac);
    seq[0] = 3; seq[1] = (mode == 3) ? 0 : 1; seq[2] = (mode == 3) ? 3 : 0x0F;
    if (mode == 3) {
        seq[4] = 2;
        memcpy(crtc, crtc03, 25);
        gc[5] = 0x10; gc[6] = 0x0E; gc[7] = 0; gc[8] = 0xFF;
        for (i = 0; i < 16; i++)
            ac[i] = egapal[i];
        ac[0x10] = 0x0C; ac[0x12] = 0x0F;
        misc_out = 0x67;
    } else {
        seq[4] = 0x0E;
        memcpy(crtc, crtc13, 25);
        gc[5] = 0x40; gc[6] = 0x05; gc[7] = 0x0F; gc[8] = 0xFF;
        for (i = 0; i < 16; i++)
            ac[i] = (u8)i;
        ac[0x10] = 0x41; ac[0x12] = 0x0F;
        misc_out = 0x63;
    }
    pel_mask = 0xFF;
    ac_flip = 0;
    update_wflags();
}

/* ---- ports ----------------------------------------------------------------------------------- */
void vga_port_out(u16 port, u8 v)
{
    s_dirty = 1;
    switch (port) {
    case 0x3C0:
        if (!ac_flip) {
            ac_idx = (u8)(v & 0x1F);
            ac_flip = 1;
        } else {
            if (ac_idx < 16)
                ac[ac_idx] = (u8)(v & 0x3F);
            else
                ac[ac_idx] = v;
            ac_flip = 0;
        }
        break;
    case 0x3C2: misc_out = v; break;
    case 0x3C4: seq_idx = (u8)(v & 7); break;
    case 0x3C5: seq[seq_idx] = v; update_wflags(); break;
    case 0x3C6: pel_mask = v; dac_version++; break;
    case 0x3C7: dac_rd_idx = v; dac_phase = 0; dac_mode = 3; break;
    case 0x3C8: dac_wr_idx = v; dac_phase = 0; dac_mode = 0; break;
    case 0x3C9:
        dac_tmp[dac_phase++] = (u8)(v & 0x3F);
        if (dac_phase == 3) {
            memcpy(dac[dac_wr_idx], dac_tmp, 3);
            dac_wr_idx++;
            dac_phase = 0;
            dac_version++;
        }
        break;
    case 0x3CE: gc_idx = (u8)(v & 0x0F); break;
    case 0x3CF:
        if (gc_idx < 9) {
            gc[gc_idx] = v;
            update_wflags();
        }
        break;
    case 0x3D4: crtc_idx = (u8)(v & 0x1F); break;
    case 0x3D5:
        if (crtc_idx < 8 && (crtc[0x11] & 0x80)) {
            if (crtc_idx == 7)          /* write protect leaves bit 4 of the overflow register */
                crtc[7] = (u8)((crtc[7] & ~0x10) | (v & 0x10));
        } else {
            crtc[crtc_idx] = v;
        }
        break;
    default:
        break;
    }
}

static int s_vga_fast;
static u8 s_fast_toggle;

void plat_vga_set_fast(int on)
{
    s_vga_fast = on;
}

u8 vga_port_in(u16 port)
{
    u64 phase;

    switch (port) {
    case 0x3C0: return (u8)(ac_idx | 0x20);
    case 0x3C1: return ac[ac_idx];
    case 0x3C2: return 0x10;
    case 0x3C4: return seq_idx;
    case 0x3C5: return seq[seq_idx];
    case 0x3C6: return pel_mask;
    case 0x3C7: return dac_mode;
    case 0x3C8: return dac_wr_idx;
    case 0x3C9: {
        u8 r = dac[dac_rd_idx][dac_phase++];
        if (dac_phase == 3) {
            dac_phase = 0;
            dac_rd_idx++;
        }
        return r;
    }
    case 0x3CC: return misc_out;
    case 0x3CE: return gc_idx;
    case 0x3CF: return gc_idx < 9 ? gc[gc_idx] : 0;
    case 0x3D4: return crtc_idx;
    case 0x3D5: return crtc[crtc_idx];
    case 0x3DA:
        frame_tick(plat_ticks_ns(), &phase);
        ac_flip = 0;
        if (s_vga_fast) {           /* catching up: every retrace wait ends at once */
            s_fast_toggle ^= 9;
            return s_fast_toggle;
        }
        return (phase >= FRAME_NS - RETRACE_NS) ? 9 : 0;
    default:
        return 0xFF;
    }
}

/* ---- VGA memory ------------------------------------------------------------------------------ */
static inline u8 rot8(u8 v, int r)
{
    return r ? (u8)((v >> r) | (v << (8 - r))) : v;
}

static void planar_wr(u16 a, u8 v)
{
    int mask = seq[2] & 15, p;
    int wm = gc[5] & 3;
    u8 rot = (u8)(gc[3] & 7), func = (u8)((gc[3] >> 3) & 3);

    if (!mask)
        return;
    if (wm == 1) {
        mem_put32(a, latch, s_mask32[mask]);
        return;
    }
    if (w_simple) {
        mem_put32(a, v * 0x01010101u, s_mask32[mask]);
        return;
    }
    {
        u8 bm = gc[8];
        u8 d = rot8(v, rot);

        if (wm == 3)
            bm &= d;
        for (p = 0; p < 4; p++) {
            u8 val;

            if (!(mask & (1 << p)))
                continue;
            if (wm == 0)
                val = (gc[1] & (1 << p)) ? ((gc[0] & (1 << p)) ? 0xFF : 0) : d;
            else if (wm == 2)
                val = (v & (1 << p)) ? 0xFF : 0;
            else
                val = (gc[0] & (1 << p)) ? 0xFF : 0;
            switch (func) {
            case 1: val &= LATCH(p); break;
            case 2: val |= LATCH(p); break;
            case 3: val ^= LATCH(p); break;
            default: break;
            }
            vga_mem[((u32)a << 2) | p] = (u8)((val & bm) | (LATCH(p) & ~bm));
        }
    }
}

void vga_wr(u16 offs, u8 v)
{
    s_dirty = 1;
    if (s_kind == K_SVGA) {
        size_t o = (size_t)s_svga_bank * 65536u + offs;
        if (s_svga_fb && o < s_svga_size)
            s_svga_fb[o] = v;
    } else if (w_chain4) {
        vga_mem[offs] = v;              /* chain-4: plane offs&3, address offs>>2 = byte offs */
    } else {
        planar_wr(offs, v);
    }
}

u8 vga_rd(u16 offs)
{
    if (s_kind == K_SVGA) {
        size_t o = (size_t)s_svga_bank * 65536u + offs;
        return (s_svga_fb && o < s_svga_size) ? s_svga_fb[o] : 0;
    }
    if (w_chain4) {
        latch = mem_get32((u16)(offs >> 2));
        return vga_mem[offs];
    }
    latch = mem_get32(offs);
    if (gc[5] & 8) {                    /* read mode 1: colour compare */
        u8 res = 0xFF;
        int p;
        for (p = 0; p < 4; p++)
            if (gc[7] & (1 << p))
                res &= (u8)~(LATCH(p) ^ ((gc[2] & (1 << p)) ? 0xFF : 0));
        return res;
    }
    return LATCH(gc[4] & 3);
}

void vga_fill(u16 offs, u8 value, u16 count)
{
    u32 i;

    s_dirty = 1;
    if (count == 0)
        return;
    if (s_kind == K_SVGA) {
        size_t o = (size_t)s_svga_bank * 65536u + offs;
        if (s_svga_fb && o < s_svga_size) {
            size_t n = count;
            if (o + n > s_svga_size)
                n = s_svga_size - o;
            memset(s_svga_fb + o, value, n);
        }
        return;
    }
    if (!w_chain4 && w_simple && (gc[5] & 3) == 0) {
        u32 m = s_mask32[seq[2] & 15];
        if (m == 0xFFFFFFFFu && (u32)offs + count <= 65536u) {
            memset(vga_mem + ((u32)offs << 2), value, (size_t)count << 2);
        } else {
            u32 q = value * 0x01010101u;
            for (i = 0; i < count; i++)
                mem_put32((u16)(offs + i), q, m);
        }
        return;
    }
    for (i = 0; i < count; i++)
        vga_wr((u16)(offs + i), value);
}

void vga_write_block(u16 offs, const u8 *src, u16 count)
{
    u32 i;

    s_dirty = 1;
    if (count == 0)
        return;
    if (s_kind == K_SVGA) {
        size_t o = (size_t)s_svga_bank * 65536u + offs;
        if (s_svga_fb && o < s_svga_size) {
            size_t n = count;
            if (o + n > s_svga_size)
                n = s_svga_size - o;
            memcpy(s_svga_fb + o, src, n);
        }
        return;
    }
    if (!w_chain4 && w_simple && (gc[5] & 3) == 0) {
        u32 m = s_mask32[seq[2] & 15];
        for (i = 0; i < count; i++)
            mem_put32((u16)(offs + i), src[i] * 0x01010101u, m);
        return;
    }
    for (i = 0; i < count; i++)
        vga_wr((u16)(offs + i), src[i]);
}

/* ---- video modes ------------------------------------------------------------------------------ */
void plat_set_video_mode(int mode)
{
    int clear = !(mode & 0x80);

    mode &= 0x7F;
    if (mode != 0x03 && mode != 0x13) {
        plat_log("plat_set_video_mode: unsupported mode %02X", mode);
        return;
    }
    if (s_kind == K_SVGA) {
        free(s_svga_fb);
        s_svga_fb = NULL;
        s_svga_size = 0;
        s_svga_bank = 0;
    }
    regs_defaults(mode);
    latch = 0;
    if (mode == 3) {
        s_kind = K_TEXT;
        dac_set_text();
        if (clear) {
            int i;
            for (i = 0; i < 0x4000; i++)
                plat_text_mem[i] = 0x0720;
        }
        con_reset();
    } else {
        s_kind = K_GFX;
        dac_set_default();
        if (clear)
            memset(vga_mem, 0, sizeof vga_mem);
    }
    s_bios_mode = mode;
    s_vbe_mode = 0;
    latch_regs();
    fr_latched = 0;                     /* the next retrace latches again */
}

int plat_get_video_mode(void)
{
    return s_kind == K_SVGA ? s_vbe_mode : s_bios_mode;
}

int plat_svga_set_mode(int vbe_mode)
{
    int w, h;
    u8 *fb;

    switch (vbe_mode & 0x1FF) {
    case 0x101: w = 640;  h = 480;  break;
    case 0x103: w = 800;  h = 600;  break;
    case 0x105: w = 1024; h = 768;  break;
    case 0x107: w = 1280; h = 1024; break;
    default: return -1;
    }
    fb = (u8 *)calloc((size_t)w * h, 1);
    if (!fb)
        return -1;
    free(s_svga_fb);
    s_svga_fb = fb;
    s_svga_w = w;
    s_svga_h = h;
    s_svga_size = (size_t)w * h;
    s_svga_bank = 0;
    s_kind = K_SVGA;
    s_vbe_mode = vbe_mode & 0x1FF;
    return 0;
}

u8 *plat_svga_fb(void)      { return s_svga_fb; }
int plat_svga_width(void)   { return s_svga_w; }
int plat_svga_height(void)  { return s_svga_h; }
void plat_svga_set_bank(int bank) { s_svga_bank = bank < 0 ? 0 : bank; }

/* ---- display decode --------------------------------------------------------------------------- */
static void get_display_size(int *w, int *h)
{
    int sw, sh, rpr, lines;

    if (s_kind == K_SVGA) {
        *w = s_svga_w; *h = s_svga_h;
    } else if (s_kind == K_TEXT) {
        *w = 640; *h = 400;
    } else {
        sw = (crtc[1] + 1) * 4;
        lines = (crtc[0x12] | ((crtc[7] & 2) << 7) | ((crtc[7] & 0x40) << 3)) + 1;
        rpr = (crtc[9] & 0x1F) + 1;
        sh = lines / rpr;
        if (crtc[9] & 0x80)
            sh /= 2;
        if (sw < 8) sw = 8;
        if (sw > MAX_W) sw = MAX_W;
        if (sh < 1) sh = 1;
        if (sh > MAX_H) sh = MAX_H;
        *w = sw; *h = sh;
    }
}

/* copy n bytes of video memory starting at interleaved index i (wrapping at 256 KB) */
static void copy_wrapped(u8 *d, u32 i, int n)
{
    i &= 0x3FFFFu;
    if (i + (u32)n <= 0x40000u) {
        memcpy(d, vga_mem + i, (size_t)n);
    } else {
        u32 first = 0x40000u - i;
        memcpy(d, vga_mem + i, first);
        memcpy(d + first, vga_mem, (size_t)n - first);
    }
}

/* compose graphics (planar Mode X or chain-4) into 8-bit dst */
static void compose_gfx(u8 *dst, int pitch, int w, int h)
{
    int rpr = ((crtc[9] & 0x1F) + 1) * ((crtc[9] & 0x80) ? 2 : 1);
    int split_row = (lat.lc + 1) / rpr;
    int chain4 = (seq[4] & 8) != 0;
    int pan_px = (lat.pan & 7) >> 1;
    int y;

    if (!chain4) {
        u32 stride = (u32)crtc[0x13] * 2;

        for (y = 0; y < h; y++) {
            u32 base;
            int pan;

            if (y >= split_row) {
                base = (u32)(y - split_row) * stride;
                pan = lat.ppm ? 0 : pan_px;
            } else {
                base = lat.start + (u32)y * stride;
                pan = pan_px;
            }
            /* pixel x = plane (x+pan)&3 at address base+(x+pan)/4 (16-bit wrap)
             *         = vga_mem[(base*4 + pan + x) & 0x3FFFF]: contiguous */
            copy_wrapped(dst + (size_t)y * pitch, ((u32)(u16)base << 2) + (u32)pan, w);
        }
    } else {
        u32 stride = (u32)crtc[0x13] * 8;

        for (y = 0; y < h; y++) {
            u32 l;
            u8 *d = dst + (size_t)y * pitch;

            if (y >= split_row)
                l = (u32)(y - split_row) * stride + (lat.ppm ? 0 : pan_px);
            else
                l = (u32)lat.start * 4 + (u32)y * stride + pan_px;
            copy_wrapped(d, l, w);      /* chain-4 byte l = plane l&3, address (l>>2)&0xFFFF */
        }
    }
}

static void compose_text(u8 *dst, int pitch)
{
    u64 t = plat_ticks_ns();
    int blink_char = (int)((t / (32 * FRAME_NS)) & 1);
    int blink_cur = (int)((t / (16 * FRAME_NS)) & 1);
    int blink_en = (ac[0x10] & 8) != 0;
    int cy, cx, r, b;

    for (cy = 0; cy < 25; cy++) {
        for (cx = 0; cx < 80; cx++) {
            u16 cell = plat_text_mem[cy * 80 + cx];
            u8 ch = (u8)cell, at = (u8)(cell >> 8);
            u8 fg = (u8)(ac[at & 15] & 0x3F), bg;
            const u8 *g = plat_font8x16[ch];

            if (blink_en) {
                bg = (u8)(ac[(at >> 4) & 7] & 0x3F);
                if ((at & 0x80) && blink_char)
                    fg = bg;
            } else {
                bg = (u8)(ac[at >> 4] & 0x3F);
            }
            for (r = 0; r < 16; r++) {
                u8 *d = dst + (size_t)(cy * 16 + r) * pitch + cx * 8;
                u8 bits = g[r];
                for (b = 0; b < 8; b++)
                    d[b] = (bits & (0x80 >> b)) ? fg : bg;
            }
        }
    }
    if (blink_cur && g_con_cursor_x >= 0 && g_con_cursor_x < 80 && g_con_cursor_y >= 0 && g_con_cursor_y < 25
        && !(g_con_cursor_start & 0x20)) {
        int s = g_con_cursor_start & 0x1F, e = g_con_cursor_end & 0x1F;
        u16 cell = plat_text_mem[g_con_cursor_y * 80 + g_con_cursor_x];
        u8 fg = (u8)(ac[(cell >> 8) & 15] & 0x3F);

        if (e > 15) e = 15;
        for (r = s; r <= e; r++)
            memset(dst + (size_t)(g_con_cursor_y * 16 + r) * pitch + g_con_cursor_x * 8, fg, 8);
    }
}

/* the intermediate 8-bit frame (w*h bytes); NULL if out of memory */
static u8 *frame_buffer(int w, int h)
{
    size_t need = (size_t)w * h;

    if (need > s_frame_cap) {
        free(s_frame);
        s_frame = (u8 *)malloc(need);
        s_frame_cap = s_frame ? need : 0;
    }
    return s_frame;
}

/* compose the currently displayed mode into dst (w x h as returned by get_display_size) */
static void compose(u8 *dst, int pitch, int w, int h)
{
    if (s_kind == K_SVGA) {
        int y;
        for (y = 0; y < h; y++)
            memcpy(dst + (size_t)y * pitch, s_svga_fb + (size_t)y * w, w);
    } else if (s_kind == K_TEXT) {
        compose_text(dst, pitch);
    } else {
        compose_gfx(dst, pitch, w, h);
    }
}

/* ---- presentation ------------------------------------------------------------------------------ */
static void update_pal32(void)
{
    int i;
    if (pal32_version == dac_version)
        return;
    for (i = 0; i < 256; i++) {
        const u8 *c = dac[i & pel_mask];
        u32 r = (u32)((c[0] << 2) | (c[0] >> 4));
        u32 g = (u32)((c[1] << 2) | (c[1] >> 4));
        u32 b = (u32)((c[2] << 2) | (c[2] >> 4));
        pal32[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    pal32_version = dac_version;
}

static void present_renderer(const u8 *src, int pitch, int w, int h)
{
    void *pix;
    int tp, y, x;

    if (VGA_ON_DOS && (w != s_log_w || h != s_log_h)) {
        /* DOS: let SDL switch to the video mode closest to the picture and present it 1:1 (no
         * software scaling, fewest bytes per frame) instead of scaling everything to 640x480 */
        SDL_SetWindowSize(s_win, w, h);
        SDL_SyncWindow(s_win);
        SDL_SetRenderLogicalPresentation(s_ren, w, h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        s_log_w = w;
        s_log_h = h;
    }

    if (!s_tex || s_tex_w != w || s_tex_h != h) {
        if (s_tex)
            SDL_DestroyTexture(s_tex);
        s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!s_tex)
            return;
        SDL_SetTextureScaleMode(s_tex, SDL_SCALEMODE_PIXELART);
        s_tex_w = w; s_tex_h = h;
    }
    update_pal32();
    if (!SDL_LockTexture(s_tex, NULL, &pix, &tp))
        return;
    for (y = 0; y < h; y++) {
        const u8 *s = src + (size_t)y * pitch;
        u32 *d = (u32 *)((u8 *)pix + (size_t)y * tp);
        for (x = 0; x < w; x++)
            d[x] = pal32[s[x]];
    }
    SDL_UnlockTexture(s_tex);
    SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
    SDL_RenderClear(s_ren);
    SDL_RenderTexture(s_ren, s_tex, NULL, NULL);
    SDL_RenderPresent(s_ren);
}

/* DOS: pick the INDEX8 display mode for a w x h picture; sets s_dos_scale */
static const SDL_DisplayMode *dos_pick(int w, int h, int *scale)
{
    const SDL_DisplayMode *best = NULL;
    int i, pass;

    for (pass = 0; pass < 4 && !best; pass++) {
        int s = (pass == 0 || pass == 2) ? 1 : 2;
        int exact = pass < 2;
        long bestarea = 0x7FFFFFFF;

        for (i = 0; i < s_dos_nmodes; i++) {
            const SDL_DisplayMode *m = s_dos_modes[i];
            long area;
            if (m->format != SDL_PIXELFORMAT_INDEX8)
                continue;
            if (exact ? (m->w != w * s || m->h != h * s) : (m->w < w * s || m->h < h * s))
                continue;
            area = (long)m->w * m->h;
            if (area < bestarea) {
                bestarea = area;
                best = m;
                *scale = s;
            }
        }
    }
    return best;
}

static void present_dos(const u8 *src, int pitch, int w, int h, int composed_direct)
{
    SDL_Surface *surf;
    SDL_Palette *pal;
    int y, x;

    (void)composed_direct;
    if (w != s_disp_w || h != s_disp_h || !s_dos_cur) {
        int scale = 1;
        const SDL_DisplayMode *m = dos_pick(w, h, &scale);
        plat_log("vga: %dx%d -> mode %p %dx%d fmt %x scale %d", w, h, (void *)m, m ? m->w : 0, m ? m->h : 0,
                 m ? (unsigned)m->format : 0u, scale);
        if (m && m != s_dos_cur) {
            SDL_SetWindowFullscreenMode(s_win, m);
            SDL_SetWindowFullscreen(s_win, true);
            SDL_SyncWindow(s_win);
            SDL_DestroyWindowSurface(s_win);    /* recreated at the new mode's size below */
            s_dos_cur = m;
        }
        s_dos_scale = scale;
        s_dos_pal_version = 0;
    }
    surf = SDL_GetWindowSurface(s_win);
    if (!surf || surf->format != SDL_PIXELFORMAT_INDEX8) {
        static int s_warned;
        if (!s_warned++)
            plat_log("vga: window surface %p fmt %x: %s", (void *)surf, surf ? (unsigned)surf->format : 0u,
                     SDL_GetError());
        return;
    }
    s_dos_ox = (surf->w - w * s_dos_scale) / 2;
    s_dos_oy = (surf->h - h * s_dos_scale) / 2;
    if (s_dos_ox < 0) s_dos_ox = 0;
    if (s_dos_oy < 0) s_dos_oy = 0;
    if (s_dos_pal_version != dac_version) {
        SDL_Color cols[256];
        /* SDL3 doesn't give the INDEX8 window surface a palette; without one the backend keeps
         * its own all-black palette (the cause of the black screen seen earlier) */
        pal = SDL_GetSurfacePalette(surf);
        if (!pal)
            pal = SDL_CreateSurfacePalette(surf);
        if (pal) {
            for (x = 0; x < 256; x++) {
                const u8 *c = dac[x & pel_mask];
                cols[x].r = (u8)((c[0] << 2) | (c[0] >> 4));
                cols[x].g = (u8)((c[1] << 2) | (c[1] >> 4));
                cols[x].b = (u8)((c[2] << 2) | (c[2] >> 4));
                cols[x].a = 255;
            }
            SDL_SetPaletteColors(pal, cols, 0, 256);
        }
        s_dos_pal_version = dac_version;
    }
    if (s_dos_border_w != surf->w || s_dos_border_h != surf->h || s_dos_border_pic != w * 4096 + h) {
        SDL_FillSurfaceRect(surf, NULL, 0);     /* clear the letterbox borders once per size */
        s_dos_border_w = surf->w;
        s_dos_border_h = surf->h;
        s_dos_border_pic = w * 4096 + h;
    }
    if (!src) {
        /* compose straight into the window surface when it fits 1:1 (saves a full-frame copy) */
        if (s_dos_scale == 1 && s_dos_ox + w <= surf->w && s_dos_oy + h <= surf->h) {
            compose((u8 *)surf->pixels + (size_t)s_dos_oy * surf->pitch + s_dos_ox, surf->pitch, w, h);
            SDL_UpdateWindowSurface(s_win);
            return;
        }
        src = frame_buffer(w, h);
        if (!src)
            return;
        compose((u8 *)src, w, w, h);
        pitch = w;
    }
    for (y = 0; y < h && (y + 1) * s_dos_scale + s_dos_oy <= surf->h + s_dos_scale; y++) {
        const u8 *s = src + (size_t)y * pitch;
        u8 *d = (u8 *)surf->pixels + (size_t)(y * s_dos_scale + s_dos_oy) * surf->pitch + s_dos_ox;
        int ww = w * s_dos_scale;
        if (s_dos_ox + ww > surf->w)
            ww = surf->w - s_dos_ox;
        if (s_dos_scale == 1) {
            memcpy(d, s, (size_t)ww);
        } else {
            u8 *d2 = d + surf->pitch;
            for (x = 0; x * 2 + 1 < ww; x++)
                d[x * 2] = d[x * 2 + 1] = s[x];
            memcpy(d2, d, (size_t)ww);
        }
    }
    SDL_UpdateWindowSurface(s_win);
}

static void present(void)
{
    int w, h;
    u64 t0, t1;
    const u8 *src;
    int pitch;

    if (!s_win)
        return;
    t0 = plat_ticks_ns();
    get_display_size(&w, &h);
    /* graphics/SVGA: nothing written or reprogrammed since the last present -> same picture
     * (text mode always presents: the cursor blinks and the game writes TEXT_MEM directly) */
    if (s_kind != K_TEXT && !s_dirty && w == s_disp_w && h == s_disp_h) {
        s_next_present = t0 + FRAME_NS;
        return;
    }
    s_dirty = 0;
    if (s_kind == K_SVGA) {
        src = s_svga_fb;
        pitch = w;
        if (!src)
            return;
    } else if (s_dos_surface) {
        src = NULL;                     /* present_dos composes (straight into the window surface) */
        pitch = 0;
    } else {
        src = frame_buffer(w, h);
        if (!src)
            return;
        compose((u8 *)src, w, w, h);
        pitch = w;
    }
    if (s_dos_surface)
        present_dos(src, pitch, w, h, 0);
    else
        present_renderer(src, pitch, w, h);
    s_disp_w = w;
    s_disp_h = h;
    t1 = plat_ticks_ns();
    s_last_cost = t1 - t0;
    s_next_present = t1 + (3 * s_last_cost > FRAME_NS ? 3 * s_last_cost : FRAME_NS);
}

void vga_poll(void)
{
    u64 t, phase;

    t = plat_ticks_ns();
    frame_tick(t, &phase);
    if (t >= s_next_present)
        present();
}

void vga_present_now(void)
{
    present();
}

void vga_toggle_fullscreen(void)
{
    if (!s_win || s_dos_surface)
        return;
    /* from the window's real state (it may start fullscreen, or the window manager changed it) */
    SDL_SetWindowFullscreen(s_win, (SDL_GetWindowFlags(s_win) & SDL_WINDOW_FULLSCREEN) ? false : true);
}

int vga_window_to_screen(float wx, float wy, int *x, int *y)
{
    float lx, ly;
    int px, py;

    if (!s_win)
        return 0;
    if (s_dos_surface) {
        px = (int)((wx - (float)s_dos_ox) / (float)s_dos_scale);
        py = (int)((wy - (float)s_dos_oy) / (float)s_dos_scale);
    } else {
        if (!SDL_RenderCoordinatesFromWindow(s_ren, wx, wy, &lx, &ly))
            return 0;
        if (lx < 0 || ly < 0 || lx >= s_log_w || ly >= s_log_h)
            return 0;
        px = (int)(lx * (float)s_disp_w / s_log_w);
        py = (int)(ly * (float)s_disp_h / s_log_h);
    }
    if (px < 0 || py < 0 || px >= s_disp_w || py >= s_disp_h)
        return 0;
    *x = px;
    *y = py;
    return 1;
}

/* ---- init / quit --------------------------------------------------------------------------------- */
#include "res/icon.h"

/* Window/taskbar icon: the game's own SLICKS.ICO (32x32), plus pixel-doubled 2x/4x versions for
 * high-DPI displays (nearest neighbour, so it stays crisp). The web page uses favicon.ico instead,
 * the Windows .exe has res/slicks.ico as a resource. */
static void vga_set_icon(void)
{
    SDL_Surface *icon = SDL_CreateSurfaceFrom(SLICKS_ICON_W, SLICKS_ICON_H, SDL_PIXELFORMAT_RGBA32,
                                              (void *)s_slicks_icon, SLICKS_ICON_W * 4);
    int k;

    if (!icon)
        return;
    for (k = 2; k <= 4; k *= 2) {
        SDL_Surface *big = SDL_ScaleSurface(icon, SLICKS_ICON_W * k, SLICKS_ICON_H * k, SDL_SCALEMODE_NEAREST);

        if (big) {
            SDL_AddSurfaceAlternateImage(icon, big);
            SDL_DestroySurface(big);
        }
    }
    if (!SDL_SetWindowIcon(s_win, icon))
        plat_log("vga: no window icon: %s", SDL_GetError());
    SDL_DestroySurface(icon);
}

int vga_init(void)
{
    int i;

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        return -1;
    for (i = 0; i < 0x4000; i++)
        plat_text_mem[i] = 0x0720;
    plat_set_video_mode(0x03);
    fr_start = plat_ticks_ns();

    if (VGA_ON_DOS) {
        SDL_DisplayID did;
        int n, have = 0;

#ifdef SDL_HINT_DOS_ALLOW_DIRECT_FRAMEBUFFER
        SDL_SetHint(SDL_HINT_DOS_ALLOW_DIRECT_FRAMEBUFFER, "1");
#endif
        s_win = SDL_CreateWindow(TITLE, 640, 480, SDL_WINDOW_FULLSCREEN);
        if (!s_win)
            return -1;
        did = SDL_GetDisplayForWindow(s_win);
        s_dos_modes = SDL_GetFullscreenDisplayModes(did, &n);
        s_dos_nmodes = s_dos_modes ? n : 0;
        for (i = 0; i < s_dos_nmodes; i++)
            if (s_dos_modes[i]->format == SDL_PIXELFORMAT_INDEX8)
                have = 1;
        plat_log("vga: DOS window %p, %d modes, index8 %d", (void *)s_win, s_dos_nmodes, have);
        /* INDEX8 window surface (fastest: no colour conversion, no scaling for 320x200).
         * SLICKS_NO_INDEX8 forces the renderer path. */
        if (have && !getenv("SLICKS_NO_INDEX8")) {
            s_dos_surface = 1;
        } else {
            plat_log("vga: no INDEX8 display modes, using the renderer path");
        }
    } else {
        /* release builds start fullscreen (desktop resolution, letterboxed, pixel-art scaling),
         * debug builds and SLICKS_WINDOWED=1 in a window; F11 / Alt+Enter toggle. The web page
         * can't go fullscreen without a user gesture, so it starts in the page. */
        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
#if !defined(SLICKS_DEBUG_BUILD) && !defined(SDL_PLATFORM_EMSCRIPTEN)
        if (!getenv("SLICKS_WINDOWED"))
            flags |= SDL_WINDOW_FULLSCREEN;
#endif
        s_win = SDL_CreateWindow(TITLE, 960, 720, flags);
        if (!s_win)
            return -1;
        vga_set_icon();
    }
    if (!s_dos_surface) {
        s_ren = SDL_CreateRenderer(s_win, NULL);
        if (!s_ren) {
            SDL_DestroyWindow(s_win);
            s_win = NULL;
            return -1;
        }
        SDL_SetRenderLogicalPresentation(s_ren, LOGICAL_W, LOGICAL_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
    g_plat_window = s_win;
    s_next_present = 0;
    if (VGA_ON_DOS)
        SDL_HideCursor();       /* the DOS backend draws a software cursor otherwise */
    return 0;
}

void vga_quit(void)
{
    if (s_tex) {
        SDL_DestroyTexture(s_tex);
        s_tex = NULL;
    }
    if (s_ren) {
        SDL_DestroyRenderer(s_ren);
        s_ren = NULL;
    }
    if (s_win) {
        SDL_DestroyWindow(s_win);
        s_win = NULL;
    }
    g_plat_window = NULL;
    if (s_dos_modes) {
        SDL_free(s_dos_modes);
        s_dos_modes = NULL;
    }
    free(s_frame);
    s_frame = NULL;
    s_frame_cap = 0;
    free(s_svga_fb);
    s_svga_fb = NULL;
}
