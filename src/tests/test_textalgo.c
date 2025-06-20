#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sql_queries.h"

#define MAX_PATTERNS 10
#define MAX_PATTERN_LEN 00 // Incluye '\0'
#define ALPHABET_SIZE 256 // ASCII extendido
#define N_RUNS 500000

static int my_algo(const char *buff, size_t len)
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

// --------------------- KMP --------------------
void computeLPSArray(const char *pat, int M, int *lps)
{
        int length = 0, i = 1;
        lps[0] = 0;
        while (i < M) {
                if (pat[i] == pat[length]) {
                        length++;
                        lps[i] = length;
                        i++;
                } else {
                        if (length != 0) {
                                length = lps[length - 1];
                        } else {
                                lps[i] = 0;
                                i++;
                        }
                }
        }
}

// Busca una ocurrencia usando KMP, devuelve la posición o -1
int KMP(const char *pat, const char *txt)
{
        int  M   = strlen(pat);
        int  N   = strlen(txt);
        int *lps = (int *)malloc(M * sizeof(int));
        if (!lps) return -1;

        computeLPSArray(pat, M, lps);

        int i = 0, j = 0;
        while (i < N) {
                if (pat[j] == txt[i]) {
                        i++;
                        j++;
                }
                if (j == M) {
                        free(lps);
                        return i - j;
                } else if (i < N && pat[j] != txt[i]) {
                        if (j != 0)
                                j = lps[j - 1];
                        else
                                i++;
                }
        }
        free(lps);
        return -1;
}

// ----------------- Aho-Corasick ------------------

typedef struct Node {
        struct Node *children[ALPHABET_SIZE];
        struct Node *fail;
        int          output[MAX_PATTERNS];
        int          output_count;
} Node;

Node *create_node(void)
{
        Node *node = calloc(1, sizeof(Node));
        return node;
}

void insert(Node *root, const char *pat, int pat_id)
{
        Node *p = root;
        while (*pat) {
                int idx = (unsigned char)*pat;
                if (!p->children[idx]) p->children[idx] = create_node();
                p = p->children[idx];
                pat++;
        }
        p->output[p->output_count++] = pat_id;
}

// Construye los enlaces de fallo (BFS)
void build_failures(Node *root)
{
        Node *queue[4000];
        int   front = 0, rear = 0;
        root->fail    = root;
        queue[rear++] = root;

        while (front < rear) {
                Node *current = queue[front++];
                for (int i = 0; i < ALPHABET_SIZE; ++i) {
                        Node *child = current->children[i];
                        if (!child) continue;

                        Node *f = current->fail;
                        while (f != root && !f->children[i])
                                f = f->fail;
                        if (f->children[i] && f->children[i] != child)
                                child->fail = f->children[i];
                        else
                                child->fail = root;

                        // Hereda outputs del nodo de fallo
                        for (int j = 0; j < child->fail->output_count; ++j)
                                child->output[child->output_count++] =
                                        child->fail->output[j];

                        queue[rear++] = child;
                }
        }
}

// Busca patrones en texto, guarda la primera aparición por patrón
void aho_corasick_search(Node *root, const char *txt,
                         int found_pos[MAX_PATTERNS])
{
        Node *state = root;
        int   N     = strlen(txt);
        for (int i = 0; i < N; ++i) {
                unsigned char c = txt[i];
                while (state != root && !state->children[c])
                        state = state->fail;
                if (state->children[c]) state = state->children[c];

                for (int j = 0; j < state->output_count; ++j) {
                        int pat_id = state->output[j];
                        if (found_pos[pat_id] ==
                            -1) // Solo la primera aparición
                                found_pos[pat_id] = i;
                }
        }
}

void free_ac(Node *node)
{
        for (int i = 0; i < ALPHABET_SIZE; ++i)
                if (node->children[i]) free_ac(node->children[i]);
        free(node);
}

// ------------------- MAIN -------------------

int main(void)
{
        const char *patterns[MAX_PATTERNS] = { "select ", "insert ",
                                               "update ", "delete ",
                                               "create ", "alter",
                                               "drop ",   "begin transaction;",
                                               "commit",  "rollback;" };

        int kmp_pos[MAX_PATTERNS], ac_pos[MAX_PATTERNS];

        const char *texto =
                "aquí hay un insert!!! insert into employees (name, department, salary) values ('john doe', 'it', 60000);";

        // ------------ KMP -------------
        clock_t start_kmp = clock();
        for (int j = 0; j < N_RUNS; j++) {
                for (int i = 0; i < MAX_PATTERNS; ++i)
                        kmp_pos[i] = KMP(patterns[i], texto);
        }
        clock_t end_kmp = clock();

        // ----------- Aho-Corasick -----------
        Node *root = create_node();
        for (int i = 0; i < MAX_PATTERNS; ++i)
                insert(root, patterns[i], i);
        build_failures(root);

        for (int i = 0; i < MAX_PATTERNS; ++i)
                ac_pos[i] = -1;

        clock_t start_ac = clock();
        for (int j = 0; j < N_RUNS; j++) {
                aho_corasick_search(root, texto, ac_pos);
        }
        clock_t end_ac = clock();

        size_t  len      = strlen(texto);
        clock_t start_my = clock();
        int     my_pos   = 0;
        for (int j = 0; j < N_RUNS; j++) {
                my_pos = my_algo(texto, len);
        }
        clock_t end_my = clock();

        // ----------- Resultados -------------
        printf("Patron\tKMP\tAho-Corasick\n");
        for (int i = 0; i < MAX_PATTERNS; ++i)
                printf("%s\t%d\t%d\n", patterns[i], kmp_pos[i], ac_pos[i]);

        printf("My Pos: %d", my_pos);

        double kmp_time = (double)(end_kmp - start_kmp) / CLOCKS_PER_SEC;
        double ac_time  = (double)(end_ac - start_ac) / CLOCKS_PER_SEC;
        double my_time  = (double)(end_my - start_my) / CLOCKS_PER_SEC;

        printf("\nTiempo KMP: %.3f s\n", kmp_time);
        printf("Tiempo Aho-Corasick: %.3f s\n", ac_time);
        printf("Tiempo My Algo: %.3f s\n", my_time);

        printf("%s\n", texto);
        for (size_t i = 0; i < strlen(texto); i++) {
                if (i % 5 == 0) {
                        putc('O', stdout);

                } else {
                        putc('.', stdout);
                }
        }
        putc('\n', stdout);

        free_ac(root);
        return 0;
}
