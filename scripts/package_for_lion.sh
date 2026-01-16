#!/bin/bash
# -*- coding: utf-8 -*-
#
# package_for_lion.sh - Create a deployable package for Mac OS X Lion
#
# This script creates a self-contained tarball that can be copied
# to a Mac OS X Lion machine and run directly.
#
# Usage:
#   ./scripts/package_for_lion.sh
#
# Output:
#   dist/lioncode-VERSION.tar.gz

set -e

# Get version from setup.py or default
VERSION="${LION_CODE_VERSION:-1.0.0}"
PACKAGE_NAME="lioncode-${VERSION}"
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
DIST_DIR="${PROJECT_DIR}/dist"

echo "========================================"
echo "LionCode Packager"
echo "========================================"
echo ""
echo "Creating package: ${PACKAGE_NAME}"
echo ""

# Create dist directory
mkdir -p "${DIST_DIR}/${PACKAGE_NAME}"

# Copy source files
echo "Copying source files..."
cp -r "${PROJECT_DIR}/lioncode" "${DIST_DIR}/${PACKAGE_NAME}/"

# Copy setup.py (required for pip install)
cp "${PROJECT_DIR}/setup.py" "${DIST_DIR}/${PACKAGE_NAME}/"

# Copy documentation
if [ -f "${PROJECT_DIR}/README.md" ]; then
    cp "${PROJECT_DIR}/README.md" "${DIST_DIR}/${PACKAGE_NAME}/"
fi

if [ -f "${PROJECT_DIR}/IMPLEMENTATION_PLAN.md" ]; then
    cp "${PROJECT_DIR}/IMPLEMENTATION_PLAN.md" "${DIST_DIR}/${PACKAGE_NAME}/"
fi

# Copy build script
if [ -f "${PROJECT_DIR}/scripts/build_on_lion.sh" ]; then
    mkdir -p "${DIST_DIR}/${PACKAGE_NAME}/scripts"
    cp "${PROJECT_DIR}/scripts/build_on_lion.sh" "${DIST_DIR}/${PACKAGE_NAME}/scripts/"
fi

# Download dependencies that Lion can't fetch (TLS 1.2 required)
echo "Downloading dependencies for Lion..."
mkdir -p "${DIST_DIR}/${PACKAGE_NAME}/deps"

# Download get-pip.py for Python 2.7
echo "  Downloading get-pip.py..."
curl -sS -o "${DIST_DIR}/${PACKAGE_NAME}/deps/get-pip.py" \
    https://bootstrap.pypa.io/pip/2.7/get-pip.py

# Download Mozilla CA certificate bundle
echo "  Downloading CA certificates..."
curl -sS -o "${DIST_DIR}/${PACKAGE_NAME}/deps/cacert.pem" \
    https://curl.se/ca/cacert.pem

# Download source tarballs
echo "  Downloading OpenSSL 1.1.1w..."
curl -sS -L -o "${DIST_DIR}/${PACKAGE_NAME}/deps/openssl-1.1.1w.tar.gz" \
    https://www.openssl.org/source/openssl-1.1.1w.tar.gz

echo "  Downloading Python 2.7.18..."
curl -sS -L -o "${DIST_DIR}/${PACKAGE_NAME}/deps/Python-2.7.18.tgz" \
    https://www.python.org/ftp/python/2.7.18/Python-2.7.18.tgz

echo "Dependencies downloaded."

# Create launcher script (named differently to avoid conflict with lioncode/ directory)
echo "Creating launcher script..."
cat > "${DIST_DIR}/${PACKAGE_NAME}/run_lioncode" << 'EOF'
#!/usr/bin/env python
# -*- coding: utf-8 -*-
"""
LionCode Launcher

Adds the package directory to the path and runs the CLI.
"""

import sys
import os

# Add package directory to path
script_dir = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, script_dir)

# Run main
from lioncode.main import main
main()
EOF

chmod +x "${DIST_DIR}/${PACKAGE_NAME}/run_lioncode"

# Create setup instructions
cat > "${DIST_DIR}/${PACKAGE_NAME}/INSTALL.txt" << 'EOF'
LionCode Installation Instructions for Mac OS X Lion
=====================================================

OPTION 1: BUILD NATIVELY ON LION (Recommended)
-----------------------------------------------

1. EXTRACT THE PACKAGE

   tar -xzvf lioncode-1.0.0.tar.gz
   cd lioncode-1.0.0

2. BUILD OPENSSL AND PYTHON WITH TLS 1.2 SUPPORT

   ./scripts/build_on_lion.sh

   This will:
   - Download and compile OpenSSL 1.1.1w
   - Download and compile Python 2.7.18 linked against new OpenSSL
   - Install LionCode as the 'lioncode' command

3. SET UP ENVIRONMENT

   export ANTHROPIC_API_KEY="your-api-key-here"

   Add to ~/.bash_profile to persist.

4. RUN LIONCODE

   lioncode


OPTION 2: USE A PROXY (Alternative)
-----------------------------------

If you prefer not to build from source, use a TLS proxy on a modern Mac.

1. On your modern Mac, start the proxy:
   ./scripts/run_proxy.sh

2. On Lion, configure:
   export ANTHROPIC_API_KEY="your-api-key-here"
   export LION_CODE_API_HOST="192.168.1.100"  # Your modern Mac's IP
   export LION_CODE_API_PORT="8080"
   export LION_CODE_USE_HTTPS="false"

3. Run: ./run_lioncode


TROUBLESHOOTING
===============

If you see SSL/TLS errors with the native build:
- Make sure you ran build_on_lion.sh successfully
- Verify OpenSSL 1.1.1 was compiled: /usr/local/ssl/bin/openssl version
- Verify Python was linked correctly: /usr/local/lioncode/bin/python -c "import ssl; print ssl.OPENSSL_VERSION"

If the build fails:
- Ensure you have Xcode or Command Line Tools installed
- Check you have about 500MB free disk space
- See build_on_lion.sh for troubleshooting tips

For more help, see IMPLEMENTATION_PLAN.md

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
echo "  3. Run build script: ./scripts/build_on_lion.sh"
echo "  4. Set ANTHROPIC_API_KEY environment variable"
echo "  5. Run: lioncode"
echo "========================================"
