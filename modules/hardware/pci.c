/* hardware pci: /sys/bus/pci/devices. */
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define DEVICES "/sys/bus/pci/devices"

/* Most specific match wins: entries with a subclass come before the base class. */
static const struct { int base, sub; const char *name; } CLASSES[] = {
    { 0x01, 0x00, "SCSI controller" },       { 0x01, 0x01, "IDE controller" },
    { 0x01, 0x04, "RAID controller" },       { 0x01, 0x06, "SATA controller" },
    { 0x01, 0x07, "SAS controller" },        { 0x01, 0x08, "NVMe controller" },
    { 0x01, -1, "Storage controller" },      { 0x02, 0x00, "Ethernet controller" },
    { 0x02, 0x80, "Network controller" },    { 0x02, -1, "Network controller" },
    { 0x03, 0x00, "VGA controller" },        { 0x03, 0x02, "3D controller" },
    { 0x03, -1, "Display controller" },      { 0x04, 0x01, "Audio device" },
    { 0x04, 0x03, "HD Audio device" },       { 0x04, -1, "Multimedia device" },
    { 0x05, -1, "Memory controller" },       { 0x06, 0x00, "Host bridge" },
    { 0x06, 0x01, "ISA bridge" },            { 0x06, 0x04, "PCI bridge" },
    { 0x06, -1, "Bridge" },                  { 0x07, 0x00, "Serial controller" },
    { 0x07, -1, "Communication controller" }, { 0x08, 0x05, "SD host controller" },
    { 0x08, 0x06, "IOMMU" },                 { 0x08, -1, "System peripheral" },
    { 0x09, -1, "Input device controller" }, { 0x0A, -1, "Docking station" },
    { 0x0B, -1, "Processor" },               { 0x0C, 0x00, "FireWire controller" },
    { 0x0C, 0x03, "USB controller" },        { 0x0C, 0x05, "SMBus controller" },
    { 0x0C, -1, "Serial bus controller" },   { 0x0D, -1, "Wireless controller" },
    { 0x0E, -1, "Intelligent controller" },  { 0x0F, -1, "Satellite controller" },
    { 0x10, -1, "Encryption controller" },   { 0x11, -1, "Signal processing controller" },
    { 0x12, -1, "Processing accelerator" },  { 0x13, -1, "Instrumentation device" },
};

static const char *class_name(unsigned long code) {
    int base = (int)(code >> 16 & 0xFF), sub = (int)(code >> 8 & 0xFF);
    for (size_t i = 0; i < sizeof(CLASSES) / sizeof(CLASSES[0]); i++) {
        if (CLASSES[i].base == base && (CLASSES[i].sub == sub || CLASSES[i].sub < 0)) {
            return CLASSES[i].name;
        }
    }
    return "Unclassified device";
}

static void add_device(const epa_module_ctx_t *ctx, epa_fact_set_t *list, const char *address) {
    static const struct { const char *key, *file; } ATTRS[] = {
        { "class_code", "class" },     { "vendor_id", "vendor" },
        { "device_id", "device" },     { "subsystem_vendor_id", "subsystem_vendor" },
        { "subsystem_device_id", "subsystem_device" }, { "revision", "revision" },
    };
    char path[512], code[32];
    epa_fact_set_t *dev = epa_facts_add_group(list, NULL);
    epa_facts_add_str(dev, "address", address);

    snprintf(path, sizeof(path), DEVICES "/%s/class", address);
    int err = epa_source_read(ctx, path, code, sizeof(code));
    if (err) {
        epa_facts_add_unavailable(dev, "class", strerror(err));
    } else {
        epa_facts_add_str(dev, "class", class_name(strtoul(code, NULL, 16)));
    }
    for (size_t i = 0; i < sizeof(ATTRS) / sizeof(ATTRS[0]); i++) {
        snprintf(path, sizeof(path), DEVICES "/%s/%s", address, ATTRS[i].file);
        epa_source_add_str(ctx, dev, ATTRS[i].key, path);
    }
    snprintf(path, sizeof(path), DEVICES "/%s/driver", address);
    epa_source_add_link_name(ctx, dev, "driver", path, "no driver bound");
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, DEVICES, &names);
    if (count < 0) {
        int err = errno;
        epa_facts_add_unavailable(out, "devices", err == ENOENT ? "no PCI bus" : strerror(err));
        return 0;
    }
    epa_facts_add_uint(out, "device_count", (unsigned long long)count);
    epa_fact_set_t *list = epa_facts_add_list(out, "devices");
    for (int i = 0; i < count; i++) {
        add_device(ctx, list, names[i]);
    }
    epa_source_free_list(names, count);
    return 0;
}

const epa_module_t epa_module_hardware_pci = {
    .area = "hardware",
    .name = "pci",
    .help = "PCI devices: class, IDs and driver in use",
    .run = run,
};
