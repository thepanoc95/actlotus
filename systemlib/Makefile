# Actual systemlib build
#
# Portable core: src/*.c
# Public ABI:    include/
# Backends:      backend/host   (freestanding raw Linux syscalls)
#                backend/actual (Actual kernel call contract)
# Arch support:  arch/<arch>/   (setjmp, entry stubs)
#
# Build a host (native) library and test binary:
#   make test
# Build the target library (default i386):
#   make target
# Build both:
#   make all

CC      := clang
AR      := $(shell command -v llvm-ar >/dev/null 2>&1 && echo llvm-ar || echo ar)
RANLIB  := $(shell command -v llvm-ranlib >/dev/null 2>&1 && echo llvm-ranlib || echo ranlib)

UNAME_M := $(shell uname -m)
HOST_ARCH ?= $(shell echo $(UNAME_M) | sed -e 's/arm64/aarch64/' -e 's/amd64/x86_64/')
TARGET  ?= i386

BUILD   ?= build

COMMON_CFLAGS := -std=c11 -O2 -g -ffreestanding -fno-builtin \
	-fno-stack-protector \
	-Wall -Wextra -Wno-unused-parameter -Iinclude

HOST_CFLAGS  := $(COMMON_CFLAGS) -fPIE
HOST_ASFLAGS := -fPIE -Iinclude

TARGET_TRIPLE_i386 := i386-unknown-none-elf
TARGET_TRIPLE := $(TARGET_TRIPLE_$(TARGET))
ifeq ($(TARGET_TRIPLE),)
$(error unsupported TARGET '$(TARGET)' (supported: i386))
endif

TARGET_CFLAGS := $(COMMON_CFLAGS) --target=$(TARGET_TRIPLE) \
	-fno-pic -fno-pie -mno-sse -mno-mmx -msoft-float
TARGET_ASFLAGS := --target=$(TARGET_TRIPLE) -fno-pic -fno-pie -Iinclude

CORE_SRCS := $(wildcard src/*.c)

HOST_OBJ := $(BUILD)/host/obj
HOST_SRCS := $(CORE_SRCS) backend/host/backend.c \
	arch/$(HOST_ARCH)/setjmp.S arch/$(HOST_ARCH)/host.S
HOST_OBJS := $(patsubst %.c,$(HOST_OBJ)/%.o,$(filter %.c,$(HOST_SRCS))) \
	$(patsubst %.S,$(HOST_OBJ)/%.o,$(filter %.S,$(HOST_SRCS)))
HOST_LIB := $(BUILD)/host/libactualsys.a
HOST_TEST := $(BUILD)/host/test_core

TARGET_OBJ := $(BUILD)/$(TARGET)/obj
TARGET_SRCS := $(CORE_SRCS) backend/actual/backend.c \
	arch/$(TARGET)/setjmp.S arch/$(TARGET)/syscall.S
TARGET_OBJS := $(patsubst %.c,$(TARGET_OBJ)/%.o,$(filter %.c,$(TARGET_SRCS))) \
	$(patsubst %.S,$(TARGET_OBJ)/%.o,$(filter %.S,$(TARGET_SRCS)))
TARGET_LIB := $(BUILD)/$(TARGET)/libactualsys.a

.PHONY: all host target test clean

all: host target

host: $(HOST_LIB)

target: $(TARGET_LIB)

$(HOST_OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -c $< -o $@

$(HOST_OBJ)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(HOST_ASFLAGS) -c $< -o $@

$(HOST_LIB): $(HOST_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcs $@ $^

$(TARGET_OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(TARGET_CFLAGS) -c $< -o $@

$(TARGET_OBJ)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(TARGET_ASFLAGS) -c $< -o $@

$(TARGET_LIB): $(TARGET_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	$(AR) rcs $@ $^

$(HOST_TEST): tests/test_core.c $(HOST_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(HOST_CFLAGS) -nostdlib -Wl,-pie -Wl,-e,_start \
		-o $@ tests/test_core.c $(HOST_LIB)

test: $(HOST_TEST)
	./$(HOST_TEST)

clean:
	rm -rf $(BUILD)
