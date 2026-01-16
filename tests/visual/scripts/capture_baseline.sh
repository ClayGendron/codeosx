#!/bin/bash
# Visual Testing - Capture Baseline
# Usage: capture_baseline.sh <test_name> OR capture_baseline.sh --all

set -e

# Directories
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
BASELINES_DIR="$SCRIPT_DIR/../baselines"

mkdir -p "$BASELINES_DIR"

capture_test() {
    local TEST_NAME="$1"
    local TEST_PROGRAM="$BUILD_DIR/test_${TEST_NAME}"
    local TMP_FILE="/tmp/codeosx_baseline_$$.txt"

    if [ ! -x "$TEST_PROGRAM" ]; then
        echo "Warning: Test program not found: $TEST_PROGRAM"
        return 1
    fi

    echo "Capturing baseline for: $TEST_NAME"

    # Run test and capture output
    script -q "$TMP_FILE" "$TEST_PROGRAM" > /dev/null 2>&1 || true

    # Parse to JSON
    "$BUILD_DIR/vt_parse" "$TMP_FILE" > "$BASELINES_DIR/${TEST_NAME}.json"

    rm -f "$TMP_FILE"
    echo "✓ Baseline captured: $BASELINES_DIR/${TEST_NAME}.json"
}

if [ "$1" = "--all" ]; then
    # Find all test programs
    echo "Capturing all baselines..."

    for TEST_PROG in "$BUILD_DIR"/test_vt_*; do
        if [ -x "$TEST_PROG" ]; then
            TEST_NAME=$(basename "$TEST_PROG" | sed 's/^test_//')
            capture_test "$TEST_NAME"
        fi
    done

    echo "Done capturing baselines"
else
    TEST_NAME="$1"
    if [ -z "$TEST_NAME" ]; then
        echo "Usage: $0 <test_name> OR $0 --all"
        exit 1
    fi

    capture_test "$TEST_NAME"
fi
