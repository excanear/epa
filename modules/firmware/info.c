/*
 * firmware info: SMBIOS identity (types 0-3), boot mode, Secure Boot, TPM and
 * ACPI tables.
 */
#include "epa/smbios.h"
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define EFI "/sys/firmware/efi"
#define EFIVARS EFI "/efivars"
#define GLOBAL_GUID "8be4df61-93ca-11d2-aa0d-00e098032b8c"
#define ACPI_TABLES "/sys/firmware/acpi/tables"

static bool path_exists(const epa_module_ctx_t *ctx, const char *path) {
    FILE *f = epa_source_open(ctx, path);
    if (f) fclose(f);
    return f != NULL;
}

static void add_smbios_version(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    unsigned char *data;
    size_t size;
    char version[16];
    size_t at = 0;
    if (epa_source_read_all(ctx, "/sys/firmware/dmi/tables/smbios_entry_point", 64, &data, &size)) {
        epa_facts_add_unavailable(out, "smbios_version", "no SMBIOS table");
        return;
    }
    if (size >= 9 && memcmp(data, "_SM3_", 5) == 0) at = 7;
    else if (size >= 8 && memcmp(data, "_SM_", 4) == 0) at = 6;
    if (at) {
        snprintf(version, sizeof(version), "%u.%u", data[at], data[at + 1]);
        epa_facts_add_str(out, "smbios_version", version);
    } else {
        epa_facts_add_unavailable(out, "smbios_version", "unknown entry point format");
    }
    free(data);
}

static void add_smbios(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    static const struct {
        uint8_t type;
        const char *key;
        struct { const char *key; size_t offset; } strings[4];
    } GROUPS[] = {
        { 0, "bios", { { "vendor", 4 }, { "version", 5 }, { "release_date", 8 } } },
        { 1, "system", { { "manufacturer", 4 }, { "product", 5 }, { "version", 6 }, { "serial", 7 } } },
        { 2, "board", { { "manufacturer", 4 }, { "product", 5 }, { "version", 6 }, { "serial", 7 } } },
        { 3, "chassis", { { "manufacturer", 4 }, { "version", 6 }, { "serial", 7 }, { "asset_tag", 8 } } },
    };
    epa_smbios_t table;
    int err = epa_smbios_open(ctx, &table);
    for (size_t g = 0; g < sizeof(GROUPS) / sizeof(GROUPS[0]); g++) {
        if (err) {
            epa_facts_add_unavailable(out, GROUPS[g].key, "no SMBIOS table");
            continue;
        }
        epa_smbios_entry_t e;
        bool found = false;
        table.next = 0;
        while (!found && epa_smbios_next(&table, &e)) {
            found = e.type == GROUPS[g].type; /* the first one is the main board/chassis */
        }
        if (!found) {
            epa_facts_add_unavailable(out, GROUPS[g].key, "not reported by the firmware");
            continue;
        }
        epa_fact_set_t *group = epa_facts_add_group(out, GROUPS[g].key);
        for (size_t i = 0; i < 4 && GROUPS[g].strings[i].key; i++) {
            epa_smbios_add_str(group, GROUPS[g].strings[i].key, &e, GROUPS[g].strings[i].offset);
        }
    }
    if (!err) epa_smbios_close(&table);
}

/* EFI variables start with 4 bytes of attributes; these hold one byte more. */
static void add_efi_flag(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                         const char *path) {
    unsigned char *data;
    size_t size;
    int err = epa_source_read_all(ctx, path, 64, &data, &size);
    if (err) {
        epa_facts_add_unavailable(out, key,
                                  err == ENOENT ? "not reported by the firmware" : strerror(err));
        return;
    }
    if (size == 5 && data[4] <= 1) {
        epa_facts_add_bool(out, key, data[4] == 1);
    } else {
        epa_facts_add_unavailable(out, key, "unexpected variable content");
    }
    free(data);
}

static void add_boot(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, EFI, &names);
    if (count < 0) {
        /* A UEFI machine can also be booted this way, through its CSM. */
        epa_facts_add_str(out, "boot_mode", "Legacy BIOS");
        epa_facts_add_unavailable(out, "secure_boot", "needs a UEFI boot");
        epa_facts_add_unavailable(out, "secure_boot_setup_mode", "needs a UEFI boot");
        return;
    }
    epa_source_free_list(names, count);
    epa_facts_add_str(out, "boot_mode", "UEFI");

    count = epa_source_list(ctx, EFIVARS, &names);
    if (count <= 0) {
        if (count == 0) epa_source_free_list(names, count);
        epa_facts_add_unavailable(out, "secure_boot", "EFI variables are not accessible");
        epa_facts_add_unavailable(out, "secure_boot_setup_mode", "EFI variables are not accessible");
        return;
    }
    epa_source_free_list(names, count);
    add_efi_flag(ctx, out, "secure_boot", EFIVARS "/SecureBoot-" GLOBAL_GUID);
    add_efi_flag(ctx, out, "secure_boot_setup_mode", EFIVARS "/SetupMode-" GLOBAL_GUID);
}

static void add_tpm(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, "/sys/class/tpm", &names);
    if (count > 0) {
        char path[300], major[16];
        epa_fact_set_t *tpm = epa_facts_add_group(out, "tpm");
        epa_facts_add_bool(tpm, "present", true);
        snprintf(path, sizeof(path), "/sys/class/tpm/%s/tpm_version_major", names[0]);
        if (epa_source_read(ctx, path, major, sizeof(major)) == 0) {
            epa_facts_add_str(tpm, "version", strcmp(major, "1") == 0 ? "1.2" : "2.0");
        } else {
            epa_facts_add_unavailable(tpm, "version", "not reported by the kernel");
        }
    } else if (path_exists(ctx, ACPI_TABLES "/TPM2") || path_exists(ctx, ACPI_TABLES "/TCPA")) {
        epa_facts_add_unavailable(out, "tpm", "announced by ACPI, but no driver claimed it");
    } else {
        /* Cannot be told apart from one that is disabled in the setup. */
        epa_facts_add_unavailable(out, "tpm", "not found, or disabled in the firmware");
    }
    if (count >= 0) epa_source_free_list(names, count);
}

static void add_acpi(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, ACPI_TABLES, &names);
    if (count < 0) {
        int err = errno;
        epa_facts_add_unavailable(out, "acpi_tables", err == ENOENT ? "no ACPI" : strerror(err));
        return;
    }
    epa_fact_set_t *list = epa_facts_add_list(out, "acpi_tables");
    for (int i = 0; i < count; i++) {
        /* "data" and "dynamic" are directories */
        if (strcmp(names[i], "data") != 0 && strcmp(names[i], "dynamic") != 0) {
            epa_facts_add_str(list, NULL, names[i]);
        }
    }
    epa_source_free_list(names, count);
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    add_boot(ctx, out);
    add_tpm(ctx, out);
    add_smbios_version(ctx, out);
    add_smbios(ctx, out);
    add_acpi(ctx, out);
    return 0;
}

const epa_module_t epa_module_firmware_info = {
    .area = "firmware",
    .name = "info",
    .help = "BIOS/UEFI, board, Secure Boot, TPM and ACPI tables",
    .run = run,
};
