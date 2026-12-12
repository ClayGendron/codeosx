#!/bin/sh
# Offline test suite: no network access or API key needed (Python 3).
#   1. tests/e2e.py         agent, tools, HTTP, retries (plain JSON replies)
#   2. tests/test_stream.py the same suite with every reply sent as SSE
#                           (random splits), plus streaming-specific tests
set -e
cd "$(dirname "$0")/.."
BIN="${1:-build/codeosx}"
python3 tests/e2e.py "$BIN"
python3 tests/test_stream.py "$BIN"
