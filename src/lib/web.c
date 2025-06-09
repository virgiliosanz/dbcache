// #define DEBUG_HERE
#define _GNU_SOURCE

#include <time.h>

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <event2/buffer.h>
#include <event2/http.h>

#include <lualib.h>

#include "dbg.h"
#include "generics.h"
#include "lua.h"
#include "memory.h"
#include "redis.h"
#include "web.h"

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
static const char *_content_type(const char *path);
static const char *_get_method(const enum evhttp_cmd_type type);
static bool        _http_sendfile(web_s *web, const char *path,
                                  struct evhttp_request *req);
static void   _format_http_date(const time_t val, char *buf, const size_t len);
static time_t _parse_http_date(const char *date_str);

// ------------------------------------------------------------
// Implementation functions
// ------------------------------------------------------------
web_s *web_new(const config_s *cfg)
{
        web_s        *web = 0;
        redis_sync_s *r   = 0;
        error_if(NULL == cfg, error, DBC_ERR_NULL_PTR);

        r = redis_sync_alloc(&cfg->redis);
        error_if(NULL == r, error, DBC_ERR_NOMEM);

        web = ALLOC_INIT(web_s, { .cfg = cfg, .r = r });
        error_if(NULL == web, error, DBC_ERR_NOMEM);

        // If we are in debug mode reload scripts on each request....
        // If not just once...
        // when you want to activate it have a look at web_request before
#ifdef NDEBUG
        trace("calling lua_load_webentry");
        web->L = lua_new_state();
        lua_load_webentry(web->L, web->cfg->web.lua_index);
#endif

        return web;

error:
        web_free(web);
        return NULL;
}

void web_free(web_s *web)
{
        error_if(NULL == web, error, DBC_ERR_NULL_PTR);

        redis_sync_free(web->r);

#ifdef NDEBUG
        lua_close(web->L);
#endif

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
        if (EVHTTP_REQ_GET == type && _http_sendfile(web, path, req)) {
                return true;
        }

        debug("calling lua index...");

#ifndef NDEBUG
        debug("calling lua_load_webentry");
        web->L = lua_new_state();
        lua_load_webentry(web->L, web->cfg->web.lua_index);
#endif

        bool ret = lua_http_request(web, req, _get_method(type), path);

#ifndef NDEBUG
        lua_close(web->L);
#endif

        return ret;

error:
        return false;
}

// ------------------------------------------------------------
// Helper functions
// ------------------------------------------------------------
static bool _http_sendfile(web_s *web, const char *path,
                           struct evhttp_request *req)
{
        struct evbuffer *evb                      = 0;
        char             whole_path[MAX_URL_PATH] = { 0 };
        struct stat      st;
        int              fd = -1;

        error_if(!web, error, DBC_ERR_NULL_PTR);
        error_if(!path, error, DBC_ERR_NULL_PTR);
        error_if(!req, error, DBC_ERR_NULL_PTR);

        error_if(strstr(path, "..") != 0, error, "cannot use '..' in path");

        /* This holds the content we're sending. */
        evb = evbuffer_new();

        /* len = strlen(decoded_path) + strlen(h->web_cfg->docroot) + 2; */
        evutil_snprintf(whole_path, MAX_URL_PATH, "%s/%s",
                        web->cfg->web.docroot, path);
        debug("whole path: %s", whole_path);

        if (stat(whole_path, &st) < 0) {
                return 0;
        }

        // Si es un directorio no hacemos nada
        if (S_ISDIR(st.st_mode)) {
                return 0;
        }

        // Check modified-since for caching....
        // Obtener cabecera "If-Modified-Since" del cliente
        const char *if_modified = evhttp_find_header(
                evhttp_request_get_input_headers(req), "If-Modified-Since");
        if (if_modified) {
                time_t last_modified = _parse_http_date(if_modified);
                if (last_modified != (time_t)-1) {
                        // st.st_mtime es la hora de modificación del fichero
                        // Si el fichero no ha sido modificado desde la fecha que el cliente tiene, enviar 304
                        if (st.st_mtime <= last_modified) {
                                debug("Fichero no modificado desde %s. Enviando 304 Not Modified.",
                                      if_modified);
                                evhttp_send_reply(req, HTTP_NOTMODIFIED,
                                                  "Not Modified", NULL);
                                goto end;
                        }
                } else {
                        debug("No se pudo parsear la cabecera If-Modified-Since: %s",
                              if_modified);
                }
        }

        /* Otherwise it's a file; add it to the buffer to get
         * sent via sendfile */
        fd = open(whole_path, O_RDONLY);
        if (fd < 0) {
                error("cannot open file: %s", whole_path);
                evhttp_send_error(req, HTTP_INTERNAL, "Could not open file");
                goto end;
        }

        /* Make sure the length still matches, now that we
         * opened the file :/ */
        int stat = fstat(fd, &st);
        if (stat < 0) {
                error("cannot stat file: %s", whole_path);
                evhttp_send_error(req, HTTP_INTERNAL, "Could not open file");
                goto end;
        }
        evbuffer_add_file(evb, fd, 0, st.st_size);

        // Headers!
        struct evkeyvalq *headers = evhttp_request_get_output_headers(req);

        const char *type = _content_type(whole_path);
        evhttp_add_header(headers, "Content-Type", type);

        char last_modified_str[128];
        _format_http_date(st.st_mtime, last_modified_str,
                          sizeof(last_modified_str));
        evhttp_add_header(headers, "Last-Modified", last_modified_str);

        evhttp_add_header(headers, "Cache-Control", "public, max-age=3600");

        evhttp_send_reply(req, HTTP_OK, "OK", evb);

end:
        evbuffer_free(evb);

        return true;

error:
        if (fd >= 0) close(fd);

        if (evb) evbuffer_free(evb);

        return false;
}

static const char *_content_type(const char *path)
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

static const char *_get_method(const enum evhttp_cmd_type type)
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

// Formatea time_t a una cadena de fecha HTTP (RFC 1123)
void _format_http_date(const time_t val, char *buf, const size_t len)
{
        struct tm gmt;
        // gmtime_r es la versión segura para hilos, pero gmtime es suficiente para este ejemplo
        // si no se usan hilos explícitamente con este event_base.
        gmtime_r(
                &val,
                &gmt); // o gmtime(&val) y copiar el resultado si no hay gmtime_r
        strftime(buf, len, "%a, %d %b %Y %H:%M:%S GMT", &gmt);
}

// Parsea una cadena de fecha HTTP (RFC 1123) a time_t
// Nota: strptime puede no estar disponible en todos los compiladores (ej. MSVC).
// En esos casos, se necesitaría una implementación más robusta o una librería.
time_t _parse_http_date(const char *date_str)
{
        struct tm t;
        // RFC 1123: "Www, dd Mmm yyyy hh:mm:ss GMT"
        // Ej: "Sun, 06 Nov 1994 08:49:37 GMT"
        if (strptime(date_str, "%a, %d %b %Y %H:%M:%S GMT", &t) != NULL) {
                // mktime asume que struct tm está en tiempo local.
                // timegm convierte struct tm (asumiendo que está en UTC) a time_t.
                // timegm no es estándar POSIX, pero común en glibc y otros.
                // Si no está disponible timegm, se puede hacer un truco con tzset y mktime.

                // Preferido en sistemas que lo soportan (ej. Linux)
                return timegm(&t);
        }
        // Intentar con otros formatos comunes si es necesario (RFC 850, asctime())
        // Formato RFC 850: "Weekday, DD-Mon-YY HH:MM:SS GMT"
        // Ej: "Sunday, 06-Nov-94 08:49:37 GMT"
        else if (strptime(date_str, "%A, %d-%b-%y %H:%M:%S GMT", &t) != NULL)
        {
                return timegm(&t);
        }
        // Formato ANSI C's asctime(): "Www Mmm dd hh:mm:ss yyyy"
        // Ej: "Sun Nov  6 08:49:37 1994" (No tiene GMT explícito, se asume)
        else if (strptime(date_str, "%a %b %d %H:%M:%S %Y", &t) != NULL)
        {
                // Este formato no especifica GMT, pero If-Modified-Since debería estar en GMT
                // Asumimos que es GMT
                return timegm(&t);
        }
        return (time_t)-1; // Error al parsear
}
