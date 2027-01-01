/*
 * hardware disk: /sys/block plus smartctl for identity and SMART health.
 *
 * Strictly read-only: disks are never mounted, and smartctl is only asked for
 * information (-i -H -A) - no self-tests, no settings changed.
 */
#include "epa/process.h"
#include "epa/source.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define SMARTCTL "/usr/sbin/smartctl"
#define SMART_TIMEOUT_MS 20000
#define SMART_MAX_OUTPUT (1024 * 1024)
#define SCSI_TYPE_OPTICAL 5

/* ---- smartctl --json=g output: one `json.path.to.key = value;` per line ---- */

/* Copies the value of a key, decoding strings. False if it is absent. */
static bool smart_get(const char *smart, const char *key, char *buf, size_t size) {
    char prefix[128];
    size_t len = (size_t)snprintf(prefix, sizeof(prefix), "json.%s = ", key);
    const char *line = smart;
    while (line && strncmp(line, prefix, len) != 0) {
        line = strchr(line, '\n');
        if (line) line++;
    }
    if (!line) {
        return false;
    }

    const char *p = line + len;
    bool quoted = *p == '"';
    size_t n = 0;
    if (quoted) p++;
    while (*p && *p != '\n' && *p != (quoted ? '"' : ';') && n + 1 < size) {
        if (quoted && *p == '\\' && p[1] && p[1] != '\n') {
            p++;
            buf[n++] = strchr("\"\\/", *p) ? *p : '?';
        } else {
            buf[n++] = *p;
        }
        p++;
    }
    while (n > 0 && buf[n - 1] == ' ') n--;
    buf[n] = '\0';
    return n > 0;
}

static bool smart_uint(const char *smart, const char *key, unsigned long long *value) {
    char buf[64];
    if (!smart_get(smart, key, buf, sizeof(buf)) || !isdigit((unsigned char)buf[0])) {
        return false;
    }
    *value = strtoull(buf, NULL, 10);
    return true;
}

static void smart_add_uint(epa_fact_set_t *out, const char *key, const char *smart,
                           const char *smart_key) {
    unsigned long long v;
    if (smart_uint(smart, smart_key, &v)) {
        epa_facts_add_uint(out, key, v);
    } else {
        epa_facts_add_unavailable(out, key, "not reported by the disk");
    }
}

static void smart_add_ata_attribute(epa_fact_set_t *out, const char *key, const char *smart,
                                    unsigned id) {
    for (unsigned i = 0;; i++) {
        char path[80];
        unsigned long long v;
        snprintf(path, sizeof(path), "ata_smart_attributes.table[%u].id", i);
        if (!smart_uint(smart, path, &v)) {
            epa_facts_add_unavailable(out, key, "not reported by the disk");
            return;
        }
        if (v == id) {
            snprintf(path, sizeof(path), "ata_smart_attributes.table[%u].raw.value", i);
            smart_add_uint(out, key, smart, path);
            return;
        }
    }
}

static void add_smart(epa_fact_set_t *out, const char *smart) {
#define NVME_LOG "nvme_smart_health_information_log."
    char buf[256];
    if (!smart_get(smart, "smart_status.passed", buf, sizeof(buf))) {
        bool disabled = smart_get(smart, "smart_support.enabled", buf, sizeof(buf)) &&
                        strcmp(buf, "false") == 0;
        bool available = !smart_get(smart, "smart_support.available", buf, sizeof(buf)) ||
                         strcmp(buf, "true") == 0;
        if (disabled && available) {
            epa_facts_add_unavailable(out, "smart", "SMART is disabled on this disk");
        } else if (smart_get(smart, "smartctl.messages[0].string", buf, sizeof(buf))) {
            epa_facts_add_unavailable(out, "smart", buf);
        } else {
            epa_facts_add_unavailable(out, "smart", "not supported by this disk");
        }
        return;
    }

    epa_fact_set_t *group = epa_facts_add_group(out, "smart");
    epa_facts_add_str(group, "health", strcmp(buf, "true") == 0 ? "passed" : "FAILED");
    smart_add_uint(group, "temperature_celsius", smart, "temperature.current");
    smart_add_uint(group, "power_on_hours", smart, "power_on_time.hours");
    smart_add_uint(group, "power_cycles", smart, "power_cycle_count");

    unsigned long long v;
    if (smart_uint(smart, "ata_smart_attributes.table[0].id", &v)) {
        smart_add_ata_attribute(group, "reallocated_sectors", smart, 5);
        smart_add_ata_attribute(group, "pending_sectors", smart, 197);
        smart_add_ata_attribute(group, "uncorrectable_sectors", smart, 198);
    }
    if (smart_uint(smart, NVME_LOG "critical_warning", &v)) {
        epa_facts_add_uint(group, "critical_warning", v);
        smart_add_uint(group, "percentage_used", smart, NVME_LOG "percentage_used");
        smart_add_uint(group, "available_spare_percent", smart, NVME_LOG "available_spare");
        smart_add_uint(group, "media_errors", smart, NVME_LOG "media_errors");
        smart_add_uint(group, "unsafe_shutdowns", smart, NVME_LOG "unsafe_shutdowns");
    }
}

/* ---- /sys/block ---- */

typedef struct {
    const epa_module_ctx_t *ctx;
    const char *name; /* in /sys/block */
} disk_t;

static bool disk_attr(const disk_t *disk, const char *attr, char *buf, size_t size) {
    char path[512];
    snprintf(path, sizeof(path), "/sys/block/%s/%s", disk->name, attr);
    return epa_source_read(disk->ctx, path, buf, size) == 0;
}

static bool disk_uint(const disk_t *disk, const char *attr, unsigned long long *value) {
    char buf[64];
    if (!disk_attr(disk, attr, buf, sizeof(buf)) || !isdigit((unsigned char)buf[0])) {
        return false;
    }
    *value = strtoull(buf, NULL, 10);
    return true;
}

static void disk_add_bool(epa_fact_set_t *out, const char *key, const disk_t *disk,
                          const char *attr) {
    unsigned long long v;
    if (disk_uint(disk, attr, &v)) {
        epa_facts_add_bool(out, key, v != 0);
    } else {
        epa_facts_add_unavailable(out, key, "not reported by the kernel");
    }
}

static const char *transport(const char *sysfs_target) {
    static const struct { const char *part, *name; } PARTS[] = {
        { "/usb", "USB" },   { "/nvme", "NVMe" },     { "/ata", "ATA" },
        { "/mmc", "MMC/SD" }, { "/virtio", "virtio" }, { "/host", "SCSI" },
    };
    for (size_t i = 0; i < sizeof(PARTS) / sizeof(PARTS[0]); i++) {
        if (strstr(sysfs_target, PARTS[i].part)) {
            return PARTS[i].name;
        }
    }
    return NULL;
}

static void add_identity(epa_fact_set_t *out, const disk_t *disk, const char *smart) {
    char buf[256], vendor[128], model[128];

    /* smartctl first: the kernel cuts ATA models to 16 characters. */
    if (smart_get(smart, "model_name", buf, sizeof(buf)) ||
        smart_get(smart, "scsi_model_name", buf, sizeof(buf))) {
        epa_facts_add_str(out, "model", buf);
    } else if (disk_attr(disk, "device/model", model, sizeof(model))) {
        bool has_vendor = disk_attr(disk, "device/vendor", vendor, sizeof(vendor)) &&
                          strncmp(vendor, "0x", 2) != 0;
        snprintf(buf, sizeof(buf), "%s%s%s", has_vendor ? vendor : "", has_vendor ? " " : "", model);
        epa_facts_add_str(out, "model", buf);
    } else {
        epa_facts_add_unavailable(out, "model", "not reported by the device");
    }

    if (smart_get(smart, "serial_number", buf, sizeof(buf)) ||
        disk_attr(disk, "device/serial", buf, sizeof(buf)) ||
        disk_attr(disk, "serial", buf, sizeof(buf))) {
        epa_facts_add_str(out, "serial", buf);
    } else {
        epa_facts_add_unavailable(out, "serial", "not reported by the device");
    }

    if (smart_get(smart, "firmware_version", buf, sizeof(buf)) ||
        disk_attr(disk, "device/firmware_rev", buf, sizeof(buf)) ||
        disk_attr(disk, "device/rev", buf, sizeof(buf))) {
        epa_facts_add_str(out, "firmware", buf);
    } else {
        epa_facts_add_unavailable(out, "firmware", "not reported by the device");
    }
}

static void add_type(epa_fact_set_t *out, const disk_t *disk, const char *bus, const char *smart,
                     bool optical) {
    unsigned long long v;
    if (optical) {
        epa_facts_add_str(out, "type", "Optical drive");
    } else if (bus && strcmp(bus, "NVMe") == 0) {
        epa_facts_add_str(out, "type", "SSD");
    } else if (smart_uint(smart, "rotation_rate", &v)) {
        epa_facts_add_str(out, "type", v ? "HDD" : "SSD");
    } else if (disk_uint(disk, "queue/rotational", &v) && v == 0) {
        epa_facts_add_str(out, "type", "SSD");
    } else {
        /* "rotational" is the kernel's default, so it proves nothing. */
        epa_facts_add_unavailable(out, "type", "not reported by the device");
    }
}

static int add_disk(epa_fact_set_t *list, const disk_t *disk, const char *sysfs_target) {
    char device[300];
    snprintf(device, sizeof(device), "/dev/%s", disk->name);
    for (char *p = device; (p = strchr(p, '!'));) *p = '/'; /* sysfs spelling of '/' */

    unsigned long long sectors = 0, scsi_type = 0;
    bool has_size = disk_uint(disk, "size", &sectors);
    bool optical = disk_uint(disk, "device/type", &scsi_type) && scsi_type == SCSI_TYPE_OPTICAL;
    const char *bus = transport(sysfs_target);

    char *smart = NULL;
    const char *no_smart = NULL;
    if (optical) {
        no_smart = "not applicable to optical drives";
    } else if (has_size && sectors == 0) {
        no_smart = "no medium";
    } else {
        char program[PATH_MAX];
        snprintf(program, sizeof(program), "%s" SMARTCTL, disk->ctx->root);
        char *argv[] = { program, "--json=g", "-i", "-H", "-A", device, NULL };
        int err = epa_process_run(argv, SMART_TIMEOUT_MS, SMART_MAX_OUTPUT, &smart);
        if (err == ENOMEM) {
            return err;
        }
        if (err) {
            no_smart = err == ENOENT      ? "smartctl is not installed"
                       : err == ETIMEDOUT ? "the disk did not answer in time"
                                          : strerror(err);
        } else if (strncmp(smart, "json", 4) != 0) {
            no_smart = "smartctl failed to run"; /* says nothing about the disk */
        }
    }

    epa_fact_set_t *out = epa_facts_add_group(list, NULL);
    epa_facts_add_str(out, "device", device);
    add_identity(out, disk, smart ? smart : "");
    add_type(out, disk, bus, smart ? smart : "", optical);
    if (bus) {
        epa_facts_add_str(out, "bus", bus);
    } else {
        epa_facts_add_unavailable(out, "bus", "unknown");
    }
    if (has_size) {
        epa_facts_add_bytes(out, "size_bytes", sectors * 512); /* always 512, by definition */
    } else {
        epa_facts_add_unavailable(out, "size_bytes", "not reported by the kernel");
    }
    unsigned long long block;
    if (disk_uint(disk, "queue/logical_block_size", &block)) {
        epa_facts_add_uint(out, "logical_block_size", block);
    }
    disk_add_bool(out, "removable", disk, "removable");
    disk_add_bool(out, "read_only", disk, "ro");

    if (no_smart) {
        epa_facts_add_unavailable(out, "smart", no_smart);
    } else {
        add_smart(out, smart);
    }
    free(smart);
    return 0;
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int err = 0, count = epa_source_list(ctx, "/sys/block", &names);
    if (count < 0) {
        epa_facts_add_unavailable(out, "disks", strerror(errno));
        return 0;
    }

    epa_fact_set_t *disks = epa_facts_add_list(out, "disks");
    epa_fact_set_t *virtual_devices = epa_facts_add_list(out, "virtual_devices");
    for (int i = 0; i < count && !err; i++) {
        char path[512], target[PATH_MAX];
        snprintf(path, sizeof(path), "/sys/block/%s", names[i]);
        if (epa_source_link(ctx, path, target, sizeof(target)) != 0) {
            target[0] = '\0';
        }
        if (strstr(target, "/devices/virtual/")) {
            epa_facts_add_str(virtual_devices, NULL, names[i]); /* loop, ram, dm, md... */
        } else {
            disk_t disk = { .ctx = ctx, .name = names[i] };
            err = add_disk(disks, &disk, target);
        }
    }
    epa_source_free_list(names, count);
    return err;
}

const epa_module_t epa_module_hardware_disk = {
    .area = "hardware",
    .name = "disk",
    .help = "disks: model, serial, size, type and SMART health",
    .run = run,
};
