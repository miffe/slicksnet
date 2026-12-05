/*
 * netgame.c - lockstep races (sdlnet): race setup synchronisation, frame source, state hashes.
 * See netgame.h. Phase 1: the frame source is a local recording (SLICKS_NETREC) or a replay of
 * one (SLICKS_NETPLAY); the network authority plugs into the same hooks later.
 */
#include "slicks.h"
#include "netproto.h"
#include "netclient.h"
#include "netauth.h"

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

enum { NET_OFF, NET_RECORD, NET_REPLAY, NET_ONLINE };
static byte s_mode;
static FILE *s_rec;                 /* recording / replay file */
static FILE *s_hashf;               /* SLICKS_NETHASH */
static u32 s_frame;                 /* frame number within the race */
static u32 s_race;                  /* race number (recording / replay) */
static NetFrame s_cur;              /* frame being simulated */
static byte s_local_frame;          /* s_cur was made up locally (leaving an online race) */

/* ---- race setup -------------------------------------------------------------------------------
 * Everything the simulation depends on that is not in the data files, captured after the shop.
 * Explicit little-endian serialisation (this is also the network format). */
#define SETUP_VERSION   1
#define SETUP_MAX       512
#define TRACK_NAME_LEN  9           /* file_list_entry() entries */

/* the little-endian buffer helpers of netproto.c */
#define put8  nb_put8
#define put16 nb_put16
#define put32 nb_put32
#define putn  nb_putn
#define get8  nb_get8
#define get16 nb_get16
#define get32 nb_get32
#define getn  nb_getn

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
    if (hash)                       /* recording, replay and online races */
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
static int online_race_setup(const char *track, byte had_shop);

void net_race_sync(const char *track, byte had_shop)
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
    if (s_mode == NET_ONLINE) {
        if (online_race_setup(track, had_shop) != 0)
            return;                 /* aborted: the race runs on without lockstep and ends at once */
    } else if (s_mode == NET_RECORD) {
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

static void online_frame(i16 local_dt);

void net_frame_begin(i16 *dt)
{
    i16 p;

    if (!g_net_lockstep)
        return;
    memset(&s_cur, 0, sizeof s_cur);
    s_local_frame = 0;
    if (s_mode == NET_ONLINE) {
        online_frame(*dt);
        *dt = s_cur.dt;
    } else if (s_mode == NET_RECORD) {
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
    if (s_mode == NET_ONLINE) {
        if (s_cur.events & NET_EV_END_RACE)
            *race_over = 1;
        if (s_cur.events & NET_EV_END_MATCH)
            g_playlist_pos = g_settings.playlist_count;
        if (s_frame % 35 == 0)
            netclient_send_hash((u32)g_playlist_pos, s_frame, race_state_hash());
    } else if (s_mode == NET_RECORD) {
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
    if (s_hashf && !s_local_frame)
        fprintf(s_hashf, "%lu %lu %08lx\n", (unsigned long)s_race, (unsigned long)s_frame,
                (unsigned long)race_state_hash());
    if (s_hashf)
        fflush(s_hashf);            /* tests compare these files while the game still runs */
    s_frame++;
}

void net_race_end(void)
{
    if (!g_net_lockstep)
        return;
    g_net_lockstep = 0;
    if (s_mode == NET_ONLINE) {
        byte body[8];
        NetBuf b;
        nb_init(&b, body, sizeof body);
        nb_put32(&b, (u32)g_playlist_pos);
        nb_put32(&b, s_frame);
        netclient_send(NETM_RACE_DONE, body, b.n);
        plat_vga_set_fast(0);
        if (!g_net_online)
            s_mode = NET_OFF;       /* left during the race */
    } else if (s_mode == NET_RECORD) {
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

/* =====================================================================================================
 * Online games (in-game host or master server): notes/protocol.md
 * ===================================================================================================== */
byte g_net_online;
byte g_net_abort;

#define NET_PROFILE_BASE 96         /* profiles 96..99 hold the match's players (one per slot) */

static u32 s_match_seed;
static u32 s_input_seq;
static char s_status[80];
static byte s_hosting;
static u32 s_crc000, s_crcdat;
static u32 s_relay_gid, s_join_ms;  /* joining an in-game host listed on the master server */
int net_master(PlatAddr *out);

const char *net_status(void) { return s_status; }

void net_poll(void)
{
    static u32 s_last;
    u32 now = plat_ticks_ms();

    /* plat_poll runs on every port read: polling the sockets that often costs a lot (Watt-32 drives
     * the whole packet driver stack per call), once per millisecond is plenty */
    if (now == s_last)
        return;
    s_last = now;
    netauth_poll(now);
    netclient_poll(now);
}

byte net_is_owner(void)
{
    NetLobby l;
    netclient_lobby(&l);
    return g_net_online && l.owner == netclient_peer_id();
}

byte net_slot_local(i16 slot)
{
    byte slots[4];
    int n, i;

    if (!g_net_online)
        return 1;
    n = netclient_local_slots(slots);
    for (i = 0; i < n; i++)
        if (slots[i] == slot)
            return 1;
    return 0;
}

/* this machine's humans (the human slots of the local player setup) */
int net_local_players(byte players[4][NETP_PLAYER_SIZE])
{
    i16 s;
    int n = 0;

    setup_race_players(0, 0);
    for (s = 0; s < 4; s++) {
        i16 prof = g_slot_profile[s];
        byte *pl;

        if ((signed char)g_player_type[s] >= 0)
            continue;
        pl = players[n++];
        memset(pl, 0, NETP_PLAYER_SIZE);
        memcpy(pl, g_profile_names[prof], 20);
        pl[21] = g_profile_level[prof];
        pl[22] = g_profile_flags[prof];
        memcpy(pl + 23, g_player_colors[s], 6);
        pl[29] = g_player_car[s];
    }
    return n;
}

static void data_crcs(void)
{
    if (s_crc000 == 0) {
        s_crc000 = net_file_crc32("SLICKS.000");
        s_crcdat = net_file_crc32("SLICKS.DAT");
    }
}

static int connect_to(u32 ip, u16 port, byte session)
{
    byte players[4][NETP_PLAYER_SIZE];
    PlatAddr a;
    int n = net_local_players(players);

    if (n == 0) {
        snprintf(s_status, sizeof s_status, "No human players: set them up in PLAYERS first");
        return -1;
    }
    data_crcs();
    a.ip = ip;
    a.port = port;
    if (netclient_connect(&a, session, n, players, s_crc000, s_crcdat, plat_ticks_ms()) != 0) {
        snprintf(s_status, sizeof s_status, "%s", netclient_reason());
        return -1;
    }
    s_mode = NET_ONLINE;
    g_net_online = 1;
    g_net_abort = 0;
    plat_set_poll_hook(net_poll);
    return 0;
}

int net_start_host(void)
{
    byte players[4][NETP_PLAYER_SIZE];
    char name[24];

    if (plat_net_init() != 0) {
        snprintf(s_status, sizeof s_status, "%s", plat_net_error());
        return -1;
    }
    if (net_local_players(players) == 0) {
        snprintf(s_status, sizeof s_status, "No human players: set them up in PLAYERS first");
        return -1;
    }
    snprintf(name, sizeof name, "%.15s'S GAME", (const char *)players[0]);
    if (netauth_start(name, NETP_PORT) != 0) {
        snprintf(s_status, sizeof s_status, "Can't host: %s", netauth_error());
        return -1;
    }
    s_hosting = 1;
    {
        /* also list the game on the master server (if it can be reached) */
        PlatAddr m;
        if (net_master(&m) == 0)
            netauth_set_master(&m);
        s_status[0] = 0;
    }
    if (connect_to(0x7F000001u, NETP_PORT, 0) != 0) {
        netauth_stop();
        s_hosting = 0;
        return -1;
    }
    return 0;
}

int net_join(u32 ip, u16 port)
{
    if (plat_net_init() != 0) {
        snprintf(s_status, sizeof s_status, "%s", plat_net_error());
        return -1;
    }
    s_relay_gid = 0;
    return connect_to(ip, port, 0);
}

/* ---- master server ---------------------------------------------------------------------------- */
#define NET_DEFAULT_MASTER "slicks.miffe.org"

/* the master server's name: SLICKS_MASTER, else line 2 of NET.CFG, else the default */
const char *net_master_name(void)
{
    static char name[64];
    const char *e = getenv("SLICKS_MASTER");
    FILE *fp;

    if (e && e[0])
        return e;
    if (!name[0]) {
        strcpy(name, NET_DEFAULT_MASTER);
        if ((fp = fopen("NET.CFG", "r")) != NULL) {
            char line[64];
            if (fgets(line, sizeof line, fp) && fgets(line, sizeof line, fp)) {
                line[strcspn(line, "\r\n")] = 0;
                if (line[0])
                    strcpy(name, line);
            }
            fclose(fp);
        }
    }
    return name;
}

static char s_master_resolved[64];

void net_master_reset(void)
{
    s_master_resolved[0] = 0;
}

int net_master_resolve(void)
{
    PlatAddr m;
    return net_master(&m);
}

/* resolve the master server once; 0 = ok */
int net_master(PlatAddr *out)
{
    static PlatAddr m;
    char *resolved = s_master_resolved;
    const char *name = net_master_name();

    if (plat_net_init() != 0) {
        snprintf(s_status, sizeof s_status, "%s", plat_net_error());
        return -1;
    }
    if (strcmp(resolved, name) != 0) {
        char host[64];
        const char *colon = strchr(name, ':');      /* "host" or "host:port" */
        snprintf(host, sizeof host, "%.*s", colon ? (int)(colon - name) : (int)strlen(name), name);
        if (plat_net_resolve(host, &m.ip) != 0) {
            snprintf(s_status, sizeof s_status, "Can't find the server %.40s", name);
            return -1;
        }
        m.port = colon ? (u16)atoi(colon + 1) : NETP_PORT;
        strncpy(resolved, name, sizeof s_master_resolved - 1);
    }
    *out = m;
    netclient_master(&m);
    return 0;
}

/* join a game from the master server's list: a server-hosted session or an in-game host */
int net_join_listed(u32 game_id, byte kind, u32 *ip, u16 *port)
{
    PlatAddr m, h;
    u32 t0;

    if (net_master(&m) != 0)
        return -1;
#ifdef __EMSCRIPTEN__
    if (kind == 1) {
        /* the browser reaches in-game hosts only through the server's relay (no INTRODUCE) */
        netclient_use_relay(game_id);
        s_relay_gid = 0;
        return connect_to(0x7F000003u, NETP_PORT, 0);
    }
#endif
    netclient_connect_game(game_id);
    for (t0 = plat_ticks_ms(); plat_ticks_ms() - t0 < 3000; plat_idle()) {
        netclient_poll(plat_ticks_ms());
        if (kind == 0 && netclient_created() >= 0) {
            int session = netclient_created();
            if (session == 0) {
                snprintf(s_status, sizeof s_status, "That game doesn't exist any more");
                return -1;
            }
            s_relay_gid = 0;
            return connect_to(m.ip, m.port, (byte)session);
        }
        if (kind == 1 && netclient_introduced(&h)) {
            *ip = h.ip;
            *port = h.port;
            s_relay_gid = game_id;          /* the lobby switches to the relay if punching fails */
            s_join_ms = plat_ticks_ms();
            if (getenv("SLICKS_FORCE_RELAY")) {     /* testing: no direct packets at all */
                netclient_use_relay(game_id);
                s_relay_gid = 0;
            }
            return connect_to(h.ip, h.port, 0);
        }
    }
    snprintf(s_status, sizeof s_status, "No answer from the server");
    return -1;
}

/* create a server-hosted game and join it */
int net_create_server_game(void)
{
    byte players[4][NETP_PLAYER_SIZE];
    char name[24];
    PlatAddr m;
    u32 t0;

    if (net_master(&m) != 0)
        return -1;
    if (net_local_players(players) == 0) {
        snprintf(s_status, sizeof s_status, "No human players: set them up in PLAYERS first");
        return -1;
    }
    snprintf(name, sizeof name, "%.15s'S GAME", (const char *)players[0]);
    netclient_create(name);
    for (t0 = plat_ticks_ms(); plat_ticks_ms() - t0 < 3000; plat_idle()) {
        netclient_poll(plat_ticks_ms());
        if (netclient_created() > 0) {
            s_relay_gid = 0;
            return connect_to(m.ip, m.port, (byte)netclient_created());
        }
        if (netclient_created() == 0)
            break;
    }
    snprintf(s_status, sizeof s_status, "The server can't create a game now");
    return -1;
}

/* lobby: switch to the master's relay if the in-game host didn't answer directly (NAT) */
void net_join_check_relay(void)
{
    if (s_relay_gid && netclient_state() == NC_JOINING && plat_ticks_ms() - s_join_ms > 3000) {
        plat_log("net: no direct answer, using the relay");
        netclient_use_relay(s_relay_gid);
        s_relay_gid = 0;
    }
}

void net_leave(void)
{
    netclient_close();
    if (s_hosting)
        netauth_stop();
    s_hosting = 0;
    g_net_online = 0;
    g_net_abort = 1;
    /* during a race the online path stays until the race ends (it delivers a final END frame) */
    if (s_mode == NET_ONLINE && !g_net_lockstep)
        s_mode = NET_OFF;
    plat_set_poll_hook(NULL);
    plat_vga_set_fast(0);
}

static void set_abort(const char *why)
{
    if (!g_net_abort)
        snprintf(s_status, sizeof s_status, "%s", why);
    g_net_abort = 1;
}

static u32 mix_seed(u32 a, u32 b)
{
    u32 h = 2166136261u;
    h = net_hash(h, &a, sizeof a);
    h = net_hash(h, &b, sizeof b);
    return h;
}

/* messages that may arrive at any time while waiting for something else */
static void apply_shop_done(const byte *body, u32 len)
{
    NetBuf b;
    u32 n, k;
    int i;

    nb_init(&b, (void *)body, len);
    n = nb_get8(&b);
    for (k = 0; k < n && k < 4; k++) {
        byte slot = (byte)nb_get8(&b);
        byte car = (byte)nb_get8(&b);
        i16 money = (i16)nb_get16(&b);
        i16 up[13];
        for (i = 0; i < 13; i++)
            up[i] = (i16)nb_get16(&b);
        if (b.err || slot > 3)
            return;
        if (g_player_car[slot] != car) {
            g_player_car[slot] = car;
            load_player_car((signed char)slot, (char)car);
        }
        g_player_money[slot] = money;
        memcpy(g_player_upgrades[slot], up, sizeof up);
    }
}

static byte s_shop_got;             /* slots whose SHOP_DONE arrived (bits) */

static void handle_async(byte mtype, const byte *body, u32 len)
{
    switch (mtype) {
    case NETM_DESYNC:
        set_abort("The game went out of sync - race aborted");
        break;
    case NETM_PEER_LEFT:
        if (len >= 2) {
            i16 s;
            for (s = 0; s < 4; s++)
                if (body[1] & (1 << s)) {
                    g_player_type[s] = 1;           /* a computer drives on */
                    s_shop_got |= (byte)(1 << s);
                }
        }
        break;
    case NETM_SHOP_DONE:
        apply_shop_done(body, len);
        if (len >= 2) {
            u32 k;
            for (k = 0; k < body[0] && 1 + k * 30 < len; k++)
                s_shop_got |= (byte)(1 << (body[1 + k * 30] & 3));
        }
        break;
    default:
        break;
    }
}

/* a fresh Esc press while waiting (an Esc still held from the screen before doesn't count) */
static byte s_esc_prev = 1;

static byte esc_pressed(void)
{
    byte down = (g_last_scancode & 0xff) == 0x01;
    byte fresh = down && !s_esc_prev;
    s_esc_prev = down;
    return fresh;
}

/* wait for a message of type want (others are handled on the way); -1 on abort */
static int wait_msg(byte want, byte *buf, u32 *len, u32 cap)
{
    byte mtype;

    s_esc_prev = 1;
    for (;;) {
        if (g_net_abort)
            return -1;
        if (netclient_state() == NC_LOST || netclient_state() == NC_NONE) {
            set_abort(netclient_reason()[0] ? netclient_reason() : "Connection lost");
            return -1;
        }
        while (netclient_recv(&mtype, buf, len, cap)) {
            if (mtype == want)
                return 0;
            handle_async(mtype, buf, *len);
            if (g_net_abort)
                return -1;
        }
        if (esc_pressed()) {                /* Esc while waiting: leave */
            net_leave();
            set_abort("You left the game");
            return -1;
        }
        plat_idle();
    }
}

/* a status line in the middle of the screen; the race screen's background under it is saved
 * (status_clear restores it, else the text would stay in the race picture) */
#define STATUS_X 60
#define STATUS_Y 92
#define STATUS_W 200                /* pixels (x_get_pbm takes pixels) */
#define STATUS_H 17
static byte s_status_bg[2 + STATUS_W * STATUS_H + 8];
static uint s_status_page;
static byte s_status_saved;

static void status_line(const char *text)
{
    if (!s_status_saved) {
        x_get_pbm(STATUS_X, STATUS_Y, STATUS_W, STATUS_H, s_status_bg, g_x_visible_page_offs);
        s_status_page = g_x_visible_page_offs;
        s_status_saved = 1;
    }
    x_rect_fill_clipped(STATUS_X, STATUS_Y, STATUS_X + STATUS_W - 1, STATUS_Y + STATUS_H - 1, 0,
                        g_x_visible_page_offs);
    font_print(160, 96, text, g_font_main, 1, g_x_visible_page_offs);
}

static void status_clear(void)
{
    if (s_status_saved)
        x_put_pbm(STATUS_X, STATUS_Y, s_status_bg, s_status_page);
    s_status_saved = 0;
}

void net_shop_begin(void)
{
    if (s_mode == NET_ONLINE)
        rng_state_set(mix_seed(s_match_seed, 0x5000u + (u32)g_playlist_pos));
}

/* after the shop: exchange purchases, get the owner's race setup, wait until everybody is ready */
static int online_race_setup(const char *track, byte had_shop)
{
    byte buf[SETUP_MAX + 8];
    u32 len, race = (u32)g_playlist_pos;
    i16 s;
    NetBuf b;

    (void)track;
    s_status_saved = 0;             /* (shop screen: not restored, the race screen replaces it) */
    netclient_set_race(race);
    if (had_shop) {
        byte body[1 + 4 * 30], slots[4];
        int n = netclient_local_slots(slots), i;
        byte need = 0;

        nb_init(&b, body, sizeof body);
        nb_put8(&b, (u32)n);
        for (i = 0; i < n; i++) {
            nb_put8(&b, slots[i]);
            nb_put8(&b, g_player_car[slots[i]]);
            nb_put16(&b, (u16)g_player_money[slots[i]]);
            for (s = 0; s < 13; s++)
                nb_put16(&b, (u16)g_player_upgrades[slots[i]][s]);
        }
        netclient_send(NETM_SHOP_DONE, body, b.n);
        for (s = 0; s < 4; s++)
            if ((signed char)g_player_type[s] < 0)
                need |= (byte)(1 << s);
        status_line("WAITING FOR THE OTHER PLAYERS...");
        s_esc_prev = 1;
        /* every human's purchases (ours come back through the authority too) */
        while ((s_shop_got & need) != need) {
            byte mtype;
            if (g_net_abort || netclient_state() != NC_JOINED) {
                set_abort("Connection lost");
                return -1;
            }
            /* only the messages handled here: a RACE_SETUP right behind the last SHOP_DONE must
             * stay queued for wait_msg below */
            while (netclient_peek(&mtype) && (mtype == NETM_SHOP_DONE || mtype == NETM_PEER_LEFT ||
                                               mtype == NETM_DESYNC || mtype == NETM_CHAT) &&
                   netclient_recv(&mtype, buf, &len, sizeof buf))
                handle_async(mtype, buf, len);
            if (esc_pressed()) {
                net_leave();
                set_abort("You left the game");
                return -1;
            }
            plat_idle();
        }
    }
    s_shop_got = 0;

    if (net_is_owner()) {
        byte setup[SETUP_MAX];
        NetBuf sb;
        nb_init(&sb, setup, sizeof setup);
        memset(s_track, 0, sizeof s_track);
        strncpy(s_track, track, TRACK_NAME_LEN);
        s_seed = mix_seed(s_match_seed, race);
        setup_write(&sb);
        nb_init(&b, buf, sizeof buf);
        nb_put32(&b, race);
        nb_put16(&b, sb.n);
        nb_putn(&b, setup, sb.n);
        netclient_send(NETM_RACE_SETUP, buf, b.n);
    }
    status_line("WAITING FOR THE HOST...");
    for (;;) {
        NetBuf rb;
        u32 r;
        if (wait_msg(NETM_RACE_SETUP, buf, &len, sizeof buf) != 0)
            return -1;
        plat_log("net: RACE_SETUP %lu bytes", (unsigned long)len);
        nb_init(&rb, buf, len);
        r = nb_get32(&rb);
        if (r != race)
            continue;
        len = nb_get16(&rb);
        nb_init(&b, buf + 6, len);
        setup_read(&b);
        break;
    }
    return 0;
}

/* the race is loaded: tell the authority and wait until everybody is (frames start with GO) */
void net_race_ready(void)
{
    byte buf[64], r4[4];
    u32 len, race = (u32)g_playlist_pos;
    NetBuf b;

    if (s_mode != NET_ONLINE || !g_net_lockstep || g_net_abort)
        return;
    nb_init(&b, r4, sizeof r4);
    nb_put32(&b, race);
    netclient_send(NETM_READY, r4, 4);
    s_status_saved = 0;             /* the race screen: save its background */
    status_line("WAITING FOR THE OTHER PLAYERS...");
    while (wait_msg(NETM_GO, buf, &len, sizeof buf) == 0) {
        NetBuf gb;
        nb_init(&gb, buf, len);
        if (nb_get32(&gb) == race) {
            plat_log("net: GO race %lu", (unsigned long)race);
            status_clear();
            return;
        }
    }
}

/* one frame from the authority (waits); sends this machine's inputs first */
static void online_frame(i16 local_dt)
{
    byte slots[4], ctl[4], fr[NETP_FRAME_SIZE];
    int n = netclient_local_slots(slots), i;
    byte mtype;

    for (i = 0; i < n; i++) {
        if ((signed char)g_player_type[slots[i]] < 0)
            read_local_joystick((signed char)slots[i], (signed char)local_dt);
        ctl[i] = pack_ctl(&g_net_local_ctl[slots[i]]);
    }
    netclient_send_input(++s_input_seq, s_frame, n, slots, ctl);

    if (s_frame % 70 == 0)
        plat_log("net: frame %lu, %lu received, state %d", (unsigned long)s_frame,
                 (unsigned long)netclient_frames_received(), netclient_state());
    while (!netclient_frame(s_frame, fr)) {
        if (g_net_abort || netclient_state() != NC_JOINED ||
            (netclient_peek(&mtype) && mtype == NETM_DESYNC)) {
            if (netclient_peek(&mtype) && mtype == NETM_DESYNC)
                set_abort("The game went out of sync - race aborted");
            else
                set_abort("Connection lost");
            /* end the race right here (a local frame: not logged, it isn't the authority's) */
            s_cur.dt = 1;
            s_cur.events = NET_EV_END_RACE | NET_EV_END_MATCH;
            s_local_frame = 1;
            return;
        }
        plat_idle();
    }
    s_cur.dt = fr[0] ? fr[0] : 1;
    memcpy(s_cur.ctl, fr + 1, 4);
    s_cur.events = fr[5];
    for (i = 0; i < 4; i++)
        if (fr[6] & (1 << i))
            g_player_type[i] = 1;           /* that player left: a computer drives on */
    /* behind the authority: don't wait for the vertical retrace until caught up */
    plat_vga_set_fast(netclient_frames_received() > s_frame + 3);
}

void net_owner_event(byte events)
{
    netclient_send(NETM_EVENT, &events, 1);
}

/* after a race: the owner chooses, everybody follows */
byte net_intermission(void)
{
    byte buf[64];
    u32 len;

    x_rect_fill_clipped(0, 0, 319, 199, 0, g_x_visible_page_offs);
    palette_fade(0, 100, 0, g_palette_main);
    font_set_color(palette_find_nearest(60, 60, 30, g_palette_main), g_font_main, 0);
    if (net_is_owner()) {
        byte choice = 0xff;
        font_print(160, 90, "ENTER: NEXT RACE    F10: END MATCH", g_font_main, 1, g_x_visible_page_offs);
        while (choice == 0xff) {
            i16 key = kbd_wait_key(0);
            if (key == 0x1c || key == 0x39)
                choice = 0;
            else if (key == 0x44 || key == 0x01)
                choice = 1;
            if (netclient_state() != NC_JOINED) {
                set_abort("Connection lost");
                return 1;
            }
        }
        netclient_send(NETM_NEXT, &choice, 1);
    } else {
        font_print(160, 90, "WAITING FOR THE HOST...", g_font_main, 1, g_x_visible_page_offs);
    }
    if (wait_msg(NETM_NEXT, buf, &len, sizeof buf) != 0)
        return 1;
    return buf[0] == 1;
}

/* owner: start the match with this machine's settings, playlist and computer drivers */
void net_send_match(void)
{
    byte buf[NETC_MSG_MAX];
    NetBuf b;
    NetLobby l;
    const GameOption *opt = &g_settings.laps;
    u32 rate = (u32)g_0580 * 5;
    i16 i, s, ncomp = 0, comp[4];

    netclient_lobby(&l);
    setup_race_players(0, 0);
    apply_game_mode_rules();
    for (s = 0; s < 4; s++)
        if ((signed char)g_player_type[s] > 0)
            comp[ncomp++] = s;
    nb_init(&b, buf, sizeof buf);
    nb_put32(&b, new_seed());
    nb_put16(&b, (u32)((u64)1193182u * rate / 65536u));    /* timer ticks/s * 100 */
    for (i = 0; i < 11; i++)
        nb_put16(&b, (u16)opt[i].value);
    if (g_settings.playlist_count <= 0) {
        g_playlist[0] = rnd(g_track_count);
        g_settings.playlist_count = 1;
    }
    nb_put8(&b, (u32)g_settings.playlist_count);
    for (i = 0; i < g_settings.playlist_count; i++) {
        char path[90];
        const char *name = file_list_entry(g_track_names, g_playlist[i]);
        nb_putn(&b, name, TRACK_NAME_LEN);
        snprintf(path, sizeof path, "%s%.8s.SS", g_track_dir, name);   /* names are stored without .SS */
        nb_put32(&b, net_track_crc32(path));
    }
    /* slots: the lobby's humans, the remaining slots get this machine's computer drivers */
    for (s = 0, i = 0; s < 4; s++) {
        byte pl[NETP_PLAYER_SIZE];
        if (l.type[s] == NETP_SLOT_HUMAN) {
            nb_put8(&b, NETP_SLOT_HUMAN);
            nb_putn(&b, l.player[s], NETP_PLAYER_SIZE);
            continue;
        }
        memset(pl, 0, sizeof pl);
        if (i < ncomp) {
            i16 cs = comp[i++], prof = g_slot_profile[cs];
            memcpy(pl, g_profile_names[prof], 20);
            pl[21] = g_profile_level[prof];
            pl[22] = g_profile_flags[prof];
            memcpy(pl + 23, g_player_colors[cs], 6);
            pl[29] = g_player_car[cs];
            nb_put8(&b, NETP_SLOT_COMPUTER);
        } else {
            nb_put8(&b, NETP_SLOT_EMPTY);
        }
        nb_putn(&b, pl, NETP_PLAYER_SIZE);
    }
    netclient_send(NETM_MATCH, buf, b.n);
}

/* run a whole match from a MATCH message; the local settings/players are restored afterwards */
void net_match_run(const byte *match, u32 len)
{
    GameSettings saved_settings = g_settings;
    i16 saved_slots[4], saved_playlist[100];
    i16 saved_count = g_settings.playlist_count, i, s, n;
    NetBuf b;
    GameOption *opt = &g_settings.laps;
    char bad[80] = "";

    memcpy(saved_slots, g_slot_profile, sizeof saved_slots);
    memcpy(saved_playlist, g_playlist, sizeof(i16) * (saved_count > 0 ? saved_count : 0));
    nb_init(&b, (void *)match, len);
    s_match_seed = nb_get32(&b);
    nb_get16(&b);                           /* tick rate: the authority's business */
    for (i = 0; i < 11; i++)
        opt[i].value = (i16)nb_get16(&b);
    n = (i16)nb_get8(&b);
    g_settings.playlist_count = 0;
    for (i = 0; i < n; i++) {
        char name[TRACK_NAME_LEN + 1], path[90];
        u32 crc;
        i16 t;
        nb_getn(&b, name, TRACK_NAME_LEN);
        name[TRACK_NAME_LEN] = 0;
        crc = nb_get32(&b);
        for (t = 0; t < g_track_count; t++)
            if (strnicmp(file_list_entry(g_track_names, t), name, TRACK_NAME_LEN) == 0)
                break;
        snprintf(path, sizeof path, "%s%.8s.SS", g_track_dir, name);   /* names are stored without .SS */
        if (t == g_track_count) {
            snprintf(bad, sizeof bad, "Track %s is missing here", name);
            break;
        }
        if (net_track_crc32(path) != crc) {
            snprintf(bad, sizeof bad, "Track %s differs from the host's\nhere %08lX, host %08lX", name,
                     (unsigned long)net_track_crc32(path), (unsigned long)crc);
            break;
        }
        g_playlist[g_settings.playlist_count++] = t;
    }
    for (s = 0; s < 4; s++) {
        byte type = (byte)nb_get8(&b), pl[NETP_PLAYER_SIZE];
        i16 prof = NET_PROFILE_BASE + s;
        nb_getn(&b, pl, NETP_PLAYER_SIZE);
        memcpy(g_profile_names[prof], pl, 20);
        g_profile_names[prof][20] = 0;
        g_profile_level[prof] = pl[21];
        g_profile_flags[prof] = pl[22];
        memcpy(g_profile_colors[prof], pl + 23, 6);
        g_profile_car[prof] = pl[29];
        memcpy(g_player_colors[s], pl + 23, 6);
        g_player_type[s] = type == NETP_SLOT_HUMAN ? -1 : type == NETP_SLOT_COMPUTER ? 1 : 0;
        g_slot_profile[s] = type == NETP_SLOT_EMPTY ? 0 : prof;
        g_player_car[s] = pl[29] < g_car_count ? pl[29] : 0;
    }
    if (b.err || bad[0]) {
        snprintf(s_status, sizeof s_status, "%s", bad[0] ? bad : "Bad MATCH");
        plat_log("net: %s (track dir \"%s\")", s_status, g_track_dir);
        net_leave();
    } else {
        /* the player tables as setup_race_players would build them (without profile lookups) */
        g_num_players = 0;
        for (s = 0, i = 0; s < 4; s++) {
            if (g_player_type[s] != 0) {
                g_num_players++;
                load_player_car((signed char)s, (char)g_player_car[s]);
            }
            if ((signed char)g_player_type[s] < 0)
                g_human_players[i++] = (byte)s;
        }
        for (; i < 4; i++)
            g_human_players[i] = 3;
        apply_game_mode_rules();
        rng_state_set(s_match_seed);
        shuffle_start_positions(1);
        for (s = 0; s < 4; s++) {
            g_player_money[s] = g_rule_start_money;
            g_player_points[s] = 0;
            for (i = 0; i < 13; i++) {
                g_player_upgrades[s][i] = 0;
                if (g_rule_tuning == 0 && (g_part_flags[i] & 1))
                    g_player_upgrades[s][i] = 4;
            }
        }
        s_shop_got = 0;
        for (g_playlist_pos = 0; g_playlist_pos < g_settings.playlist_count && !g_net_abort; g_playlist_pos++)
            play_race(file_list_entry(g_track_names, g_playlist[g_playlist_pos]), g_playlist[g_playlist_pos]);
        g_playlist_pos = 0;
    }
    g_net_abort = 0;                /* (an abort only ends this match) */
    /* back to this machine's own settings and players */
    g_settings = saved_settings;
    g_settings.playlist_count = saved_count;
    memcpy(g_playlist, saved_playlist, sizeof(i16) * (saved_count > 0 ? saved_count : 0));
    memcpy(g_slot_profile, saved_slots, sizeof saved_slots);
    setup_race_players(0, 1);
    apply_game_mode_rules();
}
