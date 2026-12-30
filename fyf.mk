# Optional native host, not a second mod API. No upstream binaries are bundled.
FYF_BRIDGE := macloader/mods/dtm_bridge/dtm_bridge.dylib
FYF_SOURCE ?= ../follow-your-feet-macloader
.PHONY: macloader-source check-macloader-source package-rc
package-rc:
	bash tools/package-rc.sh "$(abspath $(FYF_SOURCE))"

macloader-source: all macloader-bridge
	bash tools/build-source-host.sh "$(FYF_SOURCE)"

check-macloader-source:
	./build/dtm-source --check --macloader "$(CURDIR)/build/source-host/libdtmodloader.dylib" --root "$(CURDIR)/build" --windows-manifest machine_info rak_modsettings
FYF_HEADERS := include/adapter.h include/world.h $(HEADERS) src/fyf/services.hpp src/fyf/session.hpp src/fyf/draw.hpp
FYF_FLAGS := $(FLAGS) -dynamiclib -fvisibility=hidden -undefined dynamic_lookup
FYF_TEST := build/fyf-tests
.PHONY: macloader-bridge fyf-tests machine-info verify-macloader
macloader-bridge: build/dtm build/libdtm.dylib build/$(FYF_BRIDGE) machine-info

INFO := build/mods/machine_info
machine-info: $(INFO)/machine_info.dylib $(INFO)/mod.toml

$(INFO)/machine_info.dylib build/community/machine_info.dylib: examples/machine_info/machine_info.cpp include/dtm_windows_entry.hpp upstream/community/modloader.h $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $(if $(findstring community,$@),-DDTM_COMMUNITY_SDK) -include include/dtm_windows_entry.hpp $< -o $@.tmp
	mv -f $@.tmp $@

$(INFO)/mod.toml: examples/machine_info/mod.toml
	mkdir -p $(@D)
	cp $< $@

verify-macloader: build/$(FYF_BRIDGE)
	sh tests/check-host.sh "$(HOST_DYLIB)" "$<"

build/$(FYF_BRIDGE): src/fyf/bridge.cpp src/fyf/render.hpp include/dtm_render.h $(FYF_HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FYF_FLAGS) -DDTM_RENDER_BINDINGS $< -o $@.tmp
	mv -f $@.tmp $@

build/fyf-game: tests/fyf-game.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< -o $@

$(FYF_TEST)/$(FYF_BRIDGE): src/fyf/bridge.cpp $(FYF_HEADERS) build/fyf-game
	mkdir -p $(@D)
	$(CXX) $(FYF_FLAGS) -DDTM_FIXTURE_UUID=\"$$(xcrun dwarfdump --uuid build/fyf-game | awk '{print $$2}')\" $< -o $@

$(FYF_TEST)/host.dylib: tests/fyf-host.cpp src/fyf/services.hpp src/fyf/overrides.mm
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -fobjc-arc -framework Foundation $< src/fyf/overrides.mm -o $@

$(FYF_TEST)/hello.dylib: tests/fyf-plugin.cpp include/dtm_windows_entry.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -include include/dtm_windows_entry.hpp $< -o $@

$(FYF_TEST)/dtm: src/Launch.swift
	mkdir -p $(@D)
	$(SWIFTC) -D DTM_TEST_HOST $< -o $@

build/render-bindings: tests/render-bindings.cpp src/fyf/render.hpp include/dtm_render.h $(FYF_HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) $< -o $@

build/placement-check: tests/placement.cpp src/fyf/placement.hpp src/fyf/placement-search.hpp src/fyf/station.hpp src/fyf/gameplay.hpp $(FYF_HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Werror -Wl,-export_dynamic $< -o $@

.PHONY: placement-test station-orders
placement-test station-orders: macloader-source build/placement-check
	./build/placement-check
	FYF_REPO="$(FYF_SOURCE)" bash tools/placement-test.sh $(if $(filter station-orders,$@),orders,preview)

fyf-tests: macloader-bridge build/placement-check build/render-bindings build/community/machine_info.dylib $(FYF_TEST)/dtm $(FYF_TEST)/$(FYF_BRIDGE) $(FYF_TEST)/host.dylib $(FYF_TEST)/hello.dylib
	./build/render-bindings
	./build/placement-check
	cp build/libdtm.dylib $(FYF_TEST)/
