#include "epa/source.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

void epa_source_add_optional(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                             const char *path, const char *reason) {
    char buf[512];
    if (epa_source_read(ctx, path, buf, sizeof(buf)) == 0) {
        epa_facts_add_str(out, key, buf);
    } else {
        epa_facts_add_unavailable(out, key, reason);
    }
}

int epa_source_read_all(const epa_module_ctx_t *ctx, const char *path, size_t max,
                        unsigned char **data, size_t *size) {
    FILE *f = epa_source_open(ctx, path);
    if (!f) {
        return errno;
    }
    unsigned char *buf = malloc(max + 1);
    if (!buf) {
        fclose(f);
        return ENOMEM;
    }
    errno = 0;
    size_t got = fread(buf, 1, max + 1, f);
    int err = ferror(f) ? (errno ? errno : EIO) : got > max ? EFBIG : got == 0 ? ENODATA : 0;
    fclose(f);
    if (err) {
        free(buf);
        return err;
    }
    *data = buf;
    *size = got;
    return 0;
}

int epa_source_link(const epa_module_ctx_t *ctx, const char *path, char *buf, size_t size) {
    char full[PATH_MAX];
    int err = full_path(ctx, path, full, sizeof(full));
    if (err) {
        return err;
    }
    ssize_t n = readlink(full, buf, size);
    if (n < 0) {
        return errno;
    }
    if ((size_t)n >= size) {
        return ENAMETOOLONG;
    }
    buf[n] = '\0';
    return 0;
}

void epa_source_add_link_name(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                              const char *path, const char *reason) {
    char target[PATH_MAX];
    if (epa_source_link(ctx, path, target, sizeof(target)) != 0) {
        epa_facts_add_unavailable(out, key, reason);
        return;
    }
    const char *slash = strrchr(target, '/');
    epa_facts_add_str(out, key, slash ? slash + 1 : target);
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
