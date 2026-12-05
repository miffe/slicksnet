/*
 * netclient.c - connection to a frame authority and LAN discovery (see netclient.h,
 * notes/protocol.md).
 */
#include <stdio.h>
#include <string.h>
#include "netclient.h"

#define MSGQ        32
#define MSG_MAX     NETC_MSG_MAX
#define FRAME_RING  1024
#define MAX_HOSTS   16

static struct {
    int sock;
    int state;
    uint32_t now;                   /* time of the last netclient_poll */
    NetConn conn;
    uint8_t peer_id, nlocal, slots[4];
    char reason[64];
    NetLobby lobby;
    uint32_t lobby_ver;
    /* reliable messages for the game */
    uint32_t qhead, qtail;
    uint8_t qtype[MSGQ];
    uint32_t qlen[MSGQ];
    uint8_t q[MSGQ][MSG_MAX];
    /* frames */
    uint32_t race, have;            /* frames 0..have-1 of race are stored */
    uint8_t ring[FRAME_RING][NETP_FRAME_SIZE];
} C = { -1 };

static uint32_t s_pending_relay;    /* use_relay before connect: the first HELLO goes via the relay */

/* master server */
#define MAX_GAMES 32
static struct {
    PlatAddr addr;
    uint8_t have;
    uint32_t nonce;
    int ngames;
    NetGameInfo games[MAX_GAMES];
    int created;                    /* -1 none, else session (0 = refused) */
    uint8_t introduced;
    PlatAddr intro;
} M = { { 0, 0 }, 0, 0, 0, { { 0 } }, -1, 0, { 0, 0 } };

static struct {
    int sock;
    uint32_t nonce, last_ms;
    int n;
    NetHostInfo hosts[MAX_HOSTS];
} D = { -1 };

/* ---- discovery -------------------------------------------------------------------------------- */
int netclient_discover_start(void)
{
    netclient_discover_stop();
    D.sock = plat_udp_open(0);
    if (D.sock < 0)
        return -1;
    D.nonce = (uint32_t)D.sock * 2654435761u ^ 0x5eed;
    D.last_ms = 0;
    D.n = 0;
    return 0;
}

void netclient_discover_stop(void)
{
    if (D.sock >= 0)
        plat_udp_close(D.sock);
    D.sock = -1;
}

int netclient_discover_poll(NetHostInfo *out, int max, uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    PlatAddr from;
    int n, i;

    if (D.sock < 0)
        return 0;
    if (D.last_ms == 0 || now - D.last_ms >= 1000) {
        uint8_t q[8];
        NetBuf b;
        PlatAddr bc;
        bc.ip = 0xFFFFFFFFu;
        bc.port = NETP_PORT;
        nb_init(&b, q, sizeof q);
        nb_header(&b, NETP_DISCOVER, 0);
        nb_put32(&b, D.nonce);
        plat_udp_send(D.sock, &bc, q, (int)b.n);
        bc.ip = 0x7F000001u;            /* also a host on this machine (broadcasts may not loop back) */
        plat_udp_send(D.sock, &bc, q, (int)b.n);
        D.last_ms = now ? now : 1;
    }
    while ((n = plat_udp_recv(D.sock, &from, pkt, sizeof pkt)) > 0) {
        NetBuf b;
        uint8_t session;
        NetHostInfo h;

        nb_init(&b, pkt, (uint32_t)n);
        if (nb_parse_header(&b, &session) != NETP_ANNOUNCE || nb_get32(&b) != D.nonce)
            continue;
        memset(&h, 0, sizeof h);
        nb_getn(&b, h.name, 24);
        h.humans = (uint8_t)nb_get8(&b);
        h.max = (uint8_t)nb_get8(&b);
        h.state = (uint8_t)nb_get8(&b);
        h.addr.ip = from.ip;
        h.addr.port = (uint16_t)nb_get16(&b);
        if (b.err)
            continue;
        /* the same host may answer on 127.0.0.1 and its LAN address: keep one entry per name+port */
        for (i = 0; i < D.n; i++)
            if (strcmp(D.hosts[i].name, h.name) == 0 && D.hosts[i].addr.port == h.addr.port)
                break;
        if (i < D.n) {
            if ((D.hosts[i].addr.ip >> 24) == 127)
                D.hosts[i] = h;             /* prefer the LAN address */
        } else if (D.n < MAX_HOSTS) {
            D.hosts[D.n++] = h;
        }
    }
    for (i = 0; i < D.n && i < max; i++)
        out[i] = D.hosts[i];
    return i;
}

/* ---- connection ------------------------------------------------------------------------------- */
static int open_socket(void)
{
    if (C.sock >= 0)
        return 0;
    C.sock = plat_udp_open(0);
    if (C.sock < 0) {
        snprintf(C.reason, sizeof C.reason, "%s", plat_net_error());
        return -1;
    }
    return 0;
}

int netclient_connect(const PlatAddr *host, uint8_t session, int nlocal, uint8_t players[][NETP_PLAYER_SIZE],
                      uint32_t crc000, uint32_t crcdat, uint32_t now)
{
    uint8_t body[2 + 4 * NETP_PLAYER_SIZE + 8];
    NetBuf b;
    int i, sock;

    if (C.state != NC_NONE)
        netclient_close();
    sock = C.sock;                  /* keep the socket of the master queries (its NAT mapping) */
    memset(&C, 0, sizeof C);
    C.sock = sock;
    if (open_socket() != 0) {
        C.state = NC_REFUSED;
        return -1;
    }
    C.now = now;
    netconn_init(&C.conn, C.sock, host, session, now);
    if (s_pending_relay) {
        C.conn.relay_id = s_pending_relay;
        C.conn.relay_via = M.addr;
        s_pending_relay = 0;
    }
    nb_init(&b, body, sizeof body);
    nb_put8(&b, NETP_GAME_VERSION);
    nb_put8(&b, (uint32_t)nlocal);
    for (i = 0; i < nlocal; i++)
        nb_putn(&b, players[i], NETP_PLAYER_SIZE);
    nb_put32(&b, crc000);
    nb_put32(&b, crcdat);
    netconn_send(&C.conn, NETM_HELLO, body, b.n, now);
    C.state = NC_JOINING;
    return 0;
}

void netclient_close(void)
{
    if (C.sock < 0)
        return;
    if (C.state == NC_JOINED)
        netconn_send(&C.conn, NETM_LEAVE, NULL, 0, C.now);  /* best effort (else the timeout) */
    plat_udp_close(C.sock);
    C.sock = -1;
    C.state = NC_NONE;
    M.created = -1;
    M.introduced = 0;
}

/* ---- master server ------------------------------------------------------------------------------ */
static void master_send(uint8_t type, const void *body, uint32_t len)
{
    uint8_t pkt[64];
    NetBuf b;

    if (!M.have || open_socket() != 0)
        return;
    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, type, 0);
    nb_putn(&b, body, len);
    plat_udp_send(C.sock, &M.addr, pkt, (int)b.n);
}

int netclient_master(const PlatAddr *master)
{
    M.addr = *master;
    M.have = 1;
    M.created = -1;
    M.introduced = 0;
    return open_socket();
}

void netclient_list_request(uint32_t now)
{
    uint8_t body[4];
    NetBuf b;

    M.nonce = now ^ 0x5113c5u;
    M.ngames = 0;
    nb_init(&b, body, sizeof body);
    nb_put32(&b, M.nonce);
    master_send(NETP_LIST, body, b.n);
}

int netclient_list(NetGameInfo *out, int max)
{
    int i;
    for (i = 0; i < M.ngames && i < max; i++)
        out[i] = M.games[i];
    return i;
}

void netclient_create(const char *name)
{
    char n[24];
    memset(n, 0, sizeof n);
    strncpy(n, name, sizeof n - 1);
    M.created = -1;
    master_send(NETP_CREATE, n, sizeof n);
}

void netclient_connect_game(uint32_t game_id)
{
    uint8_t body[4];
    NetBuf b;

    M.created = -1;
    M.introduced = 0;
    nb_init(&b, body, sizeof body);
    nb_put32(&b, game_id);
    master_send(NETP_CONNECT, body, b.n);
}

int netclient_created(void) { return M.created; }

int netclient_introduced(PlatAddr *host)
{
    if (M.introduced)
        *host = M.intro;
    return M.introduced;
}

void netclient_use_relay(uint32_t game_id)
{
    if (C.state == NC_NONE) {
        s_pending_relay = game_id;
        return;
    }
    C.conn.relay_id = game_id;
    C.conn.relay_via = M.addr;
    C.conn.last_resend_ms = 0;      /* resend at once, now through the relay */
}

static uint32_t get_ip(NetBuf *b)
{
    uint8_t ip[4];
    nb_getn(b, ip, 4);              /* network order on the wire */
    return ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | ip[3];
}

static void master_packet(int type, NetBuf *b)
{
    switch (type) {
    case NETP_LISTED: {
        uint32_t nonce = nb_get32(b), n = nb_get8(b), k;
        if (b->err || nonce != M.nonce)
            return;
        if (M.ngames >= MAX_GAMES || n == 0)
            M.ngames = 0;           /* (a new list: LISTED packets of one request follow each other) */
        for (k = 0; k < n && M.ngames < MAX_GAMES; k++) {
            NetGameInfo *g = &M.games[M.ngames];
            memset(g, 0, sizeof *g);
            g->id = nb_get32(b);
            nb_getn(b, g->name, 24);
            g->humans = (uint8_t)nb_get8(b);
            g->max = (uint8_t)nb_get8(b);
            g->state = (uint8_t)nb_get8(b);
            g->kind = (uint8_t)nb_get8(b);
            g->addr.ip = get_ip(b);
            g->addr.port = (uint16_t)nb_get16(b);
            if (b->err)
                break;
            M.ngames++;
        }
        break;
    }
    case NETP_CREATED:
        M.created = (int)nb_get8(b);
        break;
    case NETP_INTRODUCE:
        M.intro.ip = get_ip(b);
        M.intro.port = (uint16_t)nb_get16(b);
        if (!b->err) {
            M.introduced = 1;
            /* punch towards the host (its side punches towards us) */
            {
                uint8_t pkt[8];
                NetBuf o;
                nb_init(&o, pkt, sizeof pkt);
                nb_header(&o, NETP_PUNCH, 0);
                nb_put32(&o, 0);
                plat_udp_send(C.sock, &M.intro, pkt, (int)o.n);
            }
        }
        break;
    default:
        break;
    }
}

int netclient_state(void) { return C.state; }
const char *netclient_reason(void) { return C.reason; }
uint8_t netclient_peer_id(void) { return C.peer_id; }

int netclient_local_slots(uint8_t slots[4])
{
    memcpy(slots, C.slots, 4);
    return C.nlocal;
}

uint32_t netclient_lobby(NetLobby *out)
{
    if (out)
        *out = C.lobby;
    return C.lobby_ver;
}

int netclient_recv(uint8_t *mtype, uint8_t *buf, uint32_t *len, uint32_t cap)
{
    uint32_t k;

    if (C.qhead == C.qtail)
        return 0;
    k = C.qhead % MSGQ;
    *mtype = C.qtype[k];
    *len = C.qlen[k] < cap ? C.qlen[k] : cap;
    memcpy(buf, C.q[k], *len);
    C.qhead++;
    return 1;
}

int netclient_peek(uint8_t *mtype)
{
    if (C.qhead == C.qtail)
        return 0;
    *mtype = C.qtype[C.qhead % MSGQ];
    return 1;
}

int netclient_send(uint8_t mtype, const void *body, uint32_t len)
{
    if (C.state != NC_JOINED)
        return -1;
    return netconn_send(&C.conn, mtype, body, len, C.now);
}

static void deliver(uint8_t mtype, const uint8_t *body, uint32_t len)
{
    NetBuf b;
    int i;

    nb_init(&b, (void *)body, len);
    switch (mtype) {
    case NETM_WELCOME:
        C.conn.session = (uint8_t)nb_get8(&b);
        C.peer_id = (uint8_t)nb_get8(&b);
        C.nlocal = (uint8_t)nb_get8(&b);
        for (i = 0; i < C.nlocal && i < 4; i++)
            C.slots[i] = (uint8_t)nb_get8(&b);
        C.state = NC_JOINED;
        return;
    case NETM_REFUSE:
        memset(C.reason, 0, sizeof C.reason);
        memcpy(C.reason, body, len < sizeof C.reason - 1 ? len : sizeof C.reason - 1);
        C.state = NC_REFUSED;
        return;
    case NETM_LOBBY:
        C.lobby.owner = (uint8_t)nb_get8(&b);
        C.lobby.state = (uint8_t)nb_get8(&b);
        for (i = 0; i < 4; i++) {
            C.lobby.type[i] = (uint8_t)nb_get8(&b);
            C.lobby.peer[i] = (uint8_t)nb_get8(&b);
            nb_getn(&b, C.lobby.player[i], NETP_PLAYER_SIZE);
            C.lobby.ready[i] = (uint8_t)nb_get8(&b);
        }
        C.lobby_ver++;
        return;
    default:
        break;
    }
    if (C.qtail - C.qhead < MSGQ && len <= MSG_MAX) {
        uint32_t k = C.qtail % MSGQ;
        C.qtype[k] = mtype;
        C.qlen[k] = len;
        memcpy(C.q[k], body, len);
        C.qtail++;
    }
}

/* a packet from the authority (directly or unwrapped from RELAY) */
static void game_packet(uint8_t *pkt, int n, uint32_t now)
{
    NetBuf b;
    uint8_t session;
    int type;

    nb_init(&b, pkt, (uint32_t)n);
    type = nb_parse_header(&b, &session);
    if (type < 0 || type == NETP_PUNCH)
        return;
    if (type == NETP_FRAMES) {
        uint32_t race = nb_get32(&b), first = nb_get32(&b), cnt = nb_get8(&b), f;
        C.conn.last_rx_ms = now;
        if (b.err || race != C.race)
            return;
        for (f = first; f < first + cnt; f++) {
            uint8_t fr[NETP_FRAME_SIZE];
            nb_getn(&b, fr, NETP_FRAME_SIZE);
            if (b.err)
                break;
            if (f == C.have && f < C.have + FRAME_RING) {
                memcpy(C.ring[f % FRAME_RING], fr, NETP_FRAME_SIZE);
                C.have++;
            }
        }
        return;
    }
    {
        uint8_t mtype;
        const uint8_t *body;
        uint32_t len;
        if (netconn_receive(&C.conn, type, &b, &mtype, &body, &len, now))
            deliver(mtype, body, len);
    }
}

void netclient_poll(uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    PlatAddr from;
    int n;

    if (C.sock < 0)
        return;
    C.now = now;
    while ((n = plat_udp_recv(C.sock, &from, pkt, sizeof pkt)) > 0) {
        if (M.have && from.ip == M.addr.ip && from.port == M.addr.port &&
            !(C.state != NC_NONE && C.conn.session != 0 && !C.conn.relay_id)) {
            /* the master server: lobby answers, or RELAY around a packet of the in-game host */
            NetBuf b;
            uint8_t session;
            int type;
            nb_init(&b, pkt, (uint32_t)n);
            type = nb_parse_header(&b, &session);
            if (type == NETP_RELAY && C.conn.relay_id && n > NETP_RELAY_HDR)
                game_packet(pkt + NETP_RELAY_HDR, n - NETP_RELAY_HDR, now);
            else if (type >= 0)
                master_packet(type, &b);
            continue;
        }
        if (C.state == NC_NONE || from.ip != C.conn.addr.ip || from.port != C.conn.addr.port)
            continue;
        game_packet(pkt, n, now);
    }
    if (C.state != NC_NONE && netconn_tick(&C.conn, now) < 0 && C.state != NC_REFUSED) {
        snprintf(C.reason, sizeof C.reason, "Connection lost");
        C.state = NC_LOST;
    }
}

void netclient_set_race(uint32_t race)
{
    C.race = race;
    C.have = 0;
}

int netclient_frame(uint32_t n, uint8_t fr[NETP_FRAME_SIZE])
{
    if (n >= C.have || C.have - n > FRAME_RING)
        return 0;
    memcpy(fr, C.ring[n % FRAME_RING], NETP_FRAME_SIZE);
    return 1;
}

uint32_t netclient_frames_received(void) { return C.have; }

void netclient_send_input(uint32_t seq, uint32_t done, int n, const uint8_t *slots, const uint8_t *ctl)
{
    uint8_t pkt[32];
    NetBuf b;
    int i;

    if (C.state != NC_JOINED)
        return;
    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, NETP_INPUT, C.conn.session);
    nb_put32(&b, seq);
    nb_put32(&b, C.race);           /* frame acknowledgement: the authority resends from here */
    nb_put32(&b, C.have);
    nb_put32(&b, done);             /* frames simulated: the authority paces the slowest machine */
    nb_put8(&b, (uint32_t)n);
    for (i = 0; i < n; i++) {
        nb_put8(&b, slots[i]);
        nb_put8(&b, ctl[i]);
    }
    netconn_raw(&C.conn, pkt, b.n, C.now);
}

void netclient_send_hash(uint32_t race, uint32_t frame, uint32_t hash)
{
    uint8_t pkt[16];
    NetBuf b;

    if (C.state != NC_JOINED)
        return;
    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, NETP_HASH, C.conn.session);
    nb_put32(&b, race);
    nb_put32(&b, frame);
    nb_put32(&b, hash);
    netconn_raw(&C.conn, pkt, b.n, C.now);
}
