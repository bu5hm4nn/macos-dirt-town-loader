// Registration lifetime fixture, not a VM. Advertise this table only to the
// synthetic host executable; fail immediately if the plugin uses a stack API.
#include "adapter.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
namespace {
using Fn=int(*)(void*);
Fn current, original;
int originalCamera(uintptr_t) { return 7; }
template<class R,class... T> void trap(R (*&fn)(T...)) { fn=[](T...) -> R { std::abort(); }; }
int error(void*,const char*,...) { std::abort(); }
const MLLuau* registrationFixture() {
    static const MLLuau methods=[] {
        MLLuau l{};
        trap(l.gettop); trap(l.settop); trap(l.type); trap(l.typename_); trap(l.pushvalue);
        trap(l.pushnil); trap(l.pushnumber); trap(l.pushinteger); trap(l.pushboolean);
        trap(l.pushstring); trap(l.pushlstring); trap(l.pushvector); trap(l.pushcclosurek);
        trap(l.createtable); trap(l.getfield); trap(l.setfield); trap(l.rawget); trap(l.rawset);
        trap(l.toboolean); trap(l.checknumber); trap(l.checkinteger); trap(l.checklstring);
        trap(l.checktype); trap(l.checkany); trap(l.tolstring); l.error=error;
        return l;
    }();
    return &methods;
}
}
const DTMEngineAdapter* DTMAdapterQuery(uint32_t version) {
    static DTMWorldV1 world{};
    world.version=1; world.size=getenv("PIN_LUA") ? offsetof(DTMWorldV1,retireFunctions) : sizeof world;
    world.generation=[](){return uint64_t(0);}; world.slots=[](){return 0u;};
    world.machine=[](uint32_t){return uint64_t(0);}; world.name=[](uint64_t){return "";};
    world.canChange=[](uint64_t){return 0;}; world.luau=registrationFixture();
    world.registerFunction=[](const char* mod,const char*,const char*,Fn fn){
        if (!strcmp(mod,"loader")) return 1;
        assert(!strcmp(mod,"hello") && !current);
        current=fn; if (!original) original=fn;
        return 1;
    };
    world.retireFunctions=[](const char* mod){assert(!strcmp(mod,"hello") && current); current=nullptr;};
    static DTMEngineAdapter adapter{};
    adapter.version=1; adapter.size=sizeof adapter; adapter.executableUUID=TEST_UUID;
    adapter.bridge={1,1,[](MLImGui*){return 0;}};
    adapter.world=&world;
    adapter.extraEvents=1u<<ML_CAMERA;
    adapter.cameraCall={100,101,(void*)originalCamera};
    adapter.start=[](const DTMEngineSink*){};
    return version==1 ? &adapter : nullptr;
}
extern "C" int registrationVersion(int old) {
    auto fn=old?original:current;
    return fn ? fn(nullptr) : -1;
}
