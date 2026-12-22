/*
 * shell.c - bash tool
 *
 * The command runs as `bash -c` (or `/bin/sh -c` where bash is missing, as on
 * Mac OS X 10.0/10.1) in its own process group:
 *   - stdin is /dev/null, so nothing can block waiting for input;
 *   - stdout and stderr share one pipe, so a flood on either cannot deadlock;
 *   - a select() loop reads it and notices Ctrl-C, which stops the whole
 *     group with SIGTERM, then SIGKILL;
 *   - output keeps the first and last 40 KB with a marker for what was cut;
 *   - once the shell exits, output is drained briefly and then abandoned, so
 *     a `server &` holding the pipe cannot hang the agent;
 *   - a command that runs for longer than the wait (60 s, or 1 s with
 *     `background`) becomes a background job: a copy of this process takes
 *     over the pipe and writes the output to a file, and the call returns. A
 *     note tells the model and the user when the job ends. Jobs are stopped
 *     by /clear and when CodeOSX exits.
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
#define EXIT_DRAIN_MS     250L
#define KILL_GRACE_MS     1000L
#define JOB_START_MS      1000.0            /* so that what fails at once says so */
#define JOB_FILE_MAX      (64L * 1024L * 1024L)
#define MAX_JOBS          16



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

static void run_child(int in_fd, int out_fd, char *const argv[], const sigset_t *mask) {
    static const int sigs[] = { SIGINT, SIGPIPE, SIGTTOU, SIGTTIN, SIGCHLD, 0 };
    static const char dropped[] = "[... earlier output dropped ...]\n";
    struct sigaction sa;
    char buf[4096];
    long size = 0;
    int fd;
    int i;
    int n;

    util_dying = NULL;          /* our jobs are not the child's */
    setpgid(0, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    for (i = 0; sigs[i] != 0; i++) sigaction(sigs[i], &sa, NULL);
    sigprocmask(SIG_SETMASK, mask, NULL);   /* the parent's mask before we blocked */

    if (in_fd < 0) in_fd = open("/dev/null", O_RDONLY);
    dup2(in_fd, 0);
    dup2(out_fd, 1);
    dup2(out_fd, 2);
    for (fd = 3; fd < 256; fd++) close(fd);   /* sockets, pipe ends */

    /* The copier of a job's output: until the last writer is gone. */
    while (argv == NULL) {
        n = (int)read(0, buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) _exit(0);
        size += n;
        if (size > JOB_FILE_MAX) {  /* a server that never stops: start the file again */
            size = n;
            if (ftruncate(1, 0) != 0 || write(1, dropped, sizeof(dropped) - 1) < 0) continue;
        }
        if (write(1, buf, (size_t)n) < 0) continue;     /* disk full: the job goes on */
    }
    execv(argv[0], argv);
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
/* Background jobs                                                     */
/* ------------------------------------------------------------------ */

static pid_t g_job[MAX_JOBS];           /* its shell while that runs, else 0 */
/* Its process group while anything in it runs; the last one: the command in the foreground */
static volatile pid_t g_group[MAX_JOBS + 1];
static volatile pid_t g_copier[MAX_JOBS];   /* writes its output to the file; 0: gone */
static char g_job_path[MAX_JOBS][48];   /* that file; it stays when the job has ended */
static int g_job_next = 0;              /* the slot unused for longest */
static char g_job_mine[MAX_JOBS];       /* started by the user */
static strbuf_t g_job_news;             /* ended, and nobody told yet */
static int g_job_wake = 0;              /* ...and worth a turn */
int shell_by_user = 0;
int shell_wakes = 0;

/*
 * Stop everything we started and remove the files: SIGTERM, and after at most
 * a second SIGKILL. Also from a signal handler (util_dying).
 */
static int g_grace = 20;     /* steps of 50 ms; a sub agent has less, as we are killed ourselves */

static void jobs_end(void) {
    struct timeval tv;
    int left = 1;
    int st;
    int i;
    int k;
    for (k = 0; k <= g_grace && left; k++) {
        left = 0;
        for (i = 0; i <= MAX_JOBS; i++) {
            pid_t pid = g_group[i];
            if (pid == 0) continue;
            if (k == 0) signal_group(pid, SIGTERM);
            if (k == g_grace) killpg(pid, SIGKILL);
            waitpid(pid, &st, WNOHANG);     /* a dead shell would count as alive */
            if (killpg(pid, 0) == 0) left = 1;
        }
        tv.tv_sec = 0;
        tv.tv_usec = 50000;
        if (left && k < g_grace) select(0, NULL, NULL, NULL, &tv);
    }
    for (i = 0; i < MAX_JOBS; i++) {
        if (g_copier[i] != 0) kill(g_copier[i], SIGKILL);
        if (g_job_path[i][0] != '\0') unlink(g_job_path[i]);
    }
}

/* Start the command, or (NULL) a copier from in_fd, in its own process group. */
static pid_t spawn(const char *command, int in_fd, int out_fd) {
    char *argv[4];
    sigset_t all;
    sigset_t old_mask;
    pid_t pid;

    argv[0] = (char *)shell_path();
    argv[1] = (char *)"-c";
    argv[2] = (char *)command;
    argv[3] = NULL;
    /* The child inherits these (only children of ours read them). */
    setenv("PAGER", "cat", 1);
    setenv("GIT_PAGER", "cat", 1);
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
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
    if (pid == 0) run_child(in_fd, out_fd, command != NULL ? argv : NULL, &old_mask);
    sigprocmask(SIG_SETMASK, &old_mask, NULL);
    if (pid > 0) setpgid(pid, pid);     /* also set in the child; whichever runs first */
    return pid;
}

static void jobs_reap(void) {
    int i;
    int st;
    int copied;
    for (i = 0; i < MAX_JOBS; i++) {
        long id = (long)g_job[i];
        if (g_group[i] != 0 && id == 0 && killpg(g_group[i], 0) != 0) g_group[i] = 0;
        if (g_copier[i] != 0 && wait_exit(g_copier[i], &copied, 0)) g_copier[i] = 0;
        if (id == 0 || waitpid((pid_t)id, &st, WNOHANG) != (pid_t)id) continue;
        g_job[i] = 0;
        /* The last lines are in the file when the copier is gone */
        if (g_copier[i] != 0 && wait_exit(g_copier[i], &copied, EXIT_DRAIN_MS)) g_copier[i] = 0;
        if (!g_job_mine[i] && !(WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM)) g_job_wake = 1;
        strbuf_appendf(&g_job_news, WIFSIGNALED(st)
                       ? "%s[Background job %ld was killed by signal %d; output in %s]"
                       : "%s[Background job %ld ended with exit code %d; output in %s]",
                       g_job_news.len > 0 ? "\n" : "", id,
                       WIFSIGNALED(st) ? WTERMSIG(st) : WEXITSTATUS(st), g_job_path[i]);
    }
}

int shell_jobs_ended(void) {
    int i;
    jobs_reap();
    if (g_job_news.len > 0) return 1;
    for (i = 0; i < MAX_JOBS && g_job[i] == 0; i++) {
    }
    return i < MAX_JOBS ? 0 : -1;
}

char *shell_job_news(int *wake) {
    jobs_reap();
    if (wake != NULL) *wake = g_job_wake;
    g_job_wake = 0;
    return g_job_news.len > 0 ? strbuf_detach(&g_job_news) : NULL;
}

void shell_jobs_stop(void) {
    int i;
    int st;

    jobs_end();
    for (i = 0; i < MAX_JOBS; i++) {
        if (g_job[i] != 0) wait_exit(g_job[i], &st, EXIT_DRAIN_MS);
        if (g_copier[i] != 0) wait_exit(g_copier[i], &st, EXIT_DRAIN_MS);
        g_job[i] = g_group[i] = g_copier[i] = 0;
    }
    memset(g_job_path, 0, sizeof(g_job_path));
    strbuf_free(&g_job_news);
    g_job_wake = 0;
}

/*
 * Turn the running command pid into a job: what it wrote so far (sb) goes to
 * a file, and the rest of the pipe in_fd too. 0 if there is no room for one.
 */
static int make_job(pid_t pid, int in_fd, strbuf_t *sb) {
    static int made = 0;
    char path[48];
    pid_t copier;
    int fd;
    int i;
    int k;

    for (k = 0; ; k++) {
        if (k == MAX_JOBS) return 0;
        i = (g_job_next + k) % MAX_JOBS;
        if (g_job[i] == 0 && g_group[i] == 0 && g_copier[i] == 0) break;
    }
    do {
        sprintf(path, "/tmp/codeosx-%ld-%d.log", (long)getpid(), ++made);
        fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_APPEND, 0600);
    } while (fd < 0 && errno == EEXIST);
    if (fd < 0) return 0;
    fcntl(in_fd, F_SETFL, fcntl(in_fd, F_GETFL) & ~O_NONBLOCK);
    if (sb->len > 0 && write(fd, sb->data, sb->len) < 0) {
        /* disk full: the job goes on */
    }
    copier = spawn(NULL, in_fd, fd);
    close(fd);
    if (copier < 0) {
        fcntl(in_fd, F_SETFL, fcntl(in_fd, F_GETFL) | O_NONBLOCK);
        unlink(path);
        return 0;
    }
    if (g_job_path[i][0] != '\0') unlink(g_job_path[i]);     /* 16 jobs ago */
    strcpy(g_job_path[i], path);
    g_job_next = i + 1;
    g_copier[i] = copier;
    g_job[i] = g_group[i] = pid;
    g_job_mine[i] = (char)shell_by_user;
    if (sb->len > 0 && sb->data[sb->len - 1] != '\n') strbuf_appends(sb, "\n");
    strbuf_appendf(sb, "[Still running, now as background job %ld; output in %s. "
                   "Stop it with kill -TERM -%ld%s]", (long)pid, path, (long)pid,
                   shell_wakes && !shell_by_user ? ". You will be woken when it ends" : "");
    return 1;
}

/* ------------------------------------------------------------------ */
/* Tool handler                                                        */
/* ------------------------------------------------------------------ */

#define END_EXITED      0
#define END_JOB         1
#define END_INTERRUPTED 2

static void tool_bash(const cJSON *input, const config_t *config, tool_result_t *out) {
    const char *command;
    int fds[2];
    pid_t pid;
    capture_t cap;
    double deadline;
    double exit_seen;
    int status;
    int reaped;
    int how;
    int open_pipe;
    const char *err;
    struct sigaction old_chld;
    int have_chld;
    int check_wait;
    strbuf_t sb;
    char summary[32];

    command = json_str(input, "command");
    if (command == NULL || *command == '\0') {
        tool_error(out, "Missing required parameter: command");
        return;
    }
    strbuf_init(&sb);
    err = "Out of memory";
    if (capture_init(&cap) != 0) goto fail;
    err = "Could not create pipe";
    if (pipe(fds) != 0) goto fail;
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

    /* For a "codeosx -p" in the command: the same model, and a sub agent */
    setenv("CODEOSX_MODEL", config->model, 1);
    setenv("CODEOSX_EFFORT", config->effort[0] != '\0' ? config->effort : "default", 1);
    setenv("CODEOSX_SUB_AGENT", "1", 1);
    if (config->sub_agent) g_grace = 10;
    pid = spawn(command, -1, fds[1]);
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        if (have_chld) sigaction(SIGCHLD, &old_chld, NULL);
        err = "Could not fork";
        goto fail;
    }

    g_group[MAX_JOBS] = pid;
    util_dying = jobs_end;
    close(fds[1]);
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);

    deadline = util_now_ms() + (json_bool(input, "background", 0) ? JOB_START_MS
                                : (double)config->bash_wait_s * 1000.0);
    exit_seen = 0;
    reaped = 0;
    status = 0;
    how = END_EXITED;
    open_pipe = 1;
    check_wait = 1;

    while (open_pipe || !reaped) {  /* (it may close its output and run on) */
        fd_set rd;
        struct timeval tv;
        int r;
        int maxfd;

        if (util_interrupted()) {
            how = END_INTERRUPTED;
            break;
        }
        if (!reaped && util_now_ms() >= deadline) {
            capture_emit(&cap, &sb);
            if (make_job(pid, fds[0], &sb)) {
                how = END_JOB;
                break;
            }
            strbuf_free(&sb);           /* no room for one: wait on, and try again */
            deadline = util_now_ms() + 1000.0;
        }
        /* With the SIGCHLD pipe, only poll when it fired or select idled. */
        if (!reaped && (check_wait || !have_chld)) {
            check_wait = 0;
            jobs_reap();        /* so that `kill -0 JOB` fails once it has ended */
            if (waitpid(pid, &status, WNOHANG) == pid) {
                reaped = 1;
                exit_seen = util_now_ms();
            }
        }
        if (reaped && util_now_ms() - exit_seen > (double)EXIT_DRAIN_MS) {
            break;              /* a background job still holds the pipe */
        }

        FD_ZERO(&rd);
        if (open_pipe) FD_SET(fds[0], &rd);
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

    if (how == END_JOB) {
        sprintf(summary, "background job %ld", (long)pid);
        goto done;
    }
    if (how == END_INTERRUPTED) {
        signal_group(pid, SIGTERM);
        if (!reaped) reaped = wait_exit(pid, &status, KILL_GRACE_MS);
        signal_group(pid, SIGKILL);
    }
    if (!reaped) {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            /* retry */
        }
    }

    if (cap.head_len == 0) strbuf_appends(&sb, "(no output)");
    else capture_emit(&cap, &sb);
    if (sb.len > 0 && sb.data[sb.len - 1] != '\n') strbuf_appends(&sb, "\n");

    /* Summary: how it ended, when that is not a plain success. The last
       line of the text is always one "[...]" note (tool_display hides it). */
    summary[0] = '\0';
    if (how == END_INTERRUPTED) {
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

done:
    g_group[MAX_JOBS] = 0;
    capture_free(&cap);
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
        out->failed = how != END_JOB && summary[0] != '\0';
    }
    return;
fail:
    capture_free(&cap);
    tool_error(out, err);
}

const tool_t TOOL_BASH = {
    "bash", S_BASH_DESC, S_BASH_SCHEMA, 0, tool_bash
};
