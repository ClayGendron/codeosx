/*
 * CodeOSX - Claude CLI for Mac OS X
 * conversation.c - Conversation persistence
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "conversation.h"
#include "config.h"
#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>

/* Static state */
static char codeosx_dir[512] = {0};
static char conversation_id[64] = {0};
static char conversation_file[576] = {0};
static int initialized = 0;

/* Generate a unique conversation ID based on timestamp */
static void generate_conversation_id(void)
{
    time_t now;
    struct tm *tm_info;

    time(&now);
    tm_info = localtime(&now);

    snprintf(conversation_id, sizeof(conversation_id),
             "conv_%04d%02d%02d_%02d%02d%02d",
             tm_info->tm_year + 1900,
             tm_info->tm_mon + 1,
             tm_info->tm_mday,
             tm_info->tm_hour,
             tm_info->tm_min,
             tm_info->tm_sec);
}

/* Create directory if it doesn't exist */
static int ensure_directory(const char *path)
{
    struct stat st;

    if (stat(path, &st) == 0) {
        if (S_ISDIR(st.st_mode)) {
            return COSX_OK;
        }
        return COSX_ERR_IO;  /* Exists but not a directory */
    }

    if (mkdir(path, 0755) != 0) {
        return COSX_ERR_IO;
    }

    return COSX_OK;
}

/* Recursively remove directory */
static int remove_directory(const char *path)
{
    DIR *dir;
    struct dirent *entry;
    char full_path[1024];
    struct stat st;

    dir = opendir(path);
    if (dir == NULL) {
        return COSX_ERR_IO;
    }

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        snprintf(full_path, sizeof(full_path), "%s/%s", path, entry->d_name);

        if (stat(full_path, &st) == 0) {
            if (S_ISDIR(st.st_mode)) {
                remove_directory(full_path);
            } else {
                unlink(full_path);
            }
        }
    }

    closedir(dir);
    rmdir(path);

    return COSX_OK;
}

/* Escape a string for JSON output */
static void write_json_string(FILE *f, const char *str)
{
    const char *p;

    fputc('"', f);

    if (str != NULL) {
        for (p = str; *p != '\0'; p++) {
            switch (*p) {
                case '"':  fputs("\\\"", f); break;
                case '\\': fputs("\\\\", f); break;
                case '\b': fputs("\\b", f); break;
                case '\f': fputs("\\f", f); break;
                case '\n': fputs("\\n", f); break;
                case '\r': fputs("\\r", f); break;
                case '\t': fputs("\\t", f); break;
                default:
                    if ((unsigned char)*p < 32) {
                        fprintf(f, "\\u%04x", (unsigned char)*p);
                    } else {
                        fputc(*p, f);
                    }
                    break;
            }
        }
    }

    fputc('"', f);
}

int conversation_init(void)
{
    char cwd[512];

    if (initialized) {
        return COSX_OK;
    }

    /* Get current working directory */
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        return COSX_ERR_IO;
    }

    /* Build path to .codeosx directory */
    snprintf(codeosx_dir, sizeof(codeosx_dir), "%s/%s", cwd, CODEOSX_DIR);

    /* Create directory if needed */
    if (ensure_directory(codeosx_dir) != COSX_OK) {
        return COSX_ERR_IO;
    }

    /* Generate unique conversation ID */
    generate_conversation_id();

    /* Build conversation file path */
    snprintf(conversation_file, sizeof(conversation_file),
             "%s/%s.json", codeosx_dir, conversation_id);

    initialized = 1;
    return COSX_OK;
}

int conversation_save(agent_t *agent)
{
    FILE *f;
    int i, j;
    time_t now;

    if (!initialized) {
        if (conversation_init() != COSX_OK) {
            return COSX_ERR_IO;
        }
    }

    f = fopen(conversation_file, "w");
    if (f == NULL) {
        return COSX_ERR_IO;
    }

    time(&now);

    /* Write JSON object */
    fprintf(f, "{\n");

    /* Metadata */
    fprintf(f, "  \"id\": \"%s\",\n", conversation_id);
    fprintf(f, "  \"version\": \"%s\",\n", CODEOSX_VERSION);
    fprintf(f, "  \"model\": \"%s\",\n", agent->config->model);
    fprintf(f, "  \"timestamp\": %ld,\n", (long)now);
    fprintf(f, "  \"message_count\": %d,\n", agent->history_count);

    /* Usage statistics */
    fprintf(f, "  \"usage\": {\n");
    fprintf(f, "    \"input_tokens\": %d,\n", agent->usage.input_tokens);
    fprintf(f, "    \"output_tokens\": %d,\n", agent->usage.output_tokens);
    fprintf(f, "    \"cache_creation_input_tokens\": %d,\n", agent->usage.cache_creation_input_tokens);
    fprintf(f, "    \"cache_read_input_tokens\": %d,\n", agent->usage.cache_read_input_tokens);
    fprintf(f, "    \"cost_usd\": %.6f\n", agent->usage.cost_usd);
    fprintf(f, "  },\n");

    /* Messages array */
    fprintf(f, "  \"messages\": [\n");

    for (i = 0; i < agent->history_count; i++) {
        message_t *msg = &agent->history[i];

        fprintf(f, "    {\n");
        fprintf(f, "      \"role\": \"%s\",\n", msg->role);
        fprintf(f, "      \"content\": [\n");

        for (j = 0; j < msg->content_count; j++) {
            content_block_t_agent *block = &msg->content[j];

            fprintf(f, "        {\n");

            if (block->type == MSG_TYPE_TEXT) {
                fprintf(f, "          \"type\": \"text\",\n");
                fprintf(f, "          \"text\": ");
                write_json_string(f, block->text);
                fprintf(f, "\n");
            } else if (block->type == MSG_TYPE_TOOL_USE) {
                fprintf(f, "          \"type\": \"tool_use\",\n");
                fprintf(f, "          \"id\": ");
                write_json_string(f, block->tool_use_id);
                fprintf(f, ",\n");
                fprintf(f, "          \"name\": ");
                write_json_string(f, block->tool_name);
                fprintf(f, ",\n");
                fprintf(f, "          \"input\": %s\n",
                        block->tool_input ? block->tool_input : "{}");
            } else if (block->type == MSG_TYPE_TOOL_RESULT) {
                fprintf(f, "          \"type\": \"tool_result\",\n");
                fprintf(f, "          \"tool_use_id\": ");
                write_json_string(f, block->tool_use_id);
                fprintf(f, ",\n");
                fprintf(f, "          \"content\": ");
                write_json_string(f, block->tool_result);
                fprintf(f, ",\n");
                fprintf(f, "          \"is_error\": %s\n",
                        block->is_error ? "true" : "false");
            }

            fprintf(f, "        }%s\n", (j < msg->content_count - 1) ? "," : "");
        }

        fprintf(f, "      ]\n");
        fprintf(f, "    }%s\n", (i < agent->history_count - 1) ? "," : "");
    }

    fprintf(f, "  ]\n");
    fprintf(f, "}\n");

    fclose(f);
    return COSX_OK;
}

const char *conversation_get_id(void)
{
    if (!initialized) {
        return NULL;
    }
    return conversation_id;
}

const char *conversation_get_dir(void)
{
    if (!initialized) {
        return NULL;
    }
    return codeosx_dir;
}

int conversation_clean(void)
{
    char cwd[512];
    char dir_path[576];
    struct stat st;

    /* Get current working directory */
    if (getcwd(cwd, sizeof(cwd)) == NULL) {
        return COSX_ERR_IO;
    }

    /* Build path to .codeosx directory */
    snprintf(dir_path, sizeof(dir_path), "%s/%s", cwd, CODEOSX_DIR);

    /* Check if directory exists */
    if (stat(dir_path, &st) != 0) {
        /* Directory doesn't exist, nothing to clean */
        return COSX_OK;
    }

    if (!S_ISDIR(st.st_mode)) {
        return COSX_ERR_IO;
    }

    /* Remove directory recursively */
    return remove_directory(dir_path);
}

void conversation_cleanup(void)
{
    initialized = 0;
    codeosx_dir[0] = '\0';
    conversation_id[0] = '\0';
    conversation_file[0] = '\0';
}
