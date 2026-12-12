# CodeOSX - a minimal agentic coding CLI for Mac OS X 10.0 and later
#
#   make                 build build/codeosx (size-optimised, stripped)
#   make OLD=1           for old toolchains (GCC 2.95 / 3.x, Mac OS X 10.0-10.3):
#                        no section garbage collection, no -Wextra
#   make DEBUG=1         -O0 -g, not stripped
#   make SANITIZE=1      DEBUG plus AddressSanitizer/UBSan (modern compilers)
#   make release         macOS universal binary (arm64 + x86_64), needs Xcode
#   make test            offline tests (no network, no API key)
#   make size            size report
#   make dist            source tarball of HEAD (build/codeosx-VERSION.tar.gz)
#   make clean

CC      ?= cc
TARGET  := build/codeosx
EPOCH   := $(shell date +%s)
VERSION := $(shell sed -n 's/^\#define CODEOSX_VERSION "\(.*\)"/\1/p' src/config.h)

UNAME_S := $(shell uname -s)

ifdef DEBUG
OPT     := -O0 -g
STRIP   :=
else
OPT     := -Os
STRIP   := 1
endif

ifdef SANITIZE
OPT     := -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined
SANLD   := -fsanitize=address,undefined
STRIP   :=
endif

ifdef OLD
WARN    := -Wall
GC_C    :=
GC_LD   :=
else
WARN    := -Wall -Wextra
GC_C    := -ffunction-sections -fdata-sections
ifeq ($(UNAME_S),Darwin)
GC_LD   := -Wl,-dead_strip
else
GC_LD   := -Wl,--gc-sections
endif
endif

CPPFLAGS_ALL := -Isrc -Isrc/bearssl/inc -DBUILD_EPOCH=$(EPOCH)L $(CPPFLAGS)
CFLAGS_ALL   := -std=gnu89 $(OPT) $(GC_C) $(CFLAGS)
LDFLAGS_ALL  := $(GC_LD) $(SANLD) $(LDFLAGS)

SOURCES := src/main.c src/config.c src/util.c src/cJSON.c \
           src/net.c src/http.c src/certs.c src/api.c src/sse.c src/msgstream.c \
           src/agent.c src/cli.c src/syntax.c src/terminal.c \
           src/tool_approval.c src/tool_display.c \
           src/tools/registry.c src/tools/files.c src/tools/shell.c \
           src/tools/ask_user.c src/tools/ask_user_ui.c \
           src/ui/ui_caps.c src/ui/ui_logo.c src/ui/ui_viewport.c
OBJECTS := $(SOURCES:%.c=build/obj/%.o)

BEARSSL_SRC := $(wildcard src/bearssl/src/*.c src/bearssl/src/*/*.c)
BEARSSL_OBJ := $(BEARSSL_SRC:%.c=build/obj/%.o)
BEARSSL_LIB := build/libbearssl.a

.PHONY: all clean test size release dist

all: $(TARGET)

$(TARGET): $(OBJECTS) $(BEARSSL_LIB)
	$(CC) $(CFLAGS_ALL) -o $@ $(OBJECTS) $(BEARSSL_LIB) $(LDFLAGS_ALL)
ifdef STRIP
	strip $@
endif
ifeq ($(UNAME_S),Darwin)
	@# arm64 binaries must be signed to run; ad-hoc is enough.
	@if [ "`uname -m`" = "arm64" ]; then codesign -s - -f $@ 2>/dev/null || true; fi
endif

build/obj/src/bearssl/%.o: src/bearssl/%.c
	@mkdir -p $(dir $@)
	@$(CC) -std=gnu89 $(OPT) $(GC_C) -w -Isrc/bearssl/inc -Isrc/bearssl/src $(CFLAGS) -c $< -o $@

build/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS_ALL) $(CFLAGS_ALL) $(WARN) -c $< -o $@

$(BEARSSL_LIB): $(BEARSSL_OBJ)
	@rm -f $@
	ar rc $@ $(BEARSSL_OBJ)
	ranlib $@

# Headers are few; rebuild everything when any changes.
$(OBJECTS): $(wildcard src/*.h src/tools/*.h src/ui/*.h) Makefile

size: $(TARGET)
	@ls -l $(TARGET) | awk '{print "binary: " $$5 " bytes"}'
	@size $(TARGET) 2>/dev/null || true

# Universal build for modern Macs: arm64 (macOS 11+) and x86_64 (10.13+).
release:
	$(MAKE) clean
	$(MAKE) CFLAGS="-arch arm64 -mmacosx-version-min=11.0" LDFLAGS="-arch arm64 -mmacosx-version-min=11.0" TARGET=build/codeosx-arm64
	rm -rf build/obj build/libbearssl.a
	$(MAKE) CFLAGS="-arch x86_64 -mmacosx-version-min=10.13" LDFLAGS="-arch x86_64 -mmacosx-version-min=10.13" TARGET=build/codeosx-x86_64
	lipo -create -output build/codeosx build/codeosx-arm64 build/codeosx-x86_64
	codesign -s - -f build/codeosx
	@ls -l build/codeosx

test: $(TARGET)
	@sh tests/run.sh

dist:
	@mkdir -p build
	git archive --prefix=codeosx-$(VERSION)/ -o build/codeosx-$(VERSION).tar.gz HEAD
	@ls -l build/codeosx-$(VERSION).tar.gz

clean:
	rm -rf build
