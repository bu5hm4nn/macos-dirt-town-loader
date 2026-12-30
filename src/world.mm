#import <AppKit/AppKit.h>
#include "world.h"
#include "water.hpp"
#include "stats.hpp"
#include <dlfcn.h>
#include <cmath>
#include <cstring>
#include <deque>
#include <string>

namespace {
const DTMWorldV1* host;
const MLApi* api;
int menuKey=0;
double menuDeadline=0;
double captureUntil=0;
bool orderKey=false,categoryKey=false;
dtm::Water& water() { static dtm::Water service; return service; }
int loaderStats(void* L) {
    auto& l = *host->luau;
    auto s = dtm::timing().read(dtm::nowMs());
    l.createtable(L,0,6);
    auto field = [&](const char* key,double number) { l.pushnumber(L,number); l.setfield(L,-2,key); };
    field("fps",s.fps); field("frame_ms",s.frame_ms); field("frame_ms_max",s.frame_ms_max);
    field("tick_rate",s.tick_rate); field("tick_ms",s.tick_ms); field("tick_ms_max",s.tick_ms_max);
    return 1;
}
int loaderLog(void* L) {
    const auto& l=*host->luau;
    // Conversion can raise a Luau error. Keep no locks or owning C++ objects
    // alive across a VM call and never use script text as a format string.
    char line[2048]{};
    size_t used=0;
    int n=l.gettop(L);
    for (int i=1;i<=n && used<sizeof(line)-1;++i) {
        size_t length=0;
        auto text=l.tolstring(L,i,&length);
        if (i>1) line[used++]=' ';
        for (size_t j=0;text && j<length && used<sizeof(line)-1;++j) {
            auto c=static_cast<unsigned char>(text[j]);
            line[used++]=c<32 || c==127 ? '?' : char(c);
        }
        l.settop(L,n);
    }
    api->Log("luau","%s",line);
    return 0;
}
int loaderToast(void* L) {
    auto text=host->luau->checklstring(L,1,nullptr);
    api->Toast(text);
    return 0;
}
template<bool Edge> int loaderKey(void* L) {
    const auto& l=*host->luau;
    auto mod=l.checklstring(L,1,nullptr);
    auto setting=l.checklstring(L,2,nullptr);
    l.pushboolean(L,(Edge ? api->KeyPressed : api->KeyHeld)(mod,setting));
    return 1;
}
int terrainWater(void* L) {
    auto& l = *host->luau;
    double x=l.checknumber(L,1), z=l.checknumber(L,2), depth=0;
    water().selectSite(host->generation(),dtm::nowMs());
    if (water().depth(x,z,depth)) l.pushnumber(L,depth); else l.pushnil(L);
    return 1;
}
template<bool Add> int editWater(void* L) {
    auto& l = *host->luau;
    double x=l.checknumber(L,1), z=l.checknumber(L,2), r=l.checknumber(L,3), amount=l.checknumber(L,4);
    double now = dtm::nowMs();
    water().update(host->generation(),now);
    l.pushnumber(L,water().edit(now,x,z,r,amount,Add));
    return 1;
}
enum class Action { Move = 0, Bring = DTM_BRING, Return = DTM_SEND_BACK, Deliver = DTM_DELIVER, Remove = DTM_REMOVE };
struct Request {
    Action action;
    uint64_t generation, machine;
    std::string name;
    double x = 0, z = 0, yaw = 0;
};
// Function local: loader initialization may precede C++ global constructors.
std::deque<Request>& pending() { static std::deque<Request> q; return q; }
constexpr uint32_t maxSlots = 4096;

bool exists(const Request& r) {
    if (!r.generation || r.generation != host->generation()) return false;
    if (r.action == Action::Deliver) {
        auto count = host->catalogSize();
        if (count > maxSlots) return false;
        for (uint32_t i = 0; i < count; ++i) {
            auto name = host->catalogName(i);
            if (name && r.name == name) return true;
        }
        return false;
    }
    auto count = host->slots();
    if (count > maxSlots || !r.machine) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if (host->machine(i) != r.machine) continue;
        auto name = host->name(r.machine);
        return name && r.name == name;
    }
    return false;
}

bool enqueue(const Request& request) {
    if (pending().size() >= 8 || !exists(request) || host->canChange(request.machine)!=1) return false;
    pending().push_back(request);
    return true;
}

bool queueMove(const char* name, double x, double z, double yaw) {
    if (!NSThread.isMainThread || !name || !*name || !std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw)) return false;
    auto generation = host->generation();
    if (!generation) return false;
    auto count = host->slots();
    if (count > maxSlots) return false;
    for (uint32_t i = 0; i < count; ++i) {
        auto id = host->machine(i);
        if (!id) continue;
        const char* model = host->name(id);
        if (model && !strcmp(model, name)) return enqueue({Action::Move, generation, id, name, x, z, yaw});
    }
    return false;
}
int worldMove(void* L) {
    const auto& lua = *host->luau;
    const char* name = lua.checklstring(L, 1, nullptr);
    double x = lua.checknumber(L, 2), z = lua.checknumber(L, 3);
    double yaw = lua.type(L, 4) == 3 ? lua.checknumber(L, 4) : 0;
    bool ok = queueMove(name, x, z, yaw);
    if (!ok) api->Log("luau", "world.move rejected: invalid target, authority, coordinates or queue capacity");
    lua.pushboolean(L, ok);
    return 1;
}
}

int DTMWorldRequest(int action, uint64_t generation, uint64_t machine, const char* model) {
    if (!host || !NSThread.isMainThread || !model || !*model) return 0;
    switch (action) {
        case DTM_BRING: if (!machine || !host->bring) return 0; break;
        case DTM_SEND_BACK: if (!machine || !host->sendBack) return 0; break;
        case DTM_REMOVE:
            if (!machine || host->size<sizeof *host || !host->removeMachine) return 0;
            break;
        case DTM_DELIVER:
            if (machine || !host->deliver || !host->catalogName || !host->catalogSize) return 0;
            break;
        default: return 0;
    }
    return enqueue({static_cast<Action>(action), generation, machine, model});
}

void DTMWorldFlush(void) {
    if (!host || !NSThread.isMainThread) return;
    water().update(host->generation(),dtm::nowMs());
    std::deque<Request> batch;
    batch.swap(pending());
    for (const auto& r : batch) {
        bool ok = false;
        if (exists(r) && host->canChange(r.machine)==1) {
            switch (r.action) {
                case Action::Move: ok = host->move(r.machine, r.x, r.z, r.yaw); break;
                case Action::Bring: ok = host->bring(r.machine); break;
                case Action::Return: ok = host->sendBack(r.machine); break;
                case Action::Deliver: ok = host->deliver(r.name.c_str()); break;
                case Action::Remove: ok = host->size>=sizeof *host && host->removeMachine && host->removeMachine(r.machine)==1; break;
            }
        }
        if (!ok) api->Log("world", "%s failed for %s: stale target, authority or backend refusal",
                          r.action == Action::Move ? "world.move" : "F10 action", r.name.c_str());
    }
}

// Input only: the source bridge renders the entire panel in the game's
// ImGui frame. Never run a modal AppKit event loop from a simulation step.
extern "C" int DTMMenuInputV1(int capture) {
    if (!NSThread.isMainThread) return 0;
    bool capturing=capture && NSApp.active && NSApp.keyWindow;
    captureUntil=capturing ? dtm::nowMs()+500 : 0;
    orderKey=capturing && capture==2;
    categoryKey=capturing && capture==3;
    int key=menuKey;
    menuKey=0;
    if (capture && !capturing) return 53;
    return dtm::nowMs()<=menuDeadline ? key : 0;
}

auto luauRetirement() -> decltype(DTMWorldV1::retireFunctions) {
    return host && host->size >= offsetof(DTMWorldV1,removeMachine) ? host->retireFunctions : nullptr;
}

void setupWorld(MLApi& table, const DTMWorldV1* w, bool extendedLuau) {
    if (!w || w->version != 1 || w->size < offsetof(DTMWorldV1,water) || !w->generation || !w->slots ||
        !w->machine || !w->name || !w->canChange) return;
    host = w;
    api = &table;
    auto lua = extendedLuau ? w->luau : nullptr;
    if (lua && w->size >= offsetof(DTMWorldV1,retireFunctions)) water() = dtm::Water(w->water);
    if (lua && w->registerFunction && lua->pushnumber) {
        auto reg = [&](const char* lib,const char* name,int (*fn)(void*)) {
            if (!w->registerFunction("loader",lib,name,fn)) table.Log("loader","%s.%s registration refused",lib,name);
        };
        if (lua->createtable && lua->setfield) reg("loader","stats",loaderStats);
        if (lua->checknumber && lua->pushnil) {
            reg("terrain","water",terrainWater);
            reg("terrain","add_water",editWater<true>);
            reg("terrain","remove_water",editWater<false>);
        }
    }
    if (lua && w->registerFunction && lua->checklstring && lua->checknumber && lua->type && lua->pushboolean) {
        // A provider with just the four move methods is not a full SDK runtime.
        if (lua->gettop && lua->settop && lua->typename_ && lua->pushvalue && lua->pushnil &&
            lua->pushnumber && lua->pushinteger && lua->pushstring && lua->pushlstring &&
            lua->pushvector && lua->pushcclosurek && lua->createtable && lua->getfield &&
            lua->setfield && lua->rawget && lua->rawset && lua->toboolean && lua->checkinteger &&
            lua->checktype && lua->checkany && lua->tolstring && lua->error) {
            table.luau = lua;
            table.LuauFunction = w->registerFunction;
            w->registerFunction("loader","loader","log",loaderLog);
            w->registerFunction("loader","loader","toast",loaderToast);
            w->registerFunction("loader","loader","key_held",loaderKey<false>);
            w->registerFunction("loader","loader","key_pressed",loaderKey<true>);
        }
        if (w->move && !w->registerFunction("loader", "world", "move", worldMove))
            table.Log("loader", "world.move registration refused");
    }
    if (w->menuOpen && (w->bring || w->sendBack || w->deliver)) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
                auto flags=event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagShift |
                                                 NSEventModifierFlagOption | NSEventModifierFlagControl);
                bool shortcut=(event.keyCode==109 && !flags) ||
                    (event.keyCode==3 && flags==(NSEventModifierFlagControl | NSEventModifierFlagShift));
                auto key=event.keyCode;
                bool navigation=dtm::nowMs()<captureUntil && !flags && (key==126 || key==125 || key==36 || key==76 || key==53 || key==123 || key==124 || (orderKey && key==16) || (categoryKey && (key==48 || key==1)));
                if ((shortcut || navigation) && NSApp.active && NSApp.keyWindow) {
                    // Never let an Enter edge overwrite an unrendered selection.
                    if (event.isARepeat && key!=126 && key!=125) return nil;
                    if (shortcut || key==53 || !menuKey || dtm::nowMs()>menuDeadline) {
                        menuKey=shortcut ? 109 : int(key);
                        menuDeadline=dtm::nowMs()+400;
                    }
                    return nil;
                }
                return event;
            }];
        });
    }
}
