# Makefile for CodeOSX
# A Claude CLI for Mac OS X 10.0+ (GNU C89 compatible)
# Note: Uses gnu89 instead of c89 for BearSSL's inline keyword support

CC = gcc
CFLAGS = -std=gnu89 -Wall -Wextra -pedantic -O2 -I./src -I./src/bearssl/inc -I./src/sqlite
LDFLAGS = -L./build -lbearssl -lsqlite3 -lm
TARGET = codeosx
VERSION = 0.1.0-alpha

# Source files
SOURCES = src/main.c src/config.c src/util.c src/cJSON.c src/http_client.c src/cli.c \
          src/agent.c src/session.c src/tools/registry.c src/tools/filesystem.c src/tools/shell.c \
          src/tools/search.c src/tools/todos.c src/tools/ask_user.c
OBJECTS = $(SOURCES:.c=.o)

# BearSSL configuration
BEARSSL_DIR = src/bearssl
BEARSSL_LIB = build/libbearssl.a

# SQLite configuration
SQLITE_DIR = src/sqlite
SQLITE_SRC = $(SQLITE_DIR)/sqlite3.c
SQLITE_OBJ = build/sqlite3.o
SQLITE_LIB = build/libsqlite3.a

.PHONY: all bearssl sqlite clean distclean test version

all: version bearssl sqlite $(TARGET)
	@echo ""
	@echo "Build complete! Binary: build/$(TARGET)"
	@echo "Version: $(VERSION)"
	@echo ""

version:
	@echo "Building CodeOSX $(VERSION)..."

bearssl: $(BEARSSL_LIB)

$(BEARSSL_LIB):
	@echo "Building BearSSL..."
	@if [ -d "$(BEARSSL_DIR)" ] && [ -f "$(BEARSSL_DIR)/Makefile" ]; then \
		cd $(BEARSSL_DIR) && $(MAKE) clean && $(MAKE); \
		if [ -f build/libbearssl.a ]; then \
			cp build/libbearssl.a ../../build/; \
		else \
			echo "Error: BearSSL build failed"; \
			exit 1; \
		fi; \
	else \
		echo "BearSSL source not found in $(BEARSSL_DIR)"; \
		echo "Please download BearSSL 0.6 from https://bearssl.org/"; \
		exit 1; \
	fi

sqlite: $(SQLITE_LIB)

$(SQLITE_LIB): $(SQLITE_OBJ)
	@echo "Creating SQLite library..."
	@ar rcs $(SQLITE_LIB) $(SQLITE_OBJ)
	@echo "SQLite library created: $(SQLITE_LIB)"

$(SQLITE_OBJ): $(SQLITE_SRC)
	@echo "Compiling SQLite amalgamation..."
	@if [ -f "$(SQLITE_SRC)" ]; then \
		$(CC) -std=gnu89 -O2 -c $(SQLITE_SRC) -o $(SQLITE_OBJ); \
	else \
		echo "SQLite source not found: $(SQLITE_SRC)"; \
		echo "Please download SQLite amalgamation from https://www.sqlite.org/download.html"; \
		exit 1; \
	fi

$(TARGET): $(OBJECTS) $(BEARSSL_LIB) $(SQLITE_LIB)
	@echo "Linking $(TARGET)..."
	@$(CC) $(OBJECTS) $(LDFLAGS) -o build/$(TARGET)
	@echo "Linked: build/$(TARGET)"

%.o: %.c
	@echo "Compiling $<..."
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@echo "Cleaning build artifacts..."
	@rm -f build/*.o build/*.a build/$(TARGET) $(OBJECTS)
	@if [ -d "$(BEARSSL_DIR)" ]; then \
		cd $(BEARSSL_DIR) && $(MAKE) clean 2>/dev/null || true; \
	fi
	@echo "Clean complete"

distclean: clean
	@echo "Removing all generated files..."
	@rm -rf build/*
	@if [ -d "$(BEARSSL_DIR)" ]; then \
		cd $(BEARSSL_DIR) && $(MAKE) distclean 2>/dev/null || true; \
	fi
	@echo "Distclean complete"

test: $(TARGET)
	@echo "Running basic tests..."
	@./build/$(TARGET) --version
	@echo "Basic tests complete"
