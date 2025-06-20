#include <stdio.h>
#include <strings.h>

#include <ctype.h>
#include <stddef.h>
#include <string.h>

/*
* tristr utilizando una variante del algoritmo Boyer-Moore-Horspool
* insensible a mayúsculas/minúsculas.
*
* - Usa una tabla de saltos de 256 entradas para todos los caracteres posibles.
* - El algoritmo es O(N) promedio, O(N*M) peor caso, pero mucho más rápido en la práctica que el simple naive.
* - No usa memoria dinámica.
*/
char *strcasestr(const char *haystack, const char *needle)
{
        size_t nlen = strlen(needle);
        size_t hlen = strlen(haystack);

        if (nlen == 0) return (char *)haystack;
        if (nlen > hlen) return NULL;

        // Preprocesamiento: tabla de saltos
        size_t skip[256];
        for (size_t i = 0; i < 256; ++i)
                skip[i] = nlen;
        for (size_t i = 0; i < nlen - 1; ++i)
                skip[(unsigned char)tolower((unsigned char)needle[i])] =
                        nlen - i - 1;

        size_t i = 0;
        while (i <= hlen - nlen) {
                size_t j = nlen;
                while (j > 0 && tolower((unsigned char)haystack[i + j - 1]) ==
                                        tolower((unsigned char)needle[j - 1]))
                        --j;
                if (j == 0) return (char *)(haystack + i);
                i += skip[(unsigned char)tolower(
                        (unsigned char)haystack[i + nlen - 1])];
        }
        return NULL;
}

// Adelanto de estructuras
typedef struct State   State;
typedef struct Context Context;

// Interfaz de cada estado
struct State {
        void (*on_client_req)(Context *ctx, const char *sql);
        void (*on_server_req)(Context *ctx, const char *response);
        const char *name;
};

// Contexto que mantiene el estado actual (puedes añadir aquí más datos de sesión)
struct Context {
        State *previous;
        State *current;
};

// Prototipos de handlers para cada estado
void unknown_on_client(Context *ctx, const char *sql);
void unknown_on_server(Context *ctx, const char *response);
void select_on_client(Context *ctx, const char *sql);
void select_on_server(Context *ctx, const char *response);
void insert_on_client(Context *ctx, const char *sql);
void insert_on_server(Context *ctx, const char *response);
void update_on_client(Context *ctx, const char *sql);
void update_on_server(Context *ctx, const char *response);
void delete_on_client(Context *ctx, const char *sql);
void delete_on_server(Context *ctx, const char *response);
void alter_on_client(Context *ctx, const char *sql);
void alter_on_server(Context *ctx, const char *response);
void drop_on_client(Context *ctx, const char *sql);
void drop_on_server(Context *ctx, const char *response);
// ...otros estados

// Instancias de estados globales
State STATE_UNKNOWN = { unknown_on_client, unknown_on_server, "UNKNOWN" };
State STATE_SELECT  = { select_on_client, select_on_server, "SELECT" };
State STATE_INSERT  = { insert_on_client, insert_on_server, "INSERT" };
State STATE_UPDATE  = { update_on_client, update_on_server, "UPDATE" };
State STATE_DELETE  = { delete_on_client, delete_on_server, "DELETE" };
State STATE_ALTER   = { alter_on_client, alter_on_server, "ALTER" };
State STATE_DROP    = { drop_on_client, drop_on_server, "ALTER" };
// ...añade INSERT, UPDATE, etc.

State *states[] = { &STATE_UNKNOWN, &STATE_SELECT, &STATE_INSERT, &STATE_UPDATE,
                    &STATE_DELETE,  &STATE_ALTER,  &STATE_DROP,   NULL
};

// Parser simple para despachar estado según SQL
static void parse_sql(Context *ctx, const char *sql)
{
        ctx->previous = ctx->current;
        ctx->current  = &STATE_UNKNOWN;

        if (!sql) return;

        for (int i = 0; states[i] != NULL; i++) {
                if (strcasestr(sql, states[i]->name) != NULL) {
                        ctx->current = states[i];
                        return;
                }
        }
}

// Implementaciones
void unknown_on_client(Context *ctx, const char *sql)
{
        printf("[unknown] (%p) Cliente pide: %s\n", (void *)ctx,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void unknown_on_server(Context *ctx, const char *response)
{
        printf("[unknown] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}

void select_on_client(Context *ctx, const char *sql)
{
        printf("[select] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
        // Si quieres que no cambie de estado, no hagas nada aquí.
}
void select_on_server(Context *ctx, const char *response)
{
        printf("[select] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}
void insert_on_client(Context *ctx, const char *sql)
{
        printf("[insert] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void insert_on_server(Context *ctx, const char *response)
{
        printf("[insert] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}
void update_on_client(Context *ctx, const char *sql)
{
        printf("[update] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void update_on_server(Context *ctx, const char *response)
{
        printf("[update] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}
void delete_on_client(Context *ctx, const char *sql)
{
        printf("[delete] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void delete_on_server(Context *ctx, const char *response)
{
        printf("[delete] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}
void alter_on_client(Context *ctx, const char *sql)
{
        printf("[alter] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void alter_on_server(Context *ctx, const char *response)
{
        printf("[alter] (%p) Respuesta del servidor: %s\n",
               (void *)ctx->current, response ? response : "(null)");
}

void drop_on_client(Context *ctx, const char *sql)
{
        printf("[drop] (%p) Cliente pide: %s\n", (void *)ctx->current,
               sql ? sql : "(null)");
        parse_sql(ctx, sql);
}
void drop_on_server(Context *ctx, const char *response)
{
        printf("[drop] (%p) Respuesta del servidor: %s\n", (void *)ctx->current,
               response ? response : "(null)");
}

// main de ejemplo
int main(void)
{
        Context ctx = { .previous = &STATE_UNKNOWN, .current = &STATE_UNKNOWN };

        ctx.current->on_client_req(&ctx, "SELECT * FROM users");
        ctx.current->on_server_req(&ctx, "Resultado de SELECT");
        ctx.current->on_server_req(&ctx, "Más resultado, or que es largo");

        ctx.current->on_client_req(&ctx, "FOOBAR comando raro");
        ctx.current->on_server_req(&ctx, "Respuesta FOOBAR");

        ctx.current->on_client_req(&ctx, "insert into table values(1,5,6)");
        ctx.current->on_server_req(&ctx, "Respuesta del server para insert");

        ctx.current->on_client_req(&ctx, "delete from table where id = 5");
        ctx.current->on_server_req(&ctx, "Respuesta del server para delete");

        return 0;
}
