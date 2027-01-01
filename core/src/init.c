/*
 * epa-init: PID 1 for the EPA appliance. No systemd, no busybox-init, no
 * getty/login - this process mounts the essential filesystems and forks the
 * interactive epa# shell, then reaps children until the shell exits. A shell
 * that ends any other way (crash) is restarted.
 */
#include "epa/cli.h"
#include "epa/config.h"
#include "epa/log.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/wait.h>
#include <unistd.h>

static void mount_essential_filesystems(void) {
    mount("proc", "/proc", "proc", 0, NULL);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    /* Only there after a UEFI boot. Read-only: writing these variables can
     * change, or even brick, the machine under audit. */
    mount("efivarfs", "/sys/firmware/efi/efivars", "efivarfs",
          MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
}

static pid_t start_shell(const epa_config_t *config) {
    pid_t pid = fork();
    if (pid == 0) {
        epa_shell_t sh = { .in = stdin, .out = stdout, .root = "", .config = config };
        int rc = epa_shell_run(&sh);
        fflush(stdout);
        _exit(rc);
    }
    return pid;
}

static void halt_forever(void) {
    for (;;) pause();
}

int main(void) {
    mount_essential_filesystems();
    epa_log_init(EPA_LOG_INFO);
    epa_log(EPA_LOG_INFO, "epa-init starting (pid %d)", (int)getpid());

    epa_config_t config;
    epa_config_defaults(&config);
    epa_config_load(&config, "/etc/epa.conf");
    epa_log_set_level(config.log_level);
    if (sethostname(config.hostname, strlen(config.hostname)) != 0) {
        epa_log(EPA_LOG_WARN, "cannot set hostname: %s", strerror(errno));
    }

    pid_t shell_pid = start_shell(&config);

    /* PID 1 reaps every child; the shell exiting ends the appliance. */
    for (;;) {
        if (shell_pid < 0) {
            epa_log(EPA_LOG_ERROR, "failed to fork shell, halting");
            halt_forever();
        }

        int status;
        pid_t died = wait(&status);
        if (died < 0 || died != shell_pid) {
            continue; /* interrupted, or an orphan */
        }

        int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        if (code != EPA_SHELL_POWEROFF && code != EPA_SHELL_REBOOT) {
            /* A crashing module must not take the appliance down. */
            epa_log(EPA_LOG_ERROR, "shell crashed (wait status 0x%x), restarting", status);
            sleep(1);
            shell_pid = start_shell(&config);
            continue;
        }

        bool restart = code == EPA_SHELL_REBOOT;
        epa_log(EPA_LOG_INFO, "shell exited, %s", restart ? "rebooting" : "powering off");
        sync();
        reboot(restart ? RB_AUTOBOOT : RB_POWER_OFF);
        halt_forever();
    }
}
