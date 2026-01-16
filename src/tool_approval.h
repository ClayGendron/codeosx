/* Tool Approval System
 * Simple user approval for write_file, edit_file, and bash commands
 * GNU C89 compatible
 */

#ifndef TOOL_APPROVAL_H
#define TOOL_APPROVAL_H

/* Approval mode */
typedef enum {
    APPROVAL_MODE_NORMAL,  /* Prompt for dangerous operations */
    APPROVAL_MODE_AUTO     /* Auto-approve everything (/control auto) */
} approval_mode_t;

/* Approval context */
typedef struct {
    approval_mode_t mode;
} approval_context_t;

/* Initialize approval context */
void approval_init(approval_context_t *ctx);

/* Check if tool needs approval
 * Returns 1 if approval needed, 0 otherwise
 */
int approval_needs_approval(const char *tool_name);

/* Prompt user for approval
 * Returns 1 if approved, 0 if denied
 */
int approval_prompt_user(const char *tool_name, const char *input_json);

/* Set approval mode */
void approval_set_mode(approval_context_t *ctx, approval_mode_t mode);

/* Get current mode */
approval_mode_t approval_get_mode(const approval_context_t *ctx);

#endif /* TOOL_APPROVAL_H */
