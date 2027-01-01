#include "module_test.h"

/* Stands in for smartctl; prints what the real one does with --json=g. */
static const char FAKE_SMARTCTL[] =
    "#!/bin/sh\n"
    "[ \"$1 $2 $3 $4\" = '--json=g -i -H -A' ] || { echo 'json.smartctl.messages[0].string = \"bad arguments\";'; exit 1; }\n"
    "case $5 in\n"
    "/dev/sda) cat <<'END'\n"
    "json = {};\n"
    "json.model_name = \"ACME \\\"Big\\\" Disk With A Long Name\";\n"
    "json.serial_number = \"S-123\";\n"
    "json.firmware_version = \"FW1\";\n"
    "json.rotation_rate = 7200;\n"
    "json.smart_status.passed = false;\n"
    "json.ata_smart_attributes.table[0].id = 1;\n"
    "json.ata_smart_attributes.table[0].raw.value = 99;\n"
    "json.ata_smart_attributes.table[1].id = 5;\n"
    "json.ata_smart_attributes.table[1].raw.value = 17;\n"
    "json.power_on_time.hours = 4242;\n"
    "json.temperature.current = 35;\n"
    "END\n"
    "exit 8;;\n"
    "/dev/nvme0n1) cat <<'END'\n"
    "json.smart_status.passed = true;\n"
    "json.nvme_smart_health_information_log.critical_warning = 0;\n"
    "json.nvme_smart_health_information_log.percentage_used = 3;\n"
    "END\n"
    ";;\n"
    "/dev/sdb) echo 'json.smart_support.available = true;'; echo 'json.smart_support.enabled = false;';;\n"
    "*) echo 'json.smartctl.messages[0].string = \"Unable to detect device type\";'; exit 1;;\n"
    "esac\n";

static void disk(const char *root, const char *name, const char *parent, const char *size) {
    char path[256], target[256];
    snprintf(path, sizeof(path), "/sys/devices/%s/block/%s/size", parent, name);
    fixture_write(root, path, size);
    snprintf(path, sizeof(path), "/sys/block/%s", name);
    snprintf(target, sizeof(target), "../devices/%s/block/%s", parent, name);
    fixture_link(root, path, target);
}

int main(void) {
    char *root = fixture_root();
    disk(root, "sda", "pci0000:00/0000:00:1f.2/ata1/host0/target0:0:0/0:0:0:0", "2000\n");
    fixture_write(root, "/sys/block/sda/device/model", "ACME \"Big\" Dis\n");
    fixture_write(root, "/sys/block/sda/ro", "0\n");
    disk(root, "sdb", "pci0000:00/0000:00:14.0/usb2/2-1/2-1:1.0/host1/target1:0:0/1:0:0:0", "8\n");
    fixture_write(root, "/sys/block/sdb/device/model", "Blade\n");
    fixture_write(root, "/sys/block/sdb/device/vendor", "SanDisk\n");
    fixture_write(root, "/sys/block/sdb/queue/rotational", "1\n");
    fixture_write(root, "/sys/block/sdb/removable", "1\n");
    disk(root, "sdc", "pci0000:00/0000:00:14.0/usb2/2-2/2-2:1.0/host2/target2:0:0/2:0:0:0", "0\n");
    disk(root, "sr0", "pci0000:00/0000:00:1f.2/ata2/host3/target3:0:0/3:0:0:0", "100\n");
    fixture_write(root, "/sys/block/sr0/device/type", "5\n");
    disk(root, "nvme0n1", "pci0000:00/0000:01:00.0/nvme/nvme0", "4000\n");
    fixture_write(root, "/sys/block/nvme0n1/device/model", "FastDrive\n");
    fixture_write(root, "/sys/block/nvme0n1/device/serial", "N-1\n");
    disk(root, "vda", "pci0000:00/0000:00:03.0/virtio0", "16\n");
    fixture_write(root, "/sys/block/vda/device/vendor", "0x1af4\n");
    disk(root, "loop0", "virtual", "0\n");

    epa_fact_set_t facts;
    run_module("disk", root, &facts);
    CHECK_STR(get(item(&facts, "disks", 1), "smart")->str, "smartctl is not installed");
    epa_facts_free(&facts);

    /* e.g. a missing shared library: must not be blamed on the disk */
    char path[256];
    snprintf(path, sizeof(path), "%s/usr/sbin/smartctl", root);
    fixture_write(root, "/usr/sbin/smartctl", "#!/bin/sh\nexit 127\n");
    CHECK(chmod(path, 0755) == 0);
    run_module("disk", root, &facts);
    CHECK_STR(get(item(&facts, "disks", 1), "smart")->str, "smartctl failed to run");
    epa_facts_free(&facts);

    fixture_write(root, "/usr/sbin/smartctl", FAKE_SMARTCTL);
    run_module("disk", root, &facts);
    CHECK(count(&facts, "disks") == 6);
    CHECK(count(&facts, "virtual_devices") == 1);

    const epa_fact_set_t *d = item(&facts, "disks", 0);
    CHECK_STR(get(d, "device")->str, "/dev/nvme0n1");
    CHECK_STR(get(d, "model")->str, "FastDrive");
    CHECK_STR(get(d, "serial")->str, "N-1");
    CHECK_STR(get(d, "type")->str, "SSD");
    CHECK_STR(get(d, "bus")->str, "NVMe");
    CHECK_STR(get(&get(d, "smart")->children, "health")->str, "passed");
    CHECK(get(&get(d, "smart")->children, "percentage_used")->num == 3);

    d = item(&facts, "disks", 1);
    CHECK_STR(get(d, "device")->str, "/dev/sda");
    CHECK_STR(get(d, "model")->str, "ACME \"Big\" Disk With A Long Name");
    CHECK_STR(get(d, "serial")->str, "S-123");
    CHECK_STR(get(d, "type")->str, "HDD");
    CHECK_STR(get(d, "bus")->str, "ATA");
    CHECK(get(d, "size_bytes")->num == 1024000);
    CHECK(get(d, "read_only")->num == 0);
    const epa_fact_set_t *smart = &get(d, "smart")->children;
    CHECK_STR(get(smart, "health")->str, "FAILED");
    CHECK(get(smart, "reallocated_sectors")->num == 17);
    CHECK(get(smart, "pending_sectors")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(smart, "power_on_hours")->num == 4242);
    CHECK(get(smart, "temperature_celsius")->num == 35);

    d = item(&facts, "disks", 2);
    CHECK_STR(get(d, "model")->str, "SanDisk Blade");
    CHECK_STR(get(d, "bus")->str, "USB");
    CHECK(get(d, "type")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(d, "removable")->num == 1);
    CHECK_STR(get(d, "smart")->str, "SMART is disabled on this disk");

    CHECK_STR(get(item(&facts, "disks", 3), "smart")->str, "no medium");
    d = item(&facts, "disks", 4);
    CHECK_STR(get(d, "type")->str, "Optical drive");
    CHECK_STR(get(d, "smart")->str, "not applicable to optical drives");
    d = item(&facts, "disks", 5);
    CHECK_STR(get(d, "bus")->str, "virtio");
    CHECK_STR(get(d, "smart")->str, "Unable to detect device type");
    epa_facts_free(&facts);
    fixture_remove(root);

    run_module("disk", "/nonexistent", &facts);
    CHECK(get(&facts, "disks")->type == EPA_FACT_UNAVAILABLE);
    epa_facts_free(&facts);
    return TEST_RESULT();
}
