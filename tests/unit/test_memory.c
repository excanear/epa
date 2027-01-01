#include "module_test.h"

#define DMI "/sys/firmware/dmi/tables/DMI"

static unsigned char table[1024];
static size_t used;

/* Appends a structure; strings is a sequence of NUL-terminated strings. */
static void add(unsigned char type, const unsigned char *body, size_t body_size,
                const char *strings, size_t strings_size) {
    table[used++] = type;
    table[used++] = (unsigned char)(body_size + 4);
    used += 2; /* handle */
    memcpy(table + used, body, body_size);
    used += body_size;
    memcpy(table + used, strings, strings_size); /* includes the literal's final NUL */
    used += strings_size;
    if (strings_size == 1) table[used++] = 0;
}
#define ADD(type, body, strings) add(type, body, sizeof(body), strings, sizeof(strings))

static void write_table(const char *root, size_t size) {
    char path[256];
    fixture_write(root, DMI, "");
    snprintf(path, sizeof(path), "%s" DMI, root);
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(table, 1, size, f) != size || fclose(f) != 0) abort();
}

int main(void) {
    /* offsets in comments are relative to the structure start (body + 4) */
    static const unsigned char array[] = {
        3, 3, 5,                /* 04 location, 05 use: system, 06 single-bit ECC */
        0, 0, 0, 0x80, 0, 0,    /* 07 capacity: see extended, 0B error handle */
        3, 0,                   /* 0D three devices */
        0, 0, 0, 0, 0x20, 0, 0, 0, /* 0F extended capacity: 128 GiB */
    };
    static const unsigned char flash_array[] = { 3, 5, 3, 0, 0, 1, 0, 0, 0, 1, 0 };
    static const unsigned char big[] = {
        0, 0, 0, 0, 72, 0, 64, 0, /* 04 handles, 08 widths */
        0xFF, 0x7F, 9, 0,       /* 0C size: see extended, 0E DIMM, 0F set */
        1, 2, 0x22, 0, 0,       /* 10 slot, 11 bank, 12 DDR5, 13 detail */
        0xC0, 0x12, 3, 4, 0, 5, 0, /* 15 4800 MT/s, 17 maker, 18 serial, 19 tag, 1A part, 1B attr */
        0, 0x80, 0, 0,          /* 1C extended size: 32768 MiB */
        0x30, 0x11,             /* 20 configured 4400 MT/s */
    };
    static const unsigned char empty[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    /* old, short structure: ends before speed and strings; size in KiB */
    static const unsigned char old[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x82, 0x7E, 0, 9, 0, 0x12, 0, 0,
    };
    ADD(16, array, "");
    ADD(16, flash_array, "");
    ADD(17, big, "DIMM_A1\0BANK 0\0Samsung\0" "12345\0M321");
    used++; /* second NUL of the string set */
    ADD(17, empty, "DIMM_A2");
    used++;
    ADD(17, old, "");
    size_t before_end = used;
    static const unsigned char none[] = { 0 };
    add(127, none, 0, "", 1);

    char *root = fixture_root();
    fixture_write(root, "/proc/meminfo",
                  "MemTotal:       1000 kB\nMemFree:         100 kB\nMemAvailable:    400 kB\n");
    write_table(root, used);

    epa_fact_set_t facts;
    run_module("memory", root, &facts);
    CHECK(get(&facts, "usable_bytes")->num == 1000 * 1024);
    CHECK(get(&facts, "used_bytes")->num == 600 * 1024);
    CHECK(get(&facts, "installed_bytes")->num == (32768ULL << 20) + (512 << 10));

    CHECK(count(&facts, "arrays") == 1); /* the flash array is not system memory */
    const epa_fact_set_t *a = item(&facts, "arrays", 0);
    CHECK(get(a, "slots")->num == 3);
    CHECK(get(a, "max_capacity_bytes")->num == 128ULL << 30);
    CHECK_STR(get(a, "error_correction")->str, "Single-bit ECC");

    CHECK(count(&facts, "modules") == 3);
    const epa_fact_set_t *m = item(&facts, "modules", 0);
    CHECK_STR(get(m, "slot")->str, "DIMM_A1");
    CHECK_STR(get(m, "bank")->str, "BANK 0");
    CHECK_STR(get(m, "type")->str, "DDR5");
    CHECK_STR(get(m, "form_factor")->str, "DIMM");
    CHECK(get(m, "max_speed_mts")->num == 4800);
    CHECK(get(m, "configured_speed_mts")->num == 4400);
    CHECK_STR(get(m, "manufacturer")->str, "Samsung");
    CHECK_STR(get(m, "serial")->str, "12345");
    CHECK_STR(get(m, "part_number")->str, "M321");

    m = item(&facts, "modules", 1);
    CHECK_STR(get(m, "slot")->str, "DIMM_A2");
    CHECK(get(m, "installed")->num == 0);
    CHECK(epa_facts_find(m, "type") == NULL);

    m = item(&facts, "modules", 2);
    CHECK(get(m, "size_bytes")->num == 512 << 10);
    CHECK_STR(get(m, "form_factor")->str, "unknown code 0x7e");
    CHECK(get(m, "slot")->type == EPA_FACT_UNAVAILABLE); /* string index out of range */
    CHECK(get(m, "max_speed_mts")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(m, "serial")->type == EPA_FACT_UNAVAILABLE);
    epa_facts_free(&facts);

    /* Corrupt tables: cut anywhere, must never read out of bounds (ASan). */
    for (size_t size = 1; size < before_end; size++) {
        write_table(root, size);
        run_module("memory", root, &facts);
        epa_facts_free(&facts);
    }
    fixture_remove(root);

    run_module("memory", "/nonexistent", &facts);
    for (const epa_fact_t *f = facts.first; f; f = f->next) {
        CHECK(f->type == EPA_FACT_UNAVAILABLE);
    }
    epa_facts_free(&facts);
    return TEST_RESULT();
}
