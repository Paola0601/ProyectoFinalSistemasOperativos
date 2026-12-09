# Makefile de compilacion y ejecucion de miniOS.
CC      := gcc
CXX     := g++
LD      := ld
OBJCOPY  ?= objcopy
GRUB    ?= grub-mkrescue
QEMU    ?= qemu-system-i386
PYTHON  ?= python3

BUILD   := build
SRC     := src
ISODIR  := $(BUILD)/iso
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/miniOS.iso
RAMFS_IMAGE ?= .minios-data.img
RAMFS_LAYOUT ?= v1
USB_IMAGE ?= $(BUILD)/usb-fat32.img
QEMU_USB ?= $(QEMU_USB_DRIVE)
QEMU_USB_DRIVE = -device piix3-usb-uhci,id=minios-usb -drive "if=none,file=$(USB_IMAGE),format=raw,readonly=on,id=usb-media" -device usb-storage,bus=minios-usb.0,drive=usb-media
QEMU_NET ?= -netdev user,id=lab -device ne2k_pci,netdev=lab
QEMU_CONSOLE := -fw_cfg name=opt/minios/console,string=1
TFTP_DIR ?= laboratorio-tftp
QEMU_DISPLAY ?= gtk,zoom-to-fit=on,show-cursor=on
RAMFS_DRIVE = -drive "file=$(RAMFS_IMAGE),format=raw,if=ide,index=1,werror=report" -boot order=d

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
               $(patsubst $(SRC)/%.S,$(BUILD)/%.o,$(ASM_SOURCES)) \
               $(BUILD)/usuario_blob.o

FREEDOOM ?= 1
DOOM_ASSETS ?= $(abspath $(BUILD)/externos)

ifeq ($(FREEDOOM),1)
override CPPFLAGS += -DMINIOS_DOOM
DOOM_HEADER := $(DOOM_ASSETS)/PureDOOM.h
DOOM_WAD := $(DOOM_ASSETS)/freedoom2.wad
DOOM_NOTICES := $(DOOM_ASSETS)/PureDOOM-LICENSE.txt $(DOOM_ASSETS)/freedoom-COPYING.txt
OBJECTS += $(BUILD)/doom_engine.o $(BUILD)/doom_platform.o
endif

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

.PHONY: install
install:
	sudo apt-get update
	sudo apt-get install gcc g++ binutils grub-common grub-pc-bin xorriso \
		qemu-system-x86 qemu-system-gui python3 curl ca-certificates

$(BUILD)/%.o: $(SRC)/%.c Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC)/%.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/%.o: $(SRC)/%.S Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(CPPFLAGS) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

ifeq ($(FREEDOOM),1)
$(BUILD)/doom_engine.o: platform/doom/engine.c $(DOOM_HEADER) Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(filter-out -mgeneral-regs-only -Wall -Wextra,$(CFLAGS)) -mfpmath=387 -mno-sse -fwrapv -fno-strict-aliasing -isystem "$(DOOM_ASSETS)" -c $< -o $@

$(BUILD)/doom_platform.o: platform/doom/minios.c $(DOOM_HEADER) Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -isystem "$(DOOM_ASSETS)" -c $< -o $@
endif

$(BUILD)/usuario_programa.o: programas/usuario.S Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/usuario.elf: $(BUILD)/usuario_programa.o programas/usuario.ld
	$(LD) -m elf_i386 -T programas/usuario.ld -nostdlib -o $@ $<

$(BUILD)/usuario_blob.o: $(BUILD)/usuario.elf
	cd "$(BUILD)" && $(OBJCOPY) -I binary -O elf32-i386 -B i386 \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents usuario.elf usuario_blob.o

$(BUILD)/task_context_demo.o: tests/task_context_demo.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/task_context_registers.o: tests/task_context_registers.S Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_checks.o: tests/scheduler_checks.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_registers.o: tests/scheduler_registers.S Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CC) $(ASFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/scheduler_memory.o: tests/scheduler_memory.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/blocking_checks.o: tests/blocking_checks.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/semaphore_checks.o: tests/semaphore_checks.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/deadlock_checks.o: tests/deadlock_checks.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD)/process_checks.o: tests/process_checks.cpp Makefile $(BUILD)/.freedoom-profile | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(DEPFLAGS) -c $< -o $@

$(KERNEL): $(OBJECTS) linker.ld | $(BUILD)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)
	@echo "==> Kernel enlazado: $@"

iso: $(ISO)

exception-int3:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/int3 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_INT3" iso

exception-ud2:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/ud2 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_UD2" iso

test-contexto:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/contexto TASK_CONTEXT_DEMO=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_TASK_CONTEXT" iso
	$(PYTHON) tests/qemu_task_context.py "$(QEMU)" "$(BUILD)/contexto/miniOS.iso"

test-scheduler:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/scheduler SCHEDULER_TEST=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_SCHEDULER" iso
	$(PYTHON) tests/qemu_scheduler.py "$(QEMU)" "$(BUILD)/scheduler/miniOS.iso"

test-bloqueo:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/bloqueo BLOCKING_TEST=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_BLOCKING" iso
	$(PYTHON) tests/qemu_blocking.py "$(QEMU)" "$(BUILD)/bloqueo/miniOS.iso"

test-sincronizacion:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/sincronizacion SYNC_TEST=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_SYNC" iso
	$(PYTHON) tests/qemu_sync_experiment.py "$(QEMU)" "$(BUILD)/sincronizacion/miniOS.iso" 128M --check-semaphore

test-deadlocks:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/deadlocks DEADLOCK_TEST=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_DEADLOCK" iso
	$(PYTHON) tests/qemu_deadlocks.py "$(QEMU)" "$(BUILD)/deadlocks/miniOS.iso"

test-procesos:
	$(MAKE) FREEDOOM=0 BUILD=$(BUILD)/procesos PROCESS_TEST=1 CPPFLAGS="$(filter-out -DMINIOS_DOOM,$(CPPFLAGS)) -DMINIOS_TEXT_BOOT -DMINIOS_TEST_PROCESSES" iso
	$(PYTHON) tests/qemu_processes.py "$(QEMU)" "$(BUILD)/procesos/miniOS.iso" 128M --check-process

$(ISO): $(KERNEL) boot/grub/grub.cfg $(DOOM_WAD) $(DOOM_NOTICES)
	@rm -rf $(ISODIR)
	@mkdir -p $(ISODIR)/boot/grub
	@cp $(KERNEL) $(ISODIR)/boot/kernel.elf
	@cp boot/grub/grub.cfg $(ISODIR)/boot/grub/grub.cfg
ifeq ($(FREEDOOM),1)
	@cp "$(DOOM_WAD)" "$(DOOM_ASSETS)/PureDOOM-LICENSE.txt" \
		"$(DOOM_ASSETS)/freedoom-COPYING.txt" $(ISODIR)/boot/
endif
	$(GRUB) -o $@ $(ISODIR)
	@echo "==> ISO arrancable: $@"

.PHONY: ramfs-image
ramfs-image:
	$(PYTHON) tools/mk_ramfs_disk.py "$(RAMFS_IMAGE)" --layout "$(RAMFS_LAYOUT)"

.SECONDEXPANSION:
run: $(ISO) ramfs-image $$(if $$(strip $$(QEMU_USB)),$$(USB_IMAGE))
	$(QEMU) $(RAMFS_DRIVE) -accel tcg -cdrom $(ISO) -m 128M -machine pc,vmport=on -rtc base=localtime $(QEMU_NET) $(QEMU_USB) -display $(QEMU_DISPLAY)

.PHONY: run-fullscreen run-tftp run-net
run-net: run
run-tftp: QEMU_NET = -netdev "user,id=lab,restrict=on,tftp=$(TFTP_DIR)" -device ne2k_pci,netdev=lab
run-tftp: run

run-fullscreen: QEMU_DISPLAY=gtk,zoom-to-fit=on,show-cursor=on,full-screen=on
run-fullscreen: run

run-nox: $(ISO) ramfs-image
	$(QEMU) $(RAMFS_DRIVE) -cdrom $(ISO) -m 128M -rtc base=localtime $(QEMU_NET) $(QEMU_CONSOLE) -display none -serial stdio

clean:
	rm -rf $(BUILD)

$(BUILD):
	mkdir -p $(BUILD)

-include $(OBJECTS:.o=.d)

.PHONY: run-gui test-gui test-storage
# Alias para las guias anteriores. Arranca la misma ISO que make run.
run-gui: run

test-gui: $(ISO)
	$(PYTHON) tests/qemu_desktop.py "$(QEMU)" "$(ISO)"

test-storage: $(ISO)
	$(PYTHON) tests/qemu_storage.py "$(QEMU)" "$(ISO)"

.PHONY: test-session
test-session: $(ISO)
	$(PYTHON) tests/qemu_session.py "$(QEMU)" "$(ISO)"

.PHONY: test-tftp
test-tftp: $(ISO)
	$(PYTHON) tests/qemu_tftp.py "$(QEMU)" "$(ISO)"

# El arranque y la prueba de Freedoom usan la misma ISO de la entrega.
.PHONY: run-doom test-doom doom-assets force-profile
run-doom: run

$(DOOM_ASSETS)/PureDOOM.h $(DOOM_ASSETS)/PureDOOM-LICENSE.txt $(DOOM_ASSETS)/freedoom2.wad $(DOOM_ASSETS)/freedoom-COPYING.txt &: tools/prepare_freedoom.py
	$(PYTHON) tools/prepare_freedoom.py "$(DOOM_ASSETS)"
	touch "$(DOOM_ASSETS)/PureDOOM.h" "$(DOOM_ASSETS)/PureDOOM-LICENSE.txt" "$(DOOM_ASSETS)/freedoom2.wad" "$(DOOM_ASSETS)/freedoom-COPYING.txt"

doom-assets: $(DOOM_ASSETS)/PureDOOM.h $(DOOM_ASSETS)/PureDOOM-LICENSE.txt $(DOOM_ASSETS)/freedoom2.wad $(DOOM_ASSETS)/freedoom-COPYING.txt

$(BUILD)/.freedoom-profile: force-profile | $(BUILD)
	@printf '%s\n' '$(FREEDOOM) $(DOOM_ASSETS)' > "$@.tmp"
	@cmp -s "$@.tmp" "$@" || cp "$@.tmp" "$@"
	@rm -f "$@.tmp"

test-doom: $(ISO)
	$(PYTHON) tests/qemu_doom.py "$(QEMU)" "$(ISO)"

.PHONY: test-entrega test-api
test-entrega: test-api test-contexto test-scheduler test-bloqueo test-sincronizacion \
             test-deadlocks test-procesos test-gui test-storage test-session test-tftp test-move test-net test-user test-volume test-web test-doom test-unificada test-usb test-defensa test-pinky-interactivo
	grub-file --is-x86-multiboot2 "$(KERNEL)"
	@echo "PASS entrega: kernel Multiboot2 y pruebas de QEMU"

test-api:
	$(PYTHON) tests/test_registry.py
	$(PYTHON) tests/test_ramfs.py

.PHONY: test-move
test-move: $(ISO)
	$(PYTHON) tests/qemu_move.py "$(QEMU)" "$(ISO)"

.PHONY: test-net test-internet
test-net: $(ISO)
	$(PYTHON) tests/qemu_net.py "$(QEMU)" "$(ISO)"

test-internet: $(ISO)
	$(PYTHON) tests/qemu_net.py "$(QEMU)" "$(ISO)" --internet

.PHONY: test-user
test-user: $(ISO)
	$(PYTHON) tests/qemu_user.py "$(QEMU)" "$(ISO)"

.PHONY: test-volume
test-volume: $(ISO)
	$(PYTHON) tests/qemu_volume.py "$(QEMU)" "$(ISO)"

.PHONY: test-web test-web-internet
test-web: $(ISO)
	$(PYTHON) tests/qemu_web.py "$(QEMU)" "$(ISO)"

test-web-internet: $(ISO)
	$(PYTHON) tests/qemu_web.py "$(QEMU)" "$(ISO)" --internet


.PHONY: test-unificada
test-unificada: $(ISO)
	$(PYTHON) tests/qemu_unificada.py "$(QEMU)" "$(ISO)"

.PHONY: run-usb
$(BUILD)/usb-prueba.img: | $(BUILD)
	$(PYTHON) tools/mk_usb_fat12.py "$@"

run-usb: USB_IMAGE = $(BUILD)/usb-prueba.img
run-usb: run

.PHONY: test-usb
test-usb: $(ISO)
	$(PYTHON) tests/qemu_usb.py "$(QEMU)" "$(ISO)"

.PHONY: test-defensa
test-defensa: $(ISO)
	$(PYTHON) tests/qemu_defensa.py "$(QEMU)" "$(ISO)"

.PHONY: test-pinky-interactivo
test-pinky-interactivo: $(ISO)
	$(PYTHON) tests/qemu_pinky_interactivo.py "$(QEMU)" "$(ISO)"

.PHONY: run-usb-fat32
$(BUILD)/usb-fat32.img: | $(BUILD)
	$(PYTHON) tools/mk_usb_fat32.py "$@"

run-usb-fat32: run
