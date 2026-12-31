# Build a Dirt Town plugin for Apple Silicon

**No Mac?** Follow the [GitHub Actions guide](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/docs/GITHUB_ACTIONS.md) to build a tester ZIP from a Windows machine.

For local builds, use this guide from the SDK ZIP or the repository root. You need an Apple Silicon Mac, Xcode Command Line Tools (`xcode-select --install` if missing), and the [separate native runtime](https://github.com/bu5hm4nn/macos-dirt-town-loader/releases) to play. No Windows DLL translation is involved. Keep `include/` and `upstream/` together. The original MLApi v5 tables are unchanged.

## Build the first mod

From the SDK folder:

```sh
uname -m                       # arm64
xcrun --sdk macosx clang++ --version
bash tools/build-mod.sh machine_info examples/machine_info/machine_info.cpp examples/machine_info/mod.toml build/mods
```

This produces `build/mods/machine_info/{machine_info.dylib,mod.toml}`. Quit the game before replacing a library. Copy the whole `machine_info` folder into the runtime's `mods` directory, then run `bash steam-options.sh machine_info rak_modsettings` from the runtime folder and paste the printed launch line into Steam. The runtime already includes a copy of this example. In a single-player site press Ctrl+Shift+M to toggle the card. Logs go to `mods/modloader.log`.

## Developer tools

Set `modder mode = true` in `mod_configs/mod_loader.ini` and restart. In a single-player site press `Ctrl+F6` (`inspector key`) for a filterable machine list with slots, distances and the controlled machine. Select a row for position and forward direction. This view uses copied values, not the Windows raw memory browser. F10 closes it.

`test mod = my_mod` lets one explicitly selected folder ignore its manifest game list in the paired launcher. It does not bypass host or executable verification, missing dependencies, file checks or official package format checks. Use disposable saves. Clear this value and disable modder mode before testing a public build.

## Developer hot reload

For trusted local builds only. Create or edit `mod_configs/mod_loader.ini` in the **runtime** folder, setting both options, then restart once:

```ini
modder mode = true
hot reload = true
```

Start with the plugin selected as usual. From the SDK directory, rebuild directly into that runtime, for example:

```sh
bash tools/build-mod.sh machine_info examples/machine_info/machine_info.cpp examples/machine_info/mod.toml "/path/to/runtime/mods"
```

Check `mods/modloader.log` for `developer hot reload enabled` and `Reloaded machine_info.dylib`. The loader uses private copies under `mods/.cache/hot/`, checks selected libraries at frame boundaries about twice per second, and waits for a stable replacement. Keep data paths independent of the loaded image location. Restart after changing manifests, events, dependencies, the host or loader settings. Turn either option off and restart to disable watching.

The existing Windows `__declspec(dllexport) void MLUnload(void)` is optional. Stop and join workers, unregister non-loader callbacks and release resources there. The loader removes subscriptions and mouse capture; for ordinary replacements built with this SDK it calls `DllMain(nullptr, DLL_PROCESS_DETACH, nullptr)` before releasing the old image. Do not initialize a plugin in a global constructor: the replacement is opened before cleanup to check its entry point. Global variables start fresh; use `SetSetting` or files to preserve state. A missing entry point keeps the old build running. A rejected new initializer or failed cleanup requires a restart.

Successful `HookCall` registrations pin the plugin. Adding a new hook also requires a restart. A cooperative Luau provider must support retiring registrations for future scripts; otherwise the loader requests a restart. Existing scripts keep their old image and functions. This is native plugin reload, not a script watcher or the game's content Reload button. See [Windows behavior](https://github.com/veilednet/DirtTownModLoader/blob/v4.1.8/docs/HOT_RELOAD.md).

## Make it yours

1. Copy `examples/machine_info/` to a new folder. Pick an ASCII ID such as `my_info` (letters, digits, hyphens and underscores; a leading `_` disables the package). Change `id` in the C++ file, `name` in `mod.toml` and the manifest's `needs` filename to `my_info.dll`. Keep the `.dll` declaration for **both** platforms.
2. Replace the callback body with your own logic. Subscribe only to events named in `events`. Check `MLBind()` and each subscription result, keep `DllMain` short, and never retain site or machine pointers after a callback. Neither draw frames nor ticks guarantee a playable site. Return immediately on site `0` before reading game state.
3. Run `bash tools/build-mod.sh my_info path/to/my_info.cpp path/to/mod.toml build/mods`. For the Community header, prefix the command with `DTM_SDK=community`. Copy any required assets alongside the result. Ship the **folder**, not a loose library. Keep the original license notices for any bundled material.
4. Copy the result into the runtime's `mods/` folder. Add `my_info` to the helper's explicit list, regenerate Steam options and restart. Use a disposable site while testing.

The helper compiles one C++17 translation unit. Its equivalent compiler invocation is:

```sh
xcrun --sdk macosx clang++ -arch arm64 -std=c++17 -O2 -dynamiclib -Iinclude \
  -include dtm_windows_entry.hpp examples/machine_info/machine_info.cpp -o machine_info.dylib
```

For larger projects use `-include dtm_windows_entry.hpp` **only** on the translation unit defining `DllMain`, compile other files normally, then link all objects with `-dynamiclib`. The adapter calls `DllMain(nullptr, DLL_PROCESS_ATTACH, nullptr)` once per build. It supplies basic types, `GetTickCount64`, `DisableThreadLibraryCalls` and `__declspec(dllexport)`, not a Windows runtime, SEH or a usable module handle. A replacement can trigger `DLL_PROCESS_DETACH` as described below; do not rely on it at process exit. Prefer portable C++ and the SDK over Win32 calls. A native-only alternative is `ML_MAC_INIT { ...; return 1; }` from `include/modloader.h` without the forced header.

On Windows run `tools\build-windows-examples.cmd` from an **x64 Visual Studio Developer Command Prompt**. It builds both examples for both reference SDKs under `build\windows-x64\`. No game installation is modified. For a single Windows mod compile its entry source with `/LD /std:c++17 /Iupstream` or `/Iupstream\community`.

## Windows loose-data packages

Use `dtm-source --macloader … --windows-manifest` (the runtime helper supplies these flags). Select every package explicitly. The source host supports three layouts:

- `mods/<id>/override/<game path>` for data alone, with an optional `mod.toml`.
- `mods/<id>/mod.toml` and `mods/<id>/<game path>` for manifest-based data-only folders. Keep non-game assets out of the flat tree. Top-level manifest/readmes, `docs/`, `loader/`, `official/`, `sites/`, hidden entries, binaries and ZIPs are skipped.
- `mods/<id>/<id>.dylib` and `mod.toml` plus `override/` for combined plugins and data. `needs` resolves game files under `override/` and maps `<id>.dll` to the native binary beside the manifest. No DLL translation or implicit binary discovery.

Paths are lowercased for matching. Dependencies load first, then explicit selection order; later files win with a conflict notice. Missing required files, symlinks, duplicate case-folded names within a mod and unsupported directives fail preflight. Use regular nonempty files, at most 256 MiB each and 512 MiB combined. Limits also apply to directory depth, path lengths, the host's cache index and the launch plan. Data-only packages cannot request events. Reloading code does not rebuild data. Selected data packages also resolve from stored or Deflate ZIPs under `mods/` (UTF-8 names, up to 8,192 entries and 512 MiB expanded per selected package). A local folder takes precedence. Native plugins require manual extraction. Ship a site as `sites/<name>/<name>.toml` plus flat companions or an official format-2 wrapper as `official/<name>/mod.toml` plus flat assets. Use the runtime guide's explicit `--install-content` step; do not include Workshop metadata. Profile folders are never auto-installed on launch.

### Windows text edits

`[[site_edit]]` works in a selected manifest without a plugin or loose file. The path is relative to game data. For example, given a text file `demo.toml` containing `mass = 190`:

```toml
[[site_edit]]
file = "demo.toml"
find = "mass = 190"
replace = "mass = 180"
```

The loader applies edits in resolved mod order to the winning loose file, otherwise to the original pack entry. `find` must occur exactly once; omit `replace` to delete the match. `append` adds a block separated by a blank line. Missing files and ambiguous matches are logged and skipped, including any append in the failed row. A successful replacement in `machines/<id>.toml` can set `spawner_display` for an existing stock vehicle. Preflight checks declarations, not the contents of the game pack. Unlike Windows, malformed operations and unsafe paths reject launch. Limits: 256 edits, 64 MiB total text bases, 128 KiB encoded launch plan. Restart to apply changes.

## Optional Luau services

Check `ml->version >= 4`, `ml->luau` and the result of each `ml->LuauFunction(...)` call in `DllMain`. A compatible provider and `extended luau = true` in the runtime's `mod_configs/mod_loader.ini` are both required. Libraries already owned by the host cannot be replaced. The packaged runtime does **not** connect to Dirt Town's machine-script VM. A mod that needs those libraries must handle their absence. The [provider guide](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/docs/macloader.md#cooperative-luau-environment-setup) describes source-only tests.

## Compatibility checklist

- **Live events:** `ML_TICK` after a host site step, `ML_FRAME` inside Dear ImGui, `ML_DRAW_ITEM` before native item preparation, `ML_CAMERA` before the gameplay camera update, and `ML_CAB_SCREEN` before and after cab display drawing. Declare `draw_item`, `camera` or `cab_screen` in `events` to enable the corresponding binding. Draw-item callbacks can run many times per frame. Keep them short, never retain the object or item and do not assume Windows object offsets apply. Cab drawing is not a view-mode indicator. Up to 32 subscriptions per event during initialization. Always handle failure. Other events require a different adapter.
- **Documented API:** see `upstream/modloader.h` or `upstream/community/modloader.h` for exact types. Logging, hotkeys, INIs, cards, toasts, mouse release, position and machine queries are available. `Setting` and `KeyName` return the full byte count, even for short buffers. Keyboard polling uses physical US positions on the main thread. Avoid Insert and function keys unavailable on your keyboard.
- **Session queries (v5):** in a fresh local tick or frame with a valid controlled machine, `Session(&player)` returns 0 with player 0 and `Simulator(site,machine)` returns 0 for site members. The menu simulation can also be local; this is not a playable-site test. Non-members of a valid site return −2. An invalid scope, replay or unresolved session never grants authority: `Session` returns 1 with player −1 and `Simulator` returns −1 for unknown ownership. Multiplayer owners are not implemented. Never compare two unknown IDs as evidence of ownership.
- **Configuration:** `[[setting]]` has `name`, `default` (quoted string, number or Boolean) and optional `help`. `mod_configs/<id>.ini` is generated at launch; preserve it on upgrades. Reads refresh after about one second. `KeyName`, `KeyHeld` and `KeyPressed` use veilednet's parser and revert to the declared default on an invalid binding. `none` explicitly disables the shortcut. Use up to four alternatives separated by ` or `. For settings UI metadata see the [Mod Settings source](https://github.com/DrRak72/dirt-town-mod-settings/tree/e294860bb5d860fcc9ba5b5cbd4d6382cf390ed0).
- **Manifest:** one native dylib per ID. The launcher uses veilednet's TOML parser, including single-quoted literal paths, multiline strings, numeric defaults, Unicode escapes, arrays with trailing commas and `#` comments. Duplicate keys, nested arrays, unsupported tables and unsafe paths are rejected. `requires = ["other_id"]` orders explicitly selected dependencies. `needs` checks packaged files. `game` can be a string or list. Omit it for SDK-only Windows mods or use `game = ["any"]` for truly build-independent code. A pinned build requires a matching native executable. Loader version requirements through 4.1.x are accepted, not a feature guarantee.
- **ImGui:** use the host's exact Dear ImGui **1.92.9 docking** sources and compatible configuration. Call `ml->ImGui(&ui)` only in `ML_FRAME`. `paper::Begin(ui)` in `include/paper.h` sets the allocator, context and font roles. The basic helper does not link ImGui. See [the full build recipe](https://github.com/bu5hm4nn/macos-dirt-town-loader/blob/main/tools/build-source-host.sh) and the [telemetry example](https://github.com/bu5hm4nn/macos-dirt-town-loader/tree/main/examples/telemetry) for the four ImGui objects and export flags. ImGui is not vendored in this SDK ZIP.
- **Optional:** `include/dtm_fleet.h` offers read-only vehicle and terrain queries with the Mac backend. Check each function pointer. These extensions are absent on the standard Windows loaders.
- **Native timing:** include `dtm_stats.h`, bind once with `auto read = DTMBindStatsV1();` and use `DTMStatsV1 s{}; if (read && read(&s)) { /* s.fps, s.tick_rate */ }`. A zero reading means insufficient or stale data. These are loader callback timings, not GPU counters. The extension leaves the Windows table unchanged.
- **Shared calls:** Prefer ordinary subscriptions. The only `HookCall` targets supported on the pinned Mac build are the two declared render calls in `dtm_render.h`. Native argument types differ from Windows. Do not mix ABIs or omit the saved original.
- **F10:** The runtime includes on-foot order, return and relocation actions. This does not add direct machine mutation functions to MLApi v5.
- **Unavailable in the bundled game host:** arbitrary `HookCall`, direct Windows addresses, permanent Remove, seated orders, extended game Luau, multiplayer authority and autonomous controls. Do not equate `engine=1` with complete runtime parity.

See `examples/route_preview/README.md` for a file-based example. Relative paths start at the game directory, not the plugin folder. The SDK and examples are MIT licensed; see the included notices.
