#include "../../src/events.hpp"
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>

namespace dtm::events {
namespace {
const MLApi* api=nullptr;
using HMODULE=Subscriber*;
using DWORD=unsigned long;
thread_local HMODULE registering=nullptr;
HMODULE OwnerOf(const void*) { return registering; }
void Log(const char* fmt,...) {
    char message[1024];
    va_list ap;
    va_start(ap,fmt); vsnprintf(message,sizeof message,fmt,ap); va_end(ap);
    api->Log("events","%s",message);
}
void Toast(const char* text) { api->Toast(text); }
void Sleep(unsigned ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
// Hook owners are refused by the Mac reload gate before DropModule. Avoid
// initialization-order dependencies when a plugin rejects during startup.
std::set<HMODULE>& hookOwners() {static std::set<HMODULE> pinned; return pinned;}
}
// Deliberately local to this translation unit. Catch C++ exceptions only;
// POSIX signals and invalid memory access are not Windows SEH exceptions.
#pragma push_macro("__try")
#undef __try
#define __try try
#define __except(filter) catch (...)
#define GetExceptionCode() 0UL
#define g_hookOwners hookOwners()
#include "events.inc"
#undef g_hookOwners
#undef GetExceptionCode
#undef __except
#pragma pop_macro("__try")

void initialize(const MLApi& table,const DTMBridge& bridge,uint32_t extra) {
    api=&table;
    for (int e=1;e<ML_EVENT_COUNT;++e)
        g_avail[e]=e==ML_TICK ? bridge.tick!=0 : e==ML_FRAME ? bridge.frame!=0 : (extra & (1u<<e))!=0;
}
const char* name(int event) { return event>0 && event<ML_EVENT_COUNT ? kNames[event] : ""; }
int add(Subscriber& owner,int event,void* fn) {
    if (!owner.name || event<=0 || event>=ML_EVENT_COUNT || !(owner.events & (1u<<event))) return 0;
    // Fault isolation uses Sub::mod, not the module handle. Avoid collisions
    // between different long folder IDs that share a 39-byte prefix.
    std::string label=owner.name;
    if (label.size()>=sizeof(Sub::mod)) {
        static unsigned next=0;
        if (!owner.serial) owner.serial=++next;
        label=label.substr(0,26)+"~"+std::to_string(owner.serial);
    }
    registering=&owner;
    auto result=ApiSubscribe(label.c_str(),event,fn);
    registering=nullptr;
    return result;
}
void pin(Subscriber& owner) { hookOwners().insert(&owner); }
bool rollback(Subscriber& owner) { return DropModule(&owner,nullptr); }
void Tick(uintptr_t site) {
    // The Mac provider owns script scopes. Do not retain a borrowed site in
    // the Windows Luau globals between callbacks.
    Each(ML_TICK,[&](Sub& s){ C1(s,ML_TICK,site); });
}
}
