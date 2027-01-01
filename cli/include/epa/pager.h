#ifndef EPA_PAGER_H
#define EPA_PAGER_H

#include <stdbool.h>
#include <stdio.h>

/* Size of the terminal behind out; false if it is none or does not know, as is
 * usual for serial consoles. */
bool epa_terminal_size(FILE *out, int *rows, int *cols);

/* Shows text one screen at a time. The Linux console cannot scroll back, so
 * anything longer would be lost. in must be in raw mode. */
void epa_page(FILE *in, FILE *out, const char *text, int rows, int cols);

#endif
