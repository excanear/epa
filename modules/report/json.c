#include "epa/report.h"
#include "epa/sha256.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef EPA_VERSION
#define EPA_VERSION "dev"
#endif

static int make_dirs(const char *dir) {
    char path[300];
    if ((size_t)snprintf(path, sizeof(path), "%s", dir) >= sizeof(path)) {
        return ENAMETOOLONG;
    }
    for (char *p = path + 1;; p++) {
        if (*p == '/' || *p == '\0') {
            char saved = *p;
            *p = '\0';
            if (mkdir(path, 0755) != 0 && errno != EEXIST) return errno;
            if (saved == '\0') return 0;
            *p = saved;
        }
    }
}

/* Creates a new file with the given content, or nothing at all. */
static int write_new_file(const char *path, const char *data, size_t size) {
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) {
        return errno;
    }
    int err = 0;
    while (size > 0 && !err) {
        ssize_t n = write(fd, data, size);
        if (n >= 0) {
            data += n;
            size -= (size_t)n;
        } else if (errno != EINTR) {
            err = errno;
        }
    }
    if (!err && fsync(fd) != 0) err = errno;
    if (close(fd) != 0 && !err) err = errno;
    if (err) unlink(path);
    return err;
}

static void collect(const epa_module_ctx_t *ctx, epa_fact_set_t *facts) {
    epa_fact_set_t *area = NULL;
    const char *area_name = "";
    for (size_t i = 0; epa_modules[i]; i++) {
        const epa_module_t *m = epa_modules[i];
        if (strcmp(m->area, area_name) != 0) {
            area_name = m->area;
            area = epa_facts_add_group(facts, area_name);
        }
        epa_fact_set_t part;
        epa_facts_init(&part);
        int err = m->run(ctx, &part);
        if (epa_facts_oom(&part)) err = ENOMEM;
        if (err) {
            /* One broken module must not cost the rest of the report. */
            epa_facts_add_unavailable(area, m->name, strerror(err));
            epa_facts_free(&part);
        } else {
            epa_facts_adopt(epa_facts_add_group(area, m->name), &part);
        }
    }
}

static int render(const epa_module_ctx_t *ctx, const struct tm *now, char **json, size_t *size) {
    epa_fact_set_t facts;
    epa_facts_init(&facts);

    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", now);
    epa_fact_set_t *head = epa_facts_add_group(&facts, "report");
    epa_facts_add_uint(head, "format_version", EPA_REPORT_FORMAT_VERSION);
    epa_facts_add_str(head, "epa_version", EPA_VERSION);
    epa_facts_add_str(head, "generated_at", stamp);
    collect(ctx, &facts);

    int err = epa_facts_oom(&facts) ? ENOMEM : 0;
    FILE *f = err ? NULL : open_memstream(json, size);
    if (f) {
        epa_render_json(f, &facts);
        bool failed = ferror(f) != 0;
        if (fclose(f) != 0 || failed) {
            free(*json);
            err = ENOMEM;
        }
    } else if (!err) {
        err = errno;
    }
    epa_facts_free(&facts);
    return err;
}

int epa_report_write_json(const epa_module_ctx_t *ctx, const epa_config_t *config,
                          epa_report_result_t *result) {
    time_t t = time(NULL);
    struct tm now;
    gmtime_r(&t, &now);

    int err = make_dirs(config->output_dir);
    if (err) {
        return err;
    }
    char *json;
    size_t size;
    if ((err = render(ctx, &now, &json, &size))) {
        return err;
    }

    /* No ':' in the name: FAT and NTFS, where reports end up, forbid it. */
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H-%M-%SZ", &now);
    err = EEXIST;
    for (int n = 1; err == EEXIST && n < 100; n++) {
        char suffix[8] = "";
        if (n > 1) snprintf(suffix, sizeof(suffix), "-%d", n);
        snprintf(result->path, sizeof(result->path), "%s/epa-report-%s%s.json", config->output_dir,
                 stamp, suffix);
        err = write_new_file(result->path, json, size);
    }
    if (!err) {
        char sum_path[420], sum[500];
        epa_sha256_hex(json, size, result->sha256);
        snprintf(sum_path, sizeof(sum_path), "%s.sha256", result->path);
        int n = snprintf(sum, sizeof(sum), "%s  %s\n", result->sha256,
                         strrchr(result->path, '/') + 1);
        if ((err = write_new_file(sum_path, sum, (size_t)n))) {
            unlink(result->path);
        }
    }
    free(json);
    return err;
}
