/*
 * udptest.c - test tool for plat_net (all native targets, also DOS with Watt-32).
 *   udptest listen PORT            print every datagram and echo it back
 *   udptest send HOST PORT TEXT    send TEXT, wait up to 3 s for the echo
 *   udptest bcast PORT TEXT        broadcast TEXT to 255.255.255.255:PORT, print replies for 3 s
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "plat_net.h"

static int wait_replies(int s, double secs)
{
    char buf[PLAT_NET_MAX_PACKET + 1];
    PlatAddr from;
    clock_t end = clock() + (clock_t)(secs * CLOCKS_PER_SEC);
    int got = 0;

    while (clock() < end) {
        int n = plat_udp_recv(s, &from, buf, PLAT_NET_MAX_PACKET);
        if (n > 0) {
            buf[n] = 0;
            printf("reply from %s: %s\n", plat_addr_str(&from), buf);
            got++;
        }
    }
    return got;
}

int main(int argc, char **argv)
{
    int s;
    PlatAddr to;

    if (argc < 3) {
        printf("usage: udptest listen PORT | send HOST PORT TEXT | bcast PORT TEXT\n");
        return 2;
    }
    if (plat_net_init() != 0) {
        printf("net init failed: %s\n", plat_net_error());
        return 1;
    }
    printf("local ip %s\n", plat_addr_str(&(PlatAddr){ plat_net_local_ip(), 0 }));
    if (strcmp(argv[1], "listen") == 0) {
        char buf[PLAT_NET_MAX_PACKET + 1];
        PlatAddr from;

        s = plat_udp_open((uint16_t)atoi(argv[2]));
        if (s < 0) {
            printf("%s\n", plat_net_error());
            return 1;
        }
        printf("listening on %s\n", argv[2]);
        fflush(stdout);
        for (;;) {
            int n = plat_udp_recv(s, &from, buf, PLAT_NET_MAX_PACKET);
            if (n > 0) {
                buf[n] = 0;
                printf("from %s: %s\n", plat_addr_str(&from), buf);
                fflush(stdout);
                plat_udp_send(s, &from, buf, n);
            }
        }
    }
    s = plat_udp_open(0);
    if (s < 0) {
        printf("%s\n", plat_net_error());
        return 1;
    }
    if (strcmp(argv[1], "send") == 0 && argc >= 5) {
        if (plat_net_resolve(argv[2], &to.ip) != 0) {
            printf("%s\n", plat_net_error());
            return 1;
        }
        to.port = (uint16_t)atoi(argv[3]);
        plat_udp_send(s, &to, argv[4], (int)strlen(argv[4]));
        printf("sent to %s\n", plat_addr_str(&to));
        return wait_replies(s, 3.0) ? 0 : 1;
    }
    if (strcmp(argv[1], "bcast") == 0 && argc >= 4) {
        to.ip = 0xFFFFFFFFu;
        to.port = (uint16_t)atoi(argv[2]);
        plat_udp_send(s, &to, argv[3], (int)strlen(argv[3]));
        printf("broadcast to %s\n", plat_addr_str(&to));
        return wait_replies(s, 3.0) ? 0 : 1;
    }
    printf("bad arguments\n");
    return 2;
}
