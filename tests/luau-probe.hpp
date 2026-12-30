#pragma once
// Opt-in diagnostic only. This VM is private to the test bridge. It executes
// one built-in chunk, never Workshop scripts or externally supplied bytecode.
#include "world.h"
#include "lua.h"
#include "lualib.h"
#include "luacode.h"
#include <map>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <memory>

namespace probe {
using Fn = int(*)(void*);
using Depth = float(*)(const void*,uint32_t);
using Registry = std::map<std::string,std::map<std::string,Fn>>;
inline Registry& methods() { static Registry r; return r; }
inline uintptr_t activeSite;
inline Depth readDepth;
inline uint32_t width,height;
inline unsigned ticks;
inline bool failed;
inline std::unique_ptr<lua_State,decltype(&lua_close)> vm{nullptr,lua_close};

// Native map metadata from Follow Your Feet v0.13.0 examples/terrain.h (MIT).
// Scope all borrowed data to a main-thread post-step callback on this UUID.
template<class T> T field(size_t offset) {
    T value;
    std::memcpy(&value,reinterpret_cast<const void*>(activeSite+0x3708+offset),sizeof value);
    return value;
}
inline int grid(double* x,double* z,double* cell,uint32_t* w,uint32_t* h) {
    if (!activeSite || !readDepth) return 0;
    auto nx=field<uint32_t>(0x8c), nz=field<uint32_t>(0x90), texel=field<uint32_t>(0x800);
    float metres=field<float>(0x9c);
    if (!nx || !nz || nx>16384 || nz>16384 || nx%32 || nz%32 || !texel || texel>32 || 32%texel ||
        !(metres>=0.01f && metres<=10.f) || !field<uintptr_t>(0x1b0) || !field<uintptr_t>(0x7e8)) return 0;
    *cell=metres;
    *x=field<int32_t>(0xac)*double(metres); *z=field<int32_t>(0xb0)*double(metres);
    *w=width=nx; *h=height=nz;
    return 1;
}
inline int depth(uint32_t x,uint32_t z,double* result) {
    if (!activeSite || !readDepth || !result || x>=width || z>=height) return 0;
    float d=readDepth(reinterpret_cast<const void*>(activeSite+0x3708),z*width+x);
    if (!std::isfinite(d) || d<0 || d>1000) return 0;
    *result=d;
    return 1;
}
}
#ifdef DTM_WATER_TRIAL
#include "water-live.hpp"
#endif
namespace probe {
inline Depth findReader() {
    if (ml_game_build()!=0xCF5E3BC2u) return nullptr;
    for (uint32_t i=0;i<_dyld_image_count();++i) {
        auto h=_dyld_get_image_header(i);
        if (!h || h->filetype!=MH_EXECUTE || h->magic!=MH_MAGIC_64 || h->cputype!=CPU_TYPE_ARM64) continue;
        unsigned long bytes=0;
        auto text=getsectiondata(reinterpret_cast<const mach_header_64*>(h),"__TEXT","__text",&bytes);
        auto reader=uintptr_t(h)+0x626f44;
        auto diagnostic=uintptr_t(h)+0xb8d4a8;
        if (!text || reader<uintptr_t(text) || diagnostic+4>uintptr_t(text)+bytes) return nullptr;
        constexpr uint32_t signature[]={0xf940f008,0xb4000688,0xf940e80a,0xb400064a};
        constexpr uint32_t call=0x97ea66a7;
        if (std::memcmp(reinterpret_cast<void*>(reader),signature,sizeof signature) ||
            std::memcmp(reinterpret_cast<void*>(diagnostic),&call,sizeof call)) return nullptr;
#ifdef DTM_WATER_TRIAL
        constexpr uint32_t writeCode[]={0xd10103ff,0x6d0123e9,0xa9024ff4,0xa9037bfd,0x9100c3fd,
            0xaa0003f3,0xb9000fe1,0xbd000be0,0xf940f00a,0xf140815f};
        constexpr uint32_t writeCall=0x97f4d161;
        auto writer=uintptr_t(h)+0x627320;
        if (!std::memcmp(reinterpret_cast<void*>(writer),writeCode,sizeof writeCode) &&
            !std::memcmp(reinterpret_cast<void*>(uintptr_t(h)+0x8f2d9c),&writeCall,sizeof writeCall))
            setDepth=reinterpret_cast<SetDepth>(writer);
#endif
        return reinterpret_cast<Depth>(reader);
    }
    return nullptr;
}
inline const DTMWorldV1* provider() {
#ifdef DTM_WATER_TRIAL
    static const DTMWaterV1 water{1,sizeof(DTMWaterV1),grid,depth,writable,queueSize,writeCell};
#else
    static const DTMWaterV1 water{1,sizeof(DTMWaterV1),grid,depth,nullptr,nullptr,nullptr};
#endif
    static const MLLuau lua=[] {
        MLLuau l{};
        l.createtable=[](void* L,int a,int h){lua_createtable(static_cast<lua_State*>(L),a,h);};
        l.pushnumber=[](void* L,double v){lua_pushnumber(static_cast<lua_State*>(L),v);};
        l.pushnil=[](void* L){lua_pushnil(static_cast<lua_State*>(L));};
        l.setfield=[](void* L,int i,const char* key){lua_setfield(static_cast<lua_State*>(L),i,key);};
        l.checknumber=[](void* L,int i){return luaL_checknumber(static_cast<lua_State*>(L),i);};
        return l;
    }();
    static const DTMWorldV1 w=[] {
        DTMWorldV1 v{};
        v.version=1; v.size=sizeof v;
        v.generation=[] {return uint64_t(activeSite!=0);};
        v.slots=[] {return 0u;};
        v.machine=[](uint32_t){return uint64_t(0);};
        v.name=[](uint64_t)->const char* {return nullptr;};
        v.canChange=[](uint64_t){return 0;};
        v.water=&water;
        v.luau=&lua;
        v.registerFunction=[](const char* mod,const char* lib,const char* name,Fn fn) {
            if (std::strcmp(mod,"loader") || !fn) return 0;
            return int(methods()[lib].emplace(name,fn).second);
        };
        return v;
    }();
    readDepth=findReader();
    ml_log("DTM Luau: native depth signature %s",readDepth ? "matched" : "unavailable");
#ifdef DTM_WATER_TRIAL
    ml_log("DTM water: native writer %s",setDepth ? "matched" : "unavailable");
#endif
    return &w;
}
inline int invoke(lua_State* L) { return (*static_cast<Fn*>(lua_touserdata(L,lua_upvalueindex(1))))(L); }
inline bool initialize() {
    static constexpr char source[]=R"LUAU(
        return function(x: number, z: number)
            local stats = loader.stats()
            local y = terrain.height(x,z)
            local depth = terrain.water(x,z)
            assert(terrain.water(1e12,1e12) == nil)
            return stats.fps, stats.tick_rate, y, depth
        end, function(x: number, z: number, amount: number?, radius: number?)
            if radius and amount then
                if amount > 0 then return terrain.add_water(x,z,radius,amount) end
                return terrain.remove_water(x,z,radius,-amount)
            end
            if amount then return terrain.add_water(x,z,0.60,amount) end
            local add = terrain.add_water(x,z,0.10,0.01)
            local mid = terrain.water(x,z)
            local remove = terrain.remove_water(x,z,0.10,0.01)
            return add, mid, remove, terrain.water(x,z)
        end
    )LUAU";
    vm.reset(luaL_newstate()); auto L=vm.get();
    if (!L) return false;
    luaL_openlibs(L);
    for (auto& [lib,entries] : methods()) {
        lua_newtable(L);
        for (auto& [name,fn] : entries) {
#ifdef DTM_WATER_TRIAL
            if (name!="water" && name!="stats" && name!="add_water" && name!="remove_water") continue;
#else
            if (name!="water" && name!="stats") continue;
#endif
            lua_pushlightuserdata(L,&fn);
            lua_pushcclosure(L,invoke,name.c_str(),1);
            lua_setfield(L,-2,name.c_str());
        }
        if (lib=="terrain") {
            lua_pushcfunction(L,[](lua_State* state) {
                double x=luaL_checknumber(state,1);
                double z=luaL_checknumber(state,2);
                if (!activeSite || !std::isfinite(x) || !std::isfinite(z) || std::abs(x)>1e6 || std::abs(z)>1e6) lua_pushnil(state);
                else {
                    float y=ml_ground(activeSite,float(x),float(z));
                    if (std::isfinite(y)) lua_pushnumber(state,y); else lua_pushnil(state);
                }
                return 1;
            },"height");
            lua_setfield(L,-2,"height");
        }
        lua_setglobal(L,lib.c_str());
    }
    luaL_sandbox(L); luaL_sandboxthread(L);
    size_t size=0;
    auto* code=luau_compile(source,sizeof(source)-1,nullptr,&size);
    if (!code) return false;
    auto status=luau_load(L,"=DTM-read-only",code,size,0);
    free(code);
    return !status && !lua_pcall(L,0,2,0) && lua_isfunction(L,1) && lua_isfunction(L,2);
}
inline void sample(uintptr_t site,uintptr_t vehicle) {
    if (failed || !site || !vehicle) return;
#ifdef DTM_WATER_TRIAL
    static const MLApi* api=MLBind();
    const bool request=api && api->KeyPressed("telemetry","water check");
#else
    constexpr bool request=false;
#endif
    bool periodic=++ticks%120==0;
#ifdef DTM_WATER_MENU
    if (!periodic && !request && !menu.open) return;
#else
    if (!periodic && !request) return;
#endif
    if (!vm && !initialize()) { ml_log("DTM Luau: initialization failed"); failed=true; return; }
    double p[3]{}; ml_pose(vehicle,p);
    if (!std::isfinite(p[0]) || !std::isfinite(p[2])) return;
    auto L=vm.get();
    activeSite=site;
#ifdef DTM_WATER_MENU
    if (api) updateMenu(L,api,request,ml_is_walker(vehicle),p[0],p[2]);
    if (!periodic) { activeSite=0; return; }
#elif defined(DTM_WATER_TRIAL)
    if (request) {
        if (ml_is_walker(vehicle)) checkWater(L,api,p[0],p[2]);
        else api->Toast("Stand on foot for the water test");
    }
#endif
    lua_pushvalue(L,1); lua_pushnumber(L,p[0]); lua_pushnumber(L,p[2]);
    int status=lua_pcall(L,2,4,0);
    activeSite=0;
    if (status) { ml_log("DTM Luau: %s",lua_tostring(L,-1)); failed=true; return; }
    char y[40]="nil",d[40]="nil";
    if (lua_isnumber(L,5)) snprintf(y,sizeof y,"%.3f",lua_tonumber(L,5));
    if (lua_isnumber(L,6)) snprintf(d,sizeof d,"%.5f",lua_tonumber(L,6));
    ml_log("DTM Luau: fps=%.1f tick_rate=%.1f height=%s water=%s grid=%ux%u",lua_tonumber(L,3),lua_tonumber(L,4),y,d,width,height);
    lua_settop(L,2);
}
}
