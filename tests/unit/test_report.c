#include "epa/report.h"
#include "module_test.h"

#include <errno.h>
#include <signal.h>
#include <sys/resource.h>

int main(void) {
    char *root = fixture_root(), cmd[1600];
    epa_module_ctx_t ctx = { .root = "/nonexistent" };
    epa_config_t config;
    epa_config_defaults(&config);
    snprintf(config.output_dir, sizeof(config.output_dir), "%s/new/reports", root);

    /* Two in the same second must both survive. */
    epa_report_result_t a, b;
    CHECK(epa_report_write_json(&ctx, &config, &a) == 0);
    CHECK(epa_report_write_json(&ctx, &config, &b) == 0);
    CHECK(strcmp(a.path, b.path) != 0);

    snprintf(cmd, sizeof(cmd), "cd '%s' && sha256sum --quiet -c *.sha256 && "
             "[ $(ls | wc -l) = 4 ] && [ $(stat -c %%a '%s') = 600 ] && "
             "python3 -c 'import json, sys; r = json.load(open(sys.argv[1])); "
             "assert list(r) == [\"report\", \"hardware\", \"firmware\", \"system\"]; "
             "assert r[\"hardware\"][\"pci\"][\"devices\"][\"reason\"] == \"no PCI bus\"' '%s'",
             config.output_dir, a.path, a.path);
    CHECK(system(cmd) == 0);

    /* output_dir is blocked by a file */
    fixture_write(root, "/file", "");
    snprintf(config.output_dir, sizeof(config.output_dir), "%s/file/reports", root);
    CHECK(epa_report_write_json(&ctx, &config, &a) == ENOTDIR);

    /* A write that fails half-way must not leave a partial file behind. */
    snprintf(config.output_dir, sizeof(config.output_dir), "%s/full", root);
    signal(SIGXFSZ, SIG_IGN);
    struct rlimit limit, saved;
    CHECK(getrlimit(RLIMIT_FSIZE, &saved) == 0);
    limit = saved;
    limit.rlim_cur = 100;
    CHECK(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    CHECK(epa_report_write_json(&ctx, &config, &a) == EFBIG);
    CHECK(setrlimit(RLIMIT_FSIZE, &saved) == 0);
    snprintf(cmd, sizeof(cmd), "[ -d '%s' ] && [ -z \"$(ls -A '%s')\" ]", config.output_dir,
             config.output_dir);
    CHECK(system(cmd) == 0);
    fixture_remove(root);
    return TEST_RESULT();
}
