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
#include <map>
#include <string>
#include <unistd.h>

namespace {
using Fn = int(*)(void*);
// Registration runs before main. Keep callback addresses in stable map nodes,
// and adapt their C signatures instead of calling incompatible function types.
using Registry = std::map<std::string,std::map<std::string,Fn>>;
Registry& registered() { static Registry r; return r; }
int invoke(lua_State* L) {
    auto callback = static_cast<Fn*>(lua_touserdata(L,lua_upvalueindex(1)));
    return (*callback)(L);
}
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
// Supply only the actual methods required by these builtins. The SDK must
// not advertise a complete MLLuau table to native mods on this fixture.
const MLLuau& stack() {
    static const MLLuau methods = [] {
        MLLuau t{};
        t.createtable=[](void* L,int a,int h){ lua_createtable(static_cast<lua_State*>(L),a,h); };
        t.pushnumber=[](void* L,double v){ lua_pushnumber(static_cast<lua_State*>(L),v); };
        t.pushboolean=[](void* L,int v){ lua_pushboolean(static_cast<lua_State*>(L),v); };
        t.pushnil=[](void* L){ lua_pushnil(static_cast<lua_State*>(L)); };
        t.setfield=[](void* L,int i,const char* k){ lua_setfield(static_cast<lua_State*>(L),i,k); };
        t.type=[](void* L,int i){ return lua_type(static_cast<lua_State*>(L),i); };
        t.checknumber=[](void* L,int i){ return luaL_checknumber(static_cast<lua_State*>(L),i); };
        t.checklstring=[](void* L,int i,size_t* n){ return luaL_checklstring(static_cast<lua_State*>(L),i,n); };
        return t;
    }();
    return methods;
}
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
        w.luau=&stack();
        w.registerFunction=[](const char* mod,const char* lib,const char* name,Fn fn){
            assert(!strcmp(mod,"loader"));
            return int(registered()[lib].emplace(name,fn).second);
        };
        return w;
    }();
    return version==1 ? &host : nullptr;
}
int main() {
    auto api=MLBind();
    assert(api && api->version==5 && !api->luau);
    auto tick=reinterpret_cast<DTMSiteCallback>(dlsym(RTLD_DEFAULT,"DTMTick"));
    auto frame=reinterpret_cast<DTMSiteCallback>(dlsym(RTLD_DEFAULT,"DTMFrame"));
    auto flush=reinterpret_cast<void(*)()>(dlsym(RTLD_DEFAULT,"DTMWorldFlush"));
    assert(tick && frame && flush);
    auto L=luaL_newstate(); assert(L);
    luaL_openlibs(L);
    for (auto& [lib,methods] : registered()) {
        lua_newtable(L);
        for (auto& [name,fn] : methods) {
            lua_pushlightuserdata(L,&fn);
            lua_pushcclosure(L,invoke,name.c_str(),1);
            lua_setfield(L,-2,name.c_str());
        }
        lua_setglobal(L,lib.c_str());
    }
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
    run(L,"active");
    const auto written=queued;
    single=0; run(L,"multiplayer");
    single=-1; run(L,"unknown");
    assert(queued==written);
    single=1; queued=65535; run(L,"budget");
    ++generation; tick(2); run(L,"new site");
    lua_close(L);
}
