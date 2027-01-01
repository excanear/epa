#include "epa/cli.h"
#include "test.h"

static int exit_code;

/* Feeds input to a shell session and returns everything it printed. */
static char *session(const char *input) {
    char *buf = NULL;
    size_t size;
    epa_config_t config;
    epa_config_defaults(&config);
    strcpy(config.output_dir, "/proc/nope"); /* reports must fail, not land on the host */
    epa_shell_t sh = { .root = "/nonexistent", .config = &config };
    sh.in = fmemopen((void *)input, strlen(input), "r");
    sh.out = open_memstream(&buf, &size);
    exit_code = epa_shell_run(&sh);
    fclose(sh.in);
    fclose(sh.out);
    return buf;
}

static void expect(const char *input, int code, const char *text) {
    char *out = session(input);
    if (!strstr(out, text) || exit_code != code) {
        fprintf(stderr, "input: %s\nexit code %d, output:\n%s\nexpected %d and: %s\n", input,
                exit_code, out, code, text);
        test_failures++;
    }
    free(out);
}

int main(void) {
    expect("help\n", 0, "available commands:");
    expect("help\n", 0, "hardware cpu");
    expect("help reboot\n", 0, "usage: reboot");
    expect("help hardware cpu\n", 0, "usage: hardware cpu [--json]");
    expect("help nope\n", 0, "unknown command: nope");
    expect("version\n", 0, "EPA v");
    expect("nope\n", 0, "epa: unknown command: nope");
    expect("hardware\n", 0, "usage: hardware <module>");
    expect("hardware nope\n", 0, "unknown module: nope");
    expect("hardware cpu --xml\n", 0, "unknown option: --xml");
    expect("hardware cpu\n", 0, "not available (");
    expect("hardware \"cpu\n", 0, "missing closing quote");
    expect("reboot\nversion\n", EPA_SHELL_REBOOT, "epa# ");
    expect("config show\n", 0, "hostname      : epa-node\n");
    expect("config\n", 0, "usage: config show");
    expect("report xml\n", 0, "usage: report json");
    expect("report json\n", 0, "epa: report failed: ");
    expect("version\nversion\n\nhistory\n", 0, "   1  version\n   2  history\n");
    expect("reboot now\n", 0, "usage: reboot");

    char *out = session("exit\nversion\n");
    CHECK_STR(out, "epa# ");
    free(out);

    /* The tail of an overlong line must not run as a command of its own. */
    char line[400];
    memset(line, 'a', sizeof(line));
    strcpy(line + 255, "reboot\nversion\n");
    expect(line, 0, "epa: line too long\nepa# EPA v");
    return TEST_RESULT();
}
