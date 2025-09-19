#undef NDEBUG
#include <minunit.h>

#include <string.h>

#include <pg_query.h>
#include <protobuf/pg_query.pb-c.h> // from pg_query

#include "sql_queries.h"

char *test_normalize(void)
{
        PgQueryNormalizeResult result;
        test_queries_s        *test_query = test_queries;
        while (test_query->query != 0) {
                result = pg_query_normalize(test_query->query);
                if (result.error) {
                        warn("error: %s at %d", result.error->message,
                             result.error->cursorpos);

                } else {
                        info("normalized_query: '%s'", result.normalized_query);
                        pg_query_free_normalize_result(result);
                }

                test_query++;
        }

        return 0;
}

char *test_fingerprint(void)
{
        PgQueryFingerprintResult result;
        test_queries_s          *test_query = test_queries;
        while (test_query->query != 0) {
                result = pg_query_fingerprint(test_query->query);
                if (result.error) {
                        warn("error: %s at %d", result.error->message,
                             result.error->cursorpos);
                } else {
                        info("fingerprint_query: '%s'", result.fingerprint_str);

                        pg_query_free_fingerprint_result(result);
                }
                test_query++;
        }
        return 0;
}

char *test_parse(void)
{
        PgQueryParseResult result;
        test_queries_s    *test_query = test_queries;
        while (test_query->query != 0) {
                result = pg_query_parse(test_query->query);
                if (result.error) {
                        warn("error: %s at %d", result.error->message,
                             result.error->cursorpos);
                } else {
                        info("%s", result.parse_tree);
                        pg_query_free_parse_result(result);
                }

                test_query++;
        }

        return 0;
}

char *test_split(void)
{
        PgQuerySplitResult result;
        test_queries_s    *test_query = test_queries;
        while (test_query->query != 0) {
                result = pg_query_split_with_parser(test_query->query);

                if (result.error) {
                        warn("error: %s at %d", result.error->message,
                             result.error->cursorpos);
                } else {
                        info("n staments: %d", result.n_stmts);

                        char *buf = calloc(100 + 1, sizeof(char));
                        for (int i = 0; i < result.n_stmts; i++) {
                                char *newbuf = calloc(100 + 1, sizeof(char));
                                int   nbytes = snprintf(
                                        newbuf, 100, "%sloc=%d,len=%d;", buf,
                                        result.stmts[i]->stmt_location,
                                        result.stmts[i]->stmt_len);
                                if (nbytes < 0 || nbytes >= 100) {
                                        return "Failed to run snprintf";
                                }
                                free(buf);
                                buf = newbuf;
                        }
                        // Drop trailing ;
                        if (strlen(buf) > 0 && buf[strlen(buf) - 1] == ';')
                                buf[strlen(buf) - 1] = '\0';
                        info("Buf: >%s<", buf);

                        free(buf);
                        pg_query_free_split_result(result);
                }
                test_query++;
        }

        return 0;
}

char *test_protobuf(void)
{
        size_t                    i;
        PgQuery__ScanResult      *scan_result;
        PgQuery__ScanToken       *scan_token;
        const ProtobufCEnumValue *token_kind;
        const ProtobufCEnumValue *keyword_kind;
        PgQueryScanResult         result;

        test_queries_s *test_query = test_queries;
        while (test_query->query != 0) {
                trace("%s", test_query->query);
                result = pg_query_scan(test_query->query);

                if (result.error) {
                        warn("Error parsing: %s", test_query->query);
                } else {
                        scan_result = pg_query__scan_result__unpack(
                                NULL, result.pbuf.len,
                                (void *)result.pbuf.data);
                        for (i = 0; i < scan_result->n_tokens; i++) {
                                scan_token = scan_result->tokens[i];
                                token_kind =
                                        protobuf_c_enum_descriptor_get_value(
                                                &pg_query__token__descriptor,
                                                scan_token->token);
                                keyword_kind = protobuf_c_enum_descriptor_get_value(
                                        &pg_query__keyword_kind__descriptor,
                                        scan_token->keyword_kind);

                                trace("  \"%.*s\" = [ scan start: %d end: %d -  kind: %s (%d), keyword: "
                                      "%s (%d) ]\n",
                                      scan_token->end - scan_token->start,
                                      &(test_query->query[scan_token->start]),
                                      scan_token->start, scan_token->end,
                                      token_kind->name, token_kind->value,
                                      keyword_kind->name, keyword_kind->value);

                                /* mu_assert(token_kind != NULL, */
                                /*           "Invalid result for '%s': scan result token %zu", */
                                /*           test_query->query, i); */

                                /* trace("%.*s = %s, %s", scan_token->end - scan_token->start, */
                                /*       &test_query->query[scan_token->start], token_kind->name, */
                                /*       keyword_kind->name); */
                                /* trace("\tTOKEN - name: %s c_name: %s id: %d", token_kind->name, */
                                /*       token_kind->c_name, token_kind->value); */
                                /* trace("\tKEYWORD - name: %s c_name: %s id: %d", keyword_kind->name, */
                                /*       keyword_kind->c_name, keyword_kind->value); */
                        }
                        pg_query__scan_result__free_unpacked(scan_result, NULL);
                        pg_query_free_scan_result(result);
                }
                test_query++;
                trace("-----------------------------------------------------------------\n");
        }

        return 0;
}
char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_normalize);
        mu_run_test(test_fingerprint);
        mu_run_test(test_parse);
        mu_run_test(test_split);
        mu_run_test(test_protobuf);

        pg_query_exit();

        return NULL;
}

RUN_TESTS(all_tests)
