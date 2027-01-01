#include "epa/fact.h"

#include <string.h>

#define TEXT_WIDTH 78

/* Length of the valid UTF-8 sequence at s, or 0 if invalid. Never reads past
 * the terminating NUL (it is not a continuation byte). */
static int utf8_len(const unsigned char *s) {
    int n;
    if (s[0] < 0x80) return 1;
    if (s[0] >= 0xC2 && s[0] <= 0xDF) n = 2;
    else if (s[0] >= 0xE0 && s[0] <= 0xEF) n = 3;
    else if (s[0] >= 0xF0 && s[0] <= 0xF4) n = 4;
    else return 0;

    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
    }
    /* Overlong forms, surrogates, above U+10FFFF */
    if ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F) ||
        (s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F)) {
        return 0;
    }
    return n;
}

/* ---- text ---- */

static void text_str(FILE *out, const char *str) {
    const unsigned char *s = (const unsigned char *)str;
    while (*s) {
        int n = utf8_len(s);
        bool control = *s < 0x20 || *s == 0x7F || (s[0] == 0xC2 && n == 2 && s[1] < 0xA0);
        if (n == 0 || control) {
            fputc('?', out);
            s += n ? n : 1;
        } else {
            fwrite(s, 1, (size_t)n, out);
            s += n;
        }
    }
}

static void text_key(FILE *out, const char *key) {
    for (; *key; key++) {
        fputc(*key == '_' ? ' ' : *key, out);
    }
}

static bool is_scalar(const epa_fact_t *f) {
    return f->type != EPA_FACT_GROUP && f->type != EPA_FACT_LIST;
}

static bool all_scalar(const epa_fact_set_t *set) {
    for (const epa_fact_t *f = set->first; f; f = f->next) {
        if (!is_scalar(f)) return false;
    }
    return true;
}

static void text_bytes(FILE *out, unsigned long long n) {
    static const char *const UNITS[] = { "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
    if (n < 1024) {
        fprintf(out, "%llu bytes", n);
        return;
    }
    double value = (double)n / 1024;
    size_t unit = 0;
    while (value >= 1024 && unit < sizeof(UNITS) / sizeof(UNITS[0]) - 1) {
        value /= 1024;
        unit++;
    }
    fprintf(out, "%.1f %s (%llu bytes)", value, UNITS[unit], n);
}

static void text_scalar(FILE *out, const epa_fact_t *f) {
    switch (f->type) {
        case EPA_FACT_STR:  text_str(out, f->str); break;
        case EPA_FACT_UINT: fprintf(out, "%llu", f->num); break;
        case EPA_FACT_BYTES: text_bytes(out, f->num); break;
        case EPA_FACT_BOOL: fputs(f->num ? "yes" : "no", out); break;
        default:
            fputs("not available (", out);
            text_str(out, f->str);
            fputc(')', out);
    }
}

/* Comma-separated, wrapped; continuation lines align with the first item. */
static void text_scalar_list(FILE *out, const epa_fact_set_t *list, int column) {
    int col = column;
    if (!list->first) {
        fputs("(none)", out);
    }
    for (const epa_fact_t *f = list->first; f; f = f->next) {
        int len = f->type == EPA_FACT_STR ? (int)strlen(f->str) : 20;
        if (f != list->first) {
            if (col + 2 + len > TEXT_WIDTH) {
                fprintf(out, ",\n%*s", column, "");
                col = column;
            } else {
                fputs(", ", out);
                col += 2;
            }
        }
        text_scalar(out, f);
        col += len;
    }
}

static void text_set(FILE *out, const epa_fact_set_t *set, int indent) {
    int width = 0;
    for (const epa_fact_t *f = set->first; f; f = f->next) {
        bool inline_value = is_scalar(f) || (f->type == EPA_FACT_LIST && all_scalar(&f->children));
        if (inline_value && f->key && (int)strlen(f->key) > width) {
            width = (int)strlen(f->key);
        }
    }

    unsigned index = 0;
    for (const epa_fact_t *f = set->first; f; f = f->next, index++) {
        fprintf(out, "%*s", indent, "");
        if (f->key) {
            text_key(out, f->key);
        } else {
            fprintf(out, "[%u]", index);
        }

        bool scalar_list = f->type == EPA_FACT_LIST && all_scalar(&f->children);
        if (is_scalar(f) || scalar_list) {
            int pad = f->key ? width - (int)strlen(f->key) : 0;
            fprintf(out, "%*s : ", pad, "");
            if (scalar_list) {
                text_scalar_list(out, &f->children, indent + width + 3);
            } else {
                text_scalar(out, f);
            }
            fputc('\n', out);
        } else {
            fputc('\n', out);
            text_set(out, &f->children, indent + 2);
        }
    }
}

void epa_render_text(FILE *out, const epa_fact_set_t *set) {
    text_set(out, set, 0);
}

/* ---- JSON ---- */

static void json_str(FILE *out, const char *str) {
    const unsigned char *s = (const unsigned char *)str;
    fputc('"', out);
    while (*s) {
        int n = utf8_len(s);
        if (n == 0) {
            fputs("\\ufffd", out);
            s++;
        } else if (*s == '"' || *s == '\\') {
            fprintf(out, "\\%c", *s++);
        } else if (*s < 0x20 || *s == 0x7F) {
            fprintf(out, "\\u%04x", *s++);
        } else if (n == 2 && s[0] == 0xC2 && s[1] < 0xA0) {
            fprintf(out, "\\u%04x", s[1]); /* C1 control */
            s += 2;
        } else {
            fwrite(s, 1, (size_t)n, out);
            s += n;
        }
    }
    fputc('"', out);
}

static void json_set(FILE *out, const epa_fact_set_t *set, bool list, int indent) {
    if (!set->first) {
        fputs(list ? "[]" : "{}", out);
        return;
    }
    fputs(list ? "[\n" : "{\n", out);
    for (const epa_fact_t *f = set->first; f; f = f->next) {
        fprintf(out, "%*s", indent + 2, "");
        if (!list) {
            json_str(out, f->key ? f->key : "");
            fputs(": ", out);
        }
        switch (f->type) {
            case EPA_FACT_STR:  json_str(out, f->str); break;
            case EPA_FACT_BYTES:
            case EPA_FACT_UINT: fprintf(out, "%llu", f->num); break;
            case EPA_FACT_BOOL: fputs(f->num ? "true" : "false", out); break;
            case EPA_FACT_UNAVAILABLE:
                fputs("{\"available\": false, \"reason\": ", out);
                json_str(out, f->str);
                fputc('}', out);
                break;
            case EPA_FACT_GROUP: json_set(out, &f->children, false, indent + 2); break;
            case EPA_FACT_LIST:  json_set(out, &f->children, true, indent + 2); break;
        }
        fputs(f->next ? ",\n" : "\n", out);
    }
    fprintf(out, "%*s%c", indent, "", list ? ']' : '}');
}

void epa_render_json(FILE *out, const epa_fact_set_t *set) {
    json_set(out, set, false, 0);
    fputc('\n', out);
}
