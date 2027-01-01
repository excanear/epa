#ifndef EPA_MODULE_H
#define EPA_MODULE_H

#include "epa/fact.h"

typedef struct epa_module_ctx {
    const char *root; /* prefix for /proc and /sys: "" on the target, a fixture dir in tests */
} epa_module_ctx_t;

typedef struct epa_module {
    const char *area; /* "hardware" | "firmware" | "system" */
    const char *name; /* "cpu" | "memory" | ... */
    const char *help;
    /* Read-only. Missing data is reported with epa_facts_add_unavailable(), not
     * as an error; returns non-zero only if the module could not run at all. */
    int (*run)(const epa_module_ctx_t *ctx, epa_fact_set_t *out);
} epa_module_t;

/* NULL-terminated, grouped by area. */
extern const epa_module_t *const epa_modules[];

const epa_module_t *epa_module_find(const char *area, const char *name);
bool epa_module_area_exists(const char *area);

#endif
