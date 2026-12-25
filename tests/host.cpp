#include "bridge.h"
#include <cassert>
#include <cstdlib>
#ifndef PLAIN
const DTMBridge* DTMHostV1() {
    static const DTMBridge bridge{1, 1, [](MLImGui*) { return 1; }};
    return &bridge;
}
#endif
#include <cstring>
int main(int argc, char** argv) {
    if (argc != 1) {
        assert(argc == 3 && !strcmp(argv[1], "--probe") && !strcmp(argv[2], "two words"));
    }
    assert(!getenv("DTM_PLAN") && !getenv("DYLD_INSERT_LIBRARIES"));
    auto get = (MLGetApiFn)dlsym(RTLD_DEFAULT, "ModLoaderApi");
    assert(get && !get(0) && !get(6) && get(1) == MLBind());
    auto a = MLBind();
    assert(a && !a->engine && !a->luau && a->game);
    int player = 0;
    assert(a->Session(&player) && player == -1 && a->Simulator(0,0) == -1);
    MLImGui gui{};
    assert(!a->ImGui(&gui));
    assert(!a->SetSetting("hello", "bad", "x"));
    assert(!a->SetSetting("hello", "greeting", "x\ny"));
    if (a->Setting("hello", "say hello", nullptr, 0)) {
        char small[4];
        assert(a->Setting("hello", "say hello", small, 4) == 6 && !strcmp(small, "Ctr"));
        assert(a->KeyName("hello", "say hello", nullptr, 0) == 6);
        assert(a->SetSetting("hello", "say hello", "PageDown or O"));
        assert(a->KeyName("hello", "say hello", small, 4) == 4 && !strcmp(small, "PgD"));
        assert(a->SetSetting("hello", "say hello", nullptr));
        assert(a->Setting("hello", "say hello", small, 4) == 0 && !small[0]);
    } else {
        assert(a->SetSetting("hello", "greeting", "welcome"));
    }
    auto tick = (DTMSiteCallback)dlsym(RTLD_DEFAULT, "DTMTick");
    auto frame = (DTMSiteCallback)dlsym(RTLD_DEFAULT, "DTMFrame");
    assert(tick && frame);
    tick(42); frame(43);
    assert(!a->ImGui(&gui));
}
