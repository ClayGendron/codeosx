#!/bin/bash
# test_ui_render.sh - Test ask_user UI rendering at different terminal sizes

echo "=================================="
echo "Ask User UI Rendering Tests"
echo "=================================="
echo ""

# Colors
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Get current terminal size
COLS=$(tput cols)
LINES=$(tput lines)

echo "Current terminal size: ${COLS}x${LINES}"
echo ""

# Test 1: Run with sample JSON
echo -e "${YELLOW}Test 1: Running with sample questions${NC}"
echo "Press Esc to skip through questions quickly"
echo ""
sleep 1

./build/test_ask_user_ui

# Test 2: Check terminal size handling
echo ""
echo -e "${YELLOW}Test 2: Terminal Size Checks${NC}"
echo ""

if [ "$COLS" -lt 60 ]; then
    echo -e "${RED}⚠ Terminal too narrow (${COLS} cols). UI requires at least 60 columns.${NC}"
else
    echo -e "${GREEN}✓ Terminal width OK (${COLS} cols)${NC}"
fi

if [ "$LINES" -lt 20 ]; then
    echo -e "${RED}⚠ Terminal too short (${LINES} lines). UI requires at least 20 lines.${NC}"
else
    echo -e "${GREEN}✓ Terminal height OK (${LINES} lines)${NC}"
fi

echo ""
echo "=================================="
echo "Rendering Tests Complete"
echo "=================================="
echo ""
echo "Expected behavior:"
echo "  - Question header should appear ONCE at the top"
echo "  - Options should be aligned vertically"
echo "  - No overlapping text"
echo "  - Descriptions should wrap or truncate if too long"
echo "  - Arrow cursor (❯) should be on the left"
echo "  - Selection indicator (←) should be on the right"
echo ""
echo "If you see multiple question headers or overlapping text,"
echo "there is a rendering bug that needs to be fixed."
