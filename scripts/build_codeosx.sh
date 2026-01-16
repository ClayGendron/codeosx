#!/bin/bash
#
# build_codeosx.sh - Build CodeOSX
#
# This script compiles the CodeOSX C implementation.
# Works on Mac OS X 10.0 through current macOS.
# No external dependencies required - BearSSL is included.
#
# Usage:
#   ./scripts/build_codeosx.sh
#
# After completion:
#   export ANTHROPIC_API_KEY="your-key"
#   ./codeosx

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"

echo "========================================"
echo "CodeOSX Build Script"
echo "========================================"
echo ""

cd "${PROJECT_DIR}"

# Check for compiler
echo "Checking for compiler..."
if command -v clang &> /dev/null; then
    CC="clang"
    echo "Found: clang"
elif command -v gcc &> /dev/null; then
    CC="gcc"
    echo "Found: gcc"
else
    echo "ERROR: No C compiler found."
    echo ""
    echo "Please install Xcode or Command Line Tools:"
    echo "  xcode-select --install"
    exit 1
fi

# Check for make
if ! command -v make &> /dev/null; then
    echo "ERROR: make not found."
    echo ""
    echo "Please install Xcode or Command Line Tools:"
    echo "  xcode-select --install"
    exit 1
fi
echo "Found: make"
echo ""

# Clean previous build
echo "Cleaning previous build..."
make clean 2>/dev/null || true

# Build
echo ""
echo "Building CodeOSX..."
echo "This may take a few minutes on older hardware."
echo ""

make CC="${CC}"

# Check result
if [ -f "./codeosx" ]; then
    echo ""
    echo "========================================"
    echo "Build successful!"
    echo "========================================"
    echo ""
    echo "Binary: ./codeosx"
    ls -lh ./codeosx
    echo ""
    echo "Next steps:"
    echo ""
    echo "  1. Set your API key:"
    echo "     export ANTHROPIC_API_KEY=\"sk-your-key-here\""
    echo ""
    echo "  2. Run CodeOSX:"
    echo "     ./codeosx"
    echo ""
    echo "  3. (Optional) Install system-wide:"
    echo "     sudo cp codeosx /usr/local/bin/"
    echo ""
else
    echo ""
    echo "ERROR: Build failed. Check the output above for errors."
    exit 1
fi
