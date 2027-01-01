#include "module_test.h"

#define GUID "8be4df61-93ca-11d2-aa0d-00e098032b8c"
#define VARS "/sys/firmware/efi/efivars/"
#define ACPI "/sys/firmware/acpi/tables/"

static void write_bytes(const char *root, const char *path, const void *data, size_t size) {
    char full[512];
    fixture_write(root, path, "");
    snprintf(full, sizeof(full), "%s%s", root, path);
    FILE *f = fopen(full, "wb");
    if (!f || fwrite(data, 1, size, f) != size || fclose(f) != 0) abort();
}

static void run(const char *root, epa_fact_set_t *facts) {
    run_area_module("firmware", "info", root, facts);
}

int main(void) {
    char *root = fixture_root();
    epa_fact_set_t facts;

    /* UEFI machine with everything */
    write_bytes(root, VARS "SecureBoot-" GUID, "\6\0\0\0\1", 5);
    write_bytes(root, VARS "SetupMode-" GUID, "\6\0\0\0\0", 5);
    fixture_write(root, "/sys/class/tpm/tpm0/tpm_version_major", "2\n");
    fixture_write(root, ACPI "FACP", "x");
    fixture_write(root, ACPI "TPM2", "x");
    fixture_write(root, ACPI "dynamic/SSDT9", "x");
    write_bytes(root, "/sys/firmware/dmi/tables/smbios_entry_point", "_SM3_\0\30\3\5\0\1\0", 12);
    static const unsigned char dmi[] =
        "\0\x0A\0\0\1\2\0\0\3\0" "ACME\0" "1.2\0" "01/02/2026\0" "\0"
        "\2\x08\0\0\1\2\0\3" "BoardCo\0" "X1\0" "SN9\0" "\0";
    write_bytes(root, "/sys/firmware/dmi/tables/DMI", dmi, sizeof(dmi) - 1);
    run(root, &facts);
    CHECK_STR(get(&facts, "boot_mode")->str, "UEFI");
    CHECK(get(&facts, "secure_boot")->type == EPA_FACT_BOOL && get(&facts, "secure_boot")->num == 1);
    CHECK(get(&facts, "secure_boot_setup_mode")->type == EPA_FACT_BOOL);
    CHECK_STR(get(&get(&facts, "tpm")->children, "version")->str, "2.0");
    CHECK_STR(get(&facts, "smbios_version")->str, "3.5");
    CHECK_STR(get(&get(&facts, "bios")->children, "release_date")->str, "01/02/2026");
    const epa_fact_set_t *board = &get(&facts, "board")->children;
    CHECK_STR(get(board, "product")->str, "X1");
    CHECK_STR(get(board, "serial")->str, "SN9");
    CHECK(get(board, "version")->type == EPA_FACT_UNAVAILABLE);
    CHECK_STR(get(&facts, "chassis")->str, "not reported by the firmware");
    CHECK(count(&facts, "acpi_tables") == 2);
    epa_facts_free(&facts);

    /* Malformed variable, TPM without a driver */
    write_bytes(root, VARS "SecureBoot-" GUID, "\6\0\0\0", 4);
    char cmd[300];
    snprintf(cmd, sizeof(cmd), "rm -r '%s/sys/class/tpm'", root);
    CHECK(system(cmd) == 0);
    run(root, &facts);
    CHECK_STR(get(&facts, "secure_boot")->str, "unexpected variable content");
    CHECK_STR(get(&facts, "tpm")->str, "announced by ACPI, but no driver claimed it");
    epa_facts_free(&facts);
    fixture_remove(root);

    /* UEFI boot, but efivarfs is not mounted (empty directory) */
    root = fixture_root();
    fixture_write(root, VARS ".hidden", "");
    run(root, &facts);
    CHECK_STR(get(&facts, "secure_boot")->str, "EFI variables are not accessible");
    epa_facts_free(&facts);
    fixture_remove(root);

    run("/nonexistent", &facts);
    CHECK_STR(get(&facts, "boot_mode")->str, "Legacy BIOS");
    CHECK_STR(get(&facts, "secure_boot")->str, "needs a UEFI boot");
    CHECK(get(&facts, "tpm")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(&facts, "bios")->type == EPA_FACT_UNAVAILABLE);
    epa_facts_free(&facts);
    return TEST_RESULT();
}
