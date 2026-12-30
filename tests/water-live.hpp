#pragma once
// Included by the diagnostic only; not shipped in either runtime or SDK.
#include "water-check.hpp"
#include <fstream>
namespace probe {
using SetDepth = void(*)(void*,uint32_t,float);
inline SetDepth setDepth;
inline water_check::Trial trial;
#ifdef DTM_POUR_200
inline water_check::Pour pour;
#endif
inline bool localSite() {
    if (!activeSite || !pthread_main_np() || ml_game_build()!=0xCF5E3BC2u) return false;
    auto s=reinterpret_cast<const unsigned char*>(activeSite);
    int32_t player=-1;
    std::memcpy(&player,s+0x14bd4,sizeof player);
    return player==0 && !s[0x15260] && !s[0x14b00] && !s[0x15262];
}
#ifdef DTM_WATER_MENU
}
#include "water-menu.hpp"
namespace probe {
#else
inline bool correctSave() {
    auto log=reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMRunLogV1"));
    const char* path=log ? log() : nullptr;
    if (!path) return false;
    std::ifstream input(path);
    return input && water_check::savedDemo(input);
}
#endif
inline int writable() { return trial.active && setDepth && localSite(); }
inline int queueSize(uint32_t* n) {
    if (!writable() || !n) return 0;
    auto count=field<uint64_t>(0x1e0);
    if (count>=65535) return 0;
    *n=uint32_t(count); return 1;
}
inline int writeCell(uint32_t x,uint32_t z,double value) {
    uint32_t n=0;
    double before=0;
    if (!queueSize(&n) || !depth(x,z,&before)) return 0;
#ifdef DTM_WATER_MENU
    if (!plan.claim(x,z,before,value)) return 0;
#elif defined(DTM_POUR_200)
    if (!pour.claim(int(x)-int(trial.x),int(z)-int(trial.z),value,before)) return 0;
#else
    if (!trial.allow(x,z,value,before)) return 0;
#endif
    trial.used=true;
    ++trial.writes;
    setDepth(reinterpret_cast<void*>(activeSite+0x3708),z*width+x,float(value));
    double after=0;
    if (!depth(x,z,&after) || after!=float(value)) return 0;
#ifdef DTM_WATER_MENU
    plan.verified+=std::abs(after-before)*plan.litresPerMetre;
#endif
    return 1;
}
#ifndef DTM_WATER_MENU
inline void checkWater(lua_State* L,const MLApi* api,double px,double pz) {
    auto note=[&](const char* msg){ ml_log("DTM water: %s",msg); api->Toast(msg); };
    if (trial.used) return note("Water check already ran");
    if (!setDepth) return note("Water writer unavailable on this build");
    if (!localSite()) return note("Requires a local single-player session");
    if (!correctSave()) return note("Load the saved Flower Hill copy (slot 2 only)");
    double x0,z0,cell,initial;
    uint32_t nx,nz;
    if (!grid(&x0,&z0,&cell,&nx,&nz) || !trial.arm(px,pz,x0,z0,cell,nx,nz)) return note("Unexpected terrain grid or position");
    uint32_t n=0;
    if (!queueSize(&n) || n>=65533 || !depth(trial.x,trial.z,&initial) || initial!=0) {
        trial.active=false; return note("Stand on dry ground and wait for pending edits");
    }
    double x=x0+(trial.x+0.5)*cell,z=z0+(trial.z+0.5)*cell;
#ifdef DTM_POUR_200
    using Plan=water_check::Pour;
    auto inspect=[&](double expected,double& litres) {
        litres=0;
        for (int j=-2;j<=2;++j) for (int i=-2;i<=2;++i) {
            if (!Plan::bit(i,j)) continue;
            double d=0;
            if (!depth(trial.x+i,trial.z+j,&d) || std::abs(d-expected)>1e-6) return false;
            litres+=d*cell*cell*1000;
        }
        return true;
    };
    double litres=0;
    if (n+Plan::count>=65535 || !inspect(0,litres)) {
        trial.active=false; return note("Need a dry 60 cm radius and free edit capacity");
    }
    lua_pushvalue(L,2); lua_pushnumber(L,x); lua_pushnumber(L,z);
    lua_pushnumber(L,Plan::amount);
    int status=lua_pcall(L,3,1,0);
    trial.active=false;
    double volume=!status && lua_isnumber(L,3) ? lua_tonumber(L,3) : -1;
    lua_settop(L,2);
    if (!trial.writes) return note("No water added; wait five seconds and retry");
    bool ok=inspect(Plan::amount,litres) && trial.writes==Plan::count &&
            std::abs(volume-0.2)<1e-6 && std::abs(litres-200)<0.001;
    ml_log("DTM water: pour writes=%u volume=%.8f m3 verified=%d readback=%.6f L",trial.writes,volume,int(ok),ok?litres:-1.);
    note(ok ? "Added 200 litres in Flower Hill slot 2" : "Pour incomplete or unverified; do not repeat");
#else
    // The test chunk is fixed and only these two exact writes are allowed.
    lua_pushvalue(L,2); lua_pushnumber(L,x); lua_pushnumber(L,z);
    int status=lua_pcall(L,2,4,0);
    double add=-1,mid=-1,remove=-1,final=-1;
    if (!status && lua_isnumber(L,3) && lua_isnumber(L,4) && lua_isnumber(L,5) && lua_isnumber(L,6)) {
        add=lua_tonumber(L,3); mid=lua_tonumber(L,4); remove=lua_tonumber(L,5); final=lua_tonumber(L,6);
    }
    lua_settop(L,2);
    if (trial.writes==1) writeCell(trial.x,trial.z,0); // bounded fallback if script failed
    trial.active=false;
    double actual=-1;
    bool restored=depth(trial.x,trial.z,&actual) && actual==0;
    bool ok=trial.writes==2 && !status && restored && std::abs(mid-0.01)<1e-6 && final==0 &&
        std::abs(add-0.000625)<1e-8 && std::abs(remove-add)<1e-8;
    ml_log("DTM water: writes=%u add=%.8f depth=%.6f remove=%.8f final=%.6f readback=%.6f",trial.writes,add,mid,remove,final,actual);
    if (!restored) return note("Water not confirmed restored; quit without saving");
    if (!trial.writes) return note("No edits sent; wait five seconds and retry");
    note(ok ? "Water check passed: dry cell restored" : "Water check inconclusive; cell is dry");
#endif
}
#endif
}
