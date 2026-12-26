# MiniOS build file.
#
#   make            build the simulator          make test      build and run tests
#   make run        start the shell              make sanitize  tests under ASan + UBSan
#   make demo       run a scripted session       make valgrind  tests under Valgrind
#   make clean      remove build/
#
# DEMO=<name> selects examples/<name>.txt for `make demo`.
#
# MODE=debug (default) | release | sanitize. On Windows use mingw32-make.
# Each platform and mode has its own output directory, so objects never mix.

MODE   ?= debug
DEMO   ?= basic_session
CSTD   := -std=c11
WARN   := -Wall -Wextra -Wpedantic -Werror -Wshadow -Wstrict-prototypes \
          -Wmissing-prototypes -Wformat=2
CC     := gcc

ifeq ($(MODE),debug)
  OPT := -g -O0
else ifeq ($(MODE),release)
  OPT := -O2
else ifeq ($(MODE),sanitize)
  OPT := -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined \
         -fno-sanitize-recover=all
else
  $(error Unknown MODE '$(MODE)': use debug, release or sanitize)
endif

ifeq ($(OS),Windows_NT)
  # Always use cmd.exe so the build works with or without a Unix shell in PATH.
  SHELL    := cmd.exe
  PLATFORM := windows
  EXE      := .exe
  native    = $(subst /,\,$(1))
  mkdir_p   = if not exist "$(call native,$(1))" mkdir "$(call native,$(1))"
  rm_rf     = if exist "$(call native,$(1))" rmdir /s /q "$(call native,$(1))"
else
  PLATFORM := linux
  EXE      :=
  native    = $(1)
  mkdir_p   = mkdir -p "$(1)"
  rm_rf     = rm -rf "$(1)"
endif

BUILD  := build/$(PLATFORM)-$(MODE)
CFLAGS := $(CSTD) $(WARN) $(OPT) -Isrc
BIN    := $(BUILD)/minios$(EXE)

LIB_SRC := $(wildcard src/common/*.c src/filesystem/*.c src/kernel/*.c src/process/*.c \
                      src/cpu/*.c src/memory/*.c src/scheduler/*.c \
                      src/shell/*.c)
LIB_OBJ := $(LIB_SRC:%.c=$(BUILD)/%.o)
MAIN_OBJ := $(BUILD)/src/main.o
TESTS    := test_utils test_parser test_process test_cpu test_memory \
            test_execution test_filesystem test_scheduler test_shell
TEST_BIN := $(TESTS:%=$(BUILD)/tests/%$(EXE))
TEST_OBJ := $(TESTS:%=$(BUILD)/tests/%.o)
OBJ_DIRS := $(patsubst %/,%,$(sort $(dir $(LIB_OBJ) $(MAIN_OBJ) $(TEST_OBJ))))

.PHONY: all run demo test sanitize valgrind clean
.SECONDARY: $(TEST_OBJ)

all: $(BIN)

$(BIN): $(MAIN_OBJ) $(LIB_OBJ)
	$(CC) $(OPT) $^ -o $@

$(BUILD)/tests/%$(EXE): $(BUILD)/tests/%.o $(LIB_OBJ)
	$(CC) $(OPT) $^ -o $@

$(BUILD)/%.o: %.c Makefile | $(OBJ_DIRS)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJ_DIRS):
	@$(call mkdir_p,$@)

run: $(BIN)
	@$(call native,$(BIN))

demo: $(BIN)
	@$(call native,$(BIN)) < $(call native,examples/$(DEMO).txt)

# One target per test program, so `make -j test` runs them in parallel.
# Each program receives a directory where it may create temporary files.
RUN_TESTS := $(TESTS:%=run-%)
.PHONY: $(RUN_TESTS)
test: $(RUN_TESTS)
$(RUN_TESTS): run-%: $(BUILD)/tests/%$(EXE)
	@$(TEST_WRAPPER) $(call native,$<) $(BUILD)/tests

sanitize:
	@$(MAKE) MODE=sanitize test

valgrind:
	@$(MAKE) MODE=debug test TEST_WRAPPER="valgrind -q --leak-check=full --show-leak-kinds=all --error-exitcode=1"

clean:
	@$(call rm_rf,build)

-include $(LIB_OBJ:.o=.d) $(MAIN_OBJ:.o=.d) $(TEST_OBJ:.o=.d)
