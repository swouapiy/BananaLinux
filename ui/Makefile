# banana-ui. Cross builds set CXX (and PKG_CONFIG for the target's sysroot); Buildroot does both.
#   make                 the frontend (needs libdrm, freetype; ALSA=1 by default for the menu sounds)
#   make host            a headless build for this machine (no ALSA), for tests and screenshots
CXX ?= g++
PKG_CONFIG ?= pkg-config
ALSA ?= 1
CXXFLAGS ?= -O2
override CXXFLAGS += -std=c++17 -Wall -Wno-unused-function
override LDLIBS += -lpthread

SRC = src/main.cpp src/recorder.cpp src/lang.cpp src/soft.cpp src/kms.cpp src/colors.cpp src/input.cpp src/library.cpp src/sound.cpp src/splash.cpp src/arrival.cpp src/settings.cpp src/glass.cpp src/parental.cpp src/settings_parental.cpp src/collections.cpp src/settings_collections.cpp src/speaker_eq.cpp src/settings_pal.cpp src/settings_defaults.cpp src/wifi.cpp src/bluetooth.cpp src/zip.cpp src/zipdir.cpp src/carts.cpp src/cart3d.cpp src/theme.cpp src/pokemon.cpp src/pokemap.cpp src/gamecomp.cpp src/vkbd.cpp src/json.cpp src/expr.cpp src/layout.cpp src/fileops.cpp src/settings_files.cpp src/settings_text.cpp src/textfile.cpp src/complink.cpp src/bcomp.c rnds/RndsRaster.cpp rnds/RndsUI.cpp src/settings_gamepanel.cpp src/gamesync.cpp
SRC += src/settings_motion.cpp
# (the game switcher's page: switcher.h has its list)
SRC += src/settings_switcher.cpp
# (the DS Pokémon companion: the overlay BananaDS shows, its pages, the ROM reader, the guide data)
SRC += src/bovl.c src/nds/overlay.cpp src/nds/pages.cpp src/nds/model.cpp src/nds/nitro.cpp src/nds/rom.cpp src/nds/townmap.cpp src/nds/guide.cpp src/nds/ram.cpp src/nds/logic.cpp src/nds/session.cpp src/nds/romfile.cpp src/gba/gen3live.cpp src/gba/host.cpp src/gba/panel.cpp src/gba/gen3rom.cpp src/gba/hacks.cpp src/gba/gen3map.cpp src/gba/expansion.cpp
# (Bshare's pages: its helper, banana-bshare, does the network)
SRC += src/settings_bshare.cpp
# (Home server's pairing pages, and the QR code library they draw RomM's approval page with)
SRC += src/settings_homesrv.cpp src/qr/qrcodegen.cpp src/get_list.cpp
# (Files' servers: their pages, and the bits of banana-fetch they share with it; no network in banana-ui itself)
SRC += src/settings_servers.cpp src/nas.cpp src/sysfolders.cpp src/fetch/names.cpp src/fetch/jobfile.cpp src/fetch/servers.cpp
# (the Achievements page: a game's list from RetroAchievements, the game identified with rcheevos' rhash)
SRC += src/achievements.cpp src/settings_achievements.cpp
PKGS = freetype2 libdrm zlib
UI_COMMON_FLAGS = -Isrc -I$(RC)/include $(shell $(PKG_CONFIG) --cflags $(PKGS) 2>/dev/null)
UI_LIBS = $(shell $(PKG_CONFIG) --libs $(PKGS))
ifeq ($(ALSA),1)
UI_LIBS += $(shell $(PKG_CONFIG) --libs alsa)
endif
# the menu music's decoder (libvorbisfile, in the image already); a machine without it builds the menu silent of music
VORBIS ?= $(shell $(PKG_CONFIG) --exists vorbisfile 2>/dev/null && echo 1)
VORBIS_FLAGS = $(if $(filter 1,$(VORBIS)),-DBANANA_VORBIS $(shell $(PKG_CONFIG) --cflags vorbisfile))
VORBIS_LIBS = $(if $(filter 1,$(VORBIS)),$(shell $(PKG_CONFIG) --libs vorbisfile))
ifeq ($(ALSA),1)
UI_LIBS += $(VORBIS_LIBS)
endif

# per-compiler object directory so host and cross builds (and ALSA=0/ALSA=1 sound.cpp) never collide,
# enabling parallel -j builds, incremental rebuilds with -MMD -MP header tracking, and ccache hits
OBJ_DIR = obj/$(notdir $(CXX))
COMMON_SRC = $(filter-out src/sound.cpp,$(SRC))
UI_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(filter %.cpp,$(COMMON_SRC))) \
	$(patsubst %.c,$(OBJ_DIR)/%.o,$(filter %.c,$(COMMON_SRC))) \
	$(OBJ_DIR)/src/sound-a$(ALSA).o

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(UI_COMMON_FLAGS) -MMD -MP -c -o $@ $<

# bcomp.c and bovl.c are compiled as C++ (as the monolithic banana-ui command and complink-test always did)
$(OBJ_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(UI_COMMON_FLAGS) -MMD -MP -x c++ -c -o $@ $<

$(OBJ_DIR)/src/sound-a0.o: src/sound.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(UI_COMMON_FLAGS) -MMD -MP -c -o $@ $<

$(OBJ_DIR)/src/sound-a1.o: src/sound.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(UI_COMMON_FLAGS) -DBANANA_ALSA $(shell $(PKG_CONFIG) --cflags alsa) $(VORBIS_FLAGS) -MMD -MP -c -o $@ $<

# rcheevos' rhash (third_party/rcheevos: only its hashing): C, so built with CC, its objects linked in (no archive: the
# host's ar may not index a cross build's objects); a folder per compiler, so a host build's objects never go into a
# device build. Upstream code: its warnings off
RC = third_party/rcheevos
RC_SRC = $(wildcard $(RC)/src/rhash/*.c) $(RC)/src/rc_compat.c
RC_DIR = rc-obj/$(notdir $(CC))
RC_OBJ = $(patsubst $(RC)/src/%.c,$(RC_DIR)/%.o,$(RC_SRC))
$(RC_DIR)/%.o: $(RC)/src/%.c $(wildcard $(RC)/include/*.h $(RC)/src/*.h $(RC)/src/rhash/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -O2 -I$(RC)/include -w -c -o $@ $<

banana-ui: $(UI_OBJ) $(RC_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(UI_OBJ) $(RC_OBJ) $(UI_LIBS) $(LDLIBS)

# box art, title screens, genres and years from libretro's free collections, TwilightBoxart and IGDB (Settings and the
# first-time setup)
banana-scrape: $(OBJ_DIR)/src/scrape.o $(OBJ_DIR)/src/json.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJ_DIR)/src/scrape.o $(OBJ_DIR)/src/json.o -lpthread -ldl

# home server sync (Settings > Network > Home server): Romhost and RomM, games, box art and saves
SYNC_SRC = src/sync.cpp src/sync_core.cpp src/sync_romm.cpp src/save_adapt.cpp src/save_paths.cpp src/save_vault.cpp src/get_list.cpp src/json.cpp
SYNC_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(SYNC_SRC))
banana-sync: $(SYNC_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(SYNC_OBJ) -ldl

# Bshare (the shelf's tile): files to and from phones and computers with LocalSend, run by banana-ui while Receive
# is on or its page is open (settings_bshare.cpp)
$(OBJ_DIR)/src/bshare.o: src/bshare.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(shell $(PKG_CONFIG) --cflags libcurl libcrypto) -MMD -MP -c -o $@ $<

banana-bshare: $(OBJ_DIR)/src/bshare.o $(OBJ_DIR)/src/json.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(OBJ_DIR)/src/bshare.o $(OBJ_DIR)/src/json.o \
		$(shell $(PKG_CONFIG) --libs libcurl libcrypto) -lpthread

# offline RetroAchievements (Settings > RetroAchievements > Offline achievements): the server on 127.0.0.1 RetroArch
# and BananaFront ask instead of the site while a game runs, its queue sent when the site answers (ra_offline.h)
RAPROXY_OBJ = $(OBJ_DIR)/src/raproxy.o $(OBJ_DIR)/src/ra_offline.o $(OBJ_DIR)/src/json.o
$(OBJ_DIR)/src/ra_offline.o: src/ra_offline.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(shell $(PKG_CONFIG) --cflags libcrypto) -MMD -MP -c -o $@ $<
banana-raproxy: $(RAPROXY_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(RAPROXY_OBJ) $(shell $(PKG_CONFIG) --libs libcrypto) -lpthread -ldl
tests/raproxy-test: tests/raproxy-test.cpp $(OBJ_DIR)/src/ra_offline.o $(OBJ_DIR)/src/json.o src/ra_offline.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/raproxy-test.cpp $(OBJ_DIR)/src/ra_offline.o $(OBJ_DIR)/src/json.o $(shell $(PKG_CONFIG) --libs libcrypto)

# Files' servers: SMB, SFTP and FTP, the downloads and the unpacking, run by banana-ui while there is work
# (settings_servers.cpp). SMB=0 builds it without libsmb2, for a computer that has none.
SMB ?= 1
FETCH_SRC = $(wildcard src/fetch/*.cpp) src/zipdir.cpp
FETCH_PKGS = libcurl libssh2 libssl libcrypto zlib
ifeq ($(SMB),1)
FETCH_PKGS += libsmb2
else
FETCH_SRC := $(filter-out src/fetch/remote_smb.cpp,$(FETCH_SRC))
FETCH_FLAGS = -DFETCH_NO_SMB
endif
FETCH_OBJ_DIR = $(OBJ_DIR)/fetch-smb$(SMB)
FETCH_OBJ = $(patsubst %.cpp,$(FETCH_OBJ_DIR)/%.o,$(FETCH_SRC))
$(FETCH_OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(FETCH_FLAGS) $(shell $(PKG_CONFIG) --cflags $(FETCH_PKGS)) -MMD -MP -c -o $@ $<

banana-fetch: $(FETCH_OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $(FETCH_OBJ) \
		$(shell $(PKG_CONFIG) --libs $(FETCH_PKGS)) -lpthread

# the game panel's DRM lease for RetroArch (preloaded by run-retroarch)
CC ?= gcc
banana-leaseshim.so: src/leaseshim.c
	$(CC) $(CFLAGS) $(LDFLAGS) -O2 -Wall -shared -fPIC -o $@ $< -ldl

# the speaker EQ (Settings > Look & sound > Speaker EQ): an ALSA filter plugin, in alsa-lib's plugin folder where
# bananad's `type banana_eq` finds it. -DPIC: alsa-lib's plugin macros only skip their static-build symbol with it
libasound_module_pcm_banana_eq.so: src/eq/pcm_banana_eq.c src/eq/eq.h
	$(CC) $(CFLAGS) $(LDFLAGS) -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -shared -fPIC -DPIC \
		$(shell $(PKG_CONFIG) --cflags alsa) -o $@ $< $(shell $(PKG_CONFIG) --libs alsa) -lm

host:
	$(MAKE) ALSA=0 banana-ui

# the Pokémon companion's decoder on data made from the documented layouts (tests/run.sh runs it)
tests/pokemon-test: tests/pokemon-test.cpp $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) src/pokemon.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/pokemon-test.cpp $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) -lz -lpthread

# the game companion's engine (tests/run.sh runs it)
tests/gamecomp-test: tests/gamecomp-test.cpp $(addprefix $(OBJ_DIR)/,src/gamecomp.o src/json.o src/expr.o src/zip.o src/zipdir.o src/lang.o) src/gamecomp.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gamecomp-test.cpp $(addprefix $(OBJ_DIR)/,src/gamecomp.o src/json.o src/expr.o src/zip.o src/zipdir.o src/lang.o) -lz -lpthread

# the translations' number placeholders (tests/run.sh runs it)
tests/lang-raw-test: tests/lang-raw-test.cpp $(OBJ_DIR)/src/lang.o src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/lang-raw-test.cpp $(OBJ_DIR)/src/lang.o -lpthread

tests/startwhy-test: tests/startwhy-test.cpp src/start_why.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/startwhy-test.cpp

# the save sync's blank saves, vault and journal (tests/run.sh runs it)
tests/paths-test: tests/paths-test.cpp $(addprefix $(OBJ_DIR)/,src/save_paths.o src/sync_core.o src/json.o) src/save_paths.h src/sync_core.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/paths-test.cpp $(addprefix $(OBJ_DIR)/,src/save_paths.o src/sync_core.o src/json.o) -ldl

tests/vault-test: tests/vault-test.cpp $(addprefix $(OBJ_DIR)/,src/save_adapt.o src/save_vault.o src/sync_core.o src/json.o) src/save_adapt.h src/save_vault.h src/sync_core.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/vault-test.cpp $(addprefix $(OBJ_DIR)/,src/save_adapt.o src/save_vault.o src/sync_core.o src/json.o) -ldl

# the menu's side of the sync around a game (tests/run.sh runs it)
tests/gamesync-test: tests/gamesync-test.cpp $(addprefix $(OBJ_DIR)/,src/gamesync.o src/json.o) src/gamesync.h src/sync_util.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gamesync-test.cpp $(addprefix $(OBJ_DIR)/,src/gamesync.o src/json.o)
# the Achievements page's data: the systems' consoles, the replies, the card's cache, the ROM's hash, the loader's
# states (tests/run.sh runs it)
ACH_OBJS = $(addprefix $(OBJ_DIR)/,src/achievements.o src/json.o src/zipdir.o)
tests/ach-test: tests/ach-test.cpp $(ACH_OBJS) src/achievements.h src/settings_curl.h $(RC_OBJ)
	$(CXX) $(CXXFLAGS) -Isrc -I$(RC)/include -o $@ tests/ach-test.cpp $(ACH_OBJS) $(RC_OBJ) -lz -lpthread -ldl

# which box art each screen shows: a game's, a system's or all games' choice (tests/run.sh runs it)
tests/boxart-pick-test: tests/boxart-pick-test.cpp src/boxart_pick.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/boxart-pick-test.cpp

# a PBP's own name from its PARAM.SFO, as the scrape matches it (tests/run.sh runs it)
tests/pbp-test: tests/pbp-test.cpp src/pbp.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/pbp-test.cpp
tests/psp-icon-test: tests/psp-icon-test.cpp src/psp_icon.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/psp-icon-test.cpp -lz

# the left stick's deadzone and hysteresis (tests/run.sh runs it)
tests/input-test: tests/input-test.cpp $(OBJ_DIR)/src/input.o src/input.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/input-test.cpp $(OBJ_DIR)/src/input.o

# the screen colours' file, each screen's own (#74), and the software correction (tests/run.sh runs it)
tests/colors-test: tests/colors-test.cpp $(OBJ_DIR)/src/colors.o src/colors.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/colors-test.cpp $(OBJ_DIR)/src/colors.o

# the line a Game Boy Advance game starts with beside GBA DS (tests/run.sh runs it)
tests/gbarun-test: tests/gbarun-test.cpp src/gbarun.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gbarun-test.cpp

# the speaker EQ's arithmetic: the profile parser, the filters against reference curves, headroom, stability (tests/run.sh runs it)
tests/eq-test: tests/eq-test.c src/eq/eq.h
	$(CC) $(CFLAGS) -O2 -Wall -Wextra -Wno-unused-function -Isrc -o $@ tests/eq-test.c -lm

# the reader's text: encodings, line ends, a file that isn't text, the wrap (tests/run.sh runs it)
tests/textfile-test: tests/textfile-test.cpp $(OBJ_DIR)/src/textfile.o src/textfile.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/textfile-test.cpp $(OBJ_DIR)/src/textfile.o

# the JSON reader's strings: \u escapes, surrogate pairs, a bad or cut-off escape refused (tests/run.sh runs it)
tests/json-test: tests/json-test.cpp $(OBJ_DIR)/src/json.o src/json.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/json-test.cpp $(OBJ_DIR)/src/json.o

# the menu's WAV reader on theme sounds (tests/run.sh runs it)
tests/wav-test: tests/wav-test.cpp src/sound.cpp src/sound.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/wav-test.cpp -lpthread

# theme sound reload through ALSA's file/null plugins (requires ALSA development files)
tests/sound-reload-test: tests/sound-reload-test.cpp $(OBJ_DIR)/src/sound-a1.o src/sound.h
	$(CXX) $(CXXFLAGS) -DBANANA_ALSA -Isrc -o $@ tests/sound-reload-test.cpp $(OBJ_DIR)/src/sound-a1.o $(shell $(PKG_CONFIG) --cflags --libs alsa) $(VORBIS_FLAGS) $(VORBIS_LIBS) $(if $(filter 1,$(VORBIS)),$(shell $(PKG_CONFIG) --libs vorbisenc vorbis ogg)) -lpthread

# the menu's language lookup on the shipped translations (tests/run.sh runs it)
tests/lang-test: tests/lang-test.cpp $(OBJ_DIR)/src/lang.o src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/lang-test.cpp $(OBJ_DIR)/src/lang.o -lpthread

# settings.conf made whole at the start: a card from before keeps its choices (tests/run.sh runs it)
tests/settings-test: tests/settings-test.cpp $(OBJ_DIR)/src/settings_defaults.o src/settings_defaults.h src/settings_storage.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/settings-test.cpp $(OBJ_DIR)/src/settings_defaults.o

# which entries are apps for Settings > System > Apps in play time (tests/run.sh runs it)
tests/playtime-test: tests/playtime-test.cpp src/playtime.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/playtime-test.cpp

# the game switcher's list (tests/run.sh runs it)
tests/switcher-test: tests/switcher-test.cpp src/switcher.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/switcher-test.cpp

# a game's play time without the time away: the lid shut, asleep, dark on the charger (tests/run.sh runs it)
tests/away-test: tests/away-test.cpp src/away.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/away-test.cpp

# a failed atomic commit's one retry (blocking, after a delay, with ALLOW_MODESET), its flags and its log lines
# (tests/run.sh runs it)
tests/kms-retry-test: tests/kms-retry-test.cpp src/kms_retry.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/kms-retry-test.cpp

# (the three below link library.cpp, which reads the parental controls and the collections and writes the date:
# parental.cpp, collections.cpp and lang.cpp come with it)
LIB_TEST_OBJS = $(addprefix $(OBJ_DIR)/,src/library.o src/parental.o src/lang.o src/collections.o)
# second SD card racing the first library scan (tests/run.sh runs it)
tests/sd2-race-test: tests/sd2-race-test.cpp $(LIB_TEST_OBJS) src/library.h src/psp_icon.h src/parental.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/sd2-race-test.cpp $(LIB_TEST_OBJS) -lz -lpthread

# PICO-8 cart artwork and cover precedence
tests/pico8-art-test: tests/pico8-art-test.cpp $(LIB_TEST_OBJS) src/library.h src/psp_icon.h src/parental.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/pico8-art-test.cpp $(LIB_TEST_OBJS) -lz -lpthread
# PortMaster's installed gameinfo artwork and its precedence against gamelist.xml
tests/portmaster-art-test: tests/portmaster-art-test.cpp $(LIB_TEST_OBJS) src/library.h src/psp_icon.h src/parental.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/portmaster-art-test.cpp $(LIB_TEST_OBJS) -lz -lpthread

# the arcade systems in one tile on the home row (systems.conf's group =); library.cpp with what it reads (parental.cpp,
# lang.cpp)
tests/arcade-tile-test: tests/arcade-tile-test.cpp $(LIB_TEST_OBJS) src/library.h src/psp_icon.h src/parental.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/arcade-tile-test.cpp $(LIB_TEST_OBJS) -lz -lpthread
# the collections (collections.h): their files, the filters, and the home row with them
tests/collections-test: tests/collections-test.cpp $(LIB_TEST_OBJS) src/library.h src/collections.h src/psp_icon.h src/parental.h src/lang.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/collections-test.cpp $(LIB_TEST_OBJS) -lz -lpthread

install:
	install -D -m 755 banana-ui $(DESTDIR)/usr/bin/banana-ui
	install -D -m 755 banana-leaseshim.so $(DESTDIR)/usr/lib/banana/banana-leaseshim.so
	install -D -m 755 libasound_module_pcm_banana_eq.so $(DESTDIR)/usr/lib/alsa-lib/libasound_module_pcm_banana_eq.so
	# (the speaker EQ's profiles measured for a handheld: <board>.txt, /etc/banana/board's name)
	mkdir -p $(DESTDIR)/usr/share/banana/speaker-eq
	cp -r assets/speaker-eq/. $(DESTDIR)/usr/share/banana/speaker-eq/
	install -D -m 755 banana-scrape $(DESTDIR)/usr/bin/banana-scrape
	install -D -m 755 banana-sync $(DESTDIR)/usr/bin/banana-sync
	install -D -m 755 banana-bshare $(DESTDIR)/usr/bin/banana-bshare
	install -D -m 755 banana-raproxy $(DESTDIR)/usr/bin/banana-raproxy
	install -D -m 755 banana-fetch $(DESTDIR)/usr/bin/banana-fetch
	# (Bshare's tile on the shelf: its one entry, systems.conf's [bshare])
	mkdir -p $(DESTDIR)/usr/share/banana/apps/bshare
	touch $(DESTDIR)/usr/share/banana/apps/bshare/Bshare.app
	# (the folders' contents: "cp -r dir dst" into a dst that is there from a build before nests a copy in it, and
	# the files in use were never replaced)
	mkdir -p $(DESTDIR)/usr/share/banana/rnds $(DESTDIR)/usr/share/banana/splash $(DESTDIR)/usr/share/banana/banana
	cp -r assets/rnds/. $(DESTDIR)/usr/share/banana/rnds/
	cp -r assets/splash/. $(DESTDIR)/usr/share/banana/splash/
	cp -r assets/banana/. $(DESTDIR)/usr/share/banana/banana/	# (fonts/: Inter, the Carts theme's)
	# the menu's languages (lang.h): one file each, the menu's and the DS emulators' translations
	mkdir -p $(DESTDIR)/usr/share/banana/lang
	cp -r assets/lang/. $(DESTDIR)/usr/share/banana/lang/
	# the shelf's Files tile: one of the menu's own pages (systems.conf's [files]), its one entry
	mkdir -p $(DESTDIR)/usr/share/banana/apps/files
	touch $(DESTDIR)/usr/share/banana/apps/files/Files.app

clean:
	rm -rf obj rc-obj
	rm -f tests/kms-retry-test tests/sd2-race-test tests/arcade-tile-test tests/pico8-art-test tests/portmaster-art-test tests/sound-reload-test tests/paths-test tests/vault-test tests/gamesync-test tests/guide-test tests/textfile-test tests/json-test
	rm -f banana-ui banana-leaseshim.so libasound_module_pcm_banana_eq.so banana-scrape banana-sync banana-bshare banana-raproxy banana-fetch tests/raproxy-test tests/pokemon-test tests/gamecomp-test tests/input-test tests/wav-test tests/eq-test tests/lang-raw-test tests/lang-test tests/complink-test tests/nds-pages-test tests/nds-rom-test tests/nds-rom-dump tests/nds-ram-test tests/nds-logic-test tests/nds-romfile-test tests/nds-townmap-test tests/gba-live-test tests/gba-pages-test tests/gba-rom-test tests/gba-items-gen tests/soft-base-test tests/gba-exp-test tests/gba-expitems-gen tests/gba-hidden-items tests/ach-test tests/boxart-pick-test tests/gbarun-test tests/settings-test tests/playtime-test tests/away-test
	rm -f tests/pbp-test tests/psp-icon-test
	rm -f tests/colors-test

.PHONY: host install clean

# the companion's shared-memory link (tests/run.sh runs it)
tests/complink-test: tests/complink-test.cpp $(OBJ_DIR)/src/complink.o $(OBJ_DIR)/src/bcomp.o src/complink.h src/bcomp.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/complink-test.cpp $(OBJ_DIR)/src/complink.o $(OBJ_DIR)/src/bcomp.o

# the DS Pokémon companion's ROM reader: its containers and decoders on data made from the documented layouts, and on
# the player's own ROMs when given a folder of them (tests/run.sh runs the first part)
NDS_ROM_SRC = src/nds/nitro.cpp src/nds/rom.cpp src/nds/townmap.cpp src/nds/model.cpp
NDS_ROM_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(NDS_ROM_SRC))
tests/nds-rom-test: tests/nds-rom-test.cpp $(NDS_ROM_OBJ) $(wildcard src/nds/*.h)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-rom-test.cpp $(NDS_ROM_OBJ) -lpthread
# (what the reader makes of a ROM, printed: for looking at by eye; never commit its output, it is the game's data)
tests/nds-rom-dump: tests/nds-rom-dump.cpp $(NDS_ROM_OBJ) $(wildcard src/nds/*.h)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-rom-dump.cpp $(NDS_ROM_OBJ) -lpthread
# the DS Pokémon companion's ROM file: a game's header from inside a .zip, the wait for run-bananads' unpacked copy
# the DS companion's region maps (tests/run.sh runs it; give it the ROMs folder, or NDS_ROMS, for the games' own maps)
tests/nds-townmap-test: tests/nds-townmap-test.cpp $(NDS_ROM_OBJ) $(wildcard src/nds/*.h)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-townmap-test.cpp $(NDS_ROM_OBJ) -lpthread

tests/nds-romfile-test: tests/nds-romfile-test.cpp $(addprefix $(OBJ_DIR)/,src/nds/romfile.o src/zip.o src/zipdir.o) src/nds/romfile.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-romfile-test.cpp $(addprefix $(OBJ_DIR)/,src/nds/romfile.o src/zip.o src/zipdir.o) -lz -lpthread
# the DS Pokémon companion's guide loader (tests/run.sh runs it)
# the GBA Pokémon games' ROM data for the DS companion (src/gba/gen3rom.*): tests/gba-rom-test [roms dir [png dir]]
# (or GBA_ROMS=<dir>: the player's own ROMs; without them the header checks only). tests/gba-items-gen remakes
# src/gba/gen3items.inc from an Emerald, a FireRed and a HeartGold ROM
GBA_ROM_SRC = src/gba/gen3rom.cpp src/gba/gen3live.cpp src/gba/hacks.cpp src/gba/expansion.cpp src/gba/gen3map.cpp src/pokemon.cpp src/pokemap.cpp src/zip.cpp src/zipdir.cpp src/nds/nitro.cpp src/nds/model.cpp src/nds/guide.cpp src/json.cpp
GBA_ROM_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(GBA_ROM_SRC))
tests/gba-rom-test: tests/gba-rom-test.cpp $(GBA_ROM_OBJ) src/gba/gen3rom.h src/gba/gen3live.h src/gba/hacks.h src/gba/gen3items.inc src/gba/gen4names.inc src/pokemon.h src/nds/model.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-rom-test.cpp $(GBA_ROM_OBJ) -lz -lpthread

# the hidden items of a GBA Pokémon ROM, for its guide's secrets: tests/gba-hidden-items <rom.gba>
tests/gba-hidden-items: tests/gba-hidden-items.cpp $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) src/pokemon.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-hidden-items.cpp $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) -lz -lpthread

tests/gba-items-gen: tests/gba-items-gen.cpp $(NDS_ROM_OBJ) $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-items-gen.cpp $(NDS_ROM_OBJ) $(addprefix $(OBJ_DIR)/,src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) -lz -lpthread

# the pokeemerald-expansion ROM hacks (src/gba/expansion.*): tests/gba-exp-test [hacks dir] (skips the ROMs it doesn't
# find); tests/gba-expitems-gen remakes src/gba/expitems.inc from an Emerald ROM
tests/gba-exp-test: tests/gba-exp-test.cpp $(GBA_ROM_OBJ) src/gba/expansion.h src/gba/expitems.inc src/pokemon.h src/nds/model.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-exp-test.cpp $(GBA_ROM_OBJ) -lz -lpthread
tests/gba-expitems-gen: tests/gba-expitems-gen.cpp $(GBA_ROM_OBJ)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-expitems-gen.cpp $(GBA_ROM_OBJ) -lz -lpthread

tests/guide-test: tests/guide-test.cpp $(OBJ_DIR)/src/nds/guide.o $(OBJ_DIR)/src/json.o src/nds/guide.h src/nds/model.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/guide-test.cpp $(OBJ_DIR)/src/nds/guide.o $(OBJ_DIR)/src/json.o
# the DS Pokémon companion's pages on made-up games: every page as a PNG at both sizes, and the touches (tests/run.sh runs it)
# the DS companion's pages on the five GBA games' ROMs (a look: tests/out/gba-pages; not in run.sh - needs the ROMs)
GBA_PAGES_SRC = src/gba/gen3rom.cpp src/gba/hacks.cpp src/gba/expansion.cpp src/gba/gen3map.cpp src/nds/nitro.cpp src/gba/gen3live.cpp src/pokemon.cpp src/pokemap.cpp src/zip.cpp src/zipdir.cpp src/nds/pages.cpp src/nds/model.cpp src/nds/logic.cpp src/nds/guide.cpp src/json.cpp src/settings_pal.cpp src/soft.cpp src/lang.cpp src/theme.cpp src/glass.cpp rnds/RndsRaster.cpp rnds/RndsUI.cpp
GBA_PAGES_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(GBA_PAGES_SRC))
tests/gba-pages-test: tests/gba-pages-test.cpp $(GBA_PAGES_OBJ) src/nds/pages.h src/nds/model.h src/gba/gen3rom.h src/gba/gen3live.h
	$(CXX) $(CXXFLAGS) -Isrc $(shell $(PKG_CONFIG) --cflags freetype2) -o $@ tests/gba-pages-test.cpp $(GBA_PAGES_OBJ) $(shell $(PKG_CONFIG) --libs freetype2 zlib) -lpthread

NDS_PAGES_SRC = src/nds/pages.cpp src/nds/logic.cpp src/nds/model.cpp src/settings_pal.cpp src/soft.cpp src/lang.cpp src/theme.cpp src/glass.cpp rnds/RndsRaster.cpp rnds/RndsUI.cpp
NDS_PAGES_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(NDS_PAGES_SRC))
tests/nds-pages-test: tests/nds-pages-test.cpp $(NDS_PAGES_OBJ) tests/nds-fixture.h src/nds/pages.h src/nds/model.h
	$(CXX) $(CXXFLAGS) -Isrc $(shell $(PKG_CONFIG) --cflags freetype2) -o $@ tests/nds-pages-test.cpp $(NDS_PAGES_OBJ) $(shell $(PKG_CONFIG) --libs freetype2 zlib) -lpthread

# the DS Pokémon companion's RAM reader on synthetic RAM (tests/run.sh runs it; give it ~/nds-companion/ram-kit/out
# to check the snapshots recorded on the handhelds too)
NDS_RAM_SRC = src/nds/ram.cpp src/nds/model.cpp src/nds/nitro.cpp
NDS_RAM_OBJ = $(patsubst %.cpp,$(OBJ_DIR)/%.o,$(NDS_RAM_SRC))
tests/nds-ram-test: tests/nds-ram-test.cpp $(NDS_RAM_OBJ) $(wildcard src/nds/*.h)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-ram-test.cpp $(NDS_RAM_OBJ)

# the GBA games' state as the DS companion's (tests/run.sh runs it)
tests/gba-live-test: tests/gba-live-test.cpp $(addprefix $(OBJ_DIR)/,src/gba/gen3live.o src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) src/gba/gen3live.h src/pokemon.h src/nds/model.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/gba-live-test.cpp $(addprefix $(OBJ_DIR)/,src/gba/gen3live.o src/pokemon.o src/pokemap.o src/zip.o src/zipdir.o) -lz -lpthread

# the software backend's background copy after invalidate (tests/run.sh runs it)
tests/soft-base-test: tests/soft-base-test.cpp $(OBJ_DIR)/src/soft.o src/soft.h
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/soft-base-test.cpp $(OBJ_DIR)/src/soft.o -lpthread

# the DS Pokémon companion's advice (damage, catching, team score, guide progress; tests/run.sh runs it)
tests/nds-logic-test: tests/nds-logic-test.cpp $(OBJ_DIR)/src/nds/logic.o $(OBJ_DIR)/src/nds/session.o $(NDS_RAM_OBJ) $(wildcard src/nds/*.h)
	$(CXX) $(CXXFLAGS) -Isrc -o $@ tests/nds-logic-test.cpp $(OBJ_DIR)/src/nds/logic.o $(OBJ_DIR)/src/nds/session.o $(NDS_RAM_OBJ)

-include $(patsubst %.o,%.d,$(UI_OBJ) $(SYNC_OBJ) $(OBJ_DIR)/src/scrape.o $(OBJ_DIR)/src/bshare.o $(OBJ_DIR)/src/sound-a0.o $(OBJ_DIR)/src/sound-a1.o $(FETCH_OBJ))
