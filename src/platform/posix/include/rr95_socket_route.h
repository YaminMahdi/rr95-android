#ifndef RR95_SOCKET_ROUTE_H
#define RR95_SOCKET_ROUTE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Another carrier for the program's UDP sockets, as okplay.dll is on Windows. While routing() is true, new UDP
 * sockets are its own; it is asked about every socket after that. Addresses are in network byte order, ports in
 * host byte order; failures set errno. */
typedef struct RR95SocketRoute {
    bool (*routing)(void);
    int (*open)(void);
    bool (*owns)(int fd);
    int (*bind)(int fd, uint32_t address, uint16_t port);
    int (*connect)(int fd, uint32_t address, uint16_t port);
    int (*send)(int fd, const void *data, size_t length);
    int (*sendto)(int fd, const void *data, size_t length, uint32_t address, uint16_t port);
    int (*receive)(int fd, void *data, size_t length, uint32_t *address, uint16_t *port);
    int (*available)(int fd);
    int (*local_name)(int fd, uint32_t *address, uint16_t *port);
    int (*close)(int fd);
} RR95SocketRoute;

void rr95_ws_set_route(const RR95SocketRoute *route);   /* before the first socket; NULL = the system's sockets only */

#endif
