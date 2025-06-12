// #define DEBUG_HERE

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <event2/event.h>
#include <event2/listener.h>
#include <event2/thread.h>

#include "config.h"
#include "db.h"
#include "dbg.h"
#include "macros.h"
#include "proxy.h"
#include "redis.h"

static void _accept_cb(struct evconnlistener *listener, evutil_socket_t fd,
                       struct sockaddr *addr, int len, void *ptr);
static void _client_read_cb(struct bufferevent *bev, void *ctx);
static void _server_read_cb(struct bufferevent *bev, void *ctx);

static void _client_event_cb(struct bufferevent *bev, short events, void *ctx);
static void _server_event_cb(struct bufferevent *bev, short events, void *ctx);

static void _signal_cb(evutil_socket_t sig, short events, void *user_data);
static void _free_dbp(void *ctx);

void proxy_serve(config_s *cfg)
{
        struct sockaddr_in     sock;
        struct event          *sigint;
        struct event          *sigterm;
        struct evconnlistener *listener;
        struct event_base     *base;

        error_if(cfg == NULL, error, DBC_ERR_NOMEM);

        base = event_base_new();
        error_if(base == NULL, error, "cannot create event base");

        evthread_use_pthreads();
        // On Windows use:
        //  evthread_use_windows_threads()

        proxy_s proxy = { .last_conn = 0, .cfg = cfg, .evbase = base };

        proxy.r = redis_async_alloc(&cfg->redis, base);
        error_if(proxy.r == NULL, error, "cannot create redis connection");

        memset(&sock, 0, sizeof(sock));
        sock.sin_family      = AF_INET;
        sock.sin_addr.s_addr = htonl(INADDR_ANY);
        sock.sin_port        = htons(cfg->proxy.listen_port);

        listener = evconnlistener_new_bind(
                base, _accept_cb, (void *)&proxy,
                LEV_OPT_CLOSE_ON_FREE | LEV_OPT_REUSEABLE, -1,
                (struct sockaddr *)&sock, sizeof(sock));
        error_if(listener == NULL, error, "Cannot bind callback to event");

        // TODO: Crear otro listener en otro puerto para reload callbacks

        //  Add signals to die gracefully
        sigint = evsignal_new(base, SIGINT, _signal_cb, (void *)base);
        event_add(sigint, NULL);

        sigterm = evsignal_new(base, SIGTERM, _signal_cb, (void *)base);
        event_add(sigterm, NULL);

        // Run the event loop
        event_base_dispatch(base);

        // Clean up listener, signal event and event base
        evconnlistener_free(listener);
        event_free(sigint);
        event_free(sigterm);
        event_base_free(base);

        redis_async_free(proxy.r);

        libevent_global_shutdown();

error:
        return;
}

/******************************
 * static utility functions
 */
static void _accept_cb(struct evconnlistener *listener, evutil_socket_t fd,
                       struct sockaddr *addr, int len, void *ptr)
{
        UNUSED(len);

        proxy_s *proxy = ptr;
        error_if(proxy == NULL, error, DBC_ERR_NULL_PTR);

        // Buffer events for client and server socket
        struct event_base *base = evconnlistener_get_base(listener);

        struct bufferevent *client_bev =
                bufferevent_socket_new(base, fd, BEV_OPT_CLOSE_ON_FREE);
        error_if(client_bev == NULL, error,
                 "Cannot create client buffer event");

        struct bufferevent *server_bev =
                bufferevent_socket_new(base, -1, BEV_OPT_CLOSE_ON_FREE);
        error_if(server_bev == NULL, error,
                 "Cannot create server buffer event");

        // Creating new session with protocol for db
        struct sockaddr_in *addr_in = (struct sockaddr_in *)addr;
        char                ip_addr[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &(addr_in->sin_addr), ip_addr, INET_ADDRSTRLEN);

        proxy->last_conn++;
        db_s *db = db_new(proxy, ip_addr, client_bev, server_bev);
        error_if(db == NULL, error, "creating protocol structure");

        // Define callbacks
        bufferevent_setcb(client_bev, _client_read_cb, 0, _client_event_cb, db);
        bufferevent_enable(client_bev, EV_READ | EV_WRITE);

        bufferevent_setcb(server_bev, _server_read_cb, 0, _server_event_cb, db);
        bufferevent_enable(server_bev, EV_READ | EV_WRITE);

        // Connecting to server
        struct sockaddr_in server_addr;
        memset(&server_addr, 0, sizeof(server_addr));
        server_addr.sin_family      = AF_INET;
        server_addr.sin_addr.s_addr = inet_addr(proxy->cfg->proxy.remote_host);
        server_addr.sin_port        = htons(proxy->cfg->proxy.remote_port);
        bufferevent_socket_connect(server_bev, (struct sockaddr *)&server_addr,
                                   sizeof(server_addr));

        monitor_connection_opened(db->r, ip_addr);
        debug("New connection %zu (%s) created!", proxy->last_conn, ip_addr);

error:
        return;
}
/*
static void _client_read_cb(struct bufferevent *bev, void *ctx)
{
        db_s  *db = ctx;
        char   buffer[PROXY_BUFFER_SIZE + 1];
        size_t n;

        while ((n = bufferevent_read(bev, buffer, PROXY_BUFFER_SIZE)) > 0) {
                debug("conn_id %d: reading %zu bytes from client",
                      db->net.conn_id, n);
                db->impl.client_req(db, buffer, n);
        }
}
*/

static void _client_read_cb(struct bufferevent *bev, void *ctx)
{
        db_s            *db    = ctx;
        struct evbuffer *input = bufferevent_get_input(bev);

        while (1) {
                size_t buflen = evbuffer_get_length(input);
                if (buflen == 0) break;

                const uint8_t *data = evbuffer_pullup(input, -1);

                /* If using db framming
                size_t msglen = db->impl.client_message_len(db, data, buflen);
                if (msglen == 0) break; // No hay mensaje completo
								*/

                db->impl.client_req(db, (const char *)data, buflen);
                evbuffer_drain(input, buflen);

                /* If using db framming
                bufferevent_write(db->net.server_bev, data, msglen);
                evbuffer_drain(input, msglen);
                */
        }
}

static void _client_event_cb(struct bufferevent *bev, short events, void *ctx)
{
        if (events & BEV_EVENT_CONNECTED) {
                debug("Connected from client: Ok!");
                return;

        } else if (events & BEV_EVENT_ERROR) {
                warn("Error in buffer event");
                _free_dbp(ctx);
                // Free the bufferevent structures
                //  https://stackoverflow.com/questions/31688709/knowing-all-callbacks-have-run-with-libevent-and-bufferevent-free
                bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
                bufferevent_free(bev);

        } else if (events & BEV_EVENT_EOF) {
                debug("Closing connection to client");
                _free_dbp(ctx);

                // Free the bufferevent structures
                //  https://stackoverflow.com/questions/31688709/knowing-all-callbacks-have-run-with-libevent-and-bufferevent-free
                bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
                bufferevent_free(bev);
        }
}

/*
static void _server_read_cb(struct bufferevent *bev, void *ctx)
{
        db_s  *db = ctx;
        char   buffer[PROXY_BUFFER_SIZE + 1];
        size_t n;
        while ((n = bufferevent_read(bev, buffer, PROXY_BUFFER_SIZE)) > 0) {
                debug("conn_id %d: reading %zu bytes from client",
                      db->net.conn_id, n);
                db->impl.server_req(db, buffer, n);
        }
}
*/

static void _server_read_cb(struct bufferevent *bev, void *ctx)
{
        db_s            *db    = ctx;
        struct evbuffer *input = bufferevent_get_input(bev);

        while (1) {
                size_t buflen = evbuffer_get_length(input);
                if (buflen == 0) break;

                const uint8_t *data = evbuffer_pullup(input, -1);

                /* if using db framing
                size_t msglen = db->impl.server_message_len(db, data, buflen);
                if (msglen == 0) break; // No hay mensaje completo
								*/

                db->impl.server_req(db, (const char *)data, buflen);
                evbuffer_drain(input, buflen);

                /* if using db framing
                bufferevent_write(db->net.client_bev, data, msglen);
                evbuffer_drain(input, msglen);
								*/
        }
}

static void _server_event_cb(struct bufferevent *bev, short events, void *ctx)
{
        UNUSED(ctx);
        if (events & BEV_EVENT_CONNECTED) {
                debug("Connected to server: Ok!");

        } else if (events & BEV_EVENT_ERROR) {
                // There is no way to fint if it was released, so....
                // free_dbp(ctx);
                error("DB Server down!!");
                bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
                bufferevent_free(bev);

        } else if (events & BEV_EVENT_EOF) {
                debug("Closing connection to server");
                // There is no way to fint if it was released, so....
                // free_dbp(ctx);

                // Free the bufferevent structures
                //  https://stackoverflow.com/questions/31688709/knowing-all-callbacks-have-run-with-libevent-and-bufferevent-free
                bufferevent_setcb(bev, NULL, NULL, NULL, NULL);
                bufferevent_free(bev);
        }
}

void _signal_cb(evutil_socket_t sig, short events, void *user_data)
{
        UNUSED(sig);
        UNUSED(events);

        int                seconds = 1;
        struct event_base *base    = user_data;
        struct timeval     delay   = { seconds, 0 };

        info("Caught an interrupt signal; exiting cleanly in %d seconds.",
             seconds);

        event_base_loopexit(base, &delay);
}

static void _free_dbp(void *ctx)
{
        db_s *db = ctx;
        if (!db) return;

        monitor_connection_closed(db->r, db->net.ip_addr);
        debug("Drop connection # %d (%s)", db->net.conn_id, db->net.ip_addr);

        db_free(db);
}
