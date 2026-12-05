/* netauth.h - frame authority of an in-game hosted session (see notes/protocol.md). Runs inside the
 * hosting game, driven by net_poll(); the host's own game connects to it like every other peer
 * (UDP over 127.0.0.1). Independent of the game state. */
#ifndef NETAUTH_H
#define NETAUTH_H

#include <stdint.h>
#include "plat_net.h"

int  netauth_start(const char *name, uint16_t port);  /* 0 = ok */
void netauth_stop(void);
int  netauth_running(void);
void netauth_set_master(const PlatAddr *master);   /* list the game there (REGISTER), accept INTRODUCE/RELAY */
void netauth_poll(uint32_t now_ms);
const char *netauth_error(void);

#endif
