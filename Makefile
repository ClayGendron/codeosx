# CodeOSX - a minimal agentic coding CLI for Mac OS X 10.0 and later
#
#   make                 build build/codeosx (size-optimised, stripped)
#   make OLD=1           for old toolchains (GCC 2.95 / 3.x, Mac OS X 10.0-10.3):
#                        no section garbage collection, no -Wextra
#   make DEBUG=1         -O0 -g, not stripped
#   make SANITIZE=1      DEBUG plus AddressSanitizer/UBSan (modern compilers)
#   make LTO=1           link-time optimisation (-flto): about 4 KB smaller
#   make TLS_SMALL=1     generic-code P-256 (~10 KB smaller, ~1.5 ms slower handshake)
#   make HARDEN=1        keep stack protector / CET / unwind tables (larger)
#   make NOPIE=1         Linux only: non-PIE executable (no load-time relocations)
#   make release         macOS universal binary (arm64 + x86_64), needs Xcode
#   make test            offline tests (no network, no API key)
#   make fuzz            fuzz targets in build/fuzz/ (test code; see fuzz/README.md)
#   make fuzz-run        run each fuzz target for FUZZ_SECONDS (default 60)
#   make fuzz-check      run each fuzz target over its seed corpus once
#   make size            size report
#   make dist            source tarball of HEAD (build/codeosx-VERSION.tar.gz)
#   make clean

CC      ?= cc
TARGET  := build/codeosx
EPOCH   := $(shell date +%s)
VERSION := $(shell sed -n 's/^\#define CODEOSX_VERSION "\(.*\)"/\1/p' src/config.h)

UNAME_S := $(shell uname -s)

# $(call cc_flag,-fx) is -fx when $(CC) accepts it, else empty, so one
# Makefile serves GCC 2.95 through current clang.
comma   := ,
cc_flag = $(shell if $(CC) $(1) -x c -c /dev/null -o /dev/null >/dev/null 2>&1; then echo "$(1)"; fi)
ld_flag = $(shell if echo 'int main(void){return 0;}' | $(CC) -x c - $(1) -o /dev/null >/dev/null 2>&1; then echo "$(1)"; fi)

ifdef DEBUG
OPT     := -O0 -g
STRIP   :=
else
# -Oz (clang, GCC 12+) is ~2 KB smaller than -Os; handshake cost unchanged.
# (No $(or): Mac OS X 10.0 ships GNU make 3.79.)
OPT     := $(call cc_flag,-Oz)
ifeq ($(OPT),)
OPT     := -Os
endif
STRIP   := 1
ifndef HARDEN
# Size: no unwind tables (C, no exceptions: ~20 KB of .eh_frame), no stack
# protector or CET landing pads (~5 KB), no compiler ident string.
OPT     += $(call cc_flag,-fno-asynchronous-unwind-tables) $(call cc_flag,-fno-unwind-tables)
OPT     += $(call cc_flag,-fno-stack-protector) $(call cc_flag,-fcf-protection=none)
CC_ONLY := $(call cc_flag,-fno-ident)
endif
ifdef LTO
LTO_FLAG := $(call cc_flag,-flto=auto)
ifeq ($(LTO_FLAG),)
LTO_FLAG := -flto
endif
OPT     += $(LTO_FLAG)
endif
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
ifndef DEBUG
GC_LD   += $(call ld_flag,-Wl$(comma)-O1) $(call ld_flag,-Wl$(comma)--build-id=none)
GC_LD   += $(call ld_flag,-Wl$(comma)-z$(comma)noseparate-code)
ifdef NOPIE
OPT     += $(call cc_flag,-fno-pie)
GC_LD   += $(call ld_flag,-no-pie)
endif
endif
endif
endif

ifdef TLS_SMALL
TLS_DEFS := -DCODEOSX_TLS_EC=1
endif

# The saved API key goes in the Keychain on 10.6+ builds (src/apikey.c).
ifeq ($(UNAME_S),Darwin)
ifndef OLD
SYSLIBS := -framework Security -framework CoreFoundation
endif
endif

CPPFLAGS_ALL := -Isrc -Isrc/bearssl/inc -DBUILD_EPOCH=$(EPOCH)L $(TLS_DEFS) $(CPPFLAGS)
CFLAGS_ALL   := -std=gnu89 $(OPT) $(GC_C) $(CFLAGS)
LDFLAGS_ALL  := $(GC_LD) $(SANLD) $(LDFLAGS) $(SYSLIBS)

SOURCES := src/main.c src/config.c src/apikey.c src/util.c src/cJSON.c \
           src/net.c src/http.c src/certs.c src/api.c src/sse.c src/msgstream.c \
           src/agent.c src/repl.c src/spinner.c src/markdown.c src/syntax.c src/term.c \
           src/tool_approval.c src/tool_display.c \
           src/tools/registry.c src/tools/files.c src/tools/shell.c \
           src/tools/ask_user.c src/tools/ask_user_ui.c \
           src/ui/ui_logo.c src/ui/ui_viewport.c
OBJECTS := $(SOURCES:%.c=build/obj/%.o)

BEARSSL_SRC := $(wildcard src/bearssl/src/*.c src/bearssl/src/*/*.c)
BEARSSL_OBJ := $(BEARSSL_SRC:%.c=build/obj/%.o)
BEARSSL_LIB := build/libbearssl.a

.PHONY: all clean test size release dist fuzz fuzz-run fuzz-check FORCE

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
	@$(CC) -std=gnu89 $(OPT) $(CC_ONLY) $(GC_C) -w -Isrc/bearssl/inc -Isrc/bearssl/src $(CFLAGS) -c $< -o $@

build/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS_ALL) $(CFLAGS_ALL) $(CC_ONLY) $(WARN) -c $< -o $@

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

# ------------------------------------------------------------------
# Fuzzing (test code only, never linked into build/codeosx)
#
#   make fuzz                          gcc/clang + ASan/UBSan + portable driver
#   make fuzz CC=clang FUZZ_ENGINE=libfuzzer   libFuzzer (needs compiler-rt)
#   make fuzz-run FUZZ_SECONDS=60      each target for that long; stops at the
#                                      first crash (input in build/fuzz/artifacts/)
#   make fuzz-check                    seed corpora only (regression run)
# ------------------------------------------------------------------

FUZZ_TARGETS := sse msgstream http json markdown markdown_plain utf8 files
FUZZ_ENGINE  ?= driver
FUZZ_SECONDS ?= 60
FUZZ_FLAGS   ?=
FUZZ_DIR     ?= build/fuzz

# Probe the compiler only when a fuzz goal was asked for (plain builds skip it).
ifneq ($(filter fuzz%,$(MAKECMDGOALS)),)
FUZZ_SAN := $(call ld_flag,-fsanitize=address$(comma)undefined)
ifneq ($(FUZZ_SAN),)
FUZZ_SAN += $(call cc_flag,-fno-sanitize-recover=all)
endif
ifeq ($(FUZZ_ENGINE),libfuzzer)
FUZZ_COV    := -fsanitize=fuzzer-no-link
FUZZ_LDMAIN := -fsanitize=fuzzer
else
FUZZ_COV    := $(call cc_flag,-fsanitize-coverage=trace-pc)
endif
endif
ifneq ($(FUZZ_ENGINE),libfuzzer)
FUZZ_MAIN   := $(FUZZ_DIR)/obj/fuzz/driver.o
endif

FUZZ_CFLAGS  := -std=gnu89 -O1 -g -fno-omit-frame-pointer $(FUZZ_SAN) $(CFLAGS)
FUZZ_CPP     := -Isrc -Isrc/bearssl/inc -Ifuzz -DBUILD_EPOCH=$(EPOCH)L $(TLS_DEFS) $(CPPFLAGS)
FUZZ_LIB_SRC := $(filter-out src/main.c,$(SOURCES))
FUZZ_LIB_OBJ := $(FUZZ_LIB_SRC:%.c=$(FUZZ_DIR)/obj/%.o)
FUZZ_BINS    := $(FUZZ_TARGETS:%=$(FUZZ_DIR)/fuzz_%)
FUZZ_BEARSSL_OBJ := $(BEARSSL_SRC:%.c=$(FUZZ_DIR)/obj/%.o)

fuzz: $(FUZZ_BINS)

# Rebuild everything when the engine, compiler or flags change (the stamp is
# rewritten only then, so make sees it as newer only then).
FUZZ_STAMP := $(FUZZ_DIR)/config
FUZZ_CFG   := $(FUZZ_ENGINE) $(CC) $(CFLAGS) $(CPPFLAGS)
$(FUZZ_STAMP): FORCE
	@mkdir -p $(FUZZ_DIR)
	@if [ "`cat $@ 2>/dev/null`" != "$(FUZZ_CFG)" ]; then echo "$(FUZZ_CFG)" > $@; fi
FORCE:

# Library code under test: instrumented for coverage.
$(FUZZ_DIR)/obj/src/bearssl/%.o: src/bearssl/%.c
	@mkdir -p $(dir $@)
	@$(CC) -std=gnu89 -O1 -w -Isrc/bearssl/inc -Isrc/bearssl/src $(CFLAGS) -c $< -o $@

$(FUZZ_DIR)/obj/src/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(FUZZ_CPP) $(FUZZ_CFLAGS) $(FUZZ_COV) $(WARN) -c $< -o $@

# Targets are instrumented too; the driver and helpers are not.
$(FUZZ_DIR)/obj/fuzz/fuzz_%.o: fuzz/fuzz_%.c fuzz/fuzz.h
	@mkdir -p $(dir $@)
	$(CC) $(FUZZ_CPP) $(FUZZ_CFLAGS) $(FUZZ_COV) $(WARN) -c $< -o $@

$(FUZZ_DIR)/obj/fuzz/fuzz_markdown_plain.o: fuzz/fuzz_markdown.c fuzz/fuzz.h
	@mkdir -p $(dir $@)
	$(CC) $(FUZZ_CPP) $(FUZZ_CFLAGS) $(FUZZ_COV) $(WARN) -DFUZZ_MD_PLAIN -c $< -o $@

$(FUZZ_DIR)/obj/fuzz/driver.o $(FUZZ_DIR)/obj/fuzz/common.o: $(FUZZ_DIR)/obj/fuzz/%.o: fuzz/%.c fuzz/fuzz.h
	@mkdir -p $(dir $@)
	$(CC) $(FUZZ_CPP) $(FUZZ_CFLAGS) $(WARN) -c $< -o $@

$(FUZZ_DIR)/libcodeosx.a: $(FUZZ_LIB_OBJ)
	@rm -f $@
	@ar rc $@ $(FUZZ_LIB_OBJ)
	ranlib $@

$(FUZZ_DIR)/libbearssl.a: $(FUZZ_BEARSSL_OBJ)
	@rm -f $@
	@ar rc $@ $(FUZZ_BEARSSL_OBJ)
	ranlib $@

.SECONDARY: $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o)

# fuzz_http defines the net_* functions itself, so net.o is never pulled in.
$(FUZZ_DIR)/fuzz_%: $(FUZZ_DIR)/obj/fuzz/fuzz_%.o $(FUZZ_DIR)/obj/fuzz/common.o $(FUZZ_MAIN) \
                    $(FUZZ_DIR)/libcodeosx.a $(FUZZ_DIR)/libbearssl.a
	$(CC) $(FUZZ_CFLAGS) $(FUZZ_LDMAIN) -o $@ $< $(FUZZ_DIR)/obj/fuzz/common.o $(FUZZ_MAIN) \
	    $(FUZZ_DIR)/libcodeosx.a $(FUZZ_DIR)/libbearssl.a $(LDFLAGS)

$(FUZZ_LIB_OBJ) $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o): \
    $(wildcard src/*.h src/tools/*.h src/ui/*.h) Makefile
$(FUZZ_LIB_OBJ) $(FUZZ_BEARSSL_OBJ) $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o) \
    $(FUZZ_DIR)/obj/fuzz/driver.o $(FUZZ_DIR)/obj/fuzz/common.o: $(FUZZ_STAMP)

# New inputs go to build/fuzz/corpus/<target> (libFuzzer writes the first
# directory); fuzz/corpus/<target> holds the committed seeds and regressions.
fuzz-run: fuzz
	@mkdir -p $(FUZZ_DIR)/artifacts
	@for t in $(FUZZ_TARGETS); do \
	    c=$${t%_plain}; mkdir -p $(FUZZ_DIR)/corpus/$$t; \
	    d=; if [ -f fuzz/dict/$$c.dict ]; then d=-dict=fuzz/dict/$$c.dict; fi; \
	    echo "== fuzz_$$t ($(FUZZ_SECONDS) s)"; \
	    $(FUZZ_DIR)/fuzz_$$t -max_total_time=$(FUZZ_SECONDS) -timeout=25 -max_len=8192 \
	        -print_final_stats=1 $$d -artifact_prefix=$(FUZZ_DIR)/artifacts/fuzz_$$t- \
	        $(FUZZ_FLAGS) $(FUZZ_DIR)/corpus/$$t fuzz/corpus/$$c || exit 1; \
	done

fuzz-check: fuzz
	@mkdir -p $(FUZZ_DIR)/artifacts
	@for t in $(FUZZ_TARGETS); do \
	    c=$${t%_plain}; \
	    $(FUZZ_DIR)/fuzz_$$t -runs=0 -artifact_prefix=$(FUZZ_DIR)/artifacts/fuzz_$$t- \
	        fuzz/corpus/$$c || exit 1; \
	done
