# Fleet API v1 — proposal for review, not a game implementation

Keep ordinary plugin calls on veilednet's MLApi v5: logging, settings, keys, frame/UI, mouse ownership, player position and session information. Keep route planning, dispatch decisions and persistence in the plugin. For game-specific operations not covered by MLApi, use the optional C table in `include/dtm_fleet.h`. No Windows game address, object layout or instruction encoding is part of the interface. V1 is provisional until the mod author confirms the required semantics.

## Connecting a backend

`DTMFleetBind()` looks up `DTMGetFleetApi(version)`. An unmodified Windows loader does not have this export. The Windows author can instead use `DTMFleetQuery(myGetter)` with an adapter in their own build. On macOS the loader queries a cooperative host's `DTMHostFleet(version)` once before plugin initialization. The stock game does not provide it. No provider, wrong version or short table returns null. A valid provider must keep the immutable table alive for the process. Any unsupported operation is null. A present function returns 1 on success, 0 on failure; ignore output parameters on failure. No exceptions across this boundary.

```cpp
#include "dtm_fleet.h"
static const DTMFleetV1* fleet;
static void step(uintptr_t site, double dt, void*) {
    DTMVehicle vehicle = 0;
    DTMVehicleState snapshot{};
    if (!fleet->Controlled(site, &vehicle) || !fleet->Read(site, vehicle, &snapshot)) return;
    if (snapshot.valid & DTM_SPEED) { /* speed_mps is usable, including zero */ }
}
static bool init() {
    fleet = DTMFleetBind();
    return fleet && fleet->Controlled && fleet->Read && fleet->OnDriveStep &&
           fleet->OnDriveStep("my_mod", step, nullptr);
}
```

## Proposed semantics to confirm with Fabi

| Need | API | Contract |
| --- | --- | --- |
| Simulation input | `OnDriveStep` | Register during initialization. Main simulation thread, once before control consumption, positive simulation seconds. No timer, frame or generic tick fallback. |
| Fleet | `Count`, `At`, `Controlled` | Stable enumeration within one callback, zero-based indices. Vehicle IDs are not pointers or MLApi machine arguments. Invalidate on despawn and site changes. On foot means no controlled vehicle. |
| State | `Read` | Caller-owned snapshot; check `valid`. Y up, positions in metres, unit forward vector, signed forward speed in m/s, absolute bucket edge position, fill in [0,1]. |
| Terrain | `Surface` | World X/Z in metres, optional height and compaction [0,1]. |
| Route editor | `Project`, `PickGround` | Only during ML_FRAME. ImGui logical coordinates from viewport top left. Failed projection or missed ground is a failure, not a zero position. |
| Controls | `Drive` | Only inside the drive callback. Masked, one-step request. Signed [-1,1] axes (positive forward/right/raise/curl/tip), brake [0,1], booleans 0/1. Reject the entire request on invalid values, unsupported channels, stale IDs, conflicting ownership, manual override or unknown authority. Initially single-player only. No implicit engine start or persistence. |

Never retain a site value beyond its callback. The author should confirm whether the two reported Windows hooks require distinct phases, whether the UI needs a separate map transform, and which state, tool axes, input priorities or machine categories are missing. Windows timers, paths and keyboard APIs outside MLApi also need an inventory. Signatures or pseudocode describing inputs, outputs, units, timing and failure behavior are enough for interface review; do not send private source, address tables or the DLL.

## Verification

`make test` in the sibling `autodump-macos` probe checks missing and partial providers, short tables, unsupported versions and a synthetic read-only sample with a valid zero speed. It does not test real driving, game timing, multiplayer, the Windows binding, or AutoDump. These operations remain unavailable in stock Dirt Town until a real backend is supplied.
