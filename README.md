# Dirt Town macOS loader — arm64 prototype

**[Start here: setup for Windows mod authors and Mac testers](SETUP.md)**

[MIT License](LICENSE) · Includes SDK and example code under the [veilednet notice](upstream/LICENSE) and [Community Loader notice](upstream/community/LICENSE).

Native plugin host for Apple Silicon. **Not an AutoDump port.** The loader runs compiled dylibs in a test executable. No Dirt Town engine adapter exists yet. The stock game does not export the cooperative test interface. A successful `MLBind()` means that a table is present, not that game events work.

## Build and verify

On Apple Silicon with Xcode tools and make. The launcher and test runner are compiled Swift, the loader is Objective-C++, and the example plugin is C++. No Python or downloaded packages are required:

```sh
make test
```

This builds `build/libdtm.dylib`, `build/mods/hello/hello.dylib` and two small executables. Tests use a temporary mods directory, not Steam. Expected rejection cases print launcher errors. `build/host` supplies synthetic callbacks, **not** a game site or a valid ImGui context. `build/plain` has no bridge. Do not use either fixture to run real gameplay mods.

## Optional local smoke test (direct launch may restart under Steam)

Close the game first. With Steam running, from this repo:

```sh
make
./build/dtm --root "$PWD/build" hello
```

This directly starts `~/Library/Application Support/Steam/steamapps/common/Dirt Town/Dirt Town` with a process-local `DYLD_INSERT_LIBRARIES` setting. It does not patch, re-sign or replace the game, change Steam launch options or install files in the game directory. Starting the game can still update normal game/profile files. No save needs to be loaded. Look for a **new** `hello: initialized` line in `build/mods/modloader.log`; expect `engine=0 tick=0 frame=0`. Steam relaunch or macOS library restrictions can prevent loading. If no new lines appear, do not assume success or disable OS protections. Quit and launch normally via Steam to run without this loader.

Native plugins have your account's privileges and can crash the process. Use only locally reviewed binaries. No sandbox, crash isolation or hot unload. The launcher loads only named IDs in order, not everything in `mods/`. Keep `--root` pointed at a dedicated trusted directory; if omitted it defaults to the executable's parent. This argument redirects loader files only; plugin-relative paths still use the game's working directory.

### Steam launch options (tested on macOS with build 8bc760ee0dcf)

Direct launch previously initialized the plugin but Steam restarted the game without it. To test a Steam-managed launch, substitute the absolute build directory in both places below. Preserve any previous launch options before testing:

```text
"/absolute/path/build/dtm" --root "/absolute/path/build" hello --steam-command %command%
```

The native launcher validates the expanded game executable, forwards trailing arguments without shell evaluation, and keeps inherited libraries for that launch. The test fixture exercises argument forwarding, not Steam's macOS `%command%` expansion. Verify both a new log entry and that the **final** game process still maps `libdtm.dylib` and `hello.dylib`. Restore the old launch options to remove the wrapper.

### Native diagnostics

The loader recognizes the arm64 main executable UUID `CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB` as Dirt Town 0.2.0 (`8bc760ee0dcf`), checked against the native run log. Other UUIDs keep both fields empty. This is a build lookup, not an integrity check. `engine` stays zero.

On recognized builds, `hello` adds a click-through AppKit child panel at the top left and requests Apple's Metal performance HUD for that process. The panel is not ImGui. The HUD, if displayed, reports graphics statistics, not simulation ticks. Neither facility provides vehicle information. Remove the Steam wrapper to launch normally. Close the game before rebuilding loaded libraries.

## Porting a plugin

Targets: [veilednet/DirtTownModLoader v4.1.4](https://github.com/veilednet/DirtTownModLoader/tree/755ca042192628cfa3fc0e950d277897b008bcd5) and [Fabinext/DirtTownCommunityLoader v4.0.12](https://github.com/Fabinext/DirtTownCommunityLoader/tree/1e9b15215884f7d28344833bc27bb22cd4f28990). Both use MLApi v5. Define `DTM_COMMUNITY_SDK` to select the Community header in `upstream/community/`. `upstream/modloader.h` and `upstream/LICENSE` are the upstream C SDK and MIT notice. `include/modloader.h` adds macOS `MLBind()` and `ML_MAC_INIT`. Include via `-Iinclude`. See `examples/hello.cpp` and `examples/mod.toml`.

### Zero-edit reference port

`make test` also compiles veilednet's **unchanged** `examples/code_mod/src/hello.cpp` and uses its **unchanged** `examples/code_mod/mod/mod.toml` (vendored as `upstream/hello.cpp` and `upstream/mod.toml`, covered by `upstream/LICENSE`). It separately compiles the corresponding unmodified Community example against the Community header and loads it with that fork's original manifest. The cooperative host verifies initialization, `ML_TICK` registration and the `Ctrl+H` label for both. This does **not** verify the key press, vehicle lookup or HUD inside Dirt Town.

```sh
make build/windows/hello.dylib
```

For this style of plugin, pass `-include include/dtm_windows_entry.hpp` **only** when compiling the C++ file defining `DllMain`. It supplies the minimal types, monotonic clock and process-attach adapter used by the example. There is no module handle, detach notification, Win32 runtime or support for arbitrary Windows headers. Use `--windows-manifest` before the mod IDs for reviewed build-independent ports: this permits an omitted `game` and maps `needs = ["<id>.dll"]` to the required native `<id>.dylib`. Explicit build restrictions are still enforced. Never load a renamed Windows DLL.

### Native entry point

1. Compile from source for macOS arm64; no Windows DLL translation. Replace the Windows process-attach entry point with `ML_MAC_INIT { ... }`. Return 1 on success, 0 to discard subscriptions. Keep initializers synchronous, short and independent of game startup. Never throw across callbacks.
2. Package `mods/<id>/<id>.dylib` plus `mod.toml`. Use `needs = ["<id>.dylib"]`, `game = ["any"]` **only for build-independent code**. The launcher supports one dylib, optional `enabled`, `events` and string `[[setting]]` names/defaults. The native parser reads a TOML subset: one assignment per line, double-quoted JSON-compatible strings, single-line arrays of those strings, booleans, `#` comments and `[[setting]]` with `name`, `default`, optional `help`. Supported metadata: `name`, `version`, `author`, `description`, `loader`. Unknown fields, single-quoted or multiline strings and other tables are rejected. No dependency resolution. Quoted numeric loader requirements `major.minor[.patch]` through 4.1.x are accepted per Community Loader v4.0.12; acceptance does not guarantee engine features. Do not relabel build-specific plugins to force loading.
3. Use `MLBind()` and check each capability. On arm64, `game` points to a Mach-O header, not a PE image. The API table layout is shared at source level, not a promise of Windows binary compatibility. Never use Windows offsets or assumptions about `long`, calling conventions or object layouts.

| MLApi v5 surface | Current behavior |
| --- | --- |
| `ModLoaderApi(1..5)`, `MLBind`, `Log` | Live; returns the v5 table, logs to `mods/modloader.log` |
| `Setting`, `SetSetting` | Declared keys only; flat `mod_configs/<id>.ini`, defaults in memory, atomic writes. Reads hit disk; avoid in hot loops. |
| `Subscribe` | Init only, matching ID and declared event. `ML_TICK` and `ML_FRAME` require a cooperating host; other events return 0. |
| `ImGui` | Only during a bridged frame with a provider. No game context currently. |
| `game_id`, `game_version`, `steam_branch`, `engine` | UUID-based ID and version for known builds; branch empty, engine 0 |
| `Session`, `Simulator` | Unknown authority: reports non-host session with player -1, simulator -1. Not real multiplayer detection. |
| `KeyName` | Formats the first key binding as a Windows-style label; like `Setting`, returns full byte length even when truncated. |
| Key polling, HUD, mouse, site queries, Luau, `HookCall` | Unavailable: zero/null/no-op; toast logged only. No code patching. |

## What AutoDump needs next

See the [proposed optional Fleet API](docs/fleet.md) for a portable interface to game-specific operations beyond MLApi. The API and cooperative provider discovery exist; live engine backends do not.

AutoDump 0.8.0 declares `frame` and its Windows log shows a separate call hook. Ask its author which game operations that hook supplies, which SDK calls are required, and whether route/dispatch logic can be compiled independently of Windows input, rendering and game access. A compatible source header alone cannot provide these operations. No AutoDump code or assets are included.

`include/bridge.h` is a proposed cooperative host contract. A real integration must provide valid site lifetimes and frame timing on the game thread, the matching ImGui context and allocators, and validated game-specific controls and session authority. The synthetic host proves only callback plumbing. Do not substitute a timer or pretend a render callback is a simulation step.
