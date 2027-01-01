#include "epa/module.h"

#include <string.h>

extern const epa_module_t epa_module_hardware_cpu;

const epa_module_t *const epa_modules[] = {
    &epa_module_hardware_cpu,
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
