# Build the same pinned upstream source in normal checkouts and git archives.
VEIL := upstream/DirtTownModLoader
PORT := build/veilednet
VEIL_INPUTS := upstream/veilednet.rev upstream/veilednet.blobs tools/prepare-veilednet.sh
VEIL_FLAGS := $(FLAGS) -I$(PORT) -fvisibility=hidden -Werror
MANIFEST_PORT := $(PORT)/manifest.o $(PORT)/packages.o $(PORT)/settings.o $(PORT)/keys.o
LAUNCH_PORT := -import-objc-header platform/macos/manifest.h $(MANIFEST_PORT) -lc++ -lz
KEY_PORT := $(PORT)/keys.o
SETTINGS_PORT := $(PORT)/settings.o
EVENT_PORT := $(PORT)/events.o
CATALOG_PORT := $(PORT)/catalog.o
RENDER_PORT := $(PORT)/kit_light.o $(PORT)/render.o

.PHONY: verify-veilednet test-veilednet
verify-veilednet:
	bash tools/prepare-veilednet.sh $(if $(VEILEDNET_SOURCE),"$(VEILEDNET_SOURCE)")

$(PORT)/packages.o: platform/macos/packages.mm platform/macos/manifest.h platform/macos/patches/packages.patch $(VEIL)/src/mod_dirs.cpp $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -std=c++20 -mmacosx-version-min=13.0 -fobjc-arc -c $< -o $@

$(PORT)/manifest.o: platform/macos/manifest.mm platform/macos/manifest.h platform/macos/patches/manifest.patch $(VEIL)/src/manifest.cpp $(VEIL)/src/kit.h $(VEIL)/src/mod_config.h $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -std=c++20 -mmacosx-version-min=13.0 -fobjc-arc -c $< -o $@

$(EVENT_PORT): platform/macos/events.cpp src/events.hpp $(VEIL)/src/ml_api.cpp include/adapter.h $(HEADERS) $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -c $< -o $@

$(SETTINGS_PORT): platform/macos/settings.mm src/settings.hpp compat/win32/config-files.hpp platform/macos/patches/settings.patch $(VEIL)/src/mod_config.cpp $(VEIL)/src/mod_config.h $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -std=c++20 -mmacosx-version-min=13.0 -fobjc-arc -c $< -o $@

$(KEY_PORT): platform/macos/keys.cpp src/input.hpp src/key_name.hpp $(HEADERS) compat/win32/virtual-keys.hpp $(VEIL)/src/mod_config.cpp $(VEIL)/src/mod_config.h $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -mmacosx-version-min=13.0 -c $< -o $@

$(CATALOG_PORT): platform/macos/catalog.cpp src/fyf/station.hpp src/fyf/services.hpp $(VEIL)/src/kit_catalog.h $(VEIL)/src/kit.h $(VEIL)/src/kit_bring.h $(VEIL)/src/kit_spawner.cpp $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -c $< -o $@

$(PORT)/kit_light.o: $(VEIL)/src/kit_light.cpp $(VEIL)/src/kit_light.h $(VEIL)/src/ml_api.h $(VEIL)/sdk/modloader.h $(VEIL_INPUTS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -include stddef.h -c $< -o $@

$(PORT)/render.o: platform/macos/render.cpp bindings/macos/render.hpp bindings/macos/draw.hpp src/fyf/services.hpp $(VEIL)/src/kit_light.h include/dtm_render.h include/adapter.h $(HEADERS) | verify-veilednet
	$(CXX) $(VEIL_FLAGS) -c $< -o $@

$(PORT)/test-catalog: $(VEIL)/tests/catalog.cpp $(VEIL)/src/kit_catalog.h $(VEIL)/src/kit.h $(VEIL)/src/kit_bring.h platform/macos/patches/catalog-test.patch compat/win32/catalog-test.hpp | verify-veilednet
	patch -s -F 0 -o $(PORT)/catalog-test.cpp $< < platform/macos/patches/catalog-test.patch
	$(CXX) $(VEIL_FLAGS) -I$(VEIL)/tests -include compat/win32/catalog-test.hpp $(PORT)/catalog-test.cpp -o $@

$(PORT)/test-config: tests/config-port.cpp $(SETTINGS_PORT) $(KEY_PORT)
	$(CXX) $(VEIL_FLAGS) $< $(SETTINGS_PORT) $(KEY_PORT) -framework Foundation -o $@

test-veilednet: $(PORT)/test-catalog $(PORT)/test-config build/render-bindings build/placement-check
	./$(PORT)/test-catalog
	./$(PORT)/test-config
	./build/render-bindings
	./build/placement-check
