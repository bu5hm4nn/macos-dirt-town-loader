# Optional read-only Fleet extension

Most mods should use [MLApi v5](../include/modloader.h). For additional vehicle or terrain data, `DTMFleetBind()` in [dtm_fleet.h](../include/dtm_fleet.h) returns a versioned table or null. Standard Windows loaders do not provide this extension. Compile a fallback, and check each slot and result before using output.

```cpp
// Inside ML_TICK, with a nonzero site. Resolve the table once at initialization.
DTMVehicle vehicle = 0;
DTMVehicleState state{};
if (fleet && fleet->Controlled && fleet->Read &&
    fleet->Controlled(site, &vehicle) && fleet->Read(site, vehicle, &state) &&
    (state.valid & DTM_POSE)) {
    // state.position and state.forward are usable here.
}
```

| Mac backend slot | Contract |
| --- | --- |
| `Count`, `At` | Non-walker vehicles, zero-based. Tokens expire when the callback returns. Never pass them to MLApi machine functions. |
| `Controlled` | Vehicle only; fails on foot. Use MLApi `Controlled` for walkers. |
| `Read` | Model and pose. X/Y/Z in metres, Y up. Test `valid`; zero is not a missing value. |
| `Surface` | Ground elevation at X/Z if `DTM_HEIGHT` is set. No compaction value. |
| `Project` | `ML_FRAME` only. World point to ImGui viewport coordinates. Check for projection failure and off-screen coordinates. |

`PickGround`, `OnDriveStep` and `Drive` are reserved and null. There is no vehicle control in this runtime. See [telemetry](../examples/telemetry/telemetry.cpp) for optional feature detection and basic ImGui drawing.
