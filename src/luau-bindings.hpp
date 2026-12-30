#pragma once
// Cooperative provider side only. No Luau headers, private VM addresses,
// bytecode or VM layouts here. The owner supplies a writable, fresh environment
// during its own setup and freezes it before permitting script execution.
#include "modloader.h"
#include <cstring>
#include <map>
#include <string>
#include <string_view>

namespace dtm::vm {
using Fn=int(*)(void*);
struct Entry {std::string owner; Fn fn;};
using Registry=std::map<std::string,std::map<std::string,Entry>>;
inline Registry& functions() {static Registry registry; return registry;}
inline bool reserved(std::string_view lib,std::string_view key) {
    for (auto s:{"machine","math","string","table","coroutine","utf8","bit32","buffer","vector","os","debug","_G","print","require","store","tune"})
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
// All calls on the provider's registration thread. 'env' is a positive stack
// index in the owner's VM. Never call for untrusted scripts, a running script,
// or a frozen environment. Do not retain the state after this call.
enum class Access { disabled, queries, worldEdits };
inline bool installEnvironment(void* L,int env,const MLApi* api,Access access) {
    if (access!=Access::queries && access!=Access::worldEdits) return false;
    if (!api || 4 > api->version || !api->luau || !L) return false;
    const auto& l=*api->luau;
    if (!l.gettop || !l.settop || !l.type || !l.getfield || !l.setfield || !l.createtable || !l.pushstring || !l.pushcclosurek) return false;
    int top=l.gettop(L);
    if (env<=0 || env>top || l.type(L,env)!=6) return false;
    // Check ALL names before publishing the first table, including inherited
    // globals. Never overwrite the owner's libraries, even with an empty table.
    for (const auto& entry:functions()) {
        l.getfield(L,env,entry.first.c_str());
        bool free=l.type(L,-1)==0;
        l.settop(L,top);
        if (!free) return false;
    }
    for (const auto& [lib,entries]:functions()) {
        l.createtable(L,0,int(entries.size())+3);
        if (lib=="loader") {
            l.pushstring(L,api->loader_version); l.setfield(L,-2,"version");
            l.pushstring(L,api->game_id); l.setfield(L,-2,"game_id");
            l.pushstring(L,api->game_version); l.setfield(L,-2,"game_version");
        }
        for (const auto& [name,entry]:entries) {
            if (access!=Access::worldEdits && ((lib=="terrain" && (name=="add_water" || name=="remove_water")) ||
                (lib=="world" && name=="move"))) continue;
            l.pushcclosurek(L,entry.fn,name.c_str(),0,nullptr);
            l.setfield(L,-2,name.c_str());
        }
        l.setfield(L,env,lib.c_str());
    }
    return l.gettop(L)==top;
}
}
