#pragma once

#include <stdint.h>
#include <stdio.h>

/* hexdump(stdout, (uint8_t *)txt, strlen(txt), 16); */
void hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width);
