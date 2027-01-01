#ifndef EPA_MODULE_TEST_H
#define EPA_MODULE_TEST_H

#include "epa/module.h"
#include "test.h"

#include <unistd.h>

/* Fact lookup that reports a missing key instead of crashing the test. */
static inline const epa_fact_t *get(const epa_fact_set_t *set, const char *key) {
    static const epa_fact_t missing = { .type = EPA_FACT_UNAVAILABLE, .str = "MISSING FACT" };
    const epa_fact_t *f = epa_facts_find(set, key);
    if (!f) {
        fprintf(stderr, "missing fact: %s\n", key);
        test_failures++;
    }
    return f ? f : &missing;
}

/* n-th element of a list, as a set; an empty set if there is none. */
static inline const epa_fact_set_t *item(const epa_fact_set_t *set, const char *key, int n) {
    static const epa_fact_set_t empty;
    const epa_fact_t *f = get(set, key)->children.first;
    while (f && n-- > 0) f = f->next;
    if (!f) {
        fprintf(stderr, "missing item in %s\n", key);
        test_failures++;
    }
    return f ? &f->children : &empty;
}

static inline int count(const epa_fact_set_t *set, const char *key) {
    int n = 0;
    for (const epa_fact_t *f = get(set, key)->children.first; f; f = f->next) n++;
    return n;
}

static inline void run_area_module(const char *area, const char *name, const char *root,
                                   epa_fact_set_t *facts) {
    const epa_module_t *m = epa_module_find(area, name);
    epa_module_ctx_t ctx = { .root = root };
    epa_facts_init(facts);
    CHECK(m && m->run(&ctx, facts) == 0);
    CHECK(!epa_facts_oom(facts));
}

static inline void run_module(const char *name, const char *root, epa_fact_set_t *facts) {
    run_area_module("hardware", name, root, facts);
}

static inline void fixture_link(const char *root, const char *path, const char *target) {
    char full[1024];
    snprintf(full, sizeof(full), "%s/.keep", path);
    fixture_write(root, full, ""); /* creates the parents... */
    snprintf(full, sizeof(full), "%s%s/.keep", root, path);
    unlink(full);
    snprintf(full, sizeof(full), "%s%s", root, path);
    if (rmdir(full) != 0 || symlink(target, full) != 0) abort(); /* ...and is replaced */
}

#endif
