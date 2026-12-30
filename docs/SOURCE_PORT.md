# Porting veilednet's loader

Target: [veilednet v4.1.8](https://github.com/veilednet/DirtTownModLoader/tree/74168ad315377d7d550027cfbc04e2166ef5eed4), MIT. This is an incremental source port, not a claim that the entire Windows loader builds on macOS.

## What the Mac build actually compiles

| Upstream source | Shared behaviour | Platform boundary |
| --- | --- | --- |
| `src/kit_light.cpp`, whole file | Draw-item dispatch, camera callback before the original, cab callback on both sides of the original | `platform/macos/render.cpp` adapts ARM64 signatures. The float delta is transported as bits through the upstream integer slot, not numerically converted. |
| `src/ml_api.cpp`, selected definitions | Event names, subscription limits, owner fault cutoff, slot reuse, in-flight accounting, callback dispatch, trailer-mask chaining, `DropModule` and string copy semantics | `platform/macos/events.cpp` maps launch-time owners and translates guarded calls to C++ exception handling. It does not catch access violations. `src/loader.mm` retains the reload lock, manifest allowlist and native lifecycle. Tick does not populate Windows game globals. |
| `src/mod_config.cpp`, selected definitions | Hotkey spelling, up to four alternatives, label formatting and setting-name normalization | `compat/win32/virtual-keys.hpp` supplies key constants. `src/input.mm` still collects only application-local input. macOS owns INI I/O. |
| `src/kit_catalog.h`, whole file, and `OnSpawnerTab` from `src/kit_spawner.cpp` | Station row decoding, type eligibility, trailer classification and combination visibility | `platform/macos/catalog.cpp` bounds the station snapshot, supplies trailer metadata and copies strings for the diagnostic UI. The Mac port doesn't supply staging display replacements. |

Game-specific render, session and station bindings live in `bindings/macos/`. The provider in `src/fyf/` owns callback lifetimes. `include/` is the plugin interface, not a platform porting layer for plugin authors. The Windows SDK declarations and existing SDK ZIP paths remain intact.

**Not shared yet:** desktop startup, manifest discovery, settings storage, hot-reload file watching, HUD and F10 presentation, order execution, terrain and Luau services. The Mac diagnostic's exact-instance Send Back and free Relocate are intentional differences. The original source includes Windows-only code that the Mac build does not compile. Do not copy Windows game addresses, image layouts or calling conventions into a Mac binding.

## Verify and build

`upstream/DirtTownModLoader/` contains only the pristine files needed here, not a second full checkout or prebuilt binaries. `upstream/veilednet.rev` records the commit, `upstream/veilednet.blobs` the file identities. `tools/prepare-veilednet.sh` verifies the files offline and selects contiguous, unmodified definitions into `build/veilednet/` using checked boundaries and `#line` records. The vendored sources are never patched. A single test-only patch replaces the original catalog test's variadic lambda with a named function because Apple Clang cannot convert that lambda to a function pointer. All its assertions remain intact.

```sh
make test                       # offline, includes the port and reload tests
make test-veilednet             # focused catalog, render and placement tests
# Optional independent verification, from the Mac project root:
git clone --depth 1 --branch v4.1.8 https://github.com/veilednet/DirtTownModLoader.git ../veilednet-DirtTownModLoader
make verify-veilednet VEILEDNET_SOURCE=../veilednet-DirtTownModLoader
```

On Windows, with Git, tar and the Visual Studio x64 C++ tools, run `platform\windows\build-reference.cmd ..\veilednet-DirtTownModLoader`. It archives the pinned checkout into a fresh build directory, calls the original `build.bat` and runs veilednet's catalog test without the Mac patch. It neither installs the DLL nor starts the game.

## Updating

Review a new upstream commit in the separate checkout first. Import only reviewed files from `git archive` and update their blob IDs from `git ls-tree`, the revision pin, the SDK mirrors if changed, and both reference checkout pins in `.github/workflows/compatibility.yml`. Review source boundaries and ABI assumptions even when the build still passes. Run the independent comparison, native regressions, Windows reference build and affected live checks. Do not edit the generated `.inc` files or refresh hashes to hide a local patch. Keep changes in the platform adapter or a small documented patch and record outstanding differences in the changelog.
