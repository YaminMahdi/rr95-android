#ifndef RR95_OKNATIVE_H
#define RR95_OKNATIVE_H

/* Oldkid.net Online and LAN without okplay.dll: okplay's oknative (room list, hole punching, UPnP, relay) over ENet,
 * behind the calls rr95 makes to okplay.dll on Windows. Every function may be called from any thread.
 * Addresses are IPv4 in network byte order, ports in host byte order. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { OKN_MODE_ORIGINAL = 1, OKN_MODE_ONLINE = 2, OKN_MODE_LAN = 3 };          /* OKPLAY_MODE_* */
enum { OKN_UI_SERVER_DOWN = 5, OKN_UI_NO_ANSWER = 11, OKN_UI_GAME_FULL = 12 };  /* OKPLAY_UI_* */

typedef struct OknHooks {
    /* One form POST: "<http status>\n<body>" from malloc, or NULL. Runs on oknative's own threads. */
    char *(*http_post)(const char *url, const char *body, size_t *length);
    void (*log)(const char *line);
    void (*lan_search)(bool on);   /* broadcasts are about to be received, or no longer; may be NULL */
} OknHooks;

void okn_setup(const OknHooks *hooks);
void okn_set_server(const char *url);        /* before the first set_mode; the default is the public room server */
void okn_test(bool relay_only);               /* leave STUN servers and the router alone; relay_only skips direct addresses */

void okn_set_mode(int mode);                 /* the pick in the connection menu; ends the session before it */
uint32_t okn_my_address(void);               /* the stand-in address this player advertises */
void okn_host_password(const char *typed);   /* for the race hosted next, until the next okn_set_mode; "" = open */
bool okn_room(uint32_t address, bool *locked, int *players, int *most);
void okn_join(uint32_t address, const char *password);   /* connect before the game joins; NULL gives up */
int okn_join_status(uint32_t address);       /* 0 waiting, 1 let in, -1 wrong password, -2 no way in */
int okn_ui_take(void);                       /* the next OKN_UI_* for the player, or 0 */

/* The game's UDP sockets while an Oldkid.net mode is on. Each stands on a real descriptor that carries nothing. */
bool okn_routing(void);
int okn_socket(void);
bool okn_owns(int fd);
int okn_bind(int fd, uint32_t address, uint16_t port);
int okn_connect(int fd, uint32_t address, uint16_t port);
int okn_send(int fd, const void *data, size_t length);
int okn_sendto(int fd, const void *data, size_t length, uint32_t address, uint16_t port);
int okn_recvfrom(int fd, void *data, size_t length, uint32_t *address, uint16_t *port);
int okn_available(int fd);
int okn_getsockname(int fd, uint32_t *address, uint16_t *port);
int okn_close(int fd);

/* okplay's Road Rash netcode fixes (third_party/okplay/rr_fix.c). */
int okn_rr_fixes(void);
void okn_rr_report(int rider, int32_t step, int32_t across, int32_t height, uint32_t now);
uint32_t okn_rr_pre(int rider, uint32_t now);
void okn_rr_post(int rider, int32_t *pose, uint32_t now, int ai);

#ifdef __cplusplus
}
#endif
#endif
