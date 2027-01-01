#ifndef EPA_CONFIG_H
#define EPA_CONFIG_H

#include "epa/log.h"

/* /etc/epa.conf, see docs/config.md. */
typedef struct epa_config {
    char language[16];
    char hostname[65];
    char output_dir[256];
    char report_format[16];
    epa_log_level_t log_level;
} epa_config_t;

void epa_config_defaults(epa_config_t *config);

/* Applies a config file on top of the current values. Never fails: a missing
 * file, unknown keys and invalid values are logged and otherwise ignored. */
void epa_config_load(epa_config_t *config, const char *path);

#endif
