# Emulator build. Guest programs and tests have their own Makefiles:
#   make -C program        build guest ELFs
#   make -C tests run      build and run the test suite
# Everything is written to one build folder, shared with the sub-makes.

BUILD ?= $(CURDIR)/build
export BUILD

CC      := cc
AR      := gcc-ar # LTO objects need the plugin-aware archiver
CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy

CFLAGS  := -O3 -g -Wall -Wextra -Werror -flto -MMD -MP -Iinc -Iinc/devices
LDFLAGS := -O3 -g -flto

SRCS := $(wildcard src/*.c src/devices/*.c)
OBJS := $(SRCS:%.c=$(BUILD)/obj/%.o)
LIB  := $(BUILD)/libriscvemu.a # everything but main(), linked by the tests too
EMU  := $(BUILD)/main

HOST_C_FILES := main.c $(SRCS) $(wildcard tests/*.c)
FORMAT_FILES := $(HOST_C_FILES) $(wildcard inc/*.h inc/devices/*.h \
                                        program/*.c program/src/*.c program/inc/*.h)

all: $(EMU)

lib: $(LIB)

$(EMU): $(BUILD)/obj/main.o $(LIB)
	$(CC) $(LDFLAGS) $^ -o $@

$(LIB): $(OBJS)
	@rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/obj/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

run_program: $(EMU)
	@$(MAKE) --no-print-directory -C program
	$(EMU) $(BUILD)/program/main.elf

run_tests:
	@$(MAKE) --no-print-directory -C tests run

format:
	$(CLANG_FORMAT) -i $(FORMAT_FILES)

lint:
	$(CLANG_TIDY) $(HOST_C_FILES) -- \
		-Iinc -Iinc/devices \
		-DPROGRAM_DIR='"$(BUILD)/program"'

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d) $(BUILD)/obj/main.d

.PHONY: all lib run_program run_tests format lint clean
