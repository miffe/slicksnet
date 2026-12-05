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
#define HIST            512         /* frames kept for resending (peers acknowledge in INPUT) */
#define MIN_REPEAT      8
#define MAX_PER_PKT     150
#define MAX_LEAD        4           /* frames the slowest peer may be behind before the clock waits */
#define HASH_SLOTS      8

typedef struct AuthPeer {
    NetConn conn;
    uint8_t used;
    uint8_t nlocal;
    uint8_t slots[4];
    uint32_t input_seq;
    uint32_t have;                  /* frames of the current race the peer acknowledged */
    uint32_t have_ms;               /* when have last advanced */
    uint32_t done;                  /* frames the peer has simulated (pacing) */
    uint32_t sent;                  /* frames sent to the peer so far */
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
    uint32_t ticks;                 /* timer ticks handed out in frames so far */
    uint32_t next_ms, start_ms;
    uint8_t pending_events, pending_ai;
    uint8_t hist[HIST][NETP_FRAME_SIZE];
    /* hash check: per frame slot, the first reported hash and who reported */
    uint32_t hash_frame[HASH_SLOTS], hash_val[HASH_SLOTS];
    uint8_t desync_sent;
    char err[96];
} A;

const char *netauth_error(void) { return A.err; }

/* ---- master server: registration, NAT punching, relayed peers ----------------------------------
 * A relayed peer has the virtual address {0, token}: its packets come wrapped in RELAY(token) from
 * the master server and go back the same way (NetConn.relay_id). */
static PlatAddr s_master;
static uint8_t s_have_master;
static uint32_t s_register_ms;
static uint32_t s_cur_relay;        /* token of the packet being handled (0 = direct) */
#define PUNCHES 4
static struct { PlatAddr to; uint32_t until_ms, next_ms; } s_punch[PUNCHES];

static void relay_conn(NetConn *c)
{
    if (s_cur_relay) {
        c->relay_id = s_cur_relay;
        c->relay_via = s_master;
    }
}

void netauth_set_master(const PlatAddr *master)
{
    s_master = *master;
    s_have_master = master->ip != 0;
    s_register_ms = 0;
}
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
    if (proto != NETP_GAME_VERSION)
        refuse = proto < NETP_GAME_VERSION ? "Your game is too old - update it" : "The host's game is too old";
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
        relay_conn(&tmp);
        memset(reason, 0, sizeof reason);
        strncpy(reason, refuse, sizeof reason - 1);
        netconn_send(&tmp, NETM_REFUSE, reason, sizeof reason, now);
        return;
    }
    memset(&A.peers[p], 0, sizeof A.peers[p]);
    A.peers[p].used = 1;
    A.peers[p].nlocal = nlocal;
    netconn_init(&A.peers[p].conn, A.sock, from, A.session, now);
    relay_conn(&A.peers[p].conn);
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
    A.ticks = 0;
    A.next_ms = now;
    A.start_ms = now;
    A.pending_events = 0;
    A.pending_ai = 0;
    A.desync_sent = 0;
    memset(A.hash_frame, 0xff, sizeof A.hash_frame);
}

/* per peer: the frames not sent to it yet plus the last MIN_REPEAT (loss), or from its acknowledgement
 * when that hasn't advanced for 200 ms (a stall, e.g. track loading on a slow machine) */
static void send_frames(uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    uint32_t oldest = A.frame > HIST ? A.frame - HIST : 0;
    int i;

    for (i = 0; i < MAX_PEERS; i++) {
        AuthPeer *q = &A.peers[i];
        NetBuf b;
        uint32_t first, n, f;

        if (!q->used)
            continue;
        first = q->sent;
        if (q->have < q->sent && now - q->have_ms > 200) {
            first = q->have;
            q->have_ms = now;
        }
        if (A.frame - first < MIN_REPEAT)
            first = A.frame >= MIN_REPEAT ? A.frame - MIN_REPEAT : 0;
        if (first < oldest)
            first = oldest;
        n = A.frame - first;
        if (n > MAX_PER_PKT)
            n = MAX_PER_PKT;
        if (n == 0)
            continue;
        nb_init(&b, pkt, sizeof pkt);
        nb_header(&b, NETP_FRAMES, A.session);
        nb_put32(&b, A.race);
        nb_put32(&b, first);
        nb_put8(&b, n);
        for (f = first; f < first + n; f++)
            nb_putn(&b, A.hist[f % HIST], NETP_FRAME_SIZE);
        netconn_raw(&q->conn, pkt, b.n, now);
        if (first + n > q->sent)
            q->sent = first + n;
    }
}

static void tick_clock(uint32_t now)
{
    uint8_t *fr;
    uint32_t ticks_due;
    int32_t dt;
    int s, i;

    if (!A.clock_on || (int32_t)(now - A.next_ms) < 0)
        return;
    for (i = 0; i < MAX_PEERS; i++)
        if (A.peers[i].used && A.peers[i].input_seq != 0 && A.frame - A.peers[i].done > MAX_LEAD)
            return;                 /* a slow machine is behind: wait for it */
    ticks_due = (uint32_t)((uint64_t)(now - A.start_ms) * A.tick_hz_x100 / 100000u);
    dt = (int32_t)(ticks_due - A.ticks);
    if (dt < 1)
        return;
    if (dt > 45) {
        A.ticks += (uint32_t)(dt - 45);     /* drop the rest: the race runs slower */
        dt = 45;
    }
    A.ticks += (uint32_t)dt;
    fr = A.hist[A.frame % HIST];
    fr[0] = (uint8_t)dt;
    for (s = 0; s < 4; s++)
        fr[1 + s] = A.slots[s].type == NETP_SLOT_HUMAN ? A.slots[s].ctl : 0;
    fr[5] = A.pending_events;
    fr[6] = A.pending_ai;
    A.pending_events = 0;
    A.pending_ai = 0;
    A.frame++;
    A.next_ms += 1000 / NETP_FRAME_HZ + ((A.frame % 7) < 2 ? 1 : 0);   /* 14.29 ms average */
    if ((int32_t)(now - A.next_ms) > 100)
        A.next_ms = now;            /* stalled (pacing): restart the schedule instead of bursting */
    send_frames(now);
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
        for (i = 0; i < MAX_PEERS; i++) {
            A.peers[i].ready_race = 0;
            A.peers[i].have = A.peers[i].done = A.peers[i].sent = 0;
            A.peers[i].input_seq = 0;
        }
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

static void handle_packet(const PlatAddr *from_in, uint8_t *pkt, int n, uint32_t now)
{
    PlatAddr from = *from_in;
    NetBuf b;
    uint8_t session;
    int type, p;

    nb_init(&b, pkt, (uint32_t)n);
    type = nb_parse_header(&b, &session);
    if (type < 0)
        return;
    if (s_have_master && from.ip == s_master.ip && from.port == s_master.port) {
        if (type == NETP_INTRODUCE) {
            /* a client wants to join: punch a hole towards its public address */
            int k;
            uint8_t ip[4];
            nb_getn(&b, ip, 4);
            for (k = 0; k < PUNCHES && (int32_t)(now - s_punch[k].until_ms) < 0; k++)
                ;
            if (k < PUNCHES && !b.err) {
                s_punch[k].to.ip = ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | ip[3];
                s_punch[k].to.port = (uint16_t)nb_get16(&b);
                s_punch[k].until_ms = now + 3000;
                s_punch[k].next_ms = now;
            }
        } else if (type == NETP_RELAY && n > NETP_RELAY_HDR) {
            /* a relayed client: process the inner packet as coming from {0, token} */
            uint32_t token = nb_get32(&b);
            PlatAddr v;
            v.ip = 0;
            v.port = (uint16_t)token;
            s_cur_relay = token;
            handle_packet(&v, pkt + NETP_RELAY_HDR, n - NETP_RELAY_HDR, now);
            s_cur_relay = 0;
        }
        return;
    }
    if (type == NETP_PUNCH)
        return;
    if (type == NETP_DISCOVER) {
        uint8_t out[48];
        NetBuf o;
        int s, humans = 0;
        uint32_t nonce = nb_get32(&b);
        if (A.state != 0)
            return;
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
        return;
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
        return;
    }
    if (p < 0)
        return;
    if (type == NETP_INPUT) {
        uint32_t seq = nb_get32(&b), race = nb_get32(&b), have = nb_get32(&b), done = nb_get32(&b);
        uint32_t cnt = nb_get8(&b), k;
        A.peers[p].conn.last_rx_ms = now;
        if ((int32_t)(seq - A.peers[p].input_seq) <= 0 && A.peers[p].input_seq != 0)
            return;
        A.peers[p].input_seq = seq;
        if (!b.err && race == A.race && have > A.peers[p].have && have <= A.frame) {
            A.peers[p].have = have;
            A.peers[p].have_ms = now;
        }
        if (!b.err && race == A.race && done > A.peers[p].done)
            A.peers[p].done = done < A.frame ? done : A.frame;
        for (k = 0; k < cnt && k < 4; k++) {
            uint8_t slot = (uint8_t)nb_get8(&b), ctl = (uint8_t)nb_get8(&b);
            if (!b.err && slot < 4 && A.slots[slot].type == NETP_SLOT_HUMAN && A.slots[slot].peer == p)
                A.slots[slot].ctl = ctl;
        }
        return;
    }
    if (type == NETP_HASH) {
        A.peers[p].conn.last_rx_ms = now;
        handle_hash(p, &b, now);
        return;
    }
    {
        uint8_t mtype;
        const uint8_t *body;
        uint32_t len;
        if (netconn_receive(&A.peers[p].conn, type, &b, &mtype, &body, &len, now))
            handle_msg(p, mtype, body, len, now);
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
        handle_packet(&from, pkt, n, now);
        if (!A.running)
            return;
    }
    if (s_have_master) {
        /* listed on the master server: REGISTER every 5 s; punch towards introduced clients */
        if (s_register_ms == 0 || now - s_register_ms >= 5000) {
            uint8_t out[40];
            NetBuf o;
            int sl, humans = 0;
            for (sl = 0; sl < 4; sl++)
                if (A.slots[sl].type == NETP_SLOT_HUMAN)
                    humans++;
            nb_init(&o, out, sizeof out);
            nb_header(&o, NETP_REGISTER, 0);
            nb_putn(&o, A.name, 24);
            nb_put8(&o, (uint32_t)humans);
            nb_put8(&o, A.state);
            plat_udp_send(A.sock, &s_master, out, (int)o.n);
            s_register_ms = now ? now : 1;
        }
        for (i = 0; i < PUNCHES; i++) {
            if ((int32_t)(now - s_punch[i].until_ms) < 0 && (int32_t)(now - s_punch[i].next_ms) >= 0) {
                uint8_t out[8];
                NetBuf o;
                nb_init(&o, out, sizeof out);
                nb_header(&o, NETP_PUNCH, 0);
                nb_put32(&o, now);
                plat_udp_send(A.sock, &s_punch[i].to, out, (int)o.n);
                s_punch[i].next_ms = now + 300;
            }
        }
    }
    for (i = 0; i < MAX_PEERS && A.running; i++)
        if (A.peers[i].used && netconn_tick(&A.peers[i].conn, now) < 0)
            peer_left(i, now);
    if (A.running) {
        uint32_t before = A.frame;
        tick_clock(now);
        if (A.clock_on && A.frame == before) {
            /* no new frame: still resend to peers whose acknowledgement is stuck */
            for (i = 0; i < MAX_PEERS; i++)
                if (A.peers[i].used && A.peers[i].have < A.peers[i].sent && now - A.peers[i].have_ms > 200)
                    break;
            if (i < MAX_PEERS)
                send_frames(now);
        }
    }
}
