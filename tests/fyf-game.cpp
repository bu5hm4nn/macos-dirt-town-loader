#include "modloader.h"
#include <cassert>
#include <cstdlib>
int main() {
    auto api = MLBind();
    assert(api && api->version == 5 && !getenv("DTM_PLAN"));
    if (getenv("DTM_EXPECT_REJECTION")) { assert(!api->engine); return 0; }
    assert(api->engine && !api->Controlled(72));
    auto run = reinterpret_cast<void(*)()>(dlsym(RTLD_DEFAULT,"fixtureRun"));
    auto count = reinterpret_cast<int(*)()>(dlsym(RTLD_DEFAULT,"fixtureMouseCount"));
    assert(run && count);
    api->FreeMouse("one",1); api->FreeMouse("two",1); api->FreeMouse("one",0);
    run();
    assert(count() == 4); // one requester remains until the bridge is disabled
    MLImGui gui{};
    double pos[3]{};
    assert(!api->ImGui(&gui) && !api->PlayerPos(72,pos) && !api->Controlled(72));
    int player = 0;
    assert(api->Session(&player) && player == -1 && api->Simulator(72,1) == -1);
}
