#ifndef EPA_CLI_H
#define EPA_CLI_H

#include "epa/config.h"
#include "epa/line.h"

#include <stdbool.h>
#include <stdio.h>

/* Exit codes of the shell process, interpreted by epa-init. */
enum {
    EPA_SHELL_POWEROFF = 0,
    EPA_SHELL_REBOOT = 10
};

typedef struct epa_shell {
    FILE *in;
    FILE *out;
    const char *root; /* see epa_module_ctx_t */
    const epa_config_t *config;
    epa_history_t history;
    bool terminal; /* in is a terminal in raw mode */
    bool done;
    int exit_code;
} epa_shell_t;

/* Runs the interactive epa# loop until a command ends it or input is closed.
 * Returns an EPA_SHELL_* code. */
int epa_shell_run(epa_shell_t *sh);

/* Runs one command line (modified in place). Returns 0 on success. */
int epa_shell_execute(epa_shell_t *sh, char *line);

/* epa_complete_fn for command lines. */
void epa_shell_complete(const char *text, epa_completions_t *result);

/* Splits a line in place on blanks; "double quotes" group words. Returns the
 * number of arguments, or -1 with *error set. */
int epa_args_split(char *line, char **argv, int max, const char **error);

#endif
