#!/bin/sh
# Offline test suite: no network access or API key needed.
set -e
cd "$(dirname "$0")/.."
python3 tests/e2e.py "${1:-build/codeosx}"
