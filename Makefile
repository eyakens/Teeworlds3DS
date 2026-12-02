# Native Old 3DS build; desktop SDL/OpenGL backends are not compiled.
ifeq ($(strip $(DEVKITARM)),)
$(error Set DEVKITARM and DEVKITPRO or run tools/build-3ds.ps1)
endif
include $(DEVKITARM)/3ds_rules
.DEFAULT_GOAL := all

UP := upstream/teeworlds-0.7.5-src
BUILD := build
TARGET := teeworlds
PORTLIBS := $(DEVKITPRO)/portlibs/3ds
ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
INC := -I$(UP)/src -I$(BUILD) -Iplatform/3ds -Iplatform/3ds/compat -I$(CTRULIB)/include \
       -I$(PORTLIBS)/include -I$(PORTLIBS)/include/freetype2 \
       -I$(UP)/src/engine/external/pnglite -I$(UP)/src/engine/external/wavpack
CPPFLAGS := $(INC) -D__3DS__ -DCONF_RELEASE
CFLAGS := $(ARCH) -O2 -g -ffunction-sections -fdata-sections -Wall -Wno-unused-parameter -std=gnu11
CXXFLAGS := $(ARCH) -O2 -g -ffunction-sections -fdata-sections -Wall -Wno-unused-parameter -fno-rtti -fno-exceptions -std=gnu++11
LDFLAGS := $(ARCH) -specs=3dsx.specs -Wl,--gc-sections,-Map,$(BUILD)/teeworlds.map \
           -L$(CTRULIB)/lib -L$(PORTLIBS)/lib
LIBS := -lfreetype -lpng -lbz2 -lz -lcitro3d -lctru -lm
PYTHON ?= python3

BASE_C := $(UP)/src/base/system.c $(UP)/src/base/hash.c $(UP)/src/base/hash_bundled.c $(UP)/src/base/hash_libtomcrypt.c
DEP_C := $(wildcard $(UP)/src/engine/external/json-parser/*.c) \
         $(wildcard $(UP)/src/engine/external/md5/*.c) \
         $(wildcard $(UP)/src/engine/external/pnglite/*.c) \
         $(wildcard $(UP)/src/engine/external/wavpack/*.c)
ENGINE_CPP := $(wildcard $(UP)/src/engine/shared/*.cpp) \
              $(filter-out $(UP)/src/engine/client/backend_sdl.cpp $(UP)/src/engine/client/graphics_threaded.cpp \
                $(UP)/src/engine/client/input.cpp,$(wildcard $(UP)/src/engine/client/*.cpp))
GAME_CPP := $(wildcard $(UP)/src/game/*.cpp) $(wildcard $(UP)/src/game/client/*.cpp) \
            $(wildcard $(UP)/src/game/client/components/*.cpp) $(wildcard $(UP)/src/game/editor/*.cpp)
PORT_CPP := $(wildcard platform/3ds/*.cpp)
GEN_CPP := $(BUILD)/generated/protocol.cpp $(BUILD)/generated/client_data.cpp $(BUILD)/generated/git_revision.cpp
C_OBJECTS := $(patsubst %.c,$(BUILD)/obj/%.o,$(BASE_C) $(DEP_C))
CPP_OBJECTS := $(patsubst %.cpp,$(BUILD)/obj/%.o,$(ENGINE_CPP) $(GAME_CPP) $(PORT_CPP) $(GEN_CPP))
OBJECTS := $(C_OBJECTS) $(CPP_OBJECTS) $(BUILD)/vertex_shbin.o

.PHONY: all generate package test native-ddnet-tests
all: $(TARGET).3dsx

$(BUILD)/generated/.stamp $(GEN_CPP) $(BUILD)/generated/protocol.h $(BUILD)/generated/client_data.h $(BUILD)/generated/nethash.cpp &: tools/generate.py $(wildcard $(UP)/datasrc/*.py) $(UP)/src/game/gamecore.cpp $(UP)/src/game/tuning.h $(UP)/src/engine/shared/protocol.h
	@mkdir -p $(BUILD)/generated
	$(PYTHON) tools/generate.py
	@touch $(BUILD)/generated/.stamp
generate: $(BUILD)/generated/.stamp

$(OBJECTS): $(BUILD)/generated/.stamp
$(BUILD)/obj/platform/3ds/graphics.o: $(BUILD)/vertex_shbin.h

$(BUILD)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/vertex.shbin: platform/3ds/vertex.v.pica
	@mkdir -p $(BUILD)
	$(DEVKITPRO)/tools/bin/picasso -o $@ $<
$(BUILD)/vertex_shbin.s $(BUILD)/vertex_shbin.h &: $(BUILD)/vertex.shbin
	cd $(BUILD) && $(DEVKITPRO)/tools/bin/bin2s vertex.shbin > vertex_shbin.s
	@printf '#pragma once\nextern const unsigned char vertex_shbin[];\nextern const unsigned int vertex_shbin_size;\n' > $(BUILD)/vertex_shbin.h
$(BUILD)/vertex_shbin.o: $(BUILD)/vertex_shbin.s
	$(CC) $(ARCH) -c $< -o $@

$(TARGET).elf: $(OBJECTS)
	$(CXX) $(LDFLAGS) $(OBJECTS) $(LIBS) -o $@
	$(DEVKITARM)/bin/arm-none-eabi-size $@
platform/3ds/assets/launcher-icon.png: tools/make_launcher_icon.py $(UP)/other/icons/teeworlds.ico
	$(PYTHON) tools/make_launcher_icon.py
$(TARGET).smdh: platform/3ds/assets/launcher-icon.png Makefile
	$(DEVKITPRO)/tools/bin/smdhtool --create 'Teeworlds 3DS' 'Native Teeworlds 0.7.5 online port' 'eyakens' platform/3ds/assets/launcher-icon.png $@
$(TARGET).3dsx: $(TARGET).elf $(TARGET).smdh
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=$(TARGET).smdh

package: all
	$(PYTHON) tools/package_clean_install.py --local-build --output dist/teeworlds-local-hbl.zip --report-output $(BUILD)/local-package.json --install-doc docs/READABLE_UI.md
test: generate
	$(PYTHON) -m unittest discover -s tests -v

# Developer-only standalone validation; never copied by tools/package.py.
DD_TEST_OBJECTS := $(patsubst %.c,$(BUILD)/obj/%.o,$(BASE_C)) \
 $(BUILD)/obj/$(UP)/src/engine/external/md5/md5.o \
 $(addprefix $(BUILD)/obj/$(UP)/src/engine/shared/,map.o datafile.o storage.o linereader.o snapshot.o compression.o) \
  $(addprefix $(BUILD)/obj/platform/3ds/,ddnet_map.o ddnet_compat.o map_validation.o compact_tiles.o map_download.o snapshot_selftest.o native_log.o) \
 $(addprefix $(BUILD)/obj/$(UP)/src/game/,layers.o collision.o)
$(BUILD)/ddnet-map-tests.elf: tests/native_ddnet.cpp $(DD_TEST_OBJECTS) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(ARCH) -specs=3dsx.specs -Wl,--gc-sections -L$(CTRULIB)/lib -L$(PORTLIBS)/lib $< $(DD_TEST_OBJECTS) -lz -lctru -lm -o $@
$(BUILD)/ddnet-map-tests.3dsx: $(BUILD)/ddnet-map-tests.elf
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@
native-ddnet-tests: $(BUILD)/ddnet-map-tests.3dsx

-include $(C_OBJECTS:.o=.d) $(CPP_OBJECTS:.o=.d)
