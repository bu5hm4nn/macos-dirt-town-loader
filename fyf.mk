# Optional native host, not a second mod API. No upstream binaries are bundled.
FYF_BRIDGE := macloader/mods/dtm_bridge/dtm_bridge.dylib
FYF_SOURCE ?= ../follow-your-feet-macloader
.PHONY: macloader-source check-macloader-source package-rc
package-rc:
	bash tools/package-rc.sh "$(abspath $(FYF_SOURCE))"

# The source build owns the runtime bridge. Offline tests compile a separate
# minimal bridge so `make test` can never replace an installed F10 build.
macloader-source: all $(CATALOG_PORT) $(RENDER_PORT)
	bash tools/build-source-host.sh "$(FYF_SOURCE)"

.PHONY: test-pack-edit
GAME_PACK ?= $(HOME)/Library/Application Support/Steam/steamapps/common/Dirt Town/data.pack
test-pack-edit: verify-veilednet
	@set -e; test -f "$(GAME_PACK)"; \
	work=$$(mktemp -d "$$PWD/build/pack-test.XXXXXX"); trap 'rm -rf -- "$$work"' EXIT; \
	git -C "$(FYF_SOURCE)" archive cef1545088307da676145b22593a00eaa743406b src include | tar -xf - -C "$$work"; \
	xcrun --sdk macosx clang -I"$$work/include" -c "$$work/src/pack.c" -o "$$work/pack.o"; \
	$(CXX) $(FLAGS) -I$(PORT) -framework Foundation -fobjc-arc tests/pack-edit.cpp src/fyf/overrides.mm "$$work/pack.o" -lz -o "$$work/test"; \
	shasum -a 256 "$(GAME_PACK)" > "$$work/hash"; "$$work/test" "$(GAME_PACK)" "$$work"; shasum -a 256 -c "$$work/hash"

check-macloader-source:
	./build/dtm-source --check --macloader "$(CURDIR)/build/source-host/libdtmodloader.dylib" --root "$(CURDIR)/build" --windows-manifest machine_info rak_modsettings
FYF_HEADERS := include/adapter.h include/world.h $(HEADERS) src/fyf/services.hpp bindings/macos/session.hpp bindings/macos/draw.hpp
FYF_FLAGS := $(FLAGS) -dynamiclib -fvisibility=hidden -undefined dynamic_lookup
FYF_TEST := build/fyf-tests
.PHONY: macloader-bridge fyf-tests machine-info verify-macloader
macloader-bridge: macloader-source

INFO := build/mods/machine_info
machine-info: $(INFO)/machine_info.dylib $(INFO)/mod.toml

$(INFO)/machine_info.dylib build/community/machine_info.dylib: examples/machine_info/machine_info.cpp include/dtm_windows_entry.hpp upstream/community/modloader.h $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $(if $(findstring community,$@),-DDTM_COMMUNITY_SDK) -include include/dtm_windows_entry.hpp $< -o $@.tmp
	mv -f $@.tmp $@

$(INFO)/mod.toml: examples/machine_info/mod.toml
	mkdir -p $(@D)
	cp $< $@

verify-macloader: build/basic/$(FYF_BRIDGE)
	sh tests/check-host.sh "$(HOST_DYLIB)" "$<"

build/basic/$(FYF_BRIDGE): src/fyf/bridge.cpp bindings/macos/render.hpp include/dtm_render.h $(FYF_HEADERS) $(RENDER_PORT)
	mkdir -p $(@D)
	$(CXX) $(FYF_FLAGS) -DDTM_RENDER_BINDINGS $< $(RENDER_PORT) -o $@.tmp
	mv -f $@.tmp $@

build/fyf-game: tests/fyf-game.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< -o $@

$(FYF_TEST)/$(FYF_BRIDGE): src/fyf/bridge.cpp $(FYF_HEADERS) build/fyf-game
	mkdir -p $(@D)
	$(CXX) $(FYF_FLAGS) -DDTM_FIXTURE_UUID=\"$$(xcrun dwarfdump --uuid build/fyf-game | awk '{print $$2}')\" $< -o $@

$(FYF_TEST)/host.dylib: tests/fyf-host.cpp src/fyf/services.hpp src/fyf/overrides.mm $(VEIL_INPUTS) $(VEIL)/src/manifest.cpp | verify-veilednet
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -I$(PORT) -dynamiclib -fobjc-arc -framework Foundation $< src/fyf/overrides.mm -o $@

$(FYF_TEST)/hello.dylib: tests/fyf-plugin.cpp include/dtm_windows_entry.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -include include/dtm_windows_entry.hpp $< -o $@

$(FYF_TEST)/dtm: src/Launch.swift $(MANIFEST_PORT)
	mkdir -p $(@D)
	$(SWIFTC) -D DTM_TEST_HOST $< $(LAUNCH_PORT) -o $@

build/render-bindings: tests/render-bindings.cpp bindings/macos/render.hpp include/dtm_render.h $(FYF_HEADERS) $(RENDER_PORT)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< $(RENDER_PORT) -o $@

build/placement-check: tests/placement.cpp src/fyf/placement.hpp src/fyf/placement-search.hpp src/fyf/station.hpp src/fyf/gameplay.hpp $(FYF_HEADERS) $(CATALOG_PORT)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Werror -Wl,-export_dynamic $< $(CATALOG_PORT) -o $@

.PHONY: placement-test station-orders
placement-test station-orders: macloader-source build/placement-check
	./build/placement-check
	FYF_REPO="$(FYF_SOURCE)" bash tools/placement-test.sh $(if $(filter station-orders,$@),orders,preview)

fyf-tests: build/basic/$(FYF_BRIDGE) machine-info build/libdtm.dylib test-veilednet build/community/machine_info.dylib $(FYF_TEST)/dtm $(FYF_TEST)/$(FYF_BRIDGE) $(FYF_TEST)/host.dylib $(FYF_TEST)/hello.dylib
	cp build/libdtm.dylib $(FYF_TEST)/
