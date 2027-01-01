#include "epa/config.h"
#include "test.h"

static epa_config_t load(const char *content) {
    char *root = fixture_root(), path[256];
    fixture_write(root, "/epa.conf", content);
    snprintf(path, sizeof(path), "%s/epa.conf", root);
    epa_config_t c;
    epa_config_defaults(&c);
    epa_config_load(&c, path);
    fixture_remove(root);
    return c;
}

int main(void) {
    epa_config_t c;
    epa_config_defaults(&c);
    epa_config_load(&c, "/nonexistent");
    CHECK_STR(c.hostname, "epa-node");
    CHECK_STR(c.output_dir, "/var/reports");

    c = load("# comment\n\n hostname = lab-7 \r\noutput_dir=/data/out\nlog_level = error");
    CHECK_STR(c.hostname, "lab-7");
    CHECK_STR(c.output_dir, "/data/out");
    CHECK(c.log_level == EPA_LOG_ERROR);

    /* Everything invalid: defaults stay, later lines still count. */
    c = load("hostname = bad name\nhostname = -x\nhostname =\noutput_dir = relative\n"
             "log_level = loud\nlanguage = xx\nreport_format = pdf\nnonsense\nfoo = bar\n= x\n"
             "log_level = debug\n");
    CHECK_STR(c.hostname, "epa-node");
    CHECK_STR(c.output_dir, "/var/reports");
    CHECK_STR(c.language, "en");
    CHECK_STR(c.report_format, "json");
    CHECK(c.log_level == EPA_LOG_DEBUG);

    /* The tail of an overlong line is not a line of its own. */
    char text[700];
    memset(text, 'x', sizeof(text));
    strcpy(text + 511, "hostname = tail\nlog_level = warn\n");
    c = load(text);
    CHECK_STR(c.hostname, "epa-node");
    CHECK(c.log_level == EPA_LOG_WARN);
    return TEST_RESULT();
}
