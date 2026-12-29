# Actlotus Actual kernel build
#
# Architecture-neutral core + per-architecture port + per-platform boot layer.
#   make ARCH=i386 PLATFORM=pc     build build/actual.elf
#   make run                       boot under QEMU and enter idle loop
#   make test                      boot with "selftest" on cmdline; exit = result
#
# To port Actual to another machine, implement include/actual/arch.h and
# include/actual/platform.h and select the new ARCH/PLATFORM pair here.

ARCH     ?= i386
PLATFORM ?= pc

ifeq ($(ARCH),i386)
  TARGET  ?= i386-unknown-none-elf
  ARCH_CFLAGS := -m32 -mno-mmx -mno-sse -mno-sse2 -mno-80387
  LD_EMU  ?= elf_i386
else
  $(error unsupported ARCH '$(ARCH)'; add a port under arch/$(ARCH) and update Makefile)
endif

CC      ?= clang
LD      ?= ld.lld
BUILD   ?= build
OBJDIR  := $(BUILD)/obj/$(ARCH)-$(PLATFORM)
ELF     := $(BUILD)/@KERNEL
LINKER  := platform/$(PLATFORM)/linker.ld

# Optional hook for linking built NetBSD rump kernel component archives:
#   make RUMP_LIBS="path/librumpvfs.a path/librumpfs_msdos.a ..."
RUMP_CFLAGS ?=
RUMP_LIBS   ?=

CFLAGS  := --target=$(TARGET) $(ARCH_CFLAGS) -std=gnu11 -O2 -g \
           -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
           -fno-builtin -fno-asynchronous-unwind-tables \
           -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
           -Iinclude -Iarch/$(ARCH) -Iplatform/$(PLATFORM) \
           -Ithird_party/netbsd/9p -Ithird_party/netbsd/nfs \
           -Ithird_party/netbsd/rump/include \
           $(RUMP_CFLAGS)
ASFLAGS := --target=$(TARGET) -m32 -g
LDFLAGS := -m $(LD_EMU) -nostdlib -T $(LINKER) --gc-sections

CORE_C_SRCS := $(shell find kern -name '*.c' | sort)
ARCH_C_SRCS := $(wildcard arch/$(ARCH)/*.c)
PLAT_C_SRCS := $(wildcard platform/$(PLATFORM)/*.c)
C_SRCS := $(CORE_C_SRCS) $(ARCH_C_SRCS) $(PLAT_C_SRCS)
S_SRCS := $(wildcard arch/$(ARCH)/*.s platform/$(PLATFORM)/*.s)
OBJS   := $(patsubst %.c,$(OBJDIR)/%.o,$(C_SRCS)) \
          $(patsubst %.s,$(OBJDIR)/%.o,$(S_SRCS))

QEMU       ?= qemu-system-x86_64
QEMUFLAGS  ?= -m 128M -display none -serial stdio -no-reboot \
              -device isa-debug-exit,iobase=0xf4,iosize=0x04
TESTFLAGS  ?= -append selftest
NETFLAGS   ?= -netdev user,id=n0 -device e1000,netdev=n0

.PHONY: all clean run run-net test check dirs

all: $(ELF)

dirs:
	@mkdir -p $(BUILD)/bin $(OBJDIR)

$(OBJDIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(OBJDIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(ELF): $(OBJS) $(LINKER)
	$(LD) $(LDFLAGS) -o $@ $(OBJS) $(RUMP_LIBS)

run: $(ELF)
	$(QEMU) $(QEMUFLAGS) -kernel $(ELF)

run-net: $(ELF)
	$(QEMU) $(QEMUFLAGS) $(NETFLAGS) -kernel $(ELF)

# The kernel writes 0x10 (QEMU isa-debug-exit status 0 -> exit 33) on success
# and 0x11 (exit 35) on failure when "selftest" is on the kernel cmdline.
test: $(ELF)
	@set +e; \
	timeout 30 $(QEMU) $(QEMUFLAGS) $(TESTFLAGS) -kernel $(ELF) > $(BUILD)/test.log 2>&1; \
	rc=$$?; \
	cat $(BUILD)/test.log; \
	if [ $$rc -eq 33 ]; then echo "ACTUAL SELFTEST: PASS"; exit 0; \
	else echo "ACTUAL SELFTEST: FAIL (qemu exit $$rc)"; exit 1; fi

check: test

clean:
	rm -rf $(OBJDIR) $(ELF) $(BUILD)/test.log $(BUILD)/obj

-include $(OBJS:.o=.d)
