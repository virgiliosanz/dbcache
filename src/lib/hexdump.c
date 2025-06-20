#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "hexdump.h"
/*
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
*/
void hexdump(FILE *f, uint8_t *buffer, size_t n, size_t width)
{
        size_t full_lines = n / width;
        size_t remainder  = n % width;

        // Imprime las líneas completas
        for (size_t line = 0; line < full_lines; line++) {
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

        // Imprime la línea final si hay bytes restantes
        if (remainder > 0) {
                size_t index = full_lines * width;
                // Hexadecimal
                for (size_t i = index; i < n; i++) {
                        fprintf(f, "%02x ", buffer[i]);
                }
                // Espacios para alinear el texto ascii
                for (size_t i = remainder; i < width; i++) {
                        fprintf(f, "   ");
                }
                fprintf(f, ": ");
                // ASCII
                for (size_t i = index; i < n; i++) {
                        if (isprint(buffer[i])) {
                                fprintf(f, "%c", buffer[i]);
                        } else {
                                fprintf(f, ".");
                        }
                }
                fprintf(f, "\n");
        }
}
