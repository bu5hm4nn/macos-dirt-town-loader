CXX := xcrun --sdk macosx clang++
FLAGS := -arch arm64 -std=c++17 -Wall -Wextra -O2 -Iinclude
HEADERS := include/modloader.h upstream/modloader.h include/bridge.h include/dtm_fleet.h include/water.h include/dtm_stats.h
SWIFTC := xcrun --sdk macosx swiftc -target arm64-apple-macosx13.0 -O
.PHONY: all test test-hud route-preview
all: build/dtm build/libdtm.dylib machine-info

include veilednet.mk

build/dtm: src/Launch.swift $(MANIFEST_PORT)
	mkdir -p $(@D)
	$(SWIFTC) $< $(LAUNCH_PORT) -o $@

build/libdtm.dylib: VERSION src/stats.hpp src/water.hpp src/loader.mm src/reload.hpp src/settings.hpp src/world.mm src/hud.mm src/paper.mm src/hud.hpp src/events.hpp src/input.mm src/input.hpp include/adapter.h include/world.h src/build_id.hpp src/key_name.hpp $(KEY_PORT) $(SETTINGS_PORT) $(EVENT_PORT) $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -DDTM_LOADER_VERSION='"$(shell head -n 1 VERSION)"' -dynamiclib -fobjc-arc -framework AppKit src/loader.mm src/world.mm src/input.mm src/hud.mm src/paper.mm $(KEY_PORT) $(SETTINGS_PORT) $(EVENT_PORT) -o $@.tmp
	mv -f $@.tmp $@

build/hud-test: tests/hud.mm src/hud.mm src/paper.mm src/hud.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Isrc -fobjc-arc -framework AppKit tests/hud.mm src/hud.mm src/paper.mm -o $@

test-hud: build/hud-test
	./build/hud-test

build/world: tests/world.cpp include/world.h src/build_id.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Wl,-export_dynamic $< -o $@

build/fixtures/hello/hello.dylib: tests/hello/hello.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $< -o $@

build/fixtures/hello/mod.toml: tests/hello/mod.toml
	mkdir -p $(@D)
	cp $< $@

build/host: tests/host.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Wl,-export_dynamic $< -o $@

build/plain: tests/host.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -DPLAIN $< -o $@

build/test: tests/Test.swift
	mkdir -p $(@D)
	$(SWIFTC) $< -o $@

build/windows/hello.dylib: upstream/hello.cpp include/dtm_windows_entry.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -include include/dtm_windows_entry.hpp $< -o $@

build/community/hello.dylib: upstream/community/hello.cpp upstream/community/modloader.h include/dtm_windows_entry.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -DDTM_COMMUNITY_SDK -include include/dtm_windows_entry.hpp $< -o $@

build/limits/hello.dylib: tests/limits.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $< -o $@

build/events/hello.dylib: tests/events.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $< -o $@

build/adapter-host: tests/adapter-host.cpp src/hud.hpp src/events.hpp include/adapter.h src/input.hpp src/key_name.hpp $(KEY_PORT) $(EVENT_PORT) $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< $(KEY_PORT) $(EVENT_PORT) -o $@

build/test-adapter.dylib: tests/adapter.cpp include/adapter.h include/world.h build/adapter-host $(HEADERS)
	$(CXX) $(FLAGS) -dynamiclib -DTEST_UUID=\"$$(xcrun dwarfdump --uuid build/adapter-host | awk '{print $$2}')\" $< -o $@

ROUTE := examples/route_preview
ROUTE_OUT := build/mods/route_preview
route-preview: $(ROUTE_OUT)/route_preview.dylib
	cp $(ROUTE)/mod.toml $(ROUTE)/network.txt $(ROUTE)/endpoints.txt $(ROUTE)/LICENSE $(ROUTE_OUT)/

$(ROUTE_OUT)/route_preview.dylib build/community/route_preview.dylib: $(ROUTE)/preview.cpp $(ROUTE)/network.hpp include/dtm_windows_entry.hpp upstream/community/modloader.h $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $(if $(findstring community,$@),-DDTM_COMMUNITY_SDK) -include include/dtm_windows_entry.hpp $< -o $@

build/routes: tests/routes.cpp $(ROUTE)/network.hpp
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< -o $@

include fyf.mk

LUAU_SOURCE ?= ../luau
.PHONY: test-luau luau-probe water-menu
water-menu: test-luau macloader-source
	FYF_REPO="$(FYF_SOURCE)" bash tools/luau-probe.sh "$(LUAU_SOURCE)" water-menu

luau-probe: test-luau macloader-source
	bash tools/luau-probe.sh "$(LUAU_SOURCE)"

test-luau: build/dtm build/libdtm.dylib
	bash tools/test-luau.sh "$(LUAU_SOURCE)"

build/parity418: tests/parity418.cpp src/stats.hpp src/water.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< -o $@

.PHONY: test-reload
test-reload: build/dtm build/libdtm.dylib
	bash tests/reload.sh

test: all test-reload build/parity418 fyf-tests route-preview build/routes build/community/route_preview.dylib \
      build/fixtures/hello/hello.dylib build/fixtures/hello/mod.toml build/host build/plain \
      build/world build/test build/test-adapter.dylib build/events/hello.dylib \
      build/windows/hello.dylib build/community/hello.dylib build/limits/hello.dylib
	./build/parity418
	./build/test
	bash tests/packages.sh
