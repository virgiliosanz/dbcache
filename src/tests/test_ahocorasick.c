#undef NDEBUG

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include <core/dbg.h>
#include <core/macros.h>
#include <core/minunit.h>

#include <ahocorasick/ahocorasick.h>

#include "config_tests.h"

void callback_match_total(void *arg, struct aho_match_t *m)
{
        UNUSED(m);
        long long int *match_total = (long long int *)arg;
        (*match_total)++;
}

void callback_match_pos(void *arg, struct aho_match_t *m)
{
        char *text = (char *)arg;

        trace("\tmatch text:");
        for (unsigned int i = m->pos; i < (m->pos + m->len); i++) {
                printf("%c", text[i]);
        }

        trace(" (match id: %d position: %llu length: %d)\n",
              m->id,
              m->pos,
              m->len);
}

char *sample_code(void)
{
        struct ahocorasick aho;
        long long int      match_total = 0;

        aho_init(&aho);

        aho_add_match_text(&aho, "ab", 2);
        aho_add_match_text(&aho, "c", 1);
        aho_add_match_text(&aho, "a", 1);
        aho_add_match_text(&aho, "acd", 3);

        aho_create_trie(&aho);
        aho_register_match_callback(&aho, callback_match_total, &match_total);

        trace("try: %s\n", "dabcacdfc");
        trace("total match:%u\n",
              aho_findtext(&aho, "dabcacdfc", strlen("dabcacdfc")));

        aho_destroy(&aho);
        return 0;
}

char *sample_code2(void)
{
        struct ahocorasick aho;
        char              *target = "Hello world, C언어 공부하자. ab abcde";

        aho_init(&aho);

        aho_add_match_text(&aho, "C언어", strlen("C언어"));
        aho_add_match_text(&aho, "공부하자", strlen("공부하자"));
        aho_add_match_text(&aho, "공부", strlen("공부"));
        aho_add_match_text(&aho, "abcd", 4);
        aho_add_match_text(&aho, "bc", 2);

        aho_create_trie(&aho);
        aho_register_match_callback(&aho, callback_match_pos, (void *)target);

        printf("try: %s\n", target);
        printf("total match:%u\n", aho_findtext(&aho, target, strlen(target)));

        aho_destroy(&aho);

        return 0;
}

char *sample_code3(void)
{
        struct ahocorasick aho;
        char              *target =
            "Lorem ipsum dolor sit amet, consectetur brown elit. Proin "
            "vehicula brown egestas. Aliquam a dui tincidunt, elementum "
            "sapien in, ultricies lacus. Phasellus congue, sapien nec";
        aho_init(&aho);

        aho_add_match_text(&aho, "consectetur", strlen("consectetur"));
        aho_add_match_text(&aho, "Proin", strlen("Proin"));
        aho_add_match_text(&aho, "egestasAliquam", strlen("egestasAliquam"));
        aho_add_match_text(&aho, "elementum", strlen("elementum"));
        aho_add_match_text(&aho, "ultricies", strlen("ultricies"));
        aho_add_match_text(&aho, "vehicula", strlen("vehicula"));

        aho_create_trie(&aho);
        aho_register_match_callback(&aho, callback_match_pos, (void *)target);

        trace("try: %s\n", target);
        trace("total match:%u\n", aho_findtext(&aho, target, strlen(target)));

        aho_destroy(&aho);
        return 0;
}

void sample_code_bench_file(void)
{
        struct ahocorasick aho;
        long long int      match_total = 0;

        FILE *fp        = NULL;
        char  buf[4096] = {0};

        aho_init(&aho);

        aho_add_match_text(&aho, "1984", 4);
        aho_add_match_text(&aho, "1985", 4);

        aho_create_trie(&aho);
        aho_register_match_callback(&aho, callback_match_total, &match_total);

        fp = fopen("googlebooks-eng-all-1gram-20120701-0", "r");
        while (fgets(buf, 4096, fp) != NULL) {
                aho_findtext(&aho, buf, strlen(buf));
        }

        printf("bench: %lld\n", match_total);

        aho_destroy(&aho);
        fclose(fp);
}

char *test_sql(void)
{
        struct ahocorasick aho;
        test_queries_s    *test_query = test_queries;

        char *dict[] = {"select ",
                        "insert ",
                        "update ",
                        "create ",
                        "drop ",
                        "alter ",
                        "call ",
                        NULL};

        aho_init(&aho);
        /* debug("Creating trie..."); */
        for (size_t i = 0; dict[i] != NULL; i++) {
                aho_add_match_text(&aho, dict[i], strlen(dict[i]));
        }
        aho_create_trie(&aho);

        /* debug("searching..."); */
        while (test_query->query != 0) {
                /* debug("searching in '%s'...", test_query->query); */
                aho_register_match_callback(
                    &aho, callback_match_pos, test_query->query);
                aho_findtext(
                    &aho, test_query->query, strlen(test_query->query));
                test_query++;
        }

        aho_destroy(&aho);
        return 0;
}

void *__sample_code_thread(void *t)
{
        struct ahocorasick *aho = (struct ahocorasick *)t;

        trace("try: %s\n", "dabcacdfc");
        trace("total match:%u\n",
              aho_findtext(aho, "dabcacdfc", strlen("dabcacdfc")));

        pthread_exit((void *)t);
}

void sample_code_thread(void)
{
#define NUM_THREADS 10
        pthread_t      thread[NUM_THREADS];
        pthread_attr_t attr;
        int            rc;
        void          *status;
        long long int  match_total = 0;

        struct ahocorasick aho;

        /* Initialize ahocorasick */
        aho_init(&aho);
        aho_add_match_text(&aho, "ab", 2);
        aho_add_match_text(&aho, "c", 1);
        aho_add_match_text(&aho, "a", 1);
        aho_add_match_text(&aho, "acd", 3);

        aho_create_trie(&aho);
        aho_register_match_callback(&aho, callback_match_total, &match_total);

        /* Initialize and set thread detached attribute */
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);

        for (int tid = 0; tid < NUM_THREADS; tid++) {
                trace("creating thread %d\n", tid);
                rc = pthread_create(
                    &thread[tid], &attr, __sample_code_thread, (void *)&aho);
                if (rc) {
                        trace(
                            "ERROR; return code from pthread_create() is %d\n",
                            rc);
                        return;
                }
        }

        /* Free attribute and wait for the other threads */
        pthread_attr_destroy(&attr);
        for (int tid = 0; tid < NUM_THREADS; tid++) {
                rc = pthread_join(thread[tid], &status);
                if (rc) {
                        return;
                }
                trace("completed join with thread %d having a status of %ld\n",
                      tid,
                      (long)status);
        }

        trace("program completed.\n");
        aho_destroy(&aho);
        pthread_exit(NULL);
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(sample_code);
        mu_run_test(sample_code2);
        mu_run_test(sample_code3);
        mu_run_test(test_sql);

        /* sample_code_thread(); */

        /* sample_code_bench_file(); */

        return NULL;
}

RUN_TESTS(all_tests)
