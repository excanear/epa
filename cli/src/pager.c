#include "epa/pager.h"

#include <string.h>
#include <sys/ioctl.h>

#define PROMPT "-- more: Space = page, Enter = line, q = quit --"

bool epa_terminal_size(FILE *out, int *rows, int *cols) {
    struct winsize ws;
    int fd = fileno(out);
    if (fd < 0 || ioctl(fd, TIOCGWINSZ, &ws) != 0 || ws.ws_row < 5 || ws.ws_col < 20) {
        return false;
    }
    *rows = ws.ws_row;
    *cols = ws.ws_col;
    return true;
}

/* Screen rows taken by a line of len bytes, counting UTF-8 characters once. */
static int line_rows(const char *line, size_t len, int cols) {
    int width = 0;
    for (size_t i = 0; i < len; i++) {
        width += ((unsigned char)line[i] & 0xC0) != 0x80;
    }
    return width <= cols ? 1 : (width + cols - 1) / cols;
}

void epa_page(FILE *in, FILE *out, const char *text, int rows, int cols) {
    int room = rows - 1; /* the last row is for the prompt */
    while (*text) {
        size_t len = strcspn(text, "\n");
        int need = line_rows(text, len, cols);
        if (need > room && room < rows - 1) {
            fputs(PROMPT, out);
            fflush(out);
            int key = getc(in);
            fputs("\r\033[K", out);
            if (key == EOF || key == 'q' || key == 'Q' || key == 3 /* Ctrl-C */) {
                return;
            }
            room = key == '\n' || key == '\r' ? need : rows - 1;
        }
        fwrite(text, 1, len, out);
        fputc('\n', out);
        room -= need;
        text += len + (text[len] == '\n');
    }
}
