#pragma once
#include <stddef.h>
#include "../upstream/modloader.h"
#ifdef __APPLE__
#include <dlfcn.h>
static inline const MLApi* MLBind(void) {
    MLGetApiFn get = (MLGetApiFn)dlsym(RTLD_DEFAULT, "ModLoaderApi");
    if (!get) return NULL;
    const MLApi* api = get(ML_API_VERSION);
    return api ? api : get(1);
}
// Export once in each native plugin. Do not initialize in a dylib constructor.
#ifdef __cplusplus
#define ML_MAC_INIT extern "C" __attribute__((visibility("default"))) int MLModInit(void)
#else
#define ML_MAC_INIT __attribute__((visibility("default"))) int MLModInit(void)
#endif
#endif
