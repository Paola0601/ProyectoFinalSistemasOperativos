# Makefile de compilacion y ejecucion de miniOS.
CC      := gcc
LD      := ld
GRUB    ?= grub-mkrescue
QEMU    ?= qemu-system-i386

BUILD   := build
SRC     := src
ISODIR  := $(BUILD)/iso
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/miniOS.iso

CFLAGS  := -m32 -std=gnu11 -O2 -Wall -Wextra \
           -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
           -fno-builtin -fno-asynchronous-unwind-tables -fno-unwind-tables \
           -I$(SRC) -mgeneral-regs-only

ASFLAGS := -m32
DEPFLAGS := -MMD -MP
LDFLAGS := -m elf_i386 -T linker.ld -nostdlib -z noexecstack --no-warn-rwx-segments

C_SOURCES   := $(wildcard $(SRC)/*.c)
ASM_SOURCES := $(wildcard $(SRC)/*.S)
OBJECTS     := $(patsubst $(SRC)/%.c,$(BUILD)/%.o,$(C_SOURCES)) \
               $(patsubst $(SRC)/%.S,$(BUILD)/%.o,$(ASM_SOURCES))

.PHONY: all iso run run-nox clean exception-int3 exception-ud2

all: $(ISO)

$(BUILD)/%.o: $(SRC)/%.c Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC)/%.S Makefile | $(BUILD)
	$(CC) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(KERNEL): $(OBJECTS) linker.ld | $(BUILD)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "==> Kernel enlazado: $@"

iso: $(ISO)

exception-int3:
	$(MAKE) BUILD=$(BUILD)/int3 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_INT3" iso

exception-ud2:
	$(MAKE) BUILD=$(BUILD)/ud2 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_UD2" iso

$(ISO): $(KERNEL) boot/grub/grub.cfg
	@rm -rf $(ISODIR)
	@mkdir -p $(ISODIR)/boot/grub
	@cp $(KERNEL) $(ISODIR)/boot/kernel.elf
	@cp boot/grub/grub.cfg $(ISODIR)/boot/grub/grub.cfg
	$(GRUB) -o $@ $(ISODIR)
	@echo "==> ISO arrancable: $@"

run: $(ISO)
	$(QEMU) -cdrom $(ISO) -m 128M

run-nox: $(ISO)
	$(QEMU) -cdrom $(ISO) -m 128M -display none -serial stdio -no-reboot

clean:
	rm -rf $(BUILD)

$(BUILD):
	mkdir -p $(BUILD)

-include $(OBJECTS:.o=.d)
