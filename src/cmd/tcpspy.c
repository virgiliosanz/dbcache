#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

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

typedef struct proxy {
    char localhost[MAX_SIZE];
    char localport[MAX_SIZE];
    char remotehost[MAX_SIZE];
    char remoteport[MAX_SIZE];
    int  serverfd;
} proxy_t;

typedef struct buff {
    size_t start;
    size_t left;
    char   content[MAX_BUF];
} buff_t;

typedef struct connection {
    // Local R, Local W, Remote R, Remote W
    int      fd[4];
    int      ready[4];
    proxy_t *p;
    char     ip[INET6_ADDRSTRLEN + 1];
    buff_t   buffer[2];
} connection_t;

typedef enum direction { FROM_LOCAL, FROM_SERVER } direction_t;

char               error[256];
connection_t       connections[MAX_CONNECTIONS];
size_t             connCount;
int                epollfd;
size_t             proxiesCount;
proxy_t           *proxies;
struct epoll_event events[MAX_CONNECTIONS];

connection_t *find_empty(void);

char strings[MAX_STRINGS][MAX_QUERY_SIZE + 1];

int      create_client_socket(char *address, char *port);
int      create_server_socket(char *address, char *port);
int      parse_args(int *argc, char **argv, proxy_t *proxies);
proxy_t *find_proxy(int fd);
void     add_connection(int serverfd);
void     add_to_poll(int flags, int fd);
void     close_connection(connection_t *c);
void     delete_fd(int fd);
void     print_error(char *function);
void     send_recv(int           from,
                   int           to,
                   int          *readReady,
                   int          *writeReady,
                   buff_t       *b,
                   connection_t *c,
                   direction_t   direction);
void     set_non_blocking(int fd);
void     set_ready(int fd);
void     hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width);
size_t   get_strings(uint8_t *buffer, size_t n);
void     print_strings(size_t n);

int main(int argc, char **argv)
{
    int     fds, found, serverfd;
    proxy_t p[argc];

    memset(p, 0, argc);
    proxies      = p;
    proxiesCount = parse_args(&argc, argv, proxies);

    if (proxiesCount >= MAX_CONNECTIONS) {
        printf("Too many proxies!\nLoaded: %zu, limit: %d\n",
               proxiesCount,
               MAX_CONNECTIONS - 1);
        exit(0);
    } else if (proxiesCount == 0) {
        printf("No proxies loaded\n");
        exit(0);
    } else {
        printf("Loaded proxies: %zu\n", proxiesCount);
    }

    if (((epollfd = epoll_create1(0)) == -1)) {
        print_error("epoll_create()");
    }

    for (int i = 0; i < proxiesCount; i++) {
        serverfd = create_server_socket(p[i].localhost, p[i].localport);

        connections[i].fd[0] = serverfd;
        connections[i].p     = proxies + i;
        proxies[i].serverfd  = serverfd;

        add_to_poll(EPOLLIN, serverfd);
    }

    while (1) {
        if ((fds = epoll_wait(epollfd, events, MAX_CONNECTIONS, -1)) == -1) {
            print_error("epoll_wait()");
        }

        for (int i = 0; i < fds; i++) {
            if ((events[i].events & EPOLLIN) || (events[i].events & EPOLLOUT)) {
                set_ready(events[i].data.fd);
            }
        }

        for (int i = 0; i < proxiesCount; i++) {
            if (connections[i].ready[0]) {
                connections[i].ready[0] = 0;
                add_connection(connections[i].fd[0]);
            }
        }

        found = 0;

        for (int i = proxiesCount; i < MAX_CONNECTIONS; i++) {
            if (found == connCount) {
                break;
            }

            if (connections[i].p == NULL) {
                continue;
            }

            if (connections[i].ready[0] && connections[i].ready[3]) {
                send_recv(connections[i].fd[0],
                          connections[i].fd[3],
                          &connections[i].ready[0],
                          &connections[i].ready[3],
                          &connections[i].buffer[1],
                          connections + i,
                          FROM_LOCAL);
            } else if (connections[i].ready[1] && connections[i].ready[2]) {
                send_recv(connections[i].fd[2],
                          connections[i].fd[1],
                          &connections[i].ready[2],
                          &connections[i].ready[1],
                          &connections[i].buffer[0],
                          connections + i,
                          FROM_SERVER);
            }

            found++;
        }
    }

    return 0;
}

connection_t *find_empty(void)
{
    for (int i = proxiesCount; i < MAX_CONNECTIONS; i++) {
        if (connections[i].p == NULL) {
            return connections + i;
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

    if ((gai_error = getaddrinfo(address, port, &hints, &servinfo)) != 0) {
        fprintf(stderr,
                "multiproxy: error in getaddrinfo(): %s\n",
                gai_strerror(gai_error));
        exit(0);
    }

    for (p = servinfo; p != NULL; p = p->ai_next) {
        sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);

        if (sockfd == -1) {
            perror("multiproxy: error in socket()");
            continue;
        }

        set_non_blocking(sockfd);

        if (connect(sockfd, p->ai_addr, p->ai_addrlen) == -1 &&
            errno != EINPROGRESS) {
            perror("multiproxy: error in connect()");
            continue;
        }

        break;
    }

    if (p == NULL) {
        fprintf(stderr, "multiproxy: error could not connect\n");
        exit(0);
    }

    freeaddrinfo(servinfo);
    return sockfd;
}

int create_server_socket(char *address, char *port)
{
    int             sockfd, gai_error;
    struct addrinfo hints, *servinfo, *p;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    if ((gai_error = getaddrinfo(address, port, &hints, &servinfo)) != 0) {
        fprintf(stderr,
                "multiproxy: error in getaddrinfo(): %s\n",
                gai_strerror(gai_error));
        exit(0);
    }

    for (p = servinfo; p != NULL; p = p->ai_next) {
        sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);

        if (sockfd == -1) {
            perror("multiproxy: error in socket()");
            continue;
        }

        if (setsockopt(
                sockfd, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) ==
            -1) {
            print_error("setsockopt()");
        }

        set_non_blocking(sockfd);

        if (bind(sockfd, p->ai_addr, p->ai_addrlen) == -1) {
            close(sockfd);
            perror("multiproxy: error in bind()");
            continue;
        }

        break;
    }

    if (p == NULL) {
        fprintf(stderr, "multiproxy: error could not bind\n");
        exit(0);
    }

    if (listen(sockfd, BACKLOG) == -1) {
        print_error("listen()");
    }

    freeaddrinfo(servinfo);
    return sockfd;
}

int parse_args(int *argc, char **argv, proxy_t *proxies)
{
    if (*argc == 1) {
        printf("Usage:\n");
        printf("\t%s local_host:local_port:remote_host:remote_port ...\n",
               argv[0]);
        exit(0);
    }

    int count = 0;

    for (int i = 1; i < *argc; i++) {
        proxy_t p     = {.serverfd = 0};
        char   *token = strtok(argv[i], ":");
        int     valid = 1;

        for (int j = 0; j < 4; j++) {
            if (token == NULL) {
                valid = 0;
                break;
            }

            if (strlen(token) >= MAX_SIZE) {
                fprintf(stderr,
                        "Invalid argument '%s', max length %d\n",
                        token,
                        MAX_SIZE);
                valid = 0;
                break;
            }

            switch (j) {
            case 0:
                memcpy(p.localhost, token, strlen(token) + 1);
                break;
            case 1:
                memcpy(p.localport, token, strlen(token) + 1);
                break;
            case 2:
                memcpy(p.remotehost, token, strlen(token) + 1);
                break;
            case 3:
                memcpy(p.remoteport, token, strlen(token) + 1);
                break;
            }

            token = strtok(NULL, ":");
        }

        if (valid) {
            proxies[count] = p;
            count++;
        }
    }

    return count;
}

proxy_t *find_proxy(int fd)
{
    /* for (proxy *p = proxies; p != NULL && p->remotehost != NULL; p++) { */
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
    int                     localfd, remotefd, localdup, remotedup;
    connection_t           *empty;
    struct sockaddr_storage their_addr;
    socklen_t               sin_size = sizeof their_addr;

    proxy_t *p = find_proxy(serverfd);

    if (p == NULL) {
        print_error("FindProxy()");
    }

    if ((localfd = accept(
             serverfd, (struct sockaddr *)&their_addr, &sin_size)) == -1) {
        print_error("accept()");
    }

    set_non_blocking(localfd);

    if ((empty = find_empty()) == NULL) {
        inet_ntop(their_addr.ss_family,
                  get_in_addr((struct sockaddr *)&their_addr),
                  error,
                  sizeof(error));

        if (PRINT) {
            printf("Dropped connection %s:%s -> %s:%s, fd %d\n",
                   error,
                   p->localport,
                   p->remotehost,
                   p->remoteport,
                   localfd);
        }

        close(localfd);
        return;
    }

    remotefd = create_client_socket(p->remotehost, p->remoteport);

    add_to_poll(EPOLLIN | EPOLLET, localfd);
    add_to_poll(EPOLLIN | EPOLLET, remotefd);

    if (((localdup = dup(localfd)) == -1) ||
        ((remotedup = dup(remotefd)) == -1)) {
        print_error("dup()");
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

    connCount++;

    if (PRINT) {
        printf("New connection %s:%s -> %s:%s, (%d, %d) -> (%d, %d)\n",
               empty->ip,
               p->localport,
               p->remotehost,
               p->remoteport,
               empty->fd[0],
               empty->fd[1],
               empty->fd[2],
               empty->fd[3]);
    }
}

void add_to_poll(int flags, int fd)
{
    struct epoll_event ev;
    ev.events  = flags;
    ev.data.fd = fd;

    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, fd, &ev) == -1) {
        print_error("epoll_ctl()");
    }
}

void close_connection(connection_t *c)
{
    delete_fd(c->fd[0]);
    delete_fd(c->fd[1]);
    delete_fd(c->fd[2]);
    delete_fd(c->fd[3]);

    close(c->fd[0]);
    close(c->fd[1]);
    close(c->fd[2]);
    close(c->fd[3]);

    if (PRINT) {
        printf("Closed connection %s:%s -> %s:%s, (%d, %d) -> (%d, %d)\n",
               c->ip,
               c->p->localport,
               c->p->remotehost,
               c->p->remoteport,
               c->fd[0],
               c->fd[1],
               c->fd[2],
               c->fd[3]);
    }

    memset(c, 0, sizeof(connection_t));

    connCount--;
}

void delete_fd(int fd)
{
    if (epoll_ctl(epollfd, EPOLL_CTL_DEL, fd, NULL) != 0) {
        print_error("epoll_ctl");
    }
}

void print_error(char *function)
{
    sprintf(error, "multiproxy: error in %s", function);
    perror(error);

    exit(0);
}

void send_recv(int           from,
               int           to,
               int          *readReady,
               int          *writeReady,
               buff_t       *b,
               connection_t *c,
               direction_t   direction)
{
    int k, n;

    printf("\n========================== [%s] =========================\n",
           direction == FROM_LOCAL ? "FROM CLIENT" : "FROM SERVER");
    while (1) {
        if (b->left != 0) {
            hexdump(stdout, (uint8_t *)(b->content + b->start), b->left, 16);
            print_strings(
                get_strings((uint8_t *)(b->content + b->start), b->left));
            printf("==========================================================="
                   "=======\n");
            if ((k = send(to, b->content + b->start, b->left, 0)) == b->left) {
                b->left  = 0;
                b->start = 0;
            } else if (k == -1) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    *writeReady = 0;
                } else {
                    sprintf(error, "multiproxy: error in write(%d)", to);
                    perror(error);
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
                sprintf(error, "multiproxy: error in read(%d)", from);
                perror(error);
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
        print_error("fcntl(Get)");
    }

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        print_error("fcntl(Set)");
    }
}

void set_ready(int fd)
{
    for (int i = 0; i < MAX_CONNECTIONS; i++) {
        for (int j = 0; j < 4; j++) {
            if (connections[i].fd[j] == fd) {
                connections[i].ready[j] = 1;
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
                fprintf(stderr, "string in buffer > %d", MAX_QUERY_SIZE);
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
                    fprintf(
                        stderr, "Too many strings in stream: %d", MAX_STRINGS);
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
        printf("[%zu]: '%s'\n", i, strings[i]);
    }
}
