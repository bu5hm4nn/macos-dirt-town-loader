#include "world.h"
#include "dtm_stats.h"
#include <map>
#include <string>
#include <unistd.h>
#include "bridge.h"
#include "../src/build_id.hpp"
#include <cassert>
#include <cstring>
#include <cmath>
using namespace std::literals;
namespace {
struct Args { const char* name; double x, z, yaw; bool result; };
int (*moveFn)(void*);
using Fn = int(*)(void*);
std::map<std::string,Fn>& functions() { static std::map<std::string,Fn> f; return f; }
std::map<std::string,double> numbers;
double pushed;
bool nil;
uint64_t generation = 1, vehicle = 123;
bool allowed = true, refuse = false;
int moves, brought, returned, delivered, removed;
int permission=1;
double lastYaw;
}
int DTMHostPlayerPos(uintptr_t site, double* xyz) {
    xyz[0] = 4;
    if (site == 3) return 0;
    xyz[1] = site == 1 ? 2 : 5;
    xyz[2] = site == 4 ? NAN : 0;
    return 1;
}
const DTMWorldV1* DTMHostWorld(uint32_t version) {
    static const MLLuau lua = [] {
        MLLuau l{};
        l.checklstring = [](void* p, int, size_t*) { return ((Args*)p)->name; };
        l.checknumber = [](void* p, int i) { auto a = (Args*)p; return i == 2 ? a->x : i == 3 ? a->z : a->yaw; };
        l.type = [](void* p, int) { return std::isnan(((Args*)p)->yaw) ? 0 : 3; };
        l.pushboolean = [](void* p, int result) { ((Args*)p)->result = result; };
        l.pushnumber = [](void*,double n){ pushed=n; };
        l.pushnil = [](void*){ nil=true; };
        l.createtable = [](void*,int array,int fields){ assert(!array && fields==6); numbers.clear(); };
        l.setfield = [](void*,int index,const char* key){ assert(index==-2); numbers[key]=pushed; };
        return l;
    }();
    static const DTMWorldV1 w = [] {
        DTMWorldV1 v{};
        v.version = 1; v.size = sizeof v;
        v.generation = [] { return generation; };
        v.slots = [] { return 3u; };
        v.machine = [](uint32_t slot) { return slot == 2 ? vehicle : uint64_t(0); };
        v.name = [](uint64_t id) { assert(id && id == vehicle); return "test_vehicle"; };
        v.canChange = [](uint64_t id) { return allowed && (!id || id == vehicle) ? permission : 0; };
        v.bring = [](uint64_t id) { assert(id == vehicle); ++brought; return 1; };
        v.sendBack = [](uint64_t id) { assert(id == vehicle); ++returned; return 1; };
        v.removeMachine = [](uint64_t id) { assert(id==vehicle); ++removed; return 1; };
        v.catalogSize = [] { return 1u; };
        v.catalogName = [](uint32_t slot) { assert(!slot); return "test_vehicle"; };
        v.deliver = [](const char* model) { assert(!strcmp(model, "test_vehicle")); ++delivered; return 1; };
        v.move = [](uint64_t id, double x, double z, double yaw) {
            assert(id == vehicle && x == 12 && z == -7);
            if (refuse) return 0;
            ++moves; lastYaw = yaw; return 1;
        };
        v.luau = &lua;
        v.registerFunction = [](const char*, const char* lib, const char* fn, int (*callback)(void*)) {
            functions()[std::string(lib)+"."+fn] = callback;
            if (!strcmp(lib,"world") && !strcmp(fn,"move")) moveFn = callback;
            return 1;
        };
        return v;
    }();
    return version == 1 ? &w : nullptr;
}
int main() {
    assert(dtm::stagingBuild("other\0b9b1e6c63227\0"sv) == "b9b1e6c63227"sv);
    assert(dtm::stagingBuild("d92831bb5c11\0"sv) == "d92831bb5c11"sv);
    assert(!*dtm::stagingBuild("d92831bb5c11\0b9b1e6c63227\0"sv));
    assert(!*dtm::stagingBuild("prefixd92831bb5c11\0"sv));
    assert(!*dtm::stagingBuild("d92831bb5c11"sv));
    auto api = MLBind();
    assert(api && !api->luau && moveFn && !api->engine); // deliberately partial Lua fixture
    auto flush = (void(*)())dlsym(RTLD_DEFAULT, "DTMWorldFlush");
    assert(flush);
    auto submit = (decltype(&DTMWorldRequest))dlsym(RTLD_DEFAULT, "DTMWorldRequest");
    assert(submit);
    assert(!submit(DTM_BRING, generation, 0, "test_vehicle"));
    assert(!submit(DTM_DELIVER, generation, 0, "unknown"));
    assert(!submit(DTM_SEND_BACK, generation + 1, vehicle, "test_vehicle"));
    assert(submit(DTM_BRING, generation, vehicle, "test_vehicle"));
    assert(submit(DTM_SEND_BACK, generation, vehicle, "test_vehicle"));
    assert(submit(DTM_DELIVER, generation, 0, "test_vehicle"));
    assert(!brought && !returned && !delivered);
    flush();
    assert(brought == 1 && returned == 1 && delivered == 1);
    assert(!submit(DTM_REMOVE,generation,0,"test_vehicle") && !submit(DTM_REMOVE,generation,vehicle,"other"));
    assert(submit(DTM_REMOVE,generation,vehicle,"test_vehicle"));
    permission=-1; flush(); assert(!removed && !submit(DTM_DELIVER,generation,0,"test_vehicle"));
    permission=1; assert(submit(DTM_REMOVE,generation,vehicle,"test_vehicle"));
    ++generation; flush(); assert(!removed);
    assert(submit(DTM_REMOVE,generation,vehicle,"test_vehicle"));
    assert(!removed); flush(); assert(removed==1 && returned==1);
    puts("PASS: deferred provider removal, authority recheck, stale-generation refusal and no implicit send-back");
    double pos[3]{};
    assert(api->PlayerPos(1,pos) && pos[1] == 2); // walker
    assert(api->PlayerPos(2,pos) && pos[1] == 5); // seated
    assert(!api->PlayerPos(3,pos) && !api->PlayerPos(4,pos) && pos[1] == 5);
    assert(!api->PlayerPos(0,pos) && !api->PlayerPos(1,nullptr));
    Args a{"test_vehicle",12,-7,45,false};
    auto request = [&] { assert(moveFn(&a) == 1); return a.result; };
    auto tick = (DTMSiteCallback)dlsym(RTLD_DEFAULT,"DTMTick");
    auto frame = (DTMSiteCallback)dlsym(RTLD_DEFAULT,"DTMFrame");
    auto stats = DTMBindStatsV1();
    DTMStatsV1 measured{};
    assert(tick && frame && stats && !stats(nullptr) && stats(&measured) && !measured.fps);
    tick(1); frame(1); usleep(10000); tick(1); frame(1);
    assert(stats(&measured) && measured.fps>0 && measured.tick_rate>0);
    assert(functions().at("loader.stats")(&a)==1 && numbers.size()==6);
    assert(numbers.at("fps")==measured.fps && numbers.at("tick_rate")==measured.tick_rate);
    assert(numbers.at("frame_ms")==measured.frame_ms && numbers.at("frame_ms_max")==measured.frame_ms_max);
    assert(numbers.at("tick_ms")==measured.tick_ms && numbers.at("tick_ms_max")==measured.tick_ms_max);
    assert(functions().at("terrain.water")(&a)==1 && nil);
    pushed=42; assert(functions().at("terrain.add_water")(&a)==1 && pushed==0);
    pushed=42; assert(functions().at("terrain.remove_water")(&a)==1 && pushed==0);
    puts("PASS: native stats and Luau callback table agree; missing water backend returns nil/zero");
    assert(request() && moves == 0);
    flush(); assert(moves == 1 && lastYaw == 45);
    a.yaw = NAN;
    for (int i = 0; i < 8; ++i) assert(request());
    assert(!request()); flush(); assert(moves == 9 && lastYaw == 0);
    assert(request()); ++generation; flush();
    assert(request()); ++vehicle; flush();
    assert(request()); allowed = false; flush(); assert(!request());
    allowed = true; refuse = true; assert(request()); flush();
    vehicle = 0; assert(!request()); assert(moves == 9);
}
