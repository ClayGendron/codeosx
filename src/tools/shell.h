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
 * A line for each background job that ended since the last call (malloc'd), or
 * NULL. *wake (if wake is not NULL): 1 if the model should hear of one now: not
 * of the user's own, nor of one stopped with SIGTERM.
 */
char *shell_job_news(int *wake);

/* 1: there is such news; 0: jobs are running; -1: neither. */
int shell_jobs_ended(void);

extern int shell_by_user;       /* the command being run is the user's */
extern int shell_wakes;         /* the end of a job starts a turn (a chat on a terminal) */

/* Stop all background jobs and remove their output files. */
void shell_jobs_stop(void);

#endif /* TOOLS_SHELL_H */
