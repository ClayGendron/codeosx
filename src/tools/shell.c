/*
 * shell.c - bash tool
 *
 * The command runs as `bash -c` (or `/bin/sh -c` where bash is missing, as on
 * Mac OS X 10.0/10.1) in its own process group:
 *   - stdin is /dev/null, so nothing can block waiting for input;
 *   - stdout and stderr share one pipe, so a flood on either cannot deadlock;
 *   - a select() loop reads it and notices Ctrl-C, which stops the whole
 *     group with SIGTERM, then SIGKILL;
 *   - several commands can run at the same time (shell_start): the loop that
 *     waits for one reads the pipes of all of them, so none is held up;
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
#define MAX_RUNS          8                 /* in the foreground at the same time */
#define MAX_READS         64                /* of one pipe, before the others get a turn */


/* ------------------------------------------------------------------ */
/* Head + tail capture                                                 */
/* ------------------------------------------------------------------ */

typedef struct {
    char *head;
    size_t head_len;
    char *tail;                 /* ring buffer (in the same allocation) */
    unsigned long tail_total;   /* bytes ever written to the ring */
} capture_t;

static int capture_init(capture_t *c) {
    c->head = (char *)malloc(2 * CAPTURE_HALF);
    if (c->head == NULL) return -1;
    c->tail = c->head + CAPTURE_HALF;
    c->head_len = 0;
    c->tail_total = 0;
    return 0;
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
/* Its process group while anything in it runs; the last ones: the commands in the foreground */
static volatile pid_t g_group[MAX_JOBS + MAX_RUNS];
static volatile pid_t g_copier[MAX_JOBS];   /* writes its output to the file; 0: gone */
static char g_job_path[MAX_JOBS][48];   /* that file; it stays when the job has ended */
static int g_job_next = 0;              /* the slot unused for longest */
static strbuf_t g_job_news;             /* ended, and nobody told yet */
static int g_job_wake = 0;              /* ...and worth a turn */
int shell_wakes = 0;
int shell_own = 0;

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
        for (i = 0; i < MAX_JOBS + MAX_RUNS; i++) {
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

/*
 * Start the command, or (NULL) a copier from in_fd (-1: nothing), in its own
 * process group. Its id is in *slot before a signal can end us: jobs_end finds it.
 */
static pid_t spawn(const char *command, int in_fd, int out_fd, volatile pid_t *slot) {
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
    if (pid > 0) {
        setpgid(pid, pid);              /* also set in the child; whichever runs first */
        *slot = pid;
    }
    sigprocmask(SIG_SETMASK, &old_mask, NULL);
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
        if (!(WIFSIGNALED(st) && WTERMSIG(st) == SIGTERM)) g_job_wake = 1;
        strbuf_appendf(&g_job_news, WIFSIGNALED(st)
                       ? str_get(S_M_JOB_KILLED)
                       : str_get(S_M_JOB_ENDED),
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
    copier = spawn(NULL, in_fd, fd, &g_copier[i]);
    close(fd);
    if (copier < 0) {
        fcntl(in_fd, F_SETFL, fcntl(in_fd, F_GETFL) | O_NONBLOCK);
        unlink(path);
        return 0;
    }
    if (g_job_path[i][0] != '\0') unlink(g_job_path[i]);     /* 16 jobs ago */
    strcpy(g_job_path[i], path);
    g_job_next = i + 1;
    g_job[i] = g_group[i] = pid;
    if (sb->len > 0 && sb->data[sb->len - 1] != '\n') strbuf_appends(sb, "\n");
    strbuf_appendf(sb, str_get(S_M_STILL_RUNNING), (long)pid, path, (long)pid,
                   shell_wakes ? ". You will be woken when it ends" : "");
    return 1;
}

/* ------------------------------------------------------------------ */
/* Commands in the foreground                                          */
/* ------------------------------------------------------------------ */

#define END_EXITED      0
#define END_JOB         1
#define END_INTERRUPTED 2

typedef struct {
    const cJSON *input;     /* the call it belongs to; NULL: a free slot */
    int running;            /* until it has ended, as how says */
    pid_t pid;
    volatile pid_t *group;  /* its place in g_group */
    int fd;                 /* its output; -1: that has ended */
    int reaped;             /* the shell exited, with this status */
    int status;
    int how;                /* END_... */
    double started;
    double deadline;        /* then it becomes a job; once reaped: no more output is read */
    double ended;
    capture_t cap;
    strbuf_t sb;            /* the result */
} run_t;

static run_t g_run[MAX_RUNS];
static int g_runs = 0;                  /* slots in use */
static struct sigaction g_old_chld;     /* put back when there are none */
static int g_check = 0;                 /* a command may have exited: look */

/* The slot of a call, or (NULL) a free one. NULL if there is none. */
static run_t *run_find(const cJSON *input) {
    int i;
    for (i = 0; i < MAX_RUNS; i++) {
        if (g_run[i].input == input) return &g_run[i];
    }
    return NULL;
}

/* Free the slot. */
static void run_free(run_t *r) {
    free(r->cap.head);
    strbuf_free(&r->sb);
    r->input = NULL;
    if (--g_runs == 0) sigaction(SIGCHLD, &g_old_chld, NULL);
}

/* Start the command of a call. Returns NULL, or what went wrong. */
static const char *run_start(const cJSON *input, const config_t *config) {
    const char *command = json_str(input, "command");
    run_t *r = run_find(NULL);
    const char *err;
    int fds[2];

    if (command == NULL || *command == '\0') return "Missing required parameter: command";
    err = "Out of memory";
    if (r == NULL) return err;      /* (the caller waits for one first) */
    if (chld_pipe_ready() != 0) return "Could not create pipe";
    memset(r, 0, sizeof(*r));
    r->input = input;
    strbuf_init(&r->sb);
    if (g_runs++ == 0) {
        struct sigaction sa;
        chld_pipe_drain();
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = on_sigchld;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_NOCLDSTOP;
        sigaction(SIGCHLD, &sa, &g_old_chld);
    }
    if (capture_init(&r->cap) != 0) goto fail;
    err = "Could not create pipe";
    if (pipe(fds) != 0) goto fail;

    /* For a "codeosx -p" in the command: the same model, and a sub agent */
    setenv("CODEOSX_MODEL", config->model, 1);
    setenv("CODEOSX_EFFORT", config->effort[0] != '\0' ? config->effort : "default", 1);
    setenv("CODEOSX_SUB_AGENT", "1", 1);
    if (config->sub_agent) g_grace = 10;
    r->group = &g_group[MAX_JOBS + (r - g_run)];
    util_dying = jobs_end;
    r->pid = spawn(command, -1, fds[1], r->group);
    close(fds[1]);
    if (r->pid < 0) {
        close(fds[0]);
        err = "Could not fork";
        goto fail;
    }
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL) | O_NONBLOCK);
    r->fd = fds[0];
    r->running = g_check = 1;
    r->started = util_now_ms();
    r->deadline = r->started + (json_bool(input, "background", 0) ? JOB_START_MS
                                : (double)config->bash_wait_s * 1000.0);
    return NULL;
fail:
    run_free(r);
    return err;
}

static void run_end(run_t *r, int how) {
    if (r->fd >= 0) close(r->fd);
    *r->group = 0;
    r->running = 0;
    r->how = how;
    r->ended = util_now_ms();
}

/* Ctrl-C: stop them all, together, so that it takes a second at most. */
static void runs_interrupt(void) {
    double end = util_now_ms() + (double)KILL_GRACE_MS;
    run_t *r;

    for (r = g_run; r < g_run + MAX_RUNS; r++) {
        if (r->running) signal_group(r->pid, SIGTERM);
    }
    for (r = g_run; r < g_run + MAX_RUNS; r++) {
        if (!r->running) continue;
        if (!r->reaped) r->reaped = wait_exit(r->pid, &r->status, (long)(end - util_now_ms()));
        signal_group(r->pid, SIGKILL);
        while (!r->reaped && waitpid(r->pid, &r->status, 0) < 0 && errno == EINTR) {
            /* retry */
        }
        run_end(r, END_INTERRUPTED);
    }
}

/* Read what a command has written, but not without end. */
static void run_read(run_t *r) {
    int k;
    for (k = 0; k < MAX_READS; k++) {
        size_t room;
        char *dst = capture_space(&r->cap, &room);
        ssize_t n = read(r->fd, dst, room);
        if (n > 0) {
            capture_commit(&r->cap, (size_t)n);
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n == 0) {
            close(r->fd);
            r->fd = -1;
        }
        return;                 /* the end, EAGAIN or an error */
    }
}

/* Attend to all commands, until something happens (100 ms at most). */
static void runs_attend(void) {
    fd_set rd;
    struct timeval tv;
    double now;
    int maxfd = g_chld_pipe[0];
    int ended = 0;
    run_t *r;

    if (util_interrupted()) {
        runs_interrupt();
        return;
    }
    if (g_check) jobs_reap();   /* so that `kill -0 JOB` fails once it has ended */
    FD_ZERO(&rd);
    FD_SET(g_chld_pipe[0], &rd);
    if (util_key_fd >= 0) FD_SET(util_key_fd, &rd);     /* (0: below maxfd) */
    tv.tv_sec = 0;
    tv.tv_usec = 100000;
    now = util_now_ms();
    for (r = g_run; r < g_run + MAX_RUNS; r++) {
        if (!r->running) continue;
        if (!r->reaped && now >= r->deadline) {
            capture_emit(&r->cap, &r->sb);
            if (make_job(r->pid, r->fd, &r->sb)) {
                run_end(r, END_JOB);
                ended = 1;
                continue;
            }
            strbuf_free(&r->sb);        /* no room for one: wait on, and try again */
            r->deadline = now + 1000.0;
        }
        if (!r->reaped && g_check && waitpid(r->pid, &r->status, WNOHANG) == r->pid) {
            r->reaped = 1;
            r->deadline = now + (double)EXIT_DRAIN_MS;
        }
        /* The shell may close its output and run on; or exit, and something it
           started in the background still holds the pipe */
        if (r->reaped && (r->fd < 0 || now >= r->deadline)) {
            run_end(r, END_EXITED);
            ended = 1;
            continue;
        }
        if (r->reaped) tv.tv_usec = 50000;
        if (r->fd >= 0) {
            FD_SET(r->fd, &rd);
            if (r->fd > maxfd) maxfd = r->fd;
        }
    }
    if (ended) return;

    /* Only look for exits when the SIGCHLD pipe fired or select idled. */
    util_tick();
    g_check = select(maxfd + 1, &rd, NULL, NULL, &tv) <= 0;
    if (g_check) return;
    if (FD_ISSET(g_chld_pipe[0], &rd)) {
        chld_pipe_drain();
        g_check = 1;
    }
    for (r = g_run; r < g_run + MAX_RUNS; r++) {
        if (r->running && r->fd >= 0 && FD_ISSET(r->fd, &rd)) run_read(r);
    }
}

int shell_started(const cJSON *input) {
    return input != NULL && run_find(input) != NULL;
}

int shell_start(const cJSON *input, const config_t *config) {
    return run_start(input, config) == NULL;
}

const cJSON *shell_next(void) {
    run_t *first = NULL;
    run_t *r;

    while (g_runs > 0) {
        for (r = g_run; r < g_run + MAX_RUNS; r++) {
            if (r->input != NULL && !r->running && (first == NULL || r->ended < first->ended)) {
                first = r;
            }
        }
        if (first != NULL) return first->input;
        runs_attend();
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Tool handler                                                        */
/* ------------------------------------------------------------------ */

static void tool_bash(const cJSON *input, const config_t *config, tool_result_t *out) {
    run_t *r;
    strbuf_t *sb;
    char summary[32];

    if (!shell_started(input)) {
        const char *err = run_start(input, config);
        if (err != NULL) {
            tool_error(out, err);
            return;
        }
    }
    r = run_find(input);
    while (r->running) runs_attend();
    sb = &r->sb;

    /* Summary: how it ended, when that is not a plain success. The last
       line of the text is always one "[...]" note (tool_display hides it). */
    summary[0] = '\0';
    if (r->how == END_JOB) {
        sprintf(summary, "background job %ld", (long)r->pid);
    } else {
        if (r->cap.head_len == 0) strbuf_appends(sb, "(no output)");
        else capture_emit(&r->cap, sb);
        if (sb->len > 0 && sb->data[sb->len - 1] != '\n') strbuf_appends(sb, "\n");
        if (r->how == END_INTERRUPTED) {
            strbuf_appends(sb, shell_own ? str_get(S_M_CANCELED_OWN)
                                         : str_get(S_M_CANCELED));
            strcpy(summary, "interrupted");
        } else if (WIFEXITED(r->status)) {
            strbuf_appendf(sb, "[Exit code %d]", WEXITSTATUS(r->status));
            if (WEXITSTATUS(r->status) != 0) {
                sprintf(summary, "exit %d", WEXITSTATUS(r->status));
            }
        } else if (WIFSIGNALED(r->status)) {
            strbuf_appendf(sb, "[Killed by signal %d]", WTERMSIG(r->status));
            strcpy(summary, "killed");
        }
    }
    if (sb->oom) {
        tool_error(out, "Out of memory");
    } else {
        tool_utf8_sanitize(sb->data, sb->len);  /* NULs would truncate the text */
        tool_ok(out, strbuf_detach(sb), summary);
        out->is_error = r->how == END_INTERRUPTED;
        out->is_output = 1;
        out->failed = r->how != END_JOB && summary[0] != '\0';
        out->secs = (r->ended - r->started) / 1000.0;
    }
    run_free(r);
}

const tool_t TOOL_BASH = {
    "bash", S_BASH_DESC, S_BASH_SCHEMA, 0, tool_bash
};
