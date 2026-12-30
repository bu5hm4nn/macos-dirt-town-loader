#pragma once
#include "modloader.h"
#include "water.h"
#ifdef __cplusplus
extern "C" {
#endif
// Optional cooperative backend. Identifiers are nonzero and never reused within
// a world generation. Callbacks run on the main thread. The backend owns game
// validation (costs, capacity, placement, mouse capture and simulator authority).
typedef struct DTMWorldV1 {
    uint32_t version, size;
    uint64_t (*generation)(void); // zero outside a site, changes on site load
    uint32_t (*slots)(void);      // includes holes
    uint64_t (*machine)(uint32_t slot); // zero for an empty slot
    const char* (*name)(uint64_t machine);
    int (*canChange)(uint64_t machine); // exactly 1 grants permission; 0 argument asks about deliveries
    int (*move)(uint64_t machine, double x, double z, double yawDegrees);
    int (*bring)(uint64_t machine);
    int (*sendBack)(uint64_t machine);
    uint32_t (*catalogSize)(void);
    const char* (*catalogName)(uint32_t index);
    int (*deliver)(const char* model);
    void (*menuOpen)(int open);
    const MLLuau* luau;
    int (*registerFunction)(const char* mod, const char* lib, const char* name, int (*fn)(void*));
    // Optional tail; older providers stop before this member.
    const DTMWaterV1* water;
    // Optional reload capability. Remove this owner's functions from future
    // script environments only. Existing closures keep the old code image.
    // Leave null unless registration is owner-scoped and retirement is atomic.
    void (*retireFunctions)(const char* mod);
    // Optional. Must validate ownership, occupants, attachments and depot
    // semantics itself. Never substitute sendBack or direct slot deletion.
    int (*removeMachine)(uint64_t machine);
} DTMWorldV1;
const DTMWorldV1* DTMHostWorld(uint32_t version);
// Optional host frontends use the same validated, deferred actions as F10.
enum DTMWorldAction { DTM_BRING = 1, DTM_SEND_BACK = 2, DTM_DELIVER = 3, DTM_REMOVE = 4 };
int DTMWorldRequest(int action, uint64_t generation, uint64_t machine, const char* model);
// Call on the main thread once per frame at a safe point for game mutations.
void DTMWorldFlush(void);
#ifdef __cplusplus
}
#endif
