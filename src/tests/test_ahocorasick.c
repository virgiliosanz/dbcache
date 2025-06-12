#undef NDEBUG
#include <minunit.h>

#include <ctype.h>
#include <string.h>

#include <memory.h>

#include "config_tests.h"

static int si_find_stmt(const char *buff, size_t len)
{
        const char SQLS[10][18] = {
                { 's', 'e', 'l', 'e', 'c', 't', ' ' },
                { 'i', 'n', 's', 'e', 'r', 't', ' ' },
                { 'u', 'p', 'd', 'a', 't', 'e', ' ' },
                { 'd', 'e', 'l', 'e', 't', 'e', ' ' },
                { 'c', 'r', 'e', 'a', 't', 'e', ' ' },
                { 'a', 'l', 't', 'e', 'r', ' ' },
                { 'd', 'r', 'o', 'p', ' ' },
                { 'b', 'e', 'g', 'i', 'n', ' ', 't', 'r', 'a', 'n', 's', 'a',
                  'c', 't', 'i', 'o', 'n', ';' },
                { 'c', 'o', 'm', 'm', 'i', 't', ';' },
                { 'r', 'o', 'l', 'l', 'b', 'a', 'c', 'k', ';' },
        };

        int i = 0;
        int j = -1;

        int  new_j;
        char c;
        for (size_t pos = 0; pos < len; pos++) {
                new_j = j + 1;
                c     = tolower(buff[pos]);

                if (new_j == 0) {
                        // At the beggining look for the first letter
                        switch (c) {
                        case 's': // select
                                i = 0;
                                j = new_j;
                                break;
                        case 'i': // insert
                                i = 1;
                                j = new_j;
                                break;
                        case 'u': // update
                                i = 2;
                                j = new_j;
                                break;
                        case 'd': // delete / drop
                                i = 3;
                                j = new_j;
                                break;
                        case 'c': // create / commit
                                i = 4;
                                j = new_j;
                                break;
                        case 'a': // alter
                                i = 5;
                                j = new_j;
                                break;
                        case 'b': // begin transaction
                                i = 7;
                                j = new_j;
                                break;
                        case 'r': // rollback
                                i = 9;
                                j = new_j;
                                break;
                        }
                } else {
                        if (i == 3 && j == 0 && (c == 'r')) {
                                // manage the case for drop/delete
                                i = 6;
                                j = 1;
                        } else if (i == 4 && j == 0 && (c == 'o')) {
                                // manage the case for create/commit
                                i = 8;
                                j = 1;
                        } else {
                                // If we are in a particular stmt look for next
                                if (c == SQLS[i][new_j]) {
                                        // If found update position
                                        j = new_j;
                                } else {
                                        // If not reset
                                        i = 0;
                                        j = -1;
                                }

                                // If there is an space we have finished
                                if (j != -1 && SQLS[i][j] == ' ') {
                                        /* return i; */
                                        return pos - j;
                                }
                        }
                }
        }

        return -1;
}
char *test_ascii(void)
{
        char c;

        trace("From 0 to 255...");
        for (size_t i = 0; i < 256; i++) {
                c = i;
                trace("%zu %c -> %c", i, c, tolower(c));
        }

        trace("Froma A to Z");
        size_t valid_start_at = 97;
        for (size_t i = 0; i < 26; i++) {
                c = i + valid_start_at;
                trace("%zu %c (%d)", i, c, c);
        }

        c = ' ';
        trace("The space is the number: %d", c);
        return 0;
}

char *test_index(void)
{
        int         found;
        const char *q;

        for (size_t i = 0; test_queries[i].query != NULL; i++) {
                q     = test_queries[i].query;
                found = si_find_stmt(q, strlen(q));

                trace("%zu -> pos: %d %c", i, found,
                      found != -1 ? q[found] : '-');
        }

        const char *test = "Aquí no hay ni una sóla query....";
        found            = si_find_stmt(test, strlen(test));
        trace("pos: %d for: '%s': %c", found, test,
              found != -1 ? test[found] : '-');
        mu_assert(found < 0, "No debería encontrar nada: %d", found);

        const char *test2 = "Aquí no hay un select y un insert query....";
        found             = si_find_stmt(test2, strlen(test2));
        trace("pos: %d for: '%s': %c", found, test2,
              found != -1 ? test2[found] : '-');
        mu_assert(found == 16, "Debería encontrar el select en la pos 15 : %d",
                  found);

        const char *test3 =
                "Aquí no hay un selecty, pero si un insert query....";
        found = si_find_stmt(test3, strlen(test2));
        trace("pos: %d for: '%s': %c", found, test3,
              found != -1 ? test3[found] : '-');
        mu_assert(found == 36, "Debería encontrar el insert en la pos 36 : %d",
                  found);

        const char *test4 =
                "Aquí no hay selectni insertuna updatesóla deletequery....";
        found = si_find_stmt(test4, strlen(test4));
        trace("pos: %d for: '%s': %c", found, test4,
              found != -1 ? test4[found] : '-');
        mu_assert(found < 0, "No debería encontrar nada: %d", found);

        const char *test5 =
                "insert into commands (drp, crt) values (\"drop table\", \"create tabke\")";
        found = si_find_stmt(test5, strlen(test5));
        trace("pos: %d for: '%s': %c", found, test5,
              found != -1 ? test4[found] : '-');
        mu_assert(found != -1, "debería encontrar algo %d", found);

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        //  mu_run_test(test_ascii);
        mu_run_test(test_index);

        return NULL;
}

RUN_TESTS(all_tests)
