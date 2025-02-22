#include <arpa/inet.h>
#include <core/macros.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/listener.h>
#include <netinet/in.h>
#include <signal.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <core/dbg.h>
#include <core/sds.h>
#include <dbcache/config.h>
#include <dbcache/db/common.h>
#include <dbcache/proxy.h>

static int g_connections = 0;

static void accept_cb(struct evconnlistener *listener,
                      evutil_socket_t        fd,
                      struct sockaddr       *addr,
                      int                    len,
                      void                  *ptr);
static void client_read_cb(struct bufferevent *bev, void *ctx);
static void server_read_cb(struct bufferevent *bev, void *ctx);

static void client_event_cb(struct bufferevent *bev, short events, void *ctx);
static void server_event_cb(struct bufferevent *bev, short events, void *ctx);

static void signal_cb(evutil_socket_t sig, short events, void *user_data);
static void get_ip_and_port(struct sockaddr *sa, char *ip_str, int *port);

bool proxy_serve(void)
{
    struct sockaddr_in     sin;
    struct event          *signal_event;
    struct evconnlistener *listener;
    struct event_base     *base;

    config_t *cfg = theConfig();
    error_if(cfg == NULL, error, "Configuration is empty!!!");

    base = event_base_new();
    error_if(base == NULL, error, "cannot create event base");

    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    sin.sin_port        = htons(cfg->proxy.listen_port);

    listener =
        evconnlistener_new_bind(base,
                                accept_cb,
                                NULL,
                                LEV_OPT_CLOSE_ON_FREE | LEV_OPT_REUSEABLE,
                                -1,
                                (struct sockaddr *)&sin,
                                sizeof(sin));
    error_if(listener == NULL, error, "Cannot bind callback to event");

    // Add signals to die gracefully
    signal_event = evsignal_new(base, SIGINT, signal_cb, (void *)base);
    event_add(signal_event, NULL);
    signal_event = evsignal_new(base, SIGTERM, signal_cb, (void *)base);
    event_add(signal_event, NULL);

    // Run the event loop
    event_base_dispatch(base);

    // Clean up listener, signal event and event base
    evconnlistener_free(listener);
    event_free(signal_event);
    event_base_free(base);

    return true;

error:
    return false;
}

/******************************
 * static utility functions
 */

static void client_event_cb(struct bufferevent *bev, short events, void *ctx)
{
    if (events & BEV_EVENT_ERROR) {
        error("Error in buffer event");
    }
    if (events & (BEV_EVENT_EOF | BEV_EVENT_ERROR)) {
        // free connection
        if (g_connections > 0) {
            db_protocol_t *dbp = ctx;
            info("Drop connection %d from %s on port %d",
                 dbp->conn_id,
                 dbp->client_ip,
                 dbp->client_port);

            db_protocol_free(dbp);
            g_connections--;
        }

        // Free the bufferevent structures
        //  https://stackoverflow.com/questions/31688709/knowing-all-callbacks-have-run-with-libevent-and-bufferevent-free
        bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
        bufferevent_free(bev);
    }
}

static void server_event_cb(struct bufferevent *bev, short events, void *ctx)
{
    UNUSED(ctx);
    if (events & BEV_EVENT_ERROR) {
        error("Error in buffer event");
    }
    if (events & (BEV_EVENT_EOF | BEV_EVENT_ERROR)) {
        info("Closing connection to server");
        // Free the bufferevent structures
        //  https://stackoverflow.com/questions/31688709/knowing-all-callbacks-have-run-with-libevent-and-bufferevent-free
        bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
        bufferevent_free(bev);
    }
}

static void client_read_cb(struct bufferevent *bev, void *ctx)
{
    db_protocol_t *dbp = ctx;
    char           buffer[PROXY_BUFFER_SIZE + 1];
    size_t         n;
    while ((n = bufferevent_read(bev, buffer, PROXY_BUFFER_SIZE)) > 0) {
        // trace("conn_id %d: reading %zu bytes from client", dbp->conn_id, n);
        dbp->client_req(dbp, buffer, n);
    }
}

static void server_read_cb(struct bufferevent *bev, void *ctx)
{
    db_protocol_t *dbp = ctx;
    char           buffer[PROXY_BUFFER_SIZE + 1];
    size_t         n;
    while ((n = bufferevent_read(bev, buffer, PROXY_BUFFER_SIZE)) > 0) {
        // trace("conn_id %d: reading %zu bytes from client", dbp->conn_id, n);
        dbp->server_req(dbp, buffer, n);
    }
}

static void accept_cb(struct evconnlistener *listener,
                      evutil_socket_t        fd,
                      struct sockaddr       *addr,
                      int                    len,
                      void                  *ptr)
{
    UNUSED(len);
    UNUSED(ptr);

    config_t *cfg = theConfig();
    error_if(cfg == NULL, error, "error getting config object");

    // Buffer events for client and server socket
    struct event_base *base = evconnlistener_get_base(listener);

    struct bufferevent *client_bev =
        bufferevent_socket_new(base, fd, BEV_OPT_CLOSE_ON_FREE);
    error_if(client_bev == NULL, error, "Cannot create client buffer event");

    struct bufferevent *server_bev =
        bufferevent_socket_new(base, -1, BEV_OPT_CLOSE_ON_FREE);
    error_if(server_bev == NULL, error, "Cannot create server buffer event");

    // Creating new session with protocol for db
    g_connections++;
    db_protocol_t *dbp =
        db_protocol_new(g_connections, cfg, client_bev, server_bev);
    error_if(dbp == NULL, error, "creating protocol structure");

    get_ip_and_port(addr, dbp->client_ip, &dbp->client_port);
    info("connection %d: from %s on port %d",
         dbp->conn_id,
         dbp->client_ip,
         dbp->client_port);

    // Define callbacks
    bufferevent_setcb(client_bev, client_read_cb, NULL, client_event_cb, dbp);
    bufferevent_enable(client_bev, EV_READ | EV_WRITE);

    bufferevent_setcb(server_bev, server_read_cb, NULL, server_event_cb, dbp);
    bufferevent_enable(server_bev, EV_READ | EV_WRITE);

    // Connecting to server
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(cfg->proxy.remote_host);
    server_addr.sin_port        = htons(cfg->proxy.remote_port);
    bufferevent_socket_connect(
        server_bev, (struct sockaddr *)&server_addr, sizeof(server_addr));

    // All done
    info("New connection %d created!", dbp->conn_id);

error:
    return;
}

void signal_cb(evutil_socket_t sig, short events, void *user_data)
{
    UNUSED(sig);
    UNUSED(events);

    int                seconds = 1;
    struct event_base *base    = user_data;
    struct timeval     delay   = {seconds, 0};

    info("Caught an interrupt signal; exiting cleanly in %d seconds.", seconds);

    event_base_loopexit(base, &delay);
}

static void get_ip_and_port(struct sockaddr *sa, char *ip_str, int *port)
{
    if (sa->sa_family == AF_INET) {
        // IPv4
        struct sockaddr_in *sa_in = (struct sockaddr_in *)sa;
        inet_ntop(AF_INET, &(sa_in->sin_addr), ip_str, INET6_ADDRSTRLEN);
        *port = ntohs(sa_in->sin_port);
    } else if (sa->sa_family == AF_INET6) {
        // IPv6
        struct sockaddr_in6 *sa_in6 = (struct sockaddr_in6 *)sa;
        inet_ntop(AF_INET6, &(sa_in6->sin6_addr), ip_str, INET6_ADDRSTRLEN);
        *port = ntohs(sa_in6->sin6_port);
    } else {
        ip_str = strcpy(ip_str, "Unknow AF");
        *port  = -1;
    }
}
