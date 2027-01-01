/*
 * hardware usb: /sys/bus/usb/devices. Entries without ':' are devices (usbN is
 * a root hub); "<device>:<config>.<interface>" are their interfaces.
 */
#include "epa/source.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define DEVICES "/sys/bus/usb/devices"

static const char *class_name(unsigned long code) {
    switch (code) {
        case 0x01: return "Audio";
        case 0x02: return "Communications";
        case 0x03: return "Human interface device";
        case 0x05: return "Physical";
        case 0x06: return "Still imaging";
        case 0x07: return "Printer";
        case 0x08: return "Mass storage";
        case 0x09: return "Hub";
        case 0x0A: return "CDC data";
        case 0x0B: return "Smart card";
        case 0x0D: return "Content security";
        case 0x0E: return "Video";
        case 0x0F: return "Personal healthcare";
        case 0x10: return "Audio/video";
        case 0x11: return "Billboard";
        case 0xDC: return "Diagnostic";
        case 0xE0: return "Wireless controller";
        case 0xEF: return "Miscellaneous";
        case 0xFE: return "Application specific";
        case 0xFF: return "Vendor specific";
        default:   return "Unknown class";
    }
}

static void add_interface(const epa_module_ctx_t *ctx, epa_fact_set_t *list, const char *name) {
    char path[512], code[32];
    epa_fact_set_t *itf = epa_facts_add_group(list, NULL);
    epa_facts_add_str(itf, "id", name);
    snprintf(path, sizeof(path), DEVICES "/%s/bInterfaceClass", name);
    int err = epa_source_read(ctx, path, code, sizeof(code));
    if (err) {
        epa_facts_add_unavailable(itf, "class", strerror(err));
    } else {
        epa_facts_add_str(itf, "class", class_name(strtoul(code, NULL, 16)));
    }
    snprintf(path, sizeof(path), DEVICES "/%s/driver", name);
    epa_source_add_link_name(ctx, itf, "driver", path, "no driver bound");
}

static void add_device(const epa_module_ctx_t *ctx, epa_fact_set_t *list, const char *name,
                       char **names, int count) {
    /* The strings are optional in USB; the rest always exists. */
    static const struct { const char *key, *file, *reason; } ATTRS[] = {
        { "vendor_id", "idVendor", NULL },
        { "product_id", "idProduct", NULL },
        { "manufacturer", "manufacturer", "not provided by the device" },
        { "product", "product", "not provided by the device" },
        { "serial", "serial", "not provided by the device" },
        { "usb_version", "version", NULL },
        { "speed_mbps", "speed", NULL },
    };
    char path[512];
    epa_fact_set_t *dev = epa_facts_add_group(list, NULL);
    epa_facts_add_str(dev, "port", name);
    for (size_t i = 0; i < sizeof(ATTRS) / sizeof(ATTRS[0]); i++) {
        snprintf(path, sizeof(path), DEVICES "/%s/%s", name, ATTRS[i].file);
        if (ATTRS[i].reason) {
            epa_source_add_optional(ctx, dev, ATTRS[i].key, path, ATTRS[i].reason);
        } else {
            epa_source_add_str(ctx, dev, ATTRS[i].key, path);
        }
    }

    epa_fact_set_t *interfaces = epa_facts_add_list(dev, "interfaces");
    size_t len = strlen(name);
    for (int i = 0; i < count; i++) {
        /* Root hub interfaces are named "1-0:1.0" for usb1. */
        bool mine = strncmp(names[i], name, len) == 0 && names[i][len] == ':';
        if (!mine && strncmp(name, "usb", 3) == 0) {
            char prefix[32];
            int n = snprintf(prefix, sizeof(prefix), "%.20s-0:", name + 3);
            mine = strncmp(names[i], prefix, (size_t)n) == 0;
        }
        if (mine) {
            add_interface(ctx, interfaces, names[i]);
        }
    }
}

static int run(const epa_module_ctx_t *ctx, epa_fact_set_t *out) {
    char **names;
    int count = epa_source_list(ctx, DEVICES, &names);
    if (count < 0) {
        int err = errno;
        epa_facts_add_unavailable(out, "devices",
                                  err == ENOENT ? "no USB support" : strerror(err));
        return 0;
    }
    unsigned long long devices = 0;
    for (int i = 0; i < count; i++) {
        devices += !strchr(names[i], ':');
    }
    epa_facts_add_uint(out, "device_count", devices);
    epa_fact_set_t *list = epa_facts_add_list(out, "devices");
    for (int i = 0; i < count; i++) {
        if (!strchr(names[i], ':')) {
            add_device(ctx, list, names[i], names, count);
        }
    }
    epa_source_free_list(names, count);
    return 0;
}

const epa_module_t epa_module_hardware_usb = {
    .area = "hardware",
    .name = "usb",
    .help = "USB devices: IDs, names, speed, interfaces and drivers",
    .run = run,
};
