# CodeOSX - a minimal agentic coding CLI for Mac OS X 10.0 and later
#
#   make                 build build/codeosx (size-optimised, stripped)
#   make OLD=1           for old toolchains (GCC 2.95 / 3.x, Mac OS X 10.0-10.3):
#                        no section garbage collection, no -Wextra
#   make DEBUG=1         -O0 -g, not stripped
#   make SANITIZE=1      -O1 -g with AddressSanitizer/UBSan (modern compilers)
#   make NOLTO=1         no link-time optimisation (on by default on macOS)
#   make HARDEN=1        keep stack protector / CET / unwind tables / RELRO (larger)
#   make SYSTLS=0        macOS: no system TLS (HTTPS only through pqpipe); for
#                        Mac OS X 10.0/10.1, whose SDKs lack SecureTransport
#   make NW=0            macOS: SecureTransport only, no Network.framework
#   make NOPIE=1         Linux only: non-PIE executable (no load-time relocations)
#   make release         macOS universal binary (arm64 + x86_64), needs Xcode
#   make test            docs check, then offline tests (no network, no API key)
#   make test-docs       docs check only: docs/ against the code (tests/docs.sh)
#   make fuzz            fuzz targets in build/fuzz/ (test code; see fuzz/README.md)
#   make fuzz-run        run each fuzz target for FUZZ_SECONDS (default 60)
#   make fuzz-check      run each fuzz target over its seed corpus once
#   make install         copy build/codeosx to PREFIX/bin (default /usr/local/bin)
#   make PREFIX=DIR      for make install: DIR/bin instead
#   make size            size report; fails at 128 KB (128000 bytes) or more
#   make dist            source tarball of HEAD (build/codeosx-VERSION.tar.gz)
#   make clean

CC      ?= cc
TARGET  := build/codeosx
PREFIX  ?= /usr/local
EPOCH   := $(shell date +%s)
VERSION := $(shell sed -n 's/^\#define CODEOSX_VERSION "\(.*\)"/\1/p' src/config.h)

UNAME_S := $(shell uname -s)

# $(call cc_flag,-fx) is -fx when $(CC) accepts it without a warning, else
# empty, so one Makefile serves GCC 2.95 through current clang. (-Werror:
# older clang only warns "argument unused" about flags it does not know.)
comma   := ,
cc_flag = $(shell if $(CC) -Werror $(1) -x c -c /dev/null -o /dev/null >/dev/null 2>&1; then echo "$(1)"; fi)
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
# Signed overflow wraps, and no vector code: a little smaller.
OPT     += $(call cc_flag,-fno-strict-overflow) $(call cc_flag,-fno-slp-vectorize)
# GCC: passes that copy code or values to save time (0.5 to 2 KB smaller).
OPT     += $(call cc_flag,-fno-move-loop-invariants -fno-tree-loop-im -fno-tree-sra \
             -fno-tree-vrp -fno-tree-dominator-opts -fno-guess-branch-probability -fno-shrink-wrap)
# LLVM: no function copied into its callers if that adds code. (Clang of Xcode 4
# does it even with -Oz: 8 KB with the same option for the linker below.)
CC_ONLY := $(call cc_flag,-mllvm -inline-threshold=0)
ifndef HARDEN
# Size: no unwind tables (C, no exceptions: ~20 KB of .eh_frame), no stack
# protector or CET landing pads (~5 KB), no compiler ident string.
OPT     += $(call cc_flag,-fno-asynchronous-unwind-tables) $(call cc_flag,-fno-unwind-tables)
OPT     += $(call cc_flag,-fno-stack-protector) $(call cc_flag,-fcf-protection=none)
OPT     += $(call cc_flag,-fomit-frame-pointer)
CC_ONLY += $(call cc_flag,-fno-ident)
endif
# Link-time optimisation: whole-program inlining and dead code (smaller).
# Darwin only: Apple's ar and ranlib take LTO objects; GNU ar needs gcc-ar.
ifndef NOLTO
ifeq ($(UNAME_S),Darwin)
OPT     += $(call ld_flag,-flto)
# Plain calls instead of tail calls (they share more code), and no vector
# registers to copy or clear small structs: arm64 -0.5 KB, x86_64 -0.6 KB.
OPT     += $(call cc_flag,-fno-optimize-sibling-calls) $(call cc_flag,-mno-implicit-float)
# Code generation happens at link time with LTO, so its options (LLVM's) go
# to the linker. All choose the smaller code over the faster: the outliner,
# tail merging, blocks left in source order, and constants and addresses
# computed where they are used, not kept in registers across a loop.
llvm_opt = $(call ld_flag,-flto -Wl$(comma)-mllvm$(comma)$(1))
LTO_LD  := $(call llvm_opt,-enable-machine-outliner=always) $(call llvm_opt,-tail-merge-size=1)
LTO_LD  += $(call llvm_opt,-disable-machine-licm) $(call llvm_opt,-consthoist-gep=true)
LTO_LD  += $(call llvm_opt,-disable-block-placement) $(call llvm_opt,-disable-lsr)
LTO_LD  += $(call llvm_opt,-inline-threshold=0)
endif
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
# One data segment instead of two (each costs a 16 KB page on arm64), and
# no export table (nothing links against us).
GC_LD   := -Wl,-dead_strip $(call ld_flag,-Wl$(comma)-no_data_const)
GC_LD   += $(call ld_flag,-Wl$(comma)-exported_symbol$(comma)_main)
# The code segment is nearly full (on arm64 it grows in steps of 16 KB) and the
# data segment is not: constant tables and the packed strings go there, all in
# one section (each has an 80-byte header).
GC_LD   += $(call ld_flag,-Wl$(comma)-rename_section$(comma)__TEXT$(comma)__const$(comma)__DATA$(comma)__data)
GC_LD   += $(call ld_flag,-Wl$(comma)-rename_section$(comma)__DATA$(comma)__const$(comma)__DATA$(comma)__data)
# No function-starts table (only debuggers and profilers read it).
GC_LD   += $(call ld_flag,-Wl$(comma)-no_function_starts)
# GCC 14 and later: its own library brings 2 KB for nested functions and
# thread-local variables, which nothing here uses, into every program.
ifndef SANITIZE
GC_LD   += $(if $(call cc_flag,-ftrampoline-impl=heap),$(call ld_flag,-nodefaultlibs -lSystem))
endif
# System functions are looked up at start, not at their first call: for a
# target before macOS 12 (make release) that saves about 1.8 KB of stubs.
# For a later one it saves nothing and the linker warns, so it is left out.
GC_LD   += $(if $(call ld_flag,$(LDFLAGS) -Wl$(comma)-fatal_warnings \
               -Wl$(comma)-bind_at_load),-Wl$(comma)-bind_at_load)
else
GC_LD   := -Wl,--gc-sections
ifndef DEBUG
GC_LD   += $(call ld_flag,-Wl$(comma)-O1) $(call ld_flag,-Wl$(comma)--build-id=none)
GC_LD   += $(call ld_flag,-Wl$(comma)-z$(comma)noseparate-code)
# arm64: work round a fault of the Cortex-A53 by changing the instruction, not
# with a stub, for which ld adds 4 KB at every place where it might happen.
GC_LD   += $(call ld_flag,-Wl$(comma)--fix-cortex-a53-843419=adr)
ifndef HARDEN
# No RELRO: it pads the data segment to a page boundary in the file, 30 KB
# with arm64's 64 KB pages (over the size limit). Pages stay 64 KB, so the
# binary still runs on every arm64 kernel.
GC_LD   += $(call ld_flag,-Wl$(comma)-z$(comma)norelro)
endif
ifdef NOPIE
OPT     += $(call cc_flag,-fno-pie)
GC_LD   += $(call ld_flag,-no-pie)
endif
endif
endif
endif

# HTTPS uses the system's TLS on macOS (see src/net.c): Network.framework
# where the compiler has blocks (clang) and the SDK has the framework (10.14
# and later; weak-linked, so 10.13 targets still start and use
# SecureTransport), else SecureTransport alone. Elsewhere,
# and with SYSTLS=0, HTTPS goes through the pqpipe program only.
TLS_C   :=
TLS_LD  :=
ifeq ($(UNAME_S),Darwin)
ifeq ($(SYSTLS),0)
TLS_C   := -DCODEOSX_NO_SYSTLS
else
TLS_LD  := -framework Security -framework CoreFoundation
ifneq ($(NW),0)
TLS_C   := $(call cc_flag,-fblocks)
endif
ifneq ($(TLS_C),)
TLS_C   := $(if $(call ld_flag,-weak_framework Network),$(TLS_C))
endif
ifneq ($(TLS_C),)
TLS_LD  += -weak_framework Network
else
TLS_C   := -DCODEOSX_NO_NW
endif
endif
# Frameworks a build does not call (arm64 has no SecureTransport) are dropped.
TLS_LD  += $(call ld_flag,-Wl$(comma)-dead_strip_dylibs)
endif

CPPFLAGS_ALL := -Isrc -DBUILD_EPOCH=$(EPOCH)L $(CPPFLAGS)
CFLAGS_ALL   := -std=gnu89 $(OPT) $(GC_C) $(TLS_C) $(CFLAGS)
LDFLAGS_ALL  := $(GC_LD) $(LTO_LD) $(SANLD) $(LDFLAGS) $(TLS_LD)

SOURCES := src/main.c src/config.c src/apikey.c src/util.c src/cJSON.c \
           src/net.c src/http.c src/api.c src/sse.c src/msgstream.c \
           src/agent.c src/repl.c src/lineedit.c src/spinner.c src/markdown.c src/syntax.c src/term.c \
           src/tool_display.c \
           src/tools/registry.c src/tools/files.c src/tools/shell.c \
           src/tools/ask_user.c src/tools/ask_user_ui.c src/strpack.c
OBJECTS := $(SOURCES:%.c=build/obj/%.o)

.PHONY: all install clean test test-docs size release dist fuzz fuzz-run fuzz-check FORCE

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(CFLAGS_ALL) -o $@ $(OBJECTS) $(LDFLAGS_ALL)
ifdef STRIP
	strip $@
endif
ifeq ($(UNAME_S),Darwin)
	@# arm64 binaries must be signed to run. The linker's ad-hoc signature
	@# survives strip (1.5 KB); codesign -f would write an 18 KB one. Other
	@# architectures (x86_64 built on an arm64 Mac) need no signature.
	@if lipo -info $@ 2>/dev/null | grep -q arm64; then codesign -v $@ 2>/dev/null || codesign -s - -f $@ 2>/dev/null || true; fi
endif

build/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS_ALL) $(CFLAGS_ALL) $(CC_ONLY) $(WARN) -c $< -o $@

# Headers are few; rebuild everything when any changes.
$(OBJECTS): $(wildcard src/*.h src/tools/*.h) Makefile

install: $(TARGET)
	@sh scripts/install.sh $(TARGET) "$(DESTDIR)$(PREFIX)/bin/codeosx"

# Every single-architecture binary must stay under 128 KB.
SIZE_LIMIT := 128000

size: $(TARGET)
	@ls -l $(TARGET) | awk '{print "binary: " $$5 " bytes"}'
	@size $(TARGET) 2>/dev/null || true
	@if lipo -info $(TARGET) 2>/dev/null | grep -q '^Architectures'; then exit 0; fi; \
	 n=`wc -c < $(TARGET)`; if [ $$n -ge $(SIZE_LIMIT) ]; then \
	     echo "$(TARGET): $$n bytes, over the $(SIZE_LIMIT)-byte limit"; exit 1; fi

# Universal build for modern Macs: arm64 (macOS 11+) and x86_64 (10.13+).
release:
	$(MAKE) clean
	$(MAKE) CFLAGS="-arch arm64 -mmacosx-version-min=11.0" LDFLAGS="-arch arm64 -mmacosx-version-min=11.0" TARGET=build/codeosx-arm64
	rm -rf build/obj
	$(MAKE) CFLAGS="-arch x86_64 -mmacosx-version-min=10.13" LDFLAGS="-arch x86_64 -mmacosx-version-min=10.13" TARGET=build/codeosx-x86_64
	lipo -create -output build/codeosx build/codeosx-arm64 build/codeosx-x86_64
	@# The objects are x86_64 now; drop them so a plain make starts clean.
	rm -rf build/obj
	@ls -l build/codeosx build/codeosx-arm64 build/codeosx-x86_64
	@for f in build/codeosx-arm64 build/codeosx-x86_64; do n=`wc -c < $$f`; \
	     if [ $$n -ge $(SIZE_LIMIT) ]; then echo "$$f: $$n bytes, over the limit"; exit 1; fi; done

test: $(TARGET)
	@sh tests/docs.sh $(TARGET)
	@sh tests/run.sh $(TARGET)

test-docs: $(TARGET)
	@sh tests/docs.sh $(TARGET)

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
FUZZ_CPP     := -Isrc -Ifuzz -DBUILD_EPOCH=$(EPOCH)L $(CPPFLAGS)
# fuzz_http defines the net_* functions itself (net.c is not under test).
FUZZ_LIB_SRC := $(filter-out src/main.c src/net.c,$(SOURCES))
FUZZ_LIB_OBJ := $(FUZZ_LIB_SRC:%.c=$(FUZZ_DIR)/obj/%.o)
FUZZ_BINS    := $(FUZZ_TARGETS:%=$(FUZZ_DIR)/fuzz_%)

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

.SECONDARY: $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o)

$(FUZZ_DIR)/fuzz_%: $(FUZZ_DIR)/obj/fuzz/fuzz_%.o $(FUZZ_DIR)/obj/fuzz/common.o $(FUZZ_MAIN) \
                    $(FUZZ_DIR)/libcodeosx.a
	$(CC) $(FUZZ_CFLAGS) $(FUZZ_LDMAIN) -o $@ $< $(FUZZ_DIR)/obj/fuzz/common.o $(FUZZ_MAIN) \
	    $(FUZZ_DIR)/libcodeosx.a $(LDFLAGS)

$(FUZZ_LIB_OBJ) $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o): \
    $(wildcard src/*.h src/tools/*.h) Makefile
$(FUZZ_LIB_OBJ) $(FUZZ_TARGETS:%=$(FUZZ_DIR)/obj/fuzz/fuzz_%.o) \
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
