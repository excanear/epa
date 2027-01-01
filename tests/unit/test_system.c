#include "module_test.h"

int main(void) {
    char *root = fixture_root();
    fixture_write(root, "/proc/sys/kernel/hostname", "epa-node\n");
    fixture_write(root, "/proc/uptime", "93.45 80.00\n");
    fixture_write(root, "/proc/mounts",
                  "/dev/root / ext2 rw,relatime 0 0\n"
                  "/dev/sdb1 /mnt/My\\040Disk\\134x vfat ro,noatime 0 0\nbroken\n"
                  "none /r tmpfs rootcontext=a 0 0\n");
    epa_fact_set_t facts;
    run_area_module("system", "info", root, &facts);
    CHECK_STR(get(&facts, "hostname")->str, "epa-node");
    CHECK(get(&facts, "uptime_seconds")->num == 93);
    CHECK(get(&facts, "kernel_release")->type == EPA_FACT_UNAVAILABLE);
    CHECK(strlen(get(&facts, "clock_utc")->str) == 20);
    CHECK(count(&facts, "mounts") == 3);
    CHECK(get(item(&facts, "mounts", 0), "read_only")->num == 0);
    CHECK_STR(get(item(&facts, "mounts", 1), "target")->str, "/mnt/My Disk\\x");
    CHECK(get(item(&facts, "mounts", 1), "read_only")->num == 1);
    CHECK(get(item(&facts, "mounts", 2), "read_only")->num == 0);
    epa_facts_free(&facts);
    fixture_remove(root);
    return TEST_RESULT();
}
