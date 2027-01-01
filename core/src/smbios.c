#include "epa/smbios.h"
#include "epa/source.h"

#include <stdlib.h>
#include <string.h>

#define MAX_TABLE (1024 * 1024)
#define TYPE_END 127

int epa_smbios_open(const epa_module_ctx_t *ctx, epa_smbios_t *table) {
    memset(table, 0, sizeof(*table));
    return epa_source_read_all(ctx, "/sys/firmware/dmi/tables/DMI", MAX_TABLE, &table->data,
                               &table->size);
}

void epa_smbios_close(epa_smbios_t *table) {
    free(table->data);
    memset(table, 0, sizeof(*table));
}

bool epa_smbios_next(epa_smbios_t *table, epa_smbios_entry_t *entry) {
    size_t left = table->size - table->next;
    if (left < 4) {
        return false;
    }
    const unsigned char *p = table->data + table->next;
    size_t length = p[1];
    if (length < 4 || length > left || p[0] == TYPE_END) {
        return false;
    }

    /* The string set ends with two NULs (also when it is empty). */
    size_t end = length;
    while (end + 1 < left && (p[end] || p[end + 1])) end++;
    if (end + 1 >= left) {
        return false;
    }

    entry->type = p[0];
    entry->length = (uint8_t)length;
    entry->data = p;
    entry->strings = (const char *)p + length;
    entry->strings_end = (const char *)p + end + 1;
    table->next += end + 2;
    return true;
}

bool epa_smbios_uint(const epa_smbios_entry_t *entry, size_t offset, size_t bytes, uint64_t *value) {
    if (offset + bytes > entry->length) {
        return false;
    }
    *value = 0;
    for (size_t i = bytes; i-- > 0;) {
        *value = *value << 8 | entry->data[offset + i];
    }
    return true;
}

const char *epa_smbios_str(const epa_smbios_entry_t *entry, size_t offset) {
    uint64_t index;
    if (!epa_smbios_uint(entry, offset, 1, &index) || index == 0) {
        return NULL;
    }
    const char *s = entry->strings;
    while (--index > 0 && s < entry->strings_end) {
        s += strlen(s) + 1;
    }
    if (s >= entry->strings_end || s[strspn(s, " ")] == '\0') {
        return NULL;
    }
    return s;
}

void epa_smbios_add_str(epa_fact_set_t *out, const char *key, const epa_smbios_entry_t *entry,
                        size_t offset) {
    const char *s = epa_smbios_str(entry, offset);
    if (s) {
        epa_facts_add_str(out, key, s);
    } else {
        epa_facts_add_unavailable(out, key, "not reported by the firmware");
    }
}
