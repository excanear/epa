/*
 * system info: the running EPA itself - not any system installed on the
 * machine's disks, which EPA does not touch.
 */
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef EPA_VERSION
#define EPA_VERSION "dev"
#endif

static void add_uptime(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char buf[64];
    int err = epa_source_read(ctx, "/proc/uptime", buf, sizeof(buf));
    if (err) {
        epa_facts_add_unavailable(out, "uptime_seconds", strerror(err));
    } else {
        epa_facts_add_uint(out, "uptime_seconds", strtoull(buf, NULL, 10));
    }
}

static void add_clock(epa_fact_set_t *out) {
    char buf[32];
    time_t now = time(NULL);
    struct tm tm;
    gmtime_r(&now, &tm);
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    epa_facts_add_str(out, "clock_utc", buf);
}

/* /proc/mounts writes blanks and backslashes as \ooo. */
static void unescape(char *s) {
    char *out = s;
    while (*s) {
        if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' &&
            s[3] >= '0' && s[3] <= '7') {
            *out++ = (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0'));
            s += 4;
        } else {
            *out++ = *s++;
        }
    }
    *out = '\0';
}

static int add_mounts(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    FILE *f = epa_source_open(ctx, "/proc/mounts");
    if (!f) {
        epa_facts_add_unavailable(out, "mounts", strerror(errno));
        return 0;
    }
    epa_fact_set_t *list = epa_facts_add_list(out, "mounts");
    char *line = NULL;
    size_t size = 0;
    errno = 0;
    while (getline(&line, &size, f) >= 0) {
        char *save, *source = strtok_r(line, " ", &save), *target = strtok_r(NULL, " ", &save),
             *type = strtok_r(NULL, " ", &save), *options = strtok_r(NULL, " ", &save);
        if (!options) {
            continue;
        }
        unescape(source);
        unescape(target);
        epa_fact_set_t *mount = epa_facts_add_group(list, NULL);
        epa_facts_add_str(mount, "target", target);
        epa_facts_add_str(mount, "source", source);
        epa_facts_add_str(mount, "type", type);
        epa_facts_add_bool(mount, "read_only",
                           strncmp(options, "ro", 2) == 0 && (options[2] == ',' || !options[2]));
    }
    int err = feof(f) ? 0 : errno ? errno : EIO;
    free(line);
    fclose(f);
    return err;
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    epa_facts_add_str(out, "epa_version", EPA_VERSION);
    epa_source_add_str(ctx, out, "hostname", "/proc/sys/kernel/hostname");
    epa_source_add_str(ctx, out, "kernel_release", "/proc/sys/kernel/osrelease");
    epa_source_add_str(ctx, out, "kernel_build", "/proc/sys/kernel/version");
    epa_source_add_str(ctx, out, "architecture", "/proc/sys/kernel/arch");
    epa_source_add_str(ctx, out, "kernel_command_line", "/proc/cmdline");
    add_uptime(ctx, out);
    add_clock(out);
    return add_mounts(ctx, out);
}

const epa_module_t epa_module_system_info = {
    .area = "system",
    .name = "info",
    .help = "the running EPA: version, kernel, uptime, clock, mounts",
    .run = run,
};
