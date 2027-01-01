#ifndef EPA_FACT_H
#define EPA_FACT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/*
 * Ordered tree of facts. Modules fill it in; the renderers turn it into text or
 * JSON. Every add function accepts a NULL set (no-op), so a failed
 * epa_facts_add_group() needs no check: epa_facts_oom() on the root tells
 * whether anything was lost.
 */
typedef enum {
    EPA_FACT_STR,
    EPA_FACT_UINT,
    EPA_FACT_BYTES, /* JSON: plain number; text: human-readable size */
    EPA_FACT_BOOL,
    EPA_FACT_UNAVAILABLE, /* str holds the reason */
    EPA_FACT_GROUP,
    EPA_FACT_LIST /* children have no key */
} epa_fact_type_t;

typedef struct epa_fact epa_fact_t;

typedef struct epa_fact_set {
    epa_fact_t *first;
    epa_fact_t *last;
    struct epa_fact_set *root;
    bool oom;
} epa_fact_set_t;

struct epa_fact {
    epa_fact_type_t type;
    char *key;
    char *str;
    unsigned long long num;
    epa_fact_set_t children;
    epa_fact_t *next;
};

void epa_facts_init(epa_fact_set_t *set);
void epa_facts_free(epa_fact_set_t *set);
bool epa_facts_oom(const epa_fact_set_t *set);

/* Keys are snake_case; pass NULL as key when adding to a list. */
void epa_facts_add_str(epa_fact_set_t *set, const char *key, const char *value);
void epa_facts_add_uint(epa_fact_set_t *set, const char *key, unsigned long long value);
void epa_facts_add_bytes(epa_fact_set_t *set, const char *key, unsigned long long value);
void epa_facts_add_bool(epa_fact_set_t *set, const char *key, bool value);
void epa_facts_add_unavailable(epa_fact_set_t *set, const char *key, const char *reason);
epa_fact_set_t *epa_facts_add_group(epa_fact_set_t *set, const char *key);
epa_fact_set_t *epa_facts_add_list(epa_fact_set_t *set, const char *key);

/* Moves all facts of a root set into an empty group; from is left empty. */
void epa_facts_adopt(epa_fact_set_t *group, epa_fact_set_t *from);

const epa_fact_t *epa_facts_find(const epa_fact_set_t *set, const char *key);

/* Values may come from untrusted hardware: control characters and invalid
 * UTF-8 never reach the terminal or the JSON output unescaped. */
void epa_render_text(FILE *out, const epa_fact_set_t *set);
void epa_render_json(FILE *out, const epa_fact_set_t *set);

#endif
