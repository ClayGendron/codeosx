/*
 * session.c - Session management for CodeOSX
 *
 * Manages conversation persistence using SQLite
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "session.h"
#include "util.h"
#include "sqlite/sqlite3.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libgen.h>

static sqlite3 *db = NULL;
static const char *last_error = NULL;

/*
 * SQL schema for sessions
 */
static const char *CREATE_SESSIONS_TABLE =
    "CREATE TABLE IF NOT EXISTS sessions ("
    "  session_id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  name TEXT NOT NULL,"
    "  created_at INTEGER NOT NULL,"
    "  updated_at INTEGER NOT NULL,"
    "  message_count INTEGER DEFAULT 0"
    ");";

static const char *CREATE_MESSAGES_TABLE =
    "CREATE TABLE IF NOT EXISTS messages ("
    "  message_id INTEGER PRIMARY KEY AUTOINCREMENT,"
    "  session_id INTEGER NOT NULL,"
    "  role TEXT NOT NULL,"
    "  content TEXT NOT NULL,"
    "  timestamp INTEGER NOT NULL,"
    "  FOREIGN KEY (session_id) REFERENCES sessions(session_id)"
    ");";

static const char *CREATE_MESSAGES_INDEX =
    "CREATE INDEX IF NOT EXISTS idx_messages_session "
    "ON messages(session_id);";

/*
 * Initialize session database
 */
int session_init(const char *db_path) {
    char *err_msg;
    char *dir_path;
    char path_copy[512];
    int rc;

    /* Ensure parent directory exists */
    strncpy(path_copy, db_path, sizeof(path_copy) - 1);
    path_copy[sizeof(path_copy) - 1] = '\0';
    dir_path = dirname(path_copy);

    if (util_mkdir_p(dir_path) != 0) {
        last_error = "Failed to create session directory";
        return -1;
    }

    /* Open database */
    rc = sqlite3_open(db_path, &db);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    /* Create tables */
    rc = sqlite3_exec(db, CREATE_SESSIONS_TABLE, NULL, NULL, &err_msg);
    if (rc != SQLITE_OK) {
        last_error = err_msg;
        sqlite3_free(err_msg);
        return -1;
    }

    rc = sqlite3_exec(db, CREATE_MESSAGES_TABLE, NULL, NULL, &err_msg);
    if (rc != SQLITE_OK) {
        last_error = err_msg;
        sqlite3_free(err_msg);
        return -1;
    }

    rc = sqlite3_exec(db, CREATE_MESSAGES_INDEX, NULL, NULL, &err_msg);
    if (rc != SQLITE_OK) {
        last_error = err_msg;
        sqlite3_free(err_msg);
        return -1;
    }

    return 0;
}

/*
 * Create a new session
 */
int session_create(const char *session_name) {
    sqlite3_stmt *stmt;
    const char *sql;
    time_t now;
    int rc;
    int session_id;

    if (!db) {
        last_error = "Database not initialized";
        return -1;
    }

    sql = "INSERT INTO sessions (name, created_at, updated_at, message_count) "
          "VALUES (?, ?, ?, 0);";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    now = time(NULL);
    sqlite3_bind_text(stmt, 1, session_name, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 2, (sqlite3_int64)now);
    sqlite3_bind_int64(stmt, 3, (sqlite3_int64)now);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        last_error = sqlite3_errmsg(db);
        sqlite3_finalize(stmt);
        return -1;
    }

    session_id = (int)sqlite3_last_insert_rowid(db);
    sqlite3_finalize(stmt);

    return session_id;
}

/*
 * Load a session by ID
 */
int session_load(int session_id, session_info_t *info) {
    sqlite3_stmt *stmt;
    const char *sql;
    int rc;

    if (!db || !info) {
        last_error = "Invalid parameters";
        return -1;
    }

    sql = "SELECT session_id, name, created_at, updated_at, message_count "
          "FROM sessions WHERE session_id = ?;";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session_id);

    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        info->session_id = sqlite3_column_int(stmt, 0);
        strncpy(info->name, (const char*)sqlite3_column_text(stmt, 1), 255);
        info->name[255] = '\0';
        info->created_at = (time_t)sqlite3_column_int64(stmt, 2);
        info->updated_at = (time_t)sqlite3_column_int64(stmt, 3);
        info->message_count = sqlite3_column_int(stmt, 4);
        sqlite3_finalize(stmt);
        return 0;
    }

    last_error = "Session not found";
    sqlite3_finalize(stmt);
    return -1;
}

/*
 * Save a message to the current session
 */
int session_save_message(int session_id, const char *role, const char *content) {
    sqlite3_stmt *stmt;
    const char *sql;
    time_t now;
    int rc;

    if (!db) {
        last_error = "Database not initialized";
        return -1;
    }

    /* Insert message */
    sql = "INSERT INTO messages (session_id, role, content, timestamp) "
          "VALUES (?, ?, ?, ?);";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    now = time(NULL);
    sqlite3_bind_int(stmt, 1, session_id);
    sqlite3_bind_text(stmt, 2, role, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, content, -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 4, (sqlite3_int64)now);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    /* Update session */
    sql = "UPDATE sessions SET updated_at = ?, message_count = message_count + 1 "
          "WHERE session_id = ?;";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    sqlite3_bind_int64(stmt, 1, (sqlite3_int64)now);
    sqlite3_bind_int(stmt, 2, session_id);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    return 0;
}

/*
 * Load all messages for a session
 */
int session_load_messages(int session_id, message_t **messages, int *num_messages) {
    sqlite3_stmt *stmt;
    const char *sql;
    message_t *msg_array;
    int rc;
    int count;
    int i;

    if (!db || !messages || !num_messages) {
        last_error = "Invalid parameters";
        return -1;
    }

    /* Count messages */
    sql = "SELECT COUNT(*) FROM messages WHERE session_id = ?;";
    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session_id);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        last_error = "Failed to count messages";
        sqlite3_finalize(stmt);
        return -1;
    }

    count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);

    if (count == 0) {
        *messages = NULL;
        *num_messages = 0;
        return 0;
    }

    /* Allocate array */
    msg_array = (message_t*)malloc(count * sizeof(message_t));
    if (!msg_array) {
        last_error = "Out of memory";
        return -1;
    }

    /* Load messages */
    sql = "SELECT message_id, session_id, role, content, timestamp "
          "FROM messages WHERE session_id = ? ORDER BY message_id;";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        free(msg_array);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session_id);

    i = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && i < count) {
        msg_array[i].message_id = sqlite3_column_int(stmt, 0);
        msg_array[i].session_id = sqlite3_column_int(stmt, 1);
        strncpy(msg_array[i].role, (const char*)sqlite3_column_text(stmt, 2), 31);
        msg_array[i].role[31] = '\0';
        strncpy(msg_array[i].content, (const char*)sqlite3_column_text(stmt, 3), 8191);
        msg_array[i].content[8191] = '\0';
        msg_array[i].timestamp = (time_t)sqlite3_column_int64(stmt, 4);
        i++;
    }

    sqlite3_finalize(stmt);

    *messages = msg_array;
    *num_messages = i;

    return 0;
}

/*
 * List all sessions
 */
int session_list_all(session_info_t **sessions, int *num_sessions) {
    sqlite3_stmt *stmt;
    const char *sql;
    session_info_t *session_array;
    int rc;
    int count;
    int i;

    if (!db || !sessions || !num_sessions) {
        last_error = "Invalid parameters";
        return -1;
    }

    /* Count sessions */
    sql = "SELECT COUNT(*) FROM sessions;";
    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        last_error = "Failed to count sessions";
        sqlite3_finalize(stmt);
        return -1;
    }

    count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);

    if (count == 0) {
        *sessions = NULL;
        *num_sessions = 0;
        return 0;
    }

    /* Allocate array */
    session_array = (session_info_t*)malloc(count * sizeof(session_info_t));
    if (!session_array) {
        last_error = "Out of memory";
        return -1;
    }

    /* Load sessions */
    sql = "SELECT session_id, name, created_at, updated_at, message_count "
          "FROM sessions ORDER BY updated_at DESC;";

    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        free(session_array);
        return -1;
    }

    i = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && i < count) {
        session_array[i].session_id = sqlite3_column_int(stmt, 0);
        strncpy(session_array[i].name, (const char*)sqlite3_column_text(stmt, 1), 255);
        session_array[i].name[255] = '\0';
        session_array[i].created_at = (time_t)sqlite3_column_int64(stmt, 2);
        session_array[i].updated_at = (time_t)sqlite3_column_int64(stmt, 3);
        session_array[i].message_count = sqlite3_column_int(stmt, 4);
        i++;
    }

    sqlite3_finalize(stmt);

    *sessions = session_array;
    *num_sessions = i;

    return 0;
}

/*
 * Delete a session and all its messages
 */
int session_delete(int session_id) {
    sqlite3_stmt *stmt;
    const char *sql;
    int rc;

    if (!db) {
        last_error = "Database not initialized";
        return -1;
    }

    /* Delete messages first */
    sql = "DELETE FROM messages WHERE session_id = ?;";
    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session_id);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    /* Delete session */
    sql = "DELETE FROM sessions WHERE session_id = ?;";
    rc = sqlite3_prepare_v2(db, sql, -1, &stmt, NULL);
    if (rc != SQLITE_OK) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, session_id);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        last_error = sqlite3_errmsg(db);
        return -1;
    }

    return 0;
}

/*
 * Close session database
 */
void session_cleanup(void) {
    if (db) {
        sqlite3_close(db);
        db = NULL;
    }
}

/*
 * Get last error message
 */
const char* session_get_error(void) {
    return last_error ? last_error : "Unknown error";
}
