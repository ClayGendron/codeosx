#!/bin/bash
#
# package_codeosx.sh - Create a deployable source package for CodeOSX
#
# This script creates a tarball with source code that can be compiled
# on any Mac OS X version (10.0 through current macOS).
#
# Usage:
#   ./scripts/package_codeosx.sh
#
# Output:
#   dist/codeosx-VERSION.tar.gz

set -e

VERSION="${CODEOSX_VERSION:-1.0.0}"
PACKAGE_NAME="codeosx-${VERSION}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
DIST_DIR="${PROJECT_DIR}/dist"

echo "========================================"
echo "CodeOSX Packager"
echo "========================================"
echo ""
echo "Creating package: ${PACKAGE_NAME}"
echo ""

# Create dist directory
mkdir -p "${DIST_DIR}/${PACKAGE_NAME}"

# Copy C source files (excluding object files)
echo "Copying source files..."
mkdir -p "${DIST_DIR}/${PACKAGE_NAME}/src"
cd "${PROJECT_DIR}/src"
find . -name "*.c" -o -name "*.h" | while read f; do
    dir=$(dirname "$f")
    mkdir -p "${DIST_DIR}/${PACKAGE_NAME}/src/$dir"
    cp "$f" "${DIST_DIR}/${PACKAGE_NAME}/src/$dir/"
done
cd "${PROJECT_DIR}"

# Copy Makefile
cp "${PROJECT_DIR}/Makefile" "${DIST_DIR}/${PACKAGE_NAME}/"

# Copy build script
mkdir -p "${DIST_DIR}/${PACKAGE_NAME}/scripts"
cp "${PROJECT_DIR}/scripts/build_codeosx.sh" "${DIST_DIR}/${PACKAGE_NAME}/scripts/"

# Copy documentation
for doc in README.md BUILDING.md; do
    if [ -f "${PROJECT_DIR}/${doc}" ]; then
        cp "${PROJECT_DIR}/${doc}" "${DIST_DIR}/${PACKAGE_NAME}/"
    fi
done

# Create install instructions
cat > "${DIST_DIR}/${PACKAGE_NAME}/INSTALL.txt" << 'EOF'
CodeOSX Installation Instructions
=================================

REQUIREMENTS
------------
- Mac OS X 10.0+ (through current macOS)
- Xcode or Command Line Tools (for gcc/clang)
- About 10MB free disk space

INSTALLATION
------------

1. Extract the package:

   tar -xzvf codeosx-1.0.0.tar.gz
   cd codeosx-1.0.0

2. Build:

   ./scripts/build_codeosx.sh

   Or manually:

   make clean
   make

3. Set your API key:

   export ANTHROPIC_API_KEY="sk-your-key-here"

4. Run:

   ./codeosx

   Or install system-wide:

   sudo cp codeosx /usr/local/bin/


TROUBLESHOOTING
---------------

If the build fails:
- Ensure Xcode or Command Line Tools are installed
- Run: xcode-select --install
- Check compiler: which gcc || which clang

If you get SSL/TLS errors at runtime:
- CodeOSX uses BearSSL with embedded CA certificates
- It should work out of the box

For more help, see BUILDING.md

EOF

# Create tarball
echo "Creating tarball..."
cd "${DIST_DIR}"
tar -czvf "${PACKAGE_NAME}.tar.gz" "${PACKAGE_NAME}"

# Clean up expanded directory
rm -rf "${PACKAGE_NAME}"

echo ""
echo "========================================"
echo "Package created successfully!"
echo ""
echo "Output: ${DIST_DIR}/${PACKAGE_NAME}.tar.gz"
echo ""
echo "To deploy to Lion:"
echo "  1. Copy the tarball to your Lion machine"
echo "  2. Extract: tar -xzvf ${PACKAGE_NAME}.tar.gz"
echo "  3. Build: ./scripts/build_codeosx.sh"
echo "  4. Set ANTHROPIC_API_KEY environment variable"
echo "  5. Run: ./codeosx"
echo "========================================"
