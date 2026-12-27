// No DTMHost exports: the only provider comes from --adapter.
#include "modloader.h"
#include "../src/input.hpp"
#include "../src/hud.hpp"
#include "../src/events.hpp"
#include <cassert>
#include <cstring>
int main() {
    const auto* api = MLBind();
    assert(api && api->engine);
    uintptr_t machine = api->Controlled(42);
    char name[32]{};
    assert(machine == 71 && !api->Controlled(0));
    assert(api->MachineName(machine, name, sizeof name) == 7 && !strcmp(name,"fixture"));
    double pos[3]{};
    assert(api->PlayerPos(42, pos) && pos[0] == 8 && pos[1] == 9 && pos[2] == 10);
    int player = -1;
    assert(!api->Session(&player) && player == 0 && api->Simulator(42, machine) == 0);
    assert(!api->ImGui(nullptr));
    dtm::Hud hud;
    MLCard c{};
    c.title = "one";
    c.state = "first";
    c.keys = 4;
    c.key[0] = "F7";
    c.what[0] = "Show";
    hud.card(&c, 1);
    auto first = hud.cards(301);
    assert(first.size() == 1 && first[0].title == "one" && first[0].state == "first");
    assert(first[0].keys.size() == 3 && first[0].keys[0].first == "F7" && first[0].keys[0].second == "Show");
    c.state = "changed";
    hud.card(&c, 200);
    assert(hud.cards(302).size() == 1 && hud.cards(302)[0].state == "changed");
    for (auto name : {"two", "three", "four", "five"}) { c.title = name; hud.card(&c, 300); }
    assert(hud.cards(400).size() == 4 && hud.cards(400).back().title == "four" && hud.cards(601).empty());
    hud.notice("message", 45);
    hud.notice(nullptr, 46);
    assert(hud.toast == "message" && hud.toastUntil == 2545);
    assert(dtm::hudText("aé",2) == "a");
    dtm::Events registry;
    dtm::Subscriber owner;
    owner.events = 1u << ML_TICK;
    owner.name = "throws";
    DTMBridge bridge{1,1,nullptr};
    int placeholder = 0;
    assert(!registry.add(owner,bridge,ML_FRAME,&placeholder));
    assert(!registry.add(owner,bridge,-1,&placeholder));
    assert(registry.add(owner,bridge,ML_TICK,&placeholder));
    for (int i=0; i<5; ++i) registry.each(ML_TICK,*api,[](void*) { throw 1; });
    assert(owner.failures == 3);
    registry.rollback(owner);
    assert(registry.lists[ML_TICK].empty());
    dtm::Input keys;
    keys.held.insert("H");
    assert(!keys.query("hello","key","Ctrl+H",true));
    keys.modifiers = dtm::Input::Ctrl;
    assert(keys.query("hello","key","Ctrl+H",true));
    assert(!keys.query("hello","key","Ctrl+H",true));
    assert(keys.query("hello","key","Ctrl+H",false));
    assert(keys.query("other","key","F7 or Ctrl+H",true));
    keys.reset();
    assert(!keys.query("hello","key","Ctrl+H",true));
    keys.held.insert("PgUp");
    assert(keys.query("hello","key","Page Up or F10",true));
}
