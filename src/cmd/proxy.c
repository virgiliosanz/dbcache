#include <arpa/inet.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/listener.h>
#include <signal.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <core/dbg.h>
#include <dbcache/proxy.h>
#include <dbcache/sds.h>

#define LISTEN_PORT 15210
#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 1521

struct client {
    struct bufferevent *client_bev;
    struct bufferevent *server_bev;
};

struct event_base     *base;
struct evconnlistener *listener;

void read_cb(struct bufferevent *bev, void *ctx)
{
    struct client *client = (struct client *)ctx;
    char           buffer[4096];
    size_t         n;

    if (bev == client->client_bev) {
        printf("Data from client\n");
        while ((n = bufferevent_read(bev, buffer, sizeof(buffer))) > 0) {
            bufferevent_write(client->server_bev, buffer, n);
        }
    } else {
        printf("Data from server\n");
        while ((n = bufferevent_read(bev, buffer, sizeof(buffer))) > 0) {
            bufferevent_write(client->client_bev, buffer, n);
        }
    }
}

void event_cb(struct bufferevent *bev, short events, void *ctx)
{
    struct client *client = (struct client *)ctx;

    if (events & BEV_EVENT_ERROR) {
        log_err("Error in buffer event");
    }
    if (events & (BEV_EVENT_EOF | BEV_EVENT_ERROR)) {
        // Free the bufferevent structures
        bufferevent_free(client->client_bev);
        bufferevent_free(client->server_bev);
        free(client);
    }
}

void accept_cb(struct evconnlistener *listener,
               evutil_socket_t        fd,
               struct sockaddr       *addr,
               int                    len,
               void                  *ptr)
{
    struct sockaddr_in server_addr;
    struct client     *client = malloc(sizeof(struct client));

    client->client_bev =
        bufferevent_socket_new(base, fd, BEV_OPT_CLOSE_ON_FREE);
    client->server_bev =
        bufferevent_socket_new(base, -1, BEV_OPT_CLOSE_ON_FREE);

    bufferevent_setcb(client->client_bev, read_cb, NULL, event_cb, client);
    bufferevent_setcb(client->server_bev, read_cb, NULL, event_cb, client);

    bufferevent_enable(client->client_bev, EV_READ | EV_WRITE);
    bufferevent_enable(client->server_bev, EV_READ | EV_WRITE);

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(SERVER_IP);
    server_addr.sin_port        = htons(SERVER_PORT);

    bufferevent_socket_connect(client->server_bev,
                               (struct sockaddr *)&server_addr,
                               sizeof(server_addr));
}

void signal_cb(evutil_socket_t sig, short events, void *user_data)
{
    struct event_base *base  = user_data;
    struct timeval     delay = {2, 0};

    log_info("Caught an interrupt signal; exiting cleanly in two seconds.");

    // Free the evconnlistener to stop accepting new connections
    evconnlistener_free(listener);
    // Exit the event loop after a delay to ensure clean shutdown
    event_base_loopexit(base, &delay);
}

/* bool proxy_serve(config_t *cfg) */
int main(void)
{
    struct sockaddr_in sin;
    struct event      *signal_event;

    base = event_base_new();
    check(base, "cannot create event");

    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    sin.sin_port        = htons(LISTEN_PORT);

    listener =
        evconnlistener_new_bind(base,
                                accept_cb,
                                NULL,
                                LEV_OPT_CLOSE_ON_FREE | LEV_OPT_REUSEABLE,
                                -1,
                                (struct sockaddr *)&sin,
                                sizeof(sin));
    check(listener, "Cannot bind callback to event");

    // Add signals to die gracefully
    signal_event = evsignal_new(base, SIGINT, signal_cb, (void *)base);
    event_add(signal_event, NULL);
    signal_event = evsignal_new(base, SIGTERM, signal_cb, (void *)base);

    // Run the event loop
    event_base_dispatch(base);

    // Clean up signal event and event base
    event_free(signal_event);
    event_base_free(base);

    return 0;

error:
    return 1;
}
