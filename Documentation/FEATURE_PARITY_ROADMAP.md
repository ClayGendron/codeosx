# CodeOSX Feature Parity Roadmap
## Achieving Feature Completeness with OpenCode Reference Implementation

**Document Version**: 1.0
**Date**: January 16, 2026
**Reference**: OpenCode (TypeScript/Bun implementation)
**Target**: CodeOSX (GNU C89 implementation)

---

## Executive Summary

This document provides a comprehensive analysis of feature gaps between CodeOSX (our C89 implementation) and OpenCode (the reference TypeScript/Bun implementation). It categorizes features by:

1. **Feasibility** - Can it be implemented in C89?
2. **Priority** - How important is it for feature parity?
3. **Complexity** - How difficult is the implementation?
4. **Dependencies** - What other features are required?

### Current State

- **CodeOSX Completion**: 90% (Phase 5 of 5)
- **Lines of Code**: 9,358 (excluding dependencies)
- **Tools Implemented**: 11/26 (42%)
- **Core Features**: 13/45 (29%)
- **Binary Size**: 1.2MB

---

## Feature Gap Analysis

### Category 1: CLI Commands & User Interface

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| Interactive REPL | ✅ Yes | ✅ Yes | - | - | - |
| TUI (Terminal UI) | ✅ SolidJS | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| Command palette | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Session management UI | ✅ Yes | ⚠️ Basic | 🟢 High | 🟢 High | 🟡 Medium |
| Agent switching (Tab) | ✅ Yes | ⚠️ /agent | 🟢 High | 🟢 High | 🟢 Low |
| Keyboard shortcuts | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟡 Medium |
| Streaming display | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Syntax highlighting | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟡 Medium |
| Theme system | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟢 Low |
| Dialog/modal system | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🟡 Medium |
| Prompt history | ✅ Frecency | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟡 Medium |
| File attachments | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Help system | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |

**Recommendations:**

1. **Implement Next** (P0):
   - Streaming response display (Server-Sent Events)
   - File attachment support in CLI
   - Tab-based agent switching (remove /agent command)
   - Enhanced session management UI (/list with details)

2. **Future Enhancements** (P1):
   - Command palette (ncurses-based)
   - Theme system (ANSI color configuration)
   - Improved syntax highlighting (more languages)
   - Keyboard shortcut system

3. **Not Feasible in C89**:
   - Full TUI with SolidJS (requires JavaScript runtime)
   - Advanced dialog system (could use ncurses alternative)

---

### Category 2: Multi-Provider Support

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| Anthropic (Claude) | ✅ Yes | ✅ Yes | - | - | - |
| OpenAI | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Google (Gemini) | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Azure OpenAI | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| AWS Bedrock | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🔴 High |
| Mistral | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| Cohere | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| Groq | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Together AI | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| Perplexity | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| OpenRouter | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Custom OpenAI API | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Provider abstraction | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Model versioning | ✅ Yes | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |

**Recommendations:**

1. **Implement Next** (P0):
   - Provider abstraction layer (`src/provider.h`)
   - OpenAI API support (most requested)
   - Custom OpenAI-compatible endpoints (Ollama, LM Studio, etc.)
   - Model selection/versioning system

2. **Future Enhancements** (P1):
   - Google Gemini support
   - Azure OpenAI support
   - Mistral, Cohere, Groq support
   - Provider auto-detection from config

3. **Technical Approach**:
   ```c
   /* Provider abstraction */
   typedef struct Provider {
       const char* name;
       int (*send_request)(const char* prompt, char** response);
       int (*stream_request)(const char* prompt, StreamCallback callback);
       void (*cleanup)(void);
   } Provider;

   /* Implementations */
   Provider anthropic_provider;
   Provider openai_provider;
   Provider custom_provider;
   ```

---

### Category 3: Configuration & Settings

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| JSONC configs | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Hierarchical configs | ✅ 6 levels | ⚠️ Env only | 🟢 High | 🟢 High | 🟡 Medium |
| Project configs | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Global user config | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Config merging | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Schema validation | ✅ Zod | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| Environment expansion | ✅ Yes | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |
| Agent customization | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Permission rulesets | ✅ Yes | ⚠️ Basic | 🟢 High | 🟢 High | 🟡 Medium |
| Custom commands | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |

**Recommendations:**

1. **Implement Next** (P0):
   - JSONC config parser (use cJSON with comment stripping)
   - Configuration hierarchy:
     ```
     1. ~/.codeosx/config.json (global)
     2. ./.codeosx.json (project)
     3. Environment variables (override)
     ```
   - Agent configuration (prompts, temperature, tools)
   - Permission rulesets (wildcard pattern matching)

2. **Future Enhancements** (P1):
   - Config merging with array concatenation
   - Schema validation (basic key/type checking)
   - Custom command definitions

3. **File Structure**:
   ```json
   {
     "model": "claude-sonnet-4-5-20250929",
     "max_tokens": 4096,
     "agents": {
       "build": {
         "prompt": "custom_prompts/build_agent.md",
         "tools": ["read_file", "write_file", "edit_file", "bash"],
         "temperature": 0.7
       }
     },
     "permissions": {
       "bash": {
         "allow": ["git *", "npm *", "make *"],
         "deny": ["rm -rf /", "sudo *"]
       }
     }
   }
   ```

---

### Category 4: Tool System

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| **Core Tools** |
| read | ✅ Yes | ✅ read_file | - | - | - |
| write | ✅ Yes | ✅ write_file | - | - | - |
| edit | ✅ Multi-edit | ✅ Single edit | 🟢 High | 🟢 High | 🟡 Medium |
| glob | ✅ Yes | ✅ find_files | - | - | - |
| grep | ✅ Yes | ✅ grep | - | - | - |
| bash | ✅ Yes | ✅ bash | - | - | - |
| **Advanced Tools** |
| codesearch | ✅ Semantic | ❌ No | 🟡 Medium | 🟡 Medium | 🔴 High |
| lsp | ✅ Full LSP | ❌ No | 🟡 Medium | 🟡 Medium | 🔴 High |
| task | ✅ Subagent | ✅ explore | 🟢 High | 🟢 High | 🟡 Medium |
| todoread/write | ✅ Yes | ✅ Yes | - | - | - |
| question | ✅ Yes | ✅ ask_user | - | - | - |
| webfetch | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| websearch | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🔴 High |
| skill | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🟡 Medium |
| batch | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| **Tool Features** |
| Tool truncation | ✅ Auto | ❌ No | 🟢 High | 🟡 Medium | 🟢 Low |
| Context limits | ✅ Smart | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟡 Medium |
| Error recovery | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |
| Plugin tools | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |

**Recommendations:**

1. **Implement Next** (P0):
   - Multi-edit support in edit_file tool
   - webfetch tool (HTTP GET with HTML parsing)
   - Tool output truncation (50KB limit)
   - Improved error messages

2. **Future Enhancements** (P1):
   - websearch tool (integrate with search API)
   - batch tool (execute multiple operations)
   - skill system (predefined workflows)
   - LSP integration (simplified version)

3. **Technical Approach for webfetch**:
   ```c
   /* webfetch tool - fetch and parse web content */
   int tool_webfetch(const char* url, const char* prompt, char** output) {
       char* html = NULL;
       char* markdown = NULL;

       /* Fetch URL via HTTP */
       if (http_get(url, &html) != 0) {
           return -1;
       }

       /* Convert HTML to markdown (simple parser) */
       html_to_markdown(html, &markdown);

       /* Process with prompt if provided */
       if (prompt) {
           /* Could use Claude to analyze content */
           analyze_content(markdown, prompt, output);
       } else {
           *output = markdown;
       }

       free(html);
       return 0;
   }
   ```

---

### Category 5: Session Management

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| SQLite persistence | ✅ Yes | ✅ Yes | - | - | - |
| Session CRUD | ✅ Yes | ✅ Yes | - | - | - |
| Session sharing | ✅ URLs | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Session export | ✅ JSON | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Session import | ✅ URLs/files | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Session forking | ✅ Yes | ✅ Yes | - | - | - |
| Session history | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |
| Session metadata | ✅ Rich | ⚠️ Basic | 🟢 High | 🟡 Medium | 🟢 Low |
| Session compaction | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| Parent-child links | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟢 Low |
| Session search | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Auto-save | ✅ Yes | ✅ Yes | - | - | - |

**Recommendations:**

1. **Implement Next** (P0):
   - Session export to JSON file
   - Session import from file
   - Enhanced session listing (show metadata)
   - Parent-child session relationships

2. **Future Enhancements** (P1):
   - Session sharing via upload service
   - Session compaction (remove old messages)
   - Session search by content
   - Session tagging/categorization

3. **Export Format**:
   ```json
   {
     "version": "1.0",
     "session_id": "abc123",
     "created_at": "2026-01-16T12:00:00Z",
     "agent": "build",
     "messages": [
       {
         "role": "user",
         "content": "Create a hello world program"
       },
       {
         "role": "assistant",
         "content": "I'll create that for you.",
         "tool_calls": [...]
       }
     ]
   }
   ```

---

### Category 6: Git Integration

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| Git detection | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Git status | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Git diff | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟢 Low |
| Git commit | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Git branch | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟢 Low |
| GitHub integration | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| PR management | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| PR checkout | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🟡 Medium |
| Issue tracking | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| Worktree detection | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |

**Recommendations:**

1. **Implement Next** (P0):
   - Git repository detection (check for .git directory)
   - Git status command execution
   - Git diff for context
   - Git commit creation (with Co-Authored-By)

2. **Future Enhancements** (P1):
   - GitHub API integration (PRs, issues)
   - PR checkout and analysis
   - Branch management
   - Worktree boundary detection

3. **Technical Approach**:
   ```c
   /* Git integration via shell commands */
   int git_detect_repo(const char* path) {
       char cmd[512];
       snprintf(cmd, sizeof(cmd), "git -C \"%s\" rev-parse --git-dir", path);
       return bash_execute(cmd, NULL, 0) == 0;
   }

   int git_status(char** output) {
       return bash_execute("git status --porcelain", output, 0);
   }

   int git_commit(const char* message) {
       char cmd[1024];
       snprintf(cmd, sizeof(cmd),
                "git commit -m \"%s\n\nCo-Authored-By: Claude Sonnet 4.5 <noreply@anthropic.com>\"",
                message);
       return bash_execute(cmd, NULL, 0);
   }
   ```

---

### Category 7: Advanced Features

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| **Protocol Support** |
| MCP (Model Context Protocol) | ✅ Full v1 | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| LSP (Language Server) | ✅ Full | ❌ No | 🟡 Medium | 🟡 Medium | 🔴 High |
| SSE (Server-Sent Events) | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| WebSocket | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| **Server Features** |
| HTTP server | ✅ Hono | ❌ No | 🟢 High | 🟡 Medium | 🔴 High |
| REST API | ✅ Full | ❌ No | 🟢 High | 🟡 Medium | 🔴 High |
| mDNS discovery | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| Auth middleware | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟡 Medium |
| **Extensibility** |
| Plugin system | ✅ NPM | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| Custom tools | ✅ JS/TS | ❌ No | 🟡 Medium | 🟡 Medium | 🔴 High |
| Custom auth | ✅ Plugins | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |
| **Other** |
| Stats tracking | ✅ Yes | ❌ No | 🟢 High | 🟢 Low | 🟢 Low |
| Upgrade system | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Remote attachment | ✅ Yes | ❌ No | 🟡 Medium | 🟢 Low | 🔴 High |

**Recommendations:**

1. **Implement Next** (P0):
   - SSE (Server-Sent Events) for streaming
   - Basic stats tracking (API calls, tokens, costs)
   - Simple upgrade checker

2. **Future Enhancements** (P1):
   - HTTP server mode (headless operation)
   - Basic REST API for remote control
   - Plugin system (shared library .so/.dylib)

3. **Not Feasible in C89**:
   - Full MCP v1 client (too complex for C89)
   - Full LSP client (requires JSON-RPC, too complex)
   - NPM-based plugins (requires Node.js)
   - mDNS discovery (complex networking)

4. **Technical Approach for SSE**:
   ```c
   /* Server-Sent Events parser */
   typedef struct SSEEvent {
       char* event;
       char* data;
       char* id;
   } SSEEvent;

   int sse_parse_stream(const char* stream, SSEEvent** events, int* count) {
       /* Parse SSE format:
        * event: message_start
        * data: {"type": "message_start"}
        *
        * event: content_block_delta
        * data: {"type": "content_block_delta", "delta": {"text": "Hello"}}
        */
       *count = 0;
       /* Implementation */
       return 0;
   }
   ```

---

### Category 8: Permission System

| Feature | OpenCode | CodeOSX | Feasibility | Priority | Complexity |
|---------|----------|---------|-------------|----------|------------|
| Wildcard patterns | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Allow/deny rules | ✅ Yes | ⚠️ Basic | 🟢 High | 🟢 High | 🟢 Low |
| Per-tool permissions | ✅ Yes | ⚠️ bash only | 🟢 High | 🟢 High | 🟡 Medium |
| Session permissions | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟡 Medium |
| Approval tracking | ✅ Yes | ❌ No | 🟢 High | 🟡 Medium | 🟢 Low |
| Config-based rules | ✅ Yes | ❌ No | 🟢 High | 🟢 High | 🟡 Medium |
| Dangerous command blocking | ✅ Yes | ✅ Yes | - | - | - |

**Recommendations:**

1. **Implement Next** (P0):
   - Wildcard pattern matching for permissions
   ```c
   int permission_match(const char* pattern, const char* command) {
       /* Match patterns like:
        * "git *" matches "git status", "git commit", etc.
        * "npm install *" matches "npm install lodash", etc.
        * "rm -rf /" matches exactly
        */
   }
   ```
   - Allow/deny rulesets in config
   - Per-tool permission checking
   - Approval tracking in session

2. **Config Format**:
   ```json
   {
     "permissions": {
       "bash": {
         "allow": [
           "git *",
           "npm *",
           "make *",
           "python *.py",
           "node *.js"
         ],
         "deny": [
           "rm -rf /",
           "sudo *",
           "chmod 777 *",
           "dd if=*"
         ],
         "require_approval": [
           "rm -rf *",
           "git push --force"
         ]
       },
       "write_file": {
         "deny": [
           "*.env",
           "*credentials*"
         ]
       }
     }
   }
   ```

---

## Implementation Priority Matrix

### P0: Critical for Basic Feature Parity (Weeks 1-4)

1. **Streaming Responses** (Week 1)
   - SSE parsing for Claude streaming API
   - Incremental display in terminal
   - Complexity: Medium

2. **Configuration System** (Week 1-2)
   - JSONC config parser
   - Hierarchical config loading
   - Agent customization
   - Complexity: Medium

3. **Multi-Provider Support** (Week 2-3)
   - Provider abstraction layer
   - OpenAI API implementation
   - Custom endpoint support
   - Complexity: Medium

4. **Enhanced Permissions** (Week 3)
   - Wildcard pattern matching
   - Config-based rulesets
   - Per-tool permissions
   - Complexity: Medium

5. **Session Export/Import** (Week 3)
   - JSON export format
   - File-based import
   - Complexity: Low

6. **Git Integration** (Week 4)
   - Repository detection
   - Status, diff, commit
   - Complexity: Low

7. **Tool Improvements** (Week 4)
   - Multi-edit support
   - webfetch tool
   - Output truncation
   - Complexity: Medium

### P1: Important for Full Feature Parity (Weeks 5-8)

8. **Enhanced UI** (Week 5)
   - Command palette (ncurses)
   - Theme system
   - Improved syntax highlighting
   - Complexity: Medium

9. **Stats & Tracking** (Week 5)
   - API usage statistics
   - Token counting
   - Cost estimation
   - Complexity: Low

10. **Advanced Session Features** (Week 6)
    - Session compaction
    - Session search
    - Parent-child links
    - Complexity: Medium

11. **Additional Tools** (Week 6-7)
    - websearch (API integration)
    - batch operations
    - Complexity: High

12. **HTTP Server Mode** (Week 7-8)
    - Basic HTTP server
    - REST API endpoints
    - Complexity: High

### P2: Nice-to-Have Features (Weeks 9-12)

13. **Plugin System** (Week 9-10)
    - Shared library loading
    - Plugin API
    - Complexity: High

14. **Simplified LSP** (Week 10-11)
    - Basic symbol lookup
    - Definition jumping
    - Complexity: Very High

15. **GitHub Integration** (Week 11-12)
    - PR management
    - Issue tracking
    - Complexity: Very High

---

## Technical Implementation Guide

### 1. Streaming Responses (SSE)

**Current**: Blocking HTTP requests
**Target**: Server-Sent Events streaming

**Implementation**:
```c
/* src/http_stream.c */
typedef void (*StreamCallback)(const char* chunk, void* user_data);

int http_post_stream(const char* url, const char* headers,
                     const char* body, StreamCallback callback,
                     void* user_data) {
    /* Open connection */
    /* Send request */
    /* Read chunks until complete */
    /* Parse SSE format */
    /* Call callback for each event */
    return 0;
}

/* Usage in agent */
void stream_callback(const char* chunk, void* user_data) {
    /* Parse JSON delta */
    /* Extract text */
    /* Print to terminal */
    fflush(stdout);
}

http_post_stream(url, headers, body, stream_callback, NULL);
```

**Estimated LOC**: 500
**Dependencies**: None
**Complexity**: Medium

---

### 2. Configuration System

**Current**: Environment variables only
**Target**: JSONC configs with hierarchy

**Implementation**:
```c
/* src/config_v2.c */
typedef struct Config {
    char* model;
    int max_tokens;
    AgentConfig agents[3];
    PermissionRuleset permissions;
} Config;

Config* config_load_hierarchy(void) {
    Config* config = config_new();

    /* Load in priority order */
    config_merge(config, "~/.codeosx/config.json");      /* Global */
    config_merge(config, "./.codeosx.json");             /* Project */
    config_merge_env(config);                             /* Env vars */

    return config;
}

int config_parse_jsonc(const char* path, Config* config) {
    /* Read file */
    /* Strip comments */
    /* Parse JSON with cJSON */
    /* Merge into config */
    return 0;
}
```

**Estimated LOC**: 800
**Dependencies**: cJSON (already included)
**Complexity**: Medium

---

### 3. Multi-Provider Support

**Current**: Anthropic only
**Target**: OpenAI, custom endpoints

**Implementation**:
```c
/* src/provider.h */
typedef struct Provider {
    const char* name;
    int (*init)(const char* api_key);
    int (*send)(const char* prompt, char** response);
    int (*stream)(const char* prompt, StreamCallback cb, void* data);
    void (*cleanup)(void);
} Provider;

/* src/providers/ */
/* - anthropic.c */
/* - openai.c */
/* - custom.c */

/* Provider registry */
Provider* provider_get(const char* name) {
    if (strcmp(name, "anthropic") == 0) return &anthropic_provider;
    if (strcmp(name, "openai") == 0) return &openai_provider;
    if (strcmp(name, "custom") == 0) return &custom_provider;
    return NULL;
}
```

**Estimated LOC**: 1200 (400 per provider)
**Dependencies**: HTTP/TLS (already implemented)
**Complexity**: Medium

---

### 4. Git Integration

**Current**: None
**Target**: Status, diff, commit

**Implementation**:
```c
/* src/git.c */
int git_detect(const char* path, char** git_dir) {
    /* Execute: git rev-parse --git-dir */
    /* Return 0 if found, -1 if not */
}

int git_status(char** output) {
    /* Execute: git status --porcelain */
    /* Parse output */
    /* Return structured data */
}

int git_diff(char** output) {
    /* Execute: git diff */
    /* Return diff text */
}

int git_commit(const char* message, const char* files[]) {
    /* Execute: git add <files> */
    /* Execute: git commit -m <message> */
    /* Add Co-Authored-By line */
}
```

**Estimated LOC**: 400
**Dependencies**: bash tool (already implemented)
**Complexity**: Low

---

### 5. Enhanced Permissions

**Current**: Hardcoded dangerous commands
**Target**: Config-based wildcard rules

**Implementation**:
```c
/* src/permission.c */
typedef struct PermissionRule {
    char* pattern;
    int allow;  /* 1 = allow, 0 = deny */
} PermissionRule;

typedef struct PermissionRuleset {
    PermissionRule* rules;
    int count;
} PermissionRuleset;

int permission_check(const char* tool, const char* command,
                     const PermissionRuleset* ruleset) {
    /* Check each rule in order */
    for (int i = 0; i < ruleset->count; i++) {
        if (permission_match(ruleset->rules[i].pattern, command)) {
            return ruleset->rules[i].allow;
        }
    }
    /* Default: ask user */
    return permission_ask_user(tool, command);
}

int permission_match(const char* pattern, const char* command) {
    /* Simple wildcard matching */
    /* "git *" matches "git status", "git commit", etc. */
    /* "npm install *" matches "npm install lodash", etc. */
}
```

**Estimated LOC**: 300
**Dependencies**: config system
**Complexity**: Medium

---

## Testing Strategy

### Compatibility Testing

Test on multiple platforms:
- macOS Sequoia (ARM64) - Development
- macOS Catalina (x86_64) - Modern Intel
- Mac OS X 10.7 Lion (x86_64) - Vintage target
- Mac OS X 10.4 Tiger (PPC) - Stretch goal

### Feature Testing

For each new feature:
1. Unit tests in tests/
2. Integration tests (manual)
3. Regression tests (existing features)
4. Performance benchmarks

### C89 Compliance

Every commit must pass:
```bash
gcc -std=gnu89 -pedantic -Wall -Wextra -Werror src/*.c
```

---

## Success Metrics

### Quantitative Goals

- **Feature Coverage**: 80% of OpenCode core features
- **Tool Coverage**: 20+ tools (vs 11 current)
- **Provider Coverage**: 3+ providers (Anthropic, OpenAI, custom)
- **Binary Size**: < 2MB (current: 1.2MB)
- **Compilation**: Zero warnings on GCC 2.95+

### Qualitative Goals

- **User Experience**: Comparable to OpenCode CLI
- **Performance**: < 5MB memory usage
- **Reliability**: 99% uptime for core features
- **Documentation**: Complete for all features

---

## Risk Assessment

### High Risk

1. **C89 Complexity**: Some features may be too complex for C89
   - Mitigation: Start with simplest implementation

2. **Binary Size**: Adding features increases size
   - Mitigation: Monitor size, use compression, optimize

3. **Maintenance**: More features = more maintenance
   - Mitigation: Comprehensive tests, clear documentation

### Medium Risk

1. **API Changes**: Provider APIs may change
   - Mitigation: Version detection, graceful fallbacks

2. **Platform Compatibility**: Vintage Mac OS X support
   - Mitigation: Test on multiple platforms, use POSIX

### Low Risk

1. **Performance**: C89 should be fast enough
   - Mitigation: Profile and optimize if needed

---

## Next Steps

1. **Review this document** with project stakeholders
2. **Prioritize features** based on user feedback
3. **Create detailed implementation plan** for P0 features
4. **Begin implementation** starting with Week 1 features
5. **Update PROGRESS.md** after each session
6. **Test thoroughly** on vintage hardware when available

---

## Appendix: Feature Comparison Table

| Category | OpenCode | CodeOSX Current | CodeOSX Target | Gap |
|----------|----------|-----------------|----------------|-----|
| **Commands** | 15 | 8 | 13 | 5 |
| **Tools** | 26 | 11 | 20 | 9 |
| **Providers** | 17 | 1 | 3 | 2 |
| **Agents** | 3 | 3 | 3 | 0 |
| **Config Levels** | 6 | 1 | 3 | 2 |
| **Session Features** | 12 | 6 | 10 | 4 |
| **LOC (excluding deps)** | ~50k | 9.4k | ~20k | 10.6k |

---

## Document Maintenance

- **Owner**: CodeOSX Development Team
- **Review Frequency**: After each major feature implementation
- **Last Updated**: January 16, 2026
- **Next Review**: After P0 implementation (Week 4)

---

*This document is a living roadmap and will be updated as features are implemented and priorities change.*
