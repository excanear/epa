#include "epa/module.h"

#include <string.h>

extern const epa_module_t epa_module_hardware_cpu;
extern const epa_module_t epa_module_hardware_memory;
extern const epa_module_t epa_module_hardware_pci;
extern const epa_module_t epa_module_hardware_usb;
extern const epa_module_t epa_module_hardware_disk;
extern const epa_module_t epa_module_firmware_info;
extern const epa_module_t epa_module_system_info;

const epa_module_t *const epa_modules[] = {
    &epa_module_hardware_cpu,
    &epa_module_hardware_memory,
    &epa_module_hardware_pci,
    &epa_module_hardware_usb,
    &epa_module_hardware_disk,
    &epa_module_firmware_info,
    &epa_module_system_info,
    NULL,
};

const epa_module_t *epa_module_find(const char *area, const char *name) {
    for (size_t i = 0; epa_modules[i]; i++) {
        if (strcmp(epa_modules[i]->area, area) == 0 && strcmp(epa_modules[i]->name, name) == 0) {
            return epa_modules[i];
        }
    }
    return NULL;
}

bool epa_module_area_exists(const char *area) {
    for (size_t i = 0; epa_modules[i]; i++) {
        if (strcmp(epa_modules[i]->area, area) == 0) {
            return true;
        }
    }
    return false;
}
