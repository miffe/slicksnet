/*
 * nettest.c - protocol test without the game: an in-game authority (netauth) and two clients
 * (two netclient instances can't coexist, so client B is a raw NetConn) on 127.0.0.1.
 * Checks HELLO/WELCOME/LOBBY, MATCH relay, RACE_SETUP, READY -> GO, frames with inputs, EVENT.
 *   nettest [PORT]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "netproto.h"
#include "netauth.h"
#include "netclient.h"

static uint32_t now_ms(void)
{
    return (uint32_t)((uint64_t)clock() * 1000 / CLOCKS_PER_SEC);
}

static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)

/* client B: a bare connection */
static NetConn B;
static int bsock;

static int b_recv(uint8_t *mtype, uint8_t *buf, uint32_t *len, uint32_t now)
{
    uint8_t pkt[NETP_MAX];
    PlatAddr from;
    int n;

    while ((n = plat_udp_recv(bsock, &from, pkt, sizeof pkt)) > 0) {
        NetBuf b;
        uint8_t s, mt;
        const uint8_t *body;
        uint32_t l;
        int type;
        nb_init(&b, pkt, (uint32_t)n);
        type = nb_parse_header(&b, &s);
        if (type == NETP_FRAMES)
            continue;
        if (netconn_receive(&B, type, &b, &mt, &body, &l, now)) {
            *mtype = mt;
            memcpy(buf, body, l);
            *len = l;
            return 1;
        }
    }
    netconn_tick(&B, now);
    return 0;
}

static void pump(uint32_t ms)
{
    uint32_t end = now_ms() + ms;
    while ((int32_t)(now_ms() - end) < 0) {
        netauth_poll(now_ms());
        netclient_poll(now_ms());
    }
}

int main(int argc, char **argv)
{
    uint16_t port = (uint16_t)(argc > 1 ? atoi(argv[1]) : 27660);
    PlatAddr host = { 0x7F000001u, port };
    uint8_t players[1][NETP_PLAYER_SIZE];
    uint8_t mtype, buf[1024], slots[4];
    uint32_t len, t;
    NetLobby lob;
    int got;

    if (netauth_start("TEST HOST", port) != 0) {
        printf("authority: %s\n", netauth_error());
        return 1;
    }
    memset(players, 0, sizeof players);
    strcpy((char *)players[0], "ALICE");
    netclient_connect(&host, 1, players, 111, 222, now_ms());
    pump(300);
    CHECK(netclient_state() == NC_JOINED, "client A joined");
    CHECK(netclient_local_slots(slots) == 1 && slots[0] == 0, "client A got slot 0");

    /* client B */
    bsock = plat_udp_open(0);
    netconn_init(&B, bsock, &host, 0, now_ms());
    {
        uint8_t hello[2 + NETP_PLAYER_SIZE + 8];
        NetBuf b;
        nb_init(&b, hello, sizeof hello);
        nb_put8(&b, NETP_VERSION);
        nb_put8(&b, 1);
        memset(players[0], 0, NETP_PLAYER_SIZE);
        strcpy((char *)players[0], "BOB");
        nb_putn(&b, players[0], NETP_PLAYER_SIZE);
        nb_put32(&b, 111);
        nb_put32(&b, 222);
        netconn_send(&B, NETM_HELLO, hello, b.n, now_ms());
    }
    got = 0;
    for (t = now_ms(); now_ms() - t < 500;) {
        netauth_poll(now_ms());
        netclient_poll(now_ms());
        if (b_recv(&mtype, buf, &len, now_ms()) && mtype == NETM_WELCOME) {
            got = 1;
            B.session = buf[0];
            CHECK(buf[3] == 1, "client B got slot 1");
        }
    }
    CHECK(got, "client B welcomed");
    pump(200);
    netclient_lobby(&lob);
    CHECK(lob.type[0] == NETP_SLOT_HUMAN && lob.type[1] == NETP_SLOT_HUMAN &&
          strcmp((char *)lob.player[1], "BOB") == 0, "lobby lists ALICE and BOB");

    /* owner (A) sends MATCH and RACE_SETUP; B must receive them */
    {
        uint8_t match[6] = { 1, 2, 3, 4, 0x8e, 0x23 };      /* seed, tick_hz_x100 = 9102 */
        uint8_t setup[8] = { 0, 0, 0, 0, 2, 0, 0xAA, 0xBB }; /* race 0, len 2 */
        int gm = 0, gs = 0;
        netclient_send(NETM_MATCH, match, sizeof match);
        netclient_send(NETM_RACE_SETUP, setup, sizeof setup);
        for (t = now_ms(); now_ms() - t < 500;) {
            netauth_poll(now_ms());
            netclient_poll(now_ms());
            if (b_recv(&mtype, buf, &len, now_ms())) {
                if (mtype == NETM_MATCH) gm = 1;
                if (mtype == NETM_RACE_SETUP) gs = 1;
            }
        }
        CHECK(gm && gs, "MATCH and RACE_SETUP relayed to B");
    }

    /* READY from both -> GO -> frames */
    netclient_set_race(0);
    {
        uint8_t r[4] = { 0, 0, 0, 0 };
        int go = 0;
        uint32_t f0;
        uint8_t fr[NETP_FRAME_SIZE], s0 = 0, c0 = 0x05;
        netclient_send(NETM_READY, r, 4);
        netconn_send(&B, NETM_READY, r, 4, now_ms());
        for (t = now_ms(); now_ms() - t < 300;) {
            netauth_poll(now_ms());
            netclient_poll(now_ms());
            if (b_recv(&mtype, buf, &len, now_ms()) && mtype == NETM_GO)
                go = 1;
        }
        CHECK(go, "GO after both READY");
        while (netclient_recv(&mtype, buf, &len, sizeof buf))
            if (mtype == NETM_GO)
                go = 2;
        CHECK(go == 2, "client A got GO");
        f0 = netclient_frames_received();
        {
            /* a client: inputs with its progress (done = frames received) every few ms */
            uint32_t end = now_ms() + 1000, seq = 1;
            while ((int32_t)(now_ms() - end) < 0) {
                netclient_send_input(seq++, netclient_frames_received(), 1, &s0, &c0);
                pump(3);
            }
        }
        printf("      frames in 1 s: %u\n", (unsigned)(netclient_frames_received() - f0));
        CHECK(netclient_frames_received() - f0 >= 60 && netclient_frames_received() - f0 <= 80,
              "about 70 frames per second");
        {
            uint32_t n = netclient_frames_received(), k, ticks = 0, withctl = 0;
            for (k = 0; k < n; k++) {
                netclient_frame(k, fr);
                ticks += fr[0];
                if (fr[1] == c0)
                    withctl++;
            }
            printf("      %u frames, %u ticks (%.1f ticks/s), %u with A's input\n", (unsigned)n,
                   (unsigned)ticks, ticks * 70.0 / n, (unsigned)withctl);
            CHECK(ticks * 70 / n >= 89 && ticks * 70 / n <= 92, "dt sequence ~91 ticks/s");
            CHECK(withctl > n / 2, "input reflected in frames");
        }
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    netclient_close();
    netauth_stop();
    return fails != 0;
}
