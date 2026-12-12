/*
 * tool_approval.h - Ask before a tool changes anything
 *
 * Approval is an allowlist: only tools flagged TOOL_READ_ONLY run without
 * asking. The prompt shows the complete command / content / diff.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#ifndef TOOL_APPROVAL_H
#define TOOL_APPROVAL_H

#include "cJSON.h"
#include "tools/registry.h"

#define APPROVAL_MAX_ALWAYS 16

typedef struct {
    int auto_all;                               /* --yes or /auto on */
    const char *always[APPROVAL_MAX_ALWAYS];    /* tools allowed this session */
    int always_count;
} approval_t;

#define APPROVE_NO   0
#define APPROVE_YES  1

void approval_init(approval_t *a, int auto_all);
void approval_set_auto(approval_t *a, int on);
void approval_reset(approval_t *a);   /* forget "always" answers */

/*
 * Decide whether a tool call may run, prompting the user if needed.
 * If the answer is no, *why is set to a message for the model.
 */
int approval_check(approval_t *a, const tool_t *tool, const cJSON *input,
                   const char **why);

#endif /* TOOL_APPROVAL_H */
