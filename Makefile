# Makefile de compilacion y ejecucion de miniOS.
CC      := gcc
CXX     := g++
LD      := ld
GRUB    ?= grub-mkrescue
QEMU    ?= qemu-system-i386
PYTHON  ?= python3

BUILD   := build
SRC     := src
ISODIR  := $(BUILD)/iso
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/miniOS.iso

KERNEL_FLAGS := -m32 -O2 -Wall -Wextra \
           -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
           -fno-builtin -fno-asynchronous-unwind-tables -fno-unwind-tables \
           -I$(SRC) -mgeneral-regs-only
CFLAGS   := $(KERNEL_FLAGS) -std=gnu11
CXXFLAGS := $(KERNEL_FLAGS) -std=gnu++17 -fno-exceptions -fno-rtti

ASFLAGS := -m32
DEPFLAGS := -MMD -MP
LDFLAGS := -m elf_i386 -T linker.ld -nostdlib -z noexecstack --no-warn-rwx-segments

C_SOURCES   := $(wildcard $(SRC)/*.c)
CXX_SOURCES := $(wildcard $(SRC)/*.cpp)
ASM_SOURCES := $(wildcard $(SRC)/*.S)
OBJECTS     := $(patsubst $(SRC)/%.c,$(BUILD)/%.o,$(C_SOURCES)) \
               $(patsubst $(SRC)/%.cpp,$(BUILD)/%.o,$(CXX_SOURCES)) \
               $(patsubst $(SRC)/%.S,$(BUILD)/%.o,$(ASM_SOURCES))

ifeq ($(TASK_CONTEXT_DEMO),1)
OBJECTS += $(BUILD)/task_context_demo.o $(BUILD)/task_context_registers.o
endif

ifeq ($(SCHEDULER_TEST),1)
OBJECTS += $(BUILD)/scheduler_checks.o $(BUILD)/scheduler_registers.o $(BUILD)/scheduler_memory.o
endif

ifeq ($(BLOCKING_TEST),1)
OBJECTS += $(BUILD)/blocking_checks.o
endif

ifeq ($(SYNC_TEST),1)
OBJECTS += $(BUILD)/semaphore_checks.o
endif

ifeq ($(DEADLOCK_TEST),1)
OBJECTS += $(BUILD)/deadlock_checks.o
endif

ifeq ($(PROCESS_TEST),1)
OBJECTS += $(BUILD)/process_checks.o
endif

.PHONY: all iso run run-nox clean exception-int3 exception-ud2 test-contexto test-scheduler test-bloqueo test-sincronizacion test-deadlocks test-procesos

all: $(ISO)

$(BUILD)/%.o: $(SRC)/%.c Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC)/%.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC)/%.S Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/task_context_demo.o: tests/task_context_demo.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/task_context_registers.o: tests/task_context_registers.S Makefile | $(BUILD)
	$(CC) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_checks.o: tests/scheduler_checks.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_registers.o: tests/scheduler_registers.S Makefile | $(BUILD)
	$(CC) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_memory.o: tests/scheduler_memory.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/blocking_checks.o: tests/blocking_checks.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/semaphore_checks.o: tests/semaphore_checks.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/deadlock_checks.o: tests/deadlock_checks.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/process_checks.o: tests/process_checks.cpp Makefile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(KERNEL): $(OBJECTS) linker.ld | $(BUILD)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "==> Kernel enlazado: $@"

iso: $(ISO)

exception-int3:
	$(MAKE) BUILD=$(BUILD)/int3 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_INT3" iso

exception-ud2:
	$(MAKE) BUILD=$(BUILD)/ud2 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_UD2" iso

test-contexto:
	$(MAKE) BUILD=$(BUILD)/contexto TASK_CONTEXT_DEMO=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_TASK_CONTEXT" iso
	$(PYTHON) tests/qemu_task_context.py "$(QEMU)" "$(BUILD)/contexto/miniOS.iso"

test-scheduler:
	$(MAKE) BUILD=$(BUILD)/scheduler SCHEDULER_TEST=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_SCHEDULER" iso
	$(PYTHON) tests/qemu_scheduler.py "$(QEMU)" "$(BUILD)/scheduler/miniOS.iso"

test-bloqueo:
	$(MAKE) BUILD=$(BUILD)/bloqueo BLOCKING_TEST=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_BLOCKING" iso
	$(PYTHON) tests/qemu_blocking.py "$(QEMU)" "$(BUILD)/bloqueo/miniOS.iso"

test-sincronizacion:
	$(MAKE) BUILD=$(BUILD)/sincronizacion SYNC_TEST=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_SYNC" iso
	$(PYTHON) tests/qemu_sync_experiment.py "$(QEMU)" "$(BUILD)/sincronizacion/miniOS.iso" 128M --check-semaphore

test-deadlocks:
	$(MAKE) BUILD=$(BUILD)/deadlocks DEADLOCK_TEST=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_DEADLOCK" iso
	$(PYTHON) tests/qemu_deadlocks.py "$(QEMU)" "$(BUILD)/deadlocks/miniOS.iso"

test-procesos:
	$(MAKE) BUILD=$(BUILD)/procesos PROCESS_TEST=1 CPPFLAGS="$(CPPFLAGS) -DMINIOS_TEST_PROCESSES" iso
	$(PYTHON) tests/qemu_processes.py "$(QEMU)" "$(BUILD)/procesos/miniOS.iso" 128M --check-process

GRUB_CONFIG ?= boot/grub/grub.cfg

$(ISO): $(KERNEL) $(GRUB_CONFIG)
	@rm -rf $(ISODIR)
	@mkdir -p $(ISODIR)/boot/grub
	@cp $(KERNEL) $(ISODIR)/boot/kernel.elf
	@cp $(GRUB_CONFIG) $(ISODIR)/boot/grub/grub.cfg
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

.PHONY: gui-iso run-gui test-gui
gui-iso:
	$(MAKE) BUILD=$(BUILD)/gui CPPFLAGS="$(CPPFLAGS) -DMINIOS_GUI" GRUB_CONFIG=boot/grub/grub-gui.cfg iso

run-gui: gui-iso
	$(QEMU) -accel tcg -m 128M -cdrom $(BUILD)/gui/miniOS.iso -display gtk,zoom-to-fit=on -no-reboot

test-gui: gui-iso
	$(PYTHON) tests/qemu_desktop.py "$(QEMU)" "$(BUILD)/gui/miniOS.iso"
