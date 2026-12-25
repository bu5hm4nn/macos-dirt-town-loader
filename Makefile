CXX := xcrun --sdk macosx clang++
FLAGS := -arch arm64 -std=c++17 -Wall -Wextra -O2 -Iinclude
HEADERS := include/modloader.h upstream/modloader.h include/bridge.h include/dtm_fleet.h
SWIFTC := xcrun --sdk macosx swiftc -target arm64-apple-macosx13.0 -O
.PHONY: all test
all: build/dtm build/libdtm.dylib build/mods/hello/hello.dylib build/mods/hello/mod.toml

build/dtm: src/Launch.swift
	mkdir -p $(@D)
	$(SWIFTC) $< -o $@

build/libdtm.dylib: src/loader.mm src/key_name.hpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -fobjc-arc -framework Foundation $< -o $@

build/mods/hello/hello.dylib: examples/hello.cpp examples/panel.mm $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -fobjc-arc -framework AppKit examples/hello.cpp examples/panel.mm -o $@

build/mods/hello/mod.toml: examples/mod.toml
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

test: all build/host build/plain build/test build/windows/hello.dylib build/community/hello.dylib build/limits/hello.dylib
	./build/test
