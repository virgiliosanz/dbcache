#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include <core/dbg.h>
#include <core/memory.h>
#include <core/string.h>

#define NOMEM "No memory"
#define NOPARAM "NULL param"

// ------------------------------------------------------------
// Dynamic Strings
// ------------------------------------------------------------
typedef struct dynamic_string {
        char *str;
        ssize_t n;
        ssize_t m;
} dynamic_string_s;

dynamic_string_s *ds_alloc(ssize_t initial_size)
{
        dynamic_string_s *ds = 0;
        error_if(initial_size < 1, error, NOPARAM);

        ds =
            ALLOC_INIT(dynamic_string_s, {.str = 0, .n = 0, .m = initial_size});
        error_if(!ds, error, NOMEM);

        // +1 -> make room for string termination...
        ds->str = calloc(initial_size + 1, sizeof(char));
        error_if(!ds->str, error, NOMEM);
        ds->str[0] = 0;

        return ds;

error:
        ds_free(ds);
        return NULL;
}

dynamic_string_s *ds_strcpy_alloc(const char *s)
{
        dynamic_string_s *ds = 0;
        error_if(!s, error, NOPARAM);

        ssize_t len = strlen(s);
        ds = ds_alloc(len);
        ds_strncpy(ds, s, len);

        return ds;
error:
        return NULL;
}

dynamic_string_s *ds_printf_alloc(const char *format, ...)
{
        dynamic_string_s *ds = 0;

        va_list ap;
        va_start(ap, format);

        ssize_t n = vsnprintf(NULL, 0, format, ap);
        ds = ds_alloc(n);
        error_if(!ds, error, NOMEM);
        vsprintf(ds->str, format, ap);
        va_end(ap);

        ds->n = n;

        return ds;

error:
        return NULL;
}

void ds_free(dynamic_string_s *ds)
{
        if (!ds)
                return;
        ALLOC_FREE(ds->str);
        ALLOC_FREE(ds);
}

ssize_t ds_realloc(dynamic_string_s *ds, const ssize_t new_size)
{
        // If the new size is smaller do nothing
        if (new_size < ds->m)
                return ds->m;

        ds->m = new_size;

        ds->str = realloc(ds->str, (ds->m + 1) * sizeof(char));
        error_if(!ds->str, error, NOMEM);

        return ds->m;

error:
        return -1;
}

void ds_reset(dynamic_string_s *ds)
{
        error_if(!ds, error, NOPARAM);
        ds->str[0] = 0;
        ds->n = 0;
error:
        return;
}

ssize_t ds_dup(dynamic_string_s *to, const dynamic_string_s *from)
{
        return ds_strncpy(to, from->str, from->n);
}

ssize_t ds_strncat(dynamic_string_s *to, const char *s, ssize_t len)
{
        error_if(len < 0, error, "str len %zd < 0", len);

        ssize_t total_len = len + to->n;
        if (total_len > to->m) {
                debug("Resizing string from %zd to %zd", to->n, total_len);

                ssize_t r = ds_realloc(to, total_len);
                error_if(r < 0, error, NOMEM);
        }

        memcpy(&to->str[to->n], s, len);
        to->str[total_len] = 0;
        to->n = total_len;
        to->m = total_len;

        return total_len;

error:
        return -1;
}

ssize_t ds_strcat(dynamic_string_s *to, const char *s)
{
        return ds_strncat(to, s, strlen(s));
}

ssize_t ds_strncpy(dynamic_string_s *ds, const char *s, ssize_t len)
{
        error_if(len < 0, error, "str len %zd < 0", len);

        if (ds->m < len) {
                error_if(!ds_realloc(ds, len), error, NOMEM);
        }
        memcpy(ds->str, s, len);
        ds->str[len] = 0;
        ds->n = len;

        return len;

error:
        return -1;
}

ssize_t ds_strcpy(dynamic_string_s *ds, const char *s)
{
        return ds_strncpy(ds, s, strlen(s));
}

ssize_t ds_printf(dynamic_string_s *ds, const char *format, ...)
{
        error_if(!ds, error, NOPARAM);

        va_list ap;
        va_start(ap, format);
        ssize_t n = vsnprintf(NULL, 0, format, ap);
        error_if(n < 0, error, "string size %zd < 0", n);
        va_end(ap);

        if (ds->m < n) {
                ds_realloc(ds, n);
        }

        va_start(ap, format);
        n = vsprintf(ds->str, format, ap);
        va_end(ap);

        ds->n = n;

        return n;

error:
        return -1;
}

ssize_t ds_cmp(const dynamic_string_s *l, const dynamic_string_s *r)
{
        if (l->n != r->n)
                return -1;
        return strncmp(l->str, r->str, l->n);
}

const char *ds_str(const dynamic_string_s *ds) { return ds->str; }
ssize_t ds_len(const dynamic_string_s *ds) { return ds->n; }
ssize_t ds_capacity(const dynamic_string_s *ds) { return ds->m; }

// ------------------------------------------------------------
// Dynamic Strings Array
// ------------------------------------------------------------
typedef struct dynamic_string_array {
        dynamic_string_s *strs;
        ssize_t str_len_init; // Initial len of a new string
        ssize_t n;            // number of strings already set
        ssize_t m;            // allocated strings number
} dynamic_string_array_s;

// ------------------ Helper Functions Definition -----------------------
static void dsa_init_strings(dynamic_string_array_s *sa, ssize_t from_pos);
static bool string_cpy(dynamic_string_array_s *sa, ssize_t i, const char *s,
                       ssize_t len);

// ------------------ DSA Interfaz implementation ------------------------

dynamic_string_array_s *dsa_alloc(ssize_t init_len, ssize_t str_len_init)
{

        dynamic_string_array_s *sa = 0;
        error_if(init_len < 1, error, "initial size should be > 0: %zu",
                 init_len);
        error_if(str_len_init < 1, error, "initial size should be > 0: %zu",
                 str_len_init);

        sa =
            ALLOC_INIT(dynamic_string_array_s, {
                                                   .str_len_init = str_len_init,
                                                   .n = 0,
                                                   .m = init_len,
                                               });
        error_if(!sa, error, NOMEM);

        sa->strs = calloc(init_len, sizeof(dynamic_string_s));
        error_if(!sa->strs, error, NOMEM);

        dsa_init_strings(sa, 0);

        return sa;

error:
        dsa_free(sa);

        return sa;
}

void dsa_free(dynamic_string_array_s *sa)
{
        if (!sa)
                return;

        if (sa->strs) {
                for (ssize_t i = 0; i < sa->m; i++) {
                        ALLOC_FREE(sa->strs[i].str);
                }
                ALLOC_FREE(sa->strs);
        }
        ALLOC_FREE(sa);
}

void dsa_push(dynamic_string_array_s *sa, const char *s, ssize_t len)
{
        error_if(!sa, error, "string stack empty");
        error_if(!s, error, "string to push is empty");

        if (sa->n == sa->m) {
                ssize_t new_len = sa->m * 2;
                debug("Make room in array for n: %zu to m: %zu", sa->n,
                      new_len);

                sa->strs =
                    realloc(sa->strs, new_len * sizeof(dynamic_string_s));
                error_if(!sa->strs, error, NOMEM);

                sa->m = new_len;
                dsa_init_strings(sa, sa->n);
        }

        bool ok = false;

        ok = string_cpy(sa, sa->n, s, len);
        error_if(!ok, error, NOMEM);
        sa->n++;

error:
        return;
}

void dsa_push_ds(dynamic_string_array_s *sa, const dynamic_string_s *s)
{
        dsa_push(sa, s->str, s->n);
}

void dsa_reset(dynamic_string_array_s *sa) { sa->n = 0; }
ssize_t dsa_len(const dynamic_string_array_s *sa) { return sa->n; }
const char *dsa_string_get(const dynamic_string_array_s *sa, ssize_t i)
{
        return sa->strs[i].str;
}
ssize_t dsa_string_len(const dynamic_string_array_s *sa, ssize_t i)
{
        return sa->strs[i].n;
}

void dsa_dup(dynamic_string_array_s *to, const dynamic_string_array_s *from)
{
        error_if(!from, error, "string array to copy from is empty");
        error_if(!to, error, "string array to copy to is empty");

        dsa_reset(to);
        for (ssize_t i = 0; i < from->n; i++) {
                dsa_push(to, from->strs[i].str, from->strs[i].n);
        }

error:
        return;
}

char *dsa_join(const dynamic_string_array_s *sa, const char *sep)
{
        char *s = 0;
        error_if(!sa, error, "string stack empty");
        error_if(!sep, error, "sep string empty");

        if (sa->n == 0)
                return s;

        // Calculate size of the string
        ssize_t sep_len = strlen(sep);
        ssize_t new_len = 1;
        new_len += (sa->n - 1) * sep_len;

        for (ssize_t i = 0; i < sa->n; i++) {
                new_len += sa->strs[i].n;
        }

        s = calloc(new_len, sizeof(char));
        error_if(!s, error, NOMEM);

        for (ssize_t i = 0, pos = 0; i < sa->n; i++) {
                memcpy(&s[pos], sa->strs[i].str, sa->strs[i].n);
                pos += sa->strs[i].n;
                // Add everytime but last
                if (i < (sa->n - 1)) {
                        memcpy(&s[pos], sep, sep_len);
                        pos += sep_len;
                }
        }
        /* s[new_len] = 0; */

error:
        return s;
}

void dsa_split(dynamic_string_array_s *sa, char *source, const char *sep)
{
        ssize_t len = strlen(source);
        char s[len + 1];
        /* char *s = 0; */
        error_if(!sa, error, "string stack empty");
        error_if(!source, error, "source string empty");
        error_if(!sep, error, "sep string empty");

        dsa_reset(sa);

        /* s = calloc(len + 1, sizeof(char)); */
        error_if(NULL == s, error, "No memory");
        strcpy(s, source);

        char *token = strtok(s, sep);
        if (token == NULL)
                return;

        while (token != NULL) {
                dsa_push(sa, token, strlen(token));
                token = strtok(NULL, sep);
        }
        return;

error:
        return;
}

void dsa_lower_strings(dynamic_string_array_s *sa)
{
        for (ssize_t i = 0; i < sa->n; i++) {
                string_lower(sa->strs[i].str);
        }
}

// Added functionality to strings
char *string_lower(char *s)
{
        if (!s)
                return s;
        for (ssize_t i = 0; i < (ssize_t)strlen(s); i++) {
                s[i] = tolower(s[i]);
        }
        return s;
}

char *string_upper(char *s)
{
        if (!s)
                return s;
        for (ssize_t i = 0; i < (ssize_t)strlen(s); i++) {
                s[i] = toupper(s[i]);
        }
        return s;
}

// -------------------------------------------------------------------
// HELPER Functions
// -------------------------------------------------------------------
static bool string_cpy(dynamic_string_array_s *sa, ssize_t i, const char *s,
                       ssize_t len)
{

        if (sa->strs[i].m < len) {
                debug("Make room for stirng in pos: %zu from %zu to %zu", i,
                      sa->strs[i].m, len);
                sa->strs[i].str =
                    realloc(sa->strs[i].str, (len + 1) * sizeof(char));
                error_if(!sa->strs[i].str, error, NOMEM);
                sa->strs[i].m = len;
        }
        memcpy(sa->strs[i].str, s, len);
        sa->strs[i].str[len] = 0;
        sa->strs[i].n = len;

        return true;

error:
        return false;
}

static void dsa_init_strings(dynamic_string_array_s *sa, ssize_t from_pos)
{

        debug("string array len: %zu max: %zu", sa->n, sa->m);
        debug("Initilize new strings to capacity len: %zu", sa->str_len_init);
        for (ssize_t i = from_pos; i < sa->m; i++) {
                sa->strs[i].str = calloc(sa->str_len_init + 1, sizeof(char));
                error_if(!sa->strs[i].str, error, "no memory");
                sa->strs[i].m = sa->str_len_init;
                sa->strs[i].n = 0;
        }

error:
        return;
}
