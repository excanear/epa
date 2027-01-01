#ifndef EPA_TEST_H
#define EPA_TEST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int test_failures;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            test_failures++; \
        } \
    } while (0)

#define CHECK_STR(got, want) \
    do { \
        const char *g_ = (got), *w_ = (want); \
        if (!g_ || strcmp(g_, w_) != 0) { \
            fprintf(stderr, "%s:%d: got:\n%s\nwant:\n%s\n", __FILE__, __LINE__, g_ ? g_ : "(null)", w_); \
            test_failures++; \
        } \
    } while (0)

#define TEST_RESULT() (test_failures ? 1 : 0)

/* Fake /proc and /sys trees are created at run time: real sysfs names such as
 * 0000:00:1f.2 cannot be checked out on Windows. */
static inline char *fixture_root(void) {
    char *root = strdup("/tmp/epa-test-XXXXXX");
    if (!root || !mkdtemp(root)) abort();
    return root;
}

static inline void fixture_write(const char *root, const char *path, const char *content) {
    char full[1024];
    snprintf(full, sizeof(full), "%s%s", root, path);
    for (char *p = full + strlen(root) + 1; (p = strchr(p, '/')); p++) {
        *p = '\0';
        mkdir(full, 0755);
        *p = '/';
    }
    FILE *f = fopen(full, "w");
    if (!f || fputs(content, f) < 0 || fclose(f) != 0) abort();
}

static inline void fixture_remove(char *root) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd), "rm -rf -- '%s'", root);
    if (system(cmd) != 0) abort();
    free(root);
}

#endif
