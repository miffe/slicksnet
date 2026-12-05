/*
 * netauth.c - frame authority of an in-game hosted session (see netauth.h, notes/protocol.md).
 *
 * Owns the peers, the slot table and the frame clock. It never simulates the game: it relays the
 * owner's decisions, collects inputs and hashes, and produces the frames. The Go master server
 * implements the same logic for server-hosted sessions.
 */
#include <stdio.h>
#include <string.h>
#include "netproto.h"
#include "netauth.h"

#define MAX_PEERS       4
#define HIST            64          /* frames kept for the repeating FRAMES packets */
#define HASH_SLOTS      8

typedef struct AuthPeer {
    NetConn conn;
    uint8_t used;
    uint8_t nlocal;
    uint8_t slots[4];
    uint32_t input_seq;
    uint32_t ready_race;            /* race + 1 of the last READY */
    uint32_t done_race;             /* race + 1 of the last RACE_DONE */
} AuthPeer;

typedef struct AuthSlot {
    uint8_t type;                   /* NETP_SLOT_* */
    uint8_t peer;
    uint8_t player[NETP_PLAYER_SIZE];
    uint8_t ctl;                    /* newest input */
} AuthSlot;

static struct {
    int running;
    int sock;
    char name[24];
    uint8_t session;
    uint8_t owner;                  /* peer index of the owner (0xFF none) */
    uint8_t state;                  /* 0 lobby, 1 playing */
    uint32_t crc000, crcdat;        /* the first peer's data files: the reference */
    AuthPeer peers[MAX_PEERS];
    AuthSlot slots[4];
    /* frame clock */
    uint8_t clock_on;
    uint32_t race, frame, tick_hz_x100;
    uint32_t acc_x100;              /* tick accumulator (ticks * 100 * NETP_FRAME_HZ units) */
    uint32_t next_ms, start_ms;
    uint8_t pending_events, pending_ai;
    uint8_t hist[HIST][NETP_FRAME_SIZE];
    /* hash check: per frame slot, the first reported hash and who reported */
    uint32_t hash_frame[HASH_SLOTS], hash_val[HASH_SLOTS];
    uint8_t desync_sent;
    char err[96];
} A;

const char *netauth_error(void) { return A.err; }
int netauth_running(void) { return A.running; }

static void relay_all(uint8_t mtype, const void *body, uint32_t len, uint32_t now, int except)
{
    int i;
    for (i = 0; i < MAX_PEERS; i++)
        if (A.peers[i].used && i != except)
            netconn_send(&A.peers[i].conn, mtype, body, len, now);
}

static void send_lobby(uint32_t now)
{
    uint8_t buf[2 + 4 * NETP_SLOTINFO_SIZE];
    NetBuf b;
    int s;

    nb_init(&b, buf, sizeof buf);
    nb_put8(&b, A.owner);
    nb_put8(&b, A.state);
    for (s = 0; s < 4; s++) {
        nb_put8(&b, A.slots[s].type);
        nb_put8(&b, A.slots[s].peer);
        nb_putn(&b, A.slots[s].player, NETP_PLAYER_SIZE);
        nb_put8(&b, A.slots[s].type == NETP_SLOT_HUMAN && A.peers[A.slots[s].peer].used);
    }
    relay_all(NETM_LOBBY, buf, b.n, now, -1);
}

int netauth_start(const char *name, uint16_t port)
{
    memset(&A, 0, sizeof A);
    A.sock = plat_udp_open(port);
    if (A.sock < 0) {
        snprintf(A.err, sizeof A.err, "%s", plat_net_error());
        return -1;
    }
    strncpy(A.name, name, sizeof A.name - 1);
    A.session = (uint8_t)(1 + (port & 0x7f));
    A.owner = 0xFF;
    A.running = 1;
    return 0;
}

void netauth_stop(void)
{
    if (!A.running)
        return;
    plat_udp_close(A.sock);
    A.running = 0;
}

/* ---- peers -------------------------------------------------------------------------------------- */
static int find_peer(const PlatAddr *a)
{
    int i;
    for (i = 0; i < MAX_PEERS; i++)
        if (A.peers[i].used && A.peers[i].conn.addr.ip == a->ip && A.peers[i].conn.addr.port == a->port)
            return i;
    return -1;
}

static void peer_left(int p, uint32_t now)
{
    uint8_t mask = 0, body[2];
    int s;

    for (s = 0; s < 4; s++) {
        if (A.slots[s].type == NETP_SLOT_HUMAN && A.slots[s].peer == p) {
            mask |= (uint8_t)(1 << s);
            if (A.state == 0)
                A.slots[s].type = NETP_SLOT_EMPTY;     /* lobby: the slot is free again */
        }
    }
    A.peers[p].used = 0;
    if (A.clock_on)
        A.pending_ai |= mask;                       /* racing: computer from the next frame */
    body[0] = (uint8_t)p;
    body[1] = mask;
    relay_all(NETM_PEER_LEFT, body, 2, now, -1);
    if (p == A.owner) {
        /* the owner (the host itself) is gone: end the session */
        netauth_stop();
        return;
    }
    send_lobby(now);
}

static void handle_hello(const PlatAddr *from, NetBuf *b, uint32_t now)
{
    uint8_t proto, nlocal, players[4][NETP_PLAYER_SIZE];
    uint32_t c000, cdat;
    int p, i, s, free_slots = 0;
    uint8_t out[8 + 4];
    NetBuf o;
    const char *refuse = NULL;

    proto = (uint8_t)nb_get8(b);
    nlocal = (uint8_t)nb_get8(b);
    if (nlocal < 1 || nlocal > 4)
        return;
    for (i = 0; i < nlocal; i++)
        nb_getn(b, players[i], NETP_PLAYER_SIZE);
    c000 = nb_get32(b);
    cdat = nb_get32(b);
    if (b->err)
        return;

    p = find_peer(from);
    if (p < 0) {
        for (p = 0; p < MAX_PEERS && A.peers[p].used; p++)
            ;
    } else {
        return;                     /* HELLO resent before our WELCOME arrived: ignore */
    }
    for (s = 0; s < 4; s++)
        if (A.slots[s].type == NETP_SLOT_EMPTY)
            free_slots++;
    if (proto != NETP_VERSION)
        refuse = "Different game version";
    else if (A.state != 0)
        refuse = "The game has already started";
    else if (p >= MAX_PEERS || free_slots < nlocal)
        refuse = "The game is full";
    else if (A.owner != 0xFF && (c000 != A.crc000 || cdat != A.crcdat))
        refuse = "Different game data files";
    if (p >= MAX_PEERS)
        p = -1;
    if (refuse) {
        /* answer through a temporary connection (its REL seq 0) */
        NetConn tmp;
        char reason[64];
        netconn_init(&tmp, A.sock, from, A.session, now);
        memset(reason, 0, sizeof reason);
        strncpy(reason, refuse, sizeof reason - 1);
        netconn_send(&tmp, NETM_REFUSE, reason, sizeof reason, now);
        return;
    }
    memset(&A.peers[p], 0, sizeof A.peers[p]);
    A.peers[p].used = 1;
    A.peers[p].nlocal = nlocal;
    netconn_init(&A.peers[p].conn, A.sock, from, A.session, now);
    if (A.owner == 0xFF) {
        A.owner = (uint8_t)p;
        A.crc000 = c000;
        A.crcdat = cdat;
    }
    for (i = 0, s = 0; i < nlocal; i++) {
        while (A.slots[s].type != NETP_SLOT_EMPTY)
            s++;
        A.slots[s].type = NETP_SLOT_HUMAN;
        A.slots[s].peer = (uint8_t)p;
        A.slots[s].ctl = 0;
        memcpy(A.slots[s].player, players[i], NETP_PLAYER_SIZE);
        A.peers[p].slots[i] = (uint8_t)s;
    }
    nb_init(&o, out, sizeof out);
    nb_put8(&o, A.session);
    nb_put8(&o, (uint8_t)p);
    nb_put8(&o, nlocal);
    for (i = 0; i < nlocal; i++)
        nb_put8(&o, A.peers[p].slots[i]);
    netconn_send(&A.peers[p].conn, NETM_WELCOME, out, o.n, now);
    send_lobby(now);
}

/* ---- frame clock -------------------------------------------------------------------------------- */
static void start_clock(uint32_t now)
{
    A.clock_on = 1;
    A.frame = 0;
    A.acc_x100 = 0;
    A.next_ms = now;
    A.start_ms = now;
    A.pending_events = 0;
    A.pending_ai = 0;
    A.desync_sent = 0;
    memset(A.hash_frame, 0xff, sizeof A.hash_frame);
}

static void send_frames(uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    NetBuf b;
    uint32_t first = A.frame >= NETP_FRAMES_PER_PKT ? A.frame - NETP_FRAMES_PER_PKT : 0, f;
    int i;

    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, NETP_FRAMES, A.session);
    nb_put32(&b, A.race);
    nb_put32(&b, first);
    nb_put8(&b, A.frame - first);
    for (f = first; f < A.frame; f++)
        nb_putn(&b, A.hist[f % HIST], NETP_FRAME_SIZE);
    for (i = 0; i < MAX_PEERS; i++)
        if (A.peers[i].used)
            netconn_raw(&A.peers[i].conn, pkt, b.n, now);
}

static void tick_clock(uint32_t now)
{
    int n = 0;

    while (A.clock_on && (int32_t)(now - A.next_ms) >= 0 && n < 8) {
        uint8_t *fr = A.hist[A.frame % HIST];
        uint32_t dt;
        int s;

        /* dt: whole ticks accumulated at tick_hz_x100/100 ticks per second, 70 frames/s */
        A.acc_x100 += A.tick_hz_x100;
        dt = A.acc_x100 / (100 * NETP_FRAME_HZ);
        A.acc_x100 -= dt * 100 * NETP_FRAME_HZ;
        if (dt < 1)
            dt = 1;
        if (dt > 45)
            dt = 45;
        fr[0] = (uint8_t)dt;
        for (s = 0; s < 4; s++)
            fr[1 + s] = A.slots[s].type == NETP_SLOT_HUMAN ? A.slots[s].ctl : 0;
        fr[5] = A.pending_events;
        fr[6] = A.pending_ai;
        A.pending_events = 0;
        A.pending_ai = 0;
        A.frame++;
        /* frame k is due at start + k * 1000/70 ms */
        A.next_ms = A.start_ms + (uint32_t)((uint64_t)A.frame * 1000 / NETP_FRAME_HZ);
        n++;
    }
    if (n)
        send_frames(now);
    if ((int32_t)(now - A.next_ms) > 500) {
        /* we were stalled: continue from now instead of bursting */
        A.start_ms = now - (uint32_t)((uint64_t)A.frame * 1000 / NETP_FRAME_HZ);
        A.next_ms = now;
    }
}

static void handle_hash(int p, NetBuf *b, uint32_t now)
{
    uint32_t race = nb_get32(b), frame = nb_get32(b), hash = nb_get32(b);
    int k = (int)((frame / 35) % HASH_SLOTS);

    (void)p;
    if (b->err || race != A.race || A.desync_sent)
        return;
    if (A.hash_frame[k] != frame) {
        A.hash_frame[k] = frame;
        A.hash_val[k] = hash;
    } else if (A.hash_val[k] != hash) {
        uint8_t body[8];
        NetBuf o;
        nb_init(&o, body, sizeof body);
        nb_put32(&o, race);
        nb_put32(&o, frame);
        relay_all(NETM_DESYNC, body, o.n, now, -1);
        A.desync_sent = 1;
        A.clock_on = 0;
    }
}

/* ---- reliable messages ---------------------------------------------------------------------------- */
static void handle_msg(int p, uint8_t mtype, const uint8_t *body, uint32_t len, uint32_t now)
{
    NetBuf b;
    int i;

    nb_init(&b, (void *)body, len);
    switch (mtype) {
    case NETM_LEAVE:
        peer_left(p, now);
        break;
    case NETM_MATCH:
        if (p != A.owner || len < 6)
            break;
        A.state = 1;
        A.tick_hz_x100 = (uint32_t)body[4] | ((uint32_t)body[5] << 8);
        A.race = 0;
        relay_all(mtype, body, len, now, -1);
        send_lobby(now);
        break;
    case NETM_SHOP_DONE:
    case NETM_CHAT:
        relay_all(mtype, body, len, now, -1);
        break;
    case NETM_RACE_SETUP:
        if (p != A.owner || len < 4)
            break;
        A.race = nb_get32(&b);
        A.clock_on = 0;
        for (i = 0; i < MAX_PEERS; i++)
            A.peers[i].ready_race = 0;
        relay_all(mtype, body, len, now, -1);
        break;
    case NETM_READY: {
        uint32_t race = nb_get32(&b);
        int all = 1;
        if (b.err || race != A.race)
            break;
        A.peers[p].ready_race = race + 1;
        for (i = 0; i < MAX_PEERS; i++)
            if (A.peers[i].used && A.peers[i].ready_race != race + 1)
                all = 0;
        if (all && !A.clock_on) {
            uint8_t go[4];
            NetBuf o;
            nb_init(&o, go, sizeof go);
            nb_put32(&o, race);
            relay_all(NETM_GO, go, o.n, now, -1);
            start_clock(now);
        }
        break;
    }
    case NETM_EVENT:
        if (p == A.owner && len >= 1)
            A.pending_events |= body[0];
        break;
    case NETM_RACE_DONE: {
        uint32_t race = nb_get32(&b);
        if (!b.err && race == A.race)
            A.clock_on = 0;
        break;
    }
    case NETM_NEXT:
        if (p != A.owner || len < 1)
            break;
        relay_all(mtype, body, len, now, -1);
        if (body[0] == 1) {         /* match over: back to the lobby */
            A.state = 0;
            send_lobby(now);
        }
        break;
    default:
        break;
    }
}

void netauth_poll(uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    PlatAddr from;
    int n, i;

    if (!A.running)
        return;
    while ((n = plat_udp_recv(A.sock, &from, pkt, sizeof pkt)) > 0) {
        NetBuf b;
        uint8_t session;
        int type, p;

        nb_init(&b, pkt, (uint32_t)n);
        type = nb_parse_header(&b, &session);
        if (type < 0)
            continue;
        if (type == NETP_DISCOVER) {
            uint8_t out[48];
            NetBuf o;
            int s, humans = 0;
            uint32_t nonce = nb_get32(&b);
            if (A.state != 0)
                continue;
            for (s = 0; s < 4; s++)
                if (A.slots[s].type == NETP_SLOT_HUMAN)
                    humans++;
            nb_init(&o, out, sizeof out);
            nb_header(&o, NETP_ANNOUNCE, 0);
            nb_put32(&o, nonce);
            nb_putn(&o, A.name, 24);
            nb_put8(&o, (uint32_t)humans);
            nb_put8(&o, 4);
            nb_put8(&o, A.state);
            nb_put16(&o, NETP_PORT);
            plat_udp_send(A.sock, &from, out, (int)o.n);
            continue;
        }
        p = find_peer(&from);
        if (type == NETP_REL && p < 0) {
            /* a new peer: only HELLO (seq 0) is accepted */
            uint16_t seq = (uint16_t)nb_get16(&b);
            if (seq == 0 && nb_get8(&b) == NETM_HELLO)
                handle_hello(&from, &b, now);
            p = find_peer(&from);
            if (p >= 0) {
                /* HELLO consumed: acknowledge it */
                uint8_t ack[8];
                NetBuf o;
                A.peers[p].conn.rx_expected = 1;
                nb_init(&o, ack, sizeof ack);
                nb_header(&o, NETP_ACK, A.session);
                nb_put16(&o, 1);
                netconn_raw(&A.peers[p].conn, ack, o.n, now);
            }
            continue;
        }
        if (p < 0)
            continue;
        if (type == NETP_INPUT) {
            uint32_t seq = nb_get32(&b);
            uint32_t cnt = nb_get8(&b), k;
            A.peers[p].conn.last_rx_ms = now;
            if ((int32_t)(seq - A.peers[p].input_seq) <= 0 && A.peers[p].input_seq != 0)
                continue;
            A.peers[p].input_seq = seq;
            for (k = 0; k < cnt && k < 4; k++) {
                uint8_t slot = (uint8_t)nb_get8(&b), ctl = (uint8_t)nb_get8(&b);
                if (!b.err && slot < 4 && A.slots[slot].type == NETP_SLOT_HUMAN && A.slots[slot].peer == p)
                    A.slots[slot].ctl = ctl;
            }
            continue;
        }
        if (type == NETP_HASH) {
            A.peers[p].conn.last_rx_ms = now;
            handle_hash(p, &b, now);
            continue;
        }
        {
            uint8_t mtype;
            const uint8_t *body;
            uint32_t len;
            if (netconn_receive(&A.peers[p].conn, type, &b, &mtype, &body, &len, now))
                handle_msg(p, mtype, body, len, now);
        }
        if (!A.running)
            return;
    }
    for (i = 0; i < MAX_PEERS && A.running; i++)
        if (A.peers[i].used && netconn_tick(&A.peers[i].conn, now) < 0)
            peer_left(i, now);
    if (A.running)
        tick_clock(now);
}
