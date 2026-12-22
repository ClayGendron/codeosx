/*
 * shell.h - bash tool
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOLS_SHELL_H
#define TOOLS_SHELL_H

#include "registry.h"

extern const tool_t TOOL_BASH;

/*
 * bash calls that run at the same time: shell_start starts the command of one
 * (once; its input must stay as it is until its result is fetched). Returns 1,
 * or 0 if it cannot now (8 are there, or it failed): then running the call when
 * no other is left starts it, or says what is wrong.
 * shell_next waits until one of them has ended, or become a job, and returns
 * its input (NULL: there are none), the first to end first. Running that call
 * fetches the result. Every call started must be fetched, after Ctrl-C too.
 */
int shell_start(const cJSON *input, const config_t *config);
const cJSON *shell_next(void);

/* 1: the command of this call was started and its result not yet fetched. */
int shell_started(const cJSON *input);

/*
 * A line for each background job that ended since the last call (malloc'd), or
 * NULL. *wake (if wake is not NULL): 1 if the model should hear of one now: not
 * of one stopped with SIGTERM.
 */
char *shell_job_news(int *wake);

/* 1: there is such news; 0: jobs are running; -1: neither. */
int shell_jobs_ended(void);

extern int shell_own;           /* what runs is the user's own !COMMAND */
extern int shell_wakes;         /* the end of a job starts a turn (a chat on a terminal) */

/* Stop all background jobs and remove their output files. */
void shell_jobs_stop(void);

#endif /* TOOLS_SHELL_H */
