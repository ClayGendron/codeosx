#!/bin/bash
# verify_ui.sh - Comprehensive verification of ask_user UI fixes

set -e  # Exit on error

echo "========================================================"
echo "Ask User UI Verification Suite"
echo "========================================================"
echo ""

# Colors
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Get terminal size
COLS=$(tput cols)
LINES=$(tput lines)

echo -e "${BLUE}Terminal Configuration:${NC}"
echo "  Size: ${COLS}x${LINES}"
echo "  Type: $TERM"
echo ""

# Check prerequisites
echo -e "${BLUE}Checking Prerequisites...${NC}"

if [ ! -f "build/codeosx" ]; then
    echo -e "${RED}✗ build/codeosx not found${NC}"
    echo "  Run: make"
    exit 1
fi
echo -e "${GREEN}✓ build/codeosx exists${NC}"

if [ ! -f "build/test_ui_static" ]; then
    echo -e "${RED}✗ build/test_ui_static not found${NC}"
    echo "  Run: gcc -std=gnu89 -Wall -Wextra -O2 -I./src -o build/test_ui_static tests/test_ui_static.c src/tools/ask_user_ui.o src/terminal.o src/cJSON.o -lm"
    exit 1
fi
echo -e "${GREEN}✓ build/test_ui_static exists${NC}"

if [ ! -f "build/test_ask_user_ui" ]; then
    echo -e "${RED}✗ build/test_ask_user_ui not found${NC}"
    echo "  Run: gcc -std=gnu89 -Wall -Wextra -O2 -I./src -o build/test_ask_user_ui tests/test_ask_user_ui.c src/tools/ask_user_ui.o src/terminal.o src/cJSON.o -lm"
    exit 1
fi
echo -e "${GREEN}✓ build/test_ask_user_ui exists${NC}"

echo ""

# Terminal size check
echo -e "${BLUE}Terminal Size Validation:${NC}"

if [ "$COLS" -lt 60 ]; then
    echo -e "${RED}✗ Terminal too narrow ($COLS cols, need 60+)${NC}"
    echo "  Please widen your terminal window"
    exit 1
fi
echo -e "${GREEN}✓ Width OK ($COLS cols)${NC}"

if [ "$LINES" -lt 20 ]; then
    echo -e "${RED}✗ Terminal too short ($LINES lines, need 20+)${NC}"
    echo "  Please increase terminal height"
    exit 1
fi
echo -e "${GREEN}✓ Height OK ($LINES lines)${NC}"

echo ""

# Test 1: Static render
echo "========================================================"
echo -e "${YELLOW}Test 1: Static Rendering${NC}"
echo "========================================================"
echo ""
echo "This test renders the UI once without interaction."
echo "Check for:"
echo "  - Question header appears ONCE"
echo "  - Options aligned vertically"
echo "  - No overlapping text"
echo "  - Descriptions fit within terminal width"
echo ""
read -p "Press Enter to run test..."
echo ""

./build/test_ui_static

echo ""
echo -e "${BLUE}Did the static render look correct? (y/n)${NC}"
read -r STATIC_OK
echo ""

# Test 2: Interactive render
echo "========================================================"
echo -e "${YELLOW}Test 2: Interactive Rendering${NC}"
echo "========================================================"
echo ""
echo "This test shows the full interactive UI."
echo ""
echo "Instructions:"
echo "  1. Use arrow keys (↑↓) to navigate"
echo "  2. Watch for clean re-renders (no duplication)"
echo "  3. For multi-select: press Space to toggle"
echo "  4. Press Enter to advance questions"
echo "  5. Press Esc to cancel"
echo ""
echo "What to verify:"
echo "  - Screen clears properly when navigating"
echo "  - Cursor moves smoothly between options"
echo "  - No flickering or text artifacts"
echo "  - UI stays within terminal bounds"
echo ""
read -p "Press Enter to run test..."
echo ""

./build/test_ask_user_ui

echo ""
echo -e "${BLUE}Did the interactive UI work correctly? (y/n)${NC}"
read -r INTERACTIVE_OK
echo ""

# Summary
echo "========================================================"
echo -e "${YELLOW}Verification Summary${NC}"
echo "========================================================"
echo ""

if [ "$STATIC_OK" = "y" ] && [ "$INTERACTIVE_OK" = "y" ]; then
    echo -e "${GREEN}✓ All tests passed!${NC}"
    echo ""
    echo "The ask_user UI is working correctly."
    echo ""
    echo "Next steps:"
    echo "  1. Test with real Claude: ./build/codeosx"
    echo "  2. Ask Claude to ask you questions"
    echo "  3. Verify UI appears inline below Claude's messages"
    echo ""
elif [ "$STATIC_OK" != "y" ]; then
    echo -e "${RED}✗ Static rendering has issues${NC}"
    echo ""
    echo "Possible problems:"
    echo "  - Text wrapping incorrectly"
    echo "  - Multiple question headers visible"
    echo "  - Descriptions too long"
    echo ""
    echo "Check: tests/UI_FIXES_SUMMARY.md for details"
    echo ""
elif [ "$INTERACTIVE_OK" != "y" ]; then
    echo -e "${RED}✗ Interactive rendering has issues${NC}"
    echo ""
    echo "Possible problems:"
    echo "  - Screen not clearing properly"
    echo "  - Cursor not moving smoothly"
    echo "  - Text artifacts when navigating"
    echo ""
    echo "Check: tests/UI_FIXES_SUMMARY.md for details"
    echo ""
fi

# Additional info
echo "========================================================"
echo "Documentation:"
echo "  tests/TESTING_ASK_USER.md    - Full testing guide"
echo "  tests/UI_FIXES_SUMMARY.md    - Technical details"
echo ""
echo "Test scripts:"
echo "  ./tests/verify_ui.sh         - This script"
echo "  ./tests/test_ui_render.sh    - Quick render test"
echo "  ./tests/test_ui_sizes.sh     - Size testing"
echo "========================================================"
