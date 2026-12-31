#pragma once
// Station orders and depot returns require in-game confirmation. No permanent
// removals or multiplayer. Never call the host with plugin-supplied pointers.
#include "gameplay.hpp"
#include "placement-search.hpp"
#include "services.hpp"
#include "../../bindings/macos/session.hpp"
#include "world.h"
#include "station.hpp"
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
    mutable std::vector<station::Quote> catalog{};
    mutable bool scanned=false;
    bool local() const {
        return site && pthread_main_np() && ml_site_now==site && ml_game_build()==0xCF5E3BC2u && dtm::localSession(site);
    }
    uintptr_t at(uint64_t id) const {
        if (!local() || !id) return 0;
        size_t count=0;
        auto list=ml_machines(site,&count);
        return list && count<=4096 && id<=count ? list[id-1] : 0;
    }
    const station::Quote* vehicle(uint64_t id) const {
        auto m=at(id);
        if (!m || ml_is_walker(m) || !station::source.catalog) return nullptr;
        if (!scanned) {catalog=station::catalog(station::source); scanned=true;}
        auto find=[&](std::string_view key)->const station::Quote* {
            for (const auto& row:catalog) if (row.id==key) return &row;
            return nullptr;
        };
        // A live instance can have a different name from its station row.
        // Prefer the game identity; never classify a bucket by a name prefix.
        const station::Quote* row=nullptr;
        if (station::source.rowOf) {
            auto key=station::source.rowOf(site,id-1);
            if (key && key->size()<=128) row=find(*key);
        }
        if (!row) {
            const auto& model=*reinterpret_cast<const std::string*>(m+sizeof(uintptr_t));
            std::string_view key=model;
            if (key.substr(0,10)=="delivered_") key.remove_prefix(10);
            row=find(key);
            auto sep=key.rfind('_');
            if (!row && sep!=key.npos && sep+1<key.size() && key.find_first_not_of("0123456789",sep+1)==key.npos)
                row=find(key.substr(0,sep));
        }
        return row && row->kind==0x100 && row->returnTab==0 ? row : nullptr;
    }
    const char* name(uint64_t id) const {
        auto m=at(id);
        if (!m || ml_is_walker(m)) return nullptr;
        const auto& model=*reinterpret_cast<const std::string*>(m+sizeof(uintptr_t));
        if (model.empty() || model.size()>200 || model.find('\0')!=model.npos) return nullptr;
        // The size table is a placement optimization, not the vehicle list.
        if (station::source.catalog && station::source.rowOf) return vehicle(id) ? model.c_str() : nullptr;
        return profile(model) || vehicle(id) ? model.c_str() : nullptr;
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
inline bool playing(unsigned* epoch=nullptr) {
    auto log=reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMRunLogV1"));
    const char* path=log ? log() : nullptr;
    if (!path) return false;
    std::ifstream input(path);
    return input && dtm::gameplay(input,epoch);
}
// Copy only scalar observations. Re-resolve the model and slot at the next
// step; never reuse an old site or machine pointer, even for diagnostics.
struct Observation { uint64_t slot=0; Target target{}; double before=0; char model[201]{}; };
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
    if (!(std::abs(p[0])<100000 && std::abs(p[2])<100000)) return refuse("Invalid walker coordinates.");
    // For machines without a verified close-placement profile use the same
    // game-owned geometry search as nearby delivery. Never guess dimensions.
    if (!profile(s.name(id))) {
        auto nearby=station::source.nearby;
        size_t count=0; auto list=ml_machines(s.site,&count);
        if (!nearby || !list || count>4096) return refuse("Game placement search unavailable for this machine.");
        auto ref=std::find(list,list+count,player);
        if (ref==list+count) return refuse("Walker no longer on site.");
        float x=NAN,z=NAN,yaw=NAN;
        if (nearby(s.site,id-1,size_t(ref-list),&x,&z,&yaw) || !std::isfinite(x) || !std::isfinite(z) ||
            !std::isfinite(yaw) || std::hypot(x-p[0],z-p[2])>500) return refuse("No clear spot nearby. Try more open ground.");
        target={x,z,yaw,((x-p[0])*f[0]+(z-p[2])*f[2])/length,((x-p[0])*f[2]-(z-p[2])*f[0])/length};
        return true;
    }
    // Reject the map edge and steep changes. This is not a collision test for
    // scenery: the operator must choose a clear area and an unattached vehicle.
    auto bytes=reinterpret_cast<const unsigned char*>(s.site+0x3708);
    int32_t x0,z0; uint32_t width,height; float cell;
    std::memcpy(&x0,bytes+0xac,4); std::memcpy(&z0,bytes+0xb0,4);
    std::memcpy(&width,bytes+0x8c,4); std::memcpy(&height,bytes+0x90,4); std::memcpy(&cell,bytes+0x9c,4);
    if (!(cell>=.05 && cell<=1) || width>16384 || height>16384) return refuse("Unsupported terrain grid.");
    double xmin=x0*double(cell),zmin=z0*double(cell);
    Search search{p[0],p[1],p[2],f[0]/length,f[2]/length,
        {xmin,zmin,xmin+width*cell,zmin+height*cell},footprint(s.name(id)),{}};
    size_t count=0;
    auto list=ml_machines(s.site,&count);
    if (!list || count>4096) return refuse("Machine list unavailable.");
    const auto moving=s.at(id);
    for (size_t i=0;i<count;++i) if (list[i] && list[i]!=player && list[i]!=moving) {
        double q[3]{}; ml_pose(list[i],q);
        if (!std::isfinite(q[0]) || !std::isfinite(q[2])) return refuse("Cannot verify nearby machine positions.");
        if (std::hypot(q[0]-p[0],q[2]-p[2])>30) continue;
        auto size=footprint(s.name(i+1));
        double radius=ml_is_walker(list[i]) ? .6 : (size.halfWidth>0 ? size.radius() : 8.);
        search.obstacles.push_back({q[0],q[2],radius});
    }
    if (auto reason=search.find(target,[&](double x,double z){return ml_ground(s.site,float(x),float(z));}))
        return refuse(reason);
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
    ml_log("DTM: placement submitted for slot %llu, origin %.2f m ahead, %.2f m lateral",(unsigned long long)id,t.ahead,t.side);
    return 1;
}
inline thread_local station::Permit permit;
inline thread_local std::vector<station::Quote> offerings;
inline thread_local std::string orderStatus;
inline thread_local int delivered=-1;
struct OrderReadback {
    int slot=-1, before=0;
    double fee=0;
    std::string id;
    uint64_t generation=0;
    bool nearby=false,newSlot=false;
    unsigned epoch=0;
};
inline bool ownedRow(int slot,const std::string& id) {
    auto& source=station::source;
    if (slot<0 || slot>=4096 || !current.local() || !source.owned || !source.rowOf) return false;
    auto m=current.at(uint64_t(slot)+1);
    if (!m || ml_is_walker(m) || m==ml_controlled(current.site) || !source.owned(current.site,slot)) return false;
    auto row=source.rowOf(current.site,slot);
    return row && *row==id;
}
inline bool hasStation() {
    auto m=current.walker();
    if (!m || !station::source.station) return false;
    alignas(32) double p[4]{}; ml_pose(m,p);
    return std::isfinite(p[0]) && std::isfinite(p[2]) && station::source.station(current.site,p,0);
}
// Send back addresses a live instance, never the nearest copy of a class.
// Keep the raw slot, station ID and full instance name through confirmation.
inline std::string returnName(int slot,const std::string& id) {
    if (!current.walker() || !ownedRow(slot,id)) return {};
    auto api=MLBind();
    char name[201]{};
    if (!api || !api->MachineName) return {};
    int length=api->MachineName(current.at(uint64_t(slot)+1),name,sizeof name);
    return length>0 && length<int(sizeof name) && std::strlen(name)==size_t(length) ? name : "";
}
inline thread_local int returnTarget=-1;
inline thread_local std::string returnInstance;
inline bool returnAllowed(uint64_t id) {
    return permit.action==station::Action::sendBack && current.generation && permit.generation==current.generation &&
        current.opened && returnTarget>=0 && id==uint64_t(returnTarget)+1 && !returnInstance.empty() &&
        returnName(returnTarget,permit.expected.id)==returnInstance;
}
inline int sendBack(uint64_t id) {
    if (!current.closed || !returnAllowed(id) || !playing()) return 0;
    current.closed=false;
    const int slot=returnTarget;
    const auto instance=returnInstance;
    permit={}; returnTarget=-1; returnInstance.clear();
    auto& src=station::source;
    if (!src.sendCheck || !src.send) return 0;
    if (auto refusal=src.sendCheck(current.site,0,slot)) {orderStatus=station::text(refusal,220);return 0;}
    int result=src.send(current.site,slot,&orderStatus);
    ml_log("DTM station: send back %s slot=%d result=%d",instance.c_str(),slot,result);
    delivered=result;
    return result>=0;
}
inline thread_local OrderReadback receipt;
inline void observeOrder() {
    if (receipt.slot == -1) return;
    auto sample=receipt; receipt={};
    unsigned epoch=0;
    if (current.generation!=sample.generation+1 || !current.local() || !station::source.count ||
        !playing(&epoch) || !epoch || epoch!=sample.epoch) {
        ml_log("DTM station: delivery readback unavailable"); return;
    }
    auto m=current.at(uint64_t(sample.slot)+1);
    auto api=MLBind();
    char name[201]{};
    bool found=m && api && api->MachineName && api->MachineName(m,name,sizeof name)>0;
    bool owned=sample.newSlot && ownedRow(sample.slot,sample.id);
    ml_log("DTM station: next step order=%s quoted=%.2f slot=%d machine=%s vehicles=%d->%d new=%d owned=%d",
           sample.id.c_str(),sample.fee,sample.slot,found?name:"unknown",sample.before,station::source.count(current.site),int(sample.newSlot),int(owned));
    if (!sample.nearby) return;
    auto fallback=[](const char* reason){
        ml_log("DTM station: %s; left at game delivery spot",reason);
        if (auto a=MLBind(); a && a->Toast) a->Toast("Ordered. Left at the game's delivery spot.");
    };
    auto walker=current.walker();
    if (!owned || !walker || !station::source.nearby) return fallback("Unconfirmed new machine or player");
    double pos[3]{},ref[3]{}; ml_pose(m,pos); ml_pose(walker,ref);
    double distance=std::hypot(pos[0]-ref[0],pos[2]-ref[2]);
    if (!std::isfinite(distance)) return fallback("Invalid position");
    if (distance<=30.) {ml_log("DTM station: already nearby (%.1f m)",distance);return;}
    size_t count=0; auto list=ml_machines(current.site,&count);
    if (!list || count>4096) return fallback("Invalid roster");
    auto it=std::find(list,list+count,walker);
    if (it==list+count) return fallback("No local walker");
    float x=NAN,z=NAN,yaw=NAN;
    // Ask the game to test the delivered machine's own geometry. No profile
    // whitelist and no guessed radius for Workshop machines or attachments.
    if (station::source.nearby(current.site,sample.slot,size_t(it-list),&x,&z,&yaw) ||
        !std::isfinite(x) || !std::isfinite(z) || !std::isfinite(yaw) ||
        std::hypot(x-ref[0],z-ref[2])>500 || !ownedRow(sample.slot,sample.id) ||
        current.at(uint64_t(sample.slot)+1)!=m || ml_place(current.site,m,x,z,yaw)!=0)
        return fallback("No verified clear location");
    ml_log("DTM station: placed new %s beside player at %.1f, %.1f",sample.id.c_str(),x,z);
}
inline bool canOrder() {
    return (permit.action==station::Action::bring || permit.action==station::Action::station) &&
        station::source.order && current.walker() && current.opened &&
        permit.generation==current.generation && permit.generation && playing();
}
inline int deliver(const char* model) {
    if (!current.closed || !canOrder()) return 0;
    current.closed=false;
    orderStatus.clear();
    if (permit.action==station::Action::station && !hasStation()) {
        orderStatus="No forward station. Use Bring to me."; return 0;
    }
    unsigned epoch=0;
    if (!playing(&epoch) || !epoch) return 0;
    size_t count=0; auto list=ml_machines(current.site,&count);
    if (!list || count>4096) return 0;
    std::vector<bool> occupied(count);
    for (size_t i=0;i<count;++i) occupied[i]=list[i]!=0;
    delivered=permit.deliver(station::source,current.site,current.generation,model,orderStatus);
    if (delivered>=0) receipt={delivered,permit.expected.vehicles,permit.expected.price,permit.expected.id,
        current.generation,permit.action==station::Action::bring,size_t(delivered)>=count || !occupied[delivered],epoch};
    ml_log("DTM station: order %s result=%d",model,delivered);
    return delivered>=0;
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
        w.name=[](uint64_t id){return returnAllowed(id) ? permit.expected.id.c_str() : current.name(id);};
        w.canChange=[](uint64_t id){return int(id ? (permit.action==station::Action::sendBack ? returnAllowed(id) : current.allowed(id)) : canOrder());};
        if (station::source.send) w.sendBack=sendBack;
        if (station::source.catalog) {
            w.catalogSize=[] {return uint32_t(offerings.size());};
            w.catalogName=[](uint32_t slot)->const char* {return slot<offerings.size() ? offerings[slot].id.c_str() : nullptr;};
            if (station::source.order) w.deliver=deliver;
        }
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
    observeOrder();
    fn();
    permit={}; offerings.clear(); returnTarget=-1; returnInstance.clear();
    current={};
}
}
