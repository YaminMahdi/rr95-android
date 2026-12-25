/* Runs rrsim.c, a Winsock program, on okn_*: each process is one phone. */
#ifndef RRSIM_WINSOCK_H
#define RRSIM_WINSOCK_H
#include "../../src/online/oknative.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef int SOCKET;
typedef unsigned long DWORD;
typedef struct { int unused; } WSADATA;

static inline DWORD GetTickCount(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (DWORD)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
static inline void Sleep(DWORD ms) { usleep(ms * 1000); }

static void sim_log(const char *line) { printf("LOG %s\n", line); }

/* "http://127.0.0.1:port/" only. */
static char *sim_post(const char *url, const char *body, size_t *length)
{
    struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((unsigned short)atoi(strrchr(url, ':') + 1)),
                              .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    int s = (socket)(AF_INET, SOCK_STREAM, 0);
    char *raw = NULL, *out = NULL, head[256];
    size_t size = 0, room = 0;
    if ((connect)(s, (struct sockaddr *)&to, sizeof to)) { close(s); return NULL; }
    int n = snprintf(head, sizeof head, "POST / HTTP/1.0\r\nContent-Type: application/x-www-form-urlencoded\r\n"
                     "Content-Length: %zu\r\n\r\n", strlen(body));
    (send)(s, head, (size_t)n, MSG_NOSIGNAL);
    for (size_t o = 0, l = strlen(body); o < l;) { ssize_t k = (send)(s, body + o, l - o, MSG_NOSIGNAL); if (k <= 0) break; o += (size_t)k; }
    for (;;)
    {
        if (room - size < 4096) raw = realloc(raw, room = room * 2 + 8192);
        ssize_t k = (recv)(s, raw + size, room - size - 1, 0);
        if (k <= 0) break;
        size += (size_t)k;
    }
    close(s);
    if (!raw) return NULL;
    raw[size] = 0;
    char *text = strstr(raw, "\r\n\r\n"), *status = strchr(raw, ' ');
    if (text && status)
    {
        text += 4;
        size_t l = size - (size_t)(text - raw);
        out = malloc(l + 8);
        int h = sprintf(out, "%d\n", atoi(status + 1));
        memcpy(out + h, text, l);
        *length = l + (size_t)h;
    }
    free(raw);
    return out;
}

/* The network threads outlive main, as they do on a phone: leave without running destructors under them. */
static void sim_quit(int status, void *unused) { (void)unused; fflush(stdout); _exit(status); }

static inline int WSAStartup(int version, WSADATA *data)
{
    (void)version; (void)data;
    static const OknHooks hooks = { sim_post, sim_log, NULL };
    const char *server = getenv("OKN_SERVER");
    on_exit(sim_quit, NULL);
    okn_setup(&hooks);
    if (server) okn_set_server(server);
    okn_test(getenv("OKN_RELAY") != NULL);
    okn_set_mode(server ? OKN_MODE_ONLINE : OKN_MODE_LAN);
    okn_host_password(getenv("OKN_PASSWORD"));
    okn_rr_fixes();
    return 0;
}
static inline int WSACleanup(void) { return 0; }

static inline struct hostent *sim_host(void)
{
    static unsigned address;
    static char *list[] = { (char *)&address, NULL };
    static struct hostent host = { .h_addr_list = list };
    address = okn_my_address();
    return &host;
}

/* What the lobby screen does for a race it knows: connect, with the password if any, before the game joins. */
static inline void sim_enter(unsigned host)
{
    const char *password = getenv("OKN_PASSWORD");
    const char *second = getenv("OKN_PASSWORD2");
    if (!password) return;
    for (int i = 0; i < 2 && password; i++, password = second)
    {
        int status;
        DWORD start = GetTickCount();
        okn_join(host, password);
        while (!(status = okn_join_status(host)) && GetTickCount() - start < 19000) Sleep(20);
        printf("EVENT join status %d after %lu ms\n", status, GetTickCount() - start);
        if (status > 0) return;
    }
    printf("RESULT refused, notice %d\n", okn_ui_take());
    exit(3);
}

static inline int sim_recvfrom(int s, void *data, int length, struct sockaddr *from, socklen_t *size)
{
    struct sockaddr_in a = { .sin_family = AF_INET };
    uint32_t address = 0;
    uint16_t port = 0;
    int n = okn_recvfrom(s, data, (size_t)length, &address, &port);
    a.sin_addr.s_addr = address;
    a.sin_port = htons(port);
    if (from) { memcpy(from, &a, sizeof a); *size = sizeof a; }
    if (n == 57 && port == 6995) sim_enter(address);
    return n;
}
static inline int sim_sendto(int s, const void *data, int length, const struct sockaddr *to)
{
    const struct sockaddr_in *a = (const struct sockaddr_in *)to;
    int n = okn_sendto(s, data, (size_t)length, a->sin_addr.s_addr, ntohs(a->sin_port));
    return n;
}
static inline int sim_name(int s, struct sockaddr *to)
{
    struct sockaddr_in a = { .sin_family = AF_INET };
    uint32_t address = 0;
    uint16_t port = 0;
    int r = okn_getsockname(s, &address, &port);
    a.sin_addr.s_addr = address;
    a.sin_port = htons(port);
    memcpy(to, &a, sizeof a);
    return r;
}
static inline int ioctlsocket(int s, unsigned long what, unsigned long *n)
{
    if (what == FIONREAD) *n = (unsigned long)okn_available(s);
    return 0;
}

#define IN4(a) ((const struct sockaddr_in *)(a))
#define gethostbyname(n) sim_host()
#define socket(a, b, c) okn_socket()
#define bind(s, a, l) okn_bind(s, IN4(a)->sin_addr.s_addr, ntohs(IN4(a)->sin_port))
#define connect(s, a, l) okn_connect(s, IN4(a)->sin_addr.s_addr, ntohs(IN4(a)->sin_port))
#define getsockname(s, a, l) ((void)(l), sim_name(s, a))
#define setsockopt(s, a, b, c, d) ((void)(c))
#define send(s, d, l, f) okn_send(s, d, (size_t)(l))
#define recv(s, d, l, f) sim_recvfrom(s, d, l, NULL, NULL)
#define sendto(s, d, l, f, a, z) sim_sendto(s, d, l, a)
#define recvfrom(s, d, l, f, a, z) sim_recvfrom(s, d, l, a, (socklen_t *)(z))
#define closesocket(s) okn_close(s)
#endif
