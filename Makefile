# SPDX-License-Identifier: MPL-2.0
# CoDriver for NBT Manager. Targets:
#   test              everything that runs on a desktop
#   test-asan         the same (not the package) under AddressSanitizer and UBSan
#   host              build/nbt-codriver-host (Linux, X11)
#   gallery           the screens as pictures in build/gallery
#   native            build/nbt-codriver-native, the head unit's payload (NBT Evo)
#   package           the signed package (APP_KEY; APP_VERSION, APP_SEQ)
#   check-static-init nothing of ours runs before main
#   notice            legal/NOTICE.txt (notice-check: it is current)
#   format, clean
SHELL := /bin/bash
.DEFAULT_GOAL := all

APP := codriver
BUILD_DIR ?= build
OBJ_DIR := $(BUILD_DIR)/obj

APP_VERSION ?= $(shell cat release/version)
APP_SEQ ?= 1
APP_KEY ?=
# Sibling checkouts: the SDK at the commit in release/sdk.ref (built into
# $(BUILD_DIR)/sdk), and NBT Manager, only for the package.
NBT_SDK_DIR ?= ../sdk
NBT_MGR_DIR ?= ../manager
CXX ?= g++
PYTHON ?= python3

NBT_SDK_BUILD_DIR := $(abspath $(BUILD_DIR))/sdk
include $(NBT_SDK_DIR)/nbt-sdk.mk
stamp = $(OBJ_DIR)/$(1).stamp

CORE_SRC := src/core/readings.cpp src/core/codriver.cpp src/core/link.cpp src/core/memory.cpp src/core/journal.cpp
VOICE_SRC := $(BUILD_DIR)/gen/voice.cpp
VOICE := assets/voice/lines.txt $(wildcard assets/voice/*.wav)
APP_SRC := $(CORE_SRC) src/app/speaker.cpp src/app/voice_reader.cpp src/app/service.cpp src/app/phone.cpp src/app/screen.cpp src/app/paint.cpp src/main.cpp $(VOICE_SRC)

APP_INC := $(NBT_SDK_INC) $(NBT_SDK_UI_INC) -Isrc
WARN := -std=c++11 -O2 -Wall -Wextra -Werror -Wno-format-truncation -fno-exceptions -fno-rtti
ASAN_FLAGS := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
HOST_COMPILE = $(CXX) $(APP_INC) $(WARN) $(CXXFLAGS)
ASAN_COMPILE = $(HOST_COMPILE) $(ASAN_FLAGS)
objs = $(patsubst %.cpp,$(OBJ_DIR)/$(1)/%.o,$(2))

HOST_APP := $(BUILD_DIR)/nbt-$(APP)-host
ASAN_APP := $(BUILD_DIR)/nbt-$(APP)-asan
TOOLS := test_core mixer render_gallery

.PHONY: all host test test-asan gallery check-static-init format native package notice notice-check clean
.SECONDARY:
all: host

$(VOICE_SRC): tools/embed_voice.py $(VOICE)
	@mkdir -p $(dir $@)
	$(PYTHON) $< $@ assets/voice/lines.txt

# --- Linux ---
$(OBJ_DIR)/host/%.o: %.cpp $(call stamp,host)
	@mkdir -p $(dir $@)
	$(HOST_COMPILE) -MMD -MP -c $< -o $@
$(OBJ_DIR)/asan/%.o: %.cpp $(call stamp,asan)
	@mkdir -p $(dir $@)
	$(ASAN_COMPILE) -MMD -MP -c $< -o $@

$(HOST_APP): $(call objs,host,$(APP_SRC)) $(NBT_SDK_UI_HOST_LIBS)
	$(CXX) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@
$(ASAN_APP): $(call objs,asan,$(APP_SRC)) $(NBT_SDK_UI_ASAN_LIBS)
	$(CXX) $(ASAN_FLAGS) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@
host: $(HOST_APP)

# --- Tests: the core's, the SDK's mixer as a stand-in for the car's, the
# pictures of the screens, then the program started as NBT Manager does. ---
# The pinned SDK's mixer now and then ends a prompt "in the mix" halfway: it
# reads the clock before it takes the lock, and a sound taken in between makes
# "now - taken_ms_" wrap around. The tests' mixer has that line corrected; the
# car's is NBT Manager's own.
MIXER_FIX := $(BUILD_DIR)/gen/audio_voice.cpp
$(MIXER_FIX): $(NBT_SDK_ROOT)/src/audio_voice.cpp Makefile
	@mkdir -p $(dir $@)
	@grep -q '!empty && now - taken_ms_ >=' $< || { echo "The SDK's mixer has changed: is MIXER_FIX still needed?"; exit 1; }
	sed 's/!empty && now - taken_ms_ >=/!empty \&\& now > taken_ms_ \&\& now - taken_ms_ >=/' $< >$@
$(call objs,host,$(MIXER_FIX)) $(call objs,asan,$(MIXER_FIX)): APP_INC += -I$(NBT_SDK_ROOT)/src
$(BUILD_DIR)/tests/host/mixer: $(call objs,host,$(MIXER_FIX))
$(BUILD_DIR)/tests/asan/mixer: $(call objs,asan,$(MIXER_FIX))

TOOL_SRC := $(CORE_SRC) src/app/speaker.cpp src/app/voice_reader.cpp src/app/screen.cpp src/app/paint.cpp $(VOICE_SRC)
$(addprefix $(BUILD_DIR)/tests/host/,$(TOOLS)): $(BUILD_DIR)/tests/host/%: $(OBJ_DIR)/host/tests/%.o $(call objs,host,$(TOOL_SRC)) $(NBT_SDK_UI_HOST_LIBS)
	@mkdir -p $(dir $@)
	$(CXX) $(filter %.o,$^) $(filter %.a,$^) $(NBT_SDK_HOST_LDLIBS) -o $@
$(addprefix $(BUILD_DIR)/tests/asan/,$(TOOLS)): $(BUILD_DIR)/tests/asan/%: $(OBJ_DIR)/asan/tests/%.o $(call objs,asan,$(TOOL_SRC)) $(NBT_SDK_UI_ASAN_LIBS)
	@mkdir -p $(dir $@)
	$(CXX) $(ASAN_FLAGS) $(filter %.o,$^) $(filter %.a,$^) $(NBT_SDK_HOST_LDLIBS) -o $@

run_tests = $(BUILD_DIR)/tests/$(1)/test_core && NBT_CODRIVER_APP=$(abspath $(2)) \
	NBT_CODRIVER_MIXER=$(abspath $(BUILD_DIR)/tests/$(1)/mixer) NBT_MGR_DIR=$(abspath $(NBT_MGR_DIR)) \
	NBT_SDK_DIR=$(NBT_SDK_ROOT) $(PYTHON) -m unittest discover -s tests -v
test: $(HOST_APP) $(addprefix $(BUILD_DIR)/tests/host/,$(TOOLS))
	$(call run_tests,host,$(HOST_APP))
test-asan: $(ASAN_APP) $(addprefix $(BUILD_DIR)/tests/asan/,$(TOOLS))
	export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1; \
		$(call run_tests,asan,$(ASAN_APP)) -k Launch

gallery: $(BUILD_DIR)/tests/host/render_gallery
	@mkdir -p $(BUILD_DIR)/gallery/car
	@echo '1 {"temperature":{"engine":93,"oil":84}}' >$(BUILD_DIR)/gallery/car/nbt-bridge1-cds-engine.temperature
	@echo '1 {"temperatureExterior":4}' >$(BUILD_DIR)/gallery/car/nbt-bridge1-cds-sensors.temperatureExterior
	@echo '1 {"fuel":{"range":120,"reserve":0,"tanklevel":12}}' >$(BUILD_DIR)/gallery/car/nbt-bridge1-cds-sensors.fuel
	NBT_CDS_DIR=$(abspath $(BUILD_DIR))/gallery/car $< $(BUILD_DIR)/gallery
	@set -e; for size in 1440x540 800x480; do mkdir -p $(BUILD_DIR)/gallery/$$size; \
		NBT_CDS_DIR=$(abspath $(BUILD_DIR))/gallery/car $< $(BUILD_DIR)/gallery/$$size $${size%x*} $${size#*x}; \
		$(PYTHON) tools/ppm_to_png.py $(BUILD_DIR)/gallery/$$size; done
	$(PYTHON) tools/ppm_to_png.py $(BUILD_DIR)/gallery

check-static-init: $(call objs,host,$(APP_SRC))
	@set -e; for obj in $^; do \
		ctors="$$(readelf -SW "$$obj" | grep -E '\.init_array|\.ctors' || true)"; \
		if test -n "$$ctors"; then echo "ERROR: static constructor in $$obj"; exit 1; fi; \
	done; echo "OK: no static constructor in our objects"
	+@$(NBT_SDK_MAKE) check-static-init

format:
	clang-format -i $(wildcard src/*.cpp src/*/*.cpp src/*/*.hpp tests/*.cpp)

# --- The head unit ("make -C ../sdk toolchain" once) ---
# A program of its own, not a module of nbt-runner's: the SDK has no voice
# prompts (MixPrompts) for modules.
NATIVE_APP := $(BUILD_DIR)/nbt-$(APP)-native
NATIVE_COMPILE = $(NBT_QNX_CXX) $(NBT_QNX_CXXFLAGS) $(NBT_QNX_SDK_INC) $(APP_INC) $(filter-out -Wno-format-truncation,$(WARN))
$(OBJ_DIR)/native/%.o: %.cpp $(call stamp,native) | nbt-sdk-qnx
	@mkdir -p $(dir $@)
	$(NATIVE_COMPILE) -MMD -MP -c $< -o $@
$(NATIVE_APP)-unstripped: $(call objs,native,$(APP_SRC)) $(NBT_SDK_UI_QNX_LIBS)
	$(call nbt_qnx_link,$@,$(filter %.o %.a,$^),$(NBT_SDK_QNX_LDLIBS))
$(NATIVE_APP): $(NATIVE_APP)-unstripped
	$(NBT_LLVM_BIN)/llvm-strip -o $@ $<
native: $(NATIVE_APP)
	@$(NBT_LLVM_BIN)/llvm-nm -D --defined-only $(NATIVE_APP)-unstripped | grep -qw kdMain \
		|| { echo "$(NATIVE_APP): kdMain is not exported"; exit 1; }

# --- The signed package, described by release/package.args ---
PACKAGE_INPUT ?= $(NATIVE_APP)
PACKAGE := $(BUILD_DIR)/$(APP)-$(APP_VERSION).nbt
package: $(PACKAGE_INPUT)
	@test -f "$(APP_KEY)" || { echo "APP_KEY must name the RSA signing key"; exit 1; }
	@test -f "$(NBT_MGR_DIR)/tools/package.py" || { echo "NBT_MGR_DIR=$(NBT_MGR_DIR) has no tools/package.py"; exit 1; }
	rm -f $(PACKAGE)
	$(PYTHON) $(NBT_MGR_DIR)/tools/package.py @release/package.args --version "$(APP_VERSION)" \
		--sequence "$(APP_SEQ)" --assets legal --key "$(APP_KEY)" --output $(PACKAGE) $(PACKAGE_INPUT)

notice:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py
notice-check:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py --check

clean:
	rm -rf $(BUILD_DIR)

-include $(shell find $(OBJ_DIR) -name '*.d' 2>/dev/null)
$(call nbt_stamp,$(call stamp,host),$(HOST_COMPILE),$(CXX))
$(call nbt_stamp,$(call stamp,asan),$(ASAN_COMPILE),$(CXX))
$(call nbt_stamp,$(call stamp,native),$(NATIVE_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
