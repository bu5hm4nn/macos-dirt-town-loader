// Standalone Apple Silicon test. The actual loader dylib registers its own
// callbacks here. No game VM, executable, user scripts or saves are loaded.
#include "world.h"
#include "bridge.h"
#include "lua.h"
#include "lualib.h"
#include "luacode.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include "../src/luau-read.hpp"
#include <string>
#include <unistd.h>

namespace {
uint64_t generation = 1;
int single = 1;
bool moved;
uint32_t queued;
double cells[4][4];
const DTMWaterV1 water = {
    1,sizeof(DTMWaterV1),
    [](double* x,double* z,double* cell,uint32_t* w,uint32_t* h) {
        *x = *z = -1; *cell = 0.5; *w = *h = 4; return 1;
    },
    [](uint32_t x,uint32_t z,double* depth) {
        assert(x<4 && z<4); *depth=cells[z][x]; return 1;
    },
    []{ return single; },
    [](uint32_t* n){ *n=queued; return 1; },
    [](uint32_t x,uint32_t z,double depth){
        assert(single==1 && x<4 && z<4 && depth>=0 && depth<=100);
        cells[z][x]=depth; ++queued; return 1;
    }
};
void run(lua_State* L, const char* phase) {
    lua_getglobal(L,"check");
    lua_pushstring(L,phase);
    if (lua_pcall(L,1,0,0)) {
        fprintf(stderr,"Luau %s: %s\n",phase,lua_tostring(L,-1)); exit(1);
    }
    assert(lua_gettop(L)==0);
    printf("PASS: Luau %s\n",phase);
}
}

const DTMWorldV1* DTMHostWorld(uint32_t version) {
    static const DTMWorldV1 host = [] {
        DTMWorldV1 w{};
        w.version=1; w.size=sizeof w;
        w.generation=[]{ return generation; };
        w.slots=[]{ return 3u; };
        w.machine=[](uint32_t slot){ return uint64_t(slot==2 ? 17 : 0); };
        w.name=[](uint64_t m){ assert(m==17); return "fixture"; };
        w.canChange=[](uint64_t m){ return int(single==1 && m==17); };
        w.move=[](uint64_t m,double x,double z,double yaw){
            assert(m==17 && x==1 && z==-2 && yaw==45); moved=true; return 1;
        };
        w.water=&water;
        w.luau=dtm::vm::stack();
        w.registerFunction=dtm::vm::add;
        w.retireFunctions=dtm::vm::retire;
        return w;
    }();
    return version==1 ? &host : nullptr;
}
int main() {
    auto api=MLBind();
    assert(api && api->version==5 && api->luau && api->LuauFunction);
    assert(!api->LuauFunction("sdk_check","late","registration",[](void*){return 0;}));
    auto tick=reinterpret_cast<DTMSiteCallback>(dlsym(RTLD_DEFAULT,"DTMTick"));
    auto frame=reinterpret_cast<DTMSiteCallback>(dlsym(RTLD_DEFAULT,"DTMFrame"));
    auto flush=reinterpret_cast<void(*)()>(dlsym(RTLD_DEFAULT,"DTMWorldFlush"));
    assert(tick && frame && flush);
    auto L=luaL_newstate(); assert(L);
    luaL_openlibs(L);
    dtm::vm::registerReadServices();
    assert(dtm::vm::install(L,api,true));
    // Existing environments keep their closures; new ones must not inherit
    // a retired registration, even when the owner reuses its original name.
    dtm::vm::retire("sdk_check");
    assert(dtm::vm::add("sdk_check","sdk_check","inspect",[](void* p){
        lua_pushinteger(dtm::vm::state(p),77); return 1;
    }));
    auto next=luaL_newstate(); assert(next); luaL_openlibs(next);
    assert(dtm::vm::install(next,api,false));
    lua_getglobal(next,"sdk_check"); lua_getfield(next,-1,"inspect");
    assert(!lua_pcall(next,0,1,0) && lua_tointeger(next,-1)==77);
    lua_getfield(next,-2,"fail"); assert(lua_isnil(next,-1));
    lua_getglobal(next,"terrain"); lua_getfield(next,-1,"add_water"); assert(lua_isnil(next,-1));
    lua_close(next);
    lua_gc(L,LUA_GCCOLLECT,0);
    luaL_sandbox(L);
    luaL_sandboxthread(L);
    std::ifstream input("check.luau"); assert(input);
    std::string source((std::istreambuf_iterator<char>(input)),{});
    size_t bytes=0;
    char* code=luau_compile(source.data(),source.size(),nullptr,&bytes);
    assert(code);
    int status=luau_load(L,"=check.luau",code,bytes,0);
    free(code);
    if (status || lua_pcall(L,0,0,0)) { fprintf(stderr,"%s\n",lua_tostring(L,-1)); return 1; }
    run(L,"startup");
    assert(!moved && queued==0);
    flush(); assert(moved && queued==0);
    usleep(3050000); // real loader's three-second hold interval
    flush(); assert(queued==1);
    tick(1); frame(1); usleep(12000); tick(1); frame(1);
    dtm::vm::Snapshot snapshot{{{"walker",{0,0,0},0},{"hauler",{3,4,0},0},{"unknown",{NAN,0,0},-1}},"walker",{0,0,0},0,false};
    {
        dtm::vm::Scope active(snapshot);
        run(L,"active");
    }
    const auto written=queued;
    single=0; snapshot.online=true; snapshot.player=1;
    {
        dtm::vm::Scope guest(snapshot);
        run(L,"multiplayer");
    }
    single=-1; run(L,"unknown");
    assert(queued==written);
    single=1; queued=65535; run(L,"budget");
    ++generation; tick(2); run(L,"new site");
    lua_close(L);
}
