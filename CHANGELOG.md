# Changelog

The base version follows [veilednet’s Windows loader](https://github.com/veilednet/DirtTownModLoader/blob/v4.1.8/CHANGELOG.md). The `-rc.N` suffix counts macOS candidates. Matching version numbers do not imply matching game builds or features. The macOS entries below describe this project; the Windows comparison is reference history, not a list of older Mac releases.

## Unreleased

## 4.1.8-rc.1 — macOS developer preview

**Requires:** the same public Mac build `8bc760ee0dcf`. Verified that all three upstream SDK headers, Hello source and manifest, and MIT license are identical to the 4.1.8 Git blobs. MLApi stays at v5.

- Ported veilednet’s ZIP reader and package root discovery for explicitly selected data IDs. Stored and Deflate packages, CRC checks, nested roots, folder precedence and cache reuse passed fixtures. Native plugins still require manual extraction.
- Added explicit `--install-content` for sites and format-2 wrappers. Disposable profiles verified new installs, hash-checked updates, retained local files and refusal of Workshop metadata. No automatic profile writes, orphan deletion or live install test.
- Added the original developer `test mod` option and a read-only Ctrl+F6 machine inspector with copied position, direction and distance data. Tested with fixtures, not a raw memory inspector.
- Ported veilednet’s `[[site_edit]]` parsing and text edit loop, including machine replacement labels. Ordered edits to winning overrides and original entries passed fixtures. An offline append to the stock dozer entry was read back from the private pack; the installed pack's SHA-256 stayed unchanged. Not yet verified in gameplay.
- Reused the unchanged Machine Info binary from Actions run 52181200678 (4.1.7-rc.2 SDK) in the 4.1.8-rc.1 test host. It reported walker and vehicle states and preserved a custom INI binding. This is not a guarantee for other plugins.
- Combined the on-foot F10 actions with the render bridge in `make macloader-source` and the runtime ZIP. The normal build enables confirmed orders and depot returns. A separate preview is explicitly labeled, and packaging rejects the minimal or preview bridge. Previous live checks were on individual builds, not the combined ZIP.
- Relocate now matches live vehicle instances against the station catalog rather than hiding models without a size profile. Fixtures cover `excavator_2`, separate bucket exclusion, Workshop vehicles, roster changes and game clearance refusal. Live excavator placement remains unverified.
- Fixed the F10 window jumping to the center on Relocate, Send back and review. All actions now use the same veilednet Spawner sheet. ImGui tests check window identity, position and size across transitions.
- Switched all launchers to veilednet’s TOML parser, manifest inspection and default conversion. Reused the INI cache, fallback rules, modifier matching and feature options while retaining atomic Mac writes and path checks. The F10 order catalog draws veilednet’s `Sheet` with copied station data and explicit review before any order. ImGui fixtures cover row clicks, stock folds, category changes and confirmation.
- Started compiling pinned veilednet v4.1.8 loader code directly on macOS: native event dispatch, subscription and fault handling, render wrappers, key parsing and labels, setting-name normalization, and the F10 catalog and category rules. Four alternative hotkeys now work. The original MLApi v5 headers are unchanged. The refactored draw path passed a live menu check; in-site camera/cab verification below predates the refactor.
- Added the Windows `extended luau` opt-in (default off) and a VM-independent environment installer for cooperating hosts. Both SDKs passed separate step/render/cab fixtures with collision checks, preserved machine globals, key queries and logging. Rechecked the private diagnostic against live menu data. No supported game-owned VM registration point is available on the pinned build.
- Implemented all 26 `MLLuau` entries for the separate Luau 0.751 test VM. The same Windows-style plugin ran against both SDKs; its registered functions and read-only machine queries passed live menu and Flower Hill checks, including on-foot, dozer and hauler transitions. This does not expose plugin functions to the game's own VM. Registration is owner-scoped even when hot reload is off.
- Aligned F10 with veilednet's on-foot delivery modes. Mod-first vehicle, attachment and trailer categories use the station catalog and `[[spawner_trailer]]` grouping. Bring to me buys a new machine; the previous free move is now Relocate. Verified Send back on Flower Hill: returning the selected K8 reduced the owned vehicle list from two to one. Paid nearby placement has fixture coverage pending gameplay tests. No permanent removal or seated orders.
- Added a read-only Station tab to the F10 diagnostic. Verified the live catalog and Flower Hill delivery quotes for the JK Equipment K8 and single drum roller. The separate order diagnostic delivered a JK Equipment K8 on Flower Hill and charged $200. Fixed existing-machine lookup for delivered names and added a K8 footprint. K8 relocation verified live. Send back now lists owned on-site instances separately with slot and distance; tests reject replaced selections without falling back to another copy. Repricing and provider-backed removal have fixture coverage only.
- Added `make placement-test` for Relocate and station previews. Live placement verified on Flower Hill. Replaced the initial macOS popup with a game-frame ImGui panel, keyboard navigation and specific refusal messages. Verified keyboard placement live. The revised clipboard uses the SDK's paper style, readable names, machine distances and single-click actions. Mouse activation verified live. Verified the close-placement search live with a dozer and hauler. Fixture tests cover drag-off cancellation, silent close after success, blocked terrain and nearby machines. No new orders, purchases or removals.
- Added explicitly selected Windows-style loose data overrides with the pinned host's pack builder. Verified a new marker in the live menu's temporary pack, exclusion of an unselected marker and an unchanged stock pack. Mixed manifests and conflict order have fixture coverage. Profile installation is separate.
- Added opt-in `ML_DRAW_ITEM` on the verified build. Live menu and Flower Hill tests confirmed delivery alongside camera and cab callbacks; fixtures cover ordering, forwarding and partial setup. The five events activated by the two Windows reference source trees now have native sources. Four other SDK events remain dispatcher-only.
- Added callback-scoped offline `Session` and `Simulator` on the verified native build. Verified the menu and Flower Hill live (walker → dozer → walker → hauler → walker). Across 6,000 ticks and 8,992 frames, all 3,052 frames without a fresh site withheld authority, with zero mismatches overall. Fixtures also cover non-members and authority refusals. No multiplayer owner inference.
- Added opt-in native plugin hot reload with the Windows developer flags, `MLUnload`, subscription cleanup and settings persistence. Two live main-menu replacements passed. Tests cover attach/detach order, disabled modes, invalid replacements, hook pinning and retaining old Luau closures with a cooperative provider. This does not reload running scripts or loader packages.
- Added native frame and tick pacing over 60 samples, with pause and site-change resets. Telemetry can show FPS and simulation rate. Extended Luau providers can register the same six fields as `loader.stats()`.
- Added cooperative camera and cab-screen call chaining. Tests cover two hooks around the camera event, before/after cab events, return propagation and target rejection. The opt-in native bindings passed a live single-player dozer test with no ordering mismatches. This does not enable Windows code patches or establish TrackIR compatibility.
- Added provider-backed water reads and volume edits, with queued depths, loading limits and single-player gating. Tested the loader's actual callbacks from a sandboxed standalone Luau 0.751 VM on Apple Silicon against a simulated grid. The opt-in `make water-menu` developer build uses a separate sandboxed VM. Live tests on Flower Hill verified depth readings, adding water and removing locally available water. The packaged runtime does not include this tool, a water writer or extended Luau.
- Added a manual GitHub Actions workflow and handoff guide for building Apple Silicon plugin ZIPs with checksums from a Windows developer’s repository.

## 4.1.7-rc.2 — macOS developer preview

**Requires:** Apple Silicon, native Steam Dirt Town 0.2.0 `8bc760ee0dcf` (Steam 27535554), single player. **SDK:** MLApi v5, unchanged.

### Fixed on macOS

- Mod Settings no longer closes immediately when a render frame falls between simulation steps. The compatibility shim keeps a short-lived UI identity without passing stale game pointers to other plugins.
- Machine Info’s shortcut can be changed through Mod Settings. In live gameplay, Apply updated the HUD and saved the new value in `mod_configs/machine_info.ini`.

### Added on macOS

- Separate runtime and SDK downloads. The runtime includes a Steam launch-line helper, Machine Info, Mod Settings and optional read-only Telemetry. The SDK includes both Windows header sets, build helpers and two shared-source examples.
- The source-built Follow Your Feet v0.13.0 bridge provides post-step and ImGui frame callbacks, position and machine queries, mouse release, and the game’s Roboto and Courier Prime font roles. Menu sites can also tick.
- Windows-style manifests support explicitly selected dependencies, required files, scalar defaults and help text. The loader creates INIs, preserves comments and reads edits without restarting.
- Versioning now tracks the Windows reference release. The earlier local `0.2.0-rc.1` was a test build, not a separate Windows compatibility target.

### Tested and limited

- Live on `8bc760ee0dcf`: walking and vehicle transitions, position, telemetry, projected marker, and changing a key binding in DrRak72’s Mod Settings 1.3.1. Both reference SDK examples also run in macOS test hosts.
- Only `ML_TICK` and `ML_FRAME` have live game sources. Seven other event types have dispatcher tests only. No live F10 spawner, extended Luau, multiplayer authority, `HookCall`, data overrides or hot unloading. Staging4 and staging5 are not supported.
- Upgrade: keep your `mod_configs/` files, extract into a new directory and regenerate the Steam launch line. The packaged Mod Settings shortcut is **Ctrl+Shift+O** (letter O).

## Windows 4.1.x reference history

| Windows release | Upstream change relevant to modders | macOS status in this candidate |
| --- | --- | --- |
| [4.1.8](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.8) | Camera/cab hook sharing, `loader.stats()` and standing water functions. | Native timing and shared camera/cab calls verified live. Luau/water tested only at the provider boundary. |
| [4.1.7](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.7) | Added staging5 `d92831bb5c11`; updated mouse capture, deliveries, events, Luau and data handling. SDK v5 unchanged. | Same SDK declarations. No staging5 engine support. |
| [4.1.6](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.6) | Fixed `world.move` after removing a machine and logged failed moves. | Sparse-slot and failure tests with a synthetic provider only. |
| [4.1.5](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.5) | Added staging5 `b9b1e6c63227`; fixed on-foot `PlayerPos` without F10 or Luau. | Walker position verified on the public build only. |
| [4.1.4](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.4) | Fixed F10 delivery fallback from a seat. | No live F10 backend. |
| [4.1.3](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.3) | Added staging4 `778e4f870e24`. | No staging4 engine support. |
| [4.1.2](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.2) | Added staging4 `c0b48cb517ec`, corrected walker position and increased subscriptions to 32 per event. | Same subscription limit; on-foot queries tested on the public build. |
| [4.1.1](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.1) | Restored the F10 default on clean installs. | Not applicable without the spawner. |
| [4.1.0](https://github.com/veilednet/DirtTownModLoader/releases/tag/v4.1.0) | Added game build `8bc760ee0dcf` and updated machine lists and delivery rules. | This is the verified Mac game build, not a claim of delivery support. |
