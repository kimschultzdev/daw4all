# daw4all -- a DAW for Linux handhelds (C11 + SDL2), made for the R36 Ultra
# Kim Schultz · @kimschultz.jpg · kimschultz.com.br -- GPL-3.0-or-later
#
#   make host      desktop build for this machine (needs sdl2-config)
#   make test      offline smoke test: scripted input, screenshots, WAV render
#   make shots     layout previews of every tab at 720x720 and 640x480 -> shots/
#   make aarch64   handheld binary build/daw4all.aarch64 (aarch64-linux-gnu-gcc, else zig cc)
#   make port      PortMaster zip in dist/
#   make switch    Nintendo Switch homebrew .nro in dist/ (Docker + devkitPro)
#   make windows   Windows x64 zip in dist/         make linux     Linux x86_64 tar.gz
#   make macos     Apple Silicon and Intel apps     make android   Android .apk (first: make android-tools)
#   make sd        copy the handheld build to the SD card (only when Kim says so)
#   make clean
#
# The app is C11. C++ pieces: src/link.cpp (Ableton Link), src/wave.cpp (the WAVE engine:
# wave4all's sound engine = Vital's synthesis, third_party/wave4all) and src/dsp.cpp
# (Signalsmith Stretch + audio-resampler for clips). seq4all's engines (third_party/seq4all)
# are C11 and drive the GEN channels through src/gen_core.c.

VERSION = 1.4.5
BIN     = daw4all
# engine versions (written by `make sync`) -> SETTINGS > SONG > ENGINES
ENGINES := $(shell awk '{printf "%s%s %s", (NR>1 ? " \302\267 " : ""), $$1, $$2}' third_party/ENGINES 2>/dev/null)
ENGINE_DEF = -DD4A_ENGINES='"$(ENGINES)"'
S4A_DIR  = third_party/seq4all
SRC = src/main.c src/fn.c src/device.c third_party/sample4all/sample4all.c src/ui.c src/ui_input.c src/ui_config.c src/sample_index.c src/input.c src/audio.c src/fx.c src/live.c src/synth.c src/kits.c src/sampler.c src/sounds.c src/sf2.c src/library.c src/drumgen.c src/song.c src/edit.c src/midi.c src/fonts.c src/third.c src/gen.c src/midiclock.c src/midifile.c src/docs.c
HDR = src/kits_134.h src/console.h src/project.h third_party/sample4all/sample4all.h third_party/sample4all/sample4all_kits.h src/midiclock.h src/daw.h src/song.h src/wave.h src/gen_core.h src/gen_view.h $(S4A_DIR)/core/s4a_view.h src/device.h src/ui_input.h src/ui_config.h src/sample_index.h $(wildcard src/edit/*.c src/ui/*.c) src/lite/lite.h src/lite/presets.h src/levels.h src/ui/themes.h src/fx.h src/live.h src/sampler.h src/library.h

# seq4all's engines (C11). Its UI theme_set would clash with ours: renamed.
S4A_SRC  = src/gen_core.c $(wildcard $(S4A_DIR)/core/*.c) $(wildcard $(S4A_DIR)/ui/*.c)
S4A_HDR  = $(wildcard $(S4A_DIR)/core/*.h) $(wildcard $(S4A_DIR)/ui/*.h) src/gen_core.h src/gen_view.h
S4A_FLAGS = -std=gnu11 -O2 -fno-math-errno -Wno-unused-parameter -Dtheme_set=s4a_theme_set -DS4A_VIEW -I$(S4A_DIR)/core -I$(S4A_DIR)/ui -Isrc

# wave4all's engine (Vital's synthesis as one unit) + pffft (NEON on the R36)
W4_DIR    = third_party/wave4all
VITAL_DIRS = $(shell find $(W4_DIR)/vital/src/synthesis -type d -not -path '*effects_engine*')
VITAL_INC = -I$(W4_DIR)/shim -I$(W4_DIR)/vital/src -I$(W4_DIR)/vital/src/common -I$(W4_DIR)/vital/third_party \
            -I$(W4_DIR)/pffft -I$(W4_DIR) $(addprefix -I,$(VITAL_DIRS))
VITAL_DEF = -DNDEBUG -DWAVE4ALL_KISSFFT=1 -DWAVE4ALL_PFFFT=1
VITAL_SRC = $(shell find $(W4_DIR)/vital/src -name '*.cpp' -o -name '*.h') $(wildcard $(W4_DIR)/shim/*.h)
W4_CXX    = -O3 -std=c++17 -fno-math-errno -Wno-implicit-const-int-float-conversion -Wno-deprecated-literal-operator \
            -Wno-vla-cxx-extension -Wno-unknown-warning-option -Wno-deprecated-declarations
PFFFT_DEF = -I$(W4_DIR)/pffft -O3 -DPFFFT_ENABLE_NEON -Wno-\#pragma-messages
# clip tools: audio-resampler (C) + Signalsmith Stretch (C++ headers)
RS_SRC    = third_party/audio-resampler/resampler.c third_party/audio-resampler/extrapolator.c
DSP_CXX   = -O2 -std=c++17 -fno-math-errno -Ithird_party
# WAVE4ALL LITE, the built-in synthesizer
LITE_SRC  = $(wildcard src/lite/*.h) src/lite/lite.cpp src/song.h
LITE_CXX  = -O3 -std=c++17 -fno-math-errno -fno-trapping-math -fno-exceptions -fno-rtti -Wall -Wextra

CFLAGS  ?= -O2
CFLAGS  += -std=gnu11 -fno-math-errno -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers
CFLAGS  += $(ENGINE_DEF)
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -fno-math-errno -Wno-deprecated-declarations
CC      ?= cc
CXX     ?= c++
CC_ARM  ?= aarch64-linux-gnu-gcc
CXX_ARM ?= aarch64-linux-gnu-g++
STRIP_ARM ?= aarch64-linux-gnu-strip
ARM_INC ?= cross/include
ARM_LIB ?= cross/lib
ZIG     ?= $(shell command -v zig 2>/dev/null || (python3 -c "import ziglang" 2>/dev/null && echo "python3 -m ziglang"))
NAME    = $(BIN)-$(VERSION)
# zig's default caches live outside the workspace; keep them in build/ so a
# sandboxed or read-only home directory cannot break the cross build.
ZIG_GLOBAL_CACHE_DIR ?= $(CURDIR)/build/zig-global
ZIG_LOCAL_CACHE_DIR  ?= $(CURDIR)/build/zig-local
export ZIG_GLOBAL_CACHE_DIR ZIG_LOCAL_CACHE_DIR

UNAME := $(shell uname -s)
HOST_FLAGS = $$(sdl2-config --cflags)
HOST_LIBS  = $$(sdl2-config --libs)
ifeq ($(UNAME),Darwin)
HOST_FLAGS += -I$$(sdl2-config --prefix)/include
LINK_PLATFORM = -DLINK_PLATFORM_MACOSX=1
else
LINK_PLATFORM = -DLINK_PLATFORM_LINUX=1
endif
LINK_INC = -DD4A_LINK=1 -Ithird_party/link/include -Ithird_party/asio/include $(LINK_PLATFORM)
LINK_INC_ARM = -DD4A_LINK=1 -Ithird_party/link/include -Ithird_party/asio/include -DLINK_PLATFORM_LINUX=1

HOST_OBJ = $(patsubst third_party/sample4all/%.c,build/host/sa/%.o,$(SRC:src/%.c=build/host/%.o))
S4A_HOST = $(patsubst %.c,build/host/s4a/%.o,$(notdir $(S4A_SRC)))
RS_HOST  = $(patsubst %.c,build/host/rs/%.o,$(notdir $(RS_SRC)))
EXTRA_HOST = $(S4A_HOST) $(RS_HOST) build/host/wave.o build/host/wavetables.o build/host/vital.o build/host/pffft.o build/host/dsp.o build/host/lite.o
vpath %.c $(S4A_DIR)/core $(S4A_DIR)/ui third_party/audio-resampler src

.PHONY: host console-sim switch test shots desktop-shot aarch64 port sd clean regressions perf ubsan verify ui-input-test sample-index-test ui-config-test device-registry-test

host: build/$(BIN).host
build/host/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(HOST_FLAGS) -c $< -o $@
build/host/sa/%.o: third_party/sample4all/%.c $(HDR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(HOST_FLAGS) -c $< -o $@
build/link.host.o: src/link.cpp $(HDR)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) $(LINK_INC) -c $< -o $@
build/host/s4a/%.o: %.c $(S4A_HDR)
	@mkdir -p build/host/s4a
	$(CC) $(S4A_FLAGS) -c $< -o $@
build/host/rs/%.o: %.c
	@mkdir -p build/host/rs
	$(CC) -O2 -std=gnu11 -w -c $< -o $@
build/host/vital.o: $(W4_DIR)/vital_unity.cpp $(VITAL_SRC)
	@mkdir -p build/host
	$(CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
build/host/pffft.o: $(W4_DIR)/pffft_unit.c
	@mkdir -p build/host
	$(CC) $(PFFFT_DEF) -c $< -o $@
build/host/wavetables.o: $(W4_DIR)/wavetables.cpp $(W4_DIR)/wavetables.h
	@mkdir -p build/host
	$(CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
build/host/wave.o: src/wave.cpp src/wave.h src/wave_bank.h
	@mkdir -p build/host
	$(CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
build/host/lite.o: $(LITE_SRC)
	@mkdir -p build/host
	$(CXX) $(LITE_CXX) -c src/lite/lite.cpp -o $@
# Build the selection defaults without rewriting the reference patches.
src/wave_bank.h: tools/wave-voicing.py
	python3 tools/wave-voicing.py
src/lite/presets.h: src/lite/presets.json tools/lite-presets.py tools/lite_voicing.py
	python3 tools/lite-presets.py
build/host/dsp.o: src/dsp.cpp
	@mkdir -p build/host
	$(CXX) $(DSP_CXX) -c $< -o $@
build/$(BIN).host: $(HOST_OBJ) $(EXTRA_HOST) build/link.host.o
	$(CXX) $(CXXFLAGS) -o $@ $(HOST_OBJ) $(EXTRA_HOST) build/link.host.o $(HOST_LIBS) -lm -lpthread

# The Nintendo Switch code paths (src/console.h) as a desktop program, for test/console.py
CSIM_SRC = $(filter src/%,$(SRC)) src/console.c
CSIM_OBJ = $(CSIM_SRC:src/%.c=build/console/%.o)
console-sim: build/$(BIN).console
build/console/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $(HOST_FLAGS) -DD4A_CONSOLE_SIM -c $< -o $@
build/console/link.o: src/link.cpp src/link.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/$(BIN).console: $(CSIM_OBJ) build/console/link.o build/host/sa/sample4all.o $(EXTRA_HOST)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(HOST_LIBS) -lm -lpthread

# Smoke test 1: an empty song, click on at 120 BPM, 2 s of play -> exactly 4 clicks.
# Smoke test 2: the demo through every tab, a WAV render, and a song save + reload.
test: build/$(BIN).host build/$(BIN).console
	$(MAKE) ui-input-test
	$(MAKE) sample-index-test
	$(MAKE) ui-config-test
	$(MAKE) device-registry-test
	mkdir -p build/test
	$(CC) $(CFLAGS) -Ithird_party/sample4all test/sample4all.c third_party/sample4all/sample4all.c -lm -o build/test/sample4all
	./build/test/sample4all
	$(CC) $(CFLAGS) test/midiclock.c src/midiclock.c -lm -o build/test/midiclock
	./build/test/midiclock
	python3 test/controller.py ./build/$(BIN).host
	python3 test/timing.py ./build/$(BIN).host
	python3 test/oldsongs.py ./build/$(BIN).host
	python3 test/automation.py ./build/$(BIN).host
	@# 1.24: stems, MIDI files, MIDI clock SEND / FOLLOW
	python3 test/stems.py ./build/$(BIN).host
	python3 test/midifile.py ./build/$(BIN).host
	python3 test/midiclock.py ./build/$(BIN).host
	python3 test/gen.py ./build/$(BIN).host
	python3 test/gen-chooser.py ./build/$(BIN).host
	python3 test/gen-stage.py ./build/$(BIN).host
	python3 test/arrange-select-move.py ./build/$(BIN).host
	python3 test/arrange-grid.py ./build/$(BIN).host
	python3 test/arrange-grid-layer.py ./build/$(BIN).host
	python3 test/clip-mute.py ./build/$(BIN).host
	python3 test/groove.py ./build/$(BIN).host
	python3 test/duck140.py ./build/$(BIN).host
	python3 test/euclid140.py ./build/$(BIN).host
	python3 test/render141.py ./build/$(BIN).host
	python3 test/library142.py ./build/$(BIN).host
	python3 test/instruments143.py ./build/$(BIN).host
	python3 test/preset-silent.py ./build/$(BIN).host
	python3 test/master-meter.py ./build/$(BIN).host
	python3 test/wave-editor.py ./build/$(BIN).host
	python3 test/inserts.py ./build/$(BIN).host
	python3 test/live-fx.py ./build/$(BIN).host
	python3 test/sounds.py
	python3 tools/wave-voicing.py --check
	python3 test/voicing.py ./build/$(BIN).host
	python3 test/preset-menu.py ./build/$(BIN).host
	python3 test/lite.py
	python3 test/lite-bank.py ./build/$(BIN).host
	python3 test/levels.py
	python3 test/perform.py ./build/$(BIN).host
	python3 test/matrix.py ./build/$(BIN).host
	python3 test/gen-gate.py ./build/$(BIN).host
	python3 test/limits.py ./build/$(BIN).host
	python3 test/mouse-keys.py ./build/$(BIN).host
	python3 test/docs.py ./build/$(BIN).host
	python3 test/wave-page.py ./build/$(BIN).host
	python3 tools/themes.py --check
	python3 test/sample-page.py ./build/$(BIN).host
	$(CC) -O2 -Isrc -Ithird_party -o build/smplab test/sampler.c src/sampler.c -lm && ./build/smplab
	python3 test/sampler-page.py ./build/$(BIN).host
	python3 test/sampler-preview.py ./build/$(BIN).host
	python3 test/instruments.py ./build/$(BIN).host
	python3 test/kits.py ./build/$(BIN).host
	python3 test/optimised.py
	python3 test/mixer.py ./build/$(BIN).host
	$(CC) -O2 -Ithird_party -o build/fxlab test/fxlab.c src/fx.c -lm && ./build/fxlab
	python3 test/plugin-switch.py ./build/$(BIN).host
	python3 test/cores.py ./build/$(BIN).host
	python3 test/arrange-group.py ./build/$(BIN).host
	python3 test/projects.py ./build/$(BIN).host
	python3 test/arrange-select-r2.py ./build/$(BIN).host
	python3 test/arrange-clip-shortcuts.py ./build/$(BIN).host
	python3 test/arrange-edges.py ./build/$(BIN).host
	python3 test/arrange-clip-preview-bounds.py ./build/$(BIN).host
	python3 test/split.py ./build/$(BIN).host
	python3 test/pads.py ./build/$(BIN).host
	python3 test/metronome.py ./build/$(BIN).host
	python3 test/markers.py ./build/$(BIN).host
	python3 test/duprange.py ./build/$(BIN).host
	python3 test/quantise.py ./build/$(BIN).host
	python3 test/rolltools.py ./build/$(BIN).host
	python3 test/roll-clip-slide.py ./build/$(BIN).host
	python3 test/clip-window.py ./build/$(BIN).host
	python3 test/duck.py ./build/$(BIN).host
	python3 test/chop.py ./build/$(BIN).host
	python3 test/genprint.py ./build/$(BIN).host
	python3 test/regressions.py ./build/$(BIN).host
	python3 test/console.py ./build/$(BIN).console
	@# the default button map is fixed for 1.x: a change here must be deliberate
	mkdir -p build/test/map && rm -f build/test/map/mapping.conf && D4A_TEST=1 D4A_DEMO=0 D4A_SECONDS=1 D4A_DATA=build/test/mapdata D4A_SCRIPT="0.1:mapsave=build/test/map" ./build/$(BIN).host >/dev/null 2>&1
	diff -u test/mapping-1.x.conf build/test/map/mapping.conf && echo "mapping: OK, the 1.x defaults"
	D4A_TEST=1 D4A_DEMO=0 D4A_RES=720x720 D4A_SECONDS=3 D4A_WAV=build/test/click.wav \
	  D4A_SCRIPT="0:new,0:tempo=120,0:click=1,0.5:tap=START,2.5:tap=START,2.6:shot=build/test/empty.png" \
	  ./build/$(BIN).host
	@sh test/check_wav.sh build/test/click.wav
	D4A_TEST=1 D4A_RES=720x720 D4A_SECONDS=9 D4A_WAV=build/test/demo.wav \
	  D4A_SCRIPT="0:tap=R1,0.1:tap=R1,0.2:tap=R1,0.3:tap=R1,0.4:tap=R1,0.5:locate=8,0.5:play,8:stop,8.5:act=SAVE" \
	  ./build/$(BIN).host
	@test -s build/test-data/projects/SONG1.d4a && echo "save: OK" || (echo "save: FAIL"; exit 1)
	@sh test/check_audio.sh build/test/demo.wav
	# SAMPLER: the demo's track 0 notes through the bundled PLUCK sample
	D4A_TEST=1 D4A_DEMO=1 D4A_RES=720x720 D4A_SECONDS=3 D4A_WAV=build/test/sampler.wav \
	  D4A_SCRIPT="0:track=0,0:sampler=port/daw4all/samples/PLUCK.wav,0.1:locate=0,0.1:play,2.5:stop" \
	  ./build/$(BIN).host
	@sh test/check_audio.sh build/test/sampler.wav
	# 1.15 WAVE: the demo with WAVE on (3 channels get wave4all), rendered
	D4A_TEST=1 D4A_DEMO=1 D4A_RES=720x720 D4A_SECONDS=6 D4A_WAV=build/test/wave.wav D4A_DATA=build/test-wave \
	  D4A_SCRIPT="0:engine=1,0:track=3,0:wpre=2,0.1:locate=8,0.1:play,0.2:tab=2,0.3:shot=build/test/wave-synth.png,5.5:stop" \
	  ./build/$(BIN).host 2>&1 | grep -E "test:|wave:|error" ; true
	@sh test/check_audio.sh build/test/wave.wav
	# 1.15 GEN: MOODS on the PAD channel, BUBBLES' BASS part on BASS; 8 bars at 124, PRINT, save + reload
	D4A_TEST=1 D4A_DEMO=0 D4A_RES=720x720 D4A_SECONDS=17 D4A_WAV=build/test/gen.wav D4A_DATA=build/test-gen \
	  D4A_SCRIPT="0:new,0:gen=3/3/0,0:gen=1/2/2,0:tab=3,0:track=3,0.1:locate=0,0.1:play,8:genturn=0/2,15.8:print=3,16:stop,16.2:shot=build/test/gen.png,16.3:save=build/test/gen.d4a,16.5:load=build/test/gen.d4a,16.6:act=TRACK_NEXT" \
	  ./build/$(BIN).host 2>&1 | grep -E "test:|error" ; true
	@sh test/check_audio.sh build/test/gen.wav
	@grep -c "^gen " build/test/gen.d4a >/dev/null && grep -q "^gen4all " build/test/gen.d4a && echo "gen save: OK" || (echo "gen save: FAIL"; exit 1)
	# 1.15 WARP (Signalsmith Stretch): the 124 BPM demo loop dropped into a 112 BPM song, then
	# key-locked +3 semitones (Signalsmith) and turntable -2 (sinc resampler)
	D4A_TEST=1 D4A_DEMO=0 D4A_RES=720x720 D4A_SECONDS=5 D4A_WAV=build/test/warp.wav D4A_DATA=build/test-warp \
	  D4A_SCRIPT="0:new,0:tempo=112,0:track=3,0:bar=0,0:sample=port/daw4all/samples/DEMO_LOOP.wav,0:warp,0.2:locate=0,0.2:play,4.8:stop" \
	  ./build/$(BIN).host 2>&1 | grep -E "test:|error" ; true
	@sh test/check_audio.sh build/test/warp.wav 100
	D4A_TEST=1 D4A_DEMO=0 D4A_RES=720x720 D4A_SECONDS=5 D4A_WAV=build/test/pitch.wav D4A_DATA=build/test-warp \
	  D4A_SCRIPT="0:new,0:tempo=124,0:track=3,0:bar=0,0:sample=port/daw4all/samples/DEMO_LOOP.wav,0.1:aedit=3/1/1.0/0,0.15:aedit=-2/0/1.0/0,0.2:locate=0,0.2:play,4.8:stop" \
	  ./build/$(BIN).host 2>&1 | grep -E "test:|error" ; true
	@sh test/check_audio.sh build/test/pitch.wav 100
	@echo "synth presets:"
	@D4A_PLUGTEST=1 ./build/$(BIN).host >build/test/presets.txt && tail -7 build/test/presets.txt

ui-input-test:
	@mkdir -p build/test
	$(CC) -std=gnu11 -Wall -Wextra -Werror $(HOST_FLAGS) test/ui_input.c src/ui_input.c $(HOST_LIBS) -o build/test/ui_input
	./build/test/ui_input

sample-index-test:
	@mkdir -p build/test
	$(CC) -std=gnu11 -Wall -Wextra -Werror test/sample_index.c src/sample_index.c -o build/test/sample_index
	./build/test/sample_index

ui-config-test:
	@mkdir -p build/test
	$(CC) -std=gnu11 -Wall -Wextra -Werror $(HOST_FLAGS) test/ui_config.c src/ui_config.c -o build/test/ui_config
	./build/test/ui_config

device-registry-test:
	@mkdir -p build/test
	$(CC) -std=gnu11 -Wall -Wextra -Werror test/device_registry.c src/device.c -o build/test/device_registry
	./build/test/device_registry

regressions: build/$(BIN).host
	python3 test/regressions.py ./build/$(BIN).host

verify: test regressions perf shots desktop-shot aarch64
	@git diff --check
	@echo "verify: host, regressions, perf, screenshots, aarch64 and diff checks passed"

perf: build/$(BIN).host
	sh test/perf.sh

ubsan:
	sh test/ubsan.sh

# Screens for Kim: every tab at 720x720 (R36 Ultra) and 640x480 (R36S & co.)
SHOT_RES = 720x720 640x480
# docs/daw4all.json, written by the program from its own tables
docs-json: host
	D4A_TEST=1 D4A_DEMO=0 D4A_SECONDS=1 D4A_DATA=build/docs D4A_SCRIPT="0:new,0.1:docs=docs/daw4all.json" ./build/$(BIN).host

shots: build/$(BIN).host
	mkdir -p shots
	@for r in $(SHOT_RES); do \
	  D4A_TEST=1 D4A_DATA=build/shots-data D4A_RES=$$r D4A_SECONDS=6 \
	  D4A_SCRIPT="0:locate=8,0:play,1.5:track=1,1.5:bar=5,1.5:clip=5,1.5:shot=shots/$$r-1-arrange.png,1.6:tab=1,1.6:cell=4.45,1.6:shot=shots/$$r-2-roll.png,1.7:lane=2,1.7:shot=shots/$$r-3-roll-lane.png,1.8:lane=0,1.8:tab=2,1.8:syn=2.0,1.8:shot=shots/$$r-4-synth.png,1.82:tab=3,1.82:gen=1/3/0,1.82:genrow=1.1,1.84:shot=shots/$$r-4a-gen.png,1.85:gen=1/0/0,1.85:tab=4,1.86:shot=shots/$$r-4b-matrix.png,1.9:tab=5,1.9:mix=1.0,1.9:shot=shots/$$r-5-mix.png,2:tab=6,2:stick=2.600,2:stick=3.-400,2:pads=1,2:shot=shots/$$r-6-perform.png,2.1:stick=2.0,2.1:stick=3.0,2.1:pads=0,2.1:tab=0,2.1:down=SELECT,2.1:shot=shots/$$r-7-hold-select.png,2.1:up=SELECT,2.1:down=START,2.1:shot=shots/$$r-8-hold-start.png,2.1:up=START,2.2:overlay=settings,2.2:shot=shots/$$r-9-settings.png,2.3:setpage=3,2.3:shot=shots/$$r-10-pad-map.png,2.35:setpage=4,2.4:shot=shots/$$r-11-midi.png,2.45:overlay=none,2.5:overlay=plugins,2.6:shot=shots/$$r-12-presets.png,2.7:tap=B,2.8:plug=8/0,4.8:shot=shots/$$r-13-sample4all.png,4.9:down=FN,4.9:shot=shots/$$r-14-fn.png,5:tap=R3,5:up=FN,5.1:down=B,5.1:shot=shots/$$r-15-drums.png,5.2:up=B,5.3:tab=2,5.3:track=3,5.3:sound=3/1/0,5.35:tap=DOWN,5.4:tap=DOWN,5.45:noteon=60/100,5.6:shot=shots/$$r-16-sampler.png,5.65:sound=3/11/0,5.7:noteon=40/100,5.8:shot=shots/$$r-17-sampler-slices.png" \
	  ./build/$(BIN).host || exit 1; done

# Large-screen gate: desktop layout is opt-in and uses the same input registry.
desktop-shot: build/$(BIN).host
	@mkdir -p build/desktop-shot-data
	@printf 'desktop_layout 1\nui_scale 0\n' > build/desktop-shot-data/settings.conf
	@SDL_VIDEODRIVER=dummy D4A_TEST=1 D4A_DEMO=1 D4A_DATA=build/desktop-shot-data D4A_RES=1920x1080 D4A_SECONDS=1 \
	  D4A_SCRIPT='0:shot=shots/1920x1080-desktop.png' ./build/$(BIN).host

# copy seq4all, wave4all and sample4all from their own repos next to daw4all
sync:
	sh tools/sync-engines.sh
.PHONY: sync

# ---- handheld ------------------------------------------------------------------------
HAVE_GCC_ARM := $(shell command -v $(CC_ARM) 2>/dev/null)
ZIG_CC = $(ZIG) cc -target aarch64-linux-gnu.2.29 -mcpu=cortex_a35
ZIG_CXX = $(ZIG) c++ -target aarch64-linux-gnu.2.29 -mcpu=cortex_a35
ARM_CFLAGS = -I$(ARM_INC) -I$(ARM_INC)/SDL2 -D_REENTRANT
ARM_BUILD = build/aarch64

aarch64: build/$(BIN).aarch64
build/aarch64/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
ifneq ($(HAVE_GCC_ARM),)
	$(CC_ARM) $(CFLAGS) -mcpu=cortex-a35 $(ARM_CFLAGS) -c $< -o $@
else
	$(ZIG_CC) $(CFLAGS) $(ARM_CFLAGS) -c $< -o $@
endif
$(ARM_BUILD)/sa/%.o: third_party/sample4all/%.c $(HDR)
	@mkdir -p $(@D)
ifneq ($(HAVE_GCC_ARM),)
	$(CC_ARM) $(CFLAGS) -mcpu=cortex-a35 $(ARM_CFLAGS) -c $< -o $@
else
	$(ZIG_CC) $(CFLAGS) $(ARM_CFLAGS) -c $< -o $@
endif
build/link.aarch64.o: src/link.cpp $(HDR)
	@mkdir -p build
	$(ZIG_CXX) $(CXXFLAGS) $(LINK_INC_ARM) $(ARM_CFLAGS) -c $< -o $@
ARM_OBJ = $(patsubst third_party/sample4all/%.c,$(ARM_BUILD)/sa/%.o,$(SRC:src/%.c=$(ARM_BUILD)/%.o))
S4A_ARM = $(patsubst %.c,$(ARM_BUILD)/s4a/%.o,$(notdir $(S4A_SRC)))
RS_ARM  = $(patsubst %.c,$(ARM_BUILD)/rs/%.o,$(notdir $(RS_SRC)))
EXTRA_ARM = $(S4A_ARM) $(RS_ARM) $(ARM_BUILD)/wave.o $(ARM_BUILD)/wavetables.o $(ARM_BUILD)/vital.o $(ARM_BUILD)/pffft.o $(ARM_BUILD)/dsp.o $(ARM_BUILD)/lite.o
$(ARM_BUILD)/s4a/%.o: %.c $(S4A_HDR)
	@mkdir -p $(ARM_BUILD)/s4a
	$(ZIG_CC) $(S4A_FLAGS) -c $< -o $@
$(ARM_BUILD)/rs/%.o: %.c
	@mkdir -p $(ARM_BUILD)/rs
	$(ZIG_CC) -O2 -std=gnu11 -w -c $< -o $@
$(ARM_BUILD)/vital.o: $(W4_DIR)/vital_unity.cpp $(VITAL_SRC)
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(ARM_BUILD)/pffft.o: $(W4_DIR)/pffft_unit.c
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CC) $(PFFFT_DEF) -c $< -o $@
$(ARM_BUILD)/wavetables.o: $(W4_DIR)/wavetables.cpp $(W4_DIR)/wavetables.h
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(ARM_BUILD)/wave.o: src/wave.cpp src/wave.h src/wave_bank.h
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(ARM_BUILD)/lite.o: $(LITE_SRC)
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CXX) $(LITE_CXX) -c src/lite/lite.cpp -o $@
$(ARM_BUILD)/dsp.o: src/dsp.cpp
	@mkdir -p $(ARM_BUILD)
	$(ZIG_CXX) $(DSP_CXX) -c $< -o $@
build/$(BIN).aarch64: $(ARM_OBJ) $(EXTRA_ARM) build/link.aarch64.o
	ln -sf libSDL2-2.0.so.0 $(ARM_LIB)/libSDL2.so
	$(ZIG_CXX) -o $@ $(ARM_OBJ) $(EXTRA_ARM) build/link.aarch64.o \
	  -L$(ARM_LIB) -lSDL2 -lm -lpthread -Wl,--as-needed -s

port: build/$(BIN).aarch64
	rm -rf build/port && mkdir -p build/port dist
	cp -r port/. build/port/
	cp build/$(BIN).aarch64 build/port/$(BIN)/
	chmod 755 build/port/$(BIN).sh "build/port/$(BIN) bench.sh" build/port/$(BIN)/$(BIN).aarch64
	cd build/port && rm -f ../../dist/$(NAME)-PortMaster.zip && zip -qrX ../../dist/$(NAME)-PortMaster.zip $(BIN).sh "$(BIN) bench.sh" $(BIN)
	@echo "dist/$(NAME)-PortMaster.zip"

# ---- Nintendo Switch homebrew --------------------------------------------------------
switch:
	bash platform/switch/build_switch.sh

# ---- desktop and Android downloads (cross-built on a Mac: zig, Xcode tools, CMake) --------
windows linux macos:
	bash platform/package.sh $@
android-tools:
	sh platform/android/prepare.sh
android:
	bash platform/android/package.sh
.PHONY: windows linux macos android android-tools

SDCARD ?= /Volumes/STORAGE/games-internal/roms/ports
sd: build/$(BIN).aarch64
	@test -d "$(SDCARD)" || (echo "SD card not found at $(SDCARD)"; exit 1)
	mkdir -p "$(SDCARD)/$(BIN)"
	cp build/$(BIN).aarch64 port/$(BIN)/* "$(SDCARD)/$(BIN)/"
	cp port/$(BIN).sh "$(SDCARD)/"
	@echo "installed on the SD card: $(SDCARD)/$(BIN)"

clean:
	rm -rf build dist