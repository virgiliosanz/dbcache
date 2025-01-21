#include <dbcache/app.h>

app_t APP;

const app_t *theApp(void) { return &APP; }

bool app_load(int argc, char **argv) { return true; }
