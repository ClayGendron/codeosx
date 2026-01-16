/*
 * session.h - Session management for CodeOSX
 *
 * Manages conversation persistence using SQLite
 * Stores messages, tool calls, and session metadata
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#ifndef SESSION_H
#define SESSION_H

#include "config.h"
#include <time.h>

/*
 * Session metadata
 */
typedef struct {
    int session_id;
    char name[256];
    time_t created_at;
    time_t updated_at;
    int message_count;
} session_info_t;

/*
 * Message structure
 */
typedef struct {
    int message_id;
    int session_id;
    char role[32];        /* "user" or "assistant" */
    char content[8192];   /* Message content */
    time_t timestamp;
} message_t;

/*
 * Initialize session database
 * Creates tables if they don't exist
 */
int session_init(const char *db_path);

/*
 * Create a new session
 * Returns session_id on success, -1 on error
 */
int session_create(const char *session_name);

/*
 * Load a session by ID
 * Returns 0 on success, -1 on error
 */
int session_load(int session_id, session_info_t *info);

/*
 * Save a message to the current session
 */
int session_save_message(int session_id, const char *role, const char *content);

/*
 * Load all messages for a session
 * Populates messages array, sets num_messages
 * Caller must free messages array
 */
int session_load_messages(int session_id, message_t **messages, int *num_messages);

/*
 * List all sessions
 * Returns array of session_info_t, sets num_sessions
 * Caller must free array
 */
int session_list_all(session_info_t **sessions, int *num_sessions);

/*
 * Delete a session and all its messages
 */
int session_delete(int session_id);

/*
 * Close session database
 */
void session_cleanup(void);

/*
 * Get last error message
 */
const char* session_get_error(void);

#endif /* SESSION_H */
