#include "epa/config.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

void epa_config_defaults(epa_config_t *config) {
    *config = (epa_config_t){
        .language = "en",
        .hostname = "epa-node",
        .output_dir = "/var/reports",
        .report_format = "json",
        .log_level = EPA_LOG_INFO,
    };
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    return s;
}

static bool valid_hostname(const char *s) {
    size_t len = strlen(s);
    if (len == 0 || len > 63 || s[0] == '-' || s[len - 1] == '-') {
        return false;
    }
    for (; *s; s++) {
        if (!isalnum((unsigned char)*s) && *s != '-') return false;
    }
    return true;
}

static bool copy(char *dest, size_t size, const char *value) {
    return (size_t)snprintf(dest, size, "%s", value) < size;
}

typedef enum { SET_OK, SET_INVALID, SET_UNKNOWN } set_result_t;

static set_result_t set(epa_config_t *config, const char *key, const char *value) {
    if (strcmp(key, "language") == 0) {
        /* only "en" exists so far */
        return strcmp(value, "en") == 0 ? SET_OK : SET_INVALID;
    }
    if (strcmp(key, "hostname") == 0) {
        if (!valid_hostname(value)) return SET_INVALID;
        copy(config->hostname, sizeof(config->hostname), value);
        return SET_OK;
    }
    if (strcmp(key, "output_dir") == 0) {
        if (value[0] != '/' || strlen(value) >= sizeof(config->output_dir)) return SET_INVALID;
        copy(config->output_dir, sizeof(config->output_dir), value);
        return SET_OK;
    }
    if (strcmp(key, "report_format") == 0) {
        return strcmp(value, "json") == 0 ? SET_OK : SET_INVALID;
    }
    if (strcmp(key, "log_level") == 0) {
        for (epa_log_level_t level = EPA_LOG_DEBUG; level <= EPA_LOG_ERROR; level++) {
            if (strcmp(value, epa_log_level_name(level)) == 0) {
                config->log_level = level;
                return SET_OK;
            }
        }
        return SET_INVALID;
    }
    return SET_UNKNOWN;
}

void epa_config_load(epa_config_t *config, const char *path) {
    FILE *f = fopen(path, "re");
    if (!f) {
        epa_log(EPA_LOG_WARN, "%s: %s, using defaults", path, strerror(errno));
        return;
    }

    char line[512];
    for (unsigned number = 1; fgets(line, sizeof(line), f); number++) {
        if (!strchr(line, '\n') && !feof(f)) {
            int c;
            while ((c = fgetc(f)) != '\n' && c != EOF) {}
            epa_log(EPA_LOG_WARN, "%s:%u: line too long, ignored", path, number);
            continue;
        }
        char *text = trim(line);
        if (*text == '\0' || *text == '#') {
            continue;
        }
        char *equals = strchr(text, '=');
        if (!equals) {
            epa_log(EPA_LOG_WARN, "%s:%u: expected 'key = value', ignored", path, number);
            continue;
        }
        *equals = '\0';
        const char *key = trim(text), *value = trim(equals + 1);
        switch (set(config, key, value)) {
            case SET_OK: break;
            case SET_INVALID:
                epa_log(EPA_LOG_WARN, "%s:%u: invalid value for %s, ignored", path, number, key);
                break;
            case SET_UNKNOWN:
                epa_log(EPA_LOG_WARN, "%s:%u: unknown key, ignored", path, number);
                break;
        }
    }
    fclose(f);
}
