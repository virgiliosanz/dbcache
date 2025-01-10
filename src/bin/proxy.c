#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <netdb.h>
#include <netinet/in.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <syslog.h>
#include <unistd.h>
#ifdef USE_SYSTEMD
#include <systemd/sd-daemon.h>
#endif

#define BUF_SIZE 16384

#define READ 0
#define WRITE 1

#define SERVER_SOCKET_ERROR -1
#define SERVER_SETSOCKOPT_ERROR -2
#define SERVER_BIND_ERROR -3
#define SERVER_LISTEN_ERROR -4
#define CLIENT_SOCKET_ERROR -5
#define CLIENT_RESOLVE_ERROR -6
#define CLIENT_CONNECT_ERROR -7
#define CREATE_PIPE_ERROR -8
#define BROKEN_PIPE_ERROR -9
#define SYNTAX_ERROR -10

typedef enum { TRUE = 1, FALSE = 0 } bool;

int  check_ipversion(char *address);
int  create_socket(int port);
void sigchld_handler(int signal);
void sigterm_handler(int signal);
void server_loop(void);
void handle_client(int client_sock, struct sockaddr_storage client_addr);
void from_client(int client_sock, int server_sock);
void from_server(int server_sock, int client_sock);
int  create_connection(void);
int  parse_options(int argc, char *argv[]);
void plog(int priority, const char *format, ...);

int   server_sock, client_sock, remote_sock, remote_port = 0;
int   connections_processed = 0;
char *bind_addr, *remote_host;
bool  foreground = TRUE;
bool  use_syslog = FALSE;

#define BACKLOG 128 // how many pending connections queue will hold

/* Program start */
int main(int argc, char *argv[])
{
    int   local_port;
    pid_t pid;

    bind_addr = NULL;

    local_port = parse_options(argc, argv);

    if (local_port < 0) {
        printf("Syntax: %s [-b bind_address] -l local_port -h remote_host -p "
               "remote_port [-f (stay in foreground)] [-s (use syslog)]\n",
               argv[0]);
        return local_port;
    }

    if (use_syslog) {
        openlog("proxy", LOG_PID, LOG_DAEMON);
    }

    if ((server_sock = create_socket(local_port)) < 0) { // start server
        plog(LOG_CRIT, "Cannot run server: %m");
        return server_sock;
    }

    // prevent ended children from becoming zombies
    signal(SIGCHLD, sigchld_handler);

    // handle KILL signal
    signal(SIGTERM, sigterm_handler);

    if (foreground) {
        server_loop();
    } else {
        switch (pid = fork()) {
        case 0: // deamonized child
            server_loop();
            break;
        case -1: // error
            plog(LOG_CRIT, "Cannot daemonize: %m");
            return pid;
        default: // parent
            close(server_sock);
        }
    }

    if (use_syslog) {
        closelog();
    }

    return EXIT_SUCCESS;
}

/* Parse command line options */
int parse_options(int argc, char *argv[])
{
    int c, local_port = 0;

    while ((c = getopt(argc, argv, "b:l:h:p:fs")) != -1) {
        switch (c) {
        case 'l':
            local_port = atoi(optarg);
            break;
        case 'b':
            bind_addr = optarg;
            break;
        case 'h':
            remote_host = optarg;
            break;
        case 'p':
            remote_port = atoi(optarg);
            break;
        case 'f':
            foreground = TRUE;
            break;
        case 's':
            use_syslog = TRUE;
            break;
        }
    }

    if (local_port && remote_host && remote_port) {
        return local_port;
    } else {
        return SYNTAX_ERROR;
    }
}

int check_ipversion(char *address)
{
    /* Check for valid IPv4 or Iv6 string. Returns AF_INET for IPv4, AF_INET6
     * for IPv6 */

    struct in6_addr bindaddr;

    if (inet_pton(AF_INET, address, &bindaddr) == 1) {
        return AF_INET;
    } else {
        if (inet_pton(AF_INET6, address, &bindaddr) == 1) {
            return AF_INET6;
        }
    }
    return 0;
}

/* Create server socket */
int create_socket(int port)
{
    int             server_sock, optval = 1;
    int             validfamily = 0;
    struct addrinfo hints, *res = NULL;
    char            portstr[12];

    memset(&hints, 0x00, sizeof(hints));
    server_sock = -1;

    hints.ai_flags  = AI_NUMERICSERV; /* numeric service number, not resolve */
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    /* prepare to bind on specified numeric address */
    if (bind_addr != NULL) {
        /* check for numeric IP to specify IPv6 or IPv4 socket */
        if ((validfamily = check_ipversion(bind_addr))) {
            hints.ai_family = validfamily;
            hints.ai_flags |= AI_NUMERICHOST; /* bind_addr is a valid numeric
                                                 ip, skip resolve */
        }
    } else {
        /* if bind_address is NULL, will bind to IPv6 wildcard */
        hints.ai_family =
            AF_INET6; /* Specify IPv6 socket, also allow ipv4 clients */
        hints.ai_flags |= AI_PASSIVE; /* Wildcard address */
    }

    sprintf(portstr, "%d", port);

    /* Check if specified socket is valid. Try to resolve address if
     * bind_address is a hostname */
    if (getaddrinfo(bind_addr, portstr, &hints, &res) != 0) {
        return CLIENT_RESOLVE_ERROR;
    }

    if ((server_sock =
             socket(res->ai_family, res->ai_socktype, res->ai_protocol)) < 0) {
        freeaddrinfo(res); // Free memory on failure
        return SERVER_SOCKET_ERROR;
    }

    if (setsockopt(
            server_sock, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) <
        0) {
        freeaddrinfo(res);
        return SERVER_SETSOCKOPT_ERROR;
    }

    if (bind(server_sock, res->ai_addr, res->ai_addrlen) == -1) {
        close(server_sock);
        freeaddrinfo(res);
        return SERVER_BIND_ERROR;
    }

    if (listen(server_sock, BACKLOG) < 0) {
        close(server_sock);
        freeaddrinfo(res);
        return SERVER_LISTEN_ERROR;
    }

    if (res != NULL) {
        freeaddrinfo(res);
    }

    return server_sock;
}

/* Send log message to stderr or syslog */
void plog(int priority, const char *format, ...)
{
    va_list ap;

    va_start(ap, format);

    if (use_syslog) {
        vsyslog(priority, format, ap);
    } else {
        vfprintf(stderr, format, ap);
        fprintf(stderr, "\n");
    }

    va_end(ap);
}

/* Update systemd status with connection count */
void update_connection_count(void)
{
#define MSG "STATUS=Ready. %d connections processed.\n", connections_processed
#ifdef USE_SYSTEMD
    sd_notifyf(0, MSG);
#else
    plog(LOG_INFO, MSG);
#endif
}

/* Handle finished child process */
void sigchld_handler(int signal)
{
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

/* Handle term signal */
void sigterm_handler(int signal)
{
    close(client_sock);
    close(server_sock);
    exit(0);
}

/* Main server loop */
void server_loop(void)
{
    struct sockaddr_storage client_addr;
    socklen_t               addrlen = sizeof(client_addr);

#ifdef USE_SYSTEMD
    sd_notify(0, "READY=1\n");
#endif

    while (TRUE) {
        update_connection_count();
        client_sock =
            accept(server_sock, (struct sockaddr *)&client_addr, &addrlen);
        if (fork() == 0) { // handle client connection in a separate process
            close(server_sock);
            handle_client(client_sock, client_addr);
            exit(0);
        } else {
            connections_processed++;
        }
        close(client_sock);
    }
}

/* Handle client connection */
void handle_client(int client_sock, struct sockaddr_storage client_addr)
{

    if ((remote_sock = create_connection()) < 0) {
        plog(LOG_ERR, "Cannot connect to host: %m");
        goto cleanup;
    }

    if (fork() == 0) { // a process forwarding data from client to remote socket
                       /* forward_data(client_sock, remote_sock); */
        from_client(client_sock, remote_sock);
        exit(0);
    }

    if (fork() == 0) { // a process forwarding data from remote socket to client
        /* forward_data(remote_sock, client_sock); */
        from_server(remote_sock, client_sock);
        exit(0);
    }

cleanup:
    close(remote_sock);
    close(client_sock);
}

/* Create client connection */
int create_connection(void)
{
    struct addrinfo hints, *res = NULL;
    int             sock;
    int             validfamily = 0;
    char            portstr[12];

    memset(&hints, 0x00, sizeof(hints));

    hints.ai_flags  = AI_NUMERICSERV; /* numeric service number, not resolve */
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    sprintf(portstr, "%d", remote_port);

    /* check for numeric IP to specify IPv6 or IPv4 socket */
    if ((validfamily = check_ipversion(remote_host))) {
        hints.ai_family = validfamily;
        hints.ai_flags |= AI_NUMERICHOST; /* remote_host is a valid numeric ip,
                                             skip resolve */
    }

    /* Check if specified host is valid. Try to resolve address if remote_host
     * is a hostname */
    if (getaddrinfo(remote_host, portstr, &hints, &res) != 0) {
        errno = EFAULT;
        return CLIENT_RESOLVE_ERROR;
    }

    if ((sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol)) <
        0) {
        freeaddrinfo(res);
        return CLIENT_SOCKET_ERROR;
    }

    if (connect(sock, res->ai_addr, res->ai_addrlen) < 0) {
        freeaddrinfo(res); // Free memory on failure
        return CLIENT_CONNECT_ERROR;
    }

    if (res != NULL) {
        freeaddrinfo(res);
    }

    return sock;
}

void get_strings(char buffer[], int n)
{

    char *c;
    int   i;
    for (c = buffer, i = 0; i < n; i++, c++) {
        if (isprint(*c)) {
            putchar(*c);
        }
    }
}

/* Forward data between sockets */
void from_client(int client_sock, int server_sock)
{
    ssize_t n;

    // read data from input socket
    char buffer[BUF_SIZE];
    while ((n = recv(client_sock, buffer, BUF_SIZE, 0)) > 0) {
        // send data to output socket
        send(server_sock, buffer, n, 0);

        get_strings(buffer, n);
    }

    if (n < 0) {
        plog(LOG_ERR, "read: %m");
        exit(BROKEN_PIPE_ERROR);
    }

    // stop other processes from using the destination socket
    shutdown(server_sock, SHUT_RDWR);
    close(server_sock);

    // stop other processes from using the source socket
    shutdown(client_sock, SHUT_RDWR);
    close(client_sock);
}

/* Forward data between sockets */
void from_server(int server_sock, int client_sock)
{
    ssize_t n;

    // read data from input socket
    char buffer[BUF_SIZE];
    while ((n = recv(server_sock, buffer, BUF_SIZE, 0)) > 0) {
        // send data to output socket
        send(client_sock, buffer, n, 0);
    }

    if (n < 0) {
        plog(LOG_ERR, "read: %m");
        exit(BROKEN_PIPE_ERROR);
    }

    // stop other processes from using the destination socket
    shutdown(client_sock, SHUT_RDWR);
    close(client_sock);

    // stop other processes from using the source socket
    shutdown(server_sock, SHUT_RDWR);
    close(server_sock);
}
