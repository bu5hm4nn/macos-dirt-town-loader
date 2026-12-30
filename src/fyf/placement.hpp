#pragma once
// Opt-in experiment for existing stock machines. No orders, removals, station
// transactions or multiplayer. Never call the host with plugin-supplied pointers.
#include "gameplay.hpp"
#include "services.hpp"
#include "session.hpp"
#include "world.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <dlfcn.h>
#include <pthread.h>

extern "C" int ml_place(uintptr_t,uintptr_t,float,float,float);
namespace placement {
struct Scope {
    uintptr_t site=0;
    uint64_t generation=0;
    bool opened=false,closed=false;
    bool local() const {
        return site && pthread_main_np() && ml_site_now==site && ml_game_build()==0xCF5E3BC2u && dtm::localSession(site);
    }
    uintptr_t at(uint64_t id) const {
        if (!local() || !id) return 0;
        size_t count=0;
        auto list=ml_machines(site,&count);
        return list && count<=4096 && id<=count ? list[id-1] : 0;
    }
    const char* name(uint64_t id) const {
        auto m=at(id);
        if (!m || ml_is_walker(m)) return nullptr;
        const auto& model=*reinterpret_cast<const std::string*>(m+sizeof(uintptr_t));
        if (model!="dozer" && model!="large_loader" && model!="hauler" && model!="hauler_2") return nullptr;
        return model.c_str();
    }
    uintptr_t walker() const {
        if (!local()) return 0;
        auto player=ml_controlled(site);
        if (!player) return 0;
        size_t count=0;
        auto list=ml_machines(site,&count);
        if (!list || count>4096) return 0;
        for (size_t i=0;i<count;++i) if (list[i]==player && ml_is_walker(player)) return player;
        return 0;
    }
    bool allowed(uint64_t id) const { return walker() && name(id) && at(id)!=ml_controlled(site); }
};
inline thread_local Scope current;
inline bool playing() {
    auto log=reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMRunLogV1"));
    const char* path=log ? log() : nullptr;
    if (!path) return false;
    std::ifstream input(path);
    return input && dtm::gameplay(input);
}
struct Target { float x,z,yaw; };
// Copy only scalar observations. Re-resolve the model and slot at the next
// step; never reuse an old site or machine pointer, even for diagnostics.
struct Observation { uint64_t slot=0; Target target{}; double before=0; char model[32]{}; };
inline thread_local Observation pending;
inline void observe() {
    if (!pending.slot) return;
    auto sample=pending; pending={};
    const char* model=current.name(sample.slot);
    if (!model || std::strcmp(model,sample.model) || !current.allowed(sample.slot)) {
        ml_log("DTM: placement readback unavailable (site, slot or authority changed)"); return;
    }
    double p[3]{}; ml_pose(current.at(sample.slot),p);
    double after=std::hypot(p[0]-sample.target.x,p[2]-sample.target.z);
    ml_log("DTM: placement %s slot=%llu distance to target before=%.2f m next step=%.2f m",
           model,(unsigned long long)sample.slot,sample.before,after);
}
inline thread_local const char* message=nullptr;
inline bool refuse(const char* reason) { message=reason; return false; }
inline bool destination(const Scope& s,uint64_t id,Target& target) {
    message=nullptr;
    if (!s.allowed(id)) return refuse("Stand on foot in single player with an eligible machine.");
    double p[3]{}; float f[3]{};
    auto player=s.walker();
    ml_pose(player,p); ml_forward(player,f);
    double length=std::hypot(f[0],f[2]);
    if (!(length>.1 && length<1.1) || !std::isfinite(p[1])) return refuse("Walker direction unavailable. Walk forward and retry.");
    target={float(p[0]+12*f[0]/length),float(p[2]+12*f[2]/length),std::atan2(f[0],f[2])};
    if (!(std::abs(target.x)<100000 && std::abs(target.z)<100000)) return refuse("Invalid target coordinates.");
    // Reject the map edge and steep changes. This is not a collision test for
    // scenery: the operator must choose a clear area and an unattached vehicle.
    auto bytes=reinterpret_cast<const unsigned char*>(s.site+0x3708);
    int32_t x0,z0; uint32_t width,height; float cell;
    std::memcpy(&x0,bytes+0xac,4); std::memcpy(&z0,bytes+0xb0,4);
    std::memcpy(&width,bytes+0x8c,4); std::memcpy(&height,bytes+0x90,4); std::memcpy(&cell,bytes+0x9c,4);
    if (!(cell>=.05 && cell<=1) || width>16384 || height>16384) return refuse("Unsupported terrain grid.");
    double x=target.x-x0*double(cell),z=target.z-z0*double(cell);
    if (x<6 || z<6 || x+6>width*cell || z+6>height*cell) return refuse("Target too close to the map edge. Face inland.");
    float ground=ml_ground(s.site,target.x,target.z);
    if (!std::isfinite(ground)) return refuse("Ground height unavailable at the target.");
    if (std::abs(ground-p[1])>5) return refuse("Target height differs by more than 5 m. Find level ground.");
    for (int dx:{-4,0,4}) for (int dz:{-4,0,4}) {
        float y=ml_ground(s.site,target.x+dx,target.z+dz);
        if (!std::isfinite(y)) return refuse("Ground height unavailable around the target.");
        if (std::abs(y-ground)>1) return refuse("Target too steep: over 1 m of height change nearby.");
    }
    size_t count=0;
    auto list=ml_machines(s.site,&count);
    if (!list || count>4096) return refuse("Machine list unavailable.");
    for (size_t i=0;i<count;++i) if (list[i]) {
        double q[3]{}; ml_pose(list[i],q);
        double distance=std::hypot(q[0]-target.x,q[2]-target.z);
        if (!std::isfinite(distance)) return refuse("Cannot verify nearby machine positions.");
        if (distance<=8) return refuse(i+1==id ? "Selected machine is already within 8 m of the target." : "Another machine is within 8 m of the target.");
    }
    return true;
}
inline int bring(uint64_t id) {
    if (!current.closed || !current.opened) return 0;
    current.closed=false;
    Target t{};
    if (!playing()) return refuse("Cannot confirm single-player gameplay.");
    if (!destination(current,id,t)) return 0;
    auto machine=current.at(id);
    if (!machine) return refuse("Machine is no longer on the site.");
    double p[3]{}; ml_pose(machine,p);
    Observation sample{id,t,std::hypot(p[0]-t.x,p[2]-t.z),{}};
    const auto* name=current.name(id);
    if (!name || !current.allowed(id)) return refuse("Machine or session changed. Reopen the menu.");
    std::snprintf(sample.model,sizeof sample.model,"%s",name);
    if (ml_place(current.site,machine,t.x,t.z,t.yaw)!=0) {
        return refuse("The game declined placement.");
    }
    pending=sample;
    ml_log("DTM: placement submitted for slot %llu, 12 m ahead",(unsigned long long)id);
    message="Placement requested 12 m ahead.";
    return 1;
}
inline const DTMWorldV1* provider() {
    static const DTMWorldV1 table=[] {
        DTMWorldV1 w{};
        w.version=1; w.size=sizeof w;
        w.generation=[] { return current.local() ? current.generation : uint64_t(0); };
        w.slots=[] {
            size_t n=0;
            if (!current.walker() || !playing() || !ml_machines(current.site,&n) || n>4096) return 0u;
            return uint32_t(n);
        };
        w.machine=[](uint32_t slot) { return current.at(uint64_t(slot)+1) ? uint64_t(slot)+1 : 0; };
        w.name=[](uint64_t id){return current.name(id);};
        w.canChange=[](uint64_t id){return int(current.allowed(id));};
        w.menuOpen=[](int open){current.opened=true; current.closed=!open; ml_log("DTM: machine menu %s",open?"open":"closed");};
        w.bring=bring;
        return w;
    }();
    return &table;
}
inline void flush(uintptr_t site,void(*fn)()) {
    static uint64_t serial=0;
    if (!fn || !site || current.site) return;
    current={site,++serial,false,false};
    observe();
    fn();
    current={};
}
}
