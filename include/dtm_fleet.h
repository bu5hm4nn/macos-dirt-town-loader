#pragma once
// Proposed optional C ABI, independent of the MLApi v5 table. See docs/fleet.md.
#include "modloader.h"
#ifdef __cplusplus
extern "C" {
#endif

#define DTM_FLEET_VERSION 1u
typedef uint64_t DTMVehicle; // opaque, nonzero, valid only in its current site

typedef struct DTMPoint { double x, y, z; } DTMPoint;

enum DTMField {
    DTM_POSE = 1u << 0, DTM_SPEED = 1u << 1, DTM_ENGINE = 1u << 2,
    DTM_BUCKET_EDGE = 1u << 3, DTM_FILL = 1u << 4, DTM_GRADE = 1u << 5,
    DTM_OPERATOR = 1u << 6, DTM_COMPACTION = 1u << 7, DTM_HEIGHT = 1u << 8
};
typedef struct DTMVehicleState {
    uint32_t valid; // DTMField bits, never infer availability from a zero value
    char model[128]; // UTF-8, NUL terminated, empty if unknown
    DTMPoint position, forward, bucket_edge;
    double speed_mps, fill_fraction;
    int32_t engine_running, grade_hold, operator_present;
} DTMVehicleState;
typedef struct DTMSurface {
    uint32_t valid;
    double height_m, compaction_fraction;
} DTMSurface;

enum DTMChannel {
    DTM_THROTTLE = 1u << 0, DTM_STEER = 1u << 1, DTM_BRAKE = 1u << 2,
    DTM_TRACKS = 1u << 3, DTM_LIFT = 1u << 4, DTM_TILT = 1u << 5,
    DTM_TIP = 1u << 6, DTM_ENGINE_REQUEST = 1u << 7, DTM_GRADE_REQUEST = 1u << 8
};
typedef struct DTMDrive {
    uint32_t channels; // only these channels, only for this simulation step
    double throttle, steer, brake, track_left, track_right, lift, tilt, tip;
    int32_t engine_on, grade_hold;
} DTMDrive;

typedef void (*DTMStepFn)(uintptr_t site, double dt_seconds, void* user);
typedef struct DTMFleetV1 {
    uint32_t version, size;
    // All operations are optional. A null slot means unsupported, not success.
    int (*OnDriveStep)(const char* mod, DTMStepFn callback, void* user);
    int (*Count)(uintptr_t site, uint32_t* count);
    int (*At)(uintptr_t site, uint32_t index, DTMVehicle* vehicle);
    int (*Controlled)(uintptr_t site, DTMVehicle* vehicle);
    int (*Read)(uintptr_t site, DTMVehicle vehicle, DTMVehicleState* state);
    int (*Surface)(uintptr_t site, double x, double z, DTMSurface* sample);
    int (*Project)(uintptr_t site, const DTMPoint* world, double screen_xy[2]);
    int (*PickGround)(uintptr_t site, const double screen_xy[2], DTMPoint* world);
    int (*Drive)(uintptr_t site, DTMVehicle vehicle, const DTMDrive* command);
} DTMFleetV1;

typedef const DTMFleetV1* (*DTMFleetGetter)(uint32_t version);
static inline const DTMFleetV1* DTMFleetQuery(DTMFleetGetter get) {
    const DTMFleetV1* api = get ? get(DTM_FLEET_VERSION) : NULL;
    return api && api->version == DTM_FLEET_VERSION && api->size >= sizeof(DTMFleetV1) ? api : NULL;
}

// A Windows author can supply a getter directly to DTMFleetQuery instead of
// changing their loader. Stock veilednet does not export this extension.
static inline const DTMFleetV1* DTMFleetBind(void) {
#ifdef __APPLE__
    return DTMFleetQuery((DTMFleetGetter)dlsym(RTLD_DEFAULT, "DTMGetFleetApi"));
#elif defined(_WIN32)
    const MLApi* ml = MLBind();
    HMODULE loader = NULL;
    if (!ml || !ml->Log || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(uintptr_t)ml->Log, &loader)) return NULL;
    return DTMFleetQuery((DTMFleetGetter)GetProcAddress(loader, "DTMGetFleetApi"));
#else
    return NULL;
#endif
}
#ifdef __cplusplus
}
#endif
