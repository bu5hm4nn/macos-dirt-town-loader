#pragma once
// Only for a Luau VM built and owned by this host. Never pass a game-owned
// lua_State to these functions. The upstream v5 headers remain unchanged.
#include "modloader.h"
#include "lua.h"
#include "lualib.h"
#include <cstdarg>
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <string_view>

namespace dtm::vm {
static_assert(LUA_TNUMBER==3 && LUA_TVECTOR==4 && LUA_TSTRING==5 && LUA_TTABLE==6 && LUA_VECTOR_SIZE==3);
using Fn=int(*)(void*);
inline lua_State* state(void* p) {return static_cast<lua_State*>(p);}
// Keep the SDK pointer in the last private upvalue. This preserves the
// plugin's own upvalue indices and avoids calling through a mismatched ABI.
inline int thunk(lua_State* L) {
    lua_Debug info{};
    if (!lua_getinfo(L,0,"u",&info) || !info.nupvals) luaL_error(L,"missing native callback");
    auto fn=static_cast<Fn*>(lua_touserdata(L,lua_upvalueindex(info.nupvals)));
    if (!fn || !*fn) luaL_error(L,"invalid native callback");
    return (*fn)(L);
}
inline void closure(void* p,Fn fn,const char* name,int n,void* continuation) {
    auto L=state(p);
    if (!fn || n<0 || n>=255 || n>lua_gettop(L)) luaL_error(L,"invalid native closure");
    luaL_checkstack(L,2,"native closure");
    new(lua_newuserdata(L,sizeof(Fn))) Fn(fn);
    lua_pushcclosurek(L,thunk,name,n+1,reinterpret_cast<lua_Continuation>(continuation));
}
inline int raise(void* p,const char* format,...) {
    auto L=state(p);
    luaL_where(L,1);
    va_list args;
    va_start(args,format);
    lua_pushvfstring(L,format,args);
    va_end(args);
    lua_concat(L,2);
    lua_error(L);
}
inline const MLLuau* stack() {
    static const MLLuau methods=[] {
        MLLuau t{};
        t.gettop=[](void* p){return lua_gettop(state(p));};
        t.settop=[](void* p,int i){lua_settop(state(p),i);};
        t.type=[](void* p,int i){return lua_type(state(p),i);};
        t.typename_=[](void* p,int type){return lua_typename(state(p),type);};
        t.pushvalue=[](void* p,int i){lua_pushvalue(state(p),i);};
        t.pushnil=[](void* p){lua_pushnil(state(p));};
        t.pushnumber=[](void* p,double n){lua_pushnumber(state(p),n);};
        t.pushinteger=[](void* p,int n){lua_pushinteger(state(p),n);};
        t.pushboolean=[](void* p,int b){lua_pushboolean(state(p),b);};
        t.pushstring=[](void* p,const char* s){lua_pushstring(state(p),s);};
        t.pushlstring=[](void* p,const char* s,size_t n){lua_pushlstring(state(p),s,n);};
        t.pushvector=[](void* p,float x,float y,float z){lua_pushvector(state(p),x,y,z);};
        t.pushcclosurek=closure;
        t.createtable=[](void* p,int n,int h){lua_createtable(state(p),n,h);};
        t.getfield=[](void* p,int i,const char* key){lua_getfield(state(p),i,key);};
        t.setfield=[](void* p,int i,const char* key){lua_setfield(state(p),i,key);};
        t.rawget=[](void* p,int i){lua_rawget(state(p),i);};
        t.rawset=[](void* p,int i){lua_rawset(state(p),i);};
        t.toboolean=[](void* p,int i){return lua_toboolean(state(p),i);};
        t.checknumber=[](void* p,int i){return luaL_checknumber(state(p),i);};
        t.checkinteger=[](void* p,int i){return luaL_checkinteger(state(p),i);};
        t.checklstring=[](void* p,int i,size_t* n){return luaL_checklstring(state(p),i,n);};
        t.checktype=[](void* p,int i,int type){luaL_checktype(state(p),i,type);};
        t.checkany=[](void* p,int i){luaL_checkany(state(p),i);};
        t.tolstring=[](void* p,int i,size_t* n){return luaL_tolstring(state(p),i,n);};
        t.error=raise;
        return t;
    }();
    return &methods;
}

// Registration and script creation run on the provider's main thread. Each
// environment receives a snapshot. Retirement cannot invalidate old closures.
struct Entry {std::string owner; Fn fn;};
using Registry=std::map<std::string,std::map<std::string,Entry>>;
inline Registry& functions() {static Registry registry; return registry;}
inline bool reserved(std::string_view lib,std::string_view key) {
    for (auto s:{"machine","math","string","table","coroutine","utf8","bit32","buffer","vector","os","debug","_G","print","require","store"})
        if (lib==s) return true;
    if (lib=="loader") for (auto s:{"log","toast","player_pos","controlled","version","game_id","game_version","spawn","key_held","key_pressed","show","marker","session","is_host","simulator","simulated_here","gauge","stats"}) if (key==s) return true;
    if (lib=="world") for (auto s:{"tick","weather","machines","find","nearest","info","set_weather","move","money","add_money","remove","jobs","complete_job","events"}) if (key==s) return true;
    if (lib=="terrain") for (auto s:{"height","material","dig","fill","flatten","water","add_water","remove_water"}) if (key==s) return true;
    return false;
}
inline int add(const char* owner,const char* lib,const char* key,Fn fn) {
    if (!owner || !*owner || !lib || !*lib || !key || !*key || !fn) return 0;
    if (std::strcmp(owner,"loader") && reserved(lib,key)) return 0;
    return functions()[lib].emplace(key,Entry{owner,fn}).second;
}
inline void retire(const char* owner) {
    if (!owner || !std::strcmp(owner,"loader")) return;
    for (auto it=functions().begin();it!=functions().end();) {
        auto& table=it->second;
        for (auto f=table.begin();f!=table.end();) {
            if (f->second.owner==owner) f=table.erase(f); else ++f;
        }
        if (table.empty()) it=functions().erase(it); else ++it;
    }
}
inline bool install(lua_State* L,const MLApi* api,bool allowWaterEdits) {
    if (!api || !L) return false;
    int top=lua_gettop(L);
    for (const auto& [lib,entries]:functions()) {
        lua_getglobal(L,lib.c_str());
        bool free=lua_isnil(L,-1); lua_pop(L,1);
        if (!free) return false; // never replace an existing global
    }
    for (const auto& [lib,entries]:functions()) {
        lua_newtable(L);
        if (lib=="loader") {
            lua_pushstring(L,api->loader_version); lua_setfield(L,-2,"version");
            lua_pushstring(L,api->game_id); lua_setfield(L,-2,"game_id");
            lua_pushstring(L,api->game_version); lua_setfield(L,-2,"game_version");
        }
        for (const auto& [name,entry]:entries) {
            if (!allowWaterEdits && lib=="terrain" && (name=="add_water" || name=="remove_water")) continue;
            closure(L,entry.fn,name.c_str(),0,nullptr);
            lua_setfield(L,-2,name.c_str());
        }
        lua_setglobal(L,lib.c_str());
    }
    return lua_gettop(L)==top;
}
}
