#include "modloader.h"
#include <initializer_list>

static void noop(uintptr_t) {}
ML_MAC_INIT {
    auto api = MLBind();
    if (!api) return 0;
    for (auto event : {ML_TICK, ML_FRAME}) {
        for (int i = 0; i < 32; ++i)
            if (!api->Subscribe("hello", event, (void*)noop)) return 0;
        if (api->Subscribe("hello", event, (void*)noop)) return 0;
    }
    return 1;
}
