/*
 * hardware cpu: /proc/cpuinfo plus /sys/devices/system/cpu.
 *
 * Identity fields come from the first online CPU; machines whose CPUs disagree
 * on model or microcode are flagged through the uniform_* facts.
 */
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define SYS_CPU "/sys/devices/system/cpu"

enum { VENDOR, MODEL_NAME, FAMILY, MODEL, STEPPING, MICROCODE, MHZ, ADDRESS, FLAGS, FIELD_COUNT };

static const char *const FIELD_NAMES[FIELD_COUNT] = {
    [VENDOR] = "vendor_id",     [MODEL_NAME] = "model name", [FAMILY] = "cpu family",
    [MODEL] = "model",          [STEPPING] = "stepping",     [MICROCODE] = "microcode",
    [MHZ] = "cpu MHz",          [ADDRESS] = "address sizes", [FLAGS] = "flags",
};

typedef struct {
    long package;
    long core;
} topology_t;

typedef struct {
    char *field[FIELD_COUNT]; /* from the first CPU, NULL if not reported */
    bool mixed_model;
    bool mixed_microcode;
    topology_t *cpus;
    size_t cpu_count;
    bool topology_known;
} cpuinfo_t;

static void cpuinfo_free(cpuinfo_t *info) {
    for (int i = 0; i < FIELD_COUNT; i++) {
        free(info->field[i]);
    }
    free(info->cpus);
}

static int cpuinfo_line(cpuinfo_t *info, char *line) {
    char *colon = strchr(line, ':');
    if (!colon) {
        return 0;
    }
    char *end = colon;
    while (end > line && (end[-1] == ' ' || end[-1] == '\t')) end--;
    *end = '\0';
    char *value = colon + 1 + strspn(colon + 1, " \t");
    value[strcspn(value, "\n")] = '\0';

    if (strcmp(line, "processor") == 0) {
        topology_t *grown = realloc(info->cpus, (info->cpu_count + 1) * sizeof(*grown));
        if (!grown) {
            return ENOMEM;
        }
        info->cpus = grown;
        info->cpus[info->cpu_count++] = (topology_t){ -1, -1 };
        return 0;
    }
    if (info->cpu_count == 0) {
        return 0;
    }

    topology_t *cpu = &info->cpus[info->cpu_count - 1];
    if (strcmp(line, "physical id") == 0) {
        cpu->package = strtol(value, NULL, 10);
    } else if (strcmp(line, "core id") == 0) {
        cpu->core = strtol(value, NULL, 10);
    }

    for (int i = 0; i < FIELD_COUNT; i++) {
        if (strcmp(line, FIELD_NAMES[i]) != 0) {
            continue;
        }
        if (info->cpu_count == 1 && !info->field[i] && *value) {
            if (!(info->field[i] = strdup(value))) {
                return ENOMEM;
            }
        } else if (info->field[i] && strcmp(info->field[i], value) != 0) {
            if (i == MODEL_NAME) info->mixed_model = true;
            if (i == MICROCODE) info->mixed_microcode = true;
        }
    }
    return 0;
}

static int cpuinfo_read(const epa_module_ctx_t *ctx, cpuinfo_t *info) {
    FILE *f = epa_source_open(ctx, "/proc/cpuinfo");
    if (!f) {
        return errno;
    }

    char *line = NULL;
    size_t size = 0;
    int err = 0;
    errno = 0;
    while (!err && getline(&line, &size, f) >= 0) {
        err = cpuinfo_line(info, line);
    }
    if (!err && !feof(f)) {
        err = errno ? errno : EIO;
    }
    free(line);
    fclose(f);

    info->topology_known = info->cpu_count > 0;
    for (size_t i = 0; i < info->cpu_count; i++) {
        if (info->cpus[i].package < 0 || info->cpus[i].core < 0) {
            info->topology_known = false;
        }
    }
    return err;
}

static int topology_cmp(const void *a, const void *b) {
    const topology_t *x = a, *y = b;
    if (x->package != y->package) return x->package < y->package ? -1 : 1;
    if (x->core != y->core) return x->core < y->core ? -1 : 1;
    return 0;
}

static bool has_flag(const char *flags, const char *flag) {
    size_t len = strlen(flag);
    for (const char *p = flags; (p = strstr(p, flag)); p += len) {
        if ((p == flags || p[-1] == ' ') && (p[len] == ' ' || p[len] == '\0')) {
            return true;
        }
    }
    return false;
}

static void add_field(epa_fact_set_t *out, const char *key, const char *value) {
    if (value) {
        epa_facts_add_str(out, key, value);
    } else {
        epa_facts_add_unavailable(out, key, "not reported by the kernel");
    }
}

static void add_topology(epa_fact_set_t *out, cpuinfo_t *info) {
    if (!info->topology_known) {
        epa_facts_add_unavailable(out, "sockets", "topology not reported by the kernel");
        epa_facts_add_unavailable(out, "cores", "topology not reported by the kernel");
    } else {
        size_t sockets = 0, cores = 0;
        qsort(info->cpus, info->cpu_count, sizeof(*info->cpus), topology_cmp);
        for (size_t i = 0; i < info->cpu_count; i++) {
            if (i == 0 || info->cpus[i].package != info->cpus[i - 1].package) sockets++;
            if (i == 0 || topology_cmp(&info->cpus[i], &info->cpus[i - 1]) != 0) cores++;
        }
        epa_facts_add_uint(out, "sockets", sockets);
        epa_facts_add_uint(out, "cores", cores);
    }
    if (info->cpu_count) {
        epa_facts_add_uint(out, "logical_cpus_online", info->cpu_count);
    } else {
        epa_facts_add_unavailable(out, "logical_cpus_online", "not reported by the kernel");
    }
}

static void add_max_frequency(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char buf[64];
    int err = epa_source_read(ctx, SYS_CPU "/cpu0/cpufreq/cpuinfo_max_freq", buf, sizeof(buf));
    if (err) {
        epa_facts_add_unavailable(out, "max_mhz", "no cpufreq driver active");
    } else {
        epa_facts_add_uint(out, "max_mhz", strtoull(buf, NULL, 10) / 1000);
    }
}

static void add_flags(epa_fact_set_t *out, const char *flags) {
    /* The kernel hides vmx/svm when the firmware has disabled them. */
    if (!flags) {
        epa_facts_add_unavailable(out, "virtualization", "CPU flags not reported by the kernel");
        epa_facts_add_unavailable(out, "running_in_vm", "CPU flags not reported by the kernel");
        epa_facts_add_unavailable(out, "flags", "not reported by the kernel");
        return;
    }
    if (has_flag(flags, "vmx")) {
        epa_facts_add_str(out, "virtualization", "Intel VT-x");
    } else if (has_flag(flags, "svm")) {
        epa_facts_add_str(out, "virtualization", "AMD-V");
    } else {
        epa_facts_add_unavailable(out, "virtualization", "unsupported or disabled in firmware");
    }
    epa_facts_add_bool(out, "running_in_vm", has_flag(flags, "hypervisor"));

    static const struct { const char *key, *flag; } SECURITY[] = {
        { "no_execute", "nx" }, { "smep", "smep" },       { "smap", "smap" },
        { "umip", "umip" },     { "aes_ni", "aes" },      { "rdrand", "rdrand" },
        { "shadow_stack", "user_shstk" },                 { "branch_tracking", "ibt" },
    };
    epa_fact_set_t *security = epa_facts_add_group(out, "security_features");
    for (size_t i = 0; i < sizeof(SECURITY) / sizeof(SECURITY[0]); i++) {
        epa_facts_add_bool(security, SECURITY[i].key, has_flag(flags, SECURITY[i].flag));
    }

    epa_fact_set_t *list = epa_facts_add_list(out, "flags");
    for (const char *p = flags; *(p += strspn(p, " "));) {
        char flag[64];
        size_t len = strcspn(p, " ");
        snprintf(flag, sizeof(flag), "%.*s", (int)len, p);
        epa_facts_add_str(list, NULL, flag);
        p += len;
    }
}

static void add_caches(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    static const struct { const char *key, *file; } ATTRS[] = {
        { "level", "level" }, { "type", "type" }, { "size", "size" },
        { "ways", "ways_of_associativity" },      { "shared_with_cpus", "shared_cpu_list" },
    };
    char **names;
    int count = epa_source_list(ctx, SYS_CPU "/cpu0/cache", &names);
    if (count < 0) {
        epa_facts_add_unavailable(out, "cpu0_caches", strerror(errno));
        return;
    }
    epa_fact_set_t *list = epa_facts_add_list(out, "cpu0_caches");
    for (int i = 0; i < count; i++) {
        if (strncmp(names[i], "index", 5) != 0) {
            continue;
        }
        epa_fact_set_t *cache = epa_facts_add_group(list, NULL);
        for (size_t a = 0; a < sizeof(ATTRS) / sizeof(ATTRS[0]); a++) {
            char path[512];
            snprintf(path, sizeof(path), SYS_CPU "/cpu0/cache/%s/%s", names[i], ATTRS[a].file);
            epa_source_add_str(ctx, cache, ATTRS[a].key, path);
        }
    }
    epa_source_free_list(names, count);
}

static void add_vulnerabilities(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, SYS_CPU "/vulnerabilities", &names);
    if (count < 0) {
        epa_facts_add_unavailable(out, "vulnerabilities", strerror(errno));
        return;
    }
    epa_fact_set_t *group = epa_facts_add_group(out, "vulnerabilities");
    for (int i = 0; i < count; i++) {
        char path[512];
        snprintf(path, sizeof(path), SYS_CPU "/vulnerabilities/%s", names[i]);
        epa_source_add_str(ctx, group, names[i], path);
    }
    epa_source_free_list(names, count);
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    cpuinfo_t info = { 0 };
    int err = cpuinfo_read(ctx, &info);
    if (err == ENOMEM) {
        cpuinfo_free(&info);
        return err;
    }
    if (err) {
        epa_facts_add_unavailable(out, "cpuinfo", strerror(err));
    }

    add_field(out, "vendor", info.field[VENDOR]);
    add_field(out, "model_name", info.field[MODEL_NAME]);
    add_field(out, "family", info.field[FAMILY]);
    add_field(out, "model", info.field[MODEL]);
    add_field(out, "stepping", info.field[STEPPING]);
    if (info.field[MODEL_NAME]) {
        epa_facts_add_bool(out, "uniform_model", !info.mixed_model);
    }
    if (info.field[MICROCODE] && strcmp(info.field[MICROCODE], "0xffffffff") == 0) {
        epa_facts_add_unavailable(out, "microcode", "masked by the hypervisor (0xffffffff)");
    } else {
        add_field(out, "microcode", info.field[MICROCODE]);
        if (info.field[MICROCODE]) {
            epa_facts_add_bool(out, "uniform_microcode", !info.mixed_microcode);
        }
    }

    add_topology(out, &info);
    add_field(out, "current_mhz", info.field[MHZ]);
    add_max_frequency(ctx, out);
    add_field(out, "address_sizes", info.field[ADDRESS]);
    add_flags(out, info.field[FLAGS]);
    add_caches(ctx, out);
    add_vulnerabilities(ctx, out);

    cpuinfo_free(&info);
    return 0;
}

const epa_module_t epa_module_hardware_cpu = {
    .area = "hardware",
    .name = "cpu",
    .help = "model, topology, caches, features and known vulnerabilities",
    .run = run,
};
