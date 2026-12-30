# Desktop and Android builds: the program itself, for one system at a time.
#   make -f platform/apps.mk app T=windows|linux|macos|android ABI=arm64-v8a|x86_64
# The packages around it: platform/package.sh and platform/android/package.sh, or `make windows`,
# `make linux`, `make macos`, `make android`.
# The source lists and engine flags come from the main Makefile.
include Makefile

SDL_VER  = 2.32.10
LINK_DIR = -DD4A_LINK=1 -Ithird_party/link/include -Ithird_party/asio/include
APP_DEF  = -DD4A_DESKTOP

ifeq ($(T),windows)
AB       = build/app/windows
WIN_SDL ?= cross/windows/SDL2-$(SDL_VER)/x86_64-w64-mingw32
ACC      = $(ZIG) cc -target x86_64-windows-gnu
ACXX     = $(ZIG) c++ -target x86_64-windows-gnu
APP_INC  = -I$(WIN_SDL)/include -D_USE_MATH_DEFINES
APP_LINK = $(LINK_DIR) -DLINK_PLATFORM_WINDOWS=1 -D_WIN32_WINNT=0x0A00 -DNOMINMAX -DWIN32_LEAN_AND_MEAN
APP_OUT  = $(AB)/$(BIN).exe
APP_RES  = $(AB)/app.res
# 16 MB of stack: Windows gives 1 MB, Linux and macOS 8
APP_LIBS = $(APP_RES) -L$(WIN_SDL)/lib -lmingw32 -lSDL2main -Wl,-Bstatic -lSDL2 -Wl,-Bdynamic -Wl,--subsystem,windows \
           -Wl,--stack,16777216 -lm -ldinput8 -ldxguid -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 \
           -lsetupapi -lversion -luuid -lws2_32 -liphlpapi -s
endif

ifeq ($(T),linux)
AB       = build/app/linux
# glibc 2.27 is old enough for every system that has the SDL2 2.0.18 the app needs
ACC      = $(ZIG) cc -target x86_64-linux-gnu.2.27
ACXX     = $(ZIG) c++ -target x86_64-linux-gnu.2.27
APP_INC  = -I$(ARM_INC) -I$(ARM_INC)/SDL2 -D_REENTRANT
APP_LINK = $(LINK_DIR) -DLINK_PLATFORM_LINUX=1
APP_OUT  = $(AB)/$(BIN).x86_64
APP_RES  = $(AB)/sdl/libSDL2.so
APP_LIBS = -L$(AB)/sdl -lSDL2 -lm -lpthread -s
endif

ifeq ($(T),macos)
AB       = build/app/macos
MAC_SDL ?= build/sdl-macos
ACC      = clang -arch arm64 -arch x86_64 -mmacosx-version-min=11.0
ACXX     = clang++ -arch arm64 -arch x86_64 -mmacosx-version-min=11.0
APP_INC  = -I$(MAC_SDL)/include-config-release/SDL2 -I$(MAC_SDL)/include -I$(MAC_SDL)/include/SDL2
APP_LINK = $(LINK_DIR) -DLINK_PLATFORM_MACOSX=1
APP_OUT  = $(AB)/$(BIN)
APP_LIBS = $(MAC_SDL)/libSDL2-2.0.0.dylib -Wl,-rpath,@executable_path/../Frameworks -lm
endif

ifeq ($(T),android)
ABI     ?= arm64-v8a
AB       = build/app/android-$(ABI)
ANDROID_TOOLS ?= build/android
NDK_BIN  = $(ANDROID_TOOLS)/android-ndk-r27d/toolchains/llvm/prebuilt/darwin-x86_64/bin
NDK_CPU  = $(if $(filter arm64-v8a,$(ABI)),aarch64,x86_64)
ACC      = "$(NDK_BIN)/$(NDK_CPU)-linux-android26-clang" -fPIC
ACXX     = "$(NDK_BIN)/$(NDK_CPU)-linux-android26-clang++" -fPIC
AND_SDL ?= build/sdl-android-$(ABI)
APP_INC  = -I$(AND_SDL)/include-config-release/SDL2 -I$(AND_SDL)/include -I$(AND_SDL)/include/SDL2
APP_LINK =
APP_DEF  =
APP_OUT  = $(AB)/libmain.so
APP_LIBS = -shared -static-libstdc++ -Wl,--no-undefined -Wl,-z,max-page-size=16384 -L$(AND_SDL) -lSDL2 -llog -landroid -lm
endif

APP_SRC = $(SRC) src/console.c
APP_OBJ = $(patsubst third_party/sample4all/%.c,$(AB)/sa/%.o,$(APP_SRC:src/%.c=$(AB)/%.o)) \
          $(patsubst %.c,$(AB)/s4a/%.o,$(notdir $(S4A_SRC))) $(patsubst %.c,$(AB)/rs/%.o,$(notdir $(RS_SRC))) \
          $(addprefix $(AB)/,link.o wave.o wavetables.o vital.o pffft.o dsp.o lite.o)

.PHONY: app
app: $(APP_OUT)

$(AB)/%.o: src/%.c $(HDR)
	@mkdir -p $(@D)
	$(ACC) $(CFLAGS) $(APP_DEF) $(APP_INC) -c $< -o $@
$(AB)/sa/%.o: third_party/sample4all/%.c $(HDR)
	@mkdir -p $(@D)
	$(ACC) $(CFLAGS) $(APP_DEF) $(APP_INC) -c $< -o $@
$(AB)/s4a/%.o: %.c $(S4A_HDR)
	@mkdir -p $(@D)
	$(ACC) $(S4A_FLAGS) -c $< -o $@
$(AB)/rs/%.o: %.c
	@mkdir -p $(@D)
	$(ACC) -O2 -std=gnu11 -w -c $< -o $@
$(AB)/link.o: src/link.cpp src/link.h
	@mkdir -p $(@D)
	$(ACXX) $(CXXFLAGS) $(APP_LINK) -c $< -o $@
$(AB)/vital.o: $(W4_DIR)/vital_unity.cpp $(VITAL_SRC)
	@mkdir -p $(@D)
	$(ACXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(AB)/wavetables.o: $(W4_DIR)/wavetables.cpp $(W4_DIR)/wavetables.h
	@mkdir -p $(@D)
	$(ACXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(AB)/wave.o: src/wave.cpp src/wave.h
	@mkdir -p $(@D)
	$(ACXX) $(W4_CXX) $(VITAL_DEF) $(VITAL_INC) -c $< -o $@
$(AB)/pffft.o: $(W4_DIR)/pffft_unit.c
	@mkdir -p $(@D)
	$(ACC) $(PFFFT_DEF) -c $< -o $@
$(AB)/dsp.o: src/dsp.cpp
	@mkdir -p $(@D)
	$(ACXX) $(DSP_CXX) -c $< -o $@
$(AB)/lite.o: $(LITE_SRC)
	@mkdir -p $(@D)
	$(ACXX) $(LITE_CXX) -c src/lite/lite.cpp -o $@

$(APP_OUT): $(APP_OBJ) $(APP_RES)
	$(ACXX) -o $@ $(APP_OBJ) $(APP_LIBS)

# Linux links against an empty stand-in with SDL2's name; the system's own SDL2 is used at run time
$(AB)/sdl/libSDL2.so: $(APP_OBJ)
	@mkdir -p $(@D)
	nm -u $(APP_OBJ) | sed -n 's/^ *U *_*\(SDL_[A-Za-z0-9_]*\)$$/\1/p' | sort -u | sed 's/.*/void &(void) {}/' > $(@D)/stub.c
	$(ACC) -shared -Wl,-soname,libSDL2-2.0.so.0 -o $@ $(@D)/stub.c

$(AB)/app.res: platform/windows/daw4all.rc platform/windows/daw4all.manifest platform/icons/daw4all.ico Makefile
	@mkdir -p $(@D)
	cp platform/windows/daw4all.manifest platform/icons/daw4all.ico $(@D)/
	sed -e 's/@VERSION@/$(VERSION)/g' -e 's/@NUMBERS@/$(subst .,$(comma),$(VERSION)),0/g' platform/windows/daw4all.rc > $(@D)/app.rc
	cd $(@D) && $(ZIG) rc /fo app.res -- app.rc
comma := ,
