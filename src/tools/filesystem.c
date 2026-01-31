/*
 * filesystem.c - File system tools for CodeOSX
 *
 * Provides read, write, edit, and list file operations
 * OpenCode-compatible implementation
 *
 * Compatible with: Mac OS X 10.0+ (GNU C89)
 */

#include "filesystem.h"
#include "../cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <fnmatch.h>
#include <time.h>

/* Constants matching OpenCode */
#define DEFAULT_READ_LIMIT 2000     /* Max lines to read by default */
#define MAX_LINE_LENGTH 2000        /* Max characters per line */
#define MAX_BYTES (50 * 1024)       /* 50 KB max read */
#define MAX_FILE_SIZE (1024 * 1024) /* 1MB max for write */
#define LIST_LIMIT 100              /* Max directory entries */
#define GLOB_LIMIT 100              /* Max glob results */

/* File info structure for glob sorting */
typedef struct {
    char path[1024];
    time_t mtime;
} glob_file_info_t;

/* Binary file extensions */
static const char *BINARY_EXTENSIONS[] = {
    ".zip", ".tar", ".gz", ".exe", ".dll", ".so", ".class", ".jar",
    ".war", ".7z", ".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx",
    ".odt", ".ods", ".odp", ".bin", ".dat", ".obj", ".o", ".a",
    ".lib", ".wasm", ".pyc", ".pyo", ".dmg", ".pkg", ".app",
    NULL
};

/* Image extensions */
static const char *IMAGE_EXTENSIONS[] = {
    ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ico", ".tiff", ".webp",
    NULL
};

/*
 * Create error response JSON
 */
static char* create_error(const char *message) {
    cJSON *root;
    char *json_str;

    root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "success", 0);
    cJSON_AddStringToObject(root, "error", message);

    json_str = cJSON_Print(root);
    cJSON_Delete(root);

    return json_str;
}

/*
 * Check if file extension matches list
 */
static int has_extension(const char *filename, const char **extensions) {
    const char *dot;
    int i;

    dot = strrchr(filename, '.');
    if (!dot) return 0;

    for (i = 0; extensions[i] != NULL; i++) {
        if (strcasecmp(dot, extensions[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/*
 * Check if file is binary by scanning content
 * Returns 1 if binary, 0 if text
 */
static int is_binary_content(const unsigned char *data, size_t len) {
    size_t i;
    int non_printable = 0;
    size_t check_len;

    check_len = len < 4096 ? len : 4096;

    for (i = 0; i < check_len; i++) {
        /* Null byte indicates binary */
        if (data[i] == 0) {
            return 1;
        }
        /* Count non-printable characters (excluding common whitespace) */
        if ((data[i] < 32 && data[i] != 9 && data[i] != 10 &&
             data[i] != 13) || data[i] == 127) {
            non_printable++;
        }
    }

    /* If more than 30% non-printable, consider binary */
    if (check_len > 0 && (non_printable * 100 / check_len) > 30) {
        return 1;
    }

    return 0;
}

/*
 * Find similar filenames in directory for suggestions
 */
static void find_similar_files(const char *path, char *suggestion, size_t suggestion_size) {
    char dir_path[1024];
    char filename[256];
    const char *slash;
    DIR *dir;
    struct dirent *entry;
    int best_match = -1;
    char best_name[256];

    suggestion[0] = '\0';
    best_name[0] = '\0';

    /* Extract directory and filename */
    slash = strrchr(path, '/');
    if (!slash) {
        strncpy(filename, path, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';
        strcpy(dir_path, ".");
    } else {
        size_t dir_len = slash - path;
        if (dir_len >= sizeof(dir_path)) dir_len = sizeof(dir_path) - 1;
        strncpy(dir_path, path, dir_len);
        dir_path[dir_len] = '\0';
        strncpy(filename, slash + 1, sizeof(filename) - 1);
        filename[sizeof(filename) - 1] = '\0';
    }

    dir = opendir(dir_path);
    if (!dir) return;

    /* Simple matching: find files with similar prefix */
    while ((entry = readdir(dir)) != NULL) {
        int match_len = 0;
        int i;

        if (entry->d_name[0] == '.') continue;

        /* Count matching prefix characters */
        for (i = 0; filename[i] && entry->d_name[i]; i++) {
            if (filename[i] == entry->d_name[i]) {
                match_len++;
            } else {
                break;
            }
        }

        /* Keep best match (at least 2 characters) */
        if (match_len > best_match && match_len >= 2) {
            best_match = match_len;
            strncpy(best_name, entry->d_name, sizeof(best_name) - 1);
            best_name[sizeof(best_name) - 1] = '\0';
        }
    }
    closedir(dir);

    if (best_match >= 2) {
        snprintf(suggestion, suggestion_size, "Did you mean: %s/%s?", dir_path, best_name);
    }
}

/*
 * Read file tool handler - OpenCode compatible
 * Supports: filePath, offset (line), limit (lines)
 * Output format: line numbers with "00001| " prefix
 */
char* tool_read_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    cJSON *offset_item;
    cJSON *limit_item;
    const char *path;
    int offset;
    int limit;
    FILE *fp;
    char *formatted;
    char line_buf[MAX_LINE_LENGTH + 64];
    size_t formatted_size;
    size_t formatted_len;
    long file_size;
    int line_num;
    int lines_read;
    int total_lines;
    int truncated_bytes;
    int truncated_lines;
    struct stat st;
    cJSON *output;
    char *output_str;
    char suggestion[512];

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    /* Support both 'path' and 'filePath' parameter names */
    path_item = cJSON_GetObjectItemCaseSensitive(input, "filePath");
    if (!path_item) {
        path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    }
    if (!cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'filePath' parameter");
    }
    path = path_item->valuestring;

    /* Get optional offset and limit */
    offset_item = cJSON_GetObjectItemCaseSensitive(input, "offset");
    offset = (offset_item && cJSON_IsNumber(offset_item)) ? offset_item->valueint : 0;

    limit_item = cJSON_GetObjectItemCaseSensitive(input, "limit");
    limit = (limit_item && cJSON_IsNumber(limit_item)) ? limit_item->valueint : DEFAULT_READ_LIMIT;

    /* Check if file exists */
    if (stat(path, &st) != 0) {
        char error_msg[1024];
        find_similar_files(path, suggestion, sizeof(suggestion));
        if (suggestion[0]) {
            snprintf(error_msg, sizeof(error_msg), "Cannot open file: %s. %s", path, suggestion);
        } else {
            snprintf(error_msg, sizeof(error_msg), "Cannot open file: %s", path);
        }
        cJSON_Delete(input);
        return create_error(error_msg);
    }

    /* Check for binary files by extension */
    if (has_extension(path, BINARY_EXTENSIONS)) {
        cJSON_Delete(input);
        return create_error("Cannot read binary file. Use appropriate tools for binary content.");
    }

    /* Check for image files */
    if (has_extension(path, IMAGE_EXTENSIONS)) {
        /* For now, reject images (future: base64 encoding) */
        cJSON_Delete(input);
        return create_error("Cannot read image file as text. Image viewing not yet implemented.");
    }

    /* Open file */
    fp = fopen(path, "r");
    if (!fp) {
        char error_msg[1024];
        find_similar_files(path, suggestion, sizeof(suggestion));
        if (suggestion[0]) {
            snprintf(error_msg, sizeof(error_msg), "Cannot open file: %s. %s", path, suggestion);
        } else {
            snprintf(error_msg, sizeof(error_msg), "Cannot open file: %s", path);
        }
        cJSON_Delete(input);
        return create_error(error_msg);
    }

    /* Get file size */
    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    /* Read beginning to check for binary content */
    if (file_size > 0) {
        unsigned char check_buf[4096];
        size_t check_len;

        check_len = fread(check_buf, 1, sizeof(check_buf), fp);
        if (is_binary_content(check_buf, check_len)) {
            fclose(fp);
            cJSON_Delete(input);
            return create_error("File appears to be binary. Cannot read as text.");
        }
        fseek(fp, 0, SEEK_SET);
    }

    /* Allocate formatted output buffer */
    formatted_size = MAX_BYTES + (limit * 16) + 512;  /* Extra space for line numbers and markers */
    formatted = (char*)malloc(formatted_size);
    if (!formatted) {
        fclose(fp);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    /* Build formatted output with line numbers */
    strcpy(formatted, "<file>\n");
    formatted_len = strlen(formatted);

    line_num = 0;
    lines_read = 0;
    total_lines = 0;
    truncated_bytes = 0;
    truncated_lines = 0;

    while (fgets(line_buf, MAX_LINE_LENGTH, fp) != NULL) {
        size_t line_len;
        char numbered_line[MAX_LINE_LENGTH + 16];

        line_num++;
        total_lines++;

        /* Skip lines before offset */
        if (line_num <= offset) {
            continue;
        }

        /* Check limit */
        if (lines_read >= limit) {
            truncated_lines = 1;
            break;
        }

        /* Check byte limit */
        if (formatted_len >= MAX_BYTES) {
            truncated_bytes = 1;
            break;
        }

        /* Truncate long lines */
        line_len = strlen(line_buf);
        if (line_len > MAX_LINE_LENGTH - 1) {
            line_buf[MAX_LINE_LENGTH - 4] = '.';
            line_buf[MAX_LINE_LENGTH - 3] = '.';
            line_buf[MAX_LINE_LENGTH - 2] = '.';
            line_buf[MAX_LINE_LENGTH - 1] = '\n';
            line_buf[MAX_LINE_LENGTH] = '\0';
            line_len = MAX_LINE_LENGTH;
        }

        /* Remove trailing newline for formatting */
        if (line_len > 0 && line_buf[line_len - 1] == '\n') {
            line_buf[line_len - 1] = '\0';
            line_len--;
        }

        /* Format with line number: "00001| content" */
        snprintf(numbered_line, sizeof(numbered_line), "%05d| %s\n", line_num, line_buf);

        /* Append to formatted output */
        if (formatted_len + strlen(numbered_line) < formatted_size - 256) {
            strcpy(formatted + formatted_len, numbered_line);
            formatted_len += strlen(numbered_line);
            lines_read++;
        } else {
            truncated_bytes = 1;
            break;
        }
    }

    /* Count remaining lines if truncated */
    if (truncated_lines || truncated_bytes) {
        while (fgets(line_buf, sizeof(line_buf), fp) != NULL) {
            total_lines++;
        }
    }

    fclose(fp);

    /* Add footer */
    if (truncated_bytes) {
        snprintf(line_buf, sizeof(line_buf),
                 "\n(Truncated at %d bytes - total %d lines)\n</file>",
                 MAX_BYTES, total_lines);
    } else if (truncated_lines) {
        snprintf(line_buf, sizeof(line_buf),
                 "\n(Read %d of %d lines, use offset to read more)\n</file>",
                 lines_read, total_lines);
    } else {
        snprintf(line_buf, sizeof(line_buf),
                 "\n(End of file - total %d lines)\n</file>",
                 total_lines);
    }
    strcat(formatted, line_buf);

    /* Create output JSON */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "content", formatted);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "lines_read", lines_read);
    cJSON_AddNumberToObject(output, "total_lines", total_lines);

    free(formatted);
    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Write file tool handler
 */
char* tool_write_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    cJSON *content_item;
    const char *path;
    const char *content;
    FILE *fp;
    size_t content_len;
    size_t written;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    /* Support both parameter names */
    path_item = cJSON_GetObjectItemCaseSensitive(input, "filePath");
    if (!path_item) {
        path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    }
    content_item = cJSON_GetObjectItemCaseSensitive(input, "content");

    if (!cJSON_IsString(path_item) || !cJSON_IsString(content_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    path = path_item->valuestring;
    content = content_item->valuestring;
    content_len = strlen(content);

    if (content_len > MAX_FILE_SIZE) {
        cJSON_Delete(input);
        return create_error("Content too large (> 1MB)");
    }

    /* Open file for writing */
    fp = fopen(path, "w");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open file for writing");
    }

    /* Write content */
    written = fwrite(content, 1, content_len, fp);
    fclose(fp);

    if (written != content_len) {
        cJSON_Delete(input);
        return create_error("Write failed");
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "size", (double)written);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Edit file tool handler - OpenCode compatible
 * Validates single/multiple matches, supports replaceAll
 */
char* tool_edit_file(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    cJSON *old_item;
    cJSON *new_item;
    cJSON *replace_all_item;
    const char *path;
    const char *old_string;
    const char *new_string;
    int replace_all;
    FILE *fp;
    char *content;
    char *new_content;
    char *ptr;
    char *out_ptr;
    long file_size;
    size_t old_len;
    size_t new_len;
    int occurrences;
    int replacements;
    cJSON *output;
    char *output_str;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    /* Support both parameter names */
    path_item = cJSON_GetObjectItemCaseSensitive(input, "filePath");
    if (!path_item) {
        path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    }

    /* Support both parameter names for strings */
    old_item = cJSON_GetObjectItemCaseSensitive(input, "oldString");
    if (!old_item) {
        old_item = cJSON_GetObjectItemCaseSensitive(input, "old_string");
    }
    new_item = cJSON_GetObjectItemCaseSensitive(input, "newString");
    if (!new_item) {
        new_item = cJSON_GetObjectItemCaseSensitive(input, "new_string");
    }

    /* Get replaceAll flag */
    replace_all_item = cJSON_GetObjectItemCaseSensitive(input, "replaceAll");
    if (!replace_all_item) {
        replace_all_item = cJSON_GetObjectItemCaseSensitive(input, "replace_all");
    }
    replace_all = cJSON_IsTrue(replace_all_item);

    if (!cJSON_IsString(path_item) || !cJSON_IsString(old_item) ||
        !cJSON_IsString(new_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid parameters");
    }

    path = path_item->valuestring;
    old_string = old_item->valuestring;
    new_string = new_item->valuestring;
    old_len = strlen(old_string);
    new_len = strlen(new_string);

    /* Validate old_string != new_string */
    if (strcmp(old_string, new_string) == 0) {
        cJSON_Delete(input);
        return create_error("oldString and newString must be different");
    }

    /* Special case: empty oldString creates new file */
    if (old_len == 0) {
        fp = fopen(path, "w");
        if (!fp) {
            cJSON_Delete(input);
            return create_error("Cannot create file");
        }
        fwrite(new_string, 1, new_len, fp);
        fclose(fp);

        output = cJSON_CreateObject();
        cJSON_AddBoolToObject(output, "success", 1);
        cJSON_AddStringToObject(output, "path", path);
        cJSON_AddNumberToObject(output, "replacements", 1);
        cJSON_Delete(input);
        output_str = cJSON_Print(output);
        cJSON_Delete(output);
        return output_str;
    }

    /* Read file */
    fp = fopen(path, "r");
    if (!fp) {
        cJSON_Delete(input);
        return create_error("Cannot open file");
    }

    fseek(fp, 0, SEEK_END);
    file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    content = (char*)malloc(file_size + 1);
    if (!content) {
        fclose(fp);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    fread(content, 1, file_size, fp);
    content[file_size] = '\0';
    fclose(fp);

    /* Count occurrences */
    occurrences = 0;
    ptr = content;
    while ((ptr = strstr(ptr, old_string)) != NULL) {
        occurrences++;
        ptr += old_len;
    }

    /* Validate occurrences */
    if (occurrences == 0) {
        free(content);
        cJSON_Delete(input);
        return create_error("oldString not found in content");
    }

    if (occurrences > 1 && !replace_all) {
        char error_msg[256];
        free(content);
        cJSON_Delete(input);
        snprintf(error_msg, sizeof(error_msg),
                 "oldString found %d times and requires more code context to uniquely identify the intended match. Provide more surrounding lines or use replaceAll.",
                 occurrences);
        return create_error(error_msg);
    }

    /* Determine how many replacements to make */
    replacements = replace_all ? occurrences : 1;

    /* Allocate new buffer */
    new_content = (char*)malloc(file_size + replacements * (new_len - old_len) + 1);
    if (!new_content) {
        free(content);
        cJSON_Delete(input);
        return create_error("Out of memory");
    }

    /* Perform replacement(s) */
    ptr = content;
    out_ptr = new_content;
    replacements = 0;

    while (*ptr) {
        if (strncmp(ptr, old_string, old_len) == 0) {
            if (replace_all || replacements == 0) {
                strcpy(out_ptr, new_string);
                out_ptr += new_len;
                ptr += old_len;
                replacements++;
            } else {
                *out_ptr++ = *ptr++;
            }
        } else {
            *out_ptr++ = *ptr++;
        }
    }
    *out_ptr = '\0';

    /* Write back */
    fp = fopen(path, "w");
    if (!fp) {
        free(content);
        free(new_content);
        cJSON_Delete(input);
        return create_error("Cannot write file");
    }

    fwrite(new_content, 1, strlen(new_content), fp);
    fclose(fp);

    free(content);
    free(new_content);

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    cJSON_AddStringToObject(output, "path", path);
    cJSON_AddNumberToObject(output, "replacements", replacements);

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * List directory tool handler
 */
char* tool_list_directory(const char *input_json, void *context) {
    cJSON *input;
    cJSON *path_item;
    const char *path;
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char full_path[1024];
    cJSON *output;
    cJSON *entries;
    cJSON *entry_obj;
    char *output_str;
    int count;

    (void)context;  /* Unused */

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    if (!cJSON_IsString(path_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'path' parameter");
    }
    path = path_item->valuestring;

    /* Open directory */
    dir = opendir(path);
    if (!dir) {
        cJSON_Delete(input);
        return create_error("Cannot open directory");
    }

    /* Create output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);
    entries = cJSON_CreateArray();
    count = 0;

    /* Read entries */
    while ((entry = readdir(dir)) != NULL && count < LIST_LIMIT) {
        /* Skip . and .. */
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        /* Get file info */
        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);
        if (stat(full_path, &st) != 0) {
            continue;
        }

        /* Add entry */
        entry_obj = cJSON_CreateObject();
        cJSON_AddStringToObject(entry_obj, "name", entry->d_name);
        cJSON_AddStringToObject(entry_obj, "type", S_ISDIR(st.st_mode) ? "directory" : "file");
        cJSON_AddNumberToObject(entry_obj, "size", (double)st.st_size);

        cJSON_AddItemToArray(entries, entry_obj);
        count++;
    }

    closedir(dir);
    cJSON_AddItemToObject(output, "entries", entries);
    cJSON_AddNumberToObject(output, "count", count);

    if (count >= LIST_LIMIT) {
        cJSON_AddBoolToObject(output, "truncated", 1);
    }

    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}

/*
 * Glob tool - find files matching pattern
 * Returns files sorted by modification time (newest first)
 */
char* tool_glob(const char *input_json, void *context) {
    cJSON *input;
    cJSON *pattern_item;
    cJSON *path_item;
    const char *pattern;
    const char *base_path;
    cJSON *output;
    cJSON *files_array;
    char *output_str;
    glob_file_info_t *files;
    int file_count;
    int file_capacity;
    int i, j;

    (void)context;

    /* Parse input */
    input = cJSON_Parse(input_json);
    if (!input) {
        return create_error("Invalid JSON input");
    }

    pattern_item = cJSON_GetObjectItemCaseSensitive(input, "pattern");
    if (!cJSON_IsString(pattern_item)) {
        cJSON_Delete(input);
        return create_error("Missing or invalid 'pattern' parameter");
    }
    pattern = pattern_item->valuestring;

    /* Get optional path */
    path_item = cJSON_GetObjectItemCaseSensitive(input, "path");
    if (path_item && cJSON_IsString(path_item)) {
        base_path = path_item->valuestring;
    } else {
        base_path = ".";
    }

    /* Initialize file list */
    file_capacity = 256;
    files = (glob_file_info_t*)malloc(file_capacity * sizeof(glob_file_info_t));
    if (!files) {
        cJSON_Delete(input);
        return create_error("Out of memory");
    }
    file_count = 0;

    /* Use find command to search for files matching pattern */
    /* This handles ** patterns better than manual recursion */
    {
        FILE *pipe;
        char cmd[2048];
        char line[1024];
        struct stat st;

        /* Build find command - handle ** patterns */
        if (strstr(pattern, "**") != NULL) {
            /* Pattern with **: search recursively, match basename */
            char *basename_pattern;
            char *last_slash;

            /* Extract the basename pattern (after last /) */
            last_slash = strrchr(pattern, '/');
            if (last_slash) {
                basename_pattern = last_slash + 1;
            } else {
                basename_pattern = (char*)pattern;
            }

            snprintf(cmd, sizeof(cmd),
                     "find \"%s\" -type f -name \"%s\" 2>/dev/null",
                     base_path, basename_pattern);
        } else {
            /* Simple pattern: match in current directory */
            snprintf(cmd, sizeof(cmd),
                     "find \"%s\" -type f -name \"%s\" 2>/dev/null",
                     base_path, pattern);
        }

        pipe = popen(cmd, "r");
        if (pipe) {
            while (fgets(line, sizeof(line), pipe) != NULL && file_count < GLOB_LIMIT) {
                size_t len = strlen(line);

                /* Remove trailing newline */
                if (len > 0 && line[len - 1] == '\n') {
                    line[len - 1] = '\0';
                    len--;
                }

                if (len == 0) continue;

                /* Get file modification time */
                if (stat(line, &st) == 0) {
                    /* Expand capacity if needed */
                    if (file_count >= file_capacity) {
                        glob_file_info_t *new_files;
                        file_capacity *= 2;
                        new_files = (glob_file_info_t*)realloc(files, file_capacity * sizeof(glob_file_info_t));
                        if (!new_files) {
                            break;
                        }
                        files = new_files;
                    }

                    strncpy(files[file_count].path, line, sizeof(files[file_count].path) - 1);
                    files[file_count].path[sizeof(files[file_count].path) - 1] = '\0';
                    files[file_count].mtime = st.st_mtime;
                    file_count++;
                }
            }
            pclose(pipe);
        }
    }

    /* Sort by modification time (newest first) - simple bubble sort */
    for (i = 0; i < file_count - 1; i++) {
        for (j = 0; j < file_count - i - 1; j++) {
            if (files[j].mtime < files[j + 1].mtime) {
                glob_file_info_t temp = files[j];
                files[j] = files[j + 1];
                files[j + 1] = temp;
            }
        }
    }

    /* Build output */
    output = cJSON_CreateObject();
    cJSON_AddBoolToObject(output, "success", 1);

    files_array = cJSON_CreateArray();
    for (i = 0; i < file_count && i < GLOB_LIMIT; i++) {
        cJSON_AddItemToArray(files_array, cJSON_CreateString(files[i].path));
    }
    cJSON_AddItemToObject(output, "files", files_array);
    cJSON_AddNumberToObject(output, "count", file_count > GLOB_LIMIT ? GLOB_LIMIT : file_count);

    if (file_count > GLOB_LIMIT) {
        cJSON_AddBoolToObject(output, "truncated", 1);
    }

    free(files);
    cJSON_Delete(input);

    output_str = cJSON_Print(output);
    cJSON_Delete(output);

    return output_str;
}
