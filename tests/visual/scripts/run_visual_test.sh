#!/bin/bash
# Visual Testing - Run Single Test
# Usage: run_visual_test.sh <test_name>

set -e

TEST_NAME="$1"
if [ -z "$TEST_NAME" ]; then
    echo "Usage: $0 <test_name>"
    exit 1
fi

# Directories
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
BASELINES_DIR="$SCRIPT_DIR/../baselines"
REPORTS_DIR="$SCRIPT_DIR/../reports"
TMP_DIR="/tmp/codeosx_visual_test_$$"

# Create temp directory
mkdir -p "$TMP_DIR"
mkdir -p "$REPORTS_DIR"

# Cleanup on exit
cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

# Check if test program exists
TEST_PROGRAM="$BUILD_DIR/test_${TEST_NAME}"
if [ ! -x "$TEST_PROGRAM" ]; then
    echo "Error: Test program not found: $TEST_PROGRAM"
    exit 1
fi

# Capture current output
echo "Running test: $TEST_NAME"
script -q "$TMP_DIR/capture.txt" "$TEST_PROGRAM" > /dev/null 2>&1 || true

# Parse ANSI output to JSON
"$BUILD_DIR/vt_parse" "$TMP_DIR/capture.txt" > "$TMP_DIR/state.json"

# Compare with baseline if it exists
BASELINE_FILE="$BASELINES_DIR/${TEST_NAME}.json"
if [ -f "$BASELINE_FILE" ]; then
    echo "Comparing with baseline..."

    if "$BUILD_DIR/vt_compare" "$BASELINE_FILE" "$TMP_DIR/state.json" > "$TMP_DIR/diff.txt"; then
        echo "✓ PASS: Output matches baseline"
        STATUS="PASS"
    else
        echo "✗ FAIL: Output differs from baseline"
        cat "$TMP_DIR/diff.txt"
        STATUS="FAIL"
    fi
else
    echo "⚠ No baseline found - test skipped"
    STATUS="SKIP"
fi

# Generate report
"$BUILD_DIR/vt_report" "$TEST_NAME" --format json > "$REPORTS_DIR/${TEST_NAME}.json"

# Return exit code
if [ "$STATUS" = "PASS" ]; then
    exit 0
elif [ "$STATUS" = "FAIL" ]; then
    exit 1
else
    exit 2
fi
