# Build: nix develop --command make   (from firmware/)
CROSS  ?= arm-none-eabi-
CC      = $(CROSS)gcc
CXX     = $(CROSS)g++
AR      = $(CROSS)ar
OBJCOPY = $(CROSS)objcopy
SIZE    = $(CROSS)size
CFLAGS  = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard -Os -g \
          -ffreestanding -fno-builtin -nostdlib -ffunction-sections -fdata-sections \
          -Wall -Wextra -Werror -Iinclude -Idrivers
LDFLAGS = -nostdlib -Wl,--gc-sections -Wl,--no-warn-rwx-segments
TP      = third_party
include version.mk
VER_PARTS := $(subst ., ,$(VERSION))
ifneq ($(words $(VER_PARTS)),3)
$(error version.mk: VERSION must be MAJOR.MINOR.PATCH, got "$(VERSION)")
endif
VERFLAGS = -DFW_VERSION=\"$(VERSION)\" -DFW_VER_MAJOR=$(word 1,$(VER_PARTS)) -DFW_VER_MINOR=$(word 2,$(VER_PARTS)) \
           -DFW_VER_PATCH=$(word 3,$(VER_PARTS)) -DFW_BUILD=$(BUILD)u
CPU     = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
DSPINC  = -Idsp -I$(TP)/CMSIS-DSP/Include -I$(TP)/CMSIS-DSP/PrivateInclude -I$(TP)/CMSIS-Core/Include \
          -I$(TP)/DaisySP/Source -I$(TP)/DaisySP/Source/Utility
DSPFLAGS = $(CPU) -O2 -g -ffunction-sections -fdata-sections -fno-math-errno -DARM_MATH_LOOPUNROLL $(DSPINC)
CXXFLAGS = $(DSPFLAGS) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -fno-use-cxa-atexit \
           -Wall -Wextra -Werror
CMSIS_SRC = $(addprefix $(TP)/CMSIS-DSP/Source/FilteringFunctions/, arm_fir_interpolate_f32.c \
            arm_fir_interpolate_init_f32.c arm_fir_decimate_f32.c arm_fir_decimate_init_f32.c \
            arm_biquad_cascade_df2T_f32.c arm_biquad_cascade_df2T_init_f32.c)
DSP_OBJ = $(OUT)/dsp/os_dsp.o $(OUT)/dsp/tuner.o $(OUT)/dsp/looper.o $(OUT)/dsp/drums.o $(OUT)/dsp/nam_a2.o $(OUT)/dsp/ir_conv.o $(OUT)/dsp/nam_light.o $(OUT)/dsp/dcblock.o \
          $(patsubst $(TP)/CMSIS-DSP/Source/FilteringFunctions/%.c,$(OUT)/dsp/%.o,$(CMSIS_SRC))
OUT     = build
APP_LD  = apps/common/app.ld
# Both UIs (Settings > Appearance > Shell): ui/README.md. CUSTOM_HOME=0: the original one only.
CUSTOM_HOME ?= 1
# NEWUI_BUILTIN=1: a test build with the New Interface compiled in, as until build 181, to compare its speed with the loaded
# file's (USB "perf bench" in both). It runs no other shell and has no USB commands for them.
NEWUI_BUILTIN ?= 0

# SHELL_TEST=1: a test build with a small shell in it and the USB command "shelltest" (analysis/ui-shells.md, stage 0)
SHELL_TEST ?= 0
ifeq ($(SHELL_TEST),1)
CFLAGS += -DSHELL_TEST
SHELL_OBJ += $(OUT)/shelltest.o
endif

APPS    = v0-lights v1-display v2-meters v3-passthrough v4-volume v5-drive v6-usb v7-ui
DRIVERS = $(patsubst drivers/%.c,$(OUT)/drivers/%.o,$(wildcard drivers/*.c)) $(OUT)/drivers/ui.o $(OUT)/drivers/tuner_ui.o
ifeq ($(CUSTOM_HOME),1)
CFLAGS  += -DOPENSTOMP_CUSTOM_HOME
# (750 bytes less of the resource area, which is full; no slower: measured)
UI_SMALL = -fno-move-loop-invariants -fno-tree-pre -fno-reorder-blocks
DRIVERS += $(OUT)/drivers/ui_shell.o
ifeq ($(NEWUI_BUILTIN),1)
CFLAGS  += -DNEWUI_BUILTIN
DRIVERS += $(OUT)/drivers/ui_home_custom.o $(OUT)/drivers/ui_custom_screens.o
APP_LD   = $(OUT)/app.ld
else
SHELL_OBJ += $(OUT)/newui.o
endif
UI_CUSTOM_H = ui/ui_home_custom.h ui/ui_custom_screens.h ui/ui_new_set.h ui/ui_new_file.h ui/ui_math.h ui/ui_shell.h ui/ui_desc.inc sdk/shell/osshell_abi.h
# Literals would land in ITCM (app.ld puts every .rodata there); move them to .res like the rest of the custom UI
RES_STR = --rename-section .rodata.str1.1=.res.rodata.str1.1,alloc,load,readonly,data,contents \
          --rename-section .rodata.str1.4=.res.rodata.str1.4,alloc,load,readonly,data,contents
endif
COMMON  = apps/common/startup.c apps/common/mini_libc.c

all: $(OUT)/selector.bin $(foreach a,$(APPS),$(OUT)/$(a).bin)

# make print-CXXFLAGS: a variable's value (tools/osfx.py builds effects with the firmware's flags)
print-%:
	@echo '$($*)'

# The SDK effects next to the firmware's own, for tests/sdk_cost.py (not part of the firmware)
$(OUT)/sdk_bench.elf: sdk/bench/sdk_bench.cpp sdk/bench/sdk_bench.ld $(wildcard sdk/os/*.h sdk/effects/*.h) dsp/fx_types.h dsp/od_fx.h \
                      $(patsubst $(TP)/CMSIS-DSP/Source/FilteringFunctions/%.c,$(OUT)/dsp/%.o,$(CMSIS_SRC))
	@mkdir -p $(OUT)
	$(CC) $(CPU) -O2 -c apps/common/mini_libc.c -o $(OUT)/sdk_bench_libc.o
	$(CXX) $(CXXFLAGS) -nostdlib -Wl,--no-warn-rwx-segments -T sdk/bench/sdk_bench.ld \
	    sdk/bench/sdk_bench.cpp $(OUT)/sdk_bench_libc.o $(filter %.o,$^) -lgcc -o $@

$(OUT)/selector.elf: selector/selector.c selector/tramp.S selector/selector.ld include/rt.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(LDFLAGS) -T selector/selector.ld -Wl,-Map=$(OUT)/selector.map selector/selector.c selector/tramp.S -o $@
	$(SIZE) $@

# Drivers go in an archive: an app links a driver (and its strong IRQ handlers) only if it uses it.
$(OUT)/drivers/%.o: drivers/%.c $(wildcard drivers/*.h include/*.h) sdk/shell/osshell_abi.h
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) -c $< -o $@

ifeq ($(CUSTOM_HOME),1)
$(OUT)/drivers/lcd_text.o: CFLAGS += -I$(OUT)
$(OUT)/drivers/lcd_text.o: $(OUT)/font_packed.h
endif
$(OUT)/font_packed.h: drivers/font_data.h ../tools/fontpack.py
	@mkdir -p $(OUT)
	python3 -I ../tools/fontpack.py $< $@

$(OUT)/drivers/ui.o: ui/ui.c ui/ui.h ui/ui_math.h $(UI_CUSTOM_H) drivers/lcd.h
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) -Iui $(UI_SMALL) -c $< -o $@

$(OUT)/drivers/ui_home_custom.o: ui/ui_home_custom.c $(UI_CUSTOM_H)
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) -Iui $(UI_SMALL) -c $< -o $@

$(OUT)/drivers/ui_shell.o: ui/ui_shell.c ui/ui.h drivers/lcd.h drivers/shell.h drivers/modfx.h version.mk $(UI_CUSTOM_H)
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) $(VERFLAGS) -Iui $(UI_SMALL) -c $< -o $@
	$(OBJCOPY) $(RES_STR) $@

$(OUT)/drivers/ui_custom_screens.o: ui/ui_custom_screens.c $(UI_CUSTOM_H)
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) -Iui $(UI_SMALL) -c $< -o $@

# The New Interface as a shell (sdk/shell), a file packed into the resource area: linked by itself, so it fails when it uses
# anything of the firmware's
NEWUI_OPT = -Os $(UI_SMALL)
$(OUT)/newui.elf: ui/ui_home_custom.c ui/ui_custom_screens.c $(UI_CUSTOM_H) sdk/shell/shell.ld apps/common/mini_libc.c
	@mkdir -p $(OUT)
	$(CC) $(CPU) $(NEWUI_OPT) -g -ffreestanding -fno-builtin -nostdlib -ffunction-sections -fdata-sections -Wall -Wextra -Werror -DOSS_SHELL \
	    -T sdk/shell/shell.ld -Wl,-e,ui_new_shell -Wl,--defsym=oss_entry=ui_new_shell -Wl,--gc-sections -Wl,-q -Wl,--no-warn-rwx-segments \
	    ui/ui_home_custom.c ui/ui_custom_screens.c apps/common/mini_libc.c -lgcc -o $@
$(OUT)/newui.S: $(OUT)/newui.elf ui/ui_new_file.h ../tools/uinew.py ../tools/osshell_pack.py ../tools/fxmods.py
	printf '#include "ui_new_file.h"\nconst struct ui_new_file f = UI_NEW_FILE;\n' | $(CC) $(CPU) -Iui -xc -c - -o $(OUT)/newui_front.o
	$(OBJCOPY) -O binary -j .rodata $(OUT)/newui_front.o $(OUT)/newui_front.bin
	python3 -I ../tools/uinew.py $< $(OUT)/newui_front.bin $(OUT)
$(OUT)/newui.o: $(OUT)/newui.S
	$(CC) $(CPU) -c $< -o $@

$(OUT)/drivers/tuner_ui.o: ui/tuner_ui.c ui/ui.h drivers/lcd.h $(UI_CUSTOM_H)
	@mkdir -p $(OUT)/drivers
	$(CC) $(CFLAGS) -Iui -c $< -o $@

$(OUT)/libdrivers.a: $(DRIVERS)
	rm -f $@
	$(AR) rcs $@ $^

# DSP (C++, CMSIS-DSP, DaisySP) in its own archive. Vendored code builds without -Werror.
$(OUT)/dsp/nam_a2.o: dsp/nam_a2.cpp dsp/nam_a2.h
	@mkdir -p $(OUT)/dsp
	$(CXX) $(CXXFLAGS) -O3 -c $< -o $@
$(OUT)/dsp/ir_conv.o: dsp/ir_conv.cpp dsp/ir_conv.h dsp/pconv.h
	@mkdir -p $(OUT)/dsp
	$(CXX) $(CXXFLAGS) -O3 -c $< -o $@
$(OUT)/dsp/nam_light.o: dsp/nam_light.cpp dsp/nam_light.h dsp/pconv.h dsp/nam_a2.h
	@mkdir -p $(OUT)/dsp
	$(CXX) $(CXXFLAGS) -O3 -c $< -o $@
$(OUT)/dsp/os_dsp.o: dsp/os_dsp.cpp dsp/os_dsp.h dsp/os4_fir.h dsp/os_math.h dsp/nam_a2.h dsp/nam_light.h dsp/ir_conv.h dsp/os_fx.h dsp/od_fx.h dsp/eq_design.h dsp/fx_types.h
	@mkdir -p $(OUT)/dsp
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/dsp/looper.o: dsp/looper.c dsp/looper.h
	@mkdir -p $(OUT)/dsp
	$(CC) $(CFLAGS) -c $< -o $@
$(OUT)/dsp/drums.o: dsp/drums.c dsp/drums.h
	@mkdir -p $(OUT)/dsp
	$(CC) $(CFLAGS) -O3 -c $< -o $@
$(OUT)/dsp/tuner.o: dsp/tuner.cpp dsp/tuner.h
	@mkdir -p $(OUT)/dsp
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/dsp/dcblock.o: $(TP)/DaisySP/Source/Utility/dcblock.cpp
	@mkdir -p $(OUT)/dsp
	$(CXX) $(DSPFLAGS) -std=c++17 -fno-exceptions -fno-rtti -c $< -o $@
$(OUT)/dsp/%.o: $(TP)/CMSIS-DSP/Source/FilteringFunctions/%.c
	@mkdir -p $(OUT)/dsp
	$(CC) $(DSPFLAGS) -c $< -o $@
# USB: TinyUSB device stack (MIT) + our board glue. TinyUSB REQUIRES -fno-strict-aliasing (its own
# build sets it): without it GCC dropped every queued event in tud_task_ext (v6..v6f: setups
# received, never answered).
TUSB    = $(TP)/tinyusb/src
USBINC  = -Iusb -I$(TUSB) -I$(TP)/CMSIS-Core/Include
USB_SRC = $(TUSB)/tusb.c $(TUSB)/common/tusb_fifo.c $(TUSB)/device/usbd.c \
          $(TUSB)/class/cdc/cdc_device.c $(TUSB)/class/audio/audio_device.c $(TUSB)/class/midi/midi_device.c \
          $(TUSB)/portable/chipidea/ci_hs/dcd_ci_hs.c
# usb_descriptors.c lives in each USB app's own directory: TinyUSB only references the descriptor
# callbacks weakly, so from inside an archive they would silently not be linked (v6/v6b bug).
USB_OBJ = $(patsubst $(TP)/%.c,$(OUT)/usb/%.o,$(USB_SRC)) $(OUT)/usb/usb_board.o $(OUT)/usb/usb_audio.o
$(OUT)/usb/%.o: $(TP)/%.c usb/tusb_config.h usb/fsl_device_registers.h
	@mkdir -p $(dir $@)
	$(CC) $(CPU) -Os -g -ffunction-sections -fdata-sections -fno-strict-aliasing $(USBINC) -Iinclude -c $< -o $@
$(OUT)/usb/%.o: usb/%.c usb/tusb_config.h usb/fsl_device_registers.h usb/usb_board.h usb/usb_audio.h include/rt.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(USBINC) -c $< -o $@
$(OUT)/libusb.a: $(USB_OBJ)
	rm -f $@
	$(AR) rcs $@ $^

$(OUT)/libdsp.a: $(DSP_OBJ)
	rm -f $@
	$(AR) rcs $@ $^

USB_REQ = -Wl,--require-defined=tud_descriptor_device_cb -Wl,--require-defined=tud_descriptor_configuration_cb \
          -Wl,--require-defined=tud_descriptor_string_cb
.SECONDEXPANSION:
# (no shell's memory: .sdram, which then holds the New Interface's pixels, has its whole megabyte)
$(OUT)/app.ld: apps/common/app.ld
	@mkdir -p $(OUT)
	sed -e 's/ORIGIN = 0x80140000, LENGTH = 0x01EC0000/ORIGIN = 0x80100000, LENGTH = 0x01F00000/' $< > $@
$(OUT)/%.elf: $$(if $$(filter v7-ui,$$*),$(OUT)/fxpack.o $(SHELL_OBJ)) $$(wildcard apps/$$*/*.c apps/$$*/*.h) ui/ui.h dsp/eq_design.h dsp/os_math.h dsp/os_dsp.h dsp/tuner.h dsp/drums.h dsp/looper.h drivers/presets.h drivers/slots.h drivers/flash.h $(COMMON) $(APP_LD) include/rt.h version.mk $(OUT)/libdrivers.a $(OUT)/libdsp.a $(OUT)/libusb.a
	@mkdir -p $(OUT)
	@mkdir -p $(OUT)/apps/$*
	@# (v74: the app's own sources as objects, so app.ld can find apps/v7-ui/main.o's read-only data by name)
	for f in $(wildcard apps/$*/*.c); do \
	    $(CC) $(CFLAGS) $(VERFLAGS) -Idsp -Iusb -Iui -I$(TUSB) -I$(TP)/CMSIS-Core/Include -c $$f -o $(OUT)/apps/$*/$$(basename $$f .c).o || exit 1; \
	done
	$(CC) $(CFLAGS) $(VERFLAGS) -Idsp -Iusb -Iui -I$(TUSB) -I$(TP)/CMSIS-Core/Include $(LDFLAGS) -T $(APP_LD) -Wl,-Map=$(OUT)/$*.map \
	    $(if $(wildcard apps/$*/usb_descriptors.c),$(USB_REQ)) \
	    $(COMMON) $(patsubst apps/$*/%.c,$(OUT)/apps/$*/%.o,$(wildcard apps/$*/*.c)) $(if $(filter v7-ui,$*),$(OUT)/fxpack.o $(SHELL_OBJ)) \
	    $(OUT)/libusb.a $(OUT)/libdsp.a $(OUT)/libdrivers.a -lgcc -o $@
	$(SIZE) $@

# v75: the firmware's own effect types as modules, packed into the resource area (tools/fxmods.py; drivers/fxmods.c)
FXMOD_DEPS = apps/v7-ui/help.txt ../tools/fxmods.py ../tools/osfx.py dsp/modules/engine.cpp dsp/fx_engine.h dsp/fx_types.h dsp/od_fx.h \
             dsp/os_fx.h dsp/os_math.h dsp/os4_fir.h dsp/eq_design.h sdk/os/osfx_abi.h sdk/module/module.ld
$(OUT)/fxpack.S: $(FXMOD_DEPS)
	@mkdir -p $(OUT)
	env -u CXX -u CC python3 -I ../tools/fxmods.py $(OUT)   # (its measuring program is for this computer)
$(OUT)/fxpack.o: $(OUT)/fxpack.S
	$(CC) $(CPU) -c $< -o $@

$(OUT)/shelltest.o: sdk/shell/test/tiny_home.cpp sdk/shell/osshell_abi.h sdk/shell/shell.ld ../tools/osshell_pack.py
	@mkdir -p $(OUT)
	python3 -I ../tools/osshell_pack.py $< $(OUT)/shelltest.osshell --id open-stomp.test --name "Tiny Home" --pie --asm $(OUT)/shelltest.S
	$(CC) $(CPU) -c $(OUT)/shelltest.S -o $@

$(OUT)/%.bin: $(OUT)/%.elf
	$(OBJCOPY) -O binary -R .res $< $@
	$(OBJCOPY) -O binary -j .res $< $(OUT)/$*-res.bin   # v48: the fonts (flash 0x60080000; mkupdate solo writes both)

clean:
	rm -rf $(OUT)
.PHONY: all clean
.PRECIOUS: $(OUT)/%.elf
