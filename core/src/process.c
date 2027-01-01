#include "epa/process.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static int spawn(char *const argv[], int out_fd, pid_t *pid) {
    static char *const ENV[] = { "LC_ALL=C", "PATH=/usr/sbin:/usr/bin:/sbin:/bin", NULL };
    posix_spawn_file_actions_t actions;
    int err = posix_spawn_file_actions_init(&actions);
    if (err) {
        return err;
    }
    if (!(err = posix_spawn_file_actions_addopen(&actions, 0, "/dev/null", O_RDONLY, 0)) &&
        !(err = posix_spawn_file_actions_adddup2(&actions, out_fd, 1)) &&
        !(err = posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0))) {
        err = posix_spawn(pid, argv[0], &actions, NULL, argv, ENV);
    }
    posix_spawn_file_actions_destroy(&actions);
    return err;
}

/* Reads until EOF, the size limit or the deadline. */
static int collect(int fd, long long deadline, size_t max, char *buf, size_t *len) {
    for (;;) {
        long long left = deadline - now_ms();
        struct pollfd p = { .fd = fd, .events = POLLIN };
        int ready = left > 0 ? poll(&p, 1, (int)left) : 0;
        if (ready == 0) return ETIMEDOUT;
        if (ready < 0) {
            if (errno == EINTR) continue;
            return errno;
        }
        ssize_t n = read(fd, buf + *len, max + 1 - *len);
        if (n < 0) {
            if (errno == EINTR) continue;
            return errno;
        }
        if (n == 0) return 0;
        *len += (size_t)n;
        if (*len > max) return EFBIG;
    }
}

int epa_process_run(char *const argv[], int timeout_ms, size_t max, char **output) {
    int fds[2];
    pid_t pid;
    long long deadline = now_ms() + timeout_ms;

    char *buf = malloc(max + 1);
    if (!buf) {
        return ENOMEM;
    }
    if (pipe2(fds, O_CLOEXEC) != 0) {
        int err = errno;
        free(buf);
        return err;
    }
    int err = spawn(argv, fds[1], &pid);
    close(fds[1]);
    if (err) {
        close(fds[0]);
        free(buf);
        return err;
    }

    size_t len = 0;
    err = collect(fds[0], deadline, max, buf, &len);
    close(fds[0]);

    /* Never wait forever: a process stuck in I/O on a dying disk cannot even be
     * killed. It stays behind as a child until the kernel lets go of it. */
    if (err) {
        kill(pid, SIGKILL);
        deadline = now_ms() + 500;
    }
    pid_t reaped;
    while ((reaped = waitpid(pid, NULL, WNOHANG)) == 0 || (reaped < 0 && errno == EINTR)) {
        if (now_ms() >= deadline) {
            kill(pid, SIGKILL);
            if (!err) {
                err = ETIMEDOUT;
                deadline = now_ms() + 500;
                continue;
            }
            break;
        }
        nanosleep(&(struct timespec){ .tv_nsec = 5000000 }, NULL);
    }

    if (err) {
        free(buf);
        return err;
    }
    buf[len] = '\0';
    *output = buf;
    return 0;
}
