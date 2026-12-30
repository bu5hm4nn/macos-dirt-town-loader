#pragma once
#include "luau-bindings.hpp"
#include <array>
#include <cmath>
#include <vector>

namespace dtm::vm {
// Values only. No machine, site or provider pointers are handed to scripts.
using Point=std::array<double,3>;
struct Machine { std::string name; Point position; int simulator; };
struct Snapshot {
    std::vector<Machine> machines;
    std::string controlled;
    Point playerPos{NAN,NAN,NAN};
    int player=-1;
    bool online=true;
    bool host() const { return player>=0 && (!online || player==0); }
    const Machine* find(const char* name) const {
        for (auto& m:machines) if (m.name==name) return &m;
        return nullptr;
    }
};
inline thread_local const Snapshot* live=nullptr;
struct Scope {
    const Snapshot* previous=live;
    explicit Scope(const Snapshot& snapshot) {live=&snapshot;}
    ~Scope(){live=previous;}
    Scope(const Scope&)=delete;
};
// One permanent v5 method table per provider, never a guess about a foreign VM.
inline const MLLuau* methods=nullptr;
inline bool finite(const Point& p) {
    return std::isfinite(float(p[0])) && std::isfinite(float(p[1])) && std::isfinite(float(p[2]));
}
inline void point(void* L,const Point& p) {
    if (finite(p)) methods->pushvector(L,float(p[0]),float(p[1]),float(p[2])); else methods->pushnil(L);
}
inline void machine(void* L,const Machine* m) {
    if (!m) { methods->pushnil(L); return; }
    methods->createtable(L,0,2);
    methods->pushstring(L,m->name.c_str()); methods->setfield(L,-2,"name");
    point(L,m->position); methods->setfield(L,-2,"position");
}
inline int machines(void* L) {
    methods->createtable(L,live ? int(live->machines.size()) : 0,0);
    int index=0;
    if (live) for (auto& m:live->machines) {
        methods->pushinteger(L,++index); machine(L,&m); methods->rawset(L,-3);
    }
    return 1;
}
inline const Machine* lookup(void* L) {
    auto name=methods->checklstring(L,1,nullptr);
    return live ? live->find(name) : nullptr;
}
inline int nearest(void* L) {
    methods->checkany(L,1);
    const int top=methods->gettop(L);
    const char* part=top>=2 && methods->type(L,2)==5 ? methods->checklstring(L,2,nullptr) : nullptr;
    Point query{};
    constexpr const char* keys[]={"x","y","z"};
    for (int i=0;i<3;++i) {
        methods->getfield(L,1,keys[i]); query[i]=methods->checknumber(L,-1); methods->settop(L,top);
    }
    const Machine* best=nullptr;
    double distance=INFINITY;
    if (live && finite(query)) for (auto& m:live->machines) {
        if (!finite(m.position) || (part && m.name.find(part)==std::string::npos)) continue;
        double d=std::hypot(m.position[0]-query[0],m.position[1]-query[1],m.position[2]-query[2]);
        if (d<distance) { best=&m; distance=d; }
    }
    machine(L,best);
    if (!best) return 1;
    methods->pushnumber(L,distance); return 2;
}
inline int session(void* L) {
    methods->createtable(L,0,3);
    methods->pushboolean(L,!live || live->online); methods->setfield(L,-2,"online");
    methods->pushboolean(L,live && live->host()); methods->setfield(L,-2,"host");
    methods->pushinteger(L,live ? live->player : -1); methods->setfield(L,-2,"player");
    return 1;
}
inline bool registerReadServices(const MLApi* api) {
    if (!api || api->version<4 || !api->luau) return false;
    if (methods) return methods==api->luau;
    methods=api->luau;
    add("loader","loader","session",session);
    add("loader","loader","is_host",[](void* L){methods->pushboolean(L,live && live->host());return 1;});
    add("loader","loader","controlled",[](void* L){
        if (live && !live->controlled.empty()) methods->pushstring(L,live->controlled.c_str()); else methods->pushnil(L);
        return 1;
    });
    add("loader","loader","player_pos",[](void* L){
        if (live) point(L,live->playerPos); else methods->pushnil(L);
        return 1;
    });
    add("loader","loader","simulator",[](void* L){
        const auto m=lookup(L);
        if (m && m->simulator>=-1) methods->pushinteger(L,m->simulator); else methods->pushnil(L);
        return 1;
    });
    add("loader","loader","simulated_here",[](void* L){
        const auto m=lookup(L);
        methods->pushboolean(L,m && m->simulator>=0 && m->simulator==live->player); return 1;
    });
    add("loader","world","machines",machines);
    add("loader","world","find",[](void* L){machine(L,lookup(L));return 1;});
    add("loader","world","nearest",nearest);
    return true;
}
}
