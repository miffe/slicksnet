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
int netclient_connect(const PlatAddr *host, int nlocal, uint8_t players[][NETP_PLAYER_SIZE],
                      uint32_t crc000, uint32_t crcdat, uint32_t now)
{
    uint8_t body[2 + 4 * NETP_PLAYER_SIZE + 8];
    NetBuf b;
    int i;

    netclient_close();
    memset(&C, 0, sizeof C);
    C.sock = plat_udp_open(0);
    if (C.sock < 0) {
        snprintf(C.reason, sizeof C.reason, "%s", plat_net_error());
        C.state = NC_REFUSED;
        return -1;
    }
    C.now = now;
    netconn_init(&C.conn, C.sock, host, 0, now);
    nb_init(&b, body, sizeof body);
    nb_put8(&b, NETP_VERSION);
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

void netclient_poll(uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    PlatAddr from;
    int n;

    if (C.sock < 0 || C.state == NC_NONE)
        return;
    C.now = now;
    while ((n = plat_udp_recv(C.sock, &from, pkt, sizeof pkt)) > 0) {
        NetBuf b;
        uint8_t session;
        int type;

        if (from.ip != C.conn.addr.ip || from.port != C.conn.addr.port)
            continue;
        nb_init(&b, pkt, (uint32_t)n);
        type = nb_parse_header(&b, &session);
        if (type < 0)
            continue;
        if (type == NETP_FRAMES) {
            uint32_t race = nb_get32(&b), first = nb_get32(&b), cnt = nb_get8(&b), f;
            C.conn.last_rx_ms = now;
            if (b.err || race != C.race)
                continue;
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
            continue;
        }
        {
            uint8_t mtype;
            const uint8_t *body;
            uint32_t len;
            if (netconn_receive(&C.conn, type, &b, &mtype, &body, &len, now))
                deliver(mtype, body, len);
        }
    }
    if (netconn_tick(&C.conn, now) < 0 && C.state != NC_REFUSED) {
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
