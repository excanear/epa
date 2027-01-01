#include "epa/cli.h"
#include "epa/module.h"
#include "epa/pager.h"
#include "epa/report.h"

#include <linux/magic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/vfs.h>
#include <termios.h>
#include <unistd.h>

#ifndef EPA_VERSION
#define EPA_VERSION "dev"
#endif

#define PROMPT "epa# "
#define MAX_LINE 256
#define MAX_ARGS 16

typedef struct epa_command {
    const char *name;
    const char *usage;
    const char *help;
    const char *arg; /* the only accepted argument, or NULL for none */
    int (*run)(epa_shell_t *sh, int argc, char **argv);
} epa_command_t;

static int cmd_help(epa_shell_t *sh, int argc, char **argv);
static int cmd_version(epa_shell_t *sh, int argc, char **argv);
static int cmd_clear(epa_shell_t *sh, int argc, char **argv);
static int cmd_history(epa_shell_t *sh, int argc, char **argv);
static int cmd_config(epa_shell_t *sh, int argc, char **argv);
static int cmd_report(epa_shell_t *sh, int argc, char **argv);
static int cmd_reboot(epa_shell_t *sh, int argc, char **argv);
static int cmd_poweroff(epa_shell_t *sh, int argc, char **argv);

static const epa_command_t COMMANDS[] = {
    { "help", "help [command]", "show available commands, or details about one", NULL, cmd_help },
    { "version", "version", "show the EPA version", NULL, cmd_version },
    { "clear", "clear", "clear the screen", NULL, cmd_clear },
    { "history", "history", "list the commands entered so far", NULL, cmd_history },
    { "report", "report json", "run every module and save a JSON report", "json", cmd_report },
    { "config", "config show", "show the active configuration", "show", cmd_config },
    { "reboot", "reboot", "restart the machine", NULL, cmd_reboot },
    { "poweroff", "poweroff", "power the machine off", NULL, cmd_poweroff },
    { "exit", "exit", "same as poweroff", NULL, cmd_poweroff },
};
#define COMMAND_COUNT (sizeof(COMMANDS) / sizeof(COMMANDS[0]))

static const epa_command_t *find_command(const char *name) {
    for (size_t i = 0; i < COMMAND_COUNT; i++) {
        if (strcmp(COMMANDS[i].name, name) == 0) {
            return &COMMANDS[i];
        }
    }
    return NULL;
}

static void list_modules(epa_shell_t *sh, const char *area) {
    for (size_t i = 0; epa_modules[i]; i++) {
        const epa_module_t *m = epa_modules[i];
        if (!area || strcmp(m->area, area) == 0) {
            char name[64];
            snprintf(name, sizeof(name), "%s %s", m->area, m->name);
            fprintf(sh->out, "  %-18s %s\n", name, m->help);
        }
    }
}

static int fail_unknown(epa_shell_t *sh, const char *what, const char *name) {
    fprintf(sh->out, "epa: unknown %s: %s (try 'help')\n", what, name);
    return 1;
}

static int cmd_help(epa_shell_t *sh, int argc, char **argv) {
    if (argc == 1) {
        fputs("EPA v" EPA_VERSION " - available commands:\n", sh->out);
        for (size_t i = 0; i < COMMAND_COUNT; i++) {
            fprintf(sh->out, "  %-18s %s\n", COMMANDS[i].usage, COMMANDS[i].help);
        }
        fputs("\nModules (add --json for JSON output):\n", sh->out);
        list_modules(sh, NULL);
        return 0;
    }

    const epa_command_t *cmd = find_command(argv[1]);
    if (cmd && argc == 2) {
        fprintf(sh->out, "usage: %s\n  %s\n", cmd->usage, cmd->help);
        return 0;
    }
    if (!epa_module_area_exists(argv[1])) {
        return fail_unknown(sh, "command", argv[1]);
    }
    if (argc == 2) {
        fprintf(sh->out, "usage: %s <module> [--json]\n", argv[1]);
        list_modules(sh, argv[1]);
        return 0;
    }
    const epa_module_t *m = epa_module_find(argv[1], argv[2]);
    if (!m) {
        return fail_unknown(sh, "module", argv[2]);
    }
    fprintf(sh->out, "usage: %s %s [--json]\n  %s\n", m->area, m->name, m->help);
    return 0;
}

static int cmd_version(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    fputs("EPA v" EPA_VERSION "\n", sh->out);
    return 0;
}

static int cmd_clear(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    fputs("\033[H\033[2J", sh->out);
    return 0;
}

static int cmd_history(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    for (int i = 0; i < sh->history.count; i++) {
        fprintf(sh->out, "%4d  %s\n", i + 1, sh->history.entries[i]);
    }
    return 0;
}

static int cmd_config(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    const epa_config_t *c = sh->config;
    epa_fact_set_t facts;
    epa_facts_init(&facts);
    epa_facts_add_str(&facts, "language", c->language);
    epa_facts_add_str(&facts, "hostname", c->hostname);
    epa_facts_add_str(&facts, "output_dir", c->output_dir);
    epa_facts_add_str(&facts, "report_format", c->report_format);
    epa_facts_add_str(&facts, "log_level", epa_log_level_name(c->log_level));
    epa_render_text(sh->out, &facts);
    epa_facts_free(&facts);
    return 0;
}

static int cmd_report(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    epa_module_ctx_t ctx = { .root = sh->root };
    epa_report_result_t result;
    fputs("Collecting, this can take a moment...\n", sh->out);
    fflush(sh->out);
    int err = epa_report_write_json(&ctx, sh->config, &result);
    if (err) {
        fprintf(sh->out, "epa: report failed: %s\n", strerror(err));
        return 1;
    }
    fprintf(sh->out, "Report written to %s\nSHA-256: %s\n", result.path, result.sha256);
    struct statfs fs;
    if (statfs(result.path, &fs) == 0 && (fs.f_type == TMPFS_MAGIC || fs.f_type == RAMFS_MAGIC)) {
        fputs("Note: EPA is running from memory. This file is lost at power off.\n", sh->out);
    }
    return 0;
}

static int cmd_reboot(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    sh->done = true;
    sh->exit_code = EPA_SHELL_REBOOT;
    return 0;
}

static int cmd_poweroff(epa_shell_t *sh, int argc, char **argv) {
    (void)argc, (void)argv;
    sh->done = true;
    sh->exit_code = EPA_SHELL_POWEROFF;
    return 0;
}

/* Runs fn, showing what it prints one screen at a time if there is a screen. */
static int run_paged(epa_shell_t *sh, int (*fn)(epa_shell_t *, int, char **), int argc,
                     char **argv) {
    int rows, cols;
    char *text = NULL;
    size_t size;
    FILE *screen = sh->out;
    FILE *buffer = sh->terminal && epa_terminal_size(screen, &rows, &cols)
                       ? open_memstream(&text, &size)
                       : NULL;
    if (!buffer) {
        return fn(sh, argc, argv);
    }
    sh->out = buffer;
    int status = fn(sh, argc, argv);
    sh->out = screen;
    if (fclose(buffer) == 0) {
        epa_page(sh->in, screen, text, rows, cols);
    } else {
        fputs("epa: out of memory\n", screen);
        status = 1;
    }
    free(text);
    return status;
}

static int run_module(epa_shell_t *sh, int argc, char **argv) {
    if (argc == 1) {
        fprintf(sh->out, "usage: %s <module> [--json]\n", argv[0]);
        list_modules(sh, argv[0]);
        return 1;
    }
    const epa_module_t *m = epa_module_find(argv[0], argv[1]);
    if (!m) {
        return fail_unknown(sh, "module", argv[1]);
    }

    bool json = false;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--json") != 0) {
            return fail_unknown(sh, "option", argv[i]);
        }
        json = true;
    }

    epa_module_ctx_t ctx = { .root = sh->root };
    epa_fact_set_t facts;
    epa_facts_init(&facts);
    int err = m->run(&ctx, &facts);
    if (!err && !epa_facts_oom(&facts)) {
        (json ? epa_render_json : epa_render_text)(sh->out, &facts);
    } else {
        /* Never show a partial result as if it were complete. */
        fprintf(sh->out, "epa: %s %s failed: %s\n", m->area, m->name,
                err ? strerror(err) : "out of memory");
        err = 1;
    }
    epa_facts_free(&facts);
    return err;
}

int epa_shell_execute(epa_shell_t *sh, char *line) {
    char *argv[MAX_ARGS];
    const char *error = NULL;
    int argc = epa_args_split(line, argv, MAX_ARGS, &error);
    if (argc < 0) {
        fprintf(sh->out, "epa: %s\n", error);
        return 1;
    }
    if (argc == 0) {
        return 0;
    }

    const epa_command_t *cmd = find_command(argv[0]);
    if (cmd) {
        bool valid = cmd->run == cmd_help ||
                     (cmd->arg ? argc == 2 && strcmp(argv[1], cmd->arg) == 0 : argc == 1);
        if (!valid) {
            fprintf(sh->out, "usage: %s\n", cmd->usage);
            return 1;
        }
        bool paged = cmd->run == cmd_help || cmd->run == cmd_history;
        return paged ? run_paged(sh, cmd->run, argc, argv) : cmd->run(sh, argc, argv);
    }
    if (epa_module_area_exists(argv[0])) {
        return run_paged(sh, run_module, argc, argv);
    }
    return fail_unknown(sh, "command", argv[0]);
}

static void offer(epa_completions_t *result, const char *word, const char *item) {
    if (strncmp(item, word, result->prefix_len) != 0 || result->count == EPA_COMPLETIONS_MAX) {
        return;
    }
    for (int i = 0; i < result->count; i++) {
        if (strcmp(result->items[i], item) == 0) return; /* areas repeat */
    }
    result->items[result->count++] = item;
}

void epa_shell_complete(const char *text, epa_completions_t *result) {
    char copy[MAX_LINE], *words[MAX_ARGS];
    const char *error;
    size_t len = strlen(text);
    result->count = 0;
    result->prefix_len = 0;
    if (len >= sizeof(copy)) {
        return;
    }
    memcpy(copy, text, len + 1);
    int count = epa_args_split(copy, words, MAX_ARGS, &error);
    if (count < 0) {
        return;
    }

    /* The word being typed: none yet after a blank. */
    const char *word = "";
    if (count > 0 && text[len - 1] != ' ') {
        word = words[--count];
    }
    result->prefix_len = strlen(word);

    /* "help" takes the same words as the commands themselves. */
    bool help = count > 0 && strcmp(words[0], "help") == 0;
    char **path = words + help;
    count -= help;

    if (count == 0) {
        for (size_t i = 0; i < COMMAND_COUNT; i++) offer(result, word, COMMANDS[i].name);
        for (size_t i = 0; epa_modules[i]; i++) offer(result, word, epa_modules[i]->area);
    } else if (count == 1) {
        const epa_command_t *cmd = find_command(path[0]);
        if (cmd && cmd->arg && !help) offer(result, word, cmd->arg);
        for (size_t i = 0; epa_modules[i]; i++) {
            if (strcmp(epa_modules[i]->area, path[0]) == 0) offer(result, word, epa_modules[i]->name);
        }
    } else if (count == 2 && !help && epa_module_find(path[0], path[1])) {
        offer(result, word, "--json");
    }
}

/* Plain input, for pipes and tests. Returns false at end of input. */
static bool read_plain(epa_shell_t *sh, char *line, size_t size) {
    fputs(PROMPT, sh->out);
    fflush(sh->out);
    if (!fgets(line, (int)size, sh->in)) {
        return false;
    }
    if (!strchr(line, '\n') && !feof(sh->in)) {
        /* Too long: drop all of it, never run the remainder as a command. */
        int c;
        while ((c = fgetc(sh->in)) != '\n' && c != EOF) {}
        fputs("epa: line too long\n", sh->out);
        line[0] = '\0';
    }
    line[strcspn(line, "\r\n")] = '\0';
    return true;
}

static bool enter_raw_mode(int fd, struct termios *saved) {
    if (!isatty(fd) || tcgetattr(fd, saved) != 0) {
        return false;
    }
    struct termios raw = *saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(tcflag_t)IXON;
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    return tcsetattr(fd, TCSADRAIN, &raw) == 0;
}

int epa_shell_run(epa_shell_t *sh) {
    char line[MAX_LINE];
    struct termios saved;
    sh->terminal = enter_raw_mode(fileno(sh->in), &saved);

    while (!sh->done) {
        bool ok = sh->terminal ? epa_line_read(sh->in, sh->out, PROMPT, &sh->history,
                                           epa_shell_complete, line, sizeof(line))
                           : read_plain(sh, line, sizeof(line));
        if (!ok) {
            /* End of input (e.g. serial console closed) */
            fputc('\n', sh->out);
            break;
        }
        epa_history_add(&sh->history, line);
        epa_shell_execute(sh, line);
        fflush(sh->out);
    }

    if (sh->terminal) {
        tcsetattr(fileno(sh->in), TCSADRAIN, &saved);
    }
    epa_history_free(&sh->history);
    return sh->exit_code;
}
