//#define DEBUG_HERE

#include <dirent.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/http.h>
#include <event2/keyvalq_struct.h>
#include <event2/listener.h>
#include <event2/util.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <dbcache/generics.h>
#include <dbcache/httpd.h>
#include <dbcache/web.h>

typedef struct httd {
        struct event_base *base;
        web_s             *web;
} http_s;

// -------------------------------------------------------------
// Helper functions definitions
// -------------------------------------------------------------
static void do_term(int sig, short events, void *arg);
static void http_handler_cb(struct evhttp_request *req, void *arg);

// -------------------------------------------------------------
// Implementation functions
// -------------------------------------------------------------
void httpd_serve(const config_s *cfg)
{
        struct event_config        *evcfg  = 0;
        struct event_base          *base   = 0;
        struct evhttp              *evhttp = 0;
        struct evhttp_bound_socket *handle = 0;
        struct event               *term   = 0;
        web_s                      *web    = 0;
        int                         ret    = 0;

        error_if(signal(SIGPIPE, SIG_IGN) == SIG_ERR, error,
                 "creating signals....");
        setbuf(stdout, NULL);
        setbuf(stderr, NULL);

        evcfg = event_config_new();
        base  = event_base_new_with_config(evcfg);
        error_if(!base, error, "cannot create an event_base...");

        event_config_free(evcfg);
        evcfg = NULL;

        evhttp = evhttp_new(base);
        error_if(!evhttp, error, "cannot create evhttp....");

        // Valid methods: GET & POST
        evhttp_set_allowed_methods(evhttp, EVHTTP_REQ_GET | EVHTTP_REQ_POST |
                                                   EVHTTP_REQ_PUT |
                                                   EVHTTP_REQ_DELETE);

        web = web_new(cfg);
        error_if(NULL == web, error, DBC_ERR_NOMEM);

        /* The /dump URI will dump all requests to stdout and say 200 ok. */
        /* evhttp_set_cb(evhttp, "/dump", blackhole_cb, NULL); */
        evhttp_set_gencb(evhttp, http_handler_cb, web);

        // evhttp_set_max_body_size(http, o.max_body_size);
        handle = evhttp_bind_socket_with_handle(evhttp, cfg->web.listen_addr,
                                                cfg->web.port);
        error_if(!handle, error, "caould not bind %s:%d...",
                 cfg->web.listen_addr, cfg->web.port);

        http_s http = { .base = base, .web = web };
        term        = evsignal_new(base, SIGINT, do_term, &http);
        error_if(!term, error, "creating term signal...");

        ret = event_add(term, NULL);
        error_if(ret, error, "adding signal event...");

        event_base_dispatch(base);

error:
        if (evcfg) event_config_free(evcfg);
        if (evhttp) evhttp_free(evhttp);
        if (term) event_free(term);
        if (base) event_base_free(base);
        if (web) web_free(web);

        libevent_global_shutdown();
        return;
}
// -----------------------------------------------------------------------
// Helper functions
// -----------------------------------------------------------------------
static void do_term(int sig, short events, void *arg)
{
        (void)events;

        http_s *http = arg;
        event_base_loopbreak(http->base);
        web_free(http->web);

        fprintf(stderr, "Got %i, Terminating\n", sig);
}

/* This callback gets invoked when we get any http request that doesn't match
 * any other callback.  Like any evhttp server callback, it has a simple job:
 * it must eventually call evhttp_send_error() or evhttp_send_reply().
 */
static void http_handler_cb(struct evhttp_request *req, void *arg)
{
        struct evhttp_uri *decoded = NULL;
        const char        *path;
        char              *decoded_path = 0;
        web_s             *web          = arg;

        const char *uri = evhttp_request_get_uri(req);
        /* size_t len = 0; */

        debug("Got a request for <%s>\n", uri);

        /* Decode the URI */
        decoded = evhttp_uri_parse(uri);
        if (!decoded) {
                debug("It's not a good URI. Sending BADREQUEST\n");
                evhttp_send_error(req, HTTP_BADREQUEST, 0);
                return;
        }

        /* Let's see what path the user asked for. */
        path = evhttp_uri_get_path(decoded);
        error_if(!path, error, "empty path");

        /* We need to decode it, to see what path the user really wanted. */
        decoded_path = evhttp_uridecode(path, 0, NULL);
        error_if(decoded_path == NULL, error, "cannot decode path: %s", path);

        /* Don't allow any ".."s in the path, to avoid exposing stuff outside
         * of the docroot.  This test is both overzealous and underzealous:
         * it forbids aceptable paths like "/this/one..here", but it doesn't
         * do anything to prevent symlink following." */
        error_if(strstr(decoded_path, ".."), error,
                 "no '..' allowed in path: %s", decoded_path);

        // Do not allow .lua extension, ...
        error_if(strstr(decoded_path, ".lua"), error,
                 "no '.lua' allowed in path: %s", decoded_path);

        bool ok = web_request(web, decoded_path, req);
        error_if(!ok, error, "cannot proccess request: %s", decoded_path);

        goto done;

error:
        evhttp_send_error(req, HTTP_NOTFOUND, NULL);

done:
        if (decoded) evhttp_uri_free(decoded);

        if (decoded_path) free(decoded_path);
}
