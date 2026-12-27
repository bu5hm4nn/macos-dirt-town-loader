# Native bridge notes

The supported configuration is built by `make macloader-source` ([instructions](../SETUP.md)). It uses the [Follow Your Feet v0.13.0](https://github.com/follow-your-feet/Dirt-Town-Mod-Loader-macOS-/tree/cef1545088307da676145b22593a00eaa743406b) engine host and bundled Dear ImGui, with a font resolver and no development command watcher. Its MIT notice is in [src/fyf/LICENSE](../src/fyf/LICENSE).

## Runtime contract

- The launcher verifies the paired host SHA-256, native game UUID `CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB` and selected manifests. `--check` exits before executing them. Checks are not a sandbox or proof of trust.
- The host's private `macloader/mods/` must contain only `dtm_bridge/dtm_bridge.dylib`. The bridge opens the MLApi loader, which starts named plugins from the separate `mods/` folder. This makes `MLBind()` available without changing the Windows plugin sources. Do not combine with another host or launch wrapper.
- `ML_TICK` follows the site step, including menu simulation. `ML_FRAME` runs in ImGui `EndFramePre`. The frame's site is `0` unless a matching fresh step was observed. Never retain a game object beyond the callback. [Mod Settings](../upstream/mod-settings/PROVENANCE.md) uses a private, UI-only identity adapter to bridge short rendering gaps.
- The host's ImGui allocator and context are available only in the frame callback. The font helper resolves the three Roboto and two Courier Prime roles. A missing role falls back to the current font. `FreeMouse` combines per-mod requests; balance every request with a release.
- The default provider does not implement F10, world mutation or Luau. `include/adapter.h`, `include/world.h` and the synthetic fixtures are **provider development** interfaces, not plugin capabilities. Dispatch support for seven additional events is tested without live game sources. Unknown simulator authority stays unknown. Do not use a dummy provider in Steam.

## Test evidence

On native game `8bc760ee0dcf`, live tests confirmed machine and walker transitions, the position HUD, vehicle telemetry, projected marker tracking, and applying a Machine Info shortcut from Mod Settings. The distance-based speed estimate uses elapsed wall time, not simulation velocity. Separate fixtures exercise the upstream Windows examples and the two SDK header sets. Neither those fixtures nor the Windows build job prove multiplayer or other game-build compatibility.
