#include "epa/fact.h"

#include <stdlib.h>
#include <string.h>

void epa_facts_init(epa_fact_set_t *set) {
    memset(set, 0, sizeof(*set));
    set->root = set;
}

void epa_facts_free(epa_fact_set_t *set) {
    epa_fact_t *f = set->first;
    while (f) {
        epa_fact_t *next = f->next;
        epa_facts_free(&f->children);
        free(f->key);
        free(f->str);
        free(f);
        f = next;
    }
    set->first = set->last = NULL;
}

bool epa_facts_oom(const epa_fact_set_t *set) {
    return set->root->oom;
}

static epa_fact_t *add(epa_fact_set_t *set, epa_fact_type_t type, const char *key,
                       const char *str) {
    if (!set) {
        return NULL;
    }

    epa_fact_t *f = calloc(1, sizeof(*f));
    if (!f) {
        set->root->oom = true;
        return NULL;
    }
    f->type = type;
    f->children.root = set->root;
    if ((key && !(f->key = strdup(key))) || (str && !(f->str = strdup(str)))) {
        set->root->oom = true;
        free(f->key);
        free(f);
        return NULL;
    }

    if (set->last) {
        set->last->next = f;
    } else {
        set->first = f;
    }
    set->last = f;
    return f;
}

void epa_facts_add_str(epa_fact_set_t *set, const char *key, const char *value) {
    add(set, EPA_FACT_STR, key, value);
}

void epa_facts_add_uint(epa_fact_set_t *set, const char *key, unsigned long long value) {
    epa_fact_t *f = add(set, EPA_FACT_UINT, key, NULL);
    if (f) f->num = value;
}

void epa_facts_add_bytes(epa_fact_set_t *set, const char *key, unsigned long long value) {
    epa_fact_t *f = add(set, EPA_FACT_BYTES, key, NULL);
    if (f) f->num = value;
}

void epa_facts_add_bool(epa_fact_set_t *set, const char *key, bool value) {
    epa_fact_t *f = add(set, EPA_FACT_BOOL, key, NULL);
    if (f) f->num = value;
}

void epa_facts_add_unavailable(epa_fact_set_t *set, const char *key, const char *reason) {
    add(set, EPA_FACT_UNAVAILABLE, key, reason);
}

epa_fact_set_t *epa_facts_add_group(epa_fact_set_t *set, const char *key) {
    epa_fact_t *f = add(set, EPA_FACT_GROUP, key, NULL);
    return f ? &f->children : NULL;
}

epa_fact_set_t *epa_facts_add_list(epa_fact_set_t *set, const char *key) {
    epa_fact_t *f = add(set, EPA_FACT_LIST, key, NULL);
    return f ? &f->children : NULL;
}

static void set_root(epa_fact_set_t *set, epa_fact_set_t *root) {
    set->root = root;
    for (epa_fact_t *f = set->first; f; f = f->next) {
        set_root(&f->children, root);
    }
}

void epa_facts_adopt(epa_fact_set_t *group, epa_fact_set_t *from) {
    if (!group) { /* creating the group failed: already recorded as oom */
        epa_facts_free(from);
        return;
    }
    group->first = from->first;
    group->last = from->last;
    set_root(group, group->root);
    from->first = from->last = NULL;
}

const epa_fact_t *epa_facts_find(const epa_fact_set_t *set, const char *key) {
    for (const epa_fact_t *f = set->first; f; f = f->next) {
        if (f->key && strcmp(f->key, key) == 0) {
            return f;
        }
    }
    return NULL;
}
