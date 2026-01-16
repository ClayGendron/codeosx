#!/bin/bash
# -*- coding: utf-8 -*-
#
# build_on_lion.sh - Build OpenSSL and Python with TLS 1.2 support on Mac OS X Lion
#
# This script downloads and compiles:
#   1. OpenSSL 1.1.1w (with TLS 1.2 support)
#   2. Python 2.7.18 (linked against new OpenSSL)
#   3. Installs LionCode as 'lioncode' command
#
# Requirements:
#   - Mac OS X 10.7 Lion
#   - Xcode or Command Line Tools
#   - Internet connection
#   - ~500MB disk space
#
# Usage:
#   ./scripts/build_on_lion.sh
#
# After completion, run:
#   export ANTHROPIC_API_KEY="your-key"
#   lioncode

set -e

#===============================================================================
# Configuration
#===============================================================================

# Versions
OPENSSL_VERSION="1.1.1w"
PYTHON_VERSION="2.7.18"

# Installation prefix
PREFIX="/usr/local/lioncode"
OPENSSL_PREFIX="/usr/local/ssl"

# Download URLs
OPENSSL_URL="https://www.openssl.org/source/openssl-${OPENSSL_VERSION}.tar.gz"
PYTHON_URL="https://www.python.org/ftp/python/${PYTHON_VERSION}/Python-${PYTHON_VERSION}.tgz"

# Build directory
BUILD_DIR="${HOME}/lioncode_build"

# Script location (for finding lioncode source)
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"

#===============================================================================
# Helper Functions
#===============================================================================

log() {
    echo ""
    echo "========================================"
    echo "$1"
    echo "========================================"
    echo ""
}

check_xcode() {
    if ! command -v gcc &> /dev/null; then
        echo "ERROR: gcc not found. Please install Xcode or Command Line Tools."
        echo ""
        echo "For Xcode: Install from the App Store"
        echo "For Command Line Tools: xcode-select --install"
        exit 1
    fi
    echo "Found gcc: $(gcc --version | head -1)"
}

download() {
    local url="$1"
    local output="$2"
    local filename="$(basename "$output")"

    if [ -f "$output" ]; then
        echo "Already downloaded: $output"
        return 0
    fi

    # Check if file exists in deps directory (pre-downloaded in package)
    if [ -f "${PROJECT_DIR}/deps/${filename}" ]; then
        echo "Using pre-downloaded: ${filename}"
        cp "${PROJECT_DIR}/deps/${filename}" "$output"
        return 0
    fi

    echo "Downloading: $url"
    echo "NOTE: Lion's curl may fail on modern HTTPS sites."
    echo "If download fails, get the file from a modern machine and copy to:"
    echo "  ${BUILD_DIR}/${filename}"

    # Try curl first (usually available on Lion)
    if command -v curl &> /dev/null; then
        curl -L -o "$output" "$url" || {
            echo "ERROR: Download failed. Lion's SSL is too old for this server."
            echo "Please download ${filename} on a modern machine and copy to ${BUILD_DIR}/"
            exit 1
        }
    elif command -v wget &> /dev/null; then
        wget -O "$output" "$url"
    else
        echo "ERROR: Neither curl nor wget found. Please install curl."
        exit 1
    fi
}

#===============================================================================
# Main Build Process
#===============================================================================

log "LionCode Build Script for Mac OS X Lion"

echo "This script will:"
echo "  1. Download and compile OpenSSL ${OPENSSL_VERSION}"
echo "  2. Download and compile Python ${PYTHON_VERSION}"
echo "  3. Install LionCode as 'lioncode' command"
echo ""
echo "Installation directories:"
echo "  OpenSSL: ${OPENSSL_PREFIX}"
echo "  Python:  ${PREFIX}"
echo ""
echo "Build directory: ${BUILD_DIR}"
echo ""

# Check prerequisites
log "Checking Prerequisites"
check_xcode

# Create build directory
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

#===============================================================================
# Build OpenSSL
#===============================================================================

log "Building OpenSSL ${OPENSSL_VERSION}"

OPENSSL_TARBALL="openssl-${OPENSSL_VERSION}.tar.gz"
OPENSSL_DIR="openssl-${OPENSSL_VERSION}"

download "${OPENSSL_URL}" "${OPENSSL_TARBALL}"

if [ ! -d "${OPENSSL_DIR}" ]; then
    echo "Extracting OpenSSL..."
    tar -xzf "${OPENSSL_TARBALL}"
fi

cd "${OPENSSL_DIR}"

# Clean any previous build
make clean 2>/dev/null || true

# Configure OpenSSL for Lion
# Use darwin64-x86_64-cc for 64-bit Lion, or darwin-i386-cc for 32-bit
# Most Lion machines are 64-bit capable
echo "Configuring OpenSSL..."

# Detect architecture
ARCH=$(uname -m)
echo "Detected architecture: ${ARCH}"

# Force 64-bit build - Lion on Intel Macs should be x86_64
OPENSSL_TARGET="darwin64-x86_64-cc"
echo "Using OpenSSL target: ${OPENSSL_TARGET}"

./Configure ${OPENSSL_TARGET} \
    --prefix="${OPENSSL_PREFIX}" \
    --openssldir="${OPENSSL_PREFIX}" \
    shared \
    no-ssl2 \
    no-ssl3 \
    no-threads \
    -Wl,-rpath,${OPENSSL_PREFIX}/lib

echo "Building OpenSSL (this may take 5-10 minutes)..."
make -j2

echo "Installing OpenSSL..."
sudo make install

# Verify OpenSSL
echo ""
echo "Verifying OpenSSL installation..."
"${OPENSSL_PREFIX}/bin/openssl" version
echo ""

cd "${BUILD_DIR}"

#===============================================================================
# Build Python
#===============================================================================

log "Building Python ${PYTHON_VERSION}"

PYTHON_TARBALL="Python-${PYTHON_VERSION}.tgz"
PYTHON_DIR="Python-${PYTHON_VERSION}"

download "${PYTHON_URL}" "${PYTHON_TARBALL}"

if [ ! -d "${PYTHON_DIR}" ]; then
    echo "Extracting Python..."
    tar -xzf "${PYTHON_TARBALL}"
fi

cd "${PYTHON_DIR}"

# Configure Python to use our new OpenSSL
echo "Configuring Python..."

# Set environment variables to find our OpenSSL
export LDFLAGS="-L${OPENSSL_PREFIX}/lib -Wl,-rpath,${OPENSSL_PREFIX}/lib"
export CPPFLAGS="-I${OPENSSL_PREFIX}/include"
export CFLAGS="-I${OPENSSL_PREFIX}/include"
export PKG_CONFIG_PATH="${OPENSSL_PREFIX}/lib/pkgconfig"

# Critical: Set DYLD_LIBRARY_PATH so Python can find OpenSSL during the build
# (Python runs itself during the build process)
export DYLD_LIBRARY_PATH="${OPENSSL_PREFIX}/lib:${DYLD_LIBRARY_PATH}"

# Clean any previous build
make clean 2>/dev/null || true

./configure \
    --prefix="${PREFIX}" \
    --disable-shared \
    --enable-unicode=ucs4 \
    LDFLAGS="${LDFLAGS}" \
    CPPFLAGS="${CPPFLAGS}" \
    CFLAGS="${CFLAGS}"

echo "Building Python (this may take 10-15 minutes)..."
make -j2

# Build extension modules including _ssl using setup.py
# This is required for Python 2.7 to find and build _ssl
echo "Building extension modules (including SSL)..."
echo "OpenSSL location: ${OPENSSL_PREFIX}"
echo "Checking OpenSSL files..."
ls -la ${OPENSSL_PREFIX}/lib/libssl* ${OPENSSL_PREFIX}/lib/libcrypto* 2>/dev/null || echo "WARNING: OpenSSL libs not found!"
ls ${OPENSSL_PREFIX}/include/openssl/ssl.h 2>/dev/null || echo "WARNING: OpenSSL headers not found!"

# Use python.exe (the build artifact) not ./python
./python.exe setup.py build 2>&1 | tee setup_build.log

# Check if _ssl was built
if ls build/lib.*/_ssl* 2>/dev/null; then
    echo "_ssl module built successfully!"
else
    echo "WARNING: _ssl module was NOT built. Check setup_build.log for errors."
    echo "Searching for ssl-related errors:"
    grep -i "ssl\|crypto\|openssl" setup_build.log | head -20
fi

echo "Installing Python..."
sudo make install

# Also install the extension modules built by setup.py
sudo ./python.exe setup.py install

# Create symlinks
sudo ln -sf "${PREFIX}/bin/python2.7" "${PREFIX}/bin/python"
sudo ln -sf "${PREFIX}/bin/python2.7" "${PREFIX}/bin/python2"

# Verify Python and SSL
echo ""
echo "Verifying Python installation..."
"${PREFIX}/bin/python" --version
echo ""
echo "Verifying SSL support..."
"${PREFIX}/bin/python" -c "import ssl; print('OpenSSL version:', ssl.OPENSSL_VERSION)"
echo ""

cd "${BUILD_DIR}"

#===============================================================================
# Install LionCode
#===============================================================================

log "Installing LionCode"

# Check if we have the source
if [ ! -d "${PROJECT_DIR}/lioncode" ]; then
    echo "ERROR: LionCode source not found at ${PROJECT_DIR}/lioncode"
    echo "Make sure you're running this script from the LionCode package directory."
    exit 1
fi

# Install CA certificates (required for TLS verification)
echo "Installing CA certificates..."
if [ -f "${BUILD_DIR}/cacert.pem" ]; then
    sudo cp "${BUILD_DIR}/cacert.pem" "${OPENSSL_PREFIX}/cert.pem"
    echo "CA certificates installed from package."
elif [ -f "${PROJECT_DIR}/deps/cacert.pem" ]; then
    sudo cp "${PROJECT_DIR}/deps/cacert.pem" "${OPENSSL_PREFIX}/cert.pem"
    echo "CA certificates installed from package."
else
    echo "WARNING: cacert.pem not found. TLS certificate verification may fail."
    echo "Download from https://curl.se/ca/cacert.pem on a modern machine and"
    echo "copy to ${BUILD_DIR}/cacert.pem, then re-run this script."
fi

# Install pip if not present
if ! "${PREFIX}/bin/python" -m pip --version &>/dev/null; then
    echo "Installing pip..."
    # Lion's curl can't fetch from HTTPS sites with modern TLS
    # So we need get-pip.py pre-downloaded in the package
    if [ -f "${BUILD_DIR}/get-pip.py" ]; then
        sudo "${PREFIX}/bin/python" "${BUILD_DIR}/get-pip.py"
    elif [ -f "${PROJECT_DIR}/deps/get-pip.py" ]; then
        sudo "${PREFIX}/bin/python" "${PROJECT_DIR}/deps/get-pip.py"
    else
        echo "ERROR: get-pip.py not found."
        echo "Lion's curl cannot download from modern HTTPS sites."
        echo "Download get-pip.py from https://bootstrap.pypa.io/pip/2.7/get-pip.py"
        echo "on a modern machine and copy to ${BUILD_DIR}/get-pip.py"
        exit 1
    fi
fi

# Install LionCode
echo "Installing LionCode..."
cd "${PROJECT_DIR}"
sudo "${PREFIX}/bin/pip" install -e .

# Create global symlink
echo "Creating 'lioncode' command..."
sudo mkdir -p /usr/local/bin
sudo ln -sf "${PREFIX}/bin/lioncode" /usr/local/bin/lioncode

#===============================================================================
# Setup Shell Environment
#===============================================================================

log "Setting Up Environment"

# Create environment setup script
ENV_SCRIPT="${PREFIX}/lioncode_env.sh"
sudo tee "${ENV_SCRIPT}" > /dev/null << EOF
# LionCode Environment Setup
# Source this file or add to ~/.bash_profile

export PATH="${PREFIX}/bin:\$PATH"
export DYLD_LIBRARY_PATH="${OPENSSL_PREFIX}/lib:\$DYLD_LIBRARY_PATH"

# Set your Anthropic API key:
# export ANTHROPIC_API_KEY="your-key-here"
EOF

echo "Created environment script: ${ENV_SCRIPT}"
echo ""
echo "To make the environment permanent, add to ~/.bash_profile:"
echo "  source ${ENV_SCRIPT}"
echo ""

#===============================================================================
# Final Verification
#===============================================================================

log "Build Complete!"

echo "Verifying installation..."
echo ""

# Check lioncode command
if command -v lioncode &> /dev/null; then
    echo "lioncode command: OK (found at $(which lioncode))"
else
    echo "lioncode command: Using ${PREFIX}/bin/lioncode"
fi

# Check TLS version
echo ""
echo "Testing TLS capability..."
"${PREFIX}/bin/python" << 'PYEOF'
import ssl
import socket

print("SSL Module Version:", ssl.OPENSSL_VERSION)

# Check TLS 1.2 support
try:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLSv1_2)
    print("TLS 1.2 Support: YES")
except AttributeError:
    print("TLS 1.2 Support: NO (will not work with Anthropic API)")
    exit(1)

# Try to connect to Anthropic
print("")
print("Testing connection to api.anthropic.com...")
try:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLSv1_2)
    ctx.verify_mode = ssl.CERT_REQUIRED
    ctx.check_hostname = True
    ctx.load_default_certs()

    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    wrapped = ctx.wrap_socket(sock, server_hostname='api.anthropic.com')
    wrapped.connect(('api.anthropic.com', 443))
    print("Connection: SUCCESS")
    print("Negotiated Protocol:", wrapped.version())
    wrapped.close()
except Exception as e:
    print("Connection: FAILED -", str(e))
    print("")
    print("Note: Connection may fail without CA certificates.")
    print("LionCode should still work as it handles this internally.")
PYEOF

echo ""
log "Installation Complete!"

echo "Next steps:"
echo ""
echo "  1. Set your API key:"
echo "     export ANTHROPIC_API_KEY=\"sk-your-key-here\""
echo ""
echo "  2. (Optional) Add to ~/.bash_profile for persistence:"
echo "     source ${ENV_SCRIPT}"
echo "     export ANTHROPIC_API_KEY=\"sk-your-key-here\""
echo ""
echo "  3. Run LionCode:"
echo "     lioncode"
echo ""
echo "Build artifacts are in: ${BUILD_DIR}"
echo "You can safely delete this directory to save space."
echo ""
echo "Enjoy LionCode on your vintage Mac!"
