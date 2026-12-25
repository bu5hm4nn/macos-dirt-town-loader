CXX := xcrun --sdk macosx clang++
FLAGS := -arch arm64 -std=c++17 -Wall -Wextra -O2 -Iinclude
HEADERS := include/modloader.h upstream/modloader.h include/bridge.h
PYTHON ?= python3
.PHONY: all test
all: build/libdtm.dylib build/mods/hello/hello.dylib build/mods/hello/mod.toml

build/libdtm.dylib: src/loader.mm $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib -fobjc-arc -framework Foundation $< -o $@

build/mods/hello/hello.dylib: examples/hello.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -dynamiclib $< -o $@

build/mods/hello/mod.toml: examples/mod.toml
	mkdir -p $(@D)
	cp $< $@

build/host: tests/host.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -Wl,-export_dynamic $< -o $@

build/plain: tests/host.cpp $(HEADERS)
	mkdir -p $(@D)
	$(CXX) $(FLAGS) -DPLAIN $< -o $@

test: all build/host build/plain
	$(PYTHON) tests/test.py
