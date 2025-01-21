#include "sds.h"
#include <arpa/inet.h>
#include <core/dbg.h>
#include <ctype.h>
#include <dbcache/config.h>
#include <errno.h>
#include <fcntl.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

/*********************************************
 *
 * The code for this file is derived from:
 * https://github.com/guzlewski/multiproxy
 *
 ********************************************/

#define BACKLOG 10
#define MAX_BUF 65535
#define MAX_CONNECTIONS 1024
#define MAX_SIZE 256

#define MAX_STRINGS 32
#define MAX_QUERY_SIZE 2048
#define MIN_STRING_SIZE 7

#ifdef LOG
#define PRINT 1
#else
#define PRINT 0
#endif

/**********************************************************************
 * Structs
 */
typedef struct proxy {
    sds localhost;
    sds localport;
    sds remotehost;
    sds remoteport;
    int serverfd;
} proxy_t;

typedef struct buff {
    size_t start;
    size_t left;
    char   content[MAX_BUF];
} buff_t;

typedef struct conn {
    // Local R, Local W, Remote R, Remote W
    int      fd[4];
    int      ready[4];
    proxy_t *p;
    char     ip[INET6_ADDRSTRLEN + 1];
    buff_t   buffer[2];
} conn_t;

typedef enum direction { FROM_LOCAL, FROM_SERVER } direction_t;
typedef struct epoll_event event_t;

/**********************************************************************
 * Global vars for this file
 */
static char error[256];

static event_t  events[MAX_CONNECTIONS];
static conn_t   conns[MAX_CONNECTIONS];
static size_t   conn_count;
static int      epoll_fd;
static size_t   proxies_count;
static proxy_t *proxies;

static char strings[MAX_STRINGS][MAX_QUERY_SIZE + 1];

static conn_t  *find_empty(void);
static int      create_client_socket(char *address, char *port);
static int      create_server_socket(char *address, char *port);
static bool     setup_proxies(const config_t *conf, proxy_t *proxies);
static proxy_t *find_proxy(int fd);
static void     add_connection(int serverfd);
static void     add_to_poll(int flags, int fd);
static void     close_connection(conn_t *c);
static void     delete_fd(int fd);
static void     send_recv(int         from,
                          int         to,
                          int        *readReady,
                          int        *writeReady,
                          buff_t     *b,
                          conn_t     *c,
                          direction_t direction);
static void     set_non_blocking(int fd);
static void     set_ready(int fd);
static void     hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width);
static size_t   get_strings(uint8_t *buffer, size_t n);
static void     print_strings(size_t n);

void proxy_run(lua_State *L, config_t *conf)
{
    int     fds, found, serverfd;
    proxy_t p[conf->n];

    memset(p, 0, conf->n);
    proxies = p;

    proxies_count = conf->n;
    bool ret      = setup_proxies(conf, proxies);
    check(ret, "Could not setup proxies...");

    epoll_fd = epoll_create1(0);
    check(epoll_fd != -1, "Error creating epoll");

    for (int i = 0; i < proxies_count; i++) {
        serverfd = create_server_socket(p[i].localhost, p[i].localport);

        conns[i].fd[0]      = serverfd;
        conns[i].p          = proxies + i;
        proxies[i].serverfd = serverfd;

        add_to_poll(EPOLLIN, serverfd);
    }

    while (1) {
        if ((fds = epoll_wait(epoll_fd, events, MAX_CONNECTIONS, -1)) == -1) {
            log_warn("epoll_wait()");
        }

        for (int i = 0; i < fds; i++) {
            if ((events[i].events & EPOLLIN) || (events[i].events & EPOLLOUT)) {
                set_ready(events[i].data.fd);
            }
        }

        for (int i = 0; i < proxies_count; i++) {
            if (conns[i].ready[0]) {
                conns[i].ready[0] = 0;
                add_connection(conns[i].fd[0]);
            }
        }

        found = 0;

        for (int i = proxies_count; i < MAX_CONNECTIONS; i++) {
            if (found == conn_count) {
                break;
            }

            if (conns[i].p == NULL) {
                continue;
            }

            if (conns[i].ready[0] && conns[i].ready[3]) {
                send_recv(conns[i].fd[0],
                          conns[i].fd[3],
                          &conns[i].ready[0],
                          &conns[i].ready[3],
                          &conns[i].buffer[1],
                          conns + i,
                          FROM_LOCAL);
            } else if (conns[i].ready[1] && conns[i].ready[2]) {
                send_recv(conns[i].fd[2],
                          conns[i].fd[1],
                          &conns[i].ready[2],
                          &conns[i].ready[1],
                          &conns[i].buffer[0],
                          conns + i,
                          FROM_SERVER);
            }

            found++;
        }
    }

error:
    return;
}

conn_t *find_empty(void)
{
    for (int i = proxies_count; i < MAX_CONNECTIONS; i++) {
        if (conns[i].p == NULL) {
            return conns + i;
        }
    }

    return NULL;
}

int create_client_socket(char *address, char *port)
{
    int             sockfd, gai_error;
    struct addrinfo hints, *servinfo, *p;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    gai_error = getaddrinfo(address, port, &hints, &servinfo);
    check(gai_error == 0,
          "Error getting address info for %s:%s: %s",
          address,
          port,
          gai_strerror(gai_error));

    for (p = servinfo; p != NULL; p = p->ai_next) {
        sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);

        if (sockfd == -1) {
            log_err("error in socket()");
            continue;
        }

        set_non_blocking(sockfd);

        if (connect(sockfd, p->ai_addr, p->ai_addrlen) == -1 &&
            errno != EINPROGRESS) {
            log_err("error in connect()");
            continue;
        }

        break;
    }

    check(p != NULL, "error could not connect");

    freeaddrinfo(servinfo);
    return sockfd;

error:
    if (servinfo) freeaddrinfo(servinfo);
    return -1;
}

int create_server_socket(char *address, char *port)
{
    int             sockfd = -1, gai_error;
    struct addrinfo hints, *servinfo, *p;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    gai_error = getaddrinfo(address, port, &hints, &servinfo);
    check(gai_error == 0,
          "error inm getaddrinfo for %s:%s: %s",
          address,
          port,
          gai_strerror(gai_error));

    for (p = servinfo; p != NULL; p = p->ai_next) {
        sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);

        if (sockfd == -1) {
            log_err("error in socket() for %s:%s", address, port);
            continue;
        }

        if (setsockopt(
                sockfd, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) ==
            -1) {
            log_err("setsockopt() for %s:%s", address, port);
        }

        set_non_blocking(sockfd);

        if (bind(sockfd, p->ai_addr, p->ai_addrlen) == -1) {
            close(sockfd);
            log_err("error in bind() for %s:%s", address, port);
            continue;
        }

        break;
    }

    check(p != NULL, "error could not bind for %s:%s", address, port);

    if (listen(sockfd, BACKLOG) == -1) {
        log_err("listen() for %s:%s", address, port);
    }

    freeaddrinfo(servinfo);
    return sockfd;

error:
    if (sockfd != -1) close(sockfd);
    if (servinfo) freeaddrinfo(servinfo);
    return -1;
}

bool setup_proxies(const config_t *conf, proxy_t *proxies)
{
    check(conf->n > 0, "No proxies configuration found");
    check(conf->n < MAX_CONNECTIONS,
          "Too many configurations: %d of %d max",
          conf->n,
          MAX_CONNECTIONS) const conf_proxy_t *cp;

    for (int i = 0; i < conf->n; i++) {
        proxy_t p = {0};
        cp        = &conf->entries[i].proxy;

        p.localhost  = cp->listen_addr;
        p.localport  = sdscatprintf(sdsempty(), "%d", cp->listen_port);
        p.remotehost = cp->remote_host;
        p.remoteport = sdscatprintf(sdsempty(), "%d", cp->remote_port);

        proxies[i] = p;
    }

    return true;

error:
    return false;
}

proxy_t *find_proxy(int fd)
{
    /* for (proxy *p = proxies; p != NULL && p->remotehost != NULL; p++) {
     */
    for (proxy_t *p = proxies; p != NULL; p++) {
        if (p->serverfd == fd) {
            return p;
        }
    }

    return NULL;
}

void *get_in_addr(struct sockaddr *sa)
{
    if (sa->sa_family == AF_INET) {
        return &(((struct sockaddr_in *)sa)->sin_addr);
    }

    return &(((struct sockaddr_in6 *)sa)->sin6_addr);
}

void add_connection(int serverfd)
{
    int localfd   = -1;
    int remotefd  = -1;
    int localdup  = -1;
    int remotedup = -1;

    conn_t *empty = 0;

    struct sockaddr_storage their_addr;
    socklen_t               sin_size = sizeof(their_addr);

    proxy_t *p = find_proxy(serverfd);
    check(p != NULL, "Could not find proxy for fd = %d", serverfd);

    localfd = accept(serverfd, (struct sockaddr *)&their_addr, &sin_size);
    check(localfd != -1, "accept()");

    set_non_blocking(localfd);

    if ((empty = find_empty()) == NULL) {
        inet_ntop(their_addr.ss_family,
                  get_in_addr((struct sockaddr *)&their_addr),
                  error,
                  sizeof(error));

        log_warn("Dropped connection %s:%s -> %s:%s, fd %d",
                 error,
                 p->localport,
                 p->remotehost,
                 p->remoteport,
                 localfd);

        close(localfd);
        return;
    }

    remotefd = create_client_socket(p->remotehost, p->remoteport);
    check(remotefd != -1,
          "Could not create client socket for: %s:%s",
          p->remotehost,
          p->remoteport);

    add_to_poll(EPOLLIN | EPOLLET, localfd);
    add_to_poll(EPOLLIN | EPOLLET, remotefd);

    if (((localdup = dup(localfd)) == -1) ||
        ((remotedup = dup(remotefd)) == -1)) {
        log_warn("dup()");
    }

    add_to_poll(EPOLLOUT | EPOLLET, localdup);
    add_to_poll(EPOLLOUT | EPOLLET, remotedup);

    empty->fd[0] = localfd;
    empty->fd[1] = localdup;
    empty->fd[2] = remotefd;
    empty->fd[3] = remotedup;
    empty->p     = p;

    inet_ntop(their_addr.ss_family,
              get_in_addr((struct sockaddr *)&their_addr),
              empty->ip,
              sizeof(empty->ip));

    conn_count++;

    log_info("New connection %s:%s -> %s:%s, (%d, %d) -> (%d, %d)",
             empty->ip,
             p->localport,
             p->remotehost,
             p->remoteport,
             empty->fd[0],
             empty->fd[1],
             empty->fd[2],
             empty->fd[3]);

    return;

error:
    if (localfd != -1) close(localfd);
    if (remotefd != -1) close(remotefd);
    return;
}

void add_to_poll(int flags, int fd)
{
    event_t ev;
    ev.events  = flags;
    ev.data.fd = fd;

    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &ev) == -1) {
        log_err("epoll_ctl()");
    }
}

void close_connection(conn_t *c)
{
    delete_fd(c->fd[0]);
    delete_fd(c->fd[1]);
    delete_fd(c->fd[2]);
    delete_fd(c->fd[3]);

    close(c->fd[0]);
    close(c->fd[1]);
    close(c->fd[2]);
    close(c->fd[3]);

    log_info("Closed connection %s:%s -> %s:%s, (%d, %d) -> (%d, %d)",
             c->ip,
             c->p->localport,
             c->p->remotehost,
             c->p->remoteport,
             c->fd[0],
             c->fd[1],
             c->fd[2],
             c->fd[3]);

    memset(c, 0, sizeof(conn_t));

    conn_count--;
}

void delete_fd(int fd)
{
    if (epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL) != 0) {
        log_err("epoll_ctl");
    }
}

void send_recv(int         from,
               int         to,
               int        *readReady,
               int        *writeReady,
               buff_t     *b,
               conn_t     *c,
               direction_t direction)
{
    int k, n;

    debug("========================== [%s] =========================",
          direction == FROM_LOCAL ? "FROM CLIENT" : "FROM SERVER");
    while (1) {
        if (b->left != 0) {
            hexdump(stdout, (uint8_t *)(b->content + b->start), b->left, 16);
            print_strings(
                get_strings((uint8_t *)(b->content + b->start), b->left));
            debug("========================== [%s] =========================",
                  direction == FROM_LOCAL ? "FROM CLIENT" : "FROM SERVER");
            if ((k = send(to, b->content + b->start, b->left, 0)) == b->left) {
                b->left  = 0;
                b->start = 0;
            } else if (k == -1) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    *writeReady = 0;
                } else {
                    log_err("error in write (%d)", to);
                    close_connection(c);
                }

                return;
            } else {
                *writeReady = 0;
                b->start += k;
                b->left -= k;

                return;
            }
        }

        if ((n = read(from, b->content, MAX_BUF)) > 0) {
            b->start = 0;
            b->left  = n;
        } else if (n == 0) {
            close_connection(c);
            return;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                *readReady = 0;
            } else {
                log_err("error in read(%d)", from);
                close_connection(c);
            }

            return;
        }
    }
}

void set_non_blocking(int fd)
{
    int flags;

    if ((flags = fcntl(fd, F_GETFL)) == -1) {
        log_err("fcntl(Get)");
    }

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        log_err("fcntl(Set)");
    }
}

void set_ready(int fd)
{
    for (int i = 0; i < MAX_CONNECTIONS; i++) {
        for (int j = 0; j < 4; j++) {
            if (conns[i].fd[j] == fd) {
                conns[i].ready[j] = 1;
                return;
            }
        }
    }
}

void hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width)
{
    for (size_t line = 0; line < (n / width); line++) {
        size_t index = line * width;
        for (size_t i = index; i < (index + width); i++) {
            fprintf(f, "%02x ", buffer[i]);
        }
        fprintf(f, ": ");

        for (size_t i = index; i < (index + width); i++) {
            if (isprint(buffer[i])) {
                fprintf(f, "%c", buffer[i]);
            } else {
                fprintf(f, ".");
            }
        }
        fprintf(f, "\n");
    }
}

size_t get_strings(uint8_t *buffer, size_t n)
{
    size_t found                 = 0;
    size_t j                     = 0;
    size_t i                     = 0;
    char   s[MAX_QUERY_SIZE + 1] = {0};
    bool   copy                  = false;

    /* memset(strings, 0, sizeof(strings)); */

    for (i = 0; i < n; i++) {
        if (isprint(buffer[i])) {
            s[j] = buffer[i];
            j++;
            if (j == MAX_QUERY_SIZE) {
                log_info("string in buffer > %d", MAX_QUERY_SIZE);
                copy = true;
            }
        } else {
            if (s[0] != 0) {
                copy = true;
            }
        }

        if (copy) {
            s[j] = 0;
            if (j > MIN_STRING_SIZE) {
                strcpy(strings[found], s);
                found++;
                if (found == MAX_STRINGS) {
                    log_warn("Too many strings in stream: %d", MAX_STRINGS);
                    break;
                }
            }
            j    = 0;
            s[0] = 0;
            copy = false;
        }
    }

    return found;
}

void print_strings(size_t n)
{
    for (size_t i = 0; i < n; i++) {
        debug("[%zu]: '%s'", i, strings[i]);
    }
}
