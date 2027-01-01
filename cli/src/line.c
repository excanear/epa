#include "epa/line.h"

#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>

#define KEY_CTRL(c) ((c) & 0x1F)
#define DEFAULT_WIDTH 80 /* serial consoles do not know theirs */

typedef enum { KEY_NONE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_HOME, KEY_END, KEY_DELETE } editor_key_t;

typedef struct {
    FILE *in;
    FILE *out;
    const char *prompt;
    const epa_history_t *history;
    epa_complete_fn complete;
    char *buf;
    size_t size, len, pos, width;
    int history_pos; /* == history->count while editing a new line */
    char *draft;     /* that new line, kept while browsing */
} editor_t;

void epa_history_add(epa_history_t *history, const char *line) {
    if (line[strspn(line, " \t\r\n")] == '\0' ||
        (history->count > 0 && strcmp(history->entries[history->count - 1], line) == 0)) {
        return;
    }
    char *copy = strdup(line);
    if (!copy) {
        return;
    }
    if (history->count == EPA_HISTORY_MAX) {
        free(history->entries[0]);
        memmove(history->entries, history->entries + 1,
                (EPA_HISTORY_MAX - 1) * sizeof(history->entries[0]));
        history->count--;
    }
    history->entries[history->count++] = copy;
}

void epa_history_free(epa_history_t *history) {
    for (int i = 0; i < history->count; i++) {
        free(history->entries[i]);
    }
    history->count = 0;
}

static size_t terminal_width(FILE *out) {
    struct winsize ws;
    int fd = fileno(out);
    if (fd >= 0 && ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col >= 20) {
        return ws.ws_col;
    }
    return DEFAULT_WIDTH;
}

/* Redraws the line; one that is too long scrolls sideways. */
static void refresh(const editor_t *e) {
    size_t prompt_len = strlen(e->prompt);
    size_t room = e->width - prompt_len - 1;
    size_t start = e->pos > room ? e->pos - room : 0;
    size_t shown = e->len - start < room ? e->len - start : room;
    fprintf(e->out, "\r%s%.*s\033[K\r\033[%zuC", e->prompt, (int)shown, e->buf + start,
            prompt_len + e->pos - start);
}

static bool insert(editor_t *e, const char *text, size_t n) {
    if (e->len + n >= e->size) {
        fputc('\a', e->out);
        return false;
    }
    memmove(e->buf + e->pos + n, e->buf + e->pos, e->len - e->pos + 1);
    memcpy(e->buf + e->pos, text, n);
    e->len += n;
    e->pos += n;
    if (e->pos == e->len && strlen(e->prompt) + e->len < e->width) {
        fwrite(text, 1, n, e->out); /* plain typing needs no redraw */
    } else {
        refresh(e);
    }
    return true;
}

static void erase(editor_t *e, size_t from, size_t to) {
    memmove(e->buf + from, e->buf + to, e->len - to + 1);
    e->len -= to - from;
    e->pos = from;
    refresh(e);
}

static void browse(editor_t *e, int step) {
    int target = e->history_pos + step;
    if (target < 0 || target > e->history->count) {
        return;
    }
    if (e->history_pos == e->history->count) {
        memcpy(e->draft, e->buf, e->len + 1);
    }
    e->history_pos = target;
    const char *line = target == e->history->count ? e->draft : e->history->entries[target];
    snprintf(e->buf, e->size, "%s", line);
    e->len = e->pos = strlen(e->buf);
    refresh(e);
}

static void tab(editor_t *e) {
    epa_completions_t c = { .count = 0 };
    char *text = strndup(e->buf, e->pos);
    if (!text) {
        return;
    }
    e->complete(text, &c);
    free(text);
    if (c.count == 0) {
        fputc('\a', e->out);
        return;
    }

    size_t common = strlen(c.items[0]);
    for (int i = 1; i < c.count; i++) {
        size_t n = 0;
        while (n < common && c.items[i][n] == c.items[0][n]) n++;
        common = n;
    }
    if (common > c.prefix_len && !insert(e, c.items[0] + c.prefix_len, common - c.prefix_len)) {
        return;
    }
    if (c.count == 1) {
        insert(e, " ", 1);
    } else if (common == c.prefix_len) {
        fputc('\n', e->out);
        for (int i = 0; i < c.count; i++) {
            fprintf(e->out, "%s%s", i ? "  " : "", c.items[i]);
        }
        fputc('\n', e->out);
        refresh(e);
    }
}

/* Decodes what follows an ESC. Unknown sequences are swallowed. */
static editor_key_t escape_sequence(FILE *in) {
    int c = getc(in);
    if (c != '[' && c != 'O') {
        return KEY_NONE;
    }
    int number = 0;
    while ((c = getc(in)) != EOF && (c < 0x40 || c > 0x7E)) {
        if (c < 0x20) return KEY_NONE;
        if (c >= '0' && c <= '9' && number < 100) number = number * 10 + c - '0';
    }
    switch (c) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        case 'H': return KEY_HOME;
        case 'F': return KEY_END;
        case '~':
            if (number == 1 || number == 7) return KEY_HOME;
            if (number == 4 || number == 8) return KEY_END;
            return number == 3 ? KEY_DELETE : KEY_NONE;
        default: return KEY_NONE;
    }
}

static void move_to(editor_t *e, size_t pos) {
    e->pos = pos;
    refresh(e);
}

static void handle_key(editor_t *e, editor_key_t key) {
    switch (key) {
        case KEY_UP:     browse(e, -1); break;
        case KEY_DOWN:   browse(e, 1); break;
        case KEY_LEFT:   if (e->pos > 0) move_to(e, e->pos - 1); break;
        case KEY_RIGHT:  if (e->pos < e->len) move_to(e, e->pos + 1); break;
        case KEY_HOME:   move_to(e, 0); break;
        case KEY_END:    move_to(e, e->len); break;
        case KEY_DELETE: if (e->pos < e->len) erase(e, e->pos, e->pos + 1); break;
        case KEY_NONE:   break;
    }
}

static bool edit(editor_t *e) {
    fputs(e->prompt, e->out);
    for (;;) {
        fflush(e->out);
        int c = getc(e->in);
        switch (c) {
            case EOF:
                return false;
            case '\r':
            case '\n':
                fputc('\n', e->out);
                return true;
            case '\t':       tab(e); break;
            case 0x1B:       handle_key(e, escape_sequence(e->in)); break;
            case 0x7F:
            case KEY_CTRL('H'):  if (e->pos > 0) erase(e, e->pos - 1, e->pos); break;
            case KEY_CTRL('A'):  handle_key(e, KEY_HOME); break;
            case KEY_CTRL('E'):  handle_key(e, KEY_END); break;
            case KEY_CTRL('P'):  handle_key(e, KEY_UP); break;
            case KEY_CTRL('N'):  handle_key(e, KEY_DOWN); break;
            /* Not end-of-input as in other shells: that would power off. */
            case KEY_CTRL('D'):  handle_key(e, KEY_DELETE); break;
            case KEY_CTRL('U'):  erase(e, 0, e->pos); break;
            case KEY_CTRL('K'):
                e->buf[e->len = e->pos] = '\0';
                refresh(e);
                break;
            case KEY_CTRL('L'):
                fputs("\033[H\033[2J", e->out);
                refresh(e);
                break;
            case KEY_CTRL('C'):
                fputs("^C\n", e->out);
                e->buf[e->len = e->pos = 0] = '\0';
                return true;
            default:
                /* Commands are ASCII; anything else would upset the cursor. */
                if (c >= 0x20 && c < 0x7F) {
                    char ch = (char)c;
                    insert(e, &ch, 1);
                }
        }
    }
}

bool epa_line_read(FILE *in, FILE *out, const char *prompt, const epa_history_t *history,
                   epa_complete_fn complete, char *buf, size_t size) {
    editor_t e = {
        .in = in, .out = out, .prompt = prompt, .history = history, .complete = complete,
        .buf = buf, .size = size, .width = terminal_width(out), .history_pos = history->count,
        .draft = malloc(size),
    };
    if (!e.draft) {
        return false;
    }
    buf[0] = '\0';
    bool ok = edit(&e);
    free(e.draft);
    return ok;
}
