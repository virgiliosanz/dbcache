// #define DEBUG_HERE

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <event2/buffer.h>
#include <event2/http.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/memory.h>

#include <common/generics.h>
#include <common/lua.h>
#include <common/redis.h>

#include <proxy/cache.h>
#include <proxy/monitor.h>

#include <web/web.h>

static const char *methods[] = {
        "GET",     "POST",  "HEAD",    "PUT",   "DELETE",
        "OPTIONS", "TRACE", "CONNECT", "PATCH", "Unknown",
};

static const struct table_entry {
        const char *extension;
        const char *content_type;
} content_type_table[] = {
        { "js", "text/javascript" },  { "css", "text/css" },
        { "png", "image/png" },       { "jpeg", "image/jpeg" },
        { "gif", "image/gif" },       { "jpg", "image/jpeg" },
        { "html", "text/html" },      { "txt", "text/plain" },
        { "pdf", "application/pdf" }, { NULL, NULL },
};

// -------------------------------------------------------------
// Helper functions definitions
// -------------------------------------------------------------
static const char *content_type(const char *path);
static const char *get_method(const enum evhttp_cmd_type type);
static bool        http_sendfile(web_s *web, const char *path,
                                 struct evhttp_request *req);

// ------------------------------------------------------------
// Implementation functions
// ------------------------------------------------------------
web_s *web_new(const config_s *cfg)
{
        web_s        *web   = 0;
        redisContext *redis = 0;
        error_if(NULL == cfg, error, DBC_ERR_NULL_PTR);

        redis = redis_alloc(&cfg->redis);
        error_if(NULL == redis, error, DBC_ERR_NOMEM);

        web = ALLOC_INIT(web_s, { .web_cfg = &cfg->web, .redis = redis });
        error_if(NULL == web, error, DBC_ERR_NOMEM);

        web->L       = lua_new_state();
        web->session = lua_web_session_alloc();
        error_if(!web->session, error, DBC_ERR_NOMEM);

        // If we are in debug mode reload scripts on each request....
        // If not just once...
        // when you want to activate it have a look at web_request before
#ifdef NDEBUG
        lua_load_webentry(web->L, web->web_cfg->lua_index);
#endif

        return web;

error:
        web_free(web);
        return NULL;
}

void web_free(web_s *web)
{
        error_if(NULL == web, error, DBC_ERR_NULL_PTR);

        redisFree(web->redis);
        lua_close(web->L);
        lua_web_session_free(web->session);

        ALLOC_FREE(web);

error:
        return;
}

bool web_request(web_s *web, const char *path, struct evhttp_request *req)
{
        error_if(NULL == web, error, DBC_ERR_NULL_PTR);
        error_if(NULL == path, error, DBC_ERR_NULL_PTR);
        error_if(NULL == req, error, DBC_ERR_NULL_PTR);

        // First we try in the filesystem only if req is a GET, if file related
        // to the http path is found then pass the request to lua. Similar to
        // the try method in nginx...
        enum evhttp_cmd_type type = evhttp_request_get_command(req);
        if (EVHTTP_REQ_GET == type && http_sendfile(web, path, req)) {
                return true;
        }

        debug("calling lua index...");
        lua_load_webentry(web->L, web->web_cfg->lua_index);

        return lua_http_request(web, req, get_method(type), path);

error:
        return false;
}

// ------------------------------------------------------------
// Helper functions
// ------------------------------------------------------------
static bool http_sendfile(web_s *web, const char *path,
                          struct evhttp_request *req)
{
        struct evbuffer *evb                      = 0;
        char             whole_path[MAX_URL_PATH] = { 0 };
        struct stat      st;
        int              fd = -1;

        /* This holds the content we're sending. */
        evb = evbuffer_new();

        /* len = strlen(decoded_path) + strlen(h->web_cfg->docroot) + 2; */
        evutil_snprintf(whole_path, MAX_URL_PATH, "%s/%s",
                        web->web_cfg->docroot, path);
        debug("whole path: %s", whole_path);

        if (stat(whole_path, &st) < 0) {
                return 0;
        }

        // Si es un directorio no hacemos nada
        if (S_ISDIR(st.st_mode)) {
                return 0;
        }

        /* Otherwise it's a file; add it to the buffer to get
         * sent via sendfile */
        fd = open(whole_path, O_RDONLY);
        error_if(fd < 0, error, "cannot open file: %s", whole_path);

        /* Make sure the length still matches, now that we
         * opened the file :/ */
        int stat = fstat(fd, &st);
        error_if(stat < 0, error, "cannot stat file: %s", whole_path);

        const char *type = content_type(whole_path);

        evhttp_add_header(evhttp_request_get_output_headers(req),
                          "Content-Type", type);
        evbuffer_add_file(evb, fd, 0, st.st_size);
        evhttp_send_reply(req, 200, "OK", evb);

        evbuffer_free(evb);

        return true;

error:
        if (fd >= 0) close(fd);

        if (evb) evbuffer_free(evb);

        return false;
}

static const char *content_type(const char *path)
{
        const char               *last_period, *extension;
        const struct table_entry *ent;

        last_period = strrchr(path, '.');
        if (!last_period || strchr(last_period, '/'))
                goto not_found; /* no exension */

        extension = last_period + 1;
        for (ent = &content_type_table[0]; ent->extension; ++ent) {
                if (!evutil_ascii_strcasecmp(ent->extension, extension))
                        return ent->content_type;
        }

not_found:
        return "application/misc";
}

static const char *get_method(const enum evhttp_cmd_type type)
{
        const char *method;

        switch (type) {
        case EVHTTP_REQ_GET:
                method = methods[0];
                break;
        case EVHTTP_REQ_POST:
                method = methods[1];
                break;
        case EVHTTP_REQ_HEAD:
                method = methods[2];
                break;
        case EVHTTP_REQ_PUT:
                method = methods[3];
                break;
        case EVHTTP_REQ_DELETE:
                method = methods[4];
                break;
        case EVHTTP_REQ_OPTIONS:
                method = methods[5];
                break;
        case EVHTTP_REQ_TRACE:
                method = methods[6];
                break;
        case EVHTTP_REQ_CONNECT:
                method = methods[7];
                break;
        case EVHTTP_REQ_PATCH:
                method = methods[8];
                break;
        default:
                method = methods[9];
                break;
        }

        return method;
}
