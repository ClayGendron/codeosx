/*
 * schemas.h - Tool JSON schema definitions for Claude API
 *
 * These schemas define the input parameters for each tool in JSON Schema format.
 * They are sent to the Claude API so the model knows what tools are available
 * and what parameters each tool expects.
 *
 * OpenCode-compatible parameter names used where applicable.
 */

#ifndef TOOLS_SCHEMAS_H
#define TOOLS_SCHEMAS_H

/*
 * read_file tool schema - OpenCode compatible
 * Parameters:
 *   - filePath (required): Absolute path to the file to read
 *   - offset (optional): Line number to start reading from (0-based)
 *   - limit (optional): Number of lines to read (default 2000)
 */
static const char *READ_FILE_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"filePath\":{\"type\":\"string\",\"description\":\"Absolute path to the file to read\"},"
        "\"offset\":{\"type\":\"number\",\"description\":\"Line number to start reading from (0-based)\"},"
        "\"limit\":{\"type\":\"number\",\"description\":\"Number of lines to read (default 2000)\"}"
    "},"
    "\"required\":[\"filePath\"]"
    "}";

/*
 * write_file tool schema
 * Parameters:
 *   - filePath (required): Absolute path to the file to write
 *   - content (required): Content to write to the file
 */
static const char *WRITE_FILE_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"filePath\":{\"type\":\"string\",\"description\":\"Absolute path to the file to write\"},"
        "\"content\":{\"type\":\"string\",\"description\":\"Content to write\"}"
    "},"
    "\"required\":[\"filePath\",\"content\"]"
    "}";

/*
 * edit_file tool schema - OpenCode compatible
 * Parameters:
 *   - filePath (required): Absolute path to the file to edit
 *   - oldString (required): String to find in the file
 *   - newString (required): Replacement string
 *   - replaceAll (optional): Replace all occurrences (default false)
 */
static const char *EDIT_FILE_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"filePath\":{\"type\":\"string\",\"description\":\"Absolute path to the file to edit\"},"
        "\"oldString\":{\"type\":\"string\",\"description\":\"String to find and replace\"},"
        "\"newString\":{\"type\":\"string\",\"description\":\"Replacement string\"},"
        "\"replaceAll\":{\"type\":\"boolean\",\"description\":\"Replace all occurrences (default false)\"}"
    "},"
    "\"required\":[\"filePath\",\"oldString\",\"newString\"]"
    "}";

/*
 * list_directory tool schema
 * Parameters:
 *   - path (required): Absolute path to directory to list
 */
static const char *LIST_DIR_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"path\":{\"type\":\"string\",\"description\":\"Absolute path to directory to list\"}"
    "},"
    "\"required\":[\"path\"]"
    "}";

/*
 * glob tool schema - OpenCode compatible
 * Parameters:
 *   - pattern (required): Glob pattern (supports ** for recursive)
 *   - path (optional): Directory to search in (default: workspace)
 */
static const char *GLOB_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"pattern\":{\"type\":\"string\",\"description\":\"Glob pattern to match (e.g. **/*.c)\"},"
        "\"path\":{\"type\":\"string\",\"description\":\"Directory to search in\"}"
    "},"
    "\"required\":[\"pattern\"]"
    "}";

/*
 * bash tool schema
 * Parameters:
 *   - command (required): Shell command to execute
 *   - timeout (optional): Timeout in seconds (integer)
 */
static const char *BASH_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"command\":{\"type\":\"string\",\"description\":\"Shell command to execute\"},"
        "\"timeout\":{\"type\":\"integer\",\"description\":\"Timeout in seconds\"}"
    "},"
    "\"required\":[\"command\"]"
    "}";

/*
 * grep tool schema
 * Parameters:
 *   - pattern (required): Regex pattern to search
 *   - path (required): File or directory to search
 *   - case_insensitive (optional): Case insensitive search (boolean)
 */
static const char *GREP_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"pattern\":{\"type\":\"string\",\"description\":\"Regex pattern to search\"},"
        "\"path\":{\"type\":\"string\",\"description\":\"File or directory to search\"},"
        "\"case_insensitive\":{\"type\":\"boolean\",\"description\":\"Case insensitive search\"}"
    "},"
    "\"required\":[\"pattern\",\"path\"]"
    "}";

/*
 * find_files tool schema
 * Parameters:
 *   - path (required): Directory to search in
 *   - pattern (required): Glob pattern (e.g. *.py)
 */
static const char *FIND_FILES_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"path\":{\"type\":\"string\",\"description\":\"Directory to search in\"},"
        "\"pattern\":{\"type\":\"string\",\"description\":\"Glob pattern (e.g. *.py)\"}"
    "},"
    "\"required\":[\"path\",\"pattern\"]"
    "}";

/*
 * todos_read tool schema
 * Parameters: none (empty object)
 */
static const char *TODOS_READ_SCHEMA =
    "{\"type\":\"object\",\"properties\":{}}";

/*
 * todos_write tool schema
 * Parameters:
 *   - todos (required): Array of todo items
 */
static const char *TODOS_WRITE_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"todos\":{\"type\":\"array\",\"description\":\"Array of todo items\"}"
    "},"
    "\"required\":[\"todos\"]"
    "}";

/*
 * ask_user tool schema
 * Matches Claude's AskUserQuestion format exactly
 * Parameters:
 *   - questions (required): Array of question objects with options
 */
static const char *ASK_USER_SCHEMA =
    "{"
    "\"type\":\"object\","
    "\"properties\":{"
        "\"questions\":{"
            "\"type\":\"array\","
            "\"description\":\"Questions to ask the user (1-4 questions)\","
            "\"items\":{"
                "\"type\":\"object\","
                "\"properties\":{"
                    "\"question\":{"
                        "\"type\":\"string\","
                        "\"description\":\"The complete question to ask\""
                    "},"
                    "\"header\":{"
                        "\"type\":\"string\","
                        "\"description\":\"Short label (max 12 chars) for the question\""
                    "},"
                    "\"multiSelect\":{"
                        "\"type\":\"boolean\","
                        "\"description\":\"Allow multiple options to be selected\","
                        "\"default\":false"
                    "},"
                    "\"options\":{"
                        "\"type\":\"array\","
                        "\"description\":\"Available choices (2-4 options)\","
                        "\"items\":{"
                            "\"type\":\"object\","
                            "\"properties\":{"
                                "\"label\":{"
                                    "\"type\":\"string\","
                                    "\"description\":\"Display text for this option (1-5 words)\""
                                "},"
                                "\"description\":{"
                                    "\"type\":\"string\","
                                    "\"description\":\"Explanation of what this option means\""
                                "}"
                            "},"
                            "\"required\":[\"label\",\"description\"]"
                        "},"
                        "\"minItems\":2,"
                        "\"maxItems\":4"
                    "}"
                "},"
                "\"required\":[\"question\",\"header\",\"options\",\"multiSelect\"]"
            "},"
            "\"minItems\":1,"
            "\"maxItems\":4"
        "}"
    "},"
    "\"required\":[\"questions\"]"
    "}";

#endif /* TOOLS_SCHEMAS_H */
