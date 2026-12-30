#pragma once
// Opt-in diagnostic only. This VM is private to the test bridge. It executes
// one built-in chunk, never Workshop scripts or externally supplied bytecode.
#include "world.h"
#include "lua.h"
#include "lualib.h"
#include "luacode.h"
#include "../src/luau-vm.hpp"
#include "../src/luau-read.hpp"
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <memory>

namespace probe {
using Depth = float(*)(const void*,uint32_t);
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
    static const DTMWorldV1 w=[] {
        DTMWorldV1 v{};
        v.version=1; v.size=sizeof v;
        v.generation=[] {return uint64_t(activeSite!=0);};
        v.slots=[] {return 0u;};
        v.machine=[](uint32_t){return uint64_t(0);};
        v.name=[](uint64_t)->const char* {return nullptr;};
        v.canChange=[](uint64_t){return 0;};
        v.water=&water;
        v.luau=dtm::vm::stack();
        v.registerFunction=dtm::vm::add;
        v.retireFunctions=dtm::vm::retire;
        return v;
    }();
    readDepth=findReader();
    ml_log("DTM Luau: native depth signature %s",readDepth ? "matched" : "unavailable");
#ifdef DTM_WATER_TRIAL
    ml_log("DTM water: native writer %s",setDepth ? "matched" : "unavailable");
#endif
    return &w;
}
inline dtm::vm::Snapshot capture(uintptr_t site,const MLApi& api) {
    dtm::vm::Snapshot result;
    result.online=api.Session(&result.player)!=0;
    double pos[3]{};
    if (api.PlayerPos(site,pos)) result.playerPos={pos[0],pos[1],pos[2]};
    const auto controlled=api.Controlled(site);
    size_t count=0;
    auto list=ml_machines(site,&count);
    if (!list || count>4096) return result;
    for (size_t i=0;i<count;++i) {
        auto m=list[i]; char name[201]{};
        if (!m || !api.MachineName(m,name,sizeof name)) continue;
        if (m==controlled) result.controlled=name;
        ml_pose(m,pos);
        result.machines.push_back({name,{pos[0],pos[1],pos[2]},api.Simulator(site,m)});
    }
    return result;
}
#ifdef DTM_WATER_TRIAL
constexpr bool readOnly=false;
#else
constexpr bool readOnly=true;
#endif
inline bool initialize() {
    static constexpr char source[]=R"LUAU(
        return function(x: number, z: number, readOnly: boolean)
            local stats = loader.stats()
            local name, pos = loader.controlled(), loader.player_pos()
            local session = loader.session()
            local machines = world.machines()
            if readOnly then
                assert(not terrain.add_water and not terrain.remove_water and not world.move)
                local info = sdk_check.inspect(name, #machines, true)
                assert(info.bytes == name and info.triple(3) == 9 and loader.sdk_triple(2) == 6)
                assert(world.find(name).name == name and world.find("__absent__") == nil)
                local near, distance = world.nearest(pos, name)
                assert(near and distance < 0.1 and loader.is_host() == session.host)
                assert(not pcall(sdk_check.fail) and not pcall(function() sdk_check.inspect=nil end))
            end
            local y = terrain.height(x,z)
            local depth = terrain.water(x,z)
            assert(terrain.water(1e12,1e12) == nil)
            return stats.fps, stats.tick_rate, y, depth, name, #machines, session.player, loader.simulator(name), loader.simulated_here(name)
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
    if (!dtm::vm::registerReadServices(MLBind())) return false;
    dtm::vm::add("loader","terrain","height",[](void* p){
        auto state=dtm::vm::state(p);
        double x=luaL_checknumber(state,1),z=luaL_checknumber(state,2);
        if (!activeSite || !std::isfinite(x) || !std::isfinite(z) || std::abs(x)>1e6 || std::abs(z)>1e6) lua_pushnil(state);
        else {
            float y=ml_ground(activeSite,float(x),float(z));
            if (std::isfinite(y)) lua_pushnumber(state,y); else lua_pushnil(state);
        }
        return 1;
    });
    if (!dtm::vm::install(L,MLBind(),!readOnly)) return false;
    luaL_sandbox(L); luaL_sandboxthread(L);
    size_t size=0;
    auto* code=luau_compile(source,sizeof(source)-1,nullptr,&size);
    if (!code) return false;
    auto status=luau_load(L,"=DTM-read-only",code,size,0);
    free(code);
    return !status && !lua_pcall(L,0,2,0) && lua_isfunction(L,1) && lua_isfunction(L,2);
}
inline void sample(uintptr_t site,uintptr_t vehicle) {
    static const MLApi* api=MLBind();
    if (failed || !site || !vehicle || !api || !api->luau) return;
#ifdef DTM_WATER_TRIAL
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
    auto snapshot=capture(site,*api);
    dtm::vm::Scope scope(snapshot);
    lua_pushvalue(L,1); lua_pushnumber(L,p[0]); lua_pushnumber(L,p[2]); lua_pushboolean(L,readOnly);
    int status=lua_pcall(L,3,9,0);
    activeSite=0;
    if (status) { ml_log("DTM Luau: %s",lua_tostring(L,-1)); failed=true; return; }
    char y[40]="nil",d[40]="nil";
    if (lua_isnumber(L,5)) snprintf(y,sizeof y,"%.3f",lua_tonumber(L,5));
    if (lua_isnumber(L,6)) snprintf(d,sizeof d,"%.5f",lua_tonumber(L,6));
    ml_log("DTM Luau: fps=%.1f tick_rate=%.1f height=%s water=%s grid=%ux%u controlled=%s machines=%d player=%d simulator=%d local=%d sdk_check=%d",
           lua_tonumber(L,3),lua_tonumber(L,4),y,d,width,height,lua_tostring(L,7) ?: "none",lua_tointeger(L,8),
           lua_tointeger(L,9),lua_isnumber(L,10)?lua_tointeger(L,10):-2,lua_toboolean(L,11),int(readOnly));
    lua_settop(L,2);
}
}
