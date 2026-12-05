/*
 * plat_net.c - minimal non-blocking UDP (see plat_net.h).
 *
 * One implementation on the BSD socket API: Linux sockets, Winsock 2 (Windows) and Watt-32 (DOS)
 * differ only in initialisation, closing and how non-blocking mode is set. The web build gets its
 * WebRTC backend in a later phase; until then plat_net_init() reports "not available".
 */
#include <stdio.h>
#include <string.h>
#include "plat_net.h"

static char s_err[128];

const char *plat_net_error(void)
{
    return s_err;
}

const char *plat_addr_str(const PlatAddr *a)
{
    static char buf[32];

    snprintf(buf, sizeof buf, "%u.%u.%u.%u:%u", (unsigned)(a->ip >> 24) & 255, (unsigned)(a->ip >> 16) & 255,
             (unsigned)(a->ip >> 8) & 255, (unsigned)a->ip & 255, (unsigned)a->port);
    return buf;
}

#if defined(__EMSCRIPTEN__)
/* ---- web: WebRTC data channels to the master server (web/net.js) --------------------------------
 * One virtual socket. Every packet goes to the server whatever the destination address says (the
 * page's origin is the master server); received packets seem to come from the address last sent to.
 * Reliable protocol messages use the ordered "ctl" channel, frames/inputs/pings the unordered one. */
#include <emscripten.h>

extern void slicks_rtc_start(void);
extern int  slicks_rtc_state(void);
extern void slicks_rtc_error(char *buf, int cap);
extern int  slicks_rtc_send(const void *p, int len, int reliable);
extern int  slicks_rtc_recv(void *p, int cap);

static PlatAddr s_peer = { 0x7F000002u, 27651 };

int plat_net_init(void)
{
    int waited = 0;

    slicks_rtc_start();
    while (slicks_rtc_state() == 0 && waited < 10000) {
        emscripten_sleep(20);       /* (ASYNCIFY) the browser sets the connection up meanwhile */
        waited += 20;
    }
    if (slicks_rtc_state() != 1) {
        char e[96] = "";
        slicks_rtc_error(e, sizeof e);
        snprintf(s_err, sizeof s_err, "Can't reach the server: %s", e[0] ? e : "timeout");
        return -1;
    }
    return 0;
}
uint32_t plat_net_local_ip(void) { return 0; }
int plat_udp_open(uint16_t port)
{
    (void)port;
    return plat_net_init() == 0 ? 0 : -1;
}
void plat_udp_close(int sock) { (void)sock; }
int plat_udp_send(int sock, const PlatAddr *to, const void *data, int len)
{
    const uint8_t *p = (const uint8_t *)data;
    /* REL/ACK and the master's lobby requests need delivery; FRAMES, INPUT, HASH, PING, PUNCH not */
    int reliable = len >= 3 && (p[2] == 0x20 || p[2] == 0x21 || p[2] >= 0x40);

    (void)sock;
    s_peer = *to;
    if (len >= 12 && p[2] == 0x47)  /* RELAY: decide by the wrapped packet's type */
        reliable = p[10] == 0x20 || p[10] == 0x21;
    return slicks_rtc_send(data, len, reliable);
}
int plat_udp_recv(int sock, PlatAddr *from, void *buf, int cap)
{
    int n = slicks_rtc_recv(buf, cap);
    (void)sock;
    if (n > 0 && from)
        *from = s_peer;
    return n;
}
int plat_net_resolve(const char *host, uint32_t *ip)
{
    (void)host;
    *ip = 0x7F000002u;              /* any name: it's the server the page came from */
    return 0;
}

#else
/* ---- BSD sockets: Linux / Winsock / Watt-32 ---------------------------------------------------- */
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
#define SOCK_OK(s) ((s) != INVALID_SOCKET)
#elif defined(__DJGPP__)
#include <tcp.h>                /* Watt-32: sock_init() */
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
typedef int sock_t;
#define CLOSESOCK close_s
#define SOCK_OK(s) ((s) >= 0)
#else
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <ifaddrs.h>
typedef int sock_t;
#define CLOSESOCK close
#define SOCK_OK(s) ((s) >= 0)
#endif

#define MAX_SOCKS 8
static int s_inited;
static sock_t s_socks[MAX_SOCKS];
static int s_used[MAX_SOCKS];

int plat_net_init(void)
{
    if (s_inited)
        return 0;
#if defined(_WIN32)
    {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            snprintf(s_err, sizeof s_err, "WSAStartup failed");
            return -1;
        }
    }
#elif defined(__DJGPP__)
    {
        /* Watt-32: finds the packet driver, reads WATTCP.CFG (DHCP). By default it ends the
         * program when that fails ("NO PACKET DRIVER FOUND."): return the error instead. */
        int rc;
        _watt_do_exit = 0;
        rc = sock_init();
        if (rc != 0) {
            snprintf(s_err, sizeof s_err, "%s - packet driver?", sock_init_err(rc));
            return -1;
        }
    }
#endif
    s_inited = 1;
    return 0;
}

uint32_t plat_net_local_ip(void)
{
#if defined(__DJGPP__)
    return ntohl((uint32_t)gethostid());       /* Watt-32: my_ip_addr in network order */
#elif defined(_WIN32)
    /* the address used to reach the internet: connect a UDP socket, read its local name */
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in sa;
    int len = sizeof sa;
    uint32_t ip = 0;

    if (!SOCK_OK(s))
        return 0;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(53);
    sa.sin_addr.s_addr = htonl(0x08080808u);
    if (connect(s, (struct sockaddr *)&sa, sizeof sa) == 0 && getsockname(s, (struct sockaddr *)&sa, &len) == 0)
        ip = ntohl(sa.sin_addr.s_addr);
    closesocket(s);
    return ip;
#else
    struct ifaddrs *ifs, *i;
    uint32_t ip = 0;

    if (getifaddrs(&ifs) != 0)
        return 0;
    for (i = ifs; i; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) {
            uint32_t a = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr);
            if ((a >> 24) != 127) {
                ip = a;
                break;
            }
        }
    }
    freeifaddrs(ifs);
    return ip;
#endif
}

int plat_udp_open(uint16_t port)
{
    sock_t s;
    struct sockaddr_in sa;
    int h, on = 1;

    if (plat_net_init() != 0)
        return -1;
    for (h = 0; h < MAX_SOCKS && s_used[h]; h++)
        ;
    if (h == MAX_SOCKS) {
        snprintf(s_err, sizeof s_err, "too many sockets");
        return -1;
    }
    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (!SOCK_OK(s)) {
        snprintf(s_err, sizeof s_err, "socket() failed");
        return -1;
    }
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof on);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof on);
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&sa, sizeof sa) != 0) {
        snprintf(s_err, sizeof s_err, "can't bind UDP port %u", (unsigned)port);
        CLOSESOCK(s);
        return -1;
    }
#if defined(_WIN32)
    {
        u_long nb = 1;
        ioctlsocket(s, FIONBIO, &nb);
    }
#elif defined(__DJGPP__)
    {
        int nb = 1;
        ioctlsocket(s, FIONBIO, (char *)&nb);
    }
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    s_socks[h] = s;
    s_used[h] = 1;
    return h;
}

void plat_udp_close(int h)
{
    if (h < 0 || h >= MAX_SOCKS || !s_used[h])
        return;
    CLOSESOCK(s_socks[h]);
    s_used[h] = 0;
}

int plat_udp_send(int h, const PlatAddr *to, const void *data, int len)
{
    struct sockaddr_in sa;

    if (h < 0 || h >= MAX_SOCKS || !s_used[h])
        return -1;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(to->port);
    sa.sin_addr.s_addr = htonl(to->ip);
    if (sendto(s_socks[h], (const char *)data, len, 0, (struct sockaddr *)&sa, sizeof sa) != len)
        return -1;
    return 0;
}

int plat_udp_recv(int h, PlatAddr *from, void *buf, int cap)
{
    struct sockaddr_in sa;
#if defined(_WIN32)
    int slen = sizeof sa;
#else
    socklen_t slen = sizeof sa;
#endif
    int n;

    if (h < 0 || h >= MAX_SOCKS || !s_used[h])
        return -1;
    n = (int)recvfrom(s_socks[h], (char *)buf, cap, 0, (struct sockaddr *)&sa, &slen);
    if (n < 0)
        return 0;       /* would block (or ICMP error on Windows): nothing to read */
    if (from) {
        from->ip = ntohl(sa.sin_addr.s_addr);
        from->port = ntohs(sa.sin_port);
    }
    return n;
}

int plat_net_resolve(const char *host, uint32_t *ip)
{
    struct hostent *he;
    unsigned a, b, c, d;

    if (sscanf(host, "%u.%u.%u.%u", &a, &b, &c, &d) == 4 && a < 256 && b < 256 && c < 256 && d < 256) {
        *ip = (a << 24) | (b << 16) | (c << 8) | d;
        return 0;
    }
    if (plat_net_init() != 0)
        return -1;
    he = gethostbyname(host);
    if (!he || he->h_addrtype != AF_INET || !he->h_addr_list[0]) {
        snprintf(s_err, sizeof s_err, "can't resolve %s", host);
        return -1;
    }
    *ip = ntohl(*(const uint32_t *)he->h_addr_list[0]);
    return 0;
}
#endif
