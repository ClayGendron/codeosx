# LionCode

A Python 2.7 Claude CLI Agent for Mac OS X Lion.

```
LionCode
Claude CLI for Mac OS X Lion
```

## Overview

LionCode is a command-line interface for interacting with Claude AI, designed to run on vintage Mac OS X 10.7 Lion systems with Python 2.7. It features a ReAct (Reasoning and Acting) agent architecture with tool use capabilities.

## Features

- **ReAct Agent Loop** - Reasons about tasks and uses tools to accomplish them
- **Tool System** - File operations, shell commands, search, and task tracking
- **Python 2.7 Compatible** - Pure stdlib, no external dependencies
- **TLS 1.2 Support** - Build OpenSSL and Python from source on Lion

## Quick Start

### On a Modern Mac (Development)

```bash
# Set your API key
export ANTHROPIC_API_KEY="sk-your-key-here"

# Run directly
python -m lioncode.main

# Or install
pip install -e .
lioncode
```

### On Mac OS X Lion (Native)

Build OpenSSL and Python with TLS 1.2 support directly on Lion:

```bash
# Run the build script (requires Xcode/developer tools)
./scripts/build_on_lion.sh

# Set your API key
export ANTHROPIC_API_KEY="sk-your-key-here"

# Run LionCode
lioncode
```

## CLI Commands

| Command | Description |
|---------|-------------|
| `/help` | Show help |
| `/quit` | Exit |
| `/clear` | Clear conversation |
| `/history` | Show conversation history |
| `/tools` | List available tools |
| `/save <file>` | Save conversation |

## Available Tools

| Tool | Description |
|------|-------------|
| `read_file` | Read file contents |
| `write_file` | Write/create files |
| `list_directory` | List directory contents |
| `bash` | Execute shell commands |
| `grep` | Search file contents |
| `find_files` | Find files by pattern |
| `todos_read` | Read task list |
| `todos_write` | Update task list |

## Configuration

Environment variables:

| Variable | Description | Default |
|----------|-------------|---------|
| `ANTHROPIC_API_KEY` | Your API key | Required |
| `LION_CODE_API_HOST` | API hostname | api.anthropic.com |
| `LION_CODE_API_PORT` | API port | 443 |
| `LION_CODE_USE_HTTPS` | Use HTTPS | true |
| `LION_CODE_MODEL` | Claude model | claude-sonnet-4-5-20250929 |

## Command Line Options

```
lioncode [options]

Options:
  --version          Show version and exit
  --test-connection  Test API connection and exit
  --proxy HOST:PORT  Set API proxy
  --no-https         Disable HTTPS (for proxy mode)
```

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                        LionCode CLI                          │
├─────────────────────────────────────────────────────────────┤
│  CLI (REPL) → Agent (ReAct) → Tools → HTTP Client → API    │
└─────────────────────────────────────────────────────────────┘
```

## Project Structure

```
lioncode/
├── __init__.py
├── main.py           # Entry point
├── cli.py            # REPL interface
├── agent.py          # ReAct agent core
├── http_client.py    # Anthropic API client
├── config.py         # Configuration management
├── tools/
│   ├── registry.py   # Tool registry
│   ├── filesystem.py # File operations
│   ├── shell.py      # Bash commands
│   ├── search.py     # Grep/find
│   └── todos.py      # Task tracking
└── utils/
    └── formatting.py # Output formatting
```

## Building on Lion

LionCode can run natively on Mac OS X 10.7 Lion by building a modern OpenSSL and Python from source:

```bash
# The build script handles everything:
./scripts/build_on_lion.sh

# This will:
# 1. Download and compile OpenSSL 1.1.1w with TLS 1.2 support
# 2. Download and compile Python 2.7.18 linked against new OpenSSL
# 3. Install LionCode as the 'lioncode' command
```

Requirements for building:
- Xcode or Command Line Tools for Lion
- Internet connection (to download sources)
- About 500MB disk space for build

## Requirements

- Python 2.7.x
- No external dependencies (pure stdlib)
- For Lion: Xcode/developer tools to build from source

## License

MIT License
