#pragma once
// Only for a Luau VM built and owned by this host. Never pass a game-owned
// lua_State to these functions. The upstream v5 headers remain unchanged.
#include "luau-bindings.hpp"
#include "lua.h"
#include "lualib.h"
#include <cstdarg>
#include <cstring>
#include <new>

namespace dtm::vm {
static_assert(LUA_TNUMBER==3 && LUA_TVECTOR==4 && LUA_TSTRING==5 && LUA_TTABLE==6 && LUA_VECTOR_SIZE==3);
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

inline bool install(lua_State* L,const MLApi* api,bool allowEdits) {
    if (!L || !api || api->version<4 || api->luau!=stack() || lua_getreadonly(L,LUA_GLOBALSINDEX)) return false;
    lua_pushvalue(L,LUA_GLOBALSINDEX);
    bool ok=installEnvironment(L,lua_gettop(L),api,allowEdits ? Access::worldEdits : Access::queries);
    lua_pop(L,1);
    return ok;
}
}
