#include "epa/cli.h"

static bool is_blank(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

int epa_args_split(char *line, char **argv, int max, const char **error) {
    int argc = 0;
    char *in = line;

    for (;;) {
        while (is_blank(*in)) in++;
        if (*in == '\0') {
            return argc;
        }
        if (argc == max) {
            *error = "too many arguments";
            return -1;
        }

        char *out = in;
        bool quoted = false;
        argv[argc++] = out;
        while (*in && (quoted || !is_blank(*in))) {
            if (*in == '"') {
                quoted = !quoted;
                in++;
            } else {
                *out++ = *in++;
            }
        }
        if (quoted) {
            *error = "missing closing quote";
            return -1;
        }
        bool at_end = *in == '\0';
        *out = '\0';
        if (!at_end) in++;
    }
}
