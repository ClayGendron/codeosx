/*
 * shell.c - bash tool
 *
 * The command runs as `bash -c` (or `/bin/sh -c` where bash is missing, as on
 * Mac OS X 10.0/10.1) in its own process group:
 *   - stdin is /dev/null, so nothing can block waiting for input;
 *   - stdout and stderr share one pipe, so a flood on either cannot deadlock;
 *   - a select() loop enforces the timeout and notices Ctrl-C;
 *   - on timeout/interrupt the whole group gets SIGTERM, then SIGKILL;
 *   - output keeps the first and last 40 KB with a marker for what was cut;
 *   - once the shell exits, output is drained briefly and then abandoned, so
 *     a background job (`server &`) holding the pipe cannot hang the agent.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "shell.h"
#include "../util.h"
#include "../compat.h"
#include "../strpack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/wait.h>

#define CAPTURE_HALF      (40L * 1024L)
#define MAX_TIMEOUT_S     600L
#define EXIT_DRAIN_MS     250L
#define KILL_GRACE_MS     1000L



/* ------------------------------------------------------------------ */
/* Head + tail capture                                                 */
/* ------------------------------------------------------------------ */

typedef struct {
    char *head;
    size_t head_len;
    char *tail;                 /* ring buffer */
    unsigned long tail_total;   /* bytes ever written to the ring */
} capture_t;

static int capture_init(capture_t *c) {
    c->head = (char *)malloc(CAPTURE_HALF);
    c->tail = (char *)malloc(CAPTURE_HALF);
    c->head_len = 0;
    c->tail_total = 0;
    return (c->head && c->tail) ? 0 : -1;
}

static void capture_free(capture_t *c) {
    free(c->head);
    free(c->tail);
}

/*
 * Where the next read() can land directly (no bounce buffer): the free part
 * of the head, else the ring from its write position to its end.
 */
static char *capture_space(capture_t *c, size_t *room) {
    size_t pos;
    if (c->head_len < (size_t)CAPTURE_HALF) {
        *room = (size_t)CAPTURE_HALF - c->head_len;
        return c->head + c->head_len;
    }
    pos = (size_t)(c->tail_total % (unsigned long)CAPTURE_HALF);
    *room = (size_t)CAPTURE_HALF - pos;
    return c->tail + pos;
}

static void capture_commit(capture_t *c, size_t n) {
    if (c->head_len < (size_t)CAPTURE_HALF) c->head_len += n;
    else c->tail_total += n;
}

static void capture_emit(capture_t *c, strbuf_t *sb) {
    size_t start;
    /* one allocation: head + tail + marker + trailer line */
    strbuf_reserve(sb, c->head_len + (c->tail_total < (unsigned long)CAPTURE_HALF
                   ? (size_t)c->tail_total : (size_t)CAPTURE_HALF) + 160);
    strbuf_append(sb, c->head, c->head_len);
    if (c->tail_total == 0) return;
    if (c->tail_total <= (unsigned long)CAPTURE_HALF) {
        strbuf_append(sb, c->tail, (size_t)c->tail_total);
        return;
    }
    strbuf_appendf(sb, "\n\n[... %lu bytes omitted ...]\n\n",
                   c->tail_total - (unsigned long)CAPTURE_HALF);
    start = (size_t)(c->tail_total % (unsigned long)CAPTURE_HALF);
    strbuf_append(sb, c->tail + start, (size_t)CAPTURE_HALF - start);
    strbuf_append(sb, c->tail, start);
}

/* ------------------------------------------------------------------ */
/* Child process                                                       */
/* ------------------------------------------------------------------ */

/*
 * Everything the child needs is prepared in the parent, so between fork()
 * and execve() the child only makes async-signal-safe system calls.
 *
 * Plain fork(), not vfork(): measured on macOS and Linux, vfork() saved too
 * little to justify a child that shares our memory (see
 * scripts/bench_spawn.c and Documentation/DECISIONS.md).
 */
static const char *shell_path(void) {
    static const char *cached = NULL;
    if (cached == NULL) {
        cached = (access("/bin/bash", X_OK) == 0) ? "/bin/bash" : "/bin/sh";
    }
    return cached;
}

static void run_child(int out_fd, const char *shell, char *const argv[],
                      const sigset_t *mask) {
    static const int sigs[] = { SIGINT, SIGPIPE, SIGTTOU, SIGTTIN, SIGCHLD, 0 };
    struct sigaction sa;
    int fd;
    int i;

    setpgid(0, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    for (i = 0; sigs[i] != 0; i++) sigaction(sigs[i], &sa, NULL);
    sigprocmask(SIG_SETMASK, mask, NULL);   /* the parent's mask before we blocked */

    fd = open("/dev/null", O_RDONLY);
    if (fd >= 0 && fd != 0) {
        dup2(fd, 0);
        close(fd);
    }
    dup2(out_fd, 1);
    dup2(out_fd, 2);
    for (fd = 3; fd < 256; fd++) close(fd);   /* sockets, pipe ends */

    execv(shell, argv);
    {
        static const char msg[] = "codeosx: could not exec shell\n";
        if (write(2, msg, sizeof(msg) - 1) < 0) {
            /* nothing to do */
        }
    }
    _exit(127);
}

/*
 * SIGCHLD -> self-pipe, so the select() loop wakes the moment the shell
 * exits instead of at the end of its 100 ms slice (matters when a
 * background job keeps the output pipe open: the drain timer starts on time).
 */
static int g_chld_pipe[2] = { -1, -1 };

static void on_sigchld(int sig) {
    int saved = errno;
    char c = 0;
    COMPAT_UNUSED(sig);
    if (write(g_chld_pipe[1], &c, 1) < 0) {
        /* pipe full: a wakeup is already pending */
    }
    errno = saved;
}

static int chld_pipe_ready(void) {
    int i;
    if (g_chld_pipe[0] >= 0) return 0;
    if (pipe(g_chld_pipe) != 0) {
        g_chld_pipe[0] = g_chld_pipe[1] = -1;
        return -1;
    }
    for (i = 0; i < 2; i++) {
        fcntl(g_chld_pipe[i], F_SETFL, fcntl(g_chld_pipe[i], F_GETFL) | O_NONBLOCK);
        fcntl(g_chld_pipe[i], F_SETFD, FD_CLOEXEC);
    }
    return 0;
}

static void chld_pipe_drain(void) {
    char junk[64];
    while (g_chld_pipe[0] >= 0 && read(g_chld_pipe[0], junk, sizeof(junk)) > 0) {
        /* empty it */
    }
}

/* Signal the whole group; SIGCONT wakes members stopped by SIGTTIN/SIGTTOU. */
static void signal_group(pid_t pid, int sig) {
    if (killpg(pid, sig) != 0) kill(pid, sig);
    if (sig != SIGKILL) {
        if (killpg(pid, SIGCONT) != 0) kill(pid, SIGCONT);
    }
}

/* Wait up to ms for pid to exit. Returns 1 if reaped (status set), else 0. */
static int wait_exit(pid_t pid, int *status, long ms) {
    double end = util_now_ms() + (double)ms;
    for (;;) {
        pid_t r = waitpid(pid, status, WNOHANG);
        if (r == pid) return 1;
        if (r < 0 && errno != EINTR) return 1;   /* already gone */
        if (util_now_ms() >= end) return 0;
        {
            struct timeval tv;
            tv.tv_sec = 0;
            tv.tv_usec = 20000;
            select(0, NULL, NULL, NULL, &tv);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Tool handler                                                        */
/* ------------------------------------------------------------------ */

#define END_EXITED      0
#define END_TIMEOUT     1
#define END_INTERRUPTED 2

static void tool_bash(const cJSON *input, const config_t *config, tool_result_t *out) {
    const char *command;
    long timeout_s;
    int fds[2];
    pid_t pid;
    capture_t cap;
    double deadline;
    double exit_seen;
    int status;
    int reaped;
    int how;
    int open_pipe;
    const char *shell;
    const char *err;
    char *argv[4];
    sigset_t all;
    sigset_t old_mask;
    struct sigaction old_chld;
    int have_chld;
    int check_wait;
    strbuf_t sb;
    char summary[160];

    command = json_str(input, "command");
    if (command == NULL || *command == '\0') {
        tool_error(out, "Missing required parameter: command");
        return;
    }
    timeout_s = json_long(input, "timeout", (long)config->bash_timeout_s);
    if (timeout_s < 1) timeout_s = 1;
    if (timeout_s > MAX_TIMEOUT_S) timeout_s = MAX_TIMEOUT_S;

    err = "Out of memory";
    if (capture_init(&cap) != 0) goto fail;
    err = "Could not create pipe";
    if (pipe(fds) != 0) goto fail;
    shell = shell_path();
    argv[0] = (char *)shell;
    argv[1] = (char *)"-c";
    argv[2] = (char *)command;
    argv[3] = NULL;
    /* The child inherits these (only children of ours read them). */
    setenv("PAGER", "cat", 1);
    setenv("GIT_PAGER", "cat", 1);
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
    have_chld = chld_pipe_ready() == 0;
    if (have_chld) {
        struct sigaction sa;
        chld_pipe_drain();
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = on_sigchld;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_NOCLDSTOP;
        sigaction(SIGCHLD, &sa, &old_chld);
    }

    fflush(stdout);
    fflush(stderr);
    /*
     * Block signals across the fork so no handler of ours can run in the
     * child before it resets them; the child restores old_mask after
     * resetting dispositions.
     */
    sigfillset(&all);
    sigprocmask(SIG_SETMASK, &all, &old_mask);
    pid = fork();
    if (pid == 0) {
        run_child(fds[1], shell, argv, &old_mask);
    }
    sigprocmask(SIG_SETMASK, &old_mask, NULL);
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        if (have_chld) sigaction(SIGCHLD, &old_chld, NULL);
        err = "Could not fork";
        goto fail;
    }

    setpgid(pid, pid);          /* also set in the child; whichever runs first */
    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);

    deadline = util_now_ms() + (double)timeout_s * 1000.0;
    exit_seen = 0;
    reaped = 0;
    status = 0;
    how = END_EXITED;
    open_pipe = 1;
    check_wait = 1;

    while (open_pipe) {
        fd_set rd;
        struct timeval tv;
        int r;
        int maxfd;

        if (util_interrupted()) {
            how = END_INTERRUPTED;
            break;
        }
        if (util_now_ms() >= deadline) {
            how = END_TIMEOUT;
            break;
        }
        /* With the SIGCHLD pipe, only poll when it fired or select idled. */
        if (!reaped && (check_wait || !have_chld)) {
            check_wait = 0;
            if (waitpid(pid, &status, WNOHANG) == pid) {
                reaped = 1;
                exit_seen = util_now_ms();
            }
        }
        if (reaped && util_now_ms() - exit_seen > (double)EXIT_DRAIN_MS) {
            break;              /* a background job still holds the pipe */
        }

        FD_ZERO(&rd);
        FD_SET(fds[0], &rd);
        maxfd = fds[0];
        if (have_chld && !reaped) {
            FD_SET(g_chld_pipe[0], &rd);
            if (g_chld_pipe[0] > maxfd) maxfd = g_chld_pipe[0];
        }
        tv.tv_sec = 0;
        tv.tv_usec = reaped ? 50000 : 100000;
        r = select(maxfd + 1, &rd, NULL, NULL, &tv);
        util_tick();
        if (r < 0) {
            check_wait = 1;
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) {
            check_wait = 1;
            continue;
        }
        if (have_chld && FD_ISSET(g_chld_pipe[0], &rd)) {
            chld_pipe_drain();  /* waitpid at the top of the loop */
            check_wait = 1;
        }
        if (!FD_ISSET(fds[0], &rd)) continue;
        for (;;) {
            size_t room;
            char *dst = capture_space(&cap, &room);
            ssize_t n = read(fds[0], dst, room);
            if (n > 0) {
                capture_commit(&cap, (size_t)n);
                continue;
            }
            if (n == 0) open_pipe = 0;
            else if (errno == EINTR) continue;
            break;              /* EAGAIN or error */
        }
    }
    close(fds[0]);
    if (have_chld) sigaction(SIGCHLD, &old_chld, NULL);

    if (how != END_EXITED) {
        signal_group(pid, SIGTERM);
        if (!reaped) reaped = wait_exit(pid, &status, KILL_GRACE_MS);
        signal_group(pid, SIGKILL);
    }
    if (!reaped) {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            /* retry */
        }
    }

    strbuf_init(&sb);
    if (cap.head_len == 0) strbuf_appends(&sb, "(no output)");
    else capture_emit(&cap, &sb);
    capture_free(&cap);
    if (sb.len > 0 && sb.data[sb.len - 1] != '\n') strbuf_appends(&sb, "\n");

    /* Summary: how it ended, when that is not a plain success. The last
       line of the text is always one "[...]" note (tool_display hides it). */
    summary[0] = '\0';
    if (how == END_TIMEOUT) {
        strbuf_appendf(&sb, "[Command timed out after %ld s and was killed]", timeout_s);
        strcpy(summary, "timed out");
        out->is_error = 1;
    } else if (how == END_INTERRUPTED) {
        strbuf_appends(&sb, "[Interrupted by the user]");
        strcpy(summary, "interrupted");
        out->is_error = 1;
    } else if (WIFEXITED(status)) {
        strbuf_appendf(&sb, "[Exit code %d]", WEXITSTATUS(status));
        if (WEXITSTATUS(status) != 0) {
            sprintf(summary, "exit %d", WEXITSTATUS(status));
        }
    } else if (WIFSIGNALED(status)) {
        strbuf_appendf(&sb, "[Killed by signal %d]", WTERMSIG(status));
        strcpy(summary, "killed");
    }

    if (sb.oom) {
        strbuf_free(&sb);
        tool_error(out, "Out of memory");
        return;
    }
    tool_utf8_sanitize(sb.data, sb.len);    /* NULs would truncate the text */
    {
        int was_error = out->is_error;
        tool_ok(out, strbuf_detach(&sb), summary);
        out->is_error = was_error;
        out->is_output = 1;
        out->failed = summary[0] != '\0';
    }
    return;
fail:
    capture_free(&cap);
    tool_error(out, err);
}

const tool_t TOOL_BASH = {
    "bash", S_BASH_DESC, S_BASH_SCHEMA, 0, tool_bash
};
