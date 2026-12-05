# GEMU for Wii - build with devkitPPC + libogc (devkitPro "wii-dev").
#
#   make                  -> gemu.dol
#   make PLATFORM=gc      -> gemu-gc.dol, the GameCube build (same code; ROMs
#                            from an SD Gecko / SD2SP2; EMBED=dir bakes a
#                            <machine>/<rom> tree into it, for Dolphin)
#   make TARGETS="chip8"  -> choose machine families: chip8 mos x86 (default: all)
#   make package          -> dist/apps/gemu/ for the Homebrew Channel
#   make run              -> build and start in Dolphin (tools/run-dolphin.sh)
#   make AUTOTEST=1       -> gemu-autotest.dol, scripted input (tests/autotest_wii.c;
#                            AUTOTEST_SCRIPT=ibm5150 for the IBM 5150's own script)
#   make check-upstream   -> diff the verbatim GEMU files against $(GEMU)
#   make test-a26 / test-nes / test-x86 -> 2600 / NES / IBM 5150 output
#                            bit-identical to upstream's (host gcc)

ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO is not set: source /etc/profile.d/devkit-env.sh (see tools/install-devkitpro.sh; on Windows use an MSYS2 shell))
endif
ifeq ($(strip $(DEVKITPPC)),)
DEVKITPPC := $(DEVKITPRO)/devkitPPC
endif

PLATFORM ?= wii
ifeq ($(PLATFORM),wii)
include $(DEVKITPPC)/wii_rules
SUFFIX   :=
PLATLIBS := -lwiikeyboard -lwiiuse -lbte
else ifeq ($(PLATFORM),gc)
include $(DEVKITPPC)/gamecube_rules
SUFFIX   := -gc
PLATLIBS :=
else
$(error PLATFORM must be wii or gc)
endif

TARGET  := gemu$(SUFFIX)
BUILD   := build$(SUFFIX)
.DEFAULT_GOAL := all
TARGETS ?= chip8 mos x86
GEMU    ?= gemu
PYTHON  ?= python3
DEFINES :=

ifneq ($(AUTOTEST),)
DEFINES += -DGEMU_WII_AUTOTEST=$(AUTOTEST)
ifneq ($(AUTOTEST_NETPLAY),)
DEFINES += -DGEMU_WII_AUTOTEST_NETPLAY     # the netplay script (tests/autotest_wii.c)
endif
ifneq ($(AUTOTEST_SCRIPT),)                # another script, e.g. AUTOTEST_SCRIPT=ibm5150
DEFINES += -DGEMU_WII_AUTOTEST_SCRIPT_$(shell echo $(AUTOTEST_SCRIPT) | tr a-z A-Z)
endif
BUILD   := build$(SUFFIX)-autotest
TARGET  := gemu$(SUFFIX)-autotest
endif

# ── Sources ──────────────────────────────────────────────────────────────────
# Files sit at the same paths as in upstream GEMU.
# UPSTREAM files are verbatim copies from GEMU; keep them that way so they
# can be re-synced (make check-upstream GEMU=/path/to/gemu).
# FROZEN files are upstream's from before its NES moved to the cartridge
# model (cart/nes_cart.h) and -M machine options: the Wii NES core
# (hardware/machine/mos/nes/nes_core.c) is built on them.  Only their
# #include paths follow upstream's layout; make check-upstream counts the
# difference.

UPSTREAM := core/include/gemu/tcg.h core/include/gemu/display.h \
            core/include/gemu/monitor.h core/include/gemu/menu.h \
            core/include/gemu/gemu.h core/include/gemu/audio_out.h \
            core/src/tcg.c core/src/menu.c \
            vga/x86/cgafont8x8.c vga/x86/cgafont8x8.h \
            vga/multi/vgafont16.c vga/multi/vgafont16.h

# Wii platform layer; audio_out_wii.c is upstream's gemu/audio_out.h on ASND.
SRCS := src/main.c \
        core/src/tcg.c core/src/menu.c \
        core/src/wii.c core/src/video_wii.c core/src/input_wii.c \
        core/src/audio_wii.c core/src/audio_out_wii.c \
        core/src/menu_wii.c core/src/menubar_wii.c core/src/browser_wii.c \
        core/src/monitor_wii.c core/src/util_wii.c core/src/sha256.c \
        vga/x86/cgafont8x8.c vga/multi/vgafont16.c
DATA :=

ifneq ($(AUTOTEST),)
SRCS += tests/autotest_wii.c
endif

# Netplay (Kaillera), Wii only: the GameCube has no network without a
# Broadband Adapter.  The session and protocol are upstream's files;
# net_wii.c supplies what libogc lacks, netplay_wii.c is the screen.
UPSTREAM += core/include/gemu/netplay.h core/include/gemu/util.h \
            core/src/netplay.c core/src/netplay_kaillera.c core/src/netplay_lists.c \
            core/src/netplay_priv.h core/include/gemu/sha256.h core/src/sha256.c
ifeq ($(PLATFORM),wii)
DEFINES += -DGEMU_NETPLAY
SRCS    += core/src/netplay.c core/src/netplay_kaillera.c core/src/netplay_lists.c \
           core/src/net_wii.c core/src/netplay_wii.c
# libogc declares htons in arpa/inet.h, not netinet/in.h; and a truncation
# warning in upstream's code that can't happen (128-byte server names).
$(BUILD)/core/src/netplay.o $(BUILD)/core/src/netplay_%.o: CFLAGS += -include arpa/inet.h -Wno-format-truncation
endif

# Files baked into the DOL as the read-only embed: device (core/src/embed_fs.c):
# EMBED=dir holding <machine>/<rom>, listed as embed:/gemu/<machine>/.
# Dolphin has no GameCube SD adapter, so that's how its GC runs get ROMs.
ifneq ($(EMBED),)
DEFINES += -DGEMU_EMBED
SRCS    += core/src/embed_fs.c
DATA    += $(BUILD)/embed.bin
$(BUILD)/embed.bin: FORCE
	@mkdir -p $(BUILD)
	@$(PYTHON) -I tools/pack_embed.py "$(EMBED)" $@
endif

# One block per machine family.
ifneq ($(filter chip8,$(TARGETS)),)
DEFINES  += -DHAVE_CHIP8
SRCS     += src/chip8_setup.c \
            cpu/chip8/chip8_cpu.c cpu/chip8/octo.c \
            hardware/machine/chip8/machine_chip8.c
DATA     += data/machine/chip8/demo.8o
UPSTREAM += cpu/chip8/chip8.h cpu/chip8/chip8_cpu.c cpu/chip8/octo.c cpu/chip8/octo.h
endif

ifneq ($(filter mos,$(TARGETS)),)
DEFINES  += -DHAVE_MOS
SRCS     += src/mos_setup.c \
            cpu/mos/mos6502.c vga/mos/tia.c audio/tia_sound.c \
            hardware/device/controller/m6532.c \
            hardware/machine/mos/a2600/a2600_cart.c hardware/machine/mos/a2600/a2600_bus.c \
            hardware/machine/mos/machine_atari2600.c \
            vga/mos/rp2c02.c audio/apu2a03.c hardware/device/cart/nes_boards.c \
            hardware/machine/mos/nes/nes_core.c hardware/machine/mos/nes/nes_pins.c \
            hardware/machine/mos/machine_nes.c
DATA     += data/machine/atari2600/testcart.a26
UPSTREAM += cpu/mos/mos6502.c cpu/mos/mos6502.h \
            hardware/device/controller/m6532.c hardware/device/controller/m6532.h \
            window/hex_editor.h hardware/device/storage/fds.h \
            hardware/machine/mos/a2600/a2600_cart.c hardware/mos/a2600/a2600_cart.h \
            hardware/mos/a2600/atari2600.h \
            core/include/gemu/gemu_display.h core/include/gemu/serial.h \
            hardware/mos/nes/nes_pins.h hardware/machine/mos/nes/nes_pins.c \
            vga/mos/tia.c vga/mos/tia.h audio/tia_sound.c audio/tia_sound.h \
            audio/apu2a03.c audio/apu2a03.h
FROZEN   += hardware/mos/mos6502cfg.h hardware/mos/nes/nes.h \
            hardware/device/cart/nes_boards.c hardware/device/cart/nes_boards.h
# Upstream files carrying Wii speed-ups (batched PPU runs, direct CHR
# windows), output bit-identical to upstream's (make test-nes).  Marked
# "GEMU for Wii".
PATCHED  += vga/mos/rp2c02.c vga/mos/rp2c02.h
endif

# The IBM 5150: upstream's machine and devices verbatim, on upstream's core
# machine framework (core/src/dev/).  The Wii supplies what the desktop
# front end does: gemu/gemu_display.h (gemu_display_wii.c: TV, keyboards,
# mouse, HOME menu), a monitor without a console (monitor_wii.c), the
# device type registry (src/device_types_wii.c) and the ROM table
# (tools/gen_romdb.py, as configure generates it).
ifneq ($(filter x86,$(TARGETS)),)
DEFINES  += -DHAVE_X86
X86_UPSTREAM_SRCS := \
            core/src/dev/device.c core/src/dev/line.c core/src/dev/option.c \
            core/src/dev/parts.c core/src/dev/scheduler.c core/src/dev/screen.c \
            core/src/dev/space.c core/src/dev/space_cache.c core/src/dev/state.c \
            core/src/dev/stream.c core/src/drive.c \
            hardware/romdb.c cpu/x86/i8086.c \
            hardware/device/audio/pc_speaker.c \
            hardware/device/controller/i8237.c hardware/device/controller/i8237_dev.c \
            hardware/device/controller/i8255.c hardware/device/controller/i8255_dev.c \
            hardware/device/controller/i8259.c hardware/device/controller/i8259_dev.c \
            hardware/device/controller/i8259_state.c \
            hardware/device/input/msmouse.c \
            hardware/device/serial/ins8250.c hardware/device/serial/ins8250_dev.c \
            hardware/device/serial/ins8250_state.c \
            hardware/device/storage/ibm_hdc.c hardware/device/storage/ibm_hdc_dev.c \
            hardware/device/storage/upd765.c hardware/device/storage/upd765_dev.c \
            hardware/device/timer/i8253.c hardware/device/timer/i8253_dev.c \
            hardware/device/timer/i8253_state.c hardware/device/timer/i8253_mon.c \
            vga/x86/cga.c vga/x86/hercules.c vga/x86/mda.c vga/x86/mdafont8x14.c \
            vga/x86/pc_video_dev.c \
            hardware/machine/x86/machine_ibm5150.c
SRCS     += $(X86_UPSTREAM_SRCS) src/x86_setup.c src/device_types_wii.c \
            core/src/gemu_display_wii.c
# Patched, marked "GEMU for Wii": space.c for a big-endian host, drive.c's
# gemu_drive_reset_all (gemu/drive_wii.h); speed-ups, output bit-identical
# to upstream's (make test-x86): the 8253 counts lazily, the 5150's bus
# reads its BIOS before the video cards' windows.
X86_PATCHED := core/src/dev/space.c core/src/drive.c \
               hardware/device/timer/i8253.c hardware/device/timer/i8253_dev.c \
               hardware/machine/x86/machine_ibm5150.c
# (u128.h: 128-bit division by 32-bit digits on 32-bit hosts, as the Wii is.)
PATCHED  += $(X86_PATCHED) hardware/device/timer/i8253.h core/include/gemu/dev/u128.h
UPSTREAM += $(filter-out $(X86_PATCHED),$(X86_UPSTREAM_SRCS)) \
            $(addprefix core/include/gemu/dev/,bench.h device.h line.h option.h \
                registry.h scheduler.h screen.h space.h space_cache.h state.h \
                stream.h) \
            core/src/dev/dev_priv.h core/include/gemu/drive.h \
            core/include/gemu/screendump.h hardware/romdb.h \
            cpu/x86/i8086.h hardware/x86/ibm5150.h hardware/x86/x86.h \
            hardware/device/audio/pc_speaker.h \
            $(addprefix hardware/device/controller/,i8237.h i8237_dev.h i8255.h \
                i8255_dev.h i8259.h i8259_dev.h i8259_state.h) \
            hardware/device/input/msmouse.h \
            $(addprefix hardware/device/serial/,ins8250.h ins8250_dev.h ins8250_state.h) \
            $(addprefix hardware/device/storage/,ibm_hdc.h ibm_hdc_dev.h upd765.h upd765_dev.h) \
            $(addprefix hardware/device/timer/,i8253_dev.h i8253_state.h) \
            $(addprefix vga/x86/,cga.h hercules.h mda.h mdafont8x14.h pc_video_dev.h) \
            data/machine/x86/ibm5150.xml
# hardware/romdb.c includes generated/romdb.inc, the table of known ROMs.
ROMDB_XML := data/machine/x86/ibm5150.xml
$(BUILD)/generated/romdb.inc: $(ROMDB_XML) tools/gen_romdb.py
	@mkdir -p $(dir $@)
	@$(PYTHON) -I tools/gen_romdb.py $@ $(ROMDB_XML)
$(BUILD)/hardware/romdb.o: $(BUILD)/generated/romdb.inc
endif

# Hot emulation cores (run per colour clock / per cycle): inline aggressively.
# On the 2600 this is ~25% faster than plain -O2.
HOT_SRCS := cpu/mos/mos6502.c vga/mos/tia.c audio/tia_sound.c \
            vga/mos/rp2c02.c audio/apu2a03.c hardware/machine/mos/nes/nes_core.c \
            cpu/x86/i8086.c hardware/machine/x86/machine_ibm5150.c vga/x86/cga.c \
            vga/x86/pc_video_dev.c hardware/device/timer/i8253.c \
            hardware/device/storage/upd765.c hardware/device/serial/ins8250.c \
            hardware/device/input/msmouse.c core/src/dev/scheduler.c core/src/dev/space.c
$(addprefix $(BUILD)/,$(HOT_SRCS:.c=.o)): CFLAGS += -O3 -finline-limit=1000

# Embedded data: data/.../foo.8o -> foo_8o[] / foo_8o_size, header foo_8o.h
data_base  = $(BUILD)/data/$(subst .,_,$(notdir $(1)))
DATA_OBJS := $(foreach f,$(DATA),$(call data_base,$(f)).o)
DATA_HDRS := $(DATA_OBJS:.o=.h)
OBJS := $(addprefix $(BUILD)/,$(SRCS:.c=.o)) $(DATA_OBJS)
DEPS := $(addprefix $(BUILD)/,$(SRCS:.c=.d))

# Unified include path: upstream configure's inc_dirs, for the families here.
INCLUDES := -Icore/include -Icpu -Ivga -Iaudio \
            -Ihardware -Ihardware/machine -Ihardware/device -Iwindow \
            -Ihardware/mos -Ihardware/mos/nes -Ihardware/mos/a2600 \
            -Ihardware/machine/chip8 -Ihardware/machine/mos \
            -Ihardware/machine/mos/nes -Ihardware/machine/mos/a2600 \
            -Ihardware/x86 -Ihardware/machine/x86 \
            -Ivga/mos -Ivga/multi -Ivga/x86 -Icpu/chip8 -Icpu/mos -Icpu/x86 -Isrc \
            -Icompat -I$(BUILD)/data -I$(BUILD) \
            -I$(LIBOGC_INC) $(foreach d,$(PORTLIBS),-I$(d)/include)
CFLAGS   := -O2 -g -Wall -Wextra -Wno-unused-parameter -std=gnu11 \
            $(MACHDEP) $(DEFINES) $(INCLUDES) -MMD -MP
LDFLAGS  := -g $(MACHDEP) -Wl,-Map,$(BUILD)/$(TARGET).map
LIBDIRS  := -L$(LIBOGC_LIB) $(foreach d,$(PORTLIBS),-L$(d)/lib)
LIBS     := -lfat -lasnd $(PLATLIBS) -logc -lm

.PHONY: all package run clean check-upstream test-a26 test-nes test-x86 FORCE

all: $(TARGET).dol

$(TARGET).elf: $(OBJS)
	@echo linking $@
	@$(CC) $(LDFLAGS) $(OBJS) $(LIBDIRS) $(LIBS) -o $@

# Flag changes rebuild everything: edits to this file, and DEFINES changing
# between runs (e.g. EMBED=... on or off), recorded in $(BUILD)/defines.
DEFS_STAMP := $(BUILD)/defines
$(shell mkdir -p $(BUILD); echo '$(DEFINES)' | cmp -s - $(DEFS_STAMP) || echo '$(DEFINES)' > $(DEFS_STAMP))
$(OBJS): Makefile $(DEFS_STAMP)

# Sources may include generated data headers.
$(addprefix $(BUILD)/,$(SRCS:.c=.o)): | $(DATA_HDRS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo $<
	@$(CC) $(CFLAGS) -c $< -o $@

define data_rule
$(call data_base,$(1)).o $(call data_base,$(1)).h &: $(1)
	@mkdir -p $(BUILD)/data
	@echo $(1)
	@bin2s -a 32 -H $(call data_base,$(1)).h $(1) > $(call data_base,$(1)).s
	@$(CC) -x assembler-with-cpp $(MACHDEP) -c $(call data_base,$(1)).s -o $(call data_base,$(1)).o
endef
$(foreach f,$(DATA),$(eval $(call data_rule,$(f))))

ifeq ($(PLATFORM),gc)
package: $(TARGET).dol
	@mkdir -p dist/gamecube
	cp $(TARGET).dol dist/gamecube/gemu.dol
	@echo "Copy dist/gamecube/gemu.dol to your SD card and start it from Swiss;"
	@echo "ROMs go in gemu/<machine>/ on the same card."
else
package: $(TARGET).dol
	@mkdir -p dist/apps/gemu
	cp $(TARGET).dol dist/apps/gemu/boot.dol
	cp packaging/hbc/meta.xml packaging/hbc/icon.png dist/apps/gemu/
	@echo "Copy dist/apps/ to the root of your SD card."
endif

run:
	tools/run-dolphin.sh

check-upstream:
	@test -d "$(GEMU)" || { echo "no GEMU checkout at '$(GEMU)' (set GEMU=...)"; exit 1; }
	@rc=0; for f in $(UPSTREAM); do \
	    diff -q --strip-trailing-cr "$$f" "$(GEMU)/$$f" >/dev/null || { echo "differs: $$f"; rc=1; }; \
	done; [ $$rc = 0 ] && echo "all $(words $(UPSTREAM)) upstream files match $(GEMU)"; \
	for f in $(PATCHED); do \
	    echo "patched: $$f ($$(diff -u --strip-trailing-cr "$(GEMU)/$$f" "$$f" | grep -c '^[-+][^-+]') lines changed)"; \
	done; \
	for f in $(FROZEN); do \
	    if [ -f "$(GEMU)/$$f" ]; then \
	        echo "frozen:  $$f ($$(diff -u --strip-trailing-cr "$(GEMU)/$$f" "$$f" | grep -c '^[-+][^-+]') lines behind)"; \
	    else echo "frozen:  $$f (gone upstream)"; fi; \
	done; exit $$rc

# ── Atari 2600 bit-exactness: our bus vs upstream's eager one (host build) ──
HOSTCC      ?= gcc
A26_ROMS    ?= $(wildcard roms/atari2600/*.a26 roms/atari2600/*.bin)
A26_CYCLES  ?= 12000000
A26_TEST    := build-host/a26
A26_CORE     = cpu/mos/mos6502.c vga/mos/tia.c audio/tia_sound.c \
               hardware/device/controller/m6532.c hardware/machine/mos/a2600/a2600_cart.c
A26_INC      = -Icore/include -Icpu/mos -Ivga/mos -Iaudio -Ihardware/device -Iwindow \
               -Ihardware/mos -Ihardware/mos/a2600

test-a26:
	@test -d "$(GEMU)" || { echo "needs the upstream GEMU checkout in '$(GEMU)' (set GEMU=...)"; exit 1; }
	@mkdir -p $(A26_TEST)
	@$(HOSTCC) -O2 -DA26_REF -Icompat $(subst -I,-I$(GEMU)/,$(A26_INC)) tests/a26_exact.c \
	    $(addprefix $(GEMU)/,$(A26_CORE)) -o $(A26_TEST)/ref
	@$(HOSTCC) -O2 -Icompat $(A26_INC) -Ihardware/machine/mos/a2600 tests/a26_exact.c \
	    $(A26_CORE) hardware/machine/mos/a2600/a2600_bus.c -o $(A26_TEST)/ours
	@rc=0; for rom in data/machine/atari2600/testcart.a26 $(A26_ROMS); do \
	    n=$$(basename "$$rom"); \
	    t0=$$(date +%s%N); $(A26_TEST)/ref  "$$rom" $(A26_CYCLES) $(A26_TEST)/ref  >/dev/null; \
	    t1=$$(date +%s%N); $(A26_TEST)/ours "$$rom" $(A26_CYCLES) $(A26_TEST)/ours >/dev/null; \
	    t2=$$(date +%s%N); \
	    $(PYTHON) -I tools/a26_compare.py $(A26_TEST)/ref $(A26_TEST)/ours "$$n" || rc=1; \
	    echo "     upstream $$(( (t1-t0)/1000000 )) ms, ours $$(( (t2-t1)/1000000 )) ms"; \
	done; exit $$rc

# ── NES bit-exactness: our nes_core.c vs upstream's machine_nes.c (host build) ──
# The reference is upstream at NES_REF_REV, the commit the FROZEN NES files
# come from (current upstream's NES is built differently), exported from
# $(GEMU) with git archive into build-host/.
NES_ROMS    ?= $(wildcard roms/nes/*.nes)
NES_FRAMES  ?= 1800
NES_TEST    := build-host/nes
NES_REF_REV ?= 3b87d8bf4274
NES_REF_SRC := $(NES_TEST)/upstream-$(NES_REF_REV)
NES_REF_CORE = vga/mos/rp2c02.c audio/apu2a03.c cpu/mos/mos6502.c \
               hardware/machine/mos/nes_boards.c hardware/machine/mos/nes_pins.c
NES_REF_INC  = -Icore/include -Icpu/mos -Ivga/mos -Iaudio -Ihardware -Ihardware/mos -Ihardware/device
NES_CORE     = vga/mos/rp2c02.c audio/apu2a03.c cpu/mos/mos6502.c \
               hardware/device/cart/nes_boards.c hardware/machine/mos/nes/nes_pins.c
NES_INC      = -Icore/include -Icpu/mos -Ivga/mos -Iaudio -Ihardware -Ihardware/device -Iwindow \
               -Ihardware/mos -Ihardware/mos/nes -Ihardware/machine/mos/nes

test-nes:
	@test -d "$(GEMU)" || { echo "needs the upstream GEMU checkout in '$(GEMU)' (set GEMU=...)"; exit 1; }
	@test -n "$(NES_ROMS)" || { echo "no ROMs: put .nes files in roms/nes/ or set NES_ROMS=..."; exit 1; }
	@mkdir -p $(NES_TEST)
	@test -d $(NES_REF_SRC) || { rm -rf $(NES_REF_SRC).tmp && mkdir -p $(NES_REF_SRC).tmp && \
	    git -C "$(GEMU)" archive $(NES_REF_REV) core cpu vga audio hardware crt | tar -x -C $(NES_REF_SRC).tmp && \
	    mv $(NES_REF_SRC).tmp $(NES_REF_SRC); }
	@$(HOSTCC) -O2 -w -DNES_REF $$(pkg-config --cflags sdl2) -Umain -DSDL_MAIN_HANDLED \
	    $(subst -I,-I$(NES_REF_SRC)/,$(NES_REF_INC)) \
	    -I$(NES_REF_SRC)/crt tests/nes_exact.c tests/nes_ref_stubs.c \
	    $(NES_REF_SRC)/hardware/machine/mos/machine_nes.c $(NES_REF_SRC)/core/src/sha256.c \
	    $(addprefix $(NES_REF_SRC)/,$(NES_REF_CORE)) -lm -o $(NES_TEST)/ref
	@$(HOSTCC) -O2 -Icompat $(NES_INC) tests/nes_exact.c \
	    hardware/machine/mos/nes/nes_core.c $(NES_CORE) -lm -o $(NES_TEST)/ours
	@rc=0; for rom in $(NES_ROMS); do \
	    n=$$(basename "$$rom"); \
	    t0=$$(date +%s%N); $(NES_TEST)/ref  "$$rom" $(NES_FRAMES) $(NES_TEST)/ref  >/dev/null 2>&1; \
	    t1=$$(date +%s%N); $(NES_TEST)/ours "$$rom" $(NES_FRAMES) $(NES_TEST)/ours >/dev/null; \
	    t2=$$(date +%s%N); \
	    $(PYTHON) -I tools/a26_compare.py $(NES_TEST)/ref $(NES_TEST)/ours "$$n" || rc=1; \
	    echo "     upstream $$(( (t1-t0)/1000000 )) ms, ours $$(( (t2-t1)/1000000 )) ms"; \
	done; exit $$rc

# ── IBM 5150 bit-exactness: our speed-ups vs upstream's sources (host build) ──
# Boots DOS from a diskette (and from a fixed disk, if there's an image) on
# both, typing the same keys (tests/x86_exact.c); every frame's picture, RAM
# and registers and every audio sample must match.
X86_TEST    := build-host/x86
X86_ROMDIR  ?= roms/ibm5150/roms
X86_BIOS    ?= $(X86_ROMDIR)/BIOS_IBM5150_27OCT82_1501476_U33.bin
X86_BASIC   ?= $(or $(wildcard $(X86_ROMDIR)/ibm-basic-1.00.rom),-)
X86_HDCROM  ?= $(or $(wildcard $(X86_ROMDIR)/5000059_reduced_for_2732_or_27C32.bin),-)
X86_FLOPPY  ?= $(wildcard roms/ibm5150/DOS330-1.IMG)
X86_HDD     ?= $(wildcard roms/ibm5150/HD10MB.IMG)
X86_FRAMES  ?= 3000
X86_CORE     = $(filter-out hardware/romdb.c,$(X86_UPSTREAM_SRCS)) core/src/sha256.c \
               vga/x86/cgafont8x8.c
X86_INC      = -Icore/include -Icpu -Ivga -Iaudio -Ihardware -Ihardware/machine \
               -Ihardware/device -Iwindow -Ihardware/x86 -Ihardware/machine/x86 \
               -Ivga/x86 -Icpu/x86 -Isrc
X86_HOSTFLAGS = -O2 -w -std=gnu11 -DHAVE_X86 -Icompat -I$(X86_TEST)

test-x86:
	@test -d "$(GEMU)" || { echo "needs the upstream GEMU checkout in '$(GEMU)' (set GEMU=...)"; exit 1; }
	@test -f "$(X86_BIOS)" || { echo "needs a 5150 BIOS: $(X86_BIOS) (set X86_BIOS=...)"; exit 1; }
	@test -n "$(X86_FLOPPY)$(X86_HDD)" || { echo "needs a DOS disk: X86_FLOPPY=... or X86_HDD=..."; exit 1; }
	@mkdir -p $(X86_TEST)
	@$(HOSTCC) $(X86_HOSTFLAGS) $(subst -I,-I$(GEMU)/,$(X86_INC)) tests/x86_exact.c \
	    $(addprefix $(GEMU)/,$(X86_CORE)) src/device_types_wii.c -lm -o $(X86_TEST)/ref
	@$(HOSTCC) $(X86_HOSTFLAGS) $(X86_INC) tests/x86_exact.c \
	    $(X86_CORE) src/device_types_wii.c -lm -o $(X86_TEST)/ours
	@rc=0; for disk in $(if $(X86_FLOPPY),floppy) $(if $(X86_HDD),hdd); do \
	    if [ $$disk = floppy ]; then a="$(X86_FLOPPY) -"; else a="- $(X86_HDD)"; fi; \
	    t0=$$(date +%s%N); $(X86_TEST)/ref  $(X86_BIOS) $(X86_BASIC) $(X86_HDCROM) $$a $(X86_FRAMES) $(X86_TEST)/ref-$$disk  >/dev/null 2>&1; \
	    t1=$$(date +%s%N); $(X86_TEST)/ours $(X86_BIOS) $(X86_BASIC) $(X86_HDCROM) $$a $(X86_FRAMES) $(X86_TEST)/ours-$$disk >/dev/null 2>&1; \
	    t2=$$(date +%s%N); \
	    $(PYTHON) -I tools/a26_compare.py $(X86_TEST)/ref-$$disk $(X86_TEST)/ours-$$disk "5150 $$disk boot" || rc=1; \
	    echo "     upstream $$(( (t1-t0)/1000000 )) ms, ours $$(( (t2-t1)/1000000 )) ms"; \
	done; exit $$rc

clean:
	rm -rf build build-autotest build-gc build-gc-autotest build-host dist \
	    gemu.elf gemu.dol gemu-autotest.elf gemu-autotest.dol \
	    gemu-gc.elf gemu-gc.dol gemu-gc-autotest.elf gemu-gc-autotest.dol

-include $(DEPS)
