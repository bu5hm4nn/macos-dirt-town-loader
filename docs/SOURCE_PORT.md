# Porting veilednet's loader

Target: [veilednet v4.1.8](https://github.com/veilednet/DirtTownModLoader/tree/74168ad315377d7d550027cfbc04e2166ef5eed4), MIT. This is an incremental source port, not a claim that the entire Windows loader builds on macOS.

## What the Mac build actually compiles

| Upstream source | Shared behaviour | Platform boundary |
| --- | --- | --- |
| `src/mod_dirs.cpp`, `TopKey`, ZIP reader, `SafeName`, `Roots` | Package roots, supported methods, sizes, CRC and machine format key | `platform/macos/packages.mm` uses bounded system zlib. Swift selects explicit IDs, verifies the content cache and installs only requested profile content. It does not run Windows profile discovery or orphan deletion. |
| `src/kit_light.cpp`, whole file | Draw-item dispatch, camera callback before the original, cab callback on both sides of the original | `platform/macos/render.cpp` adapts ARM64 signatures. The float delta is transported as bits through the upstream integer slot, not numerically converted. |
| `src/ml_api.cpp`, selected definitions | Event names, subscription limits, owner fault cutoff, slot reuse, in-flight accounting, callback dispatch, trailer-mask chaining, `DropModule` and string copy semantics | `platform/macos/events.cpp` maps launch-time owners and translates guarded calls to C++ exception handling. It does not catch access violations. `src/loader.mm` retains the reload lock, manifest allowlist and native lifecycle. Tick does not populate Windows game globals. |
| `src/manifest.cpp`, `Edit`, `site_edit` declarations and edit loop | Exact-match counting, replacement, deletion, append spacing, skipped rows, replacement labels | The launcher rejects malformed rows. `src/fyf/overrides.mm` reads the winning staged file or host pack entry and writes only private staging files. `make test-pack-edit` requires the installed public pack and pinned host source; it checks an offline round trip and the original checksum. |
| `src/manifest.cpp`, selected definitions | TOML parsing, `Inspect`, typed setting declarations, flat-data exclusions | `platform/macos/manifest.mm` passes a bounded manifest into the original parser. Swift still checks selected IDs, game and library compatibility, required files and symlinks. |
| `src/mod_config.cpp`, selected definitions | `Declare`, `ReadInto`, `Fresh`, `Get`, `Key`, `Held`, `Name`, `WriteEntry`, `ReadOptions` and defaults | `platform/macos/settings.mm` supplies scoped storage, regular-file checks, synchronization and atomic updates. `src/input.mm` supplies only application-local input. |
| `src/kit_catalog.h`, whole file, and `OnSpawnerTab` from `src/kit_spawner.cpp` | Station row decoding, type eligibility, trailer classification and combination visibility | `platform/macos/catalog.cpp` bounds the station snapshot, supplies trailer metadata and copies strings for the in-game UI. The Mac port doesn't supply staging display replacements. |
| `src/kit_spawner.cpp`, runtime order sheet | `Sheet`, style, stock fold, mod labels, category and action buttons, capacity and next-delivery fee | `platform/macos/spawner.hpp` supplies copied rows and numbers from the simulation step. A click requests review, never a transaction. The Mac adapter supplies exact-instance rows and confirmation content inside the same upstream window. There is no separate Mac F10 window. |

Game-specific render, session and station bindings live in `bindings/macos/`. The provider in `src/fyf/` owns callback lifetimes. `include/` is the plugin interface, not a platform porting layer for plugin authors. The Windows SDK declarations and existing SDK ZIP paths remain intact.

**Not shared yet:** desktop startup, folder enumeration, profile transactions, INI editing, hot-reload file watching, HUD and parts of F10 presentation, order execution, terrain and Luau services. The Mac runtime's exact-instance Send Back and free Relocate are intentional differences. The original source includes Windows-only code that the Mac build does not compile. Do not copy Windows game addresses, image layouts or calling conventions into a Mac binding.

## Verify and build

`upstream/DirtTownModLoader/` contains only the pristine files needed here, not a second full checkout or prebuilt binaries. `upstream/veilednet.rev` records the commit, `upstream/veilednet.blobs` the file identities. `tools/prepare-veilednet.sh` verifies the files offline and selects contiguous definitions into `build/veilednet/` using checked boundaries and `#line` records. The vendored sources are never patched. [Reviewable patches](../platform/macos/patches/) apply only to temporary build copies, with zero fuzz:

- `packages.patch`: bound ZIP metadata and output, reject non-regular entries and use system zlib with a fixed output limit.
- `manifest.patch`: retain duplicate-key, table and nested-array rejection, pass in the launcher’s validated UTF-8 input and defer required-file resolution to Swift.
- `settings.patch`: read complete physical lines instead of splitting at 1,023 bytes and leave legacy INIs untouched at startup.
- `spawner.patch`: take simulation snapshots, preserve keyboard and row-click review, and replace the unverified Remove action with Relocate.
- `catalog-test.patch`: use a named function instead of a variadic lambda conversion unsupported by Apple Clang. All assertions remain intact.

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
