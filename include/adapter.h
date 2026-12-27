#pragma once
#include "bridge.h"
#include "world.h"
#ifdef __cplusplus
extern "C" {
#endif
// Contract for a separately built arm64 provider. Tables and callbacks must
// remain valid for the process lifetime. No game code runs during discovery.
typedef struct DTMEngineSink {
    uint32_t version, size;
    const char* gameID;
    const char* executableUUID;
    void (*tick)(uintptr_t site);
    void (*frame)(uintptr_t site);
    void (*flushWorld)(void);
    // Optional tail: check size before using with an older loader.
    void (*drawItem)(uintptr_t object, uint8_t* item);
    void (*trailerItem)(uintptr_t trailer, uint8_t* item);
    uint64_t (*trailerMask)(uintptr_t trailer, uint32_t body, uint64_t mask);
    void (*physicsStep)(uintptr_t physics);
    void (*machinePanel)(uintptr_t captures);
    void (*cabScreen)(uint8_t* screen, void* a, void* b, int after);
    void (*camera)(uintptr_t camera);
} DTMEngineSink;

typedef struct DTMEngineAdapter {
    uint32_t version, size;
    // Exact UUID of the build this backend understands. No wildcard.
    const char* executableUUID;
    DTMBridge bridge;
    DTMPlayerPosFn playerPos;
    uintptr_t (*controlled)(uintptr_t site);
    int (*machineName)(uintptr_t machine, char* out, int length);
    int (*session)(int* player);
    int (*simulator)(uintptr_t site, uintptr_t machine);
    void (*freeMouse)(const char* mod, int on);
    const DTMWorldV1* world;
    const DTMFleetV1* fleet;
    // Attach event sources only after plugins finish initialization.
    void (*start)(const DTMEngineSink* sink);
    // Optional tail, one bit per additional event (1u << ML_CAMERA etc.).
    // Tick/frame still use bridge. Only set bits for supported data layouts.
    uint32_t extraEvents;
} DTMEngineAdapter;
const DTMEngineAdapter* DTMAdapterQuery(uint32_t version);
#ifdef __cplusplus
}
#endif
