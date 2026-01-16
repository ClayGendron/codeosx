# CodeOSX Implementation Plan

**Version**: 2.0
**Date**: 2026-01-15
**Target**: Mac OS X 10.0+ (PowerPC & Intel)
**Estimated Duration**: 12-14 weeks for MVP

---

## Table of Contents

1. [Implementation Phases](#implementation-phases)
2. [Phase 0: Foundation & Dependencies](#phase-0-foundation--dependencies)
3. [Phase 1: Core Infrastructure](#phase-1-core-infrastructure)
4. [Phase 2: Tool System](#phase-2-tool-system)
5. [Phase 3: Agent System](#phase-3-agent-system)
6. [Phase 4: Session Management](#phase-4-session-management)
7. [Phase 5: Polish & Testing](#phase-5-polish--testing)
8. [Milestones & Deliverables](#milestones--deliverables)
9. [Risk Mitigation](#risk-mitigation)

---

## Implementation Phases

| Phase | Description | Duration | Deliverable |
|-------|-------------|----------|-------------|
| **Phase 0** | Foundation & Dependencies | 2 weeks | BearSSL + SQLite building on modern Mac |
| **Phase 1** | Core Infrastructure | 2 weeks | Basic chat working with Claude API |
| **Phase 2** | Tool System | 3 weeks | All 13 tools implemented and tested |
| **Phase 3** | Agent System | 2 weeks | Build, plan, explore agents + subagent calling |
| **Phase 4** | Session Management | 1 week | SQLite persistence, save/load/fork |
| **Phase 5** | Polish & Testing | 2 weeks | Bug fixes, Lion testing, universal binary |

**Total**: 12 weeks

---

## Phase 0: Foundation & Dependencies

**Duration**: 2 weeks
**Goal**: Establish build system and verify all dependencies compile on modern Mac and (if possible) vintage Mac

### Tasks

#### 1. Repository Setup (Day 1-2)

**Directory Structure**:
```
lion_claude_cli/
├── src/
│   ├── main.c                # Entry point
│   ├── config.c/h            # Configuration
│   ├── http_client.c/h       # HTTP + BearSSL
│   ├── agent.c/h             # Agent coordinator
│   ├── session.c/h           # Session manager
│   ├── cli.c/h               # CLI/REPL
│   ├── markdown.c/h          # Markdown renderer
│   ├── json.c/h              # JSON parser
│   ├── util.c/h              # Utilities
│   ├── tools/
│   │   ├── registry.c/h      # Tool registry
│   │   ├── filesystem.c/h    # File tools
│   │   ├── shell.c/h         # Bash tool
│   │   ├── search.c/h        # Grep, find_files
│   │   ├── todos.c/h         # Todo tools
│   │   └── ask_user.c/h      # AskUserQuestion tool
│   ├── bearssl/              # BearSSL source (git submodule)
│   └── sqlite/               # SQLite amalgamation
│       ├── sqlite3.c
│       └── sqlite3.h
├── build/                    # Build artifacts
├── tests/                    # Test suite
├── Documentation/
└── Makefile
```

**Actions**:
- [ ] Create directory structure
- [ ] Initialize git repo (if not already)
- [ ] Create initial Makefile skeleton

#### 2. BearSSL Integration (Day 3-7)

**BearSSL Source**:
- Download from https://bearssl.org/
- Latest version: 0.6 (or most compatible with old compilers)
- ~300 source files, ~20KB compiled binary

**Build BearSSL**:
```bash
cd src/bearssl
make
# Produces: build/libbearssl.a
```

**Test Compilation**:
```c
/* test_bearssl.c */
#include "bearssl.h"
#include <stdio.h>

int main() {
    br_ssl_client_context sc;
    br_ssl_engine_context *eng = &sc.eng;
    printf("BearSSL initialized: %p\n", (void*)eng);
    return 0;
}
```

```bash
gcc -std=c89 test_bearssl.c -Isrc/bearssl/inc -Lbuild -lbearssl -o test_bearssl
./test_bearssl
```

**Verify**:
- [ ] BearSSL compiles with GCC on modern Mac
- [ ] Can link against libbearssl.a
- [ ] Test program runs without errors

**Compatibility Testing** (if vintage Mac available):
- [ ] Test on Mac OS X 10.7 (Lion) with system GCC
- [ ] Note any compiler warnings or errors

#### 3. SQLite Integration (Day 8-10)

**SQLite Amalgamation**:
- Download from https://www.sqlite.org/download.html
- Use SQLite 3.x amalgamation (sqlite3.c + sqlite3.h)
- Size: ~200KB source, ~100KB compiled

**Build SQLite**:
```bash
cd src/sqlite
gcc -std=c89 -c sqlite3.c -o ../../build/sqlite3.o
ar rcs ../../build/libsqlite3.a ../../build/sqlite3.o
```

**Test Compilation**:
```c
/* test_sqlite.c */
#include "sqlite3.h"
#include <stdio.h>

int main() {
    sqlite3 *db;
    int rc = sqlite3_open(":memory:", &db);
    if (rc == SQLITE_OK) {
        printf("SQLite initialized successfully\n");
        sqlite3_close(db);
        return 0;
    }
    printf("SQLite failed: %s\n", sqlite3_errmsg(db));
    return 1;
}
```

```bash
gcc -std=c89 test_sqlite.c -Isrc/sqlite -Lbuild -lsqlite3 -o test_sqlite
./test_sqlite
```

**Verify**:
- [ ] SQLite compiles with C89 mode
- [ ] Can create in-memory database
- [ ] Can create tables and insert data

#### 4. Makefile Development (Day 11-14)

**Initial Makefile**:
```makefile
# Makefile for CodeOSX

CC = gcc
CFLAGS = -std=c89 -Wall -Wextra -pedantic -O2 -I./src -I./src/bearssl/inc -I./src/sqlite
LDFLAGS = -L./build -lbearssl -lsqlite3 -lm
TARGET = codeosx

# Source files (initially just main.c)
SOURCES = src/main.c src/config.c src/util.c
OBJECTS = $(SOURCES:.c=.o)

all: bearssl sqlite $(TARGET)

bearssl:
	@echo "Building BearSSL..."
	@cd src/bearssl && $(MAKE) && cp build/libbearssl.a ../../build/

sqlite:
	@echo "Building SQLite..."
	@$(CC) -c src/sqlite/sqlite3.c -o build/sqlite3.o
	@ar rcs build/libsqlite3.a build/sqlite3.o

$(TARGET): $(OBJECTS)
	@echo "Linking $(TARGET)..."
	@$(CC) $(OBJECTS) $(LDFLAGS) -o build/$(TARGET)

%.o: %.c
	@echo "Compiling $<..."
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@echo "Cleaning build artifacts..."
	@rm -rf build/*.o build/*.a build/$(TARGET) $(OBJECTS)
	@cd src/bearssl && $(MAKE) clean

test: $(TARGET)
	@echo "Running basic tests..."
	@./build/$(TARGET) --test-connection

.PHONY: all bearssl sqlite clean test
```

**Test Build**:
```bash
make clean
make
./build/codeosx --version
```

**Verify**:
- [ ] Makefile builds cleanly
- [ ] All dependencies linked correctly
- [ ] No compiler warnings with `-pedantic -Wall -Wextra`

#### Phase 0 Deliverable

- [x] BearSSL building and linkable
- [x] SQLite building and linkable
- [x] Makefile compiling basic `main.c`
- [x] C89 compliance verified
- [x] Build tested on modern Mac

---

## Phase 1: Core Infrastructure

**Duration**: 2 weeks
**Goal**: Basic chat functionality with Claude API working

### Tasks

#### 1. Configuration System (Day 1-3)

**Implementation**: `src/config.c`, `src/config.h`

```c
/* config.h */
#ifndef CONFIG_H
#define CONFIG_H

typedef struct {
    char api_key[256];
    char api_host[256];
    int api_port;
    int use_https;
    char model[128];
    int max_tokens;
    int prompt_caching;
    int max_iterations;
    char history_file[512];
    char session_db_path[512];
    char current_agent[64];
} config_t;

int config_load(config_t *config);
int config_validate_api_key(const char *api_key);

#endif
```

```c
/* config.c */
#include "config.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

int config_load(config_t *config) {
    char *api_key = getenv("ANTHROPIC_API_KEY");
    if (!api_key || !config_validate_api_key(api_key)) {
        fprintf(stderr, "Error: ANTHROPIC_API_KEY not set or invalid\n");
        return -1;
    }
    strncpy(config->api_key, api_key, sizeof(config->api_key) - 1);

    /* Load other env vars with defaults */
    char *host = getenv("CODEOSX_API_HOST");
    strncpy(config->api_host, host ? host : "api.anthropic.com", sizeof(config->api_host) - 1);

    char *port = getenv("CODEOSX_API_PORT");
    config->api_port = port ? atoi(port) : 443;

    char *use_https = getenv("CODEOSX_USE_HTTPS");
    config->use_https = use_https ? atoi(use_https) : 1;

    /* ... more config loading ... */

    return 0;
}

int config_validate_api_key(const char *api_key) {
    if (!api_key || strlen(api_key) < 10) return 0;
    if (strncmp(api_key, "sk-ant-", 7) != 0) return 0;
    return 1;
}
```

**Test**:
```bash
export ANTHROPIC_API_KEY="sk-ant-test123"
./build/codeosx --test-connection
```

**Verify**:
- [ ] Config loads from environment variables
- [ ] API key validation works
- [ ] Defaults applied correctly

#### 2. HTTP Client with BearSSL (Day 4-10)

**Implementation**: `src/http_client.c`, `src/http_client.h`

**Key Functions**:
```c
/* http_client.h */
int http_init(const config_t *config);
int http_post_json(const char *path, const char *json_body,
                   char **response_body, size_t *response_len);
void http_cleanup(void);
```

**BearSSL TLS Connection**:
```c
/* Simplified example */
#include "bearssl.h"

int http_post_json(const char *path, const char *json_body, char **response, size_t *len) {
    br_ssl_client_context sc;
    br_sslio_context ioc;
    br_x509_minimal_context xc;

    /* Initialize SSL client */
    br_ssl_client_init_full(&sc, &xc, trust_anchors, trust_anchors_num);
    br_ssl_engine_set_buffer(&sc.eng, iobuf, sizeof(iobuf), 1);

    /* Connect to API */
    int fd = connect_to_host(api_host, api_port);
    br_ssl_client_reset(&sc, api_host, 0);
    br_sslio_init(&ioc, &sc.eng, sock_read, &fd, sock_write, &fd);

    /* Send HTTP request */
    char request[8192];
    snprintf(request, sizeof(request),
        "POST %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Content-Type: application/json\r\n"
        "x-api-key: %s\r\n"
        "anthropic-version: 2023-06-01\r\n"
        "Content-Length: %lu\r\n"
        "\r\n"
        "%s",
        path, api_host, api_key, (unsigned long)strlen(json_body), json_body);

    br_sslio_write_all(&ioc, request, strlen(request));
    br_sslio_flush(&ioc);

    /* Read response */
    /* ... parse HTTP headers, read body ... */

    return 0;
}
```

**Test**:
```c
/* Minimal test: POST /v1/messages with "Hi" */
char *request = "{\"model\":\"claude-sonnet-4-5-20250929\",\"max_tokens\":10,\"messages\":[{\"role\":\"user\",\"content\":\"Hi\"}]}";
char *response;
size_t len;
http_post_json("/v1/messages", request, &response, &len);
printf("Response: %s\n", response);
```

**Verify**:
- [ ] TLS 1.2 handshake succeeds
- [ ] Can POST to /v1/messages
- [ ] Receives valid JSON response
- [ ] Error handling for network failures

#### 3. JSON Parser (Day 11-14)

**Implementation**: `src/json.c`, `src/json.h`

**Minimal JSON Parser** (or use cJSON):
```c
/* json.h */
typedef struct json_value_s json_value_t;
typedef struct json_object_s json_object_t;

json_value_t* json_parse(const char *json_string);
const char* json_get_string(json_object_t *obj, const char *key);
json_object_t* json_get_object(json_object_t *obj, const char *key);
json_array_t* json_get_array(json_object_t *obj, const char *key);
void json_free(json_value_t *value);
```

**Alternative**: Use [cJSON](https://github.com/DaveGamble/cJSON) (single-file library)
- Drop `cJSON.c` and `cJSON.h` into `src/`
- Very lightweight, C89 compatible

**Test**:
```c
char *json = "{\"type\":\"text\",\"text\":\"Hello world\"}";
json_value_t *val = json_parse(json);
json_object_t *obj = (json_object_t*)val;
const char *type = json_get_string(obj, "type");
const char *text = json_get_string(obj, "text");
printf("Type: %s, Text: %s\n", type, text);
json_free(val);
```

**Verify**:
- [ ] Parse Claude API response
- [ ] Extract `content` array
- [ ] Extract `tool_use` blocks
- [ ] Extract `stop_reason`

#### Phase 1 Deliverable

```bash
./build/codeosx --test-connection

Connecting to api.anthropic.com:443...
TLS handshake successful
Sending test message...
Received response: "Hello! How can I assist you today?"
Connection test passed ✓
```

- [x] Configuration loading works
- [x] BearSSL TLS 1.2 connection succeeds
- [x] Can send POST request to Claude API
- [x] Can parse JSON response
- [x] Basic error handling in place

---

## Phase 2: Tool System

**Duration**: 3 weeks
**Goal**: All 13 tools implemented and tested

### Tasks

#### 1. Tool Registry (Day 1-3)

**Implementation**: `src/tools/registry.c`, `src/tools/registry.h`

```c
/* registry.h */
typedef char* (*tool_handler_fn)(const char *input_json, void *context);

typedef struct {
    char name[64];
    char description[2048];
    char input_schema_json[4096];
    tool_handler_fn handler;
} tool_t;

typedef struct {
    tool_t *tools;
    int num_tools;
} tool_registry_t;

tool_registry_t* registry_create(void);
int registry_register(tool_registry_t *reg, const char *name,
                      const char *description, const char *schema,
                      tool_handler_fn handler);
char* registry_execute(tool_registry_t *reg, const char *tool_name,
                       const char *input_json, void *context);
void registry_destroy(tool_registry_t *reg);
```

**Test**:
```c
tool_registry_t *reg = registry_create();
registry_register(reg, "test_tool", "Test", "{}", test_handler);
char *result = registry_execute(reg, "test_tool", "{}", NULL);
printf("Result: %s\n", result);
free(result);
```

#### 2. File Tools (Day 4-8)

**Implementation**: `src/tools/filesystem.c`

**Tools**:
1. `read_file` - Read file contents
2. `write_file` - Create/overwrite file
3. `edit_file` - String replacement
4. `list_directory` - Directory listing

**read_file**:
```c
char* read_file_handler(const char *input_json, void *context) {
    /* Parse input_json to get "path" */
    const char *path = ...; /* extract from JSON */

    /* Validate path */
    if (!is_absolute_path(path) || strstr(path, "..")) {
        return create_error_json("Invalid path");
    }

    /* Read file */
    FILE *fp = fopen(path, "r");
    if (!fp) return create_error_json("File not found");

    /* Read up to 50KB */
    char buffer[51200];
    size_t n = fread(buffer, 1, sizeof(buffer) - 1, fp);
    buffer[n] = '\0';
    fclose(fp);

    /* Return JSON: {"content": "...", "path": "...", "truncated": false} */
    return create_result_json(buffer, path, n >= sizeof(buffer) - 1);
}
```

**Test**:
```bash
# Create test file
echo "Hello world" > /tmp/test.txt

# Run codeosx
./build/codeosx
> Use read_file to read /tmp/test.txt
```

**Verify**:
- [ ] read_file works for text files
- [ ] write_file creates files and directories
- [ ] edit_file performs exact string replacement
- [ ] list_directory shows files and directories

#### 3. Shell Tool (Day 9-11)

**Implementation**: `src/tools/shell.c`

```c
char* bash_handler(const char *input_json, void *context) {
    const char *command = ...;  /* extract from JSON */

    /* Block dangerous commands */
    if (is_dangerous_command(command)) {
        return create_error_json("Dangerous command blocked");
    }

    /* Fork and exec with timeout */
    int stdout_pipe[2], stderr_pipe[2];
    pipe(stdout_pipe);
    pipe(stderr_pipe);

    pid_t pid = fork();
    if (pid == 0) {
        /* Child: redirect stdout/stderr and exec */
        dup2(stdout_pipe[1], STDOUT_FILENO);
        dup2(stderr_pipe[1], STDERR_FILENO);
        close(stdout_pipe[0]);
        close(stderr_pipe[0]);
        execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        exit(127);
    }

    /* Parent: read output with timeout */
    close(stdout_pipe[1]);
    close(stderr_pipe[1]);

    /* Set alarm for 30s timeout */
    signal(SIGALRM, timeout_handler);
    alarm(30);

    char stdout_buf[8192] = {0};
    char stderr_buf[8192] = {0};
    read(stdout_pipe[0], stdout_buf, sizeof(stdout_buf) - 1);
    read(stderr_pipe[0], stderr_buf, sizeof(stderr_buf) - 1);

    int status;
    waitpid(pid, &status, 0);
    alarm(0);

    /* Return JSON: {"stdout": "...", "stderr": "...", "exit_code": 0} */
    return create_bash_result_json(stdout_buf, stderr_buf, WEXITSTATUS(status));
}
```

**Test**:
```bash
./build/codeosx
> Run: ls -la /tmp
> Run: echo "Hello from shell"
> Run: sleep 5 && echo "done"
```

**Verify**:
- [ ] Commands execute successfully
- [ ] Stdout and stderr captured
- [ ] Exit code returned
- [ ] Timeout works (kill after 30s)
- [ ] Dangerous commands blocked

#### 4. Search Tools (Day 12-15)

**Implementation**: `src/tools/search.c`

**grep**:
```c
char* grep_handler(const char *input_json, void *context) {
    const char *pattern = ...;  /* extract from JSON */
    const char *path = ...;
    int case_insensitive = ...;

    regex_t regex;
    int reti = regcomp(&regex, pattern, case_insensitive ? REG_ICASE : 0);
    if (reti) return create_error_json("Invalid regex pattern");

    /* Recursive directory traversal */
    /* For each text file, match against regex */
    /* Collect up to 100 results */

    regfree(&regex);
    return create_grep_result_json(results, num_results);
}
```

**find_files**:
```c
char* find_files_handler(const char *input_json, void *context) {
    const char *pattern = ...;  /* e.g. "*.c" or "src/**/*.h" */
    const char *path = ...;

    /* Recursive directory traversal */
    /* Match filenames against glob pattern */
    /* Collect up to 100 results */

    return create_find_result_json(results, num_results);
}
```

**Test**:
```bash
./build/codeosx
> Search for "main" in current directory
> Find all .c files in src/
```

**Verify**:
- [ ] grep finds regex matches
- [ ] grep respects case-insensitive flag
- [ ] find_files matches glob patterns
- [ ] Both respect 100 result limit

#### 5. Todo Tools (Day 16-18)

**Implementation**: `src/tools/todos.c`

**Storage**: `~/.codeosx/todos.json`

```c
char* todos_read_handler(const char *input_json, void *context) {
    /* Read ~/.codeosx/todos.json */
    /* Parse JSON array */
    /* Return: {"success": true, "todos": [...]} */
}

char* todos_write_handler(const char *input_json, void *context) {
    /* Get "todos" array from input */
    /* Write to ~/.codeosx/todos.json */
    /* Return: {"success": true, "count": N} */
}

char* todos_add_handler(const char *input_json, void *context) {
    /* Read existing todos */
    /* Append new todo */
    /* Write back */
    /* Return: {"success": true, "todo": {...}, "index": N} */
}

char* todos_update_handler(const char *input_json, void *context) {
    /* Read existing todos */
    /* Update todo at index */
    /* Write back */
    /* Return: {"success": true, "todo": {...}} */
}
```

**Test**:
```bash
./build/codeosx
> Add a todo: "Build CodeOSX"
> List all todos
> Mark todo 0 as in_progress
```

#### 6. Ask User Tool (Day 19-21)

**Implementation**: `src/tools/ask_user.c`

```c
char* ask_user_handler(const char *input_json, void *context) {
    /* Parse questions array */
    for (each question) {
        printf("\n%s: %s\n\n", header, question_text);

        /* Display options */
        for (i = 0; i < num_options; i++) {
            printf("%d. [ ] %s\n", i + 1, options[i].label);
            printf("   %s\n", options[i].description);
        }

        /* Read user input */
        if (multiSelect) {
            printf("\nEnter selections (comma-separated, e.g. \"1,3\"): ");
        } else {
            printf("\nEnter selection (1-%d): ", num_options);
        }

        char input[256];
        fgets(input, sizeof(input), stdin);

        /* Parse selections */
        /* Collect answers */
    }

    /* Return: {"answers": {"question1": "answer1", ...}} */
    return create_answers_json(answers);
}
```

**Test**:
```bash
./build/codeosx
> Ask me a question about implementation approach
```

#### Phase 2 Deliverable

```bash
./build/codeosx

> Read the README file
* read_file(path="/Users/user/project/README.md")
  Read 150 lines

> Write a test file
* write_file(path="/tmp/test.txt", content="Hello")
  Wrote 5 bytes

> List files in /tmp
* list_directory(path="/tmp")
  Listed 42 items

> Search for "main" in src/
* grep(pattern="main", path="src/")
  Found 12 matches

> Add a todo
* todos_add(content="Test all tools", status="pending", activeForm="Testing all tools")
  Added todo at index 0

> Ask me which approach to use
* ask_user(questions=[...])
  User selected: Option 2
```

- [x] All 13 tools implemented
- [x] Tool registry working
- [x] Tools callable from agent
- [x] Error handling for all tools

---

## Phase 3: Agent System

**Duration**: 2 weeks
**Goal**: Build, plan, explore agents + subagent calling

### Tasks

#### 1. Agent Data Structures (Day 1-2)

**Implementation**: `src/agent.c`, `src/agent.h`

```c
/* agent.h */
typedef enum {
    AGENT_BUILD,
    AGENT_PLAN,
    AGENT_EXPLORE
} agent_type_t;

typedef struct {
    agent_type_t type;
    char system_prompt[8192];
    tool_registry_t *tools;
    int max_iterations;
    config_t *config;
} agent_t;

agent_t* agent_create(agent_type_t type, config_t *config);
int agent_chat(agent_t *agent, const char *user_message,
               session_t *session, char **response);
int agent_call_subagent(agent_t *parent, agent_type_t subagent_type,
                        const char *task, session_t *session, char **result);
void agent_destroy(agent_t *agent);
```

#### 2. System Prompts (Day 3-5)

**Build Agent Prompt**:
```c
const char *BUILD_SYSTEM_PROMPT =
"You are CodeOSX, a coding agent running on Mac OS X. You help users with "
"software engineering tasks.\n"
"\n"
"You have access to the following tools:\n"
"- File operations: read_file, write_file, edit_file, list_directory\n"
"- Shell commands: bash (30s timeout, dangerous commands blocked)\n"
"- Search: grep (regex), find_files (glob patterns)\n"
"- Task management: todos_read, todos_write, todos_add, todos_update\n"
"- User interaction: ask_user (ask questions with multiple choice options)\n"
"- Subagents: task (call plan or explore subagents for specialized tasks)\n"
"\n"
"Use the ReAct pattern:\n"
"1. Thought: Reason about what to do\n"
"2. Action: Use a tool\n"
"3. Observation: Analyze the tool result\n"
"4. Repeat until the task is complete\n"
"\n"
"When you need to explore a codebase, call the explore subagent.\n"
"When you need to plan implementation, call the plan subagent.\n"
"When you need user input or decisions, use ask_user tool.\n";
```

**Plan Agent Prompt** (read-only):
```c
const char *PLAN_SYSTEM_PROMPT =
"You are CodeOSX in plan mode. You help users explore codebases and create "
"implementation plans. You have READ-ONLY access to:\n"
"- read_file, list_directory\n"
"- grep, find_files\n"
"- ask_user\n"
"\n"
"You CANNOT modify files or execute commands. Your goal is to analyze code, "
"understand architecture, and propose plans.\n";
```

**Explore Agent Prompt** (fast search):
```c
const char *EXPLORE_SYSTEM_PROMPT =
"You are CodeOSX in explore mode. You specialize in fast codebase exploration. "
"Your goal is to quickly find files, search for patterns, and answer questions "
"about code structure.\n"
"\n"
"You have access to:\n"
"- grep, find_files, read_file\n"
"\n"
"Be thorough but efficient. Return findings concisely.\n";
```

#### 3. ReAct Loop (Day 6-10)

**Implementation**: `src/agent.c::agent_chat()`

```c
int agent_chat(agent_t *agent, const char *user_message, session_t *session, char **response) {
    /* Add user message to session */
    session_add_user_message(session, user_message);

    /* ReAct loop */
    int iteration = 0;
    while (iteration < agent->max_iterations) {
        iteration++;

        /* Build API request JSON */
        char *request_json = build_api_request(agent, session);

        /* Call Claude API */
        char *response_body;
        size_t response_len;
        if (http_post_json("/v1/messages", request_json, &response_body, &response_len) != 0) {
            free(request_json);
            return -1;
        }
        free(request_json);

        /* Parse response */
        json_value_t *json = json_parse(response_body);
        free(response_body);

        /* Extract content blocks */
        json_array_t *content = json_get_array(json, "content");

        /* Check for text response (no tool use) */
        int has_tool_use = 0;
        char text_response[16384] = {0};
        char tool_use_json[16384] = {0};

        for (each content block) {
            if (type == "text") {
                strcat(text_response, text);
            } else if (type == "tool_use") {
                has_tool_use = 1;
                /* Collect tool_use blocks */
            }
        }

        /* If no tool use, return final response */
        if (!has_tool_use) {
            *response = strdup(text_response);
            session_add_assistant_message(session, text_response, NULL, NULL);
            json_free(json);
            return 0;
        }

        /* Execute tools */
        char tool_results_json[32768] = {0};
        for (each tool_use block) {
            const char *tool_name = ...;
            const char *tool_input = ...;
            const char *tool_use_id = ...;

            /* Execute tool */
            char *result = registry_execute(agent->tools, tool_name, tool_input, session);

            /* Display tool call */
            printf("* %s(...)\n", tool_name);

            /* Collect tool_result */
            /* ... */
        }

        /* Add tool results to session */
        session_add_user_message(session, tool_results_json);

        json_free(json);
    }

    /* Max iterations exceeded */
    return -2;
}
```

#### 4. Subagent Calling (Day 11-14)

**Task Tool Implementation**:
```c
char* task_tool_handler(const char *input_json, void *context) {
    /* Extract subagent_type, prompt */
    const char *subagent_type = ...;
    const char *prompt = ...;
    session_t *session = (session_t*)context;

    /* Determine agent type */
    agent_type_t type;
    if (strcmp(subagent_type, "plan") == 0) {
        type = AGENT_PLAN;
    } else if (strcmp(subagent_type, "explore") == 0) {
        type = AGENT_EXPLORE;
    } else {
        return create_error_json("Invalid subagent type");
    }

    /* Create subagent */
    agent_t *subagent = agent_create(type, session->config);

    /* Call subagent */
    char *result;
    int ret = agent_chat(subagent, prompt, session, &result);

    agent_destroy(subagent);

    if (ret != 0) {
        return create_error_json("Subagent execution failed");
    }

    /* Return result as tool output */
    return create_task_result_json(result);
}
```

**Register Task Tool**:
```c
/* In tool registry setup */
registry_register(tools, "task", TASK_DESCRIPTION, TASK_SCHEMA, task_tool_handler);
```

**Test**:
```bash
./build/codeosx
> Explore the codebase and find all main functions
  (Agent calls task tool with subagent_type="explore")
```

#### Phase 3 Deliverable

```bash
./build/codeosx --agent build

> Please explore the src/ directory and tell me about the structure
* task(subagent_type="explore", prompt="Explore src/ and describe structure")
  [Subagent executes: find_files, grep, read_file]
  Result: "The src/ directory contains 15 C files organized into..."

> Now create a plan to refactor the HTTP client
* task(subagent_type="plan", prompt="Create refactoring plan for http_client.c")
  [Subagent executes: read_file, list_directory]
  Result: "Refactoring plan:\n1. Extract BearSSL wrapper...\n2. ..."

> Great, let's implement step 1
* read_file(path="src/http_client.c")
* write_file(path="src/bearssl_wrapper.c", content="...")
  Files updated successfully
```

- [x] Build, plan, explore agents implemented
- [x] ReAct loop working
- [x] Subagent calling via task tool
- [x] Agent switching via `/agent` command

---

## Phase 4: Session Management

**Duration**: 1 week
**Goal**: SQLite persistence, save/load/fork sessions

### Tasks

#### 1. SQLite Schema (Day 1-2)

**Implementation**: `src/session.c::session_init_db()`

```c
int session_init_db(sqlite3 *db) {
    char *err_msg;

    /* Create sessions table */
    const char *sql_sessions =
        "CREATE TABLE IF NOT EXISTS sessions ("
        "  session_id TEXT PRIMARY KEY,"
        "  parent_session_id TEXT,"
        "  title TEXT NOT NULL,"
        "  agent_type TEXT NOT NULL,"
        "  created_at INTEGER NOT NULL,"
        "  updated_at INTEGER NOT NULL,"
        "  FOREIGN KEY (parent_session_id) REFERENCES sessions(session_id)"
        ");";

    if (sqlite3_exec(db, sql_sessions, NULL, NULL, &err_msg) != SQLITE_OK) {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    /* Create messages table */
    const char *sql_messages =
        "CREATE TABLE IF NOT EXISTS messages ("
        "  message_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  session_id TEXT NOT NULL,"
        "  role TEXT NOT NULL,"
        "  content TEXT,"
        "  tool_use_json TEXT,"
        "  tool_result_json TEXT,"
        "  created_at INTEGER NOT NULL,"
        "  FOREIGN KEY (session_id) REFERENCES sessions(session_id)"
        ");";

    if (sqlite3_exec(db, sql_messages, NULL, NULL, &err_msg) != SQLITE_OK) {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    /* Create indexes */
    const char *sql_indexes =
        "CREATE INDEX IF NOT EXISTS idx_messages_session ON messages(session_id);"
        "CREATE INDEX IF NOT EXISTS idx_messages_created ON messages(created_at);"
        "CREATE INDEX IF NOT EXISTS idx_sessions_updated ON sessions(updated_at DESC);";

    if (sqlite3_exec(db, sql_indexes, NULL, NULL, &err_msg) != SQLITE_OK) {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    return 0;
}
```

#### 2. Session Operations (Day 3-5)

**Create Session**:
```c
session_t* session_create(const char *db_path, const char *agent_type) {
    session_t *session = malloc(sizeof(session_t));

    /* Generate session ID (ULID or UUID) */
    generate_ulid(session->session_id, sizeof(session->session_id));

    /* Open database */
    sqlite3_open(db_path, &session->db);
    session_init_db(session->db);

    /* Insert session */
    const char *sql = "INSERT INTO sessions (session_id, title, agent_type, created_at, updated_at) "
                      "VALUES (?, ?, ?, ?, ?)";
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(session->db, sql, -1, &stmt, NULL);
    sqlite3_bind_text(stmt, 1, session->session_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, "New Session", -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, agent_type, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, time(NULL));
    sqlite3_bind_int64(stmt, 5, time(NULL));
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return session;
}
```

**Add Message**:
```c
int session_add_user_message(session_t *session, const char *content) {
    const char *sql = "INSERT INTO messages (session_id, role, content, created_at) "
                      "VALUES (?, 'user', ?, ?)";
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(session->db, sql, -1, &stmt, NULL);
    sqlite3_bind_text(stmt, 1, session->session_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, content, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, time(NULL));
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    /* Update session updated_at */
    const char *update_sql = "UPDATE sessions SET updated_at = ? WHERE session_id = ?";
    sqlite3_prepare_v2(session->db, update_sql, -1, &stmt, NULL);
    sqlite3_bind_int64(stmt, 1, time(NULL));
    sqlite3_bind_text(stmt, 2, session->session_id, -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return 0;
}
```

**Load Session**:
```c
session_t* session_load(const char *db_path, const char *session_id) {
    session_t *session = malloc(sizeof(session_t));
    sqlite3_open(db_path, &session->db);
    strncpy(session->session_id, session_id, sizeof(session->session_id) - 1);

    /* Load session metadata */
    const char *sql = "SELECT title, agent_type, created_at FROM sessions WHERE session_id = ?";
    sqlite3_stmt *stmt;
    sqlite3_prepare_v2(session->db, sql, -1, &stmt, NULL);
    sqlite3_bind_text(stmt, 1, session_id, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *title = (const char*)sqlite3_column_text(stmt, 0);
        strncpy(session->title, title, sizeof(session->title) - 1);
        /* ... load other fields ... */
    } else {
        sqlite3_finalize(stmt);
        free(session);
        return NULL;  /* Session not found */
    }
    sqlite3_finalize(stmt);

    /* Load message history */
    /* ... */

    return session;
}
```

#### 3. CLI Commands (Day 6-7)

**Slash Commands**:
```c
/* In cli.c */
void handle_slash_command(const char *command, session_t **session, agent_t **agent) {
    if (strcmp(command, "/save") == 0) {
        printf("Session saved: %s\n", (*session)->session_id);
    }
    else if (strncmp(command, "/load ", 6) == 0) {
        const char *session_id = command + 6;
        session_t *new_session = session_load(config.session_db_path, session_id);
        if (new_session) {
            session_destroy(*session);
            *session = new_session;
            printf("Loaded session: %s\n", session_id);
        } else {
            printf("Session not found: %s\n", session_id);
        }
    }
    else if (strcmp(command, "/fork") == 0) {
        session_t *child;
        session_fork(*session, &child);
        session_destroy(*session);
        *session = child;
        printf("Forked to new session: %s\n", child->session_id);
    }
    else if (strcmp(command, "/list") == 0) {
        session_list(config.session_db_path);
    }
    /* ... more commands ... */
}
```

#### Phase 4 Deliverable

```bash
./build/codeosx

> Read the README
  [... conversation ...]

> /save
Session saved: 01ARZ3NDEKTSV4RRFFQ69G5FAV

> /quit

# Later...
./build/codeosx --session 01ARZ3NDEKTSV4RRFFQ69G5FAV

Loaded session: 01ARZ3NDEKTSV4RRFFQ69G5FAV (3 messages)

> Continue where we left off
  [... agent has full context from previous session ...]

> /fork
Forked to new session: 01ARZ3NDEKTSV4RRFFQ69G5FB0

> /list
Sessions:
  01ARZ3NDEKTSV4RRFFQ69G5FB0  (2 min ago)  "Forked session"
  01ARZ3NDEKTSV4RRFFQ69G5FAV  (10 min ago) "New Session"
```

- [x] SQLite database created
- [x] Sessions persist across runs
- [x] Save/load/fork working
- [x] Message history preserved

---

## Phase 5: Polish & Testing

**Duration**: 2 weeks
**Goal**: Bug fixes, compatibility testing, universal binary

### Tasks

#### 1. CLI Polish (Day 1-3)

**Markdown Rendering**:
- Port `lioncode/utils/markdown.py` to C
- ANSI color codes for bold, italic, code blocks
- Table formatting with alignment

**Thinking Indicator**:
- Animated spinner while waiting for API
- Random lion action words (optional)

**Command History**:
- GNU readline or libedit integration
- Save to `~/.codeosx_history`
- Up/down arrow navigation

#### 2. Error Handling (Day 4-5)

**Graceful Failures**:
- Network errors: Retry or clear message
- API errors: Display error message from Claude
- Tool errors: Return to agent, allow recovery
- File not found: Clear error message

**Logging**:
- Optional log file: `~/.codeosx/logs/codeosx.log`
- Timestamp, level, message
- Configurable via `CODEOSX_LOG_LEVEL`

#### 3. Unit Tests (Day 6-8)

**Test Framework**: Simple assert-based tests

**Test Files**:
- `tests/test_config.c` - Configuration loading
- `tests/test_json.c` - JSON parsing
- `tests/test_tools.c` - Tool execution
- `tests/test_session.c` - Session CRUD

**Run Tests**:
```bash
make test
./build/test_runner
```

#### 4. Compatibility Testing (Day 9-12)

**Mac OS X 10.7 Lion**:
- Build on Lion with system GCC
- Test all features
- Note any issues

**C89 Compliance**:
```bash
gcc -std=c89 -pedantic -Wall -Wextra -Werror src/*.c
```

**Memory Leaks**:
```bash
valgrind --leak-check=full ./build/codeosx
```

#### 5. Universal Binary (Day 13-14)

**Build for Multiple Architectures**:
```bash
# Intel i386 (32-bit)
make CC="gcc -arch i386"
cp build/codeosx build/codeosx-i386

# Intel x86_64 (64-bit)
make CC="gcc -arch x86_64"
cp build/codeosx build/codeosx-x86_64

# PowerPC (if cross-compiler available)
make CC="powerpc-apple-darwin-gcc"
cp build/codeosx build/codeosx-ppc

# Create universal binary
lipo -create build/codeosx-i386 build/codeosx-x86_64 -output build/codeosx-universal
```

**Test Universal Binary**:
```bash
file build/codeosx-universal
# Output: Mach-O universal binary with 2 architectures

lipo -info build/codeosx-universal
# Output: Architectures in the fat file: i386 x86_64
```

#### Phase 5 Deliverable

- [x] Polished CLI with markdown rendering
- [x] Comprehensive error handling
- [x] Unit tests passing
- [x] Tested on Mac OS X 10.7 Lion
- [x] Universal binary created
- [x] Documentation updated

---

## Milestones & Deliverables

| Milestone | Week | Deliverable | Success Criteria |
|-----------|------|-------------|------------------|
| **M0: Foundation** | Week 2 | BearSSL + SQLite building | Can compile and link dependencies |
| **M1: Basic Chat** | Week 4 | HTTP client + JSON parsing | Can send message to Claude and get response |
| **M2: Tools Complete** | Week 7 | All 13 tools working | Can execute any tool from agent |
| **M3: Multi-Agent** | Week 9 | Build, plan, explore agents | Can switch agents and call subagents |
| **M4: Sessions** | Week 10 | SQLite persistence | Can save/load/fork sessions |
| **M5: MVP Release** | Week 12 | CodeOSX 1.0 | Fully functional on Lion, universal binary |

---

## Risk Mitigation

### High Risk Items

1. **BearSSL Compatibility with Mac OS X 10.0-10.3**
   - **Risk**: BearSSL may not compile with GCC 2.95
   - **Mitigation**: Test early, use older BearSSL version if needed
   - **Fallback**: Require Mac OS X 10.4+ (has modern OpenSSL)

2. **SQLite on Very Old Mac OS X**
   - **Risk**: SQLite amalgamation may use POSIX 2008 features
   - **Mitigation**: Test SQLite compilation early
   - **Fallback**: Use older SQLite version (3.6.x from 2009)

3. **Cross-Compilation for PowerPC**
   - **Risk**: No PowerPC cross-compiler available on modern Mac
   - **Mitigation**: Document that users must build on PowerPC Mac
   - **Fallback**: Provide source tarball, users compile on their machines

### Medium Risk Items

4. **Git Integration (libgit2)**
   - **Risk**: libgit2 likely won't compile on Mac OS X 10.0-10.3
   - **Mitigation**: Skip Git integration for MVP
   - **Fallback**: Manual .git parsing (read-only)

5. **C89 Compliance**
   - **Risk**: Accidental use of C99/C11 features
   - **Mitigation**: Compile with `-std=c89 -pedantic` throughout
   - **Fallback**: Manual code review

### Low Risk Items

6. **JSON Parsing Performance**
   - **Risk**: Custom JSON parser may be slow
   - **Mitigation**: Use cJSON library (single-file, fast)

7. **Markdown Rendering**
   - **Risk**: Complex markdown features hard to port to C
   - **Mitigation**: Implement basic features only (bold, code, lists)

---

## Development Workflow

### Daily Workflow

1. **Morning**: Review previous day's code, check for issues
2. **Development**: Implement tasks for current phase
3. **Testing**: Test each feature as implemented
4. **Evening**: Commit changes, update documentation

### Weekly Workflow

1. **Monday**: Plan week's tasks, prioritize
2. **Wednesday**: Mid-week check-in, adjust if needed
3. **Friday**: Review week's progress, prepare for next week

### Git Workflow

**Branches**:
- `main` - Stable, released code
- `develop` - Active development
- `feature/X` - Feature branches

**Commits**:
- Commit frequently (end of each task)
- Use descriptive commit messages
- Reference phase and task number

### Code Review Checklist

- [ ] C89 compliant (`-std=c89 -pedantic`)
- [ ] No compiler warnings
- [ ] Error handling in place
- [ ] Memory leaks checked
- [ ] Tested on modern Mac
- [ ] Documentation updated

---

## Next Steps

1. **Approve this plan** - Review and confirm scope
2. **Set up development environment** - Modern Mac with Xcode/GCC
3. **Start Phase 0** - BearSSL and SQLite integration
4. **Track progress** - Use milestones to measure progress
5. **Adjust as needed** - Be flexible if issues arise

---

## Resources

**Documentation**:
- BearSSL: https://bearssl.org/
- SQLite: https://www.sqlite.org/
- Claude API: https://docs.anthropic.com/

**Tools**:
- GCC: System compiler
- Make: Build system
- Git: Version control
- Valgrind: Memory leak detection (if available)

**Testing Platforms**:
- Modern Mac (development): macOS 14+ with Xcode
- Mac OS X 10.7 Lion (target): Real hardware or VM

---

**End of Implementation Plan**
