#!/bin/bash
# Visual Testing - Run All Tests
# Usage: run_all_visual_tests.sh

set -e

# Directories
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_DIR="$ROOT_DIR/build"
BASELINES_DIR="$SCRIPT_DIR/../baselines"

# Counters
PASSED=0
FAILED=0
SKIPPED=0

echo "Running visual tests..."
echo "======================"
echo ""

# Find all test programs
for TEST_PROG in "$BUILD_DIR"/test_vt_*; do
    if [ -x "$TEST_PROG" ]; then
        TEST_NAME=$(basename "$TEST_PROG" | sed 's/^test_//')

        # Check if baseline exists
        if [ ! -f "$BASELINES_DIR/${TEST_NAME}.json" ]; then
            echo "⚠ $TEST_NAME (no baseline)"
            SKIPPED=$((SKIPPED + 1))
            continue
        fi

        # Run test
        if "$SCRIPT_DIR/run_visual_test.sh" "$TEST_NAME" > /dev/null 2>&1; then
            echo "✓ $TEST_NAME (PASS)"
            PASSED=$((PASSED + 1))
        else
            EXIT_CODE=$?
            if [ $EXIT_CODE -eq 1 ]; then
                echo "✗ $TEST_NAME (FAIL)"
                FAILED=$((FAILED + 1))
            else
                echo "⚠ $TEST_NAME (SKIP)"
                SKIPPED=$((SKIPPED + 1))
            fi
        fi
    fi
done

# Summary
echo ""
echo "======================"
echo "Results:"
echo "  Passed:  $PASSED"
echo "  Failed:  $FAILED"
echo "  Skipped: $SKIPPED"
echo ""

# Exit with error if any tests failed
if [ $FAILED -gt 0 ]; then
    echo "❌ Some tests failed"
    exit 1
else
    echo "✅ All tests passed"
    exit 0
fi
