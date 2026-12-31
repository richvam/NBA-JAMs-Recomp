CXX ?= g++
CXXFLAGS ?= -O2 -g
# always, also when CXXFLAGS comes from the environment (flatpak-builder sets it)
override CXXFLAGS += -std=c++20 -Wno-deprecated-declarations
# the same results on every compiler and processor (R5.1): signed overflow wraps (as MSVC does
# in practice) instead of being undefined, and no fused multiply-add (clang fuses by default,
# ARM has the instruction, and fusing changes float rounding)
DETERMINISM = -fwrapv -ffp-contract=off
override CXXFLAGS += $(DETERMINISM)
override CFLAGS += $(DETERMINISM)
# ARM's char is unsigned, x86's signed: build ARM like x86, so the emulation (and later
# a saved state or an online game between the two) behaves the same (R4.2)
ifneq ($(filter aarch64 arm64,$(shell uname -m)),)
override CXXFLAGS += -fsigned-char
override CFLAGS += -fsigned-char
endif
INC = -Isrc/emu -Isrc/mame -Isrc/board
CORE_SRC = src/emu/emu.cpp \
  src/mame/cpu/tms34010/tms34010.cpp src/mame/cpu/tms34010/34010dsm.cpp \
  src/mame/cpu/m6809/m6809.cpp src/mame/cpu/m6809/6x09dasm.cpp \
  src/mame/cpu/adsp2100/adsp2100.cpp src/mame/cpu/adsp2100/2100dasm.cpp \
  src/mame/sound/okiadpcm.cpp src/mame/ymfm/ymfm_opm.cpp src/mame/ymfm/ymfm_misc.cpp src/mame/ymfm/ymfm_adpcm.cpp src/mame/ymfm/ymfm_ssg.cpp \
  src/board/midway_video.cpp src/board/williams_adpcm.cpp src/board/tunit.cpp src/board/dcs.cpp src/board/wunit.cpp src/board/wide_view.cpp
BUILD ?= build/linux

# Program version (R1.2): the release's v* tag, or the commit's date after it (tools/ci/version.sh).
APP_VERSION ?= $(shell sh tools/ci/version.sh)
APP_COMMIT ?= $(shell git rev-parse --short HEAD 2>/dev/null || echo unknown)
APP_DATE ?= $(shell date -u +%Y-%m-%d)
VERSION_DEFS = -DAPP_VERSION='"$(APP_VERSION)"' -DAPP_COMMIT='"$(APP_COMMIT)"' -DAPP_DATE='"$(APP_DATE)"'
CORE_OBJ = $(patsubst %.cpp,$(BUILD)/%.o,$(CORE_SRC))

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INC) -MMD -MP -c $< -o $@

$(BUILD)/libcore.a: $(CORE_OBJ)
	ar rcs $@ $^

$(BUILD)/headless: tools/headless/headless.cpp $(BUILD)/libcore.a
	$(CXX) $(CXXFLAGS) $(INC) $< $(BUILD)/libcore.a -o $@

all: $(BUILD)/headless

-include $(CORE_OBJ:.o=.d)

$(BUILD)/headless_w: tools/headless/headless_w.cpp $(BUILD)/libcore.a
	$(CXX) $(CXXFLAGS) $(INC) $< $(BUILD)/libcore.a -o $@

# ---------------- Lua 5.4 (mods) ----------------
LUA_SRC = $(filter-out src/third_party/lua/lua.c src/third_party/lua/luac.c,$(wildcard src/third_party/lua/*.c))
$(BUILD)/lua/%.o: src/third_party/lua/%.c
	@mkdir -p $(dir $@)
	$(CC) -O2 $(CFLAGS) -std=gnu99 -c $< -o $@
# the math functions Lua uses, the same bits everywhere (R5.4, src/third_party/detmath/detmath.h)
DETMATH_SRC = $(wildcard src/third_party/detmath/*.c)
$(BUILD)/detmath/%.o: src/third_party/detmath/%.c
	@mkdir -p $(dir $@)
	$(CC) -O2 $(CFLAGS) -fno-builtin -std=gnu99 -w -c $< -o $@
$(BUILD)/liblua.a: $(patsubst src/third_party/lua/%.c,$(BUILD)/lua/%.o,$(LUA_SRC)) $(patsubst src/third_party/detmath/%.c,$(BUILD)/detmath/%.o,$(DETMATH_SRC))
	ar rcs $@ $^

UI_SRC = src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp
$(BUILD)/luatest: tools/headless/luatest.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/libcore.a $(BUILD)/liblua.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/mods.cpp src/app/rom_art.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/miniz.o $(BUILD)/libcore.a $(BUILD)/liblua.a -o $@

$(BUILD)/pathtest: tools/headless/pathtest.cpp src/app/paths.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Isrc/app $^ -o $@

$(BUILD)/newstest: tools/headless/newstest.cpp src/app/news.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Isrc/app $^ -lpthread -o $@

# viewtest: the presenter on a synthetic test pattern (W1.6). SDL2L as for linux-app.
$(BUILD)/viewtest: tools/headless/viewtest.cpp src/app/view.cpp src/app/gl_present.cpp src/app/png_read.cpp src/app/overlay.cpp src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp $(BUILD)/miniz.o
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Isrc/app -Isrc/third_party/miniz -I$(SDL2L)/include/SDL2 tools/headless/viewtest.cpp src/app/view.cpp src/app/gl_present.cpp src/app/png_read.cpp src/app/overlay.cpp src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp $(BUILD)/miniz.o \
	  $(SDL_LINK) -o $@

# touchtest: the on-screen touch controls (R7.3), no SDL and no display
$(BUILD)/touchtest: tools/headless/touchtest.cpp src/app/touch_pad.cpp $(UI_SRC) $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/touch_pad.cpp $(UI_SRC) $(BUILD)/miniz.o -o $@
# paneltest: the second-screen panel (docs/DUALSCREEN.md, D2), no SDL and no display
$(BUILD)/paneltest: tools/headless/paneltest.cpp src/app/panel.cpp $(UI_SRC) $(BUILD)/miniz.o
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Isrc/app -Isrc/third_party/miniz $< src/app/panel.cpp $(UI_SRC) $(BUILD)/miniz.o -lpthread -o $@
# uitest: the menu toolkit (U1), no SDL and no display
$(BUILD)/uitest: tools/headless/uitest.cpp $(UI_SRC) $(BUILD)/miniz.o
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -Isrc/app -Isrc/third_party/miniz $^ -o $@

# arttest: the ROM art reader (U2.2) on a made-up ROM; with --roms, on the user's own
ART_SRC = src/app/rom_art.cpp src/app/games.cpp src/app/romload.cpp src/app/ui/art_view.cpp src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp
$(BUILD)/arttest: tools/headless/arttest.cpp $(ART_SRC) $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< $(ART_SRC) $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@

$(BUILD)/nattest: tools/headless/nattest.cpp src/app/netplay.cpp src/app/nat.cpp
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/netplay.cpp src/app/nat.cpp -lpthread -o $@

$(BUILD)/nettest: tools/headless/nettest.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/rollback.cpp src/app/nat.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/replay.cpp $(BUILD)/libcore.a $(BUILD)/liblua.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/rollback.cpp src/app/nat.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/replay.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a $(BUILD)/liblua.a -lpthread -o $@

# replaytest: replays (N5.4); the file without ROMs, playing one with them
$(BUILD)/replaytest: tools/headless/replaytest.cpp src/app/replay.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/games.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/libcore.a $(BUILD)/liblua.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/replay.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/games.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/miniz.o $(BUILD)/libcore.a $(BUILD)/liblua.a -lpthread -o $@

$(BUILD)/sndlog: tools/headless/sndlog.cpp src/app/games.cpp src/app/romload.cpp src/app/menu_sound.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp src/app/menu_sound.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -lpthread -o $@

$(BUILD)/modtest: tools/headless/modtest.cpp src/app/mods.cpp src/app/rom_art.cpp src/app/games.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/libcore.a $(BUILD)/liblua.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(INC) $(APP_INC) $< src/app/mods.cpp src/app/rom_art.cpp src/app/games.cpp src/app/romload.cpp $(UI_SRC) $(BUILD)/miniz.o $(BUILD)/libcore.a $(BUILD)/liblua.a -lpthread -o $@

# ---------------- application (Windows, llvm-mingw cross) ----------------
SDL2W ?= /home/claude/deps/SDL2-2.30.9/x86_64-w64-mingw32
APP_SRC = src/app/main.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/rollback.cpp src/app/nat.cpp src/app/gl_present.cpp src/app/controls.cpp src/app/mods.cpp src/app/rom_art.cpp src/third_party/miniz/miniz.c
WIN_OUT ?= dist/NBAJamRecomp
win:
	@mkdir -p $(WIN_OUT) build/win
	x86_64-w64-mingw32-gcc -O2 -c src/third_party/miniz/miniz.c -o build/win/miniz.o
	$(MAKE) BUILD=build/win CC=x86_64-w64-mingw32-gcc build/win/liblua.a
	x86_64-w64-mingw32-windres dist/windows/nbajamrecomp.rc -O coff -o build/win/icon.o
	x86_64-w64-mingw32-g++ -std=c++20 -O2 $(DETERMINISM) -Isrc/emu -Isrc/mame -Isrc/board -Isrc/app -Isrc/third_party/miniz -Isrc/third_party/lua -I$(SDL2W)/include/SDL2 \
	  src/app/main.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/rollback.cpp src/app/nat.cpp src/app/gl_present.cpp src/app/controls.cpp src/app/mods.cpp src/app/menu_sound.cpp src/app/pad_script.cpp src/app/version.cpp src/app/paths.cpp src/app/news.cpp src/app/view.cpp src/app/png_read.cpp src/app/overlay.cpp src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp src/app/ui/art_view.cpp src/app/rom_art.cpp src/app/touch_pad.cpp src/app/panel.cpp src/app/replay.cpp src/app/file_dialog.cpp $(VERSION_DEFS) build/win/miniz.o build/win/icon.o build/win/libcore.a build/win/liblua.a \
	  -L$(SDL2W)/lib -lmingw32 -lSDL2main -lSDL2 -mwindows -static -lwinmm -lsetupapi -loleaut32 -lole32 -limm32 -lversion -lgdi32 -luser32 -lshell32 -lcomdlg32 -luuid -ladvapi32 -lcfgmgr32 -lws2_32 -liphlpapi -lwinhttp -lwinpthread \
	  -o $(WIN_OUT)/NBAJamRecomp.exe

# ---------------- application (Linux, for testing) ----------------
SDL2L ?= /home/claude/deps/sdl2linux
# how the programs that open a window link SDL2 (static) and the system libraries
ifeq ($(shell uname -s),Darwin)
# macOS (R6.1): sdl2-config lists the frameworks SDL needs; the C++ runtime is the system's
SDL_LINK = $(shell $(SDL2L)/bin/sdl2-config --static-libs)
else
SDL_LINK = -L$(SDL2L)/lib -Wl,-Bstatic -lSDL2 -Wl,-Bdynamic -static-libstdc++ -static-libgcc -lm -ldl -lpthread
endif
APP_INC = -Isrc/emu -Isrc/mame -Isrc/board -Isrc/app -Isrc/third_party/miniz -Isrc/third_party/lua
$(BUILD)/miniz.o: src/third_party/miniz/miniz.c
	@mkdir -p $(dir $@)
	$(CC) -O2 $(CFLAGS) -c $< -o $@
linux-app: $(BUILD)/libcore.a $(BUILD)/miniz.o $(BUILD)/liblua.a
	$(CXX) $(CXXFLAGS) $(APP_INC) -I$(SDL2L)/include/SDL2 src/app/main.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/rollback.cpp src/app/nat.cpp src/app/gl_present.cpp src/app/controls.cpp src/app/mods.cpp src/app/menu_sound.cpp src/app/pad_script.cpp src/app/version.cpp src/app/paths.cpp src/app/news.cpp src/app/view.cpp src/app/png_read.cpp src/app/overlay.cpp src/app/ui/ui.cpp src/app/ui/gallery.cpp src/app/ui/lettering.cpp src/app/ui/themes.cpp src/app/ui/screens.cpp src/app/ui/keyboard.cpp src/app/ui/art_view.cpp src/app/rom_art.cpp src/app/touch_pad.cpp src/app/panel.cpp src/app/replay.cpp src/app/file_dialog.cpp $(VERSION_DEFS) \
	  $(BUILD)/miniz.o $(BUILD)/libcore.a $(BUILD)/liblua.a $(SDL_LINK) -o $(BUILD)/NBAJamRecomp
$(BUILD)/cattest: tools/headless/cattest.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
$(BUILD)/statetest: tools/headless/statetest.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
$(BUILD)/luadet: tools/headless/luadet.cpp $(BUILD)/liblua.a
	$(CXX) $(CXXFLAGS) -Isrc/third_party/lua $< $(BUILD)/liblua.a -o $@
$(BUILD)/goldentest: tools/headless/goldentest.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
# netstudy (N9): lockstep against rollback over simulated networks; ROM-free unless built as netstudy_rom
$(BUILD)/netstudy: tools/headless/netstudy.cpp src/app/rollback.cpp src/app/rollback.h
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/rollback.cpp -o $@
$(BUILD)/netstudy_rom: tools/headless/netstudy.cpp src/app/rollback.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/nat.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) -DNETSTUDY_ROM $(INC) $(APP_INC) $< src/app/rollback.cpp src/app/games.cpp src/app/romload.cpp src/app/netplay.cpp src/app/nat.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -lpthread -o $@
$(BUILD)/statebench: tools/headless/statebench.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
.PHONY: win linux-app

# widetest: the widescreen engine hooks change nothing (W3.1); needs the ROMs
$(BUILD)/widetest: tools/headless/widetest.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
# dribbletest: the dribble move button in the real games (W7.5); needs the ROMs
$(BUILD)/dribbletest: tools/headless/dribbletest.cpp src/app/games.cpp src/app/romload.cpp $(BUILD)/libcore.a $(BUILD)/miniz.o
	$(CXX) $(CXXFLAGS) $(APP_INC) $< src/app/games.cpp src/app/romload.cpp $(BUILD)/miniz.o $(BUILD)/libcore.a -o $@
.PHONY: win linux-app

print-version:
	@echo $(APP_VERSION)
.PHONY: print-version
