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

const char *BASH_DESC =
    "Run a shell command and return its combined stdout and stderr plus the exit code. "
    "Each call starts a fresh shell in the current directory: cd and variables do not "
    "persist, so chain with && when needed. stdin is /dev/null, so interactive commands "
    "fail. Commands are killed after 'timeout' seconds (default 120, max 600). Long "
    "output keeps the beginning and end. Redirect output of background jobs to a file. "
    "This may be an old Mac OS X with BSD tools: avoid GNU-only flags.";

const char *BASH_SCHEMA =
    "{\"type\":\"object\",\"properties\":{"
    "\"command\":{\"type\":\"string\",\"description\":\"The command to run\"},"
    "\"timeout\":{\"type\":\"integer\",\"description\":\"Timeout in seconds (default 120, max 600)\"}"
    "},\"required\":[\"command\"]}";

static void (*g_tick)(void) = NULL;

void shell_set_tick(void (*tick)(void)) {
    g_tick = tick;
}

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

static void capture_add(capture_t *c, const char *data, size_t n) {
    size_t take;
    while (n > 0) {
        if (c->head_len < (size_t)CAPTURE_HALF) {
            take = (size_t)CAPTURE_HALF - c->head_len;
            if (take > n) take = n;
            memcpy(c->head + c->head_len, data, take);
            c->head_len += take;
        } else {
            size_t pos = (size_t)(c->tail_total % (unsigned long)CAPTURE_HALF);
            take = (size_t)CAPTURE_HALF - pos;
            if (take > n) take = n;
            memcpy(c->tail + pos, data, take);
            c->tail_total += take;
        }
        data += take;
        n -= take;
    }
}

static void capture_emit(capture_t *c, strbuf_t *sb) {
    size_t start;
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

static char env_pager[] = "PAGER=cat";
static char env_git_pager[] = "GIT_PAGER=cat";
static char env_git_prompt[] = "GIT_TERMINAL_PROMPT=0";

static void run_child(int out_fd, const char *command) {
    int fd;
    const char *shell;

    setpgid(0, 0);
    signal(SIGINT, SIG_DFL);
    signal(SIGPIPE, SIG_DFL);
    signal(SIGTTOU, SIG_DFL);
    signal(SIGTTIN, SIG_DFL);

    fd = open("/dev/null", O_RDONLY);
    if (fd >= 0 && fd != 0) {
        dup2(fd, 0);
        close(fd);
    }
    dup2(out_fd, 1);
    dup2(out_fd, 2);
    for (fd = 3; fd < 256; fd++) close(fd);   /* sockets, pipe ends */

    putenv(env_pager);
    putenv(env_git_pager);
    putenv(env_git_prompt);

    shell = (access("/bin/bash", X_OK) == 0) ? "/bin/bash" : "/bin/sh";
    execl(shell, shell, "-c", command, (char *)NULL);
    {
        static const char msg[] = "codeosx: could not exec shell\n";
        util_write_all(2, msg, sizeof(msg) - 1);
    }
    _exit(127);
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

void tool_bash(const cJSON *input, const config_t *config, tool_result_t *out) {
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
    char buf[8192];
    strbuf_t sb;
    char summary[160];
    size_t i;

    command = tool_arg_str(input, "command");
    if (command == NULL || *command == '\0') {
        tool_error(out, "Missing required parameter: command");
        return;
    }
    timeout_s = tool_arg_long(input, "timeout", (long)config->bash_timeout_s);
    if (timeout_s < 1) timeout_s = 1;
    if (timeout_s > MAX_TIMEOUT_S) timeout_s = MAX_TIMEOUT_S;

    if (capture_init(&cap) != 0) {
        capture_free(&cap);
        tool_error(out, "Out of memory");
        return;
    }
    if (pipe(fds) != 0) {
        capture_free(&cap);
        tool_error(out, "Could not create pipe");
        return;
    }

    fflush(stdout);
    fflush(stderr);
    pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        capture_free(&cap);
        tool_error(out, "Could not fork");
        return;
    }
    if (pid == 0) {
        close(fds[0]);
        run_child(fds[1], command);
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

    while (open_pipe) {
        fd_set rd;
        struct timeval tv;
        int r;

        if (util_interrupted()) {
            how = END_INTERRUPTED;
            break;
        }
        if (util_now_ms() >= deadline) {
            how = END_TIMEOUT;
            break;
        }
        if (!reaped && waitpid(pid, &status, WNOHANG) == pid) {
            reaped = 1;
            exit_seen = util_now_ms();
        }
        if (reaped && util_now_ms() - exit_seen > (double)EXIT_DRAIN_MS) {
            break;              /* a background job still holds the pipe */
        }

        FD_ZERO(&rd);
        FD_SET(fds[0], &rd);
        tv.tv_sec = 0;
        tv.tv_usec = reaped ? 50000 : 100000;
        r = select(fds[0] + 1, &rd, NULL, NULL, &tv);
        if (g_tick) g_tick();
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (r == 0) continue;
        for (;;) {
            ssize_t n = read(fds[0], buf, sizeof(buf));
            if (n > 0) {
                capture_add(&cap, buf, (size_t)n);
                continue;
            }
            if (n == 0) open_pipe = 0;
            else if (errno == EINTR) continue;
            break;              /* EAGAIN or error */
        }
    }
    close(fds[0]);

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

    /* Summary: first line of the command, shortened */
    for (i = 0; command[i] != '\0' && command[i] != '\n' && i < 60; i++) {
        summary[i] = command[i];
    }
    summary[i] = '\0';
    if (command[i] != '\0') strcat(summary, "...");

    if (how == END_TIMEOUT) {
        strbuf_appendf(&sb, "[Command timed out after %ld s and was killed]", timeout_s);
        strcat(summary, " (timed out)");
        out->is_error = 1;
    } else if (how == END_INTERRUPTED) {
        strbuf_appends(&sb, "[Interrupted by the user]");
        strcat(summary, " (interrupted)");
        out->is_error = 1;
    } else if (WIFEXITED(status)) {
        strbuf_appendf(&sb, "[Exit code %d]", WEXITSTATUS(status));
        if (WEXITSTATUS(status) != 0) {
            sprintf(summary + strlen(summary), " (exit %d)", WEXITSTATUS(status));
        }
    } else if (WIFSIGNALED(status)) {
        strbuf_appendf(&sb, "[Killed by signal %d]", WTERMSIG(status));
        strcat(summary, " (killed)");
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
    }
}
