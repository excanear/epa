#include "epa/cli.h"
#include "test.h"

static int split(const char *text, char *buf, char **argv, int max, const char **error) {
    strcpy(buf, text);
    return epa_args_split(buf, argv, max, error);
}

int main(void) {
    char buf[128], *argv[3];
    const char *error = NULL;

    CHECK(split("", buf, argv, 3, &error) == 0);
    CHECK(split(" \t\r\n", buf, argv, 3, &error) == 0);

    CHECK(split("  hardware \t cpu --json\r\n", buf, argv, 3, &error) == 3);
    CHECK_STR(argv[0], "hardware");
    CHECK_STR(argv[1], "cpu");
    CHECK_STR(argv[2], "--json");

    CHECK(split("a \"b c\"d \"\"", buf, argv, 3, &error) == 3);
    CHECK_STR(argv[1], "b cd");
    CHECK_STR(argv[2], "");

    CHECK(split("a \"b", buf, argv, 3, &error) == -1);
    CHECK_STR(error, "missing closing quote");
    CHECK(split("a b c d", buf, argv, 3, &error) == -1);
    CHECK_STR(error, "too many arguments");
    return TEST_RESULT();
}
