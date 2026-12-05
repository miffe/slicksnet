/*
 * netproto.h - wire format of the network game (see notes/protocol.md): packet header, little-endian
 * buffers, the reliable ordered channel, CRC32. Independent of the game state.
 */
#ifndef NETPROTO_H
#define NETPROTO_H

#include "plat_net.h"

#define NETP_MAGIC          0x53
#define NETP_VERSION        1       /* packet header: unchanged, so old games still get a refusal */
#define NETP_GAME_VERSION   2       /* HELLO: game version; 2 = track CRCs without the TOP 10 part.
                                     * Raise it whenever older games can't play with this one. */
#define NETP_PORT           27651
#define NETP_HDR            4
#define NETP_MAX            PLAT_NET_MAX_PACKET
#define NETP_RELAY_HDR      (NETP_HDR + 4)      /* RELAY header + u32 id around a packet */
#define NETP_MAX_INNER      (NETP_MAX - NETP_RELAY_HDR)

/* unreliable types */
#define NETP_DISCOVER       0x01
#define NETP_ANNOUNCE       0x02
#define NETP_PING           0x03
#define NETP_PONG           0x04
#define NETP_INPUT          0x10
#define NETP_FRAMES         0x11
#define NETP_HASH           0x12
#define NETP_REL            0x20
#define NETP_ACK            0x21
#define NETP_PUNCH          0x30
/* master server */
#define NETP_LIST           0x40
#define NETP_LISTED         0x41
#define NETP_REGISTER       0x42
#define NETP_CREATE         0x43
#define NETP_CREATED        0x44
#define NETP_CONNECT        0x45
#define NETP_INTRODUCE      0x46
#define NETP_RELAY          0x47

/* reliable message types (inside REL) */
#define NETM_HELLO          0x01
#define NETM_WELCOME        0x02
#define NETM_REFUSE         0x03
#define NETM_LOBBY          0x04
#define NETM_LEAVE          0x05
#define NETM_PEER_LEFT      0x06
#define NETM_MATCH          0x10
#define NETM_SHOP_DONE      0x11
#define NETM_RACE_SETUP     0x12
#define NETM_READY          0x13
#define NETM_GO             0x14
#define NETM_EVENT          0x15
#define NETM_RACE_DONE      0x16
#define NETM_NEXT           0x17
#define NETM_DESYNC         0x18
#define NETM_CHAT           0x19

#define NETP_FRAME_SIZE     7       /* dt, ctl[4], events, ai_mask */
#define NETP_FRAMES_PER_PKT 8
#define NETP_PLAYER_SIZE    30      /* name[21], level, flags, colors[6], car */
#define NETP_SLOTINFO_SIZE  33      /* type, peer, PLAYER, ready */
#define NETP_SLOTDEF_SIZE   31      /* type, PLAYER */
#define NETP_FRAME_HZ       70
#define NETP_TIMEOUT_MS     15000   /* long: a slow machine doesn't poll while loading a track */
#define NETP_PING_MS        1000
#define NETP_RESEND_MS      200

#define NETP_SLOT_EMPTY     0
#define NETP_SLOT_COMPUTER  1
#define NETP_SLOT_HUMAN     0xFF

/* ---- little-endian buffers ---------------------------------------------------------------------- */
typedef struct NetBuf {
    uint8_t *p;
    uint32_t n, cap;
    uint8_t err;            /* overflow / truncated input */
} NetBuf;

void     nb_init(NetBuf *b, void *p, uint32_t cap);     /* for writing (n = 0) or reading */
void     nb_put8(NetBuf *b, uint32_t v);
void     nb_put16(NetBuf *b, uint32_t v);
void     nb_put32(NetBuf *b, uint32_t v);
void     nb_putn(NetBuf *b, const void *src, uint32_t n);
uint32_t nb_get8(NetBuf *b);
uint32_t nb_get16(NetBuf *b);
uint32_t nb_get32(NetBuf *b);
void     nb_getn(NetBuf *b, void *dst, uint32_t n);
void     nb_header(NetBuf *b, uint8_t type, uint8_t session);
/* checks magic/version; returns the type, -1 if not a valid packet */
int      nb_parse_header(NetBuf *b, uint8_t *session);

uint32_t net_crc32(uint32_t crc, const void *p, uint32_t n);    /* start with 0 */
uint32_t net_file_crc32(const char *name);                        /* 0 if missing */
#define NETP_TRACK_TOP10_START 0x08      /* .SS: TOP 10 records, race count, checksum ... */
#define NETP_TRACK_TOP10_END   0x16b     /* ... up to here (excl.): ignored by net_track_crc32 */
uint32_t net_track_crc32(const char *name);

/* ---- reliable ordered channel ------------------------------------------------------------------- */
#define NETC_QUEUE   64
#define NETC_MSG_MAX 900

typedef struct NetConn {
    int sock;
    PlatAddr addr;
    uint8_t session;
    uint8_t active;
    uint32_t relay_id;                  /* != 0: every packet goes RELAY(relay_id, packet) via relay_via */
    PlatAddr relay_via;                 /* the master server */
    uint16_t tx_seq;                    /* seq of the next new message */
    uint16_t tx_base;                   /* oldest unacked seq */
    uint16_t rx_expected;
    uint32_t last_rx_ms, last_tx_ms, last_resend_ms;
    uint16_t qlen[NETC_QUEUE];          /* unacked messages, index seq % NETC_QUEUE */
    uint8_t q[NETC_QUEUE][NETC_MSG_MAX];
} NetConn;

void netconn_init(NetConn *c, int sock, const PlatAddr *addr, uint8_t session, uint32_t now);
/* queue a reliable message (mtype + body); 0 = ok, -1 = queue full / too big */
int  netconn_send(NetConn *c, uint8_t mtype, const void *body, uint32_t len, uint32_t now);
/* resend unacked messages, send PINGs; returns 0, or -1 if the peer timed out */
int  netconn_tick(NetConn *c, uint32_t now);
/* feed a received REL/ACK/PING/PONG packet (header already parsed, b at the body). For a REL that is
 * delivered in order, returns 1 and sets mtype, body and len (pointing into the packet); else 0. */
int  netconn_receive(NetConn *c, int type, NetBuf *b, uint8_t *mtype, const uint8_t **body,
                     uint32_t *len, uint32_t now);
/* send an unreliable packet (complete, header included) */
int  netconn_raw(NetConn *c, const void *pkt, uint32_t len, uint32_t now);

#endif
