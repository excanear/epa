#include "epa/fact.h"
#include "test.h"

static char *render(void (*fn)(FILE *, const epa_fact_set_t *), const epa_fact_set_t *set) {
    char *buf = NULL;
    size_t size;
    FILE *f = open_memstream(&buf, &size);
    fn(f, set);
    fclose(f);
    return buf;
}

int main(void) {
    epa_fact_set_t set;
    epa_facts_init(&set);
    char *s = render(epa_render_json, &set);
    CHECK_STR(s, "{}\n");
    free(s);

    epa_facts_add_str(&set, "name", "a\"b\\c");
    epa_facts_add_uint(&set, "big_number", 18446744073709551615ULL);
    epa_facts_add_bool(&set, "ok", true);
    epa_facts_add_unavailable(&set, "gone", "why");
    epa_fact_set_t *flags = epa_facts_add_list(&set, "flags");
    epa_facts_add_str(flags, NULL, "x");
    epa_facts_add_str(flags, NULL, "y");
    epa_facts_add_list(&set, "empty");
    epa_fact_set_t *item = epa_facts_add_group(epa_facts_add_list(&set, "items"), NULL);
    epa_facts_add_uint(item, "n", 1);

    s = render(epa_render_json, &set);
    CHECK_STR(s,
              "{\n"
              "  \"name\": \"a\\\"b\\\\c\",\n"
              "  \"big_number\": 18446744073709551615,\n"
              "  \"ok\": true,\n"
              "  \"gone\": {\"available\": false, \"reason\": \"why\"},\n"
              "  \"flags\": [\n    \"x\",\n    \"y\"\n  ],\n"
              "  \"empty\": [],\n"
              "  \"items\": [\n    {\n      \"n\": 1\n    }\n  ]\n"
              "}\n");
    free(s);

    s = render(epa_render_text, &set);
    CHECK_STR(s,
              "name       : a\"b\\c\n"
              "big number : 18446744073709551615\n"
              "ok         : yes\n"
              "gone       : not available (why)\n"
              "flags      : x, y\n"
              "empty      : (none)\n"
              "items\n"
              "  [0]\n"
              "    n : 1\n");
    free(s);
    epa_facts_free(&set);

    /* Hostile device strings: escape sequence, C1 control, broken UTF-8 */
    epa_facts_init(&set);
    epa_facts_add_str(&set, "k", "\033[2J\xC2\x9B|\xFF|\xC0\xAF|\xE2\x82|\xC3\xA9");
    s = render(epa_render_text, &set);
    CHECK_STR(s, "k : ?[2J?|?|??|??|\xC3\xA9\n");
    free(s);
    s = render(epa_render_json, &set);
    CHECK_STR(s, "{\n  \"k\": \"\\u001b[2J\\u009b|\\ufffd|\\ufffd\\ufffd|\\ufffd\\ufffd|\xC3\xA9\"\n}\n");
    free(s);
    epa_facts_free(&set);

    epa_facts_init(&set);
    epa_facts_add_bytes(&set, "a", 1023);
    epa_facts_add_bytes(&set, "b", 1536);
    epa_facts_add_bytes(&set, "c", 2199023255552ULL);
    s = render(epa_render_text, &set);
    CHECK_STR(s, "a : 1023 bytes\nb : 1.5 KiB (1536 bytes)\nc : 2.0 TiB (2199023255552 bytes)\n");
    free(s);
    s = render(epa_render_json, &set);
    CHECK_STR(s, "{\n  \"a\": 1023,\n  \"b\": 1536,\n  \"c\": 2199023255552\n}\n");
    free(s);
    epa_facts_free(&set);

    /* NULL sets are tolerated */
    epa_facts_add_str(NULL, "k", "v");
    CHECK(epa_facts_add_group(NULL, "k") == NULL);
    return TEST_RESULT();
}
