/* netclient.h - the game's connection to a frame authority (in-game host or master server), LAN
 * discovery. Independent of the game state: the game reads queued messages and frames. */
#ifndef NETCLIENT_H
#define NETCLIENT_H

#include "netproto.h"

enum { NC_NONE, NC_JOINING, NC_JOINED, NC_REFUSED, NC_LOST };

typedef struct NetHostInfo {
    PlatAddr addr;
    char name[25];
    uint8_t humans, max, state;
} NetHostInfo;

typedef struct NetLobby {
    uint8_t owner, state;
    uint8_t type[4], peer[4], ready[4];
    uint8_t player[4][NETP_PLAYER_SIZE];
} NetLobby;

/* LAN discovery: start broadcasting, then poll the list of answering hosts */
int  netclient_discover_start(void);
int  netclient_discover_poll(NetHostInfo *out, int max, uint32_t now);
void netclient_discover_stop(void);

int  netclient_connect(const PlatAddr *host, int nlocal, uint8_t players[][NETP_PLAYER_SIZE],
                       uint32_t crc000, uint32_t crcdat, uint32_t now);
void netclient_close(void);                 /* sends LEAVE */
void netclient_poll(uint32_t now);
int  netclient_state(void);
const char *netclient_reason(void);
uint8_t netclient_peer_id(void);
int  netclient_local_slots(uint8_t slots[4]);   /* returns the count */
/* the latest LOBBY; returns a counter that changes with every new LOBBY */
uint32_t netclient_lobby(NetLobby *out);

/* reliable messages (other than WELCOME/REFUSE/LOBBY), in order: 1 = one dequeued */
int  netclient_recv(uint8_t *mtype, uint8_t *buf, uint32_t *len, uint32_t cap);
int  netclient_send(uint8_t mtype, const void *body, uint32_t len);
int  netclient_peek(uint8_t *mtype);         /* type of the next queued message, 0 if none */

/* frames of the current race */
void netclient_set_race(uint32_t race);
int  netclient_frame(uint32_t n, uint8_t fr[NETP_FRAME_SIZE]);   /* 1 = available */
uint32_t netclient_frames_received(void);       /* frames 0..n-1 of the current race are here */
void netclient_send_input(uint32_t seq, uint32_t done, int n, const uint8_t *slots, const uint8_t *ctl);
void netclient_send_hash(uint32_t race, uint32_t frame, uint32_t hash);

#endif
