#pragma once
#include "modloader.h"
#ifdef __cplusplus
extern "C" {
#endif
// Optional native access to the same six measurements as loader.stats().
typedef struct DTMStatsV1 {
    double fps, frame_ms, frame_ms_max, tick_rate, tick_ms, tick_ms_max;
} DTMStatsV1;
typedef int (*DTMReadStatsFn)(DTMStatsV1*);
static inline DTMReadStatsFn DTMBindStatsV1(void) {
#ifdef __APPLE__
    return (DTMReadStatsFn)dlsym(RTLD_DEFAULT,"DTMReadStatsV1");
#else
    return NULL;
#endif
}
#ifdef __cplusplus
}
#endif
