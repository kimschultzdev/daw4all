# Nintendo Switch homebrew build. build_switch.sh runs this inside devkitPro's container:
#   make -f platform/switch/switch.mk nro
# The source lists and engine flags come from the main Makefile.
include Makefile

NX      = /opt/devkitpro
NXBIN   = $(NX)/devkitA64/bin/aarch64-none-elf-
NXPORT  = $(NX)/portlibs/switch
NXTOOLS = $(NX)/tools/bin
NB      = build/switch
NXARCH  = -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -ftls-model=local-exec
NXFLAGS = $(NXARCH) -D__SWITCH__ -D_GNU_SOURCE -D_REENTRANT -ffunction-sections -fdata-sections \
          -isystem $(NXPORT)/include -isystem $(NXPORT)/include/SDL2 -isystem $(NX)/libnx/include
NXCC    = $(NXBIN)gcc $(NXFLAGS)
# the vendored engine leans on headers other standard libraries pull in by themselves
NXCXX   = $(NXBIN)g++ $(NXFLAGS) $(addprefix -include ,memory functional string vector algorithm cmath cstring cstdint climits)

NX_SRC  = $(SRC) src/console.c
NX_OBJ  = $(patsubst third_party/sample4all/%.c,$(NB)/sa/%.o,$(NX_SRC:src/%.c=$(NB)/%.o)) \
          $(patsubst %.c,$(NB)/s4a/%.o,$(notdir $(S4A_SRC))) $(patsubst %.c,$(NB)/rs/%.o,$(notdir $(RS_SRC))) \
          $(addprefix $(NB)/,link.o wave.o wavetables.o vital.o pffft.o dsp.o lite.o)

.PHONY: nro
nro: $(NB)/$(BIN).nro

$(NB)/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
	$(NXCC) $(CFLAGS) -c $< -o $@
$(NB)/sa/%.o: third_party/sample4all/%.c $(HDR)
	@mkdir -p $(@D)
	$(NXCC) $(CFLAGS) -c $< -o $@
$(NB)/s4a/%.o: %.c $(S4A_HDR)
	@mkdir -p $(@D)
	$(NXCC) $(S4A_FLAGS) -c $< -o $@
$(NB)/rs/%.o: %.c
	@mkdir -p $(@D)
	$(NXCC) -O2 -std=gnu11 -w -c $< -o $@
# no D4A_LINK: Ableton Link's network layer has no Switch port
$(NB)/link.o: src/link.cpp src/link.h
	@mkdir -p $(@D)
	$(NXCXX) $(CXXFLAGS) -c $< -o $@
$(NB)/vital.o: $(W4_DIR)/vital_unity.cpp $(VITAL_SRC)
	@mkdir -p $(@D)
	$(NXCXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(NB)/wavetables.o: $(W4_DIR)/wavetables.cpp $(W4_DIR)/wavetables.h
	@mkdir -p $(@D)
	$(NXCXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(NB)/wave.o: src/wave.cpp src/wave.h
	@mkdir -p $(@D)
	$(NXCXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(NB)/pffft.o: $(W4_DIR)/pffft_unit.c
	@mkdir -p $(@D)
	$(NXCC) $(PFFFT_DEF) -c $< -o $@
$(NB)/dsp.o: src/dsp.cpp
	@mkdir -p $(@D)
	$(NXCXX) $(DSP_CXX) -c $< -o $@
$(NB)/lite.o: $(LITE_SRC)
	@mkdir -p $(@D)
	$(NXCXX) $(LITE_CXX) -c src/lite/lite.cpp -o $@

$(NB)/$(BIN).elf: $(NX_OBJ)
	$(NXBIN)g++ $(NXARCH) -specs=$(NX)/libnx/switch.specs -Wl,--gc-sections -Wl,--wrap=pthread_create \
	  -Wl,-Map,$(NB)/$(BIN).map -o $@ $(NX_OBJ) -L$(NXPORT)/lib -L$(NX)/libnx/lib \
	  -lSDL2 -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lm

# what the .nro carries inside: presets, samples, the guide and the licences. Always repacked:
# preset names have spaces, which make cannot list as dependencies.
.PHONY: $(NB)/$(BIN).nro
$(NB)/$(BIN).nro: $(NB)/$(BIN).elf
	rm -rf $(NB)/romfs && mkdir -p $(NB)/romfs
	cp -r port/daw4all/wave port/daw4all/kits port/daw4all/sounds port/daw4all/samples port/daw4all/licenses port/daw4all/CONTROLS.md port/daw4all/LICENSE \
	  port/daw4all/LICENSE.font-barlow.txt $(NB)/romfs/
	cp platform/switch/licenses/* $(NB)/romfs/licenses/
	find $(NB)/romfs -name '.*' -type f -delete
	$(NXTOOLS)/nacptool --create "$(BIN)" "Kim Schultz" "$(VERSION)" $(NB)/$(BIN).nacp
	$(NXTOOLS)/elf2nro $< $@ --icon=platform/switch/icon.jpg --nacp=$(NB)/$(BIN).nacp --romfsdir=$(NB)/romfs
