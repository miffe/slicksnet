/*
 * plat_net.h - minimal non-blocking UDP for the network game (sdlnet).
 *
 * Backends: BSD sockets (Linux), Winsock 2 (Windows), Watt-32 BSD sockets over a DOS packet driver
 * (DJGPP; needs a packet driver such as NE2000.COM and WATTCP.CFG), and for the web a WebRTC data
 * channel to the master server (Phase 5; until then plat_net_init fails there).
 * Addresses are IPv4 in host byte order. Independent of the game headers: usable from small tools.
 */
#ifndef PLAT_NET_H
#define PLAT_NET_H

#include <stdint.h>

typedef struct PlatAddr {
    uint32_t ip;                /* host byte order; 0xFFFFFFFF = broadcast */
    uint16_t port;
} PlatAddr;

#define PLAT_NET_MAX_PACKET 1400    /* stay below typical MTUs */

/* Start the network stack (Watt-32: packet driver + DHCP; Winsock: WSAStartup). 0 = ok, otherwise
 * a negative error and plat_net_error() describes it. Safe to call again. */
int  plat_net_init(void);
const char *plat_net_error(void);
/* the machine's own IPv4 address (0 if unknown) */
uint32_t plat_net_local_ip(void);

/* UDP socket bound to port (0 = any), non-blocking, broadcast allowed. Returns a handle >= 0. */
int  plat_udp_open(uint16_t port);
void plat_udp_close(int sock);
/* send one datagram; returns 0 or a negative error */
int  plat_udp_send(int sock, const PlatAddr *to, const void *data, int len);
/* receive one datagram if available: returns its length, 0 if none, negative on error */
int  plat_udp_recv(int sock, PlatAddr *from, void *buf, int cap);

/* resolve "host" or "a.b.c.d" (blocking); 0 = ok */
int  plat_net_resolve(const char *host, uint32_t *ip);
/* "a.b.c.d:port" in a static buffer */
const char *plat_addr_str(const PlatAddr *a);

#endif
