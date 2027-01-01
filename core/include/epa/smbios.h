#ifndef EPA_SMBIOS_H
#define EPA_SMBIOS_H

#include "epa/module.h"

#include <stdint.h>

/* Raw SMBIOS structure table, as exported in /sys/firmware/dmi/tables/DMI.
 * The content is firmware-supplied: every access is bounds-checked. */
typedef struct {
    unsigned char *data;
    size_t size;
    size_t next;
} epa_smbios_t;

typedef struct {
    uint8_t type;
    uint8_t length;            /* of the formatted area, header included */
    const unsigned char *data; /* formatted area */
    const char *strings;       /* string set, NUL-separated */
    const char *strings_end;
} epa_smbios_entry_t;

/* Returns 0 or an errno value. Release with epa_smbios_close(). */
int epa_smbios_open(const epa_module_ctx_t *ctx, epa_smbios_t *table);
void epa_smbios_close(epa_smbios_t *table);

/* Advances to the next structure; false at the end or on corrupt data. */
bool epa_smbios_next(epa_smbios_t *table, epa_smbios_entry_t *entry);

/* Little-endian integer of 1, 2, 4 or 8 bytes; false if the structure is too
 * short to contain it. */
bool epa_smbios_uint(const epa_smbios_entry_t *entry, size_t offset, size_t bytes, uint64_t *value);

/* String referenced by the byte at offset, or NULL if absent or blank. */
const char *epa_smbios_str(const epa_smbios_entry_t *entry, size_t offset);

/* Adds that string, or an unavailable fact. */
void epa_smbios_add_str(epa_fact_set_t *out, const char *key, const epa_smbios_entry_t *entry,
                        size_t offset);

#endif
