/*
 * plat.c - core of the SDL3 platform layer: lifecycle, event pump, emulated IRQ0 (PIT/BIOS timer)
 * and IRQ1 (keyboard + BIOS INT 9), I/O port dispatch, BIOS data area and INT 10h/16h/33h,
 * audio output + PC speaker, joysticks, mouse, DOS-style file access, Borland runtime pieces.
 *
 * Everything runs on the main thread inside plat_poll() (except the audio callbacks).
 */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#ifdef __DJGPP__
#include <dpmi.h>               /* DOS exit: the text screen back to B800 (plat_cleanup) */
#include <sys/movedata.h>
#endif
#ifdef SDL_PLATFORM_EMSCRIPTEN
#include <emscripten.h>
#endif
#ifdef _WIN32
#include <direct.h>
#define plat_chdir _chdir
#else
#include <unistd.h>
#define plat_chdir chdir
#endif

#define PLAT_IMPL
#include "plat.h"
#include "plat_int.h"

SDL_Window *g_plat_window;
int g_plat_debug;

u8 plat_bios_data[256];

/* ---- time / log ------------------------------------------------------------------------------------ */

static u64 s_start_ns;
static SDL_ThreadID s_main_tid;

u64 plat_ticks_ns(void)
{
    return SDL_GetTicksNS() - s_start_ns;
}

u32 plat_ticks_ms(void)
{
    return (u32)(plat_ticks_ns() / 1000000u);
}

void plat_log(const char *fmt, ...)
{
    va_list ap;

    if (!g_plat_debug)
        return;
    {
        /* a file, so it also works under DOS (no stderr redirection there) and in GUI builds */
        static FILE *s_log;
        if (!s_log)
            s_log = fopen("SLICKS.LOG", "w");
        if (!s_log)
            return;
        va_start(ap, fmt);
        vfprintf(s_log, fmt, ap);
        va_end(ap);
        fputc('\n', s_log);
        fflush(s_log);
    }
}

/* ======================================================================================================
 *  Case-insensitive path resolution (DOS file semantics on case-sensitive file systems)
 * ====================================================================================================== */

typedef struct FindName {
    const char *want;
    char found[260];
    int exact;
} FindName;

static SDL_EnumerationResult SDLCALL find_name_cb(void *ud, const char *dirname, const char *fname)
{
    FindName *f = ud;

    (void)dirname;
    if (SDL_strcmp(fname, f->want) == 0) {
        SDL_strlcpy(f->found, fname, sizeof f->found);
        f->exact = 1;
        return SDL_ENUM_SUCCESS;                /* stop */
    }
    if (!f->found[0] && SDL_strcasecmp(fname, f->want) == 0)
        SDL_strlcpy(f->found, fname, sizeof f->found);
    return SDL_ENUM_CONTINUE;
}

/* name of the entry in dir that matches 'want' ignoring case (exact match preferred); 0 if none */
static int dir_find(const char *dir, const char *want, char *out, size_t sz)
{
    FindName f;

    f.want = want;
    f.found[0] = 0;
    f.exact = 0;
    SDL_EnumerateDirectory(dir[0] ? dir : ".", find_name_cb, &f);
    if (!f.found[0])
        return 0;
    SDL_strlcpy(out, f.found, sz);
    return 1;
}

static int path_exists(const char *p)
{
    SDL_PathInfo info;

    return SDL_GetPathInfo(p, &info);
}

/* Convert '\\' to '/' and match every component case-insensitively against what exists on disk.
 * Components that don't exist (and everything after) are copied as given. */
static void resolve_path(const char *in, char *out, size_t sz)
{
    char tmp[512];
    size_t o = 0, i;
    const char *p;
    int raw = 0;

    for (i = 0; in[i] && i < sizeof tmp - 1; i++)
        tmp[i] = in[i] == '\\' ? '/' : in[i];
    tmp[i] = 0;
    if (path_exists(tmp)) {
        SDL_strlcpy(out, tmp, sz);
        return;
    }
    out[0] = 0;
    p = tmp;
    if (*p == '/') {                                /* absolute */
        out[o++] = '/';
        p++;
    } else if (isalpha((u8)p[0]) && p[1] == ':') {  /* drive letter (Windows/DOS) */
        out[o++] = *p++;
        out[o++] = *p++;
        if (*p == '/')
            out[o++] = *p++;
    }
    out[o] = 0;
    while (*p) {
        size_t len = strcspn(p, "/");
        char comp[260], match[260];

        if (len == 0) {
            p++;
            continue;
        }
        if (len >= sizeof comp)
            len = sizeof comp - 1;
        memcpy(comp, p, len);
        comp[len] = 0;
        if (o > 0 && out[o - 1] != '/' && out[o - 1] != ':' && o + 1 < sz)
            out[o++] = '/';
        out[o] = 0;
        if (!raw && strcmp(comp, ".") && strcmp(comp, "..")) {
            if (dir_find(out, comp, match, sizeof match))
                SDL_strlcpy(comp, match, sizeof comp);
            else
                raw = 1;
        }
        SDL_strlcpy(out + o, comp, sz - o);
        o = strlen(out);
        p += len;
        while (*p == '/')
            p++;
    }
}

static void convert_slashes(const char *in, char *out, size_t sz)
{
    size_t i;

    for (i = 0; in[i] && i + 1 < sz; i++)
        out[i] = in[i] == '\\' ? '/' : in[i];
    out[i] = 0;
}

FILE *plat_fopen(const char *name, const char *mode)
{
    char conv[512], res[512];
    FILE *f;

    convert_slashes(name, conv, sizeof conv);
    if (mode[0] == 'r') {
        f = fopen(conv, mode);
        if (f)
            return f;
    }
    resolve_path(name, res, sizeof res);        /* "w"/"a": reuse an existing file of other case */
    return fopen(res, mode);
}

int plat_remove(const char *name)
{
    char res[512];

    resolve_path(name, res, sizeof res);
    return remove(res);
}

int plat_rename(const char *from, const char *to)
{
    char a[512], b[512];

    resolve_path(from, a, sizeof a);
    resolve_path(to, b, sizeof b);
    return rename(a, b);
}

/* ---- findfirst / findnext ---------------------------------------------------------------------------- */

typedef struct FindEntry {
    char name[13];
    u32 size;
    u16 date, time;
} FindEntry;

typedef struct FindState {
    FindEntry *e;
    int count, cap, pos;
    char dir[512];
    char pat_base[16], pat_ext[16];
} FindState;

/* live search states; findfirst on a new ffblk can't tell if an old one was abandoned, so the
 * oldest states are freed when the table is full (a search that is still in use is never that old) */
#define MAX_FIND 8
static FindState *s_find[MAX_FIND];
static int s_find_next;

static int find_state_valid(const void *p)
{
    int i;

    for (i = 0; i < MAX_FIND; i++)
        if (p && s_find[i] == p)
            return 1;
    return 0;
}

static void find_state_free(FindState *st)
{
    int i;

    for (i = 0; i < MAX_FIND; i++)
        if (s_find[i] == st)
            s_find[i] = NULL;
    free(st->e);
    free(st);
}

/* '*' and '?' match within one 8.3 component; '?' may also match nothing at the end of the name */
static int glob_match(const char *p, const char *s)
{
    while (*p) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for (;; s++) {
                if (glob_match(p, s))
                    return 1;
                if (!*s)
                    return 0;
            }
        }
        if (*p == '?') {
            p++;
            if (*s)
                s++;
            continue;
        }
        if (tolower((u8)*p) != tolower((u8)*s))
            return 0;
        p++;
        s++;
    }
    return *s == 0;
}

static int dos_name_match(const FindState *st, const char *name)
{
    char base[16], ext[16];
    const char *dot = strchr(name, '.');
    size_t bl = dot ? (size_t)(dot - name) : strlen(name);

    if (bl > 8 || (dot && strlen(dot + 1) > 3))
        return 0;
    memcpy(base, name, bl);
    base[bl] = 0;
    SDL_strlcpy(ext, dot ? dot + 1 : "", sizeof ext);
    return glob_match(st->pat_base, base) && glob_match(st->pat_ext, ext);
}

static int find_cmp(const void *a, const void *b)
{
    return SDL_strcasecmp(((const FindEntry *)a)->name, ((const FindEntry *)b)->name);
}

static SDL_EnumerationResult SDLCALL find_enum_cb(void *ud, const char *dirname, const char *fname)
{
    FindState *st = ud;
    char full[768];
    SDL_PathInfo info;
    SDL_DateTime dt;
    FindEntry *e;

    if (strlen(fname) > 12 || !dos_name_match(st, fname))
        return SDL_ENUM_CONTINUE;
    SDL_snprintf(full, sizeof full, "%s%s%s", dirname, (dirname[0] && dirname[strlen(dirname) - 1] != '/') ? "/" : "", fname);
    if (!SDL_GetPathInfo(full, &info) || info.type != SDL_PATHTYPE_FILE)
        return SDL_ENUM_CONTINUE;
    if (st->count == st->cap) {
        FindEntry *n = realloc(st->e, (size_t)(st->cap ? st->cap * 2 : 32) * sizeof *n);
        if (!n)
            return SDL_ENUM_FAILURE;
        st->e = n;
        st->cap = st->cap ? st->cap * 2 : 32;
    }
    e = &st->e[st->count++];
    memset(e, 0, sizeof *e);
    SDL_strlcpy(e->name, fname, sizeof e->name);
    e->size = (u32)info.size;
    if (SDL_TimeToDateTime(info.modify_time, &dt, true)) {
        e->date = (u16)(((dt.year - 1980) << 9) | (dt.month << 5) | dt.day);
        e->time = (u16)((dt.hour << 11) | (dt.minute << 5) | (dt.second / 2));
    }
    return SDL_ENUM_CONTINUE;
}

static int find_deliver(struct ffblk *ff, FindState *st)
{
    FindEntry *e;

    if (st->pos >= st->count) {
        find_state_free(st);
        ff->ff_priv = NULL;
        return -1;
    }
    e = &st->e[st->pos++];
    memset(ff->ff_reserved, 0, sizeof ff->ff_reserved);
    ff->ff_attrib = 0;
    ff->ff_ftime = e->time;
    ff->ff_fdate = e->date;
    ff->ff_fsize = (i32)e->size;
    memcpy(ff->ff_name, e->name, sizeof ff->ff_name);
    return 0;
}

int plat_findfirst(const char *pattern, struct ffblk *ff, int attrib)
{
    char conv[512], dir[512], *sl, *dot;
    const char *fpat;
    FindState *st;

    (void)attrib;
    ff->ff_priv = NULL;
    convert_slashes(pattern, conv, sizeof conv);
    sl = strrchr(conv, '/');
    if (!sl && conv[0] && conv[1] == ':')
        sl = conv + 1;                          /* "C:*.SS" */
    if (sl) {
        char keep = *sl;
        *sl = 0;
        fpat = sl + 1;
        resolve_path(conv[0] ? conv : "/", dir, sizeof dir);
        if (!conv[0] && keep == '/')
            SDL_strlcpy(dir, "/", sizeof dir);
    } else {
        fpat = conv;
        SDL_strlcpy(dir, ".", sizeof dir);
    }
    st = calloc(1, sizeof *st);
    if (!st)
        return -1;
    SDL_strlcpy(st->dir, dir, sizeof st->dir);
    SDL_strlcpy(st->pat_base, fpat, sizeof st->pat_base);
    dot = strchr(st->pat_base, '.');
    if (dot) {
        *dot = 0;
        SDL_strlcpy(st->pat_ext, dot + 1, sizeof st->pat_ext);
    } else {
        SDL_strlcpy(st->pat_ext, strchr(st->pat_base, '*') ? "*" : "", sizeof st->pat_ext);
    }
    SDL_EnumerateDirectory(dir, find_enum_cb, st);
    if (st->count > 1)
        qsort(st->e, (size_t)st->count, sizeof *st->e, find_cmp);
    if (s_find[s_find_next])
        find_state_free(s_find[s_find_next]);   /* oldest abandoned search */
    s_find[s_find_next] = st;
    s_find_next = (s_find_next + 1) % MAX_FIND;
    ff->ff_priv = st;
    return find_deliver(ff, st);
}

int plat_findnext(struct ffblk *ff)
{
    if (!find_state_valid(ff->ff_priv))
        return -1;
    return find_deliver(ff, ff->ff_priv);
}

/* ======================================================================================================
 *  Emulated interrupts, PIT, PIC
 * ====================================================================================================== */

static void (*s_handler[10])(void);     /* game handlers for vector 8/9 (NULL = BIOS) */
static void (*s_prev[10])(void);        /* handler that was installed before (NULL = BIOS) */
static int  s_chain[10];

static int s_disable_count;
static int s_in_poll;

/* PIT channel 0 */
#define PIT_HZ 1193182ULL
static u32 s_pit_div = 65536;
static int s_pit_rw = 3, s_pit_phase;       /* access mode, which byte is next (0 lo, 1 hi) */
static u8  s_pit_tmp;
static int s_pit_rd_phase;
static int s_pit_latched;
static u16 s_pit_latch;
static u64 s_pit_last_ns;                   /* time of the last IRQ0 (or divisor change) */

/* PIC / keyboard controller / misc port state */
static u8 s_pic_mask[2];
static u8 s_port61;
static u8 s_port60;

static u64 pit_period_ns(void)
{
    return ((u64)s_pit_div * 1000000000ULL + PIT_HZ / 2) / PIT_HZ;
}

/* ---- BIOS data area ---------------------------------------------------------------------------------- */

static u32 bda_get32(int off)
{
    u32 v;

    memcpy(&v, plat_bios_data + off, 4);
    return v;
}

static void bda_set32(int off, u32 v)
{
    memcpy(plat_bios_data + off, &v, 4);
}

static void bios_irq0(void)
{
    u32 t = bda_get32(0x6C) + 1;

    if (t >= 0x1800B0u) {                   /* midnight */
        t = 0;
        plat_bios_data[0x70] = 1;
    }
    bda_set32(0x6C, t);
}

/* keyboard: emulated BIOS INT 9 (defined below) */
static void bios_irq1(void);

static void run_vector(int vec)
{
    if (s_handler[vec]) {
        s_handler[vec]();
        if (s_chain[vec]) {
            if (s_prev[vec])
                s_prev[vec]();
            else if (vec == 8)
                bios_irq0();
            else
                bios_irq1();
        }
    } else if (vec == 8) {
        bios_irq0();
    } else {
        bios_irq1();
    }
}

int plat_isr_install(int vec, void (*fn)(void), int chain, PlatIsr *save)
{
    if (vec != 8 && vec != 9)
        return 1;
    if (save) {
        save->vec = vec;
        save->installed = 1;
        save->old = s_handler[vec];
    }
    s_prev[vec] = s_handler[vec];
    s_handler[vec] = fn;
    s_chain[vec] = chain;
    return 0;
}

void plat_isr_restore(PlatIsr *save)
{
    if (!save || !save->installed)
        return;
    s_handler[save->vec] = save->old;
    s_chain[save->vec] = 0;
    s_prev[save->vec] = NULL;
    save->installed = 0;
}

void plat_isr_call_old(PlatIsr *save)
{
    if (save->old)
        save->old();
    else if (save->vec == 8)
        bios_irq0();
    else
        bios_irq1();
}

/* ---- audio lock (cli/sti) ------------------------------------------------------------------------------- */

static SDL_AudioStream *s_astream;
static int s_astream_locked;

void plat_disable(void)
{
    if (SDL_GetCurrentThreadID() != s_main_tid)
        return;                             /* from the audio thread: already exclusive */
    if (s_disable_count++ == 0 && s_astream && !s_astream_locked) {
        SDL_LockAudioStream(s_astream);
        s_astream_locked = 1;
    }
}

void plat_enable(void)
{
    if (SDL_GetCurrentThreadID() != s_main_tid)
        return;
    if (s_disable_count > 0 && --s_disable_count == 0 && s_astream_locked) {
        s_astream_locked = 0;
        SDL_UnlockAudioStream(s_astream);
    }
}

/* ======================================================================================================
 *  Keyboard: SDL events -> set-1 scancodes (IRQ1), emulated BIOS INT 9 and key buffer
 * ====================================================================================================== */

static u16 s_sc_map[SDL_SCANCODE_COUNT];    /* SDL scancode -> set-1 code | 0x100 if E0-prefixed */
static u8  s_held[SDL_SCANCODE_COUNT];      /* key is down (sent make) */
static u8  s_swallow[SDL_SCANCODE_COUNT];   /* key handled by us (Alt+Enter, F11): drop its release */

static void init_scancode_map(void)
{
    static const struct { int sdl; u16 code; } t[] = {
        {SDL_SCANCODE_ESCAPE, 0x01}, {SDL_SCANCODE_1, 0x02}, {SDL_SCANCODE_2, 0x03}, {SDL_SCANCODE_3, 0x04},
        {SDL_SCANCODE_4, 0x05}, {SDL_SCANCODE_5, 0x06}, {SDL_SCANCODE_6, 0x07}, {SDL_SCANCODE_7, 0x08},
        {SDL_SCANCODE_8, 0x09}, {SDL_SCANCODE_9, 0x0A}, {SDL_SCANCODE_0, 0x0B}, {SDL_SCANCODE_MINUS, 0x0C},
        {SDL_SCANCODE_EQUALS, 0x0D}, {SDL_SCANCODE_BACKSPACE, 0x0E}, {SDL_SCANCODE_TAB, 0x0F},
        {SDL_SCANCODE_Q, 0x10}, {SDL_SCANCODE_W, 0x11}, {SDL_SCANCODE_E, 0x12}, {SDL_SCANCODE_R, 0x13},
        {SDL_SCANCODE_T, 0x14}, {SDL_SCANCODE_Y, 0x15}, {SDL_SCANCODE_U, 0x16}, {SDL_SCANCODE_I, 0x17},
        {SDL_SCANCODE_O, 0x18}, {SDL_SCANCODE_P, 0x19}, {SDL_SCANCODE_LEFTBRACKET, 0x1A},
        {SDL_SCANCODE_RIGHTBRACKET, 0x1B}, {SDL_SCANCODE_RETURN, 0x1C}, {SDL_SCANCODE_LCTRL, 0x1D},
        {SDL_SCANCODE_A, 0x1E}, {SDL_SCANCODE_S, 0x1F}, {SDL_SCANCODE_D, 0x20}, {SDL_SCANCODE_F, 0x21},
        {SDL_SCANCODE_G, 0x22}, {SDL_SCANCODE_H, 0x23}, {SDL_SCANCODE_J, 0x24}, {SDL_SCANCODE_K, 0x25},
        {SDL_SCANCODE_L, 0x26}, {SDL_SCANCODE_SEMICOLON, 0x27}, {SDL_SCANCODE_APOSTROPHE, 0x28},
        {SDL_SCANCODE_GRAVE, 0x29}, {SDL_SCANCODE_LSHIFT, 0x2A}, {SDL_SCANCODE_BACKSLASH, 0x2B},
        {SDL_SCANCODE_Z, 0x2C}, {SDL_SCANCODE_X, 0x2D}, {SDL_SCANCODE_C, 0x2E}, {SDL_SCANCODE_V, 0x2F},
        {SDL_SCANCODE_B, 0x30}, {SDL_SCANCODE_N, 0x31}, {SDL_SCANCODE_M, 0x32}, {SDL_SCANCODE_COMMA, 0x33},
        {SDL_SCANCODE_PERIOD, 0x34}, {SDL_SCANCODE_SLASH, 0x35}, {SDL_SCANCODE_RSHIFT, 0x36},
        {SDL_SCANCODE_KP_MULTIPLY, 0x37}, {SDL_SCANCODE_LALT, 0x38}, {SDL_SCANCODE_SPACE, 0x39},
        {SDL_SCANCODE_CAPSLOCK, 0x3A}, {SDL_SCANCODE_F1, 0x3B}, {SDL_SCANCODE_F2, 0x3C},
        {SDL_SCANCODE_F3, 0x3D}, {SDL_SCANCODE_F4, 0x3E}, {SDL_SCANCODE_F5, 0x3F}, {SDL_SCANCODE_F6, 0x40},
        {SDL_SCANCODE_F7, 0x41}, {SDL_SCANCODE_F8, 0x42}, {SDL_SCANCODE_F9, 0x43}, {SDL_SCANCODE_F10, 0x44},
        {SDL_SCANCODE_NUMLOCKCLEAR, 0x45}, {SDL_SCANCODE_SCROLLLOCK, 0x46}, {SDL_SCANCODE_KP_7, 0x47},
        {SDL_SCANCODE_KP_8, 0x48}, {SDL_SCANCODE_KP_9, 0x49}, {SDL_SCANCODE_KP_MINUS, 0x4A},
        {SDL_SCANCODE_KP_4, 0x4B}, {SDL_SCANCODE_KP_5, 0x4C}, {SDL_SCANCODE_KP_6, 0x4D},
        {SDL_SCANCODE_KP_PLUS, 0x4E}, {SDL_SCANCODE_KP_1, 0x4F}, {SDL_SCANCODE_KP_2, 0x50},
        {SDL_SCANCODE_KP_3, 0x51}, {SDL_SCANCODE_KP_0, 0x52}, {SDL_SCANCODE_KP_PERIOD, 0x53},
        {SDL_SCANCODE_NONUSBACKSLASH, 0x56}, {SDL_SCANCODE_F11, 0x57}, {SDL_SCANCODE_F12, 0x58},
        /* grey (E0-prefixed) keys */
        {SDL_SCANCODE_KP_ENTER, 0x11C}, {SDL_SCANCODE_RCTRL, 0x11D}, {SDL_SCANCODE_KP_DIVIDE, 0x135},
        {SDL_SCANCODE_RALT, 0x138}, {SDL_SCANCODE_HOME, 0x147}, {SDL_SCANCODE_UP, 0x148},
        {SDL_SCANCODE_PAGEUP, 0x149}, {SDL_SCANCODE_LEFT, 0x14B}, {SDL_SCANCODE_RIGHT, 0x14D},
        {SDL_SCANCODE_END, 0x14F}, {SDL_SCANCODE_DOWN, 0x150}, {SDL_SCANCODE_PAGEDOWN, 0x151},
        {SDL_SCANCODE_INSERT, 0x152}, {SDL_SCANCODE_DELETE, 0x153}, {SDL_SCANCODE_LGUI, 0x15B},
        {SDL_SCANCODE_RGUI, 0x15C}, {SDL_SCANCODE_APPLICATION, 0x15D},
    };
    size_t i;

    for (i = 0; i < sizeof t / sizeof t[0]; i++)
        s_sc_map[t[i].sdl] = t[i].code;
}

#define KEY_MIN_DOWN_NS 150000000ull  /* min. time a key reads as held (see plat_poll); a menu loop
                                         * iteration can take longer than 60 ms */
#define PAD_KEY_MIN_DOWN_NS 100000000ull /* the same for keys made by gamepads: below the 110 ms
                                         * after which the menus' kbd_get_key repeats a held key,
                                         * so a quick button press is one key press */
/* IRQ1 byte queue (what the keyboard controller would deliver) */
#define KQ_SIZE 512
static u8 s_kq[KQ_SIZE];
static u8 s_kq_pad[KQ_SIZE];                    /* byte came from a gamepad (shorter min. hold) */
static int s_kq_head, s_kq_tail;
static u8 s_kq_from_pad;                        /* set while the menu-key translation pushes */

static void kq_push(u8 b)
{
    int n = (s_kq_tail + 1) % KQ_SIZE;

    if (n != s_kq_head) {
        s_kq[s_kq_tail] = b;
        s_kq_pad[s_kq_tail] = s_kq_from_pad;
        s_kq_tail = n;
    }
}

static void kq_push_make(u16 code, int release)
{
    u8 b = (u8)((code & 0x7f) | (release ? 0x80 : 0));

    if (code & 0x100)
        kq_push(0xE0);
    kq_push(b);
}

static void key_event(SDL_Scancode sc, int down, int repeat)
{
    u16 code;

    if (sc <= 0 || sc >= SDL_SCANCODE_COUNT)
        return;
    /* Alt+Enter and F11 toggle full screen and never reach the game */
    if (down && !repeat && (sc == SDL_SCANCODE_F11 ||
        (sc == SDL_SCANCODE_RETURN && (SDL_GetModState() & SDL_KMOD_ALT)))) {
        vga_toggle_fullscreen();
        s_swallow[sc] = 1;
        return;
    }
    if (s_swallow[sc]) {
        if (!down)
            s_swallow[sc] = 0;
        return;
    }
    if (sc == SDL_SCANCODE_PAUSE) {             /* E1 1D 45 E1 9D C5, make only */
        if (down && !repeat) {
            static const u8 seq[] = {0xE1, 0x1D, 0x45, 0xE1, 0x9D, 0xC5};
            size_t i;

            for (i = 0; i < sizeof seq; i++)
                kq_push(seq[i]);
        }
        return;
    }
    if (sc == SDL_SCANCODE_PRINTSCREEN) {       /* E0 2A E0 37 / E0 B7 E0 AA */
        if (down) {
            if (!repeat) {
                kq_push(0xE0); kq_push(0x2A); kq_push(0xE0); kq_push(0x37);
            }
        } else {
            kq_push(0xE0); kq_push(0xB7); kq_push(0xE0); kq_push(0xAA);
        }
        return;
    }
    code = s_sc_map[sc];
    if (!code)
        return;
    if (down) {
        s_held[sc] = 1;
        kq_push_make(code, 0);                  /* repeat events = typematic make codes */
    } else if (s_held[sc]) {
        s_held[sc] = 0;
        kq_push_make(code, 1);
    }
}

static void release_all_keys(void)
{
    int sc;

    for (sc = 0; sc < SDL_SCANCODE_COUNT; sc++)
        if (s_held[sc])
            key_event((SDL_Scancode)sc, 0, 0);
}

/* ---- emulated BIOS keyboard (INT 9 translation + INT 16h buffer) -------------------------------------- */

#define KEY_GREY 0x10000u                       /* flag in buffer entries: E0-prefixed key */
#define KB_BUF 16
static u32 s_kb[KB_BUF];
static int s_kb_head, s_kb_tail;                /* indexes; empty when equal */

static u8  s_kb_down[2][128];                   /* [E0][code] currently held (typematic detection) */
static int s_kb_e0, s_kb_skip;

static void kb_mirror_bda(void)
{
    plat_bios_data[0x1A] = (u8)(0x1E + 2 * s_kb_head);
    plat_bios_data[0x1B] = 0;
    plat_bios_data[0x1C] = (u8)(0x1E + 2 * s_kb_tail);
    plat_bios_data[0x1D] = 0;
}

static void kb_put(u32 key)
{
    int n = (s_kb_tail + 1) % KB_BUF;

    if (n == s_kb_head)
        return;                                 /* full: the BIOS beeps and drops */
    s_kb[s_kb_tail] = key;
    plat_bios_data[0x1E + 2 * s_kb_tail] = (u8)key;
    plat_bios_data[0x1F + 2 * s_kb_tail] = (u8)(key >> 8);
    s_kb_tail = n;
    kb_mirror_bda();
}

static int kb_empty(void)
{
    return s_kb_head == s_kb_tail;
}

static u32 kb_get(void)
{
    u32 k = s_kb[s_kb_head];

    s_kb_head = (s_kb_head + 1) % KB_BUF;
    kb_mirror_bda();
    return k;
}

/* US keyboard BIOS tables for scancodes 0x00..0x39 */
static const char s_ascii_norm[] =
    "\0\x1b" "1234567890-=\b\t" "qwertyuiop[]\r\0" "asdfghjkl;'`\0\\" "zxcvbnm,./\0*\0 ";
static const char s_ascii_shift[] =
    "\0\x1b" "!@#$%^&*()_+\b\0" "QWERTYUIOP{}\r\0" "ASDFGHJKL:\"~\0|" "ZXCVBNM<>?\0*\0 ";
typedef char s_ascii_size_check[(sizeof s_ascii_norm == 0x3A + 1 && sizeof s_ascii_shift == 0x3A + 1) ? 1 : -1];

/* translate a make code to scancode<<8 | ascii (| KEY_GREY); 0 = no key */
static u32 kb_translate(int code, int ext, u8 f17)
{
    int shift = (f17 & 3) != 0, ctrl = (f17 & 4) != 0, alt = (f17 & 8) != 0;
    int caps = (f17 & 0x40) != 0, num = (f17 & 0x20) != 0;
    int ch;
    u32 grey = ext ? KEY_GREY : 0;

    /* function keys: F1-F10 3B.., +0x19 shift, +0x23 ctrl, +0x2D alt; F11/F12 85/86 +2/+4/+6 */
    if (code >= 0x3B && code <= 0x44) {
        int sc = code + (alt ? 0x2D : ctrl ? 0x23 : shift ? 0x19 : 0);
        return (u32)sc << 8;
    }
    if (code == 0x57 || code == 0x58) {
        int sc = 0x85 + (code - 0x57) + (alt ? 6 : ctrl ? 4 : shift ? 2 : 0);
        return (u32)sc << 8;
    }
    if (ext) {
        switch (code) {
        case 0x1C: return (0x1Cu << 8) | (ctrl ? 0x0A : 0x0D) | grey;      /* keypad Enter */
        case 0x35: return (0x35u << 8) | '/' | grey;                        /* keypad / */
        case 0x47: case 0x48: case 0x49: case 0x4B: case 0x4D: case 0x4F: case 0x50:
        case 0x51: case 0x52: case 0x53: {
            int sc = code;
            if (ctrl) {
                switch (code) {
                case 0x47: sc = 0x77; break;
                case 0x49: sc = 0x84; break;
                case 0x4B: sc = 0x73; break;
                case 0x4D: sc = 0x74; break;
                case 0x4F: sc = 0x75; break;
                case 0x51: sc = 0x76; break;
                }
            }
            return ((u32)sc << 8) | grey;
        }
        default:
            return 0;                           /* ctrl/alt/gui/menu: no key */
        }
    }
    if (code >= 0x47 && code <= 0x53 && code != 0x4A && code != 0x4E) {    /* keypad */
        static const char padch[] = "789-456+1230.";
        if ((num != shift) && !ctrl && !alt)
            return ((u32)code << 8) | (u8)padch[code - 0x47];
        return (u32)code << 8;
    }
    if (code == 0x4A) return (0x4Au << 8) | (ctrl ? 0 : '-');
    if (code == 0x4E) return (0x4Eu << 8) | (ctrl ? 0 : '+');
    if (code == 0x37) return (0x37u << 8) | '*';
    if (code > 0x39)
        return 0;
    ch = (u8)(shift ? s_ascii_shift[code] : s_ascii_norm[code]);
    if (code == 0x1D || code == 0x2A || code == 0x36 || code == 0x38 || code == 0x3A || code == 0)
        return 0;                               /* modifiers are not keys */
    if (isalpha(ch)) {
        if (alt)
            ch = 0;
        else if (ctrl)
            ch &= 0x1f;
        else if (caps)
            ch = shift ? tolower(ch) : toupper(ch);
    } else if (alt) {
        if (code >= 0x02 && code <= 0x0D)       /* Alt+digit/-/= */
            return (u32)(0x76 + code) << 8;
        if (code != 0x01 && code != 0x39 && code != 0x0E && code != 0x0F && code != 0x1C)
            ch = 0;
        else if (code == 0x0F)
            return 0xA500u;
        else
            ch = code == 0x01 ? 0x1b : code == 0x39 ? ' ' : 0;
    } else if (ctrl) {
        switch (code) {
        case 0x03: ch = 0; break;               /* Ctrl+2 = 0300 */
        case 0x07: ch = 0x1E; break;
        case 0x0C: ch = 0x1F; break;
        case 0x1A: ch = 0x1B; break;
        case 0x1B: ch = 0x1D; break;
        case 0x2B: ch = 0x1C; break;
        case 0x1C: ch = 0x0A; break;
        case 0x0E: ch = 0x7F; break;
        case 0x0F: return 0x9400u;
        case 0x01: case 0x39: break;
        default:
            if (code >= 0x02 && code <= 0x0B)
                return 0;                       /* no BIOS key for the other Ctrl+digits */
            break;
        }
    } else if (shift && code == 0x0F) {
        ch = 0;                                 /* Shift+Tab = 0F00 */
    }
    return ((u32)code << 8) | (u32)ch;
}

/* emulated BIOS INT 9: byte at port 60h */
static void bios_irq1(void)
{
    u8 sc = s_port60, *f17 = &plat_bios_data[0x17], *f18 = &plat_bios_data[0x18];
    int brk, code, ext;

    if (s_kb_skip) {                            /* rest of the Pause sequence */
        s_kb_skip--;
        return;
    }
    if (sc == 0xE0) {
        s_kb_e0 = 1;
        return;
    }
    if (sc == 0xE1) {
        s_kb_skip = 2;
        return;
    }
    brk = sc & 0x80;
    code = sc & 0x7f;
    ext = s_kb_e0;
    s_kb_e0 = 0;
    if (ext && (code == 0x2A || code == 0x36))
        return;                                 /* fake shifts around PrintScreen/Insert etc. */

    if (brk) {
        s_kb_down[ext][code] = 0;
        switch (code) {
        case 0x2A: if (!ext) *f17 &= ~2; break;
        case 0x36: if (!ext) *f17 &= ~1; break;
        case 0x1D: if (!ext) { *f17 &= ~4; *f18 &= ~1; } else *f17 &= ~4; break;
        case 0x38: if (!ext) { *f17 &= ~8; *f18 &= ~2; } else *f17 &= ~8; break;
        case 0x3A: if (!ext) *f18 &= ~0x40; break;
        case 0x45: if (!ext) *f18 &= ~0x20; break;
        case 0x46: if (!ext) *f18 &= ~0x10; break;
        case 0x52: if (ext) *f18 &= ~0x80; break;
        }
        return;
    }
    {
        int repeat = s_kb_down[ext][code];
        u32 key;

        s_kb_down[ext][code] = 1;
        switch (code) {
        case 0x2A: if (!ext) *f17 |= 2; return;
        case 0x36: if (!ext) *f17 |= 1; return;
        case 0x1D: if (!ext) { *f17 |= 4; *f18 |= 1; } else *f17 |= 4; return;
        case 0x38: if (!ext) { *f17 |= 8; *f18 |= 2; } else *f17 |= 8; return;
        case 0x3A: if (!ext) { *f18 |= 0x40; if (!repeat) *f17 ^= 0x40; } return;
        case 0x45: if (!ext) { *f18 |= 0x20; if (!repeat) *f17 ^= 0x20; } return;
        case 0x46: if (!ext) { *f18 |= 0x10; if (!repeat) *f17 ^= 0x10; } return;
        }
        if (ext && code == 0x52) {              /* Insert: toggles insert state, also a key */
            *f18 |= 0x80;
            if (!repeat)
                *f17 ^= 0x80;
        }
        key = kb_translate(code, ext, *f17);
        if (key)
            kb_put(key);
    }
}

/* ======================================================================================================
 *  Joysticks and mouse
 * ====================================================================================================== */

#define MAX_JOY 8
static struct {
    SDL_JoystickID id;                          /* 0 = free slot */
    SDL_Gamepad *pad;
    SDL_Joystick *joy;
} s_joy[MAX_JOY];

static void joy_add(SDL_JoystickID id, int gamepad)
{
    int i, slot = -1;

    for (i = 0; i < MAX_JOY; i++) {
        if (s_joy[i].id == id)
            return;
        if (s_joy[i].id == 0 && slot < 0)
            slot = i;
    }
    if (slot < 0)
        return;
    s_joy[slot].pad = NULL;
    s_joy[slot].joy = NULL;
    if (gamepad)
        s_joy[slot].pad = SDL_OpenGamepad(id);
    else
        s_joy[slot].joy = SDL_OpenJoystick(id);
    if (s_joy[slot].pad || s_joy[slot].joy) {
        s_joy[slot].id = id;
        plat_log("plat: %s %d: %s", gamepad ? "gamepad" : "joystick", slot + 1,
                 gamepad ? SDL_GetGamepadName(s_joy[slot].pad) : SDL_GetJoystickName(s_joy[slot].joy));
    }
}

static void joy_remove(SDL_JoystickID id)
{
    int i;

    for (i = 0; i < MAX_JOY; i++) {
        if (s_joy[i].id != id)
            continue;
        if (s_joy[i].pad)
            SDL_CloseGamepad(s_joy[i].pad);
        if (s_joy[i].joy)
            SDL_CloseJoystick(s_joy[i].joy);
        s_joy[i].id = 0;
        s_joy[i].pad = NULL;
        s_joy[i].joy = NULL;
        return;
    }
}

static void joy_scan(void)
{
    int n, i;
    SDL_JoystickID *ids = SDL_GetJoysticks(&n);

    for (i = 0; ids && i < n; i++)
        joy_add(ids[i], SDL_IsGamepad(ids[i]));
    SDL_free(ids);
}

int plat_joy_count(void)
{
    int i, n = 0;

    for (i = 0; i < MAX_JOY; i++)
        if (s_joy[i].id != 0)
            n = i + 1;
    return n;
}

int plat_joy_kind(int index)
{
    plat_poll();
    if (index < 0 || index >= MAX_JOY || s_joy[index].id == 0)
        return PLAT_JOY_NONE;
    return s_joy[index].pad ? PLAT_JOY_GAMEPAD : PLAT_JOY_JOYSTICK;
}

static int axis100(int v)
{
    if (v > -3000 && v < 3000)                  /* dead zone ~9% */
        return 0;
    return v * 100 / 32767;
}

/* gamepad state without polling (also used by the menu-key translation inside plat_poll) */
static int pad_state(int index, PlatPad *p)
{
    static const struct { SDL_GamepadButton b; unsigned bit; } map[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, PAD_A}, {SDL_GAMEPAD_BUTTON_EAST, PAD_B},
        {SDL_GAMEPAD_BUTTON_WEST, PAD_X}, {SDL_GAMEPAD_BUTTON_NORTH, PAD_Y},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, PAD_LB}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PAD_RB},
        {SDL_GAMEPAD_BUTTON_START, PAD_START}, {SDL_GAMEPAD_BUTTON_BACK, PAD_BACK},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, PAD_UP}, {SDL_GAMEPAD_BUTTON_DPAD_DOWN, PAD_DOWN},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, PAD_LEFT}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, PAD_RIGHT},
    };
    SDL_Gamepad *g;
    size_t i;

    p->lx = p->ly = 0;
    p->buttons = 0;
    if (index < 0 || index >= MAX_JOY || !s_joy[index].pad)
        return 0;
    g = s_joy[index].pad;
    p->lx = axis100(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTX));
    p->ly = axis100(SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFTY));
    for (i = 0; i < sizeof map / sizeof map[0]; i++)
        if (SDL_GetGamepadButton(g, map[i].b))
            p->buttons |= map[i].bit;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 10000)
        p->buttons |= PAD_LT;
    if (SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 10000)
        p->buttons |= PAD_RT;
    return 1;
}

int plat_pad_read(int index, PlatPad *pad)
{
    plat_poll();
    return pad_state(index, pad);
}

/* joystick state without polling */
static int joy_state(int index, int *x, int *y, int *buttons)
{
    int ax = 0, ay = 0, b = 0;

    if (index < 0 || index >= MAX_JOY || s_joy[index].id == 0)
        return 0;
    if (s_joy[index].pad) {
        PlatPad p;

        pad_state(index, &p);
        ax = p.lx;
        ay = p.ly;
        if (p.buttons & PAD_LEFT) ax = -100;
        if (p.buttons & PAD_RIGHT) ax = 100;
        if (p.buttons & PAD_UP) ay = -100;
        if (p.buttons & PAD_DOWN) ay = 100;
        if (p.buttons & PAD_A) b |= 1;
        if (p.buttons & PAD_B) b |= 2;
    } else {
        SDL_Joystick *j = s_joy[index].joy;

        if (SDL_GetNumJoystickAxes(j) >= 2) {
            ax = axis100(SDL_GetJoystickAxis(j, 0));
            ay = axis100(SDL_GetJoystickAxis(j, 1));
        }
        if (SDL_GetNumJoystickHats(j) >= 1) {
            Uint8 h = SDL_GetJoystickHat(j, 0);
            if (h & SDL_HAT_LEFT) ax = -100;
            if (h & SDL_HAT_RIGHT) ax = 100;
            if (h & SDL_HAT_UP) ay = -100;
            if (h & SDL_HAT_DOWN) ay = 100;
        }
        if (SDL_GetNumJoystickButtons(j) >= 1 && SDL_GetJoystickButton(j, 0)) b |= 1;
        if (SDL_GetNumJoystickButtons(j) >= 2 && SDL_GetJoystickButton(j, 1)) b |= 2;
    }
    if (x) *x = ax;
    if (y) *y = ay;
    if (buttons) *buttons = b;
    return 1;
}

int plat_joy_read(int index, int *x, int *y, int *buttons)
{
    plat_poll();
    return joy_state(index, x, y, buttons);
}

/* ---- testing: virtual gamepads ----
 * SLICKS_TEST_PADS=N attaches N SDL virtual gamepads (inside this process only), and
 * SLICKS_TEST_PAD_SCRIPT="SECS:PAD:CTRL,..." sets their state at SECS seconds after start.
 * CTRL = button A B X Y LB RB START BACK UP DOWN LEFT RIGHT with + (press) or - (release),
 * or an axis LX LY LT RT with +, - or 0 (full one way, full the other way, centre). */
static SDL_JoystickID s_vpad[4];
static const char *s_vpad_script;

static void vpad_init(void)
{
    const char *e = getenv("SLICKS_TEST_PADS");
    int i, n = e ? atoi(e) : 0;

    for (i = 0; i < n && i < 4; i++) {
        SDL_VirtualJoystickDesc d;

        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.name = "Slicks test pad";
        s_vpad[i] = SDL_AttachVirtualJoystick(&d);
        if (!s_vpad[i])
            plat_log("plat: virtual pad: %s", SDL_GetError());
    }
    s_vpad_script = getenv("SLICKS_TEST_PAD_SCRIPT");
}

static void vpad_run(void)
{
    static const struct { const char *name; int button; int axis; } ctl[] = {
        {"A", SDL_GAMEPAD_BUTTON_SOUTH, -1}, {"B", SDL_GAMEPAD_BUTTON_EAST, -1},
        {"X", SDL_GAMEPAD_BUTTON_WEST, -1}, {"Y", SDL_GAMEPAD_BUTTON_NORTH, -1},
        {"LB", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}, {"RB", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1},
        {"START", SDL_GAMEPAD_BUTTON_START, -1}, {"BACK", SDL_GAMEPAD_BUTTON_BACK, -1},
        {"UP", SDL_GAMEPAD_BUTTON_DPAD_UP, -1}, {"DOWN", SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1},
        {"LEFT", SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}, {"RIGHT", SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1},
        {"LX", -1, SDL_GAMEPAD_AXIS_LEFTX}, {"LY", -1, SDL_GAMEPAD_AXIS_LEFTY},
        {"LT", -1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {"RT", -1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER},
    };
    double now = (double)plat_ticks_ns() / 1e9;

    while (s_vpad_script && *s_vpad_script) {
        char name[8];
        double t;
        int pad, len = 0, k;
        size_t i;
        char op;
        SDL_Joystick *j;

        if (sscanf(s_vpad_script, "%lf:%d:%7[A-Z]%c%n", &t, &pad, name, &op, &len) < 4 || len == 0) {
            plat_log("plat: bad SLICKS_TEST_PAD_SCRIPT at '%s'", s_vpad_script);
            s_vpad_script = NULL;
            return;
        }
        if (t > now)
            return;
        s_vpad_script += len;
        while (*s_vpad_script == ',' || *s_vpad_script == ' ')
            s_vpad_script++;
        if (pad < 0 || pad >= 4 || !s_vpad[pad] || !(j = SDL_GetJoystickFromID(s_vpad[pad])))
            continue;
        for (i = 0; i < sizeof ctl / sizeof ctl[0]; i++) {
            if (strcmp(ctl[i].name, name) != 0)
                continue;
            if (ctl[i].button >= 0) {
                SDL_SetJoystickVirtualButton(j, ctl[i].button, op == '+');
            } else {
                k = op == '+' ? 32767 : op == '-' ? -32768 : 0;
                if (ctl[i].axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER && k < 0)
                    k = 0;
                SDL_SetJoystickVirtualAxis(j, ctl[i].axis, (Sint16)k);
            }
            plat_log("plat: test pad %d %s%c at %.1f s", pad, name, op, now);
        }
    }
}

/* ---- gamepads/joysticks as menu keys ---- */

enum { NK_UP, NK_DOWN, NK_LEFT, NK_RIGHT, NK_ENTER, NK_ESC, NK_SPACE, NK_BACKSPACE, NK_YES, NK_COUNT };
static const SDL_Scancode s_nav_sc[NK_COUNT] = {
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN,
    SDL_SCANCODE_ESCAPE, SDL_SCANCODE_SPACE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_Y
};
#define NAV_REPEAT_DELAY_NS 400000000ull
#define NAV_REPEAT_NS       90000000ull
static int s_pad_mode = PAD_KEYS_MENU;
static int s_pad_confirm;
static unsigned s_nav_down;                     /* NK_* bits currently pressed (keys sent) */
static unsigned s_nav_blocked;                  /* held across a mode change: ignored until released */
static u64 s_nav_next_repeat;

static void nav_key(SDL_Scancode sc, int down, int repeat)
{
    s_kq_from_pad = 1;
    key_event(sc, down, repeat);
    s_kq_from_pad = 0;
}

/* which NK_* keys the pads/joysticks ask for right now */
static unsigned nav_wanted(void)
{
    unsigned want = 0;
    int i;

    for (i = 0; i < MAX_JOY; i++) {
        if (s_joy[i].id == 0)
            continue;
        if (s_joy[i].pad) {
            PlatPad p;

            pad_state(i, &p);
            if (s_pad_mode == PAD_KEYS_RACE) {
                if (p.buttons & (PAD_START | PAD_BACK))
                    want |= 1u << NK_ESC;
                continue;
            }
            if ((p.buttons & PAD_UP) || p.ly <= -50) want |= 1u << NK_UP;
            if ((p.buttons & PAD_DOWN) || p.ly >= 50) want |= 1u << NK_DOWN;
            if ((p.buttons & PAD_LEFT) || p.lx <= -50) want |= 1u << NK_LEFT;
            if ((p.buttons & PAD_RIGHT) || p.lx >= 50) want |= 1u << NK_RIGHT;
            if (p.buttons & (PAD_A | PAD_START)) want |= 1u << (s_pad_confirm ? NK_YES : NK_ENTER);
            if (p.buttons & (PAD_B | PAD_BACK)) want |= 1u << NK_ESC;
            if (p.buttons & PAD_X) want |= 1u << NK_SPACE;
            if (p.buttons & PAD_Y) want |= 1u << NK_BACKSPACE;
        } else {
            int x, y, b;

            if (s_pad_mode == PAD_KEYS_RACE)
                continue;
            joy_state(i, &x, &y, &b);
            if (y <= -50) want |= 1u << NK_UP;
            if (y >= 50) want |= 1u << NK_DOWN;
            if (x <= -50) want |= 1u << NK_LEFT;
            if (x >= 50) want |= 1u << NK_RIGHT;
            if (b & 1) want |= 1u << (s_pad_confirm ? NK_YES : NK_ENTER);
            if (b & 2) want |= 1u << NK_ESC;
        }
    }
    return s_pad_mode == PAD_KEYS_OFF ? 0 : want;
}

static void nav_update(void)
{
    unsigned want = nav_wanted();
    unsigned dirs = (1u << NK_UP) | (1u << NK_DOWN) | (1u << NK_LEFT) | (1u << NK_RIGHT);
    u64 now = plat_ticks_ns();
    int k;

    s_nav_blocked &= want;                      /* released: usable again */
    want &= ~s_nav_blocked;
    for (k = 0; k < NK_COUNT; k++) {
        unsigned bit = 1u << k;

        if ((want & bit) && !(s_nav_down & bit)) {
            nav_key(s_nav_sc[k], 1, 0);
            if (bit & dirs)
                s_nav_next_repeat = now + NAV_REPEAT_DELAY_NS;
        } else if (!(want & bit) && (s_nav_down & bit)) {
            nav_key(s_nav_sc[k], 0, 0);
        }
    }
    s_nav_down = want;
    /* typematic repeat of a held direction (make codes again, like a keyboard) */
    if ((want & dirs) && now >= s_nav_next_repeat) {
        for (k = NK_UP; k <= NK_RIGHT; k++)
            if (want & (1u << k))
                nav_key(s_nav_sc[k], 1, 1);
        s_nav_next_repeat = now + NAV_REPEAT_NS;
    }
}

static void nav_release_all(void)
{
    int k;

    for (k = 0; k < NK_COUNT; k++)
        if (s_nav_down & (1u << k))
            nav_key(s_nav_sc[k], 0, 0);
    s_nav_down = 0;
}

int plat_pad_keys(int mode)
{
    int old = s_pad_mode;

    if (mode != old) {
        nav_release_all();
        s_pad_mode = mode;
        s_nav_blocked = nav_wanted();           /* everything held now waits for a release */
    }
    return old;
}

void plat_pad_confirm(int on)
{
    if (on != s_pad_confirm) {
        nav_release_all();
        s_pad_confirm = on;
        s_nav_blocked = nav_wanted();
    }
}

int plat_mouse_present(void)
{
#ifdef SDL_PLATFORM_DOS
    return SDL_HasMouse();
#else
    return 1;
#endif
}

void plat_mouse_get(int *x, int *y, int *buttons)
{
    static int last_x, last_y;
    float fx, fy;
    int px, py, b = 0;
    SDL_MouseButtonFlags m;

    plat_poll();
    m = SDL_GetMouseState(&fx, &fy);
    if (vga_window_to_screen(fx, fy, &px, &py)) {
        last_x = plat_get_video_mode() == 0x13 ? px * 2 : px;   /* INT 33h: 640 wide in 320-wide modes */
        last_y = py;
    }
    if (m & SDL_BUTTON_LMASK) b |= 1;
    if (m & SDL_BUTTON_RMASK) b |= 2;
    if (m & SDL_BUTTON_MMASK) b |= 4;
    if (x) *x = last_x;
    if (y) *y = last_y;
    if (buttons) *buttons = b;
}

/* ======================================================================================================
 *  Event pump / poll / idle
 * ====================================================================================================== */

static int s_closing;                           /* window closed: skip the wait at exit */

static void pump_events(void)
{
    SDL_Event e;

    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            s_closing = 1;
            s_in_poll = 0;              /* the game's exit routines may still poll */
            exit(0);
            break;
        case SDL_EVENT_KEY_DOWN:
            key_event(e.key.scancode, 1, e.key.repeat);
            break;
        case SDL_EVENT_KEY_UP:
            key_event(e.key.scancode, 0, 0);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            release_all_keys();
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            joy_add(e.gdevice.which, 1);
            break;
        case SDL_EVENT_JOYSTICK_ADDED:
            if (!SDL_IsGamepad(e.jdevice.which))
                joy_add(e.jdevice.which, 0);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            joy_remove(e.gdevice.which);
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            joy_remove(e.jdevice.which);
            break;
        default:
            break;
        }
    }
    if (s_vpad_script)
        vpad_run();
    nav_update();
}

static void (*s_poll_hook)(void);

void plat_set_poll_hook(void (*fn)(void))
{
    s_poll_hook = fn;
}

void plat_poll(void)
{
    static u64 last_pump;
    u64 now;

    if (s_in_poll)
        return;
    s_in_poll = 1;
    now = plat_ticks_ns();
    if (now - last_pump >= 1000000ULL || last_pump == 0) {
        last_pump = now ? now : 1;
        pump_events();
        /* debugging/profiling: SLICKS_EXIT_AFTER=seconds exits cleanly (atexit runs, gprof's
         * gmon.out gets written) */
        {
            static i32 s_exit_after = -1;
            if (s_exit_after < 0) {
                const char *e = getenv("SLICKS_EXIT_AFTER");
                s_exit_after = e ? atoi(e) : 0;
            }
            if (s_exit_after > 0 && now / 1000000000ULL >= (u64)s_exit_after)
                exit(0);
        }
    }
    if (s_disable_count == 0) {
        /* IRQ0: one call per elapsed PIT period (catch-up capped to avoid death spirals) */
        u64 period = pit_period_ns();
        u64 n = (now - s_pit_last_ns) / period;

        if (n > 100) {
            n = 100;
            s_pit_last_ns = now - n * period;
        }
        while (n-- > 0 && s_disable_count == 0) {
            s_pit_last_ns += period;
            run_vector(8);
        }
        /* IRQ1: deliver the queued scancodes. A break code is held back until the last make code
         * has been "down" for KEY_MIN_DOWN_NS: the game polls the held key (g_last_scancode via
         * kbd_get_key) instead of reading a queue, so a press and release arriving in the same
         * poll (synthetic input, very fast taps) would otherwise never be seen - impossible on a
         * real keyboard. */
        while (s_kq_head != s_kq_tail && s_disable_count == 0) {
            static u64 s_last_make_ns, s_min_down_ns;
            u8 b = s_kq[s_kq_head];

            if (b != 0xE0 && b != 0xE1) {
                if (b & 0x80) {
                    if (now - s_last_make_ns < s_min_down_ns)
                        break;
                } else {
                    s_last_make_ns = now;
                    s_min_down_ns = s_kq_pad[s_kq_head] ? PAD_KEY_MIN_DOWN_NS : KEY_MIN_DOWN_NS;
                }
            }
            s_port60 = b;
            s_kq_head = (s_kq_head + 1) % KQ_SIZE;
            run_vector(9);
        }
    }
    vga_poll();
    if (s_poll_hook)
        s_poll_hook();              /* e.g. network I/O (runs like an interrupt: no game state) */
#ifdef SDL_PLATFORM_EMSCRIPTEN
    {
        /* web: the game never returns to the browser, so give it a turn (events, audio, canvas
         * compositing) at least every 10 ms - also inside tight inp(0x3DA) loops that don't call
         * plat_idle(). Needs -sASYNCIFY. */
        static u64 s_last_yield;
        if (now - s_last_yield >= 10000000ULL) {
            s_last_yield = now;
            emscripten_sleep(0);
        }
    }
#endif
    s_in_poll = 0;
}

void plat_idle(void)
{
    u64 now = plat_ticks_ns();
    u64 next = s_pit_last_ns + pit_period_ns();
    u64 sleep_ns = 1000000ULL;

    if (s_disable_count == 0) {
        if (next <= now)
            sleep_ns = 0;
        else if (next - now < sleep_ns)
            sleep_ns = next - now;
    }
    if (sleep_ns)
        SDL_DelayNS(sleep_ns);
    plat_poll();
}

void plat_delay(u32 ms)
{
    u64 end = plat_ticks_ns() + (u64)ms * 1000000ULL;

    plat_poll();
    while (plat_ticks_ns() < end)
        plat_idle();
}

u32 plat_bios_ticks(void)
{
    plat_poll();
    return bda_get32(0x6C);
}

const char *plat_bios_date(void)
{
    return "01/01/92";                          /* DOSBox's BIOS date (F000:FFF5) */
}

void plat_getdate(struct date *d)
{
    SDL_Time t;
    SDL_DateTime dt;

    SDL_GetCurrentTime(&t);
    SDL_TimeToDateTime(t, &dt, true);
    d->da_year = dt.year;
    d->da_mon = (char)dt.month;
    d->da_day = (char)dt.day;
}

void plat_gettime(struct time *tm)
{
    SDL_Time t;
    SDL_DateTime dt;

    SDL_GetCurrentTime(&t);
    SDL_TimeToDateTime(t, &dt, true);
    tm->ti_hour = (unsigned char)dt.hour;
    tm->ti_min = (unsigned char)dt.minute;
    tm->ti_sec = (unsigned char)dt.second;
    tm->ti_hund = (unsigned char)(dt.nanosecond / 10000000);
}

/* ======================================================================================================
 *  I/O ports
 * ====================================================================================================== */

static u32 pit_count_now(void)
{
    u64 elapsed = plat_ticks_ns() - s_pit_last_ns;
    u32 pos = (u32)((elapsed * PIT_HZ / 1000000000ULL) % s_pit_div);

    return (s_pit_div - pos) & 0xffff;
}

static void pit_write_ctrl(u8 v)
{
    int sc = v >> 6, rw = (v >> 4) & 3;

    if (sc != 0)
        return;                                 /* channels 1/2 and readback: ignored */
    if (rw == 0) {                              /* counter latch command */
        s_pit_latch = (u16)pit_count_now();
        s_pit_latched = 1;
        s_pit_rd_phase = 0;
        return;
    }
    s_pit_rw = rw;
    s_pit_phase = rw == 2 ? 1 : 0;
}

static void pit_set_divisor(u32 d)
{
    s_pit_div = d ? d : 65536;
    s_pit_last_ns = plat_ticks_ns();
}

static void pit_write_data(u8 v)
{
    if (s_pit_rw == 3) {
        if (s_pit_phase == 0) {
            s_pit_tmp = v;
            s_pit_phase = 1;
        } else {
            pit_set_divisor(s_pit_tmp | ((u32)v << 8));
            s_pit_phase = 0;
        }
    } else if (s_pit_rw == 1) {
        pit_set_divisor(v);
    } else {
        pit_set_divisor((u32)v << 8);
    }
}

static u8 pit_read_data(void)
{
    u16 c = s_pit_latched ? s_pit_latch : (u16)pit_count_now();
    u8 r = s_pit_rd_phase ? (u8)(c >> 8) : (u8)c;

    if (s_pit_rw == 3) {
        if (s_pit_rd_phase)
            s_pit_latched = 0;
        s_pit_rd_phase ^= 1;
    } else {
        s_pit_latched = 0;
        r = s_pit_rw == 2 ? (u8)(c >> 8) : (u8)c;
    }
    return r;
}

static u8 s_port_logged[65536 / 8];

static void log_port_once(const char *what, u16 port)
{
    if (s_port_logged[port >> 3] & (1 << (port & 7)))
        return;
    s_port_logged[port >> 3] |= (u8)(1 << (port & 7));
    plat_log("plat: unhandled port %s %04Xh", what, port);
}

void plat_outp(u16 port, u8 v)
{
    if (port >= 0x3C0 && port <= 0x3DF) {
        vga_port_out(port, v);
        return;
    }
    switch (port) {
    case 0x20: case 0xA0:
        break;                                  /* EOI: ignored */
    case 0x21: s_pic_mask[0] = v; break;
    case 0xA1: s_pic_mask[1] = v; break;
    case 0x40: pit_write_data(v); break;
    case 0x43: pit_write_ctrl(v); break;
    case 0x41: case 0x42: break;                /* other PIT channels: ignored */
    case 0x60: break;
    case 0x61: s_port61 = v; break;
    case 0x201: break;                          /* game port trigger */
    default:
        log_port_once("write", port);
        break;
    }
}

u8 plat_inp(u16 port)
{
    plat_poll();
    if (port >= 0x3C0 && port <= 0x3DF)
        return vga_port_in(port);
    switch (port) {
    case 0x20: case 0xA0: return 0;
    case 0x21: return s_pic_mask[0];
    case 0xA1: return s_pic_mask[1];
    case 0x40: return pit_read_data();
    case 0x60: return s_port60;
    case 0x61: s_port61 ^= 0x10; return s_port61;       /* bit 4 toggles like the refresh bit */
    case 0x201: return 0xF0;                    /* buttons up, axis timers expired */
    default:
        log_port_once("read", port);
        return 0xFF;
    }
}

void plat_outpw(u16 port, u16 v)
{
    plat_outp(port, (u8)v);
    plat_outp((u16)(port + 1), (u8)(v >> 8));
}

u16 plat_inpw(u16 port)
{
    u16 lo = plat_inp(port);

    return (u16)(lo | ((u16)plat_inp((u16)(port + 1)) << 8));
}

/* ======================================================================================================
 *  BIOS services: INT 10h / 16h / 33h
 * ====================================================================================================== */

int plat_bios_kbhit(void)
{
    plat_poll();
    return !kb_empty();
}

u16 plat_bios_getkey(void)
{
    while (kb_empty())
        plat_idle();
    return (u16)kb_get();
}

static struct {
    int minx, maxx, miny, maxy;
    int shown;
} s_mouse = {0, 639, 0, 199, -1};

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void int10(union REGS *r)
{
    switch (r->h.ah) {
    case 0x00: {
        int mode = r->h.al & 0x7f;

        plat_set_video_mode(mode);
        if (mode == 3)
            con_reset();
        break;
    }
    case 0x01:
        g_con_cursor_start = r->h.ch;
        g_con_cursor_end = r->h.cl;
        break;
    case 0x02:
        con_set_cursor(r->h.dl, r->h.dh);
        break;
    case 0x03:
        r->h.dl = (u8)g_con_cursor_x;
        r->h.dh = (u8)g_con_cursor_y;
        r->h.ch = (u8)g_con_cursor_start;
        r->h.cl = (u8)g_con_cursor_end;
        break;
    case 0x0F:
        r->h.al = (u8)(plat_get_video_mode() == 3 ? 3 : 0x13);
        r->h.ah = 80;
        r->h.bh = 0;
        break;
    default:
        r->x.cflag = 1;
        break;
    }
}

static void int16(union REGS *r)
{
    switch (r->h.ah) {
    case 0x00: case 0x10: {
        u32 k;

        while (kb_empty())
            plat_idle();
        k = kb_get();
        if (r->h.ah == 0x00 && (k & KEY_GREY) && (k & 0xff) == 0xE0)
            k &= ~0xffu;
        if (r->h.ah == 0x10 && (k & KEY_GREY) && (k & 0xff) == 0)
            k |= 0xE0;
        r->x.ax = (u16)k;
        break;
    }
    case 0x01: case 0x11:
        plat_poll();
        if (kb_empty()) {
            r->x.flags |= 0x40;
        } else {
            u32 k = s_kb[s_kb_head];

            r->x.flags &= (u16)~0x40;
            if (r->h.ah == 0x11 && (k & KEY_GREY) && (k & 0xff) == 0)
                k |= 0xE0;
            r->x.ax = (u16)k;
        }
        break;
    case 0x02:
        r->h.al = plat_bios_data[0x17];
        break;
    case 0x12:
        r->x.ax = (u16)(plat_bios_data[0x17] | (plat_bios_data[0x18] << 8));
        break;
    default:
        r->x.cflag = 1;
        break;
    }
}

static void int33(union REGS *r)
{
    int x, y, b;

    switch (r->x.ax) {
    case 0:
        if (plat_mouse_present()) {
            r->x.ax = 0xFFFF;
            r->x.bx = 3;
        } else {
            r->x.ax = 0;
        }
        s_mouse.minx = 0; s_mouse.maxx = 639; s_mouse.miny = 0; s_mouse.maxy = 199;
        s_mouse.shown = -1;
        break;
    case 1: s_mouse.shown++; break;
    case 2: s_mouse.shown--; break;
    case 3:
        plat_mouse_get(&x, &y, &b);
        r->x.bx = (u16)b;
        r->x.cx = (u16)clampi(x, s_mouse.minx, s_mouse.maxx);
        r->x.dx = (u16)clampi(y, s_mouse.miny, s_mouse.maxy);
        break;
    case 4:
        break;                                  /* the host pointer can't be moved: ignored */
    case 7: s_mouse.minx = (short)r->x.cx; s_mouse.maxx = (short)r->x.dx; break;
    case 8: s_mouse.miny = (short)r->x.cx; s_mouse.maxy = (short)r->x.dx; break;
    default:
        r->x.cflag = 1;
        break;
    }
}

int plat_int86(int intno, union REGS *in, union REGS *out)
{
    union REGS r = *in;

    r.x.cflag = 0;
    switch (intno) {
    case 0x10: int10(&r); break;
    case 0x16: int16(&r); break;
    case 0x33: int33(&r); break;
    default:
        r.x.cflag = 1;
        plat_log("plat: unhandled int86 %02Xh ax=%04X", intno, r.x.ax);
        break;
    }
    *out = r;
    return r.x.ax;
}

/* ======================================================================================================
 *  Audio: game stream (U8 mono) and PC speaker
 * ====================================================================================================== */

static void (*s_fill)(i16 *, u32);

static void SDLCALL audio_cb(void *ud, SDL_AudioStream *st, int additional, int total)
{
    i16 buf[1024];

    (void)ud; (void)total;
    additional &= ~1;                       /* whole 16-bit samples */
    while (additional > 0) {
        int n = additional > (int)sizeof buf ? (int)sizeof buf : additional;

        s_fill(buf, (u32)n / 2);
        SDL_PutAudioStreamData(st, buf, n);
        additional -= n;
    }
}

static float s_audio_gain = 1.0f;          /* plat_audio_set_volume */

void plat_audio_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    s_audio_gain = (float)percent / 100.0f;
    if (s_astream)
        SDL_SetAudioStreamGain(s_astream, s_audio_gain);
}

int plat_audio_open(u32 rate, void (*fill)(i16 *buf, u32 n))
{
    SDL_AudioSpec spec;

    if (s_astream)
        plat_audio_close();
    spec.format = SDL_AUDIO_S16;
    spec.channels = 1;
    spec.freq = (int)rate;
    s_fill = fill;
    s_astream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_cb, NULL);
    if (!s_astream) {
        plat_log("plat: audio open failed: %s", SDL_GetError());
        return -1;
    }
    SDL_SetAudioStreamGain(s_astream, s_audio_gain);
    if (s_disable_count > 0) {
        SDL_LockAudioStream(s_astream);
        s_astream_locked = 1;
    }
    SDL_ResumeAudioStreamDevice(s_astream);
    return 0;
}

void plat_audio_close(void)
{
    if (!s_astream)
        return;
    if (s_astream_locked) {
        SDL_UnlockAudioStream(s_astream);
        s_astream_locked = 0;
    }
    SDL_DestroyAudioStream(s_astream);
    s_astream = NULL;
}

void plat_audio_pause(int pause)
{
    if (!s_astream)
        return;
    if (pause)
        SDL_PauseAudioStreamDevice(s_astream);
    else
        SDL_ResumeAudioStreamDevice(s_astream);
}

/* PC speaker: square wave generated in its own small stream (opened on first use) */
#define SPK_RATE 22050
static SDL_AudioStream *s_spk;
static volatile int s_spk_hz;
static double s_spk_phase;

static void SDLCALL spk_cb(void *ud, SDL_AudioStream *st, int additional, int total)
{
    Sint16 buf[1024] = { 0 };

    (void)ud; (void)total;
    while (additional > 0) {
        int n = (additional + 1) / 2, i;
        int hz = s_spk_hz;
        double step = (double)hz / SPK_RATE;

        if (n > 1024)
            n = 1024;
        for (i = 0; i < n; i++) {
            if (hz == 0) {
                buf[i] = 0;
                continue;
            }
            s_spk_phase += step;
            if (s_spk_phase >= 1.0)
                s_spk_phase -= 1.0;
            buf[i] = s_spk_phase < 0.5 ? 4500 : -4500;
        }
        if (hz == 0)
            s_spk_phase = 0;
        SDL_PutAudioStreamData(st, buf, n * 2);
        additional -= n * 2;
    }
}

void plat_speaker(u32 hz)
{
    if (hz > SPK_RATE / 2)
        hz = SPK_RATE / 2;
    s_spk_hz = (int)hz;
    if (hz && !s_spk) {
        SDL_AudioSpec spec;

        spec.format = SDL_AUDIO_S16;
        spec.channels = 1;
        spec.freq = SPK_RATE;
        s_spk = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, spk_cb, NULL);
        if (s_spk)
            SDL_ResumeAudioStreamDevice(s_spk);
        else
            plat_log("plat: speaker open failed: %s", SDL_GetError());
    }
}

/* ======================================================================================================
 *  Borland runtime pieces
 * ====================================================================================================== */

u32 farcoreleft(void)
{
    return 600u * 1024u;
}

int bc_getw(FILE *fp)
{
    int lo = getc(fp), hi;

    if (lo == EOF)
        return EOF;
    hi = getc(fp);
    if (hi == EOF)
        return EOF;
    return (int)(i16)(lo | (hi << 8));
}

int plat_stricmp(const char *a, const char *b)
{
    return SDL_strcasecmp(a, b);
}

int plat_strnicmp(const char *a, const char *b, size_t n)
{
    return SDL_strncasecmp(a, b, n);
}

static u32 s_rand = 1;

int plat_random(int n)
{
    s_rand = s_rand * 1103515245u + 12345u;
    if (n <= 0)
        return 0;
    return (int)((s_rand >> 8) % (u32)n);
}

void plat_randomize(void)
{
    s_rand = (u32)(SDL_GetTicksNS() ^ (SDL_GetTicksNS() >> 32)) | 1;
    {
        SDL_Time t;
        if (SDL_GetCurrentTime(&t))
            s_rand ^= (u32)(t / 1000);
    }
}

/* ======================================================================================================
 *  Lifecycle
 * ====================================================================================================== */

/* If SLICKS.000 isn't in the current directory but next to the executable, change there. */
static void find_data_dir(void)
{
    char dummy[260];
    const char *base;

    if (dir_find(".", "SLICKS.000", dummy, sizeof dummy))
        return;
    base = SDL_GetBasePath();
    if (base && dir_find(base, "SLICKS.000", dummy, sizeof dummy)) {
        if (plat_chdir(base) != 0)
            plat_log("plat: chdir(%s) failed", base);
        return;
    }
    /* without its data the game would only report a missing language file: say what's wrong */
    {
        const char *msg = "The game files (SLICKS.000, SLICKS.DAT, the .SS tracks, ...) are missing.\n"
                          "Run the game in the directory that contains them.";
#ifdef SDL_PLATFORM_DOS
        printf("Slicks 'N' Slide: %s\n", msg);
#else
        fprintf(stderr, "Slicks 'N' Slide: %s\n", msg);
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Slicks 'N' Slide", msg, NULL);
#endif
        exit(1);
    }
}

/* Runs last (registered first): keeps the text screen visible after fatal errors on desktops. */
static void plat_cleanup(void)
{
#ifndef SDL_PLATFORM_DOS
    if (g_plat_window && !s_closing && plat_get_video_mode() == 3 && con_dirty() &&
        !SDL_getenv("SLICKS_NOWAIT")) {
        SDL_Event e;
        int done = 0;

        while (!done) {
            vga_present_now();
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                    (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat))
                    done = 1;
            }
            SDL_Delay(20);
        }
    }
#endif
    plat_speaker(0);
    if (s_spk) {
        SDL_DestroyAudioStream(s_spk);
        s_spk = NULL;
    }
    plat_audio_close();
    {
        int j;
        for (j = 0; j < MAX_JOY; j++)
            if (s_joy[j].id != 0)
                joy_remove(s_joy[j].id);
    }
    {
#ifdef __DJGPP__
        /* DOS: SDL's shutdown sets the text mode again, which clears the screen - put the game's
         * text screen (exit screen, fatal error messages) back on the real one */
        /* (the game writes its exit screen straight into the text memory, not through conio) */
        int text = 0, last_row = -1, i;
        if (plat_get_video_mode() == 3) {
            for (i = 0; i < 80 * 25; i++) {
                u8 ch = (u8)plat_text_mem[i];
                if (ch != 0 && ch != ' ') {
                    text = 1;
                    last_row = i / 80;
                }
            }
        }
#endif
        vga_quit();
        SDL_Quit();
#ifdef __DJGPP__
        if (text) {
            __dpmi_regs r;
            dosmemput(plat_text_mem, 80 * 25 * 2, 0xB8000);
            memset(&r, 0, sizeof r);
            r.h.ah = 0x02;              /* cursor below the text */
            if (g_con_cursor_y > last_row) {
                r.h.dh = (unsigned char)(g_con_cursor_y < 24 ? g_con_cursor_y : 24);
                r.h.dl = (unsigned char)g_con_cursor_x;
            } else {
                r.h.dh = (unsigned char)(last_row < 24 ? last_row + 1 : 24);
                r.h.dl = 0;
            }
            __dpmi_int(0x10, &r);
        }
#endif
    }
}

void plat_init(int argc, char **argv)
{
    SDL_Time now;
    SDL_DateTime dt;

    (void)argc; (void)argv;
    g_plat_debug = getenv("SLICKS_DEBUG") != NULL || SDL_getenv("SLICKS_DEBUG") != NULL;
    plat_log("plat: init");
    s_main_tid = SDL_GetCurrentThreadID();
    /* SLICKS_NOAUDIO=1: no sound output (tests). Our own variable because Wine drops SDL_* ones. */
    if (getenv("SLICKS_NOAUDIO"))
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        fprintf(stderr, "SDL_Init(video) failed: %s\n", SDL_GetError());
        exit(1);
    }
    /* the rest is optional */
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        plat_log("plat: no audio: %s", SDL_GetError());
    if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK))
        plat_log("plat: no joystick: %s", SDL_GetError());
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        plat_log("plat: no gamepad: %s", SDL_GetError());
    s_start_ns = SDL_GetTicksNS();
    s_pit_last_ns = 0;
    init_scancode_map();
    find_data_dir();

    /* BIOS tick counter starts at the current time of day, like the real BIOS (18.2065 Hz) */
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &dt, true)) {
        u64 secs = (u64)dt.hour * 3600 + (u64)dt.minute * 60 + (u64)dt.second;

        bda_set32(0x6C, (u32)(secs * PIT_HZ * 1000 / (65536ULL * 1000)));
    }
    plat_bios_data[0x49] = 3;                   /* current video mode */
    plat_bios_data[0x4A] = 80;
    plat_bios_data[0x84] = 24;
    kb_mirror_bda();

    atexit(plat_cleanup);                       /* LIFO: runs after the game's exit routines */
    if (vga_init() != 0) {
        fprintf(stderr, "video init failed: %s\n", SDL_GetError());
        exit(1);
    }
    vpad_init();
    joy_scan();
}
