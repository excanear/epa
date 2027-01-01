#include "epa/source.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int full_path(const epa_module_ctx_t *ctx, const char *path, char *buf, size_t size) {
    int n = snprintf(buf, size, "%s%s", ctx->root, path);
    return n < 0 || (size_t)n >= size ? ENAMETOOLONG : 0;
}

FILE *epa_source_open(const epa_module_ctx_t *ctx, const char *path) {
    char full[PATH_MAX];
    int err = full_path(ctx, path, full, sizeof(full));
    if (err) {
        errno = err;
        return NULL;
    }
    return fopen(full, "re");
}

int epa_source_read(const epa_module_ctx_t *ctx, const char *path, char *buf, size_t size) {
    FILE *f = epa_source_open(ctx, path);
    if (!f) {
        return errno;
    }
    errno = 0;
    char *got = fgets(buf, (int)size, f);
    int err = got ? 0 : (ferror(f) && errno ? errno : ENODATA);
    fclose(f);
    if (err) {
        return err;
    }

    size_t start = strspn(buf, " \t\r\n");
    size_t len = strlen(buf + start);
    memmove(buf, buf + start, len + 1);
    while (len > 0 && isspace((unsigned char)buf[len - 1])) {
        buf[--len] = '\0';
    }
    return len ? 0 : ENODATA;
}

void epa_source_add_str(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                        const char *path) {
    char buf[512];
    int err = epa_source_read(ctx, path, buf, sizeof(buf));
    if (err) {
        epa_facts_add_unavailable(out, key, strerror(err));
    } else {
        epa_facts_add_str(out, key, buf);
    }
}

static int not_hidden(const struct dirent *entry) {
    return entry->d_name[0] != '.';
}

int epa_source_list(const epa_module_ctx_t *ctx, const char *path, char ***names) {
    char full[PATH_MAX];
    struct dirent **entries;
    int err = full_path(ctx, path, full, sizeof(full));
    if (err) {
        errno = err;
        return -1;
    }
    int count = scandir(full, &entries, not_hidden, alphasort);
    if (count < 0) {
        return -1;
    }

    *names = calloc((size_t)count + 1, sizeof(char *));
    bool failed = !*names;
    for (int i = 0; i < count; i++) {
        if (!failed && !((*names)[i] = strdup(entries[i]->d_name))) {
            failed = true;
        }
        free(entries[i]);
    }
    free(entries);
    if (failed) {
        if (*names) epa_source_free_list(*names, count);
        errno = ENOMEM;
        return -1;
    }
    return count;
}

void epa_source_free_list(char **names, int count) {
    for (int i = 0; i < count; i++) {
        free(names[i]);
    }
    free(names);
}
