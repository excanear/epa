#include "module_test.h"

#define DEV "/sys/bus/pci/devices/"

int main(void) {
    char *root = fixture_root();
    fixture_write(root, DEV "0000:00:1f.2/class", "0x010601\n");
    fixture_write(root, DEV "0000:00:1f.2/vendor", "0x8086\n");
    fixture_write(root, DEV "0000:00:1f.2/device", "0x2922\n");
    fixture_write(root, DEV "0000:00:1f.2/subsystem_vendor", "0x1af4\n");
    fixture_write(root, DEV "0000:00:1f.2/subsystem_device", "0x1100\n");
    fixture_write(root, DEV "0000:00:1f.2/revision", "0x02\n");
    fixture_link(root, DEV "0000:00:1f.2/driver", "../../../bus/pci/drivers/ahci");
    fixture_write(root, DEV "0000:00:02.0/class", "0x0c0999\n"); /* unknown subclass */
    fixture_write(root, DEV "0000:00:03.0/class", "0xff0000\n");

    epa_fact_set_t facts;
    run_module("pci", root, &facts);
    CHECK(get(&facts, "device_count")->num == 3);
    CHECK_STR(get(item(&facts, "devices", 0), "class")->str, "Serial bus controller");
    CHECK_STR(get(item(&facts, "devices", 0), "driver")->str, "no driver bound");
    CHECK_STR(get(item(&facts, "devices", 1), "class")->str, "Unclassified device");
    const epa_fact_set_t *d = item(&facts, "devices", 2);
    CHECK_STR(get(d, "address")->str, "0000:00:1f.2");
    CHECK_STR(get(d, "class")->str, "SATA controller");
    CHECK_STR(get(d, "vendor_id")->str, "0x8086");
    CHECK_STR(get(d, "device_id")->str, "0x2922");
    CHECK_STR(get(d, "driver")->str, "ahci");
    epa_facts_free(&facts);
    fixture_remove(root);

    run_module("pci", "/nonexistent", &facts);
    CHECK_STR(get(&facts, "devices")->str, "no PCI bus");
    epa_facts_free(&facts);
    return TEST_RESULT();
}
