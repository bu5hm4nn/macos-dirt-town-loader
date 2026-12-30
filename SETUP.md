# Build the loader from source

For installing a release, use the [runtime guide](docs/RELEASE.md). To build only your own plugin, use the [SDK guide](docs/SDK.md). The following commands build the entire loader on Apple Silicon with Apple's developer tools and Git. No Python, Homebrew or Windows SDK is required.

## 1. Get the two source trees

In Terminal, from a parent directory where you keep projects:

```sh
uname -m                            # arm64
xcrun --sdk macosx clang++ --version
xcrun --sdk macosx swiftc --version
git clone https://github.com/bu5hm4nn/macos-dirt-town-loader.git
git clone --depth 1 --branch v0.13.0 https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-.git follow-your-feet-macloader
cd macos-dirt-town-loader
```

If tools are missing, run `xcode-select --install` or select the current stable Xcode toolchain. Use a native shell, not Rosetta. If you already have this repo, skip the first clone. The build verifies the [host revision](https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-/tree/cef1545088307da676145b22593a00eaa743406b) and compiles tracked files from that commit, not local edits. No upstream installer or bundled gameplay examples run. Set `FYF_SOURCE=/absolute/path/to/checkout` on the `make` command if the host is elsewhere.

The [veilednet source port](docs/SOURCE_PORT.md) is pinned inside this repository. A normal Mac build verifies those upstream files offline. You only need a separate Windows source checkout to independently compare the pin or build the original Windows DLL.

## 2. Build and test

Close the game before rebuilding loaded libraries. From the loader repository:

```sh
make test                # no Steam, game or external checkout needed
make macloader-source    # compiles host, bridge, Machine Info, telemetry and Mod Settings
```

Some `dtm:` errors in the first command are intentional rejection tests. Both commands must exit successfully. The second runs the plugins against real Dear ImGui draw data and synthetic game state. `make test-hud` is an optional additional visual test: it briefly activates a window and requires an unlocked desktop. `make` alone builds the standalone loader, **not** the host that supplies game events.

### Optional: test extended Luau without the game

With CMake installed, run these from the loader repo (clone once):

```sh
git clone --depth 1 --branch 0.751 https://github.com/luau-lang/luau.git ../luau
make test-luau
```

This builds the pinned Apple Silicon Luau compiler and VM locally. Override `LUAU_SOURCE` for another clean checkout of the same revision. The test executable loads the real loader dylib, builds `tests/luau-plugin.cpp` against both Windows SDKs and runs `tests/check.luau` in a sandboxed standalone VM against a synthetic site. It checks all 26 `MLLuau` entries, registration ownership, error propagation, retained closures and read-only machine queries. See [the opt-in probe](docs/macloader.md#read-only-luau-diagnostic-not-packaged) to test the same plugin against live observations in a private VM. No Steam installation or save is used. **This does not enable Luau inside Dirt Town.**

## 3. Run in Steam

```sh
bash tools/steam-options.sh
```

The helper validates the files and prints a launch line for `machine_info rak_modsettings`. To include telemetry, run `bash tools/steam-options.sh machine_info rak_modsettings telemetry`. Copy the printed line ending in `%command%` into Steam as described in the [runtime guide](docs/RELEASE.md). This uses `build/` as the runtime directory. The launcher and host are a digest-matched pair. Do not mix files from different builds.

## Packaging and maintenance

`make package-rc` requires a clean Git checkout and the pinned sibling. It builds from `git archive HEAD`, tests both SDKs, verifies native code signatures and architecture, and writes separate runtime and SDK ZIPs with SHA-256 files under `build/releases/`. The package step never publishes. ZIPs contain a `COMMIT` and `VERSION` file. Locally signed builds are not notarized. The [CI workflow](.github/workflows/compatibility.yml) checks macOS and Windows builds separately.

For every user-facing change, add a short entry under **Unreleased** in [CHANGELOG.md](CHANGELOG.md). When targeting a new Windows release, link its release notes, check the SDK files and add a reference row separating supported, fixture-only and unavailable features. Before packaging, move pending notes into a `## <VERSION> — macOS developer preview` section, update `VERSION` and the runtime guide, and record game builds and verification results. Do not copy Windows test claims into the Mac release notes.

See [the bridge notes](docs/macloader.md) for the runtime boundary. Ports should depend on public SDK headers rather than provider internals. Keep all vendored license files and document any changes to compatibility shims.
