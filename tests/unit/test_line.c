#include "epa/cli.h"
#include "test.h"

#define UP "\033[A"
#define DOWN "\033[B"
#define RIGHT "\033[C"
#define LEFT "\033[D"

static epa_history_t history;
static char output[4096];

/* Types keys into the editor and returns the resulting line, NULL at EOF. */
static const char *type(const char *keys) {
    static char line[32];
    FILE *in = fmemopen((void *)keys, strlen(keys), "r");
    FILE *out = fmemopen(output, sizeof(output), "w");
    bool ok = epa_line_read(in, out, "> ", &history, epa_shell_complete, line, sizeof(line));
    fclose(in);
    fclose(out);
    return ok ? line : NULL;
}

int main(void) {
    CHECK_STR(type("version\r"), "version");
    CHECK_STR(output, "> version\n");
    CHECK(type("unfinished") == NULL);

    /* editing */
    CHECK_STR(type("ac" LEFT "b" RIGHT "d\n"), "abcd");
    CHECK_STR(type("abc\177\177x\n"), "ax");
    CHECK_STR(type("\177" LEFT RIGHT "a\n"), "a");
    CHECK_STR(type("bc\001a\005d\n"), "abcd");
    CHECK_STR(type("bc\033[Ha\033[Fd\n"), "abcd");
    CHECK_STR(type("xabc\033[1~\033[3~\n"), "abc");
    CHECK_STR(type("one two" LEFT LEFT LEFT "\025\n"), "two");
    CHECK_STR(type("one two" LEFT LEFT LEFT LEFT "\013\n"), "one");
    CHECK_STR(type("reboot\003"), "");
    CHECK_STR(type("\004a\n"), "a"); /* Ctrl-D must not end the shell */
    CHECK_STR(type("a\033[15~\033xb\303\251\001\005c\n"), "abc"); /* F5, Alt-x, UTF-8: ignored */

    /* the buffer holds 31 characters */
    CHECK_STR(type("0123456789012345678901234567890EXTRA\n"), "0123456789012345678901234567890");

    /* history */
    CHECK_STR(type(UP DOWN "a\n"), "a");
    epa_history_add(&history, "first");
    epa_history_add(&history, "second");
    epa_history_add(&history, "second");
    epa_history_add(&history, "  ");
    CHECK(history.count == 2);
    CHECK_STR(type(UP "\n"), "second");
    CHECK_STR(type(UP UP UP UP "\n"), "first");
    CHECK_STR(type("dra" UP UP DOWN DOWN DOWN "ft\n"), "draft");
    CHECK_STR(type(UP UP "!\n"), "first!");
    CHECK_STR(history.entries[0], "first");
    for (int i = 0; i < 250; i++) {
        char line[16];
        snprintf(line, sizeof(line), "cmd%d", i);
        epa_history_add(&history, line);
    }
    CHECK(history.count == EPA_HISTORY_MAX);
    CHECK_STR(history.entries[0], "cmd150");
    epa_history_free(&history);

    /* completion */
    CHECK_STR(type("vers\t\n"), "version ");
    CHECK_STR(type("hard\tcp\t--\t\n"), "hardware cpu --json ");
    CHECK_STR(type("help hard\tme\t\n"), "help hardware memory ");
    CHECK_STR(type("report \t\n"), "report json ");
    CHECK_STR(type("he\t\t\n"), "help ");
    CHECK_STR(type("re\t\n"), "re"); /* reboot, report: nothing in common to add */
    CHECK(strstr(output, "\nreport  reboot\n") != NULL);
    CHECK_STR(type("h\tx\n"), "hx");
    CHECK_STR(type("nope\t \t\n"), "nope ");
    CHECK_STR(type("vers x" LEFT LEFT "\t\n"), "version  x"); /* only what precedes the cursor */
    CHECK_STR(type("\"\t\n"), "\"");
    CHECK_STR(type("012345678901234567890 hard\t\n"), "012345678901234567890 hard");
    return TEST_RESULT();
}
