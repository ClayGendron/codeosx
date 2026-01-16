# CodeOSX Build System Specification

**Version**: 1.0
**Date**: 2026-01-15
**Purpose**: Complete build system documentation for CodeOSX targeting Mac OS X 10.0+

---

## Table of Contents

1. [Build System Overview](#build-system-overview)
2. [Makefile Specification](#makefile-specification)
3. [Dependency Build Process](#dependency-build-process)
4. [Cross-Compilation](#cross-compilation)
5. [Universal Binary Creation](#universal-binary-creation)
6. [Build Targets](#build-targets)
7. [Platform-Specific Builds](#platform-specific-builds)
8. [Troubleshooting](#troubleshooting)

---

## Build System Overview

### Design Goals

1. **Simplicity**: Single Makefile, minimal dependencies
2. **Portability**: Works on GCC 2.95+ through modern compilers
3. **Flexibility**: Supports multiple architectures (PPC, Intel i386/x86_64)
4. **Reproducibility**: Consistent builds across different systems

### Build Dependencies

**Required**:
- GCC (2.95+ for Mac OS X 10.0, 4.0+ for 10.4+)
- Make (GNU Make 3.7+ or BSD Make)
- Standard Unix tools (sh, sed, awk, ar)

**Bundled** (no external installation needed):
- BearSSL (~300 source files)
- SQLite amalgamation (sqlite3.c + sqlite3.h)
- cJSON (json parser, single-file)

**Optional**:
- GNU Readline or libedit (for command history)
- Valgrind (for memory leak detection)

### Build Flow

```
┌─────────────┐
│  make all   │
└──────┬──────┘
       │
       ├──────────┐
       │          │
       ▼          ▼
┌──────────┐  ┌──────────┐
│ BearSSL  │  │  SQLite  │
│  build   │  │  build   │
└────┬─────┘  └────┬─────┘
     │             │
     │    ┌────────┘
     │    │
     ▼    ▼
┌───────────────┐
│ Compile *.c   │
│ to *.o        │
└───────┬───────┘
        │
        ▼
┌───────────────┐
│ Link codeosx  │
│ binary        │
└───────────────┘
```

---

## Makefile Specification

### Complete Makefile

```makefile
# Makefile for CodeOSX
# Targets Mac OS X 10.0+ (PowerPC, Intel i386, Intel x86_64)

# Compiler and flags
CC ?= gcc
AR ?= ar
CFLAGS = -std=c89 -Wall -Wextra -pedantic -O2 -I./src -I./src/bearssl/inc -I./src/sqlite
LDFLAGS = -L./build -lbearssl -lsqlite3 -lm

# Optional: readline support (comment out if not available on old systems)
USE_READLINE ?= 1
ifeq ($(USE_READLINE),1)
    CFLAGS += -DUSE_READLINE
    LDFLAGS += -lreadline
endif

# Directories
BUILD_DIR = build
SRC_DIR = src
BEARSSL_DIR = $(SRC_DIR)/bearssl
SQLITE_DIR = $(SRC_DIR)/sqlite
TEST_DIR = tests

# Target binary
TARGET = codeosx

# Source files
SOURCES = \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/config.c \
	$(SRC_DIR)/http_client.c \
	$(SRC_DIR)/agent.c \
	$(SRC_DIR)/session.c \
	$(SRC_DIR)/cli.c \
	$(SRC_DIR)/markdown.c \
	$(SRC_DIR)/json.c \
	$(SRC_DIR)/util.c \
	$(SRC_DIR)/tools/registry.c \
	$(SRC_DIR)/tools/filesystem.c \
	$(SRC_DIR)/tools/shell.c \
	$(SRC_DIR)/tools/search.c \
	$(SRC_DIR)/tools/todos.c \
	$(SRC_DIR)/tools/ask_user.c

# Object files
OBJECTS = $(SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)

# Test sources
TEST_SOURCES = \
	$(TEST_DIR)/test_config.c \
	$(TEST_DIR)/test_json.c \
	$(TEST_DIR)/test_tools.c \
	$(TEST_DIR)/test_session.c \
	$(TEST_DIR)/test_runner.c

TEST_OBJECTS = $(TEST_SOURCES:$(TEST_DIR)/%.c=$(BUILD_DIR)/tests/%.o)

# Default target
all: $(BUILD_DIR) bearssl sqlite $(BUILD_DIR)/$(TARGET)

# Create build directory
$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)
	@mkdir -p $(BUILD_DIR)/tools
	@mkdir -p $(BUILD_DIR)/tests

# BearSSL library
bearssl: $(BUILD_DIR)/libbearssl.a

$(BUILD_DIR)/libbearssl.a:
	@echo "Building BearSSL..."
	@cd $(BEARSSL_DIR) && $(MAKE) CC="$(CC)" && cp build/libbearssl.a ../../$(BUILD_DIR)/

# SQLite library
sqlite: $(BUILD_DIR)/libsqlite3.a

$(BUILD_DIR)/libsqlite3.a: $(BUILD_DIR)/sqlite3.o
	@echo "Creating SQLite library..."
	@$(AR) rcs $@ $<

$(BUILD_DIR)/sqlite3.o: $(SQLITE_DIR)/sqlite3.c
	@echo "Compiling SQLite..."
	@$(CC) -c $(CFLAGS) -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_THREADSAFE=0 $< -o $@

# Main binary
$(BUILD_DIR)/$(TARGET): $(OBJECTS)
	@echo "Linking $(TARGET)..."
	@$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	@echo "Build complete: $(BUILD_DIR)/$(TARGET)"

# Compile source files
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@echo "Compiling $<..."
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

# Test runner
tests: $(BUILD_DIR) $(BUILD_DIR)/test_runner

$(BUILD_DIR)/test_runner: $(TEST_OBJECTS) $(filter-out $(BUILD_DIR)/main.o, $(OBJECTS))
	@echo "Linking test_runner..."
	@$(CC) $(TEST_OBJECTS) $(filter-out $(BUILD_DIR)/main.o, $(OBJECTS)) $(LDFLAGS) -o $@

$(BUILD_DIR)/tests/%.o: $(TEST_DIR)/%.c
	@echo "Compiling test $<..."
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

# Run tests
test: $(BUILD_DIR)/test_runner
	@echo "Running tests..."
	@./$(BUILD_DIR)/test_runner

# Universal binary (Intel only, modern Mac)
universal:
	@echo "Building universal binary (i386 + x86_64)..."
	@$(MAKE) clean
	@$(MAKE) CC="gcc -arch i386" TARGET_SUFFIX="-i386"
	@mv $(BUILD_DIR)/$(TARGET) $(BUILD_DIR)/$(TARGET)-i386
	@$(MAKE) clean
	@$(MAKE) CC="gcc -arch x86_64" TARGET_SUFFIX="-x86_64"
	@mv $(BUILD_DIR)/$(TARGET) $(BUILD_DIR)/$(TARGET)-x86_64
	@lipo -create $(BUILD_DIR)/$(TARGET)-i386 $(BUILD_DIR)/$(TARGET)-x86_64 -output $(BUILD_DIR)/$(TARGET)-universal
	@echo "Universal binary created: $(BUILD_DIR)/$(TARGET)-universal"

# PowerPC build (requires PowerPC cross-compiler or PowerPC Mac)
ppc:
	@echo "Building for PowerPC..."
	@$(MAKE) CC="gcc -arch ppc" TARGET_SUFFIX="-ppc"
	@mv $(BUILD_DIR)/$(TARGET) $(BUILD_DIR)/$(TARGET)-ppc

# Install
install: $(BUILD_DIR)/$(TARGET)
	@echo "Installing $(TARGET) to /usr/local/bin..."
	@cp $(BUILD_DIR)/$(TARGET) /usr/local/bin/
	@chmod +x /usr/local/bin/$(TARGET)
	@echo "Installed successfully"

# Uninstall
uninstall:
	@echo "Removing $(TARGET) from /usr/local/bin..."
	@rm -f /usr/local/bin/$(TARGET)
	@echo "Uninstalled successfully"

# Clean
clean:
	@echo "Cleaning build artifacts..."
	@rm -rf $(BUILD_DIR)/*.o $(BUILD_DIR)/tools/*.o $(BUILD_DIR)/tests/*.o
	@rm -f $(BUILD_DIR)/$(TARGET) $(BUILD_DIR)/test_runner
	@rm -f $(BUILD_DIR)/$(TARGET)-*
	@echo "Clean complete"

# Deep clean (includes dependencies)
distclean: clean
	@echo "Deep cleaning..."
	@rm -f $(BUILD_DIR)/libbearssl.a $(BUILD_DIR)/libsqlite3.a $(BUILD_DIR)/sqlite3.o
	@cd $(BEARSSL_DIR) && $(MAKE) clean
	@echo "Deep clean complete"

# Help
help:
	@echo "CodeOSX Build System"
	@echo ""
	@echo "Targets:"
	@echo "  all          - Build codeosx (default)"
	@echo "  tests        - Build test runner"
	@echo "  test         - Run all tests"
	@echo "  universal    - Build universal binary (i386 + x86_64)"
	@echo "  ppc          - Build for PowerPC"
	@echo "  install      - Install to /usr/local/bin"
	@echo "  uninstall    - Remove from /usr/local/bin"
	@echo "  clean        - Remove build artifacts"
	@echo "  distclean    - Deep clean including dependencies"
	@echo "  help         - Show this help"
	@echo ""
	@echo "Variables:"
	@echo "  CC           - C compiler (default: gcc)"
	@echo "  CFLAGS       - Compiler flags"
	@echo "  LDFLAGS      - Linker flags"
	@echo "  USE_READLINE - Enable readline support (default: 1)"
	@echo ""
	@echo "Examples:"
	@echo "  make                     # Build for current architecture"
	@echo "  make CC=gcc-4.2          # Use specific GCC version"
	@echo "  make USE_READLINE=0      # Build without readline"
	@echo "  make universal           # Build universal binary"

.PHONY: all bearssl sqlite tests test universal ppc install uninstall clean distclean help
```

---

## Dependency Build Process

### BearSSL Build

**Location**: `src/bearssl/`

**BearSSL Makefile** (existing, no changes needed):
```bash
cd src/bearssl
make
# Produces: build/libbearssl.a
```

**Customization** (if needed for old compilers):
```makefile
# In src/bearssl/Makefile, add C89 mode:
CFLAGS = -std=c89 -O2 -Wall -I./inc
```

**Verification**:
```bash
file src/bearssl/build/libbearssl.a
# Output: current ar archive

nm src/bearssl/build/libbearssl.a | grep br_ssl_client_init_full
# Output: should show symbol
```

### SQLite Build

**Location**: `src/sqlite/sqlite3.c` + `sqlite3.h`

**Download SQLite Amalgamation**:
```bash
cd src/sqlite
curl -O https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
unzip sqlite-amalgamation-3460100.zip
cp sqlite-amalgamation-3460100/sqlite3.* .
```

**Compile Options**:
```makefile
# Minimal SQLite for embedded use
SQLITE_CFLAGS = \
    -DSQLITE_OMIT_LOAD_EXTENSION \
    -DSQLITE_THREADSAFE=0 \
    -DSQLITE_OMIT_DEPRECATED \
    -DSQLITE_OMIT_PROGRESS_CALLBACK \
    -DSQLITE_DEFAULT_MEMSTATUS=0

gcc -c $(SQLITE_CFLAGS) sqlite3.c -o sqlite3.o
ar rcs libsqlite3.a sqlite3.o
```

**Size Optimization**:
```bash
# Before optimization
ls -lh libsqlite3.a
# ~500 KB

# With aggressive flags
gcc -c -Os -DSQLITE_OMIT_* sqlite3.c -o sqlite3.o
# ~300 KB
```

---

## Cross-Compilation

### Compiling for Different Architectures

#### Intel i386 (32-bit)

**On Modern Mac**:
```bash
make clean
make CC="gcc -arch i386"
file build/codeosx
# Output: Mach-O i386 executable
```

**On Mac OS X 10.4-10.6**:
```bash
make clean
make
# Default compiler produces i386 binary
```

#### Intel x86_64 (64-bit)

**On Modern Mac or Mac OS X 10.6+**:
```bash
make clean
make CC="gcc -arch x86_64"
file build/codeosx
# Output: Mach-O 64-bit x86_64 executable
```

#### PowerPC (32-bit)

**Option 1: On PowerPC Mac** (Mac OS X 10.4-10.5):
```bash
make clean
make
# Default compiler produces PPC binary
```

**Option 2: Cross-compile on Modern Mac** (requires osxcross):
```bash
# Install osxcross (requires significant setup)
git clone https://github.com/tpoechtrager/osxcross
# ... follow build instructions ...

# Use PPC cross-compiler
make CC="powerpc-apple-darwin9-gcc -arch ppc"
```

**Option 3: User compiles on their machine**:
```bash
# Provide source tarball
tar czf codeosx-src.tar.gz src/ Makefile README.md

# User extracts and builds on PowerPC Mac
tar xzf codeosx-src.tar.gz
cd codeosx
make
```

---

## Universal Binary Creation

### Two-Architecture Universal Binary (Intel)

**Modern Mac OS X 10.6+ approach**:
```bash
# Build for both architectures
gcc -arch i386 -arch x86_64 -c src/main.c -o build/main.o
# ... compile all sources ...

# Link
gcc -arch i386 -arch x86_64 build/*.o -o build/codeosx-universal
```

**Or using lipo** (recommended):
```bash
# Build i386 binary
make clean
make CC="gcc -arch i386"
mv build/codeosx build/codeosx-i386

# Build x86_64 binary
make clean
make CC="gcc -arch x86_64"
mv build/codeosx build/codeosx-x86_64

# Combine with lipo
lipo -create build/codeosx-i386 build/codeosx-x86_64 -output build/codeosx-universal

# Verify
lipo -info build/codeosx-universal
# Output: Architectures in the fat file: i386 x86_64

file build/codeosx-universal
# Output: Mach-O universal binary with 2 architectures
```

### Three-Architecture Universal Binary (PPC + Intel)

**If PowerPC binary available**:
```bash
# Assuming you have:
# - build/codeosx-ppc (PowerPC 32-bit)
# - build/codeosx-i386 (Intel 32-bit)
# - build/codeosx-x86_64 (Intel 64-bit)

lipo -create build/codeosx-ppc build/codeosx-i386 build/codeosx-x86_64 \
     -output build/codeosx-universal-all

lipo -info build/codeosx-universal-all
# Output: Architectures in the fat file: ppc i386 x86_64
```

**Note**: Creating a 3-arch universal binary requires compiling on or for PowerPC, which is challenging on modern systems.

---

## Build Targets

### Standard Targets

#### `make all` (default)
- Builds BearSSL
- Builds SQLite
- Compiles all source files
- Links codeosx binary for current architecture

#### `make clean`
- Removes object files
- Removes binary
- Keeps dependencies (BearSSL, SQLite)

#### `make distclean`
- Removes everything including dependencies
- Full rebuild required after this

#### `make tests`
- Builds test_runner executable
- Includes all unit tests

#### `make test`
- Runs all unit tests
- Reports pass/fail

#### `make install`
- Copies binary to /usr/local/bin
- Requires sudo on most systems

#### `make uninstall`
- Removes binary from /usr/local/bin

### Advanced Targets

#### `make universal`
- Builds i386 binary
- Builds x86_64 binary
- Combines with lipo
- Produces build/codeosx-universal

#### `make ppc`
- Builds PowerPC binary
- Requires PPC compiler or PPC Mac

---

## Platform-Specific Builds

### Mac OS X 10.0-10.3 (Cheetah to Panther)

**Challenges**:
- GCC 2.95 or 3.1 (limited C99 support)
- No readline (use libedit or disable)
- Older SQLite version needed

**Build Instructions**:
```bash
# On the vintage Mac itself
cd ~/codeosx
export USE_READLINE=0  # Disable if not available
make clean
make

# Test
./build/codeosx --version
./build/codeosx --test-connection
```

**Troubleshooting**:
- If BearSSL fails: Try older BearSSL version (0.5 or earlier)
- If SQLite fails: Use SQLite 3.6.23 (from 2010)

### Mac OS X 10.4-10.5 (Tiger, Leopard)

**Build Instructions**:
```bash
make clean
make

# Create universal binary (PPC + Intel)
make universal
```

**Notes**:
- GCC 4.0 available
- Full readline support
- SQLite 3.6+ works

### Mac OS X 10.6 (Snow Leopard)

**Build Instructions**:
```bash
# Intel only (no PPC support)
make clean
make

# 32-bit and 64-bit universal
make universal
```

### Mac OS X 10.7+ (Lion and later)

**Build Instructions** (primary development platform):
```bash
make clean
make

# Or build with Xcode
xcodebuild -project codeosx.xcodeproj -configuration Release
```

---

## Troubleshooting

### Common Build Errors

#### 1. BearSSL Fails to Build

**Error**:
```
bearssl/src/ssl/ssl_client.c:45: parse error before `inline`
```

**Solution**:
```bash
# Edit src/bearssl/Makefile
# Add -std=c89 and remove -O3 (use -O2)
CFLAGS = -std=c89 -O2 -Wall
```

#### 2. SQLite Fails with "long long" Error

**Error**:
```
sqlite3.c:12345: `long long' not supported in C89
```

**Solution**:
```bash
# Use older SQLite version (3.6.x)
# Or add -std=gnu89 instead of -std=c89
make CFLAGS="-std=gnu89 -Wall -O2"
```

#### 3. Readline Not Found

**Error**:
```
ld: library not found for -lreadline
```

**Solution**:
```bash
# Disable readline
make USE_READLINE=0

# Or use libedit
make LDFLAGS="-L/usr/lib -ledit"
```

#### 4. Universal Binary Creation Fails

**Error**:
```
lipo: can't open input file: build/codeosx-i386 (No such file or directory)
```

**Solution**:
```bash
# Build binaries first
make clean
make CC="gcc -arch i386"
mv build/codeosx build/codeosx-i386

make clean
make CC="gcc -arch x86_64"
mv build/codeosx build/codeosx-x86_64

# Then combine
lipo -create build/codeosx-i386 build/codeosx-x86_64 -output build/codeosx-universal
```

#### 5. Symbol Not Found

**Error**:
```
Undefined symbols for architecture i386:
  "_br_ssl_client_init_full", referenced from:
      _http_init in http_client.o
```

**Solution**:
```bash
# Ensure BearSSL is built for same architecture
make distclean
make CC="gcc -arch i386"
```

#### 6. C99 Features Used Accidentally

**Error**:
```
src/agent.c:123: error: 'for' loop initial declaration used outside C99 mode
```

**Solution**:
```c
/* Wrong (C99): */
for (int i = 0; i < n; i++) { ... }

/* Correct (C89): */
int i;
for (i = 0; i < n; i++) { ... }
```

### Build Verification Checklist

After building:

```bash
# 1. Check binary exists
ls -lh build/codeosx

# 2. Check architecture
file build/codeosx
lipo -info build/codeosx  # For universal binaries

# 3. Check size (should be < 200 KB)
ls -lh build/codeosx

# 4. Check for undefined symbols
nm build/codeosx | grep " U "

# 5. Run version check
./build/codeosx --version

# 6. Run connection test
./build/codeosx --test-connection

# 7. Run unit tests
make test
```

---

## Release Build Process

### Creating a Release

**Version 1.0.0 Release**:

```bash
# 1. Update version in source
sed -i '' 's/VERSION ".*"/VERSION "1.0.0"/' src/main.c

# 2. Clean build
make distclean

# 3. Build for current architecture (Lion x86_64)
make
mv build/codeosx build/codeosx-lion-x86_64

# 4. Build universal (i386 + x86_64)
make universal
mv build/codeosx-universal build/codeosx-universal-intel

# 5. Package source
tar czf codeosx-1.0.0-src.tar.gz src/ Makefile README.md Documentation/

# 6. Create release archive
mkdir -p release/codeosx-1.0.0
cp build/codeosx-lion-x86_64 release/codeosx-1.0.0/codeosx
cp README.md BUILDING.md LICENSE release/codeosx-1.0.0/
cd release && tar czf codeosx-1.0.0-lion-x86_64.tar.gz codeosx-1.0.0/
cd ..

# 7. Calculate checksums
shasum -a 256 release/*.tar.gz > release/SHA256SUMS

# 8. Test release build
cd /tmp
tar xzf /path/to/codeosx-1.0.0-lion-x86_64.tar.gz
./codeosx-1.0.0/codeosx --version
```

### Release Artifacts

**For GitHub Release**:
1. `codeosx-1.0.0-src.tar.gz` - Source code
2. `codeosx-1.0.0-lion-x86_64.tar.gz` - Binary for Lion x86_64
3. `codeosx-1.0.0-universal-intel.tar.gz` - Universal binary (i386 + x86_64)
4. `codeosx-1.0.0-ppc.tar.gz` - PowerPC binary (if available)
5. `SHA256SUMS` - Checksums

---

## Continuous Integration (Future)

### GitHub Actions Workflow

**Concept** (for future implementation):

```yaml
name: Build CodeOSX

on: [push, pull_request]

jobs:
  build-modern:
    runs-on: macos-latest
    steps:
      - uses: actions/checkout@v2
      - name: Build
        run: make
      - name: Test
        run: make test
      - name: Build Universal
        run: make universal
      - name: Upload Artifacts
        uses: actions/upload-artifact@v2
        with:
          name: codeosx-universal
          path: build/codeosx-universal

  build-lion:
    runs-on: macos-10.7-vm  # Hypothetical
    steps:
      - uses: actions/checkout@v2
      - name: Build on Lion
        run: make
      - name: Test on Lion
        run: make test
```

---

**End of Build System Specification**
