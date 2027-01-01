/* hardware memory: /proc/meminfo plus SMBIOS types 16 (array) and 17 (device). */
#include "epa/smbios.h"
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define NOT_REPORTED "not reported by the firmware"
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const char *const ECC[] = {
    [1] = "Other", [2] = "Unknown", [3] = "None", [4] = "Parity",
    [5] = "Single-bit ECC", [6] = "Multi-bit ECC", [7] = "CRC",
};
static const char *const FORM[] = {
    [0x01] = "Other", [0x02] = "Unknown", [0x03] = "SIMM", [0x05] = "Chip",
    [0x09] = "DIMM", [0x0B] = "Row of chips", [0x0C] = "RIMM", [0x0D] = "SODIMM",
    [0x0F] = "FB-DIMM", [0x10] = "Die",
};
static const char *const TYPE[] = {
    [0x01] = "Other", [0x02] = "Unknown", [0x03] = "DRAM", [0x07] = "RAM",
    [0x0F] = "SDRAM", [0x12] = "DDR", [0x13] = "DDR2", [0x14] = "DDR2 FB-DIMM",
    [0x18] = "DDR3", [0x1A] = "DDR4", [0x1B] = "LPDDR", [0x1C] = "LPDDR2",
    [0x1D] = "LPDDR3", [0x1E] = "LPDDR4", [0x1F] = "Logical non-volatile device",
    [0x20] = "HBM", [0x21] = "HBM2", [0x22] = "DDR5", [0x23] = "LPDDR5",
};

static void add_enum(epa_fact_set_t *out, const char *key, const epa_smbios_entry_t *e,
                     size_t offset, const char *const *names, size_t count) {
    uint64_t v;
    if (!epa_smbios_uint(e, offset, 1, &v)) {
        epa_facts_add_unavailable(out, key, NOT_REPORTED);
    } else if (v < count && names[v]) {
        epa_facts_add_str(out, key, names[v]);
    } else {
        char buf[32];
        snprintf(buf, sizeof(buf), "unknown code 0x%02x", (unsigned)v);
        epa_facts_add_str(out, key, buf);
    }
}

/* Speeds are 16-bit with a 32-bit extension when that overflows (SMBIOS 3.3). */
static void add_speed(epa_fact_set_t *out, const char *key, const epa_smbios_entry_t *e,
                      size_t offset, size_t extended) {
    uint64_t v = 0;
    if (epa_smbios_uint(e, offset, 2, &v) && v == 0xFFFF && !epa_smbios_uint(e, extended, 4, &v)) {
        v = 0;
    }
    if (v) {
        epa_facts_add_uint(out, key, v);
    } else {
        epa_facts_add_unavailable(out, key, NOT_REPORTED);
    }
}

static void add_array(epa_fact_set_t *list, const epa_smbios_entry_t *e) {
    uint64_t v;
    epa_fact_set_t *array = epa_facts_add_group(list, NULL);
    if (epa_smbios_uint(e, 0x0D, 2, &v)) {
        epa_facts_add_uint(array, "slots", v);
    } else {
        epa_facts_add_unavailable(array, "slots", NOT_REPORTED);
    }

    bool known = epa_smbios_uint(e, 0x07, 4, &v);
    if (known && v == 0x80000000) {
        known = epa_smbios_uint(e, 0x0F, 8, &v);
    } else {
        v *= 1024;
    }
    if (known && v) {
        epa_facts_add_bytes(array, "max_capacity_bytes", v);
    } else {
        epa_facts_add_unavailable(array, "max_capacity_bytes", NOT_REPORTED);
    }
    add_enum(array, "error_correction", e, 0x06, ECC, COUNT(ECC));
}

typedef enum { SIZE_EMPTY, SIZE_UNKNOWN, SIZE_KNOWN } size_state_t;

static size_state_t device_size(const epa_smbios_entry_t *e, uint64_t *bytes) {
    uint64_t v;
    if (!epa_smbios_uint(e, 0x0C, 2, &v) || v == 0xFFFF) return SIZE_UNKNOWN;
    if (v == 0) return SIZE_EMPTY;
    if (v == 0x7FFF) {
        if (!epa_smbios_uint(e, 0x1C, 4, &v)) return SIZE_UNKNOWN;
        *bytes = (v & 0x7FFFFFFF) << 20;
    } else {
        *bytes = (v & 0x8000) ? (v & 0x7FFF) << 10 : v << 20;
    }
    return SIZE_KNOWN;
}

static void add_device(epa_fact_set_t *list, const epa_smbios_entry_t *e, uint64_t *total,
                       bool *total_known) {
    uint64_t bytes = 0;
    size_state_t state = device_size(e, &bytes);
    epa_fact_set_t *dev = epa_facts_add_group(list, NULL);
    epa_smbios_add_str(dev, "slot", e, 0x10);
    epa_smbios_add_str(dev, "bank", e, 0x11);
    epa_facts_add_bool(dev, "installed", state != SIZE_EMPTY);
    if (state == SIZE_EMPTY) {
        return;
    }
    if (state == SIZE_KNOWN) {
        epa_facts_add_bytes(dev, "size_bytes", bytes);
        *total += bytes;
    } else {
        epa_facts_add_unavailable(dev, "size_bytes", NOT_REPORTED);
        *total_known = false;
    }
    add_enum(dev, "type", e, 0x12, TYPE, COUNT(TYPE));
    add_enum(dev, "form_factor", e, 0x0E, FORM, COUNT(FORM));
    add_speed(dev, "max_speed_mts", e, 0x15, 0x54);
    add_speed(dev, "configured_speed_mts", e, 0x20, 0x58);
    epa_smbios_add_str(dev, "manufacturer", e, 0x17);
    epa_smbios_add_str(dev, "part_number", e, 0x1A);
    epa_smbios_add_str(dev, "serial", e, 0x18);
}

static void add_smbios(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    epa_smbios_t table;
    int err = epa_smbios_open(ctx, &table);
    if (err) {
        epa_facts_add_unavailable(out, "installed_bytes", "no SMBIOS table");
        epa_facts_add_unavailable(out, "arrays", strerror(err));
        epa_facts_add_unavailable(out, "modules", strerror(err));
        return;
    }

    epa_smbios_entry_t e;
    uint64_t total = 0;
    bool total_known = true;
    epa_fact_set_t *arrays = epa_facts_add_list(out, "arrays");
    while (epa_smbios_next(&table, &e)) {
        uint64_t use;
        if (e.type == 16 && epa_smbios_uint(&e, 0x05, 1, &use) && use == 3) { /* system memory */
            add_array(arrays, &e);
        }
    }

    table.next = 0;
    bool any = false;
    epa_fact_set_t *modules = epa_facts_add_list(out, "modules");
    while (epa_smbios_next(&table, &e)) {
        if (e.type == 17) {
            add_device(modules, &e, &total, &total_known);
            any = true;
        }
    }
    if (any && total_known) {
        epa_facts_add_bytes(out, "installed_bytes", total);
    } else {
        epa_facts_add_unavailable(out, "installed_bytes", NOT_REPORTED);
    }
    epa_smbios_close(&table);
}

static bool meminfo(const epa_module_ctx_t *ctx, const char *key, unsigned long long *bytes) {
    FILE *f = epa_source_open(ctx, "/proc/meminfo");
    char line[256];
    bool found = false;
    size_t len = strlen(key);
    while (f && !found && fgets(line, sizeof(line), f)) {
        if (strncmp(line, key, len) == 0 && line[len] == ':') {
            *bytes = strtoull(line + len + 1, NULL, 10) * 1024;
            found = true;
        }
    }
    if (f) fclose(f);
    return found;
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    unsigned long long total, available;
    bool has_total = meminfo(ctx, "MemTotal", &total);
    bool has_available = meminfo(ctx, "MemAvailable", &available);

    /* Less than installed: firmware and kernel reserve some of it. */
    if (has_total) {
        epa_facts_add_bytes(out, "usable_bytes", total);
    } else {
        epa_facts_add_unavailable(out, "usable_bytes", "not reported by the kernel");
    }
    if (has_total && has_available && available <= total) {
        epa_facts_add_bytes(out, "used_bytes", total - available);
        epa_facts_add_bytes(out, "available_bytes", available);
    } else {
        epa_facts_add_unavailable(out, "used_bytes", "not reported by the kernel");
        epa_facts_add_unavailable(out, "available_bytes", "not reported by the kernel");
    }
    add_smbios(ctx, out);
    return 0;
}

const epa_module_t epa_module_hardware_memory = {
    .area = "hardware",
    .name = "memory",
    .help = "total and used RAM, slots and installed modules",
    .run = run,
};
