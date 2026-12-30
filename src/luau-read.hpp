#pragma once
#include "luau-vm.hpp"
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
inline bool finite(const Point& p) {
    return std::isfinite(float(p[0])) && std::isfinite(float(p[1])) && std::isfinite(float(p[2]));
}
inline void point(lua_State* L,const Point& p) {
    if (finite(p)) lua_pushvector(L,float(p[0]),float(p[1]),float(p[2])); else lua_pushnil(L);
}
inline void machine(lua_State* L,const Machine* m) {
    if (!m) { lua_pushnil(L); return; }
    lua_createtable(L,0,2);
    lua_pushstring(L,m->name.c_str()); lua_setfield(L,-2,"name");
    point(L,m->position); lua_setfield(L,-2,"position");
}
inline int machines(void* p) {
    auto L=state(p);
    lua_createtable(L,live ? int(live->machines.size()) : 0,0);
    int index=0;
    if (live) for (auto& m:live->machines) {
        machine(L,&m); lua_rawseti(L,-2,++index);
    }
    return 1;
}
inline const Machine* lookup(lua_State* L) {
    auto name=luaL_checkstring(L,1);
    return live ? live->find(name) : nullptr;
}
inline int nearest(void* p) {
    auto L=state(p);
    luaL_checkany(L,1);
    const char* part=lua_type(L,2)==LUA_TSTRING ? lua_tostring(L,2) : nullptr;
    Point query{};
    for (int i=0;i<3;++i) {
        const char* keys[]={"x","y","z"};
        lua_getfield(L,1,keys[i]); query[i]=luaL_checknumber(L,-1); lua_pop(L,1);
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
    lua_pushnumber(L,distance); return 2;
}
inline int session(void* p) {
    auto L=state(p);
    lua_createtable(L,0,3);
    lua_pushboolean(L,!live || live->online); lua_setfield(L,-2,"online");
    lua_pushboolean(L,live && live->host()); lua_setfield(L,-2,"host");
    lua_pushinteger(L,live ? live->player : -1); lua_setfield(L,-2,"player");
    return 1;
}
inline void registerReadServices() {
    add("loader","loader","session",session);
    add("loader","loader","is_host",[](void* p){lua_pushboolean(state(p),live && live->host());return 1;});
    add("loader","loader","controlled",[](void* p){
        if (live && !live->controlled.empty()) lua_pushstring(state(p),live->controlled.c_str()); else lua_pushnil(state(p));
        return 1;
    });
    add("loader","loader","player_pos",[](void* p){
        if (live) point(state(p),live->playerPos); else lua_pushnil(state(p));
        return 1;
    });
    add("loader","loader","simulator",[](void* p){
        const auto m=lookup(state(p));
        if (m && m->simulator>=-1) lua_pushinteger(state(p),m->simulator); else lua_pushnil(state(p));
        return 1;
    });
    add("loader","loader","simulated_here",[](void* p){
        const auto m=lookup(state(p));
        lua_pushboolean(state(p),m && m->simulator>=0 && m->simulator==live->player); return 1;
    });
    add("loader","world","machines",machines);
    add("loader","world","find",[](void* p){machine(state(p),lookup(state(p)));return 1;});
    add("loader","world","nearest",nearest);
}
}
