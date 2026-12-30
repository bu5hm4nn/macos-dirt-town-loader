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
bool showMenu();
double menuDeadline=0;
bool presenting=false;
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
enum class Action { Move = 0, Bring = DTM_BRING, Return = DTM_SEND_BACK, Deliver = DTM_DELIVER };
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
    if (pending().size() >= 8 || !exists(request) || !host->canChange(request.machine)) return false;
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
        case DTM_DELIVER:
            if (machine || !host->deliver || !host->catalogName || !host->catalogSize) return 0;
            break;
        default: return 0;
    }
    return enqueue({static_cast<Action>(action), generation, machine, model});
}

void DTMWorldFlush(void) {
    if (!host || !NSThread.isMainThread || presenting) return;
    if (menuDeadline>0) {
        bool fresh=menuDeadline>=dtm::nowMs();
        menuDeadline=0;
        if (fresh && NSApp.active && !showMenu()) api->Toast("No eligible machines. Stand on foot in single player.");
    }
    water().update(host->generation(),dtm::nowMs());
    std::deque<Request> batch;
    batch.swap(pending());
    for (const auto& r : batch) {
        bool ok = false;
        if (exists(r) && host->canChange(r.machine)) {
            switch (r.action) {
                case Action::Move: ok = host->move(r.machine, r.x, r.z, r.yaw); break;
                case Action::Bring: ok = host->bring(r.machine); break;
                case Action::Return: ok = host->sendBack(r.machine); break;
                case Action::Deliver: ok = host->deliver(r.name.c_str()); break;
            }
        }
        if (!ok) api->Log("world", "%s failed for %s: stale target, authority or backend refusal",
                          r.action == Action::Move ? "world.move" : "F10 action", r.name.c_str());
    }
}

@interface DTMMenuTarget : NSObject
- (void)selectRequest:(NSMenuItem*)item;
@end
@implementation DTMMenuTarget
- (void)selectRequest:(NSMenuItem*)item {
    NSBlockOperation* operation = item.representedObject;
    [operation start];
}
@end

namespace {
void addAction(NSMenu* menu, NSString* label, Request r) {
    static DTMMenuTarget* target = [DTMMenuTarget new];
    auto item = [menu addItemWithTitle:label action:@selector(selectRequest:) keyEquivalent:@""];
    item.target = target;
    item.representedObject = [NSBlockOperation blockOperationWithBlock:^{
        if (!DTMWorldRequest(int(r.action), r.generation, r.machine, r.name.c_str()))
            api->Log("loader", "F10 action rejected for %s", r.name.c_str());
    }];
}
bool showMenu() {
    auto generation = host->generation();
    if (!generation) return false;
    NSMenu* menu = [[NSMenu alloc] initWithTitle:@"Machines"];
    if (host->bring || host->sendBack) {
        auto count = host->slots();
        if (count > maxSlots) return false;
        for (uint32_t i = 0; i < count; ++i) {
            auto id = host->machine(i);
            if (!id || !host->canChange(id)) continue;
            const char* name = host->name(id);
            if (!name || !*name) continue;
            auto title = [NSString stringWithFormat:@"%s (#%u)", name, i+1];
            NSMenu* sub = [[NSMenu alloc] initWithTitle:title];
            if (host->bring) addAction(sub, @"Bring to me", {Action::Bring, generation, id, name});
            if (host->sendBack) addAction(sub, @"Send back", {Action::Return, generation, id, name});
            [menu addItemWithTitle:title action:nil keyEquivalent:@""].submenu = sub;
        }
    }
    if (host->deliver && host->catalogSize && host->catalogName && host->canChange(0)) {
        auto count = host->catalogSize();
        NSMenu* sub = [[NSMenu alloc] initWithTitle:@"Deliver"];
        for (uint32_t i = 0; count <= maxSlots && i < count; ++i) {
            auto name = host->catalogName(i);
            if (name && *name) addAction(sub, [NSString stringWithFormat:@"Order %s", name], {Action::Deliver, generation, 0, name});
        }
        if (sub.numberOfItems) [menu addItemWithTitle:@"Deliver" action:nil keyEquivalent:@""].submenu = sub;
    }
    if (!menu.numberOfItems) return false;
    presenting=true;
    host->menuOpen(1);
    @try { [menu popUpMenuPositioningItem:nil atLocation:NSEvent.mouseLocation inView:nil]; }
    @finally { host->menuOpen(0); presenting=false; }
    return true;
}
}

auto luauRetirement() -> decltype(DTMWorldV1::retireFunctions) {
    return host && host->size >= sizeof *host ? host->retireFunctions : nullptr;
}

void setupWorld(MLApi& table, const DTMWorldV1* w) {
    if (!w || w->version != 1 || w->size < offsetof(DTMWorldV1,water) || !w->generation || !w->slots ||
        !w->machine || !w->name || !w->canChange) return;
    host = w;
    api = &table;
    auto lua = w->luau;
    if (w->size >= offsetof(DTMWorldV1,retireFunctions)) water() = dtm::Water(w->water);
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
                // The native provider borrows the site only inside a post-step
                // flush. Queue the key edge, never a site or machine pointer.
                if (!event.isARepeat && shortcut && NSApp.active && NSApp.keyWindow && !presenting) {
                    menuDeadline=dtm::nowMs()+400;
                    return nil;
                }
                return event;
            }];
        });
    }
}
