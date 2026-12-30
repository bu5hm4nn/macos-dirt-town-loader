# Native bridge notes

The supported configuration is built by `make macloader-source` ([instructions](../SETUP.md)). It uses the [Follow Your Feet v0.13.0](https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-/tree/cef1545088307da676145b22593a00eaa743406b) engine host and bundled Dear ImGui, with a font resolver and no development command watcher. Its MIT notice is in [src/fyf/LICENSE](../src/fyf/LICENSE).

## Runtime contract

- The launcher verifies the paired host SHA-256, native game UUID `CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB` and selected manifests. `--check` exits before executing them. Checks are not a sandbox or proof of trust.
- The host's private `macloader/mods/` must contain only `dtm_bridge/dtm_bridge.dylib`. The bridge opens the MLApi loader, which starts named plugins from the separate `mods/` folder. This makes `MLBind()` available without changing the Windows plugin sources. Do not combine with another host or launch wrapper.
- `ML_TICK` follows the site step, including menu simulation. `ML_FRAME` runs in ImGui `EndFramePre`. The frame's site is `0` unless a matching fresh step was observed. Never retain a game object beyond the callback. [Mod Settings](../upstream/mod-settings/PROVENANCE.md) uses a private, UI-only identity adapter to bridge short rendering gaps.
- The host's ImGui allocator and context are available only in the frame callback. The font helper resolves the three Roboto and two Courier Prime roles. A missing role falls back to the current font. `FreeMouse` combines per-mod requests; balance every request with a release.
- The default provider does not implement F10, world mutation or Luau. `include/adapter.h`, `include/world.h` and the synthetic fixtures are **provider development** interfaces, not plugin capabilities. Four additional events have dispatcher tests only. Unknown simulator authority stays unknown. Do not use a dummy provider in Steam.

## Event availability versus the Windows SDK

The Windows SDK names nine events. The [veilednet 4.1.8](https://github.com/veilednet/DirtTownModLoader/blob/74168ad315377d7d550027cfbc04e2166ef5eed4/src/kit.cpp) and [Community 4.0.12](https://github.com/Fabinext/DirtTownCommunityLoader/blob/v4.0.12/src/kit.cpp) source trees mark five available: `tick`, `frame`, `draw_item`, `camera`, `cab_screen`. The other four (`physics_step`, `machine_panel`, `trailer_item`, `trailer_mask`) have dispatchers but no activation in those sources. The native bridge refuses those subscriptions too. This is a source comparison, not a Windows binary test.

`draw_item` is independent of camera and cab. The pinned Mac implementation checks the entire item-preparation routine before registering its three mutually exclusive paths with the host. A partial registration forwards the original calls without delivering events. The render diagnostic samples one transform per 1,024 callbacks and checks the axis and position components for finite values. On Flower Hill, between the reports at frames 9,600 and 27,300, the diagnostic counted 9,759,995 draw callbacks, 17,700 camera callbacks and 9,923 cab pairs. All 9,531 sampled transforms had finite components, with no camera or cab ordering mismatches. This does not verify arbitrary writes or object layouts.

## 4.1.8 provider extensions

`MLApi` and the Windows SDK headers are unchanged. The optional `DTMEngineAdapter` tail can supply `cameraCall` and `cabCall` with exact provider-defined site/target IDs and an existing event wrapper. Only advertise the matching `extraEvents` bit with the correct native signature and lifetime. Invoke the matching `sink->sharedHead` after registration instead of calling the wrapper directly. During initialization `HookCall` can chain around these two slots only. A plugin calling its saved original reaches the previous hook, then the provider's event wrapper and game callback. The source bridge uses the native host's game-specific interception service for the two verified render routines. The launcher requests only events declared by selected mods; the bridge validates both call targets and both entry signatures before installing either. Unknown builds do not activate them. The diagnostic builds separately via `bash tools/render-test.sh` after `make macloader-source` and is not included in the ZIP.

**Live test:** in Flower Hill on build `8bc760ee0dcf`, the diagnostic forwarded the original calls while the tester rotated the camera and switched into and out of a stock dozer cab. At 14,700 rendered frames it had counted 11,479 camera callbacks and 9,563 matched before/after cab pairs with zero ordering mismatches. Cab draws also occurred outside the cab view. This verifies event and shared-call delivery in the diagnostic build, not TrackIR or arbitrary Windows binaries.

`DTMWorldV1` optionally points to a `DTMWaterV1`. Its `read` includes pending edits, its writer must report success and enforce the game's own limits, and `singlePlayer` must explicitly return 1 to permit writes. The loader caps radius at 12 metres and added depth at 100 metres, keeps at most 64 requests during the first three seconds, discards them on site or authority changes and reserves half of the 131072-entry writer budget. The provider must call `DTMWorldFlush` at a safe point and enforce script execution permissions. The shipped host has neither an extended Luau runtime nor a water grid. Tests use synthetic providers and are not live world tests.

`DTMReadStatsV1` measures the last 60 frame and tick timestamps independently. Rates, average gaps and maximum gaps are zero before the second observation and after a gap longer than one second. A site change resets the tick window. Luau providers with the required stack methods also register `loader.stats()`.

## Cooperative Luau environment setup

The Windows setting `extended luau = true` in `mod_configs/mod_loader.ini` is read at startup. Missing, disabled or unreadable settings leave `MLApi.luau` null and registration unavailable. This switch **requires a cooperating VM owner**. The shipping game exports no public Luau registration point, and the pinned macOS source host offers no script-state callback. Enabling the switch alone does not extend Dirt Town's own machine scripts. No changes are made to installed mods or their sandbox.

For provider authors, `src/luau-bindings.hpp` and `src/luau-read.hpp` use the unchanged SDK stack table, not a particular Luau library. See `tests/script-environments.cpp` and `tests/luau-host.cpp`:

1. Supply a permanent, complete `MLLuau` table for your own VM in `DTMWorldV1`. Use `dtm::vm::add` and `retire` for registration. Call `registerReadServices(api)` only when the loader exposes the enabled table. Keep registration and environment creation on the same thread.
2. Only for a trusted environment the owner is creating, pass its writable globals table at a positive stack index to `installEnvironment`. The installer rejects name collisions before publishing tables. Use `Access::disabled` for untrusted scripts. `Access::queries` omits `world.move` and water writers, **not** arbitrary plugin-defined side effects. Keep authority and script permissions in the provider. The optional `Access::worldEdits` profile is for providers explicitly supporting mutations.
3. The owner freezes the environment and controls script budgets and lifecycle. Supply a `dtm::vm::Scope` with copied observations for the duration of a call. Do not retain VM state or game pointers across callbacks. Never use the standalone VM's bindings on a foreign state.

`make test-luau` exercises three separate sandboxed Luau 0.751 environments with fixture `start`, `step`, `render` and `cab` calls. It checks state isolation, the cab `fresh` flag, collisions, preserved machine globals, key queries, logging and blocked writes. These are host-driven tests, **not** evidence of script dispatch in the game. The live diagnostic below uses a separate sandbox, not these three fixtures.

## Read-only Luau diagnostic (not packaged)

With the pinned host and Luau checkouts from `SETUP.md`, `make luau-probe` builds `build/luau-test/` separately. It does not launch Steam. On first build it creates the diagnostic's own `mod_configs/mod_loader.ini` with `extended luau = true`; existing settings are preserved. This test bridge embeds its own sandboxed Luau 0.751 VM and a fixed diagnostic chunk, not a loader for Workshop scripts. Launch with both `telemetry` and `sdk_check` selected. Every 120 site steps with a controlled machine, the chunk calls `loader.stats()`, `terrain.height(x,z)`, `terrain.water(x,z)`, player and session queries, `world.machines()`, `world.find()` and `world.nearest()`. It checks a Windows-style plugin's registered functions, catches a deliberate plugin error and verifies a frozen library. A live menu test identified the controlled truck and nine machines. On Flower Hill, the first 26 gameplay samples reported 14 machines each and tracked walker → dozer → walker → hauler → walker. All 26 passed the plugin and lookup assertions and reported player 0, simulator 0 and local simulation for the controlled machine. These observations do not test multiplayer. It checks that an off-grid query returns nil and exposes no water edit functions. No water writer or world commands are provided. See `build/luau-test/macloader/macloader.log` for results. The native depth reader is restricted to the verified CF5E3BC2 image and requires the expected entry and diagnostic call signatures. On Flower Hill (`8bc760ee0dcf`) the live probe recorded dry ground, five consecutive positive depths (0.83195–1.35584 m), then dry ground again. Ground height plus depth stayed within 0.001 m of −0.762 m across the five wet samples at logged precision. This checks internal consistency, not absolute accuracy or write support.

```sh
base="$PWD/build/luau-test"
"$base/dtm-source" --macloader "$base/source-host/libdtmodloader.dylib" --root "$base" --windows-manifest telemetry sdk_check
```

`src/luau-vm.hpp` implements the 26 `MLLuau` entries for the pinned private VM only. `src/luau-read.hpp` uses copied positions, names and authority readings scoped to one script call; there are no persistent game pointers. A plugin registers functions under its own ID during initialization. Library entries are snapshotted for each VM, so a replacement affects future environments only. This is not a connection to Dirt Town's own machine scripts or a general script-file loader.

## Water tools for developers (opt-in, not packaged)

With the same pinned checkouts, run `make water-menu`. With Steam running, launch from the repository root:

```sh
base="$PWD/build/water-menu"
"$base/dtm-source" --macloader "$base/source-host/libdtmodloader.dylib" --root "$base" --windows-manifest telemetry
```

**Back up saves first. Changes autosave.** On foot in local single player, press Ctrl+Shift+Y to open or close the menu. Choose 1–50,000 litres and a 1–5 m radius, then click Add or Remove. The disc follows your feet and clips to map edges. Add raises depth uniformly by at most 1 m per click. Remove draws down wet cells until the specified volume is reached or the area runs dry. The panel reports immediate readback, not how much will remain after flow. Removing the same volume later is not an undo.

There is no map or save-slot allowlist. The diagnostic requires the verified game build, a valid terrain grid and local gameplay. It runs a fixed chunk in a private VM, not Workshop scripts. Live evidence so far is limited to Flower Hill. After a one-cell round trip and a 200 L addition, the menu recorded six 10,000 L additions and 14 removals using a 2 m radius. All 20 immediate readbacks agreed with the requested or locally available volume within tolerance. Other map sizes have fixture coverage only.

## Existing-machine placement diagnostic (not packaged)

`make placement-test` prepares `build/placement-test/`. Use the same launch command as Water tools with `base="$PWD/build/placement-test"`. Back up saves; placement can autosave. On foot in single player, face a clear, flat area, press F10 or Ctrl+Shift+F, and select an existing stock dozer, large loader or hauler → Bring to me. Placement follows the walker, not the camera. It checks up to 45 nearby positions, nearest first, with an estimated 1.65 m gap to the closest end on clear ground. The dozer blade and loader bucket face away; the hauler cab faces the walker. Footprints are conservative estimates for stock machines, not live collision shapes. Terrain, map bounds and nearby machine positions are checked, but not trees, rocks, buildings, water, cargo or attachments. Pick an idle, unattached machine and a clear area.

The menu draws inside the game's ImGui frame using the SDK's paper sheet and game fonts. Use Up/Down to select, Enter to bring, or Escape to cancel. **A single click anywhere on a row requests placement immediately.** Drag off the row before releasing to cancel. The distance shown is horizontal distance from the walker to the machine, not the placement distance. The panel closes silently after the host accepts placement and stays open with a reason on refusal. The keyboard handler queues only a short-lived input. The next simulation step rechecks the selection, single-player status, terrain and nearby machines. Next-step diagnostics log the distance from the target without retaining a machine pointer. In the first Flower Hill test, one placement was refused without a specific reason and a second moved a dozer from 21.23 m to 0.05 m from the target. That test used the superseded macOS popup. Keyboard activation in the in-game panel then placed a hauler and large loader within 0.04 m of their targets. Single-click activation was verified live with the large loader. The shorter placement search was verified on Flower Hill: the dozer was placed 4 m ahead and the hauler 3.55 m ahead with a 3 m lateral offset. Next-step position errors were 0.05 m and 0.07 m, respectively. This is a placement test, not a catalog, purchase, delivery, return or removal service.

### F10 station preview

The same diagnostic offers **Bring to me** and **Station** tabs. Use Left/Right to switch, Up/Down to select, Enter or a row click to review an item, Escape to go back and F10 to close. Station is a **read-only preview** in `make placement-test`. It fetches the native catalog on opening and checks the selected item's current delivery fee, vehicle count and refusal reason on the simulation thread. The fee is for an additional delivery, not a resale value. Bring to me still moves an existing machine and can autosave.

The preview requires the pinned executable and matching catalog and query signatures. The menu simulation and Flower Hill returned 44 eligible rows in the test installation; installed mods affect that count. At 4 of 20 vehicles, both JK Equipment K8 (`jk_k8`) and the single drum roller (`compactor`) returned a $200 delivery quote without a refusal. This verifies preview data, not a charge or delivery. Native purchases are compiled out of this build. A mock station tests explicit confirmation, stale entries, price changes, rejected orders and one-use authorization. The optional `DTMWorldV1` removal callback is fixture-only. No native ownership edits, send-back or removal service are enabled.

### Paid-order diagnostic (not packaged)

`make station-orders` builds a separate `build/station-orders/` runtime. Use the same launch command with that base path. **Back up the save first.** A row click or Enter only requests a quote. To order one additional machine, explicitly click **Confirm order** or press **Y** after reviewing the fee. The quote expires after 15 seconds. The game controls delivery and accounting; orders can spend in-game funds and autosave. The diagnostic logs the returned slot, machine name and next-step vehicle count. The quote is not proof of a debit or ownership: check the game balance and station board. Do not retry an uncertain order before checking.

## Test evidence

On native game `8bc760ee0dcf`, live tests confirmed machine and walker transitions, the position HUD, vehicle telemetry, projected marker tracking, and applying a Machine Info shortcut from Mod Settings. The distance-based speed estimate uses elapsed wall time, not simulation velocity. Separate fixtures exercise the upstream Windows examples and the two SDK header sets. Neither those fixtures nor the Windows build job prove multiplayer or other game-build compatibility.
