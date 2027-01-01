#ifndef EPA_REPORT_H
#define EPA_REPORT_H

#include "epa/config.h"
#include "epa/module.h"

/* Bump when existing keys change meaning or disappear, not for new ones. */
#define EPA_REPORT_FORMAT_VERSION 1

typedef struct {
    char path[400];
    char sha256[65];
} epa_report_result_t;

/* Runs every module and writes <output_dir>/epa-report-<UTC time>.json, plus
 * <file>.sha256 in sha256sum format. Existing files are never overwritten, and
 * nothing is left behind on failure. Returns 0 or an errno value. */
int epa_report_write_json(const epa_module_ctx_t *ctx, const epa_config_t *config,
                          epa_report_result_t *result);

#endif
