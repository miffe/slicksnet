/*
 * netgame.c - lockstep races (sdlnet): race setup synchronisation, frame source, state hashes.
 * See netgame.h. Phase 1: the frame source is a local recording (SLICKS_NETREC) or a replay of
 * one (SLICKS_NETPLAY); the network authority plugs into the same hooks later.
 */
#include "slicks.h"

byte g_net_lockstep;

u32 net_hash(u32 h, const void *p, u32 n)
{
    const byte *b = (const byte *)p;

    while (n--) {
        h ^= *b++;
        h *= 16777619u;
    }
    return h;
}
volatile PlayerControls g_net_local_ctl[4];

enum { NET_OFF, NET_RECORD, NET_REPLAY };
static byte s_mode;
static FILE *s_rec;                 /* recording / replay file */
static FILE *s_hashf;               /* SLICKS_NETHASH */
static u32 s_frame;                 /* frame number within the race */
static u32 s_race;                  /* race number (recording / replay) */
static NetFrame s_cur;              /* frame being simulated */

/* ---- race setup -------------------------------------------------------------------------------
 * Everything the simulation depends on that is not in the data files, captured after the shop.
 * Explicit little-endian serialisation (this is also the network format). */
#define SETUP_VERSION   1
#define SETUP_MAX       512
#define TRACK_NAME_LEN  9           /* file_list_entry() entries */

typedef struct NetBuf {
    byte *p;
    u32 n, cap;
    byte err;
} NetBuf;

static void put8(NetBuf *b, u32 v)
{
    if (b->n + 1 > b->cap) { b->err = 1; return; }
    b->p[b->n++] = (byte)v;
}
static void put16(NetBuf *b, u32 v) { put8(b, v); put8(b, v >> 8); }
static void put32(NetBuf *b, u32 v) { put16(b, v); put16(b, v >> 16); }
static void putn(NetBuf *b, const void *src, u32 n)
{
    u32 i;
    for (i = 0; i < n; i++)
        put8(b, ((const byte *)src)[i]);
}
static u32 get8(NetBuf *b)
{
    if (b->n + 1 > b->cap) { b->err = 1; return 0; }
    return b->p[b->n++];
}
static u32 get16(NetBuf *b) { u32 lo = get8(b); return lo | (get8(b) << 8); }
static u32 get32(NetBuf *b) { u32 lo = get16(b); return lo | (get16(b) << 16); }
static void getn(NetBuf *b, void *dst, u32 n)
{
    u32 i;
    for (i = 0; i < n; i++)
        ((byte *)dst)[i] = (byte)get8(b);
}

static char s_track[TRACK_NAME_LEN + 1];    /* track of the race being set up */
static u32 s_seed;

/* the per-race RNG seed: random per race, from the recording when replaying */
static u32 new_seed(void)
{
    return (u32)time(NULL) * 2654435761u ^ (u32)plat_ticks_ms() ^ (s_race << 24);
}

static void setup_write(NetBuf *b)
{
    i16 p, i;
    const GameOption *opt = &g_settings.laps;

    put8(b, SETUP_VERSION);
    put32(b, s_seed);
    putn(b, s_track, TRACK_NAME_LEN);
    /* settings from laps on (the sound/music volumes are local) */
    for (i = 0; i < 11; i++)
        put16(b, (u16)opt[i].value);
    put16(b, (u16)g_rule_weapons);
    put16(b, (u16)g_rule_tuning);
    put16(b, (u16)g_rule_fuel);
    put16(b, (u16)g_rule_damage);
    put16(b, (u16)g_rule_car_collisions);
    put16(b, (u16)g_rule_start_money);
    put16(b, (u16)g_rule_race_money);
    put16(b, (u16)g_rule_place_money);
    put16(b, (u16)g_rule_2892);
    put16(b, g_0130);
    put8(b, g_012f);
    put8(b, g_fastest_lap_points);
    put8(b, (byte)g_num_players);
    for (p = 0; p < 4; p++)
        put8(b, g_human_players[p]);
    for (p = 0; p < 4; p++) {
        i16 prof = g_slot_profile[p];

        put8(b, (byte)g_player_type[p]);
        put16(b, (u16)prof);
        putn(b, g_profile_names[prof], 21);
        put8(b, g_profile_level[prof]);
        put8(b, g_profile_flags[prof]);
        putn(b, g_player_colors[p], 6);
        put8(b, g_player_car[p]);
        put16(b, (u16)g_player_money[p]);
        put16(b, (u16)g_player_points[p]);
        for (i = 0; i < 13; i++)
            put16(b, (u16)g_player_upgrades[p][i]);
        put8(b, (byte)g_player_state[p].grid_slot);
    }
}

static void setup_read(NetBuf *b)
{
    i16 p, i;
    GameOption *opt = &g_settings.laps;

    if (get8(b) != SETUP_VERSION)
        fatal_error("Network: race setup version mismatch");
    s_seed = get32(b);
    getn(b, s_track, TRACK_NAME_LEN);
    s_track[TRACK_NAME_LEN] = 0;
    for (i = 0; i < 11; i++)
        opt[i].value = (i16)get16(b);
    g_rule_weapons = (i16)get16(b);
    g_rule_tuning = (i16)get16(b);
    g_rule_fuel = (i16)get16(b);
    g_rule_damage = (i16)get16(b);
    g_rule_car_collisions = (i16)get16(b);
    g_rule_start_money = (i16)get16(b);
    g_rule_race_money = (i16)get16(b);
    g_rule_place_money = (i16)get16(b);
    g_rule_2892 = (i16)get16(b);
    g_0130 = (uint)get16(b);
    g_012f = (uchar)get8(b);
    g_fastest_lap_points = (byte)get8(b);
    g_num_players = (char)get8(b);
    for (p = 0; p < 4; p++)
        g_human_players[p] = (byte)get8(b);
    for (p = 0; p < 4; p++) {
        i16 prof;

        g_player_type[p] = (char)get8(b);
        prof = (i16)get16(b);
        if (prof < 0 || prof >= 100)
            prof = 0;
        g_slot_profile[p] = prof;
        getn(b, g_profile_names[prof], 21);
        g_profile_names[prof][20] = 0;
        g_profile_level[prof] = (byte)get8(b);
        g_profile_flags[prof] = (byte)get8(b);
        getn(b, g_player_colors[p], 6);
        g_player_car[p] = (byte)get8(b);
        g_player_money[p] = (i16)get16(b);
        g_player_points[p] = (i16)get16(b);
        for (i = 0; i < 13; i++)
            g_player_upgrades[p][i] = (i16)get16(b);
        g_player_state[p].grid_slot = (char)get8(b);
        if (g_player_type[p] != 0)
            load_player_car((signed char)p, (char)g_player_car[p]);
    }
    if (b->err)
        fatal_error("Network: truncated race setup");
}

/* ---- startup ---------------------------------------------------------------------------------- */
void net_init(void)
{
    const char *rec = getenv("SLICKS_NETREC");
    const char *play = getenv("SLICKS_NETPLAY");
    const char *hash = getenv("SLICKS_NETHASH");

    if (play) {
        s_rec = fopen(play, "rb");
        if (!s_rec)
            fatal_error("SLICKS_NETPLAY: can't open the recording");
        s_mode = NET_REPLAY;
    } else if (rec) {
        s_rec = fopen(rec, "wb");
        if (!s_rec)
            fatal_error("SLICKS_NETREC: can't create the recording");
        fwrite("SNSREC1", 1, 8, s_rec);
        s_mode = NET_RECORD;
    }
    if (hash && s_mode != NET_OFF)
        s_hashf = strcmp(hash, "-") == 0 ? stdout : fopen(hash, "w");   /* "-": stdout (web console) */
}

byte net_replay_active(void)
{
    return s_mode == NET_REPLAY;
}

byte net_skip_shop(void)
{
    return s_mode == NET_REPLAY;
}

/* ---- race hooks ------------------------------------------------------------------------------- */
void net_race_sync(const char *track)
{
    byte buf[SETUP_MAX];
    NetBuf b;
    i16 p;

    if (s_mode == NET_OFF)
        return;
    b.p = buf;
    b.n = 0;
    b.cap = sizeof buf;
    b.err = 0;
    if (s_mode == NET_RECORD) {
        memset(s_track, 0, sizeof s_track);
        strncpy(s_track, track, TRACK_NAME_LEN);
        s_seed = new_seed();
        setup_write(&b);
        if (b.err)
            fatal_error("Network: race setup too big");
        fputc('R', s_rec);
        fputc((int)(b.n & 0xff), s_rec);
        fputc((int)(b.n >> 8), s_rec);
        fwrite(buf, 1, b.n, s_rec);
    } else {
        /* replay: the setup block was read by net_replay_run (s_track / buffer) */
        u32 len;
        if (fgetc(s_rec) != 'R')
            fatal_error("SLICKS_NETPLAY: expected a race setup");
        len = (u32)fgetc(s_rec);
        len |= (u32)fgetc(s_rec) << 8;
        if (len > sizeof buf || fread(buf, 1, len, s_rec) != len)
            fatal_error("SLICKS_NETPLAY: truncated race setup");
        b.cap = len;
        setup_read(&b);
    }
    /* state the original carried over from earlier races: make it identical everywhere */
    memset(g_2988, 0, sizeof g_2988);
    memset(g_2a50, 0, sizeof g_2a50);
    memset(g_2ca8, 0, sizeof g_2ca8);
    for (p = 0; p < 4; p++) {
        PlayerControls zero = { 0, 0, 0, 0, 0 };
        g_net_local_ctl[p] = zero;
    }
    rng_state_set(s_seed);
    s_frame = 0;
    g_net_lockstep = 1;
}

static byte pack_ctl(volatile PlayerControls *c)
{
    return (byte)((c->accel ? NET_CTL_ACCEL : 0) | (c->brake ? NET_CTL_BRAKE : 0) |
                  (c->left ? NET_CTL_LEFT : 0) | (c->right ? NET_CTL_RIGHT : 0) |
                  (c->fire ? NET_CTL_FIRE : 0));
}

void net_frame_begin(i16 *dt)
{
    i16 p;

    if (!g_net_lockstep)
        return;
    memset(&s_cur, 0, sizeof s_cur);
    if (s_mode == NET_RECORD) {
        s_cur.dt = (byte)*dt;
        for (p = 0; p < 4; p++) {
            if ((signed char)g_player_type[p] < 0) {
                read_local_joystick((signed char)p, (signed char)*dt);
                s_cur.ctl[p] = pack_ctl(&g_net_local_ctl[p]);
            }
        }
    } else {
        byte rec[6];
        if (fgetc(s_rec) != 'F' || fread(rec, 1, 6, s_rec) != 6)
            fatal_error("SLICKS_NETPLAY: recording ends inside a race");
        s_cur.dt = rec[0];
        memcpy(s_cur.ctl, rec + 1, 4);
        s_cur.events = rec[5];
        *dt = s_cur.dt;
    }
    /* the frame's controls for every human slot */
    for (p = 0; p < 4; p++) {
        if ((signed char)g_player_type[p] < 0) {
            byte c = s_cur.ctl[p];
            g_player_controls[p].accel = (c & NET_CTL_ACCEL) ? 1 : 0;
            g_player_controls[p].brake = (c & NET_CTL_BRAKE) ? 1 : 0;
            g_player_controls[p].left = (c & NET_CTL_LEFT) ? 1 : 0;
            g_player_controls[p].right = (c & NET_CTL_RIGHT) ? 1 : 0;
            g_player_controls[p].fire = (c & NET_CTL_FIRE) ? 1 : 0;
        }
    }
}

void net_frame_end(char *race_over)
{
    if (!g_net_lockstep)
        return;
    if (s_mode == NET_RECORD) {
        byte rec[6];

        /* local decisions taken during the frame (quit race / quit game) become events */
        if (*race_over)
            s_cur.events |= NET_EV_END_RACE;
        if (g_playlist_pos >= g_settings.playlist_count)
            s_cur.events |= NET_EV_END_MATCH;
        rec[0] = s_cur.dt;
        memcpy(rec + 1, s_cur.ctl, 4);
        rec[5] = s_cur.events;
        fputc('F', s_rec);
        fwrite(rec, 1, 6, s_rec);
    } else {
        if (s_cur.events & NET_EV_END_RACE)
            *race_over = 1;
        if (s_cur.events & NET_EV_END_MATCH)
            g_playlist_pos = g_settings.playlist_count;
    }
    if (s_hashf)
        fprintf(s_hashf, "%lu %lu %08lx\n", (unsigned long)s_race, (unsigned long)s_frame,
                (unsigned long)race_state_hash());
    if (s_hashf == stdout)
        fflush(stdout);
    s_frame++;
}

void net_race_end(void)
{
    if (!g_net_lockstep)
        return;
    g_net_lockstep = 0;
    if (s_mode == NET_RECORD) {
        fputc('E', s_rec);
        fflush(s_rec);
    } else if (fgetc(s_rec) != 'E') {
        fatal_error("SLICKS_NETPLAY: recording out of step (desync?)");
    }
    if (s_hashf)
        fflush(s_hashf);
    s_race++;
}

/* ---- replay ------------------------------------------------------------------------------------- */
static i16 find_track(const char *name)
{
    i16 i;

    for (i = 0; i < g_track_count; i++)
        if (strnicmp(file_list_entry(g_track_names, i), name, TRACK_NAME_LEN) == 0)   /* DJGPP lists 8.3 names in lower case */
            return i;
    return -1;
}

void net_replay_run(void)
{
    char hdr[8];
    i16 idx;

    if (fread(hdr, 1, 8, s_rec) != 8 || memcmp(hdr, "SNSREC1", 8) != 0)
        fatal_error("SLICKS_NETPLAY: not a recording");
    for (;;) {
        int c = fgetc(s_rec);
        long pos;
        byte buf[SETUP_MAX];
        NetBuf b;
        u32 len;

        if (c == EOF)
            break;
        if (c != 'R')
            fatal_error("SLICKS_NETPLAY: bad recording");
        /* peek at the setup for the track name and players; net_race_sync reads it again */
        pos = ftell(s_rec) - 1;
        len = (u32)fgetc(s_rec);
        len |= (u32)fgetc(s_rec) << 8;
        if (len > sizeof buf || fread(buf, 1, len, s_rec) != len)
            fatal_error("SLICKS_NETPLAY: truncated race setup");
        b.p = buf;
        b.n = 0;
        b.cap = len;
        b.err = 0;
        setup_read(&b);
        fseek(s_rec, pos, SEEK_SET);

        idx = find_track(s_track);
        if (idx < 0)
            fatal_error("SLICKS_NETPLAY: track of the recording not found");
        g_settings.playlist_count = 1;
        g_playlist[0] = idx;
        g_playlist_pos = 0;
        play_race(file_list_entry(g_track_names, idx), idx);
    }
    if (s_hashf && s_hashf != stdout)
        fclose(s_hashf);
    exit(0);
}
