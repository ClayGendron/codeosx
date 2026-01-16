/*
 * CodeOSX - Claude CLI for Mac OS X
 * tools.c - Tool registry and built-in tools
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "tools.h"
#include "json.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include <fnmatch.h>
#include <regex.h>
#include <limits.h>

/* Static result buffer for simple results */
static char result_buffer[TOOL_RESULT_SIZE];

/* Static storage for enhanced edit/write/read/bash/list/grep/find info */
static edit_info_t last_edit_info = {0};
static write_info_t last_write_info = {0};
static read_info_t last_read_info = {0};
static bash_info_t last_bash_info = {0};
static list_info_t last_list_info = {0};
static grep_info_t last_grep_info = {0};
static find_info_t last_find_info = {0};

/* Track files that have been read (for edit validation) */
#define MAX_READ_FILES 64
static char *read_files[MAX_READ_FILES];
static int read_file_count = 0;

static void track_file_read(const char *path)
{
    int i;
    /* Check if already tracked */
    for (i = 0; i < read_file_count; i++) {
        if (strcmp(read_files[i], path) == 0) return;
    }
    /* Add to tracking list */
    if (read_file_count < MAX_READ_FILES) {
        read_files[read_file_count++] = strdup(path);
    }
}

static int was_file_read(const char *path)
{
    int i;
    for (i = 0; i < read_file_count; i++) {
        if (strcmp(read_files[i], path) == 0) return 1;
    }
    return 0;
}

void tools_clear_read_tracking(void)
{
    int i;
    for (i = 0; i < read_file_count; i++) {
        free(read_files[i]);
        read_files[i] = NULL;
    }
    read_file_count = 0;
}

/* Helper to count lines in a string */
static int count_string_lines(const char *str)
{
    int count = 0;
    const char *p = str;
    if (str == NULL || str[0] == '\0') return 0;
    count = 1;
    while (*p) {
        if (*p == '\n') count++;
        p++;
    }
    return count;
}

/* Helper to find line number of a string within content */
static int find_line_number(const char *content, const char *needle)
{
    const char *pos = strstr(content, needle);
    int line = 1;
    const char *p;

    if (pos == NULL) return 0;

    for (p = content; p < pos; p++) {
        if (*p == '\n') line++;
    }
    return line;
}

/* Clear edit info */
void tools_clear_edit_info(void)
{
    if (last_edit_info.path) { free(last_edit_info.path); last_edit_info.path = NULL; }
    if (last_edit_info.old_string) { free(last_edit_info.old_string); last_edit_info.old_string = NULL; }
    if (last_edit_info.new_string) { free(last_edit_info.new_string); last_edit_info.new_string = NULL; }
    last_edit_info.line_number = 0;
    last_edit_info.replacements = 0;
    last_edit_info.additions = 0;
    last_edit_info.removals = 0;
}

/* Clear write info */
void tools_clear_write_info(void)
{
    if (last_write_info.path) { free(last_write_info.path); last_write_info.path = NULL; }
    if (last_write_info.content) { free(last_write_info.content); last_write_info.content = NULL; }
    last_write_info.line_count = 0;
    last_write_info.byte_count = 0;
}

/* Get last edit info */
edit_info_t *tools_get_last_edit_info(void)
{
    return &last_edit_info;
}

/* Get last write info */
write_info_t *tools_get_last_write_info(void)
{
    return &last_write_info;
}

/* Clear read info */
void tools_clear_read_info(void)
{
    if (last_read_info.path) { free(last_read_info.path); last_read_info.path = NULL; }
    if (last_read_info.content) { free(last_read_info.content); last_read_info.content = NULL; }
    last_read_info.line_count = 0;
}

/* Get last read info */
read_info_t *tools_get_last_read_info(void)
{
    return &last_read_info;
}

/* Clear bash info */
void tools_clear_bash_info(void)
{
    if (last_bash_info.command) { free(last_bash_info.command); last_bash_info.command = NULL; }
    if (last_bash_info.output) { free(last_bash_info.output); last_bash_info.output = NULL; }
}

/* Get last bash info */
bash_info_t *tools_get_last_bash_info(void)
{
    return &last_bash_info;
}

/* Clear list info */
void tools_clear_list_info(void)
{
    if (last_list_info.path) { free(last_list_info.path); last_list_info.path = NULL; }
    if (last_list_info.content) { free(last_list_info.content); last_list_info.content = NULL; }
    last_list_info.entry_count = 0;
}

/* Get last list info */
list_info_t *tools_get_last_list_info(void)
{
    return &last_list_info;
}

/* Clear grep info */
void tools_clear_grep_info(void)
{
    if (last_grep_info.pattern) { free(last_grep_info.pattern); last_grep_info.pattern = NULL; }
    if (last_grep_info.content) { free(last_grep_info.content); last_grep_info.content = NULL; }
    last_grep_info.match_count = 0;
}

/* Get last grep info */
grep_info_t *tools_get_last_grep_info(void)
{
    return &last_grep_info;
}

/* Clear find info */
void tools_clear_find_info(void)
{
    if (last_find_info.pattern) { free(last_find_info.pattern); last_find_info.pattern = NULL; }
    if (last_find_info.content) { free(last_find_info.content); last_find_info.content = NULL; }
    last_find_info.file_count = 0;
}

/* Get last find info */
find_info_t *tools_get_last_find_info(void)
{
    return &last_find_info;
}

/* Helper to create error result */
static tool_result_t make_error(const char *msg)
{
    tool_result_t r;
    r.value = strdup(msg);
    r.is_error = 1;
    return r;
}

/* Helper to create success result */
static tool_result_t make_result(const char *value)
{
    tool_result_t r;
    r.value = strdup(value);
    r.is_error = 0;
    return r;
}

/* Helper to extract string from parsed JSON */
static const char *get_json_string(json_value_t *root, const char *key)
{
    json_value_t *val = json_get(root, key);
    if (val == NULL) return NULL;
    return json_string(val);
}

/* Helper to extract bool from parsed JSON */
static int get_json_bool(json_value_t *root, const char *key, int default_val)
{
    json_value_t *val = json_get(root, key);
    if (val == NULL) return default_val;
    return json_bool(val);
}

/* Helper to extract int from parsed JSON */
static int get_json_int(json_value_t *root, const char *key, int default_val)
{
    json_value_t *val = json_get(root, key);
    if (val == NULL) return default_val;
    return (int)json_number(val);
}

/*
 * ============================================================================
 * read_file tool
 * ============================================================================
 */
tool_result_t tool_read_file(const char *input_json)
{
    json_value_t *root;
    const char *path;
    FILE *f;
    long file_size;
    char *content;
    size_t bytes_read;
    int truncated = 0;
    size_t max_size = 50000;
    char path_copy[PATH_MAX];

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    path = get_json_string(root, "path");
    if (path == NULL) {
        json_free(root);
        return make_error("Missing required parameter: path");
    }

    /* Check absolute path */
    if (path[0] != '/') {
        json_free(root);
        return make_error("Path must be absolute (start with /)");
    }

    /* Save path before freeing JSON (path points into JSON memory) */
    snprintf(path_copy, sizeof(path_copy), "%s", path);

    /* Open file */
    f = fopen(path_copy, "r");
    if (f == NULL) {
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "Failed to open file: %s", strerror(errno));
        return make_error(result_buffer);
    }

    /* Get file size */
    fseek(f, 0, SEEK_END);
    file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (file_size < 0) {
        fclose(f);
        json_free(root);
        return make_error("Failed to get file size");
    }

    /* Truncate if too large */
    if ((size_t)file_size > max_size) {
        file_size = (long)max_size;
        truncated = 1;
    }

    /* Allocate and read */
    content = (char *)malloc((size_t)file_size + 1);
    if (content == NULL) {
        fclose(f);
        json_free(root);
        return make_error("Memory allocation failed");
    }

    bytes_read = fread(content, 1, (size_t)file_size, f);
    content[bytes_read] = '\0';
    fclose(f);
    json_free(root);

    /* Track this file as read */
    track_file_read(path_copy);

    /* Store read info for display */
    tools_clear_read_info();
    last_read_info.path = strdup(path_copy);
    last_read_info.content = strdup(content);
    last_read_info.line_count = count_string_lines(content);

    /* Format result as JSON */
    if (truncated) {
        snprintf(result_buffer, sizeof(result_buffer),
                 "{\"content\":%s,\"truncated\":true,\"path\":\"%s\"}",
                 content, path_copy);
    } else {
        /* For simplicity, return content directly - in practice would need escaping */
        snprintf(result_buffer, sizeof(result_buffer),
                 "File: %s\n\n%s", path_copy, content);
    }

    free(content);
    return make_result(result_buffer);
}

/*
 * ============================================================================
 * write_file tool
 * ============================================================================
 */
tool_result_t tool_write_file(const char *input_json)
{
    json_value_t *root;
    const char *path;
    const char *content;
    FILE *f;
    size_t len;
    char *dir_path;
    char *last_slash;
    char path_copy[PATH_MAX];

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    path = get_json_string(root, "path");
    content = get_json_string(root, "content");

    if (path == NULL) {
        json_free(root);
        return make_error("Missing required parameter: path");
    }
    if (content == NULL) {
        json_free(root);
        return make_error("Missing required parameter: content");
    }

    /* Check absolute path */
    if (path[0] != '/') {
        json_free(root);
        return make_error("Path must be absolute (start with /)");
    }

    /* Save path before freeing JSON (path points into JSON memory) */
    snprintf(path_copy, sizeof(path_copy), "%s", path);

    /* Create parent directories if needed */
    dir_path = strdup(path_copy);
    last_slash = strrchr(dir_path, '/');
    if (last_slash != NULL && last_slash != dir_path) {
        *last_slash = '\0';
        /* Simple mkdir -p equivalent (doesn't handle all cases) */
        mkdir(dir_path, 0755);
    }
    free(dir_path);

    /* Write file */
    f = fopen(path_copy, "w");
    if (f == NULL) {
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "Failed to open file for writing: %s", strerror(errno));
        return make_error(result_buffer);
    }

    len = strlen(content);
    if (fwrite(content, 1, len, f) != len) {
        fclose(f);
        json_free(root);
        return make_error("Failed to write file content");
    }

    fclose(f);

    /* Store write info for display (must copy content before json_free) */
    tools_clear_write_info();
    last_write_info.path = strdup(path_copy);
    last_write_info.content = strdup(content);
    last_write_info.line_count = count_string_lines(content);
    last_write_info.byte_count = len;

    /* Auto-track written file so immediate edits work */
    track_file_read(path_copy);

    /* Build result BEFORE freeing JSON (content points into JSON memory) */
    snprintf(result_buffer, sizeof(result_buffer),
             "Successfully wrote %zu bytes to %s\n\n"
             "File content:\n%s",
             len, path_copy, content);

    json_free(root);

    return make_result(result_buffer);
}

/*
 * ============================================================================
 * edit_file tool
 * ============================================================================
 */
tool_result_t tool_edit_file(const char *input_json)
{
    json_value_t *root;
    const char *path;
    const char *old_string;
    const char *new_string;
    int replace_all;
    FILE *f;
    long file_size;
    char *content;
    char *new_content;
    char *pos;
    int count = 0;
    size_t old_len, new_len;
    char path_copy[PATH_MAX];

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    path = get_json_string(root, "path");
    old_string = get_json_string(root, "old_string");
    new_string = get_json_string(root, "new_string");
    replace_all = get_json_bool(root, "replace_all", 0);

    if (path == NULL || old_string == NULL || new_string == NULL) {
        json_free(root);
        return make_error("Missing required parameters");
    }

    if (path[0] != '/') {
        json_free(root);
        return make_error("Path must be absolute");
    }

    /* Save path before freeing JSON (path points into JSON memory) */
    snprintf(path_copy, sizeof(path_copy), "%s", path);

    /* Require read before edit for existing files */
    if (!was_file_read(path_copy)) {
        /* Check if file exists - if so, it needs to be read first */
        FILE *check = fopen(path_copy, "r");
        if (check != NULL) {
            fclose(check);
            json_free(root);
            return make_error(
                "You must use read_file before editing an existing file. "
                "This ensures you have the exact file contents. "
                "Please read the file first, then retry the edit.");
        }
        /* File doesn't exist - allow edit (will fail when opening anyway) */
    }

    /* Read file */
    f = fopen(path_copy, "r");
    if (f == NULL) {
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "Failed to open file: %s", strerror(errno));
        return make_error(result_buffer);
    }

    fseek(f, 0, SEEK_END);
    file_size = ftell(f);
    fseek(f, 0, SEEK_SET);

    content = (char *)malloc((size_t)file_size + 1);
    if (content == NULL) {
        fclose(f);
        json_free(root);
        return make_error("Memory allocation failed");
    }

    fread(content, 1, (size_t)file_size, f);
    content[file_size] = '\0';
    fclose(f);

    /* Count occurrences */
    old_len = strlen(old_string);
    new_len = strlen(new_string);
    pos = content;
    while ((pos = strstr(pos, old_string)) != NULL) {
        count++;
        pos += old_len;
    }

    if (count == 0) {
        /* Provide more helpful error message showing first 50 chars of each */
        char debug_msg[512];
        char old_preview[60];
        char content_preview[60];
        int i;

        /* Create preview of old_string */
        for (i = 0; i < 50 && old_string[i] != '\0'; i++) {
            if (old_string[i] == '\n') {
                old_preview[i] = '\\';
                if (i + 1 < 50) old_preview[++i] = 'n';
            } else {
                old_preview[i] = old_string[i];
            }
        }
        old_preview[i] = '\0';

        /* Create preview of file content */
        for (i = 0; i < 50 && content[i] != '\0'; i++) {
            if (content[i] == '\n') {
                content_preview[i] = '\\';
                if (i + 1 < 50) content_preview[++i] = 'n';
            } else {
                content_preview[i] = content[i];
            }
        }
        content_preview[i] = '\0';

        snprintf(debug_msg, sizeof(debug_msg),
                 "old_string not found in file.\n"
                 "Looking for: \"%s...\"\n"
                 "File starts: \"%s...\"",
                 old_preview, content_preview);

        free(content);
        json_free(root);
        return make_error(debug_msg);
    }

    if (!replace_all && count > 1) {
        free(content);
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "old_string appears %d times. Use replace_all=true or provide unique string", count);
        return make_error(result_buffer);
    }

    /* Allocate new content buffer */
    new_content = (char *)malloc((size_t)file_size + (count * (new_len - old_len)) + 1);
    if (new_content == NULL) {
        free(content);
        json_free(root);
        return make_error("Memory allocation failed");
    }

    /* Perform replacement */
    {
        char *src = content;
        char *dst = new_content;
        int replacements = 0;

        while (*src != '\0') {
            if (strncmp(src, old_string, old_len) == 0 &&
                (replace_all || replacements == 0)) {
                memcpy(dst, new_string, new_len);
                dst += new_len;
                src += old_len;
                replacements++;
            } else {
                *dst++ = *src++;
            }
        }
        *dst = '\0';
    }

    /* Write back */
    f = fopen(path_copy, "w");
    if (f == NULL) {
        free(content);
        free(new_content);
        json_free(root);
        return make_error("Failed to open file for writing");
    }

    fputs(new_content, f);
    fclose(f);

    /* Store edit info for display */
    tools_clear_edit_info();
    last_edit_info.path = strdup(path_copy);
    last_edit_info.old_string = strdup(old_string);
    last_edit_info.new_string = strdup(new_string);
    last_edit_info.line_number = find_line_number(content, old_string);
    last_edit_info.replacements = replace_all ? count : 1;
    last_edit_info.removals = count_string_lines(old_string);
    last_edit_info.additions = count_string_lines(new_string);

    /* Build result BEFORE freeing (new_string points into JSON memory) */
    snprintf(result_buffer, sizeof(result_buffer),
             "Successfully edited %s (%d replacement%s)\n\n"
             "New content at line %d:\n%s",
             path_copy, replace_all ? count : 1, (replace_all && count > 1) ? "s" : "",
             last_edit_info.line_number, new_string);

    free(content);
    free(new_content);
    json_free(root);

    return make_result(result_buffer);
}

/*
 * ============================================================================
 * list_directory tool
 * ============================================================================
 */
tool_result_t tool_list_directory(const char *input_json)
{
    json_value_t *root;
    const char *path;
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[PATH_MAX];
    int count = 0;
    size_t offset = 0;

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    path = get_json_string(root, "path");
    if (path == NULL) {
        json_free(root);
        return make_error("Missing required parameter: path");
    }

    if (path[0] != '/') {
        json_free(root);
        return make_error("Path must be absolute");
    }

    dir = opendir(path);
    if (dir == NULL) {
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "Failed to open directory: %s", strerror(errno));
        return make_error(result_buffer);
    }

    offset = snprintf(result_buffer, sizeof(result_buffer),
                      "Directory: %s\n\n", path);

    while ((entry = readdir(dir)) != NULL && offset < sizeof(result_buffer) - 256) {
        /* Skip . and .. */
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                                   "%s/\n", entry->d_name);
            } else if (S_ISLNK(st.st_mode)) {
                offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                                   "%s@\n", entry->d_name);
            } else {
                offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                                   "%s\n", entry->d_name);
            }
        } else {
            offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                               "%s\n", entry->d_name);
        }
        count++;
    }

    closedir(dir);

    offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                       "\n%d items", count);

    /* Store list info for display */
    tools_clear_list_info();
    last_list_info.path = strdup(path);
    last_list_info.content = strdup(result_buffer);
    last_list_info.entry_count = count;

    json_free(root);
    return make_result(result_buffer);
}

/*
 * ============================================================================
 * bash tool
 * ============================================================================
 */

/* Dangerous command patterns */
static const char *DANGEROUS_PATTERNS[] = {
    "rm -rf /",
    "rm -fr /",
    "mkfs",
    "dd if=",
    "> /dev/",
    "chmod -R 777 /",
    "chmod 777 -R /",
    ":(){:|:&};:",
    "mv * /dev/null",
    NULL
};

static int is_dangerous_command(const char *cmd)
{
    int i;
    for (i = 0; DANGEROUS_PATTERNS[i] != NULL; i++) {
        if (strstr(cmd, DANGEROUS_PATTERNS[i]) != NULL) {
            return 1;
        }
    }
    return 0;
}

tool_result_t tool_bash(const char *input_json)
{
    json_value_t *root;
    const char *command;
    char command_copy[1024];
    int timeout;
    int pipefd[2];
    pid_t pid;
    int status;
    ssize_t n;
    size_t total = 0;
    char *output;

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    command = get_json_string(root, "command");
    timeout = get_json_int(root, "timeout", 30);
    (void)timeout;  /* TODO: implement timeout support */

    if (command == NULL) {
        json_free(root);
        return make_error("Missing required parameter: command");
    }

    /* Save command before freeing JSON */
    snprintf(command_copy, sizeof(command_copy), "%s", command);

    /* Safety check */
    if (is_dangerous_command(command_copy)) {
        json_free(root);
        return make_error("Dangerous command blocked for safety");
    }

    /* Create pipe for output */
    if (pipe(pipefd) < 0) {
        json_free(root);
        return make_error("Failed to create pipe");
    }

    pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        json_free(root);
        return make_error("Failed to fork process");
    }

    if (pid == 0) {
        /* Child process */
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);

        execl("/bin/sh", "sh", "-c", command_copy, (char *)NULL);
        _exit(127);
    }

    /* Parent process */
    close(pipefd[1]);

    output = (char *)malloc(TOOL_RESULT_SIZE);
    if (output == NULL) {
        close(pipefd[0]);
        waitpid(pid, &status, 0);
        json_free(root);
        return make_error("Memory allocation failed");
    }

    /* Read output */
    while (total < TOOL_RESULT_SIZE - 1) {
        n = read(pipefd[0], output + total, TOOL_RESULT_SIZE - 1 - total);
        if (n <= 0) break;
        total += n;
    }
    output[total] = '\0';
    close(pipefd[0]);

    /* Wait for child */
    waitpid(pid, &status, 0);

    json_free(root);

    /* Format result */
    if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
        snprintf(result_buffer, sizeof(result_buffer),
                 "Exit code: %d\n\n%s", WEXITSTATUS(status), output);
    } else if (total > 0) {
        snprintf(result_buffer, sizeof(result_buffer), "%s", output);
    } else {
        snprintf(result_buffer, sizeof(result_buffer), "(no output)");
    }

    /* Store bash info for display */
    tools_clear_bash_info();
    last_bash_info.command = strdup(command_copy);
    last_bash_info.output = strdup(result_buffer);

    free(output);
    return make_result(result_buffer);
}

/*
 * ============================================================================
 * grep tool
 * ============================================================================
 */

/* Searchable file extensions */
static const char *SEARCHABLE_EXTS[] = {
    ".py", ".txt", ".md", ".rst", ".json", ".yaml", ".yml",
    ".xml", ".html", ".css", ".js", ".sh", ".bash",
    ".c", ".cpp", ".h", ".java", ".go", ".rs",
    ".rb", ".php", ".pl", ".sql", ".ini", ".cfg", ".conf",
    NULL
};

static int is_searchable_file(const char *filename)
{
    int i;
    size_t len = strlen(filename);

    for (i = 0; SEARCHABLE_EXTS[i] != NULL; i++) {
        size_t ext_len = strlen(SEARCHABLE_EXTS[i]);
        if (len > ext_len &&
            strcmp(filename + len - ext_len, SEARCHABLE_EXTS[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static void grep_file(const char *filepath, regex_t *regex,
                      char *buf, size_t *offset, size_t buf_size, int *count)
{
    FILE *f;
    char line[1024];
    int line_num = 0;

    f = fopen(filepath, "r");
    if (f == NULL) return;

    while (fgets(line, sizeof(line), f) != NULL && *count < 100) {
        line_num++;
        /* Remove newline */
        line[strcspn(line, "\n\r")] = '\0';

        if (regexec(regex, line, 0, NULL, 0) == 0) {
            /* Match found */
            if (*offset < buf_size - 256) {
                *offset += snprintf(buf + *offset, buf_size - *offset,
                                    "%s:%d: %s\n", filepath, line_num, line);
                (*count)++;
            }
        }
    }

    fclose(f);
}

static void grep_directory(const char *path, regex_t *regex,
                           char *buf, size_t *offset, size_t buf_size, int *count)
{
    DIR *dir;
    struct dirent *entry;
    char full_path[PATH_MAX];
    struct stat st;

    dir = opendir(path);
    if (dir == NULL) return;

    while ((entry = readdir(dir)) != NULL && *count < 100) {
        /* Skip hidden files/dirs */
        if (entry->d_name[0] == '.') continue;

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                grep_directory(full_path, regex, buf, offset, buf_size, count);
            } else if (S_ISREG(st.st_mode) && is_searchable_file(entry->d_name)) {
                grep_file(full_path, regex, buf, offset, buf_size, count);
            }
        }
    }

    closedir(dir);
}

tool_result_t tool_grep(const char *input_json)
{
    json_value_t *root;
    const char *pattern;
    const char *path;
    char pattern_copy[256];
    int ignore_case;
    regex_t regex;
    int flags;
    int ret;
    size_t offset = 0;
    int count = 0;
    struct stat st;

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    pattern = get_json_string(root, "pattern");
    path = get_json_string(root, "path");
    ignore_case = get_json_bool(root, "ignore_case", 0);

    if (pattern == NULL || path == NULL) {
        json_free(root);
        return make_error("Missing required parameters: pattern, path");
    }

    /* Save pattern before freeing JSON */
    snprintf(pattern_copy, sizeof(pattern_copy), "%s", pattern);

    /* Compile regex */
    flags = REG_EXTENDED | REG_NEWLINE;
    if (ignore_case) flags |= REG_ICASE;

    ret = regcomp(&regex, pattern, flags);
    if (ret != 0) {
        json_free(root);
        return make_error("Invalid regex pattern");
    }

    /* Check path type */
    if (stat(path, &st) != 0) {
        regfree(&regex);
        json_free(root);
        snprintf(result_buffer, sizeof(result_buffer),
                 "Path does not exist: %s", path);
        return make_error(result_buffer);
    }

    if (S_ISREG(st.st_mode)) {
        grep_file(path, &regex, result_buffer, &offset, sizeof(result_buffer), &count);
    } else if (S_ISDIR(st.st_mode)) {
        grep_directory(path, &regex, result_buffer, &offset, sizeof(result_buffer), &count);
    } else {
        regfree(&regex);
        json_free(root);
        return make_error("Path is not a file or directory");
    }

    regfree(&regex);
    json_free(root);

    if (count == 0) {
        /* Store empty grep info */
        tools_clear_grep_info();
        last_grep_info.pattern = strdup(pattern_copy);
        last_grep_info.content = strdup("No matches found");
        last_grep_info.match_count = 0;
        return make_result("No matches found");
    }

    if (count >= 100) {
        offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                           "\n... (results truncated at 100 matches)");
    }

    /* Store grep info for display */
    tools_clear_grep_info();
    last_grep_info.pattern = strdup(pattern_copy);
    last_grep_info.content = strdup(result_buffer);
    last_grep_info.match_count = count;

    return make_result(result_buffer);
}

/*
 * ============================================================================
 * find_files tool
 * ============================================================================
 */

static void find_in_directory(const char *path, const char *pattern,
                              char *buf, size_t *offset, size_t buf_size, int *count)
{
    DIR *dir;
    struct dirent *entry;
    char full_path[PATH_MAX];
    struct stat st;

    dir = opendir(path);
    if (dir == NULL) return;

    while ((entry = readdir(dir)) != NULL && *count < 100) {
        /* Skip hidden */
        if (entry->d_name[0] == '.') continue;

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                find_in_directory(full_path, pattern, buf, offset, buf_size, count);
            } else if (S_ISREG(st.st_mode)) {
                if (fnmatch(pattern, entry->d_name, 0) == 0) {
                    if (*offset < buf_size - 256) {
                        *offset += snprintf(buf + *offset, buf_size - *offset,
                                            "%s\n", full_path);
                        (*count)++;
                    }
                }
            }
        }
    }

    closedir(dir);
}

tool_result_t tool_find_files(const char *input_json)
{
    json_value_t *root;
    const char *path;
    const char *pattern;
    char pattern_copy[256];
    struct stat st;
    size_t offset = 0;
    int count = 0;

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL) {
        return make_error("Invalid JSON input");
    }

    path = get_json_string(root, "path");
    pattern = get_json_string(root, "pattern");

    if (path == NULL || pattern == NULL) {
        json_free(root);
        return make_error("Missing required parameters: path, pattern");
    }

    /* Save pattern before freeing JSON */
    snprintf(pattern_copy, sizeof(pattern_copy), "%s", pattern);

    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) {
        json_free(root);
        return make_error("Path does not exist or is not a directory");
    }

    find_in_directory(path, pattern_copy, result_buffer, &offset, sizeof(result_buffer), &count);

    json_free(root);

    if (count == 0) {
        /* Store empty find info */
        tools_clear_find_info();
        last_find_info.pattern = strdup(pattern_copy);
        last_find_info.content = strdup("No files found matching pattern");
        last_find_info.file_count = 0;
        return make_result("No files found matching pattern");
    }

    if (count >= 100) {
        offset += snprintf(result_buffer + offset, sizeof(result_buffer) - offset,
                           "\n... (results truncated at 100 matches)");
    }

    /* Store find info for display */
    tools_clear_find_info();
    last_find_info.pattern = strdup(pattern_copy);
    last_find_info.content = strdup(result_buffer);
    last_find_info.file_count = count;

    return make_result(result_buffer);
}

/*
 * ============================================================================
 * Tool Registry Functions
 * ============================================================================
 */

/* Tool definitions JSON schemas */
static const char *READ_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\","
    "\"description\":\"Absolute path to the file to read\"}},\"required\":[\"path\"]}";

static const char *WRITE_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\","
    "\"description\":\"Absolute path to the file to write\"},"
    "\"content\":{\"type\":\"string\",\"description\":\"Content to write\"}},"
    "\"required\":[\"path\",\"content\"]}";

static const char *EDIT_FILE_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\","
    "\"description\":\"Absolute path to the file to edit\"},"
    "\"old_string\":{\"type\":\"string\",\"description\":\"String to find\"},"
    "\"new_string\":{\"type\":\"string\",\"description\":\"Replacement string\"},"
    "\"replace_all\":{\"type\":\"boolean\",\"description\":\"Replace all occurrences\"}},"
    "\"required\":[\"path\",\"old_string\",\"new_string\"]}";

static const char *LIST_DIR_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\","
    "\"description\":\"Absolute path to directory to list\"}},\"required\":[\"path\"]}";

static const char *BASH_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"command\":{\"type\":\"string\","
    "\"description\":\"Shell command to execute\"},"
    "\"timeout\":{\"type\":\"integer\",\"description\":\"Timeout in seconds\"}},"
    "\"required\":[\"command\"]}";

static const char *GREP_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"pattern\":{\"type\":\"string\","
    "\"description\":\"Regex pattern to search\"},"
    "\"path\":{\"type\":\"string\",\"description\":\"File or directory to search\"},"
    "\"ignore_case\":{\"type\":\"boolean\",\"description\":\"Case insensitive search\"}},"
    "\"required\":[\"pattern\",\"path\"]}";

static const char *FIND_FILES_SCHEMA =
    "{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\","
    "\"description\":\"Directory to search in\"},"
    "\"pattern\":{\"type\":\"string\",\"description\":\"Glob pattern (e.g. *.py)\"}},"
    "\"required\":[\"path\",\"pattern\"]}";

int tools_init(tool_registry_t *registry)
{
    memset(registry, 0, sizeof(tool_registry_t));

    /* Register read_file */
    strcpy(registry->tools[0].name, "read_file");
    registry->tools[0].description = strdup(
        "Read the contents of a file. Returns content with line numbers. "
        "You MUST read a file before attempting to edit it.");
    registry->tools[0].input_schema_json = strdup(READ_FILE_SCHEMA);
    registry->tools[0].handler = tool_read_file;

    /* Register write_file */
    strcpy(registry->tools[1].name, "write_file");
    registry->tools[1].description = strdup(
        "Write content to a file. Creates file if it doesn't exist. "
        "PREFER editing existing files over writing new ones. "
        "If overwriting, you must read_file first to confirm the file exists.");
    registry->tools[1].input_schema_json = strdup(WRITE_FILE_SCHEMA);
    registry->tools[1].handler = tool_write_file;

    /* Register edit_file */
    strcpy(registry->tools[2].name, "edit_file");
    registry->tools[2].description = strdup(
        "Edit a file by replacing old_string with new_string. "
        "IMPORTANT: You MUST use read_file first - edits will fail otherwise. "
        "The old_string must EXACTLY match file contents including whitespace and indentation. "
        "Copy the exact text from read_file output (everything after the line number and tab).");
    registry->tools[2].input_schema_json = strdup(EDIT_FILE_SCHEMA);
    registry->tools[2].handler = tool_edit_file;

    /* Register list_directory */
    strcpy(registry->tools[3].name, "list_directory");
    registry->tools[3].description = strdup(
        "List contents of a directory. Requires absolute path.");
    registry->tools[3].input_schema_json = strdup(LIST_DIR_SCHEMA);
    registry->tools[3].handler = tool_list_directory;

    /* Register bash */
    strcpy(registry->tools[4].name, "bash");
    registry->tools[4].description = strdup(
        "Execute shell commands. Dangerous commands are blocked for safety.");
    registry->tools[4].input_schema_json = strdup(BASH_SCHEMA);
    registry->tools[4].handler = tool_bash;

    /* Register grep */
    strcpy(registry->tools[5].name, "grep");
    registry->tools[5].description = strdup(
        "Search file contents using regex. Searches recursively in directories.");
    registry->tools[5].input_schema_json = strdup(GREP_SCHEMA);
    registry->tools[5].handler = tool_grep;

    /* Register find_files */
    strcpy(registry->tools[6].name, "find_files");
    registry->tools[6].description = strdup(
        "Find files by name using glob patterns. Searches recursively.");
    registry->tools[6].input_schema_json = strdup(FIND_FILES_SCHEMA);
    registry->tools[6].handler = tool_find_files;

    registry->count = 7;

    return COSX_OK;
}

void tools_cleanup(tool_registry_t *registry)
{
    int i;
    for (i = 0; i < registry->count; i++) {
        if (registry->tools[i].description != NULL) {
            free(registry->tools[i].description);
        }
        if (registry->tools[i].input_schema_json != NULL) {
            free(registry->tools[i].input_schema_json);
        }
    }
    registry->count = 0;
}

tool_def_t *tools_get(tool_registry_t *registry, const char *name)
{
    int i;
    for (i = 0; i < registry->count; i++) {
        if (strcmp(registry->tools[i].name, name) == 0) {
            return &registry->tools[i];
        }
    }
    return NULL;
}

tool_result_t tools_execute(tool_registry_t *registry,
                            const char *name,
                            const char *input_json)
{
    tool_def_t *tool = tools_get(registry, name);
    if (tool == NULL) {
        return make_error("Tool not found");
    }
    return tool->handler(input_json);
}

void tools_free_result(tool_result_t *result)
{
    if (result != NULL && result->value != NULL) {
        free(result->value);
        result->value = NULL;
    }
}

char *tools_get_definitions_json(tool_registry_t *registry)
{
    char *buf;
    size_t offset = 0;
    size_t buf_size = 32768;
    int i;

    buf = (char *)malloc(buf_size);
    if (buf == NULL) return NULL;

    offset += snprintf(buf + offset, buf_size - offset, "[");

    for (i = 0; i < registry->count; i++) {
        if (i > 0) {
            offset += snprintf(buf + offset, buf_size - offset, ",");
        }
        offset += snprintf(buf + offset, buf_size - offset,
            "{\"name\":\"%s\",\"description\":\"%s\",\"input_schema\":%s}",
            registry->tools[i].name,
            registry->tools[i].description,
            registry->tools[i].input_schema_json);
    }

    offset += snprintf(buf + offset, buf_size - offset, "]");

    return buf;
}

void tools_format_params(const char *input_json, char *buf, size_t buf_size)
{
    json_value_t *root;
    size_t offset = 0;
    size_t i;

    root = json_parse(input_json, strlen(input_json));
    if (root == NULL || root->type != JSON_OBJECT) {
        strncpy(buf, "", buf_size);
        if (root) json_free(root);
        return;
    }

    for (i = 0; i < root->v.object.count && offset < buf_size - 64; i++) {
        const char *key = root->v.object.keys[i];
        json_value_t *val = &root->v.object.values[i];
        const char *str_val;

        if (i > 0) {
            offset += snprintf(buf + offset, buf_size - offset, ", ");
        }

        if (val->type == JSON_STRING) {
            str_val = val->v.string.str;
            if (strlen(str_val) > 30) {
                offset += snprintf(buf + offset, buf_size - offset,
                                   "%s=\"%.27s...\"", key, str_val);
            } else {
                offset += snprintf(buf + offset, buf_size - offset,
                                   "%s=\"%s\"", key, str_val);
            }
        } else if (val->type == JSON_NUMBER) {
            offset += snprintf(buf + offset, buf_size - offset,
                               "%s=%g", key, val->v.num_val);
        } else if (val->type == JSON_BOOL) {
            offset += snprintf(buf + offset, buf_size - offset,
                               "%s=%s", key, val->v.bool_val ? "true" : "false");
        }
    }

    json_free(root);
}

void tools_format_result_summary(const char *name, tool_result_t *result,
                                 char *buf, size_t buf_size)
{
    int lines;
    const char *p;
    (void)name;  /* Reserved for future tool-specific formatting */

    if (result->is_error) {
        snprintf(buf, buf_size, "Error: %.50s", result->value);
        return;
    }

    /* Count lines in result */
    lines = 1;
    for (p = result->value; *p != '\0'; p++) {
        if (*p == '\n') lines++;
    }

    if (lines > 1) {
        snprintf(buf, buf_size, "%d lines of output", lines);
    } else if (strlen(result->value) > 50) {
        snprintf(buf, buf_size, "%.47s...", result->value);
    } else {
        snprintf(buf, buf_size, "%s", result->value);
    }
}

char *tools_get_detailed_summary(const char *name, tool_result_t *result)
{
    char *summary;
    int lines;
    const char *p;

    if (result->is_error) {
        summary = (char *)malloc(256);
        if (summary) {
            snprintf(summary, 256, "Error: %s", result->value);
        }
        return summary;
    }

    /* Count lines in result */
    lines = 0;
    for (p = result->value; *p != '\0'; p++) {
        if (*p == '\n') lines++;
    }

    summary = (char *)malloc(256);
    if (summary == NULL) return NULL;

    /* Tool-specific summaries */
    if (strcmp(name, "read_file") == 0) {
        snprintf(summary, 256, "Read %d lines", lines);
    } else if (strcmp(name, "write_file") == 0) {
        /* Extract filename and line count from result */
        const char *wrote_msg = strstr(result->value, "Successfully wrote");
        if (wrote_msg) {
            snprintf(summary, 256, "%s", result->value);
        } else {
            snprintf(summary, 256, "Wrote %d lines", lines);
        }
    } else if (strcmp(name, "edit_file") == 0) {
        /* Extract edit details from result */
        const char *edited_msg = strstr(result->value, "Successfully edited");
        if (edited_msg) {
            snprintf(summary, 256, "%s", result->value);
        } else {
            snprintf(summary, 256, "File edited");
        }
    } else if (strcmp(name, "bash") == 0) {
        if (lines == 0 || strlen(result->value) == 0) {
            snprintf(summary, 256, "Command completed (no output)");
        } else if (lines == 1) {
            snprintf(summary, 256, "%.200s", result->value);
        } else {
            snprintf(summary, 256, "Command output: %d lines", lines);
        }
    } else {
        /* Generic summary */
        if (lines > 1) {
            snprintf(summary, 256, "%d lines of output", lines);
        } else {
            snprintf(summary, 256, "%.200s", result->value);
        }
    }

    return summary;
}
