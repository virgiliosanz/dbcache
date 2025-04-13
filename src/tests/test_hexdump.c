#undef NDEBUG
#define DEBUG_HERE

#include <stdint.h>
#include <string.h>

#include <core/hexdump.h>
#include <core/minunit.h>

char *test_hexdump(void)
{
        const char *txt =
                "Lorem ipsum dolor sit amet, consectetur adipiscing elit. "
                "Phasellus eu "
                "mollis nunc, eget mollis augue. Aliquam convallis est vitae nulla "
                "rutrum blandit. Fusce sit amet ipsum feugiat, efficitur felis et, "
                "laoreet nibh. Pellentesque vestibulum sapien pellentesque "
                "pulvinar "
                "tristique. Aliquam vitae felis leo. Aliquam in nulla placerat, "
                "viverra ligula ut, iaculis lacus. Integer lacinia nulla eget "
                "eleifend "
                "cursus. Vivamus mattis dictum nisl eu viverra. Quisque pulvinar "
                "luctus tortor sed bibendum. Donec vitae sollicitudin purus, at "
                "hendrerit justo. Mauris ultricies nunc nisi, ac interdum odio "
                "gravida "
                "id. Sed posuere ipsum vel purus efficitur, vel consequat est "
                "pharetra. In sed luctus sem.";

        hexdump(stdout, (uint8_t *)txt, strlen(txt), 16);
        /* mu_assert(!result.error, */
        /*           "error: %s at %d", */
        /*           result.error->message, */
        /*           result.error->cursorpos); */

        return 0;
}

char *all_tests(void)
{
        mu_suite_start();

        mu_run_test(test_hexdump);

        return NULL;
}

RUN_TESTS(all_tests)
