#include "epa/process.h"
#include "test.h"

#include <errno.h>
#include <time.h>

static int sh(const char *script, int timeout_ms, size_t max, char **out) {
    char *argv[] = { "/bin/sh", "-c", (char *)script, NULL };
    return epa_process_run(argv, timeout_ms, max, out);
}

int main(void) {
    char *out = NULL;
    CHECK(sh("echo hello; echo noise >&2; exit 4", 5000, 100, &out) == 0);
    CHECK_STR(out, "hello\n");
    free(out);

    char *missing[] = { "/nonexistent/program", NULL };
    CHECK(epa_process_run(missing, 1000, 100, &out) == ENOENT);
    CHECK(sh("while :; do echo 1234567890; done", 5000, 100, &out) == EFBIG);

    time_t start = time(NULL);
    CHECK(sh("exec sleep 30", 200, 100, &out) == ETIMEDOUT);
    /* output closed, but the process lingers */
    CHECK(sh("exec >&-; exec sleep 30", 200, 100, &out) == ETIMEDOUT);
    CHECK(time(NULL) - start < 5);
    return TEST_RESULT();
}
