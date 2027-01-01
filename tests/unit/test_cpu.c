#include "epa/module.h"
#include "test.h"

#define CPU(n, package, core, ucode) \
    "processor\t: " #n "\nvendor_id\t: GenuineIntel\ncpu family\t: 6\nmodel\t\t: 85\n" \
    "model name\t: Test CPU @ 2.00GHz\nstepping\t: 4\nmicrocode\t: " ucode "\n" \
    "cpu MHz\t\t: 2000.123\nphysical id\t: " #package "\ncore id\t\t: " #core "\n" \
    "flags\t\t: fpu nx aes svm_lock vmx smep\naddress sizes\t: 46 bits physical, 48 bits virtual\n\n"

static const epa_fact_t *get(const epa_fact_set_t *set, const char *key) {
    static const epa_fact_t missing = { .type = EPA_FACT_UNAVAILABLE, .str = "MISSING FACT" };
    const epa_fact_t *f = epa_facts_find(set, key);
    if (!f) {
        fprintf(stderr, "missing fact: %s\n", key);
        test_failures++;
    }
    return f ? f : &missing;
}

static void run(const char *root, epa_fact_set_t *facts) {
    const epa_module_t *m = epa_module_find("hardware", "cpu");
    epa_module_ctx_t ctx = { .root = root };
    epa_facts_init(facts);
    CHECK(m && m->run(&ctx, facts) == 0);
    CHECK(!epa_facts_oom(facts));
}

static void test_two_sockets(void) {
    char *root = fixture_root();
    /* 2 sockets x 2 cores x 2 threads; core ids repeat across sockets */
    fixture_write(root, "/proc/cpuinfo",
                  CPU(0, 0, 0, "0x1") CPU(1, 0, 1, "0x1") CPU(2, 1, 0, "0x1") CPU(3, 1, 1, "0x1")
                  CPU(4, 0, 0, "0x1") CPU(5, 0, 1, "0x1") CPU(6, 1, 0, "0x1") CPU(7, 1, 1, "0x2"));
#define SYS "/sys/devices/system/cpu"
    fixture_write(root, SYS "/cpu0/cpufreq/cpuinfo_max_freq", "3500000\n");
    fixture_write(root, SYS "/cpu0/cache/uevent", "");
    fixture_write(root, SYS "/cpu0/cache/index0/level", "1\n");
    fixture_write(root, SYS "/cpu0/cache/index0/type", "Data\n");
    fixture_write(root, SYS "/cpu0/cache/index0/size", "32K\n");
    fixture_write(root, SYS "/vulnerabilities/meltdown", "Mitigation: PTI\n");
    fixture_write(root, SYS "/vulnerabilities/l1tf", "Not affected\n");

    epa_fact_set_t facts;
    run(root, &facts);
    CHECK_STR(get(&facts, "model_name")->str, "Test CPU @ 2.00GHz");
    CHECK_STR(get(&facts, "model")->str, "85");
    CHECK(get(&facts, "sockets")->num == 2);
    CHECK(get(&facts, "cores")->num == 4);
    CHECK(get(&facts, "logical_cpus_online")->num == 8);
    CHECK(get(&facts, "max_mhz")->num == 3500);
    CHECK(get(&facts, "uniform_model")->num == 1);
    CHECK(get(&facts, "uniform_microcode")->num == 0);
    CHECK_STR(get(&facts, "virtualization")->str, "Intel VT-x");
    CHECK(get(&facts, "running_in_vm")->num == 0);

    const epa_fact_set_t *security = &get(&facts, "security_features")->children;
    CHECK(get(security, "no_execute")->num == 1);
    CHECK(get(security, "smap")->num == 0);

    int flags = 0;
    for (const epa_fact_t *f = get(&facts, "flags")->children.first; f; f = f->next) flags++;
    CHECK(flags == 6);

    const epa_fact_t *cache = get(&facts, "cpu0_caches")->children.first;
    CHECK(cache && !cache->next);
    if (cache) {
        CHECK_STR(get(&cache->children, "size")->str, "32K");
        CHECK(get(&cache->children, "ways")->type == EPA_FACT_UNAVAILABLE);
    }

    const epa_fact_set_t *vulns = &get(&facts, "vulnerabilities")->children;
    CHECK_STR(get(vulns, "l1tf")->str, "Not affected");
    CHECK_STR(get(vulns, "meltdown")->str, "Mitigation: PTI");
    epa_facts_free(&facts);
    fixture_remove(root);
}

static void test_vm(void) {
    char *root = fixture_root();
    fixture_write(root, "/proc/cpuinfo",
                  "processor\t: 0\nmicrocode\t: 0xffffffff\nflags\t\t: fpu hypervisor\n");
    epa_fact_set_t facts;
    run(root, &facts);
    CHECK(get(&facts, "running_in_vm")->num == 1);
    CHECK(get(&facts, "microcode")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(&facts, "virtualization")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(&facts, "sockets")->type == EPA_FACT_UNAVAILABLE);
    CHECK(get(&facts, "logical_cpus_online")->num == 1);
    epa_facts_free(&facts);
    fixture_remove(root);
}

static void test_nothing_there(void) {
    epa_fact_set_t facts;
    run("/nonexistent", &facts);
    for (const epa_fact_t *f = facts.first; f; f = f->next) {
        CHECK(f->type == EPA_FACT_UNAVAILABLE);
    }
    CHECK_STR(get(&facts, "vulnerabilities")->str, "No such file or directory");
    epa_facts_free(&facts);
}

int main(void) {
    test_two_sockets();
    test_vm();
    test_nothing_there();
    return TEST_RESULT();
}
