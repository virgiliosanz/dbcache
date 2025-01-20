#pragma once

#define strncpy_safe(to, from, n)                                              \
    strncpy(to, from, n);                                                      \
    to[n] = 0;
