#ifndef EPA_PROCESS_H
#define EPA_PROCESS_H

#include <stddef.h>

/*
 * Runs a program (no shell involved) with stdin and stderr on /dev/null and
 * collects its stdout, NUL-terminated, into malloc'ed *output. Returns 0 if it
 * ran to completion, whatever its exit status, else an errno value: ETIMEDOUT
 * (the program was killed), EFBIG (more than max bytes), ENOENT...
 */
int epa_process_run(char *const argv[], int timeout_ms, size_t max, char **output);

#endif
