#ifndef EPA_LINE_H
#define EPA_LINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define EPA_HISTORY_MAX 100
#define EPA_COMPLETIONS_MAX 64

/* Oldest entry first. Kept in memory only. */
typedef struct {
    char *entries[EPA_HISTORY_MAX];
    int count;
} epa_history_t;

/* Ignores blank lines and immediate repetitions. */
void epa_history_add(epa_history_t *history, const char *line);
void epa_history_free(epa_history_t *history);

typedef struct {
    const char *items[EPA_COMPLETIONS_MAX];
    int count;
    size_t prefix_len; /* characters of the items already typed */
} epa_completions_t;

/* Finds completions for the last word of text (what precedes the cursor). */
typedef void (*epa_complete_fn)(const char *text, epa_completions_t *result);

/* Reads one line from a terminal in raw mode, with cursor keys, history and Tab
 * completion. The result has no newline. Returns false at end of input. */
bool epa_line_read(FILE *in, FILE *out, const char *prompt, const epa_history_t *history,
                   epa_complete_fn complete, char *buf, size_t size);

#endif
