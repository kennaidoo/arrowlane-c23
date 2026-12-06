CC ?= gcc
CSTD := -std=c23
WARN := -Wall -Wextra -Wpedantic -Wshadow -Wvla -Wstrict-prototypes -Werror
OPT ?= -O2 -g
# Strict ISO C23 hides the POSIX declarations. This project is Linux only, so it
# asks for POSIX 2008, the default source set, and GNU source (glibc declares
# strtod_l only under _GNU_SOURCE).
CPPFLAGS := -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D_FORTIFY_SOURCE=3 -Iinclude
CFLAGS := $(CSTD) $(WARN) $(OPT) -fstack-protector-strong -fPIE
LDFLAGS := -pie -Wl,-z,relro,-z,now
LDLIBS := -lzstd -pthread

BUILD := build
LIB_SRC := $(filter-out src/aln_cli.c,$(wildcard src/*.c))
TEST_SRC := tests/main.c tests/support.c $(wildcard tests/test_*.c)
LIB_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(LIB_SRC))
TEST_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(TEST_SRC))

.PHONY: all test asan-test fuzz fuzz-deterministic gate alloc-test clean

all: $(BUILD)/aln

$(BUILD)/aln: $(LIB_OBJ) $(BUILD)/src/aln_cli.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
	@echo "built $@"

$(BUILD)/tests/run: $(LIB_OBJ) $(TEST_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

test: $(BUILD)/tests/run
	./$(BUILD)/tests/run

$(BUILD)/tests/alloc_fail: $(LIB_OBJ) $(BUILD)/tests/alloc_main.o $(BUILD)/tests/alloc_fail.o $(BUILD)/tests/alloc_hooks.o
	$(CC) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
	  -o $@ $^ $(LDLIBS)

alloc-test: $(BUILD)/tests/alloc_fail
	./$(BUILD)/tests/alloc_fail

fuzz:
	@mkdir -p $(BUILD)
	clang $(CPPFLAGS) -std=c23 -g -O1 -fsanitize=fuzzer,address,undefined \
	  tests/fuzz_frame.c $(LIB_SRC) -lzstd -pthread -o $(BUILD)/fuzz_frame
	./$(BUILD)/fuzz_frame -runs=100000 -max_len=8192

fuzz-deterministic: $(BUILD)/aln
	./$(BUILD)/aln fuzz --iterations 20000

gate: all
	bash scripts/gate.sh

asan-test: OPT := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
asan-test: LDFLAGS += -fsanitize=address,undefined
asan-test: clean test

clean:
	rm -rf $(BUILD)

AR := ar
PREFIX ?= /usr/local
VERSION := 0.4.0

.PHONY: lib

lib: $(BUILD)/libaln.a

$(BUILD)/libaln.a: $(LIB_OBJ)
	$(AR) rcs $@ $^
	@echo "built $@"

.PHONY: install

install: all lib
	install -d $(DESTDIR)$(PREFIX)/lib/pkgconfig $(DESTDIR)$(PREFIX)/include $(DESTDIR)$(PREFIX)/bin
	install -m 644 $(BUILD)/libaln.a $(DESTDIR)$(PREFIX)/lib/libaln.a
	install -m 644 include/aln.h $(DESTDIR)$(PREFIX)/include/aln.h
	install -m 755 $(BUILD)/aln $(DESTDIR)$(PREFIX)/bin/aln
	sed -e 's|@PREFIX@|$(PREFIX)|g' -e 's|@VERSION@|$(VERSION)|g' aln.pc.in > $(DESTDIR)$(PREFIX)/lib/pkgconfig/arrowlane-c23.pc

-include $(LIB_OBJ:.o=.d) $(TEST_OBJ:.o=.d) $(BUILD)/tests/alloc_*.d

.PHONY: conformance-check

conformance-check: all
	@bash scripts/conformance_check.sh

.PHONY: lint

lint:
	@bash scripts/lint.sh

.PHONY: lint-staged

lint-staged:
	@bash scripts/lint.sh --staged

.PHONY: coverage

coverage:
	@$(MAKE) --no-print-directory clean
	@$(MAKE) --no-print-directory OPT="-O1 -g --coverage" LDFLAGS="-pie --coverage"
	@$(MAKE) --no-print-directory OPT="-O1 -g --coverage" LDFLAGS="-pie --coverage" test
	@mkdir -p $(BUILD)/coverage
	@cd $(BUILD)/coverage && gcov -o ../src ../../src/*.c 2>/dev/null > full.txt
	@python3 scripts/coverage_total.py $(BUILD)/coverage/full.txt
