#pragma once
#include "dtm_fleet.h"
// Optional cooperative host interface, not part of the Windows plugin SDK.
#ifdef __cplusplus
extern "C" {
#endif
typedef void (*DTMSiteCallback)(uintptr_t);
typedef struct DTMBridge {
    // Only advertise events the host can emit with the upstream semantics.
    int tick, frame;
    int (*imgui)(MLImGui*);
} DTMBridge;
const DTMBridge* DTMHostV1(void); // provided by a cooperating executable
// Optional site access independent of the UI, spawner, Luau and Fleet extensions.
// Return the seated machine or on-foot walker position. Zero means unavailable.
typedef int (*DTMPlayerPosFn)(uintptr_t site, double xyz[3]);
int DTMHostPlayerPos(uintptr_t site, double xyz[3]);
// Independent, optional cooperative backend. Does not change DTMBridge layout.
const DTMFleetV1* DTMHostFleet(uint32_t version);
const DTMFleetV1* DTMGetFleetApi(uint32_t version);
void DTMTick(uintptr_t site);
void DTMFrame(uintptr_t site);
#ifdef __cplusplus
}
#endif
