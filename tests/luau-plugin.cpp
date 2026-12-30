// One Windows-style plugin source, compiled unchanged against both SDKs.
// This file deliberately uses only MLApi v5, not Luau or macOS headers.
#include "modloader.h"
#include <cstring>
namespace {
constexpr char id[]="sdk_check";
const MLLuau* lua;
int triple(void* L) {
    lua->pushinteger(L,3*lua->checkinteger(L,1));
    return 1;
}
int fail(void* L) { return lua->error(L,"sdk test %d",42); }
int inspect(void* L) {
    lua->checkany(L,1);
    lua->checktype(L,1,5);
    size_t n=0;
    auto s=lua->checklstring(L,1,&n);
    double value=lua->checknumber(L,2);
    int count=lua->gettop(L);
    lua->pushvalue(L,2);
    lua->tolstring(L,-1,nullptr);
    if (lua->type(L,-1)!=5 || std::strcmp(lua->typename_(L,3),"number")) return lua->error(L,"unexpected stack types");
    lua->settop(L,count);
    lua->createtable(L,0,6);
    lua->pushlstring(L,s,n); lua->setfield(L,-2,"bytes");
    lua->pushstring(L,"value"); lua->pushnumber(L,value); lua->rawset(L,-3);
    lua->pushstring(L,"value"); lua->rawget(L,-2);
    if (lua->checknumber(L,-1)!=value) return lua->error(L,"raw field mismatch");
    lua->settop(L,count+1);
    lua->getfield(L,-1,"bytes");
    if (lua->type(L,-1)!=5) return lua->error(L,"missing bytes");
    lua->settop(L,count+1);
    lua->pushboolean(L,lua->toboolean(L,3)); lua->setfield(L,-2,"enabled");
    lua->pushvector(L,1,2,3); lua->setfield(L,-2,"xyz");
    lua->pushnil(L); lua->setfield(L,-2,"missing");
    lua->pushvalue(L,1);
    lua->pushcclosurek(L,triple,"triple",1,nullptr); lua->setfield(L,-2,"triple");
    return 1;
}
}
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID) {
    if (reason!=DLL_PROCESS_ATTACH) return TRUE;
    auto api=MLBind();
    if (!api || api->version<5 || !api->luau || !api->LuauFunction) return FALSE;
    lua=api->luau;
    auto reg=api->LuauFunction;
    return reg(id,"sdk_check","inspect",inspect) && reg(id,"sdk_check","fail",fail) &&
        reg(id,"loader","sdk_triple",triple) && !reg(id,"sdk_check","inspect",fail) &&
        !reg(id,"machine","test",fail) && !reg(id,"world","move",fail) &&
        !reg(id,"loader","stats",fail) && !reg(id,"store","test",fail) &&
        !reg(id,"math","abs",fail) && !reg("loader","terrain","replace",fail) &&
        !reg("another_mod","test","fn",fail) && !reg(id,"","x",fail) && !reg(id,"x","fn",nullptr);
}
