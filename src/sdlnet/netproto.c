/*
 * netproto.c - wire format helpers and the reliable channel (see netproto.h, notes/protocol.md).
 */
#include <stdio.h>
#include <string.h>
#include "netproto.h"

/* ---- buffers ----------------------------------------------------------------------------------- */
void nb_init(NetBuf *b, void *p, uint32_t cap)
{
    b->p = (uint8_t *)p;
    b->n = 0;
    b->cap = cap;
    b->err = 0;
}

void nb_put8(NetBuf *b, uint32_t v)
{
    if (b->n + 1 > b->cap) {
        b->err = 1;
        return;
    }
    b->p[b->n++] = (uint8_t)v;
}
void nb_put16(NetBuf *b, uint32_t v) { nb_put8(b, v); nb_put8(b, v >> 8); }
void nb_put32(NetBuf *b, uint32_t v) { nb_put16(b, v); nb_put16(b, v >> 16); }
void nb_putn(NetBuf *b, const void *src, uint32_t n)
{
    if (b->n + n > b->cap) {
        b->err = 1;
        return;
    }
    memcpy(b->p + b->n, src, n);
    b->n += n;
}

uint32_t nb_get8(NetBuf *b)
{
    if (b->n + 1 > b->cap) {
        b->err = 1;
        return 0;
    }
    return b->p[b->n++];
}
uint32_t nb_get16(NetBuf *b) { uint32_t lo = nb_get8(b); return lo | (nb_get8(b) << 8); }
uint32_t nb_get32(NetBuf *b) { uint32_t lo = nb_get16(b); return lo | (nb_get16(b) << 16); }
void nb_getn(NetBuf *b, void *dst, uint32_t n)
{
    if (b->n + n > b->cap) {
        b->err = 1;
        memset(dst, 0, n);
        return;
    }
    memcpy(dst, b->p + b->n, n);
    b->n += n;
}

void nb_header(NetBuf *b, uint8_t type, uint8_t session)
{
    nb_put8(b, NETP_MAGIC);
    nb_put8(b, NETP_VERSION);
    nb_put8(b, type);
    nb_put8(b, session);
}

int nb_parse_header(NetBuf *b, uint8_t *session)
{
    uint32_t magic, ver, type;

    magic = nb_get8(b);
    ver = nb_get8(b);
    type = nb_get8(b);
    *session = (uint8_t)nb_get8(b);
    if (b->err || magic != NETP_MAGIC || ver != NETP_VERSION)
        return -1;
    return (int)type;
}

/* ---- CRC32 (IEEE, the same as Go's hash/crc32.ChecksumIEEE) --------------------------------------- */
uint32_t net_crc32(uint32_t crc, const void *p, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    int k;

    crc = ~crc;
    while (n--) {
        crc ^= *b++;
        for (k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

uint32_t net_file_crc32(const char *name)
{
    FILE *fp = fopen(name, "rb");
    uint8_t buf[4096];
    uint32_t crc = 0;
    size_t n;

    if (!fp)
        return 0;
    while ((n = fread(buf, 1, sizeof buf, fp)) > 0)
        crc = net_crc32(crc, buf, (uint32_t)n);
    fclose(fp);
    return crc;
}

/* A track (.SS) file without its TOP 10 part: the game rewrites bytes 0x08..0x16a (11 TOP 10
 * records, race count, checksum) after races, so two copies of the same track differ there. Those
 * bytes count as zeros. */
uint32_t net_track_crc32(const char *name)
{
    FILE *fp = fopen(name, "rb");
    uint8_t buf[4096];
    uint32_t crc = 0, pos = 0, i;
    size_t n;

    if (!fp)
        return 0;
    while ((n = fread(buf, 1, sizeof buf, fp)) > 0) {
        for (i = 0; i < n; i++)
            if (pos + i >= NETP_TRACK_TOP10_START && pos + i < NETP_TRACK_TOP10_END)
                buf[i] = 0;
        crc = net_crc32(crc, buf, (uint32_t)n);
        pos += (uint32_t)n;
    }
    fclose(fp);
    return crc;
}

/* ---- reliable channel ------------------------------------------------------------------------- */
void netconn_init(NetConn *c, int sock, const PlatAddr *addr, uint8_t session, uint32_t now)
{
    memset(c, 0, sizeof *c);
    c->sock = sock;
    c->addr = *addr;
    c->session = session;
    c->active = 1;
    c->last_rx_ms = now;
    c->last_tx_ms = now;
    c->last_resend_ms = now;
}

int netconn_raw(NetConn *c, const void *pkt, uint32_t len, uint32_t now)
{
    c->last_tx_ms = now;
    if (c->relay_id) {
        /* through the master server: RELAY(id, packet) */
        uint8_t out[NETP_MAX + NETP_RELAY_HDR];
        NetBuf b;
        nb_init(&b, out, sizeof out);
        nb_header(&b, NETP_RELAY, 0);
        nb_put32(&b, c->relay_id);
        nb_putn(&b, pkt, len);
        if (b.err || b.n > NETP_MAX)
            return -1;
        return plat_udp_send(c->sock, &c->relay_via, out, (int)b.n);
    }
    return plat_udp_send(c->sock, &c->addr, pkt, (int)len);
}

static void send_rel(NetConn *c, uint16_t seq, uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    NetBuf b;
    uint16_t len = c->qlen[seq % NETC_QUEUE];

    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, NETP_REL, c->session);
    nb_put16(&b, seq);
    nb_putn(&b, c->q[seq % NETC_QUEUE], len);
    if (!b.err)
        netconn_raw(c, pkt, b.n, now);
}

int netconn_send(NetConn *c, uint8_t mtype, const void *body, uint32_t len, uint32_t now)
{
    uint16_t seq = c->tx_seq;
    uint8_t *q;

    if ((uint16_t)(c->tx_seq - c->tx_base) >= NETC_QUEUE || len + 1 > NETC_MSG_MAX)
        return -1;
    q = c->q[seq % NETC_QUEUE];
    q[0] = mtype;
    if (len)
        memcpy(q + 1, body, len);
    c->qlen[seq % NETC_QUEUE] = (uint16_t)(len + 1);
    c->tx_seq++;
    send_rel(c, seq, now);
    return 0;
}

int netconn_tick(NetConn *c, uint32_t now)
{
    if (!c->active)
        return 0;
    if (now - c->last_rx_ms > NETP_TIMEOUT_MS)
        return -1;
    if (c->tx_base != c->tx_seq && now - c->last_resend_ms >= NETP_RESEND_MS) {
        uint16_t s;
        for (s = c->tx_base; s != c->tx_seq; s++)
            send_rel(c, s, now);
        c->last_resend_ms = now;
    }
    if (now - c->last_tx_ms >= NETP_PING_MS) {
        uint8_t pkt[8];
        NetBuf b;
        nb_init(&b, pkt, sizeof pkt);
        nb_header(&b, NETP_PING, c->session);
        nb_put32(&b, now);
        netconn_raw(c, pkt, b.n, now);
    }
    return 0;
}

static void send_ack(NetConn *c, uint32_t now)
{
    uint8_t pkt[8];
    NetBuf b;

    nb_init(&b, pkt, sizeof pkt);
    nb_header(&b, NETP_ACK, c->session);
    nb_put16(&b, c->rx_expected);
    netconn_raw(c, pkt, b.n, now);
}

int netconn_receive(NetConn *c, int type, NetBuf *b, uint8_t *mtype, const uint8_t **body,
                    uint32_t *len, uint32_t now)
{
    c->last_rx_ms = now;
    switch (type) {
    case NETP_REL: {
        uint16_t seq = (uint16_t)nb_get16(b);
        if (b->err || b->n >= b->cap)
            return 0;
        if (seq != c->rx_expected) {
            send_ack(c, now);           /* duplicate or out of order: the sender resends */
            return 0;
        }
        c->rx_expected++;
        send_ack(c, now);
        *mtype = b->p[b->n];
        *body = b->p + b->n + 1;
        *len = b->cap - b->n - 1;
        return 1;
    }
    case NETP_ACK: {
        uint16_t next = (uint16_t)nb_get16(b);
        /* cumulative: everything before next is acked (ignore stale/bogus acks) */
        if (!b->err && (uint16_t)(next - c->tx_base) <= (uint16_t)(c->tx_seq - c->tx_base))
            c->tx_base = next;
        return 0;
    }
    case NETP_PING: {
        uint8_t pkt[8];
        NetBuf o;
        uint32_t t = nb_get32(b);
        nb_init(&o, pkt, sizeof pkt);
        nb_header(&o, NETP_PONG, c->session);
        nb_put32(&o, t);
        netconn_raw(c, pkt, o.n, now);
        return 0;
    }
    default:
        return 0;
    }
}
