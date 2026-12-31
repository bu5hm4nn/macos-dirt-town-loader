# Dirt Town mod loader for Apple Silicon

Build native macOS plugins using the Windows **MLApi v5** SDK. A compatible plugin can share its C++ source and `mod.toml` with Windows. A Windows DLL itself will not run on macOS.

**v4.1.8-rc.1** targets [veilednet 4.1.8](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.8) and [Community Loader 4.0.12](https://github.com/Fabinext/DirtTownCommunityLoader/releases/tag/v4.0.12). The number identifies the Windows reference, **not full feature parity**. The runtime requires native Steam Dirt Town **0.2.0**, build **`8bc760ee0dcf`** (Steam 27535554). Single-player only. The launcher refuses an unrecognized game UUID.

| Goal | Start here |
| --- | --- |
| Run the examples | [Runtime setup and removal](docs/RELEASE.md) · [GitHub releases](https://github.com/bu5hm4nn/macos-dirt-town-loader/releases) |
| Port or write a mod | [SDK quickstart](docs/SDK.md) · [Machine Info source](examples/machine_info/machine_info.cpp) |
| Build a Mac plugin without a Mac | [GitHub Actions guide for authors and testers](docs/GITHUB_ACTIONS.md) · [Workflow template](.github/workflows/build-mac-mod.yml) |
| Build from source or contribute | [Build, test and package](SETUP.md) · [Shared upstream sources and platform adapters](docs/SOURCE_PORT.md) |

See the [changelog](CHANGELOG.md) and [Windows parity plan and final test checklist](docs/PARITY_PLAN.md).

## What works

| Surface | Evidence and limits |
| --- | --- |
| Tick and frame | Live `ML_TICK` after a host site step and `ML_FRAME` inside Dear ImGui. Menu sites can tick. Frames without a fresh step receive site `0`. |
| Offline session | `Session` and `Simulator` verified on foot and in a dozer and hauler on Flower Hill. Frames without a fresh site report unknown authority. No multiplayer owner detection. |
| Vehicle and HUD | Live `Controlled`, `MachineName`, `PlayerPos`, keyboard shortcuts, paper cards, toasts, game fonts and ImGui. [Telemetry](examples/telemetry/telemetry.cpp) also uses optional read-only [Fleet queries](docs/fleet.md). |
| Configuration | `Setting`, `SetSetting`, `KeyName`, `KeyHeld`, `KeyPressed`, per-mod INIs and explicit dependency ordering. [DrRak72’s Mod Settings](upstream/mod-settings/PROVENANCE.md) opened and changed a binding in-game using its original sources and a private compatibility shim. |
| Timing | Native [DTMBindStatsV1](include/dtm_stats.h) reports frame and tick pacing; optional Telemetry shows both rates. |
| Draw items | Opt-in `ML_DRAW_ITEM` (`draw_item`) verified in the native menu and on Flower Hill alongside camera and cab callbacks. See [event availability](docs/macloader.md#event-availability-versus-the-windows-sdk). |
| Camera and cab | Live `ML_CAMERA` and paired `ML_CAB_SCREEN` events on the pinned build. Declare `camera` or `cab_screen` to opt in. Native shared calls tested with pass-through wrappers. |
| [Developer hot reload](docs/SDK.md#developer-hot-reload) | Two live dylib swaps at the main menu, including `MLUnload`, settings persistence and an unchanged Windows Hello example. Disabled by default. Hooks require restart. |
| Provider-only features | Four remaining SDK events and Luau registration lifetimes have fixture coverage. [Water tools](docs/macloader.md#water-tools-for-developers-opt-in-not-packaged) were verified on Flower Hill using a separate diagnostic VM, not the packaged runtime. |
| [Loose data overrides](docs/SDK.md#windows-loose-data-packages) | Selected `override/` files, data-only folders and mixed mods. A live menu test opened a private pack containing the selected marker; the stock pack remained unchanged. |
| [Packages](docs/RELEASE.md#zip-packages-and-profile-content) | Selected data ZIPs, packaged sites and format-2 wrappers. Profile installation is explicit. Tested with disposable profiles, not live game content. |
| [Developer tools](docs/SDK.md#developer-tools) | Single-package `test mod` setting and read-only machine inspector. Fixture coverage, no raw memory viewer. |
| [Windows text edits](docs/SDK.md#windows-text-edits) | `[[site_edit]]` uses the Windows edit loop. Tested with ordered overrides and an offline round trip on the public game pack. Not yet verified in gameplay. |
| [F10 Spawner](docs/RELEASE.md#f10-spawner) | On foot in single player: Bring to me, At the station, Send back and Relocate. Earlier builds verified K8 delivery, return and relocation in-game. Paid nearby placement and dynamic excavator placement have fixture coverage only. |
| Not available in the runtime | Permanent Remove, seated orders, arbitrary Windows `HookCall`, Win32 calls, extended game Luau, multiplayer authority, automatic code loading from ZIPs, profile-wide auto-installation and vehicle driving controls. |

Native plugins run with your account's permissions. Load only code you trust. This project is unofficial and is not affiliated with the game’s publisher.

## How it fits together

The Mac build compiles veilednet's TOML parser, settings and hotkey logic, event dispatch and render wrappers. The source runtime also compiles the original F10 catalog and spawner sheet with Mac-specific adapters. It is still a partial source port. The launcher checks the game build and paired source host, then starts the native game. The [Follow Your Feet v0.13.0 host](https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-/tree/cef1545088307da676145b22593a00eaa743406b) supplies game integration. A single guest bridge translates its callbacks into MLApi. Your mod does **not** need the host SDK. The native loader only loads plugins named in the launch options.

[MIT license](LICENSE). Third-party notices: [veilednet](upstream/LICENSE), [Fabinext](upstream/community/LICENSE), [Follow Your Feet](src/fyf/LICENSE), [DrRak72](upstream/mod-settings/LICENSE) and [setting parser](upstream/mod-settings/third_party/veil-sdk/LICENSE). Runtime archives also include the bundled Dear ImGui license.
