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
#include <dbcache/config.h>
#include <dbcache/db.h>
#include <dbcache/proxy.h>
#include <dbcache/sds.h>

static struct event_base     *g_base;
static struct evconnlistener *g_listener;
static int                    g_connections = 0;

static void accept_cb(struct evconnlistener *listener,
                      evutil_socket_t        fd,
                      struct sockaddr       *addr,
                      int                    len,
                      void                  *ptr);
static void read_cb(struct bufferevent *bev, void *ctx);
static void signal_cb(evutil_socket_t sig, short events, void *user_data);
static void
get_ip_and_port(struct sockaddr *sa, char *ip_str, size_t maxlen, int *port);

bool proxy_serve(void)
{
    struct sockaddr_in sin;
    struct event      *signal_event;

    config_t *cfg = theConfig();
    check(cfg, "Configuration is empty!!!");

    g_base = event_base_new();
    check(g_base, "cannot create event");

    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    sin.sin_port        = htons(cfg->proxy.listen_port);

    g_listener =
        evconnlistener_new_bind(g_base,
                                accept_cb,
                                NULL,
                                LEV_OPT_CLOSE_ON_FREE | LEV_OPT_REUSEABLE,
                                -1,
                                (struct sockaddr *)&sin,
                                sizeof(sin));
    check(g_listener, "Cannot bind callback to event");

    // Add signals to die gracefully
    signal_event = evsignal_new(g_base, SIGINT, signal_cb, (void *)g_base);
    event_add(signal_event, NULL);
    signal_event = evsignal_new(g_base, SIGTERM, signal_cb, (void *)g_base);
    event_add(signal_event, NULL);

    // Run the event loop
    event_base_dispatch(g_base);

    // Clean up signal event and event base
    event_free(signal_event);
    event_base_free(g_base);

    return true;

error:
    return false;
}

/******************************
 * static utility functions
 */
static void event_cb(struct bufferevent *bev, short events, void *ctx)
{
    UNUSED(bev);

    db_protocol_t *dbp = ctx;

    if (events & BEV_EVENT_ERROR) {
        log_err("Error in buffer event");
    }
    if (events & (BEV_EVENT_EOF | BEV_EVENT_ERROR)) {
        // Free the bufferevent structures
        log_info("Drop connection %d from %s on port %d",
                 dbp->conn_id,
                 dbp->client_ip,
                 dbp->client_port);

        debug("Cleaning buffer events");
        bufferevent_free(dbp->client_bev);
        bufferevent_free(dbp->server_bev);

        debug("Cleaning protocol data");
        db_protocol_free(dbp);

        g_connections--;
    }
}

static void read_cb(struct bufferevent *bev, void *ctx)
{
    db_protocol_t *dbp = ctx;
    char           buffer[PROXY_BUFFER_SIZE + 1];
    size_t         n;

    if (bev == dbp->client_bev) {
        while ((n = bufferevent_read(bev, buffer, sizeof(buffer))) > 0) {
            debug("conn_id %d: reading %zu bytes from client", dbp->conn_id, n);
            dbp->client_req(dbp, buffer, n);
        }
    } else {
        while ((n = bufferevent_read(bev, buffer, sizeof(buffer))) > 0) {
            debug("conn_id %d: reading %zu bytes from server", dbp->conn_id, n);
            dbp->server_req(dbp, buffer, n);
        }
    }
}

static void accept_cb(struct evconnlistener *listener,
                      evutil_socket_t        fd,
                      struct sockaddr       *addr,
                      int                    len,
                      void                  *ptr)
{
    UNUSED(listener);
    UNUSED(len);
    UNUSED(ptr);

    struct sockaddr_in server_addr;
    config_t          *cfg = theConfig();
    check(cfg, "error getting config object");

    struct bufferevent *client_bev =
        bufferevent_socket_new(g_base, fd, BEV_OPT_CLOSE_ON_FREE);
    check(client_bev, "Cannot create client buffer event");

    struct bufferevent *server_bev =
        bufferevent_socket_new(g_base, -1, BEV_OPT_CLOSE_ON_FREE);
    check(server_bev, "Cannot create server buffer event");

    g_connections++;

    debug("New connection: %d - creating protocol data", g_connections);
    db_protocol_t *dbp =
        db_protocol_new(g_connections, cfg, client_bev, server_bev);
    check(dbp, "connection %d: Cannot create protocol data", dbp->conn_id);

    get_ip_and_port(addr, dbp->client_ip, INET6_ADDRSTRLEN, &dbp->client_port);
    log_info("connection %d: from %s on port %d",
             dbp->conn_id,
             dbp->client_ip,
             dbp->client_port);

    bufferevent_setcb(dbp->client_bev, read_cb, NULL, event_cb, dbp);
    bufferevent_enable(dbp->client_bev, EV_READ | EV_WRITE);

    bufferevent_setcb(dbp->server_bev, read_cb, NULL, event_cb, dbp);
    bufferevent_enable(dbp->server_bev, EV_READ | EV_WRITE);

    debug("connrction %d: new server socket connection", dbp->conn_id);
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(cfg->proxy.remote_host);
    server_addr.sin_port        = htons(cfg->proxy.remote_port);
    bufferevent_socket_connect(
        dbp->server_bev, (struct sockaddr *)&server_addr, sizeof(server_addr));

    log_info("New connection %d created!", dbp->conn_id);

error:
    return;
}

void signal_cb(evutil_socket_t sig, short events, void *user_data)
{
    UNUSED(sig);
    UNUSED(events);

    struct event_base *base  = user_data;
    struct timeval     delay = {1, 0};

    log_info("Caught an interrupt signal; exiting cleanly in two seconds.");

    debug("Free the evconnlistener to stop accepting new connections");
    evconnlistener_free(g_listener);

    debug("Exit the event loop after a delay to ensure clean shutdown");
    event_base_loopexit(base, &delay);
}

static void
get_ip_and_port(struct sockaddr *sa, char *ip_str, size_t maxlen, int *port)
{
    if (sa->sa_family == AF_INET) {
        // IPv4
        struct sockaddr_in *sa_in = (struct sockaddr_in *)sa;
        inet_ntop(AF_INET, &(sa_in->sin_addr), ip_str, maxlen);
        *port = ntohs(sa_in->sin_port);
    } else if (sa->sa_family == AF_INET6) {
        // IPv6
        struct sockaddr_in6 *sa_in6 = (struct sockaddr_in6 *)sa;
        inet_ntop(AF_INET6, &(sa_in6->sin6_addr), ip_str, maxlen);
        *port = ntohs(sa_in6->sin6_port);
    } else {
        ip_str = strcpy(ip_str, "Unknow AF");
        *port  = -1;
    }
}
