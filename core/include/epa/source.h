#ifndef EPA_SOURCE_H
#define EPA_SOURCE_H

#include "epa/module.h"

/* Helpers to read /proc and /sys below ctx->root. */

/* Opens a file read-only; NULL with errno set on failure. */
FILE *epa_source_open(const epa_module_ctx_t *ctx, const char *path);

/* Reads the first line of a file without surrounding whitespace.
 * Returns 0 or an errno value (ENODATA if the file is empty). */
int epa_source_read(const epa_module_ctx_t *ctx, const char *path, char *buf, size_t size);

/* Adds the first line of a file as a string, or the reason it is missing. */
void epa_source_add_str(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                        const char *path);

/* Same, but any failure is reported as the given reason: for attributes whose
 * absence has a known meaning. */
void epa_source_add_optional(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                             const char *path, const char *reason);

/* Reads a whole (binary) file of at most max bytes into malloc'ed *data. */
int epa_source_read_all(const epa_module_ctx_t *ctx, const char *path, size_t max,
                        unsigned char **data, size_t *size);

/* Reads the target of a symbolic link. Returns 0 or an errno value. */
int epa_source_link(const epa_module_ctx_t *ctx, const char *path, char *buf, size_t size);

/* Adds the last component of a link target, e.g. a driver name. */
void epa_source_add_link_name(const epa_module_ctx_t *ctx, epa_fact_set_t *out, const char *key,
                              const char *path, const char *reason);

/* Lists a directory sorted by name, without dot entries. Returns the count or
 * -1 with errno set; release with epa_source_free_list(). */
int epa_source_list(const epa_module_ctx_t *ctx, const char *path, char ***names);
void epa_source_free_list(char **names, int count);

#endif
