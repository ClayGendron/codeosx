/*
 * Spawn-cost benchmark: fork() vs vfork() vs posix_spawn() with a parent
 * heap of a given size, each running /usr/bin/true and waiting for it.
 *
 *   cc -O2 -o bench_spawn scripts/bench_spawn.c && ./bench_spawn
 *
 * Prints the median microseconds per spawn for each method and heap size.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <spawn.h>
#include <sys/time.h>
#include <sys/wait.h>

extern char **environ;

#define RUNS 200

static const char *prog = "/usr/bin/true";

static double now_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec * 1e6 + tv.tv_usec;
}

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static double one(int method)
{
    char *argv[2];
    pid_t pid;
    int st;
    double t0 = now_us();

    argv[0] = (char *)prog;
    argv[1] = NULL;
    if (method == 2) {
        if (posix_spawn(&pid, prog, NULL, NULL, argv, environ) != 0) {
            perror("posix_spawn");
            exit(1);
        }
    } else {
        pid = method == 0 ? fork() : vfork();
        if (pid == 0) {
            execve(prog, argv, environ);
            _exit(127);
        }
        if (pid < 0) {
            perror("fork");
            exit(1);
        }
    }
    waitpid(pid, &st, 0);
    return now_us() - t0;
}

int main(void)
{
    static const size_t mb[] = { 2, 32, 256 };
    static const char *name[] = { "fork", "vfork", "posix_spawn" };
    double t[RUNS];
    size_t i;
    int m, r;
    char *heap;

    printf("%-12s %8s %12s\n", "method", "heap_MB", "median_us");
    for (i = 0; i < sizeof(mb) / sizeof(mb[0]); i++) {
        heap = malloc(mb[i] << 20);
        if (heap == NULL) {
            return 1;
        }
        memset(heap, 1, mb[i] << 20);      /* make every page resident */
        for (m = 0; m < 3; m++) {
            one(m);                         /* warm up */
            for (r = 0; r < RUNS; r++) {
                t[r] = one(m);
            }
            qsort(t, RUNS, sizeof(t[0]), cmp);
            printf("%-12s %8lu %12.0f\n", name[m], (unsigned long)mb[i], t[RUNS / 2]);
        }
        free(heap);
    }
    return 0;
}
