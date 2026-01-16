#!/bin/bash
# test_ui_sizes.sh - Test ask_user UI at different terminal sizes

echo "=================================="
echo "Terminal Size Testing"
echo "=================================="
echo ""

# Get current terminal size
ORIG_COLS=$(tput cols)
ORIG_LINES=$(tput lines)

echo "Original terminal size: ${ORIG_COLS}x${ORIG_LINES}"
echo ""

# Test 1: Static render at current size
echo "Test 1: Static render at current size"
echo "--------------------------------------"
./build/test_ui_static
echo ""

# Instructions for manual testing
echo "=================================="
echo "Manual Resize Testing"
echo "=================================="
echo ""
echo "To test at different sizes:"
echo "  1. Resize your terminal window"
echo "  2. Run: ./build/test_ui_static"
echo "  3. Verify rendering fits within window"
echo ""
echo "Recommended test sizes:"
echo "  - 80x24 (standard)"
echo "  - 120x30 (wide)"
echo "  - 60x20 (narrow, minimum)"
echo "  - 200x40 (very wide)"
echo ""
echo "Common issues to check for:"
echo "  - Text wrapping to next line unexpectedly"
echo "  - Question header appearing multiple times"
echo "  - Descriptions being cut off"
echo "  - UI elements overlapping"
echo "  - Instructions wrapping awkwardly"
echo ""
echo "To get terminal size: echo \"cols=\$(tput cols) lines=\$(tput lines)\""
