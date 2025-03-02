#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <core/hexdump.h>

void hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width)
{
        for (size_t line = 0; line < (n / width); line++) {
                size_t index = line * width;
                for (size_t i = index; i < (index + width); i++) {
                        fprintf(f, "%02x ", buffer[i]);
                }
                fprintf(f, ": ");

                for (size_t i = index; i < (index + width); i++) {
                        if (isprint(buffer[i])) {
                                fprintf(f, "%c", buffer[i]);
                        } else {
                                fprintf(f, ".");
                        }
                }
                fprintf(f, "\n");
        }
}
