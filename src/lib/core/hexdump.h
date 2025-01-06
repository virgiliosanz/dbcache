#pragma once

#include <stdint.h>
#include <stdio.h>

void hexdump(FILE* f, uint8_t* buffer, size_t n, size_t width);
