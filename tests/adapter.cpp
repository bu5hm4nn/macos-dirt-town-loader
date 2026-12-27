// Synthetic test data only. This binary must never bind to a game executable.
#include "adapter.h"
#include <cassert>
#include <cstdio>
#include <cstring>
const DTMEngineAdapter* DTMAdapterQuery(uint32_t version) {
    static const DTMEngineAdapter a = [] {
        DTMEngineAdapter v{};
        v.version = 1;
        v.size = sizeof v;
        v.executableUUID = TEST_UUID;
        v.bridge = {1, 1, [](MLImGui*) { return 0; }};
        v.playerPos = [](uintptr_t site, double* out) {
            if (site != 42) return 0;
            out[0] = 8; out[1] = 9; out[2] = 10;
            return 1;
        };
        v.controlled = [](uintptr_t site) { return uintptr_t(site == 42 ? 71 : 0); };
        v.machineName = [](uintptr_t id, char* out, int n) { return id == 71 ? snprintf(out,n,"fixture") : 0; };
        v.session = [](int* player) { if (player) *player = 0; return 0; };
        v.simulator = [](uintptr_t site, uintptr_t id) { return site == 42 && id == 71 ? 0 : -1; };
        for (int i = ML_DRAW_ITEM; i < ML_EVENT_COUNT; ++i) v.extraEvents |= 1u << i;
        v.start = [](const DTMEngineSink* sink) {
            assert(sink->version == 1 && sink->size == sizeof *sink && !strcmp(sink->executableUUID,TEST_UUID));
            sink->tick(42);
            sink->flushWorld();
            sink->frame(42);
            uint8_t item = 0;
            sink->drawItem(42,&item);
            sink->trailerItem(43,&item);
            auto mask = sink->trailerMask(43,2,7);
            if (item) assert(item == 3 && mask == 17);
            else assert(mask == 7);
            sink->physicsStep(44);
            sink->machinePanel(45);
            sink->cabScreen(&item,nullptr,nullptr,0);
            sink->cabScreen(&item,nullptr,nullptr,1);
            sink->camera(46);
        };
        return v;
    }();
    return version == 1 ? &a : nullptr;
}
