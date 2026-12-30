// Read-only MLApi v5 smoke test. Never retain site or machine handles.
#include "modloader.h"
#include <cstdio>
#include <cstring>
namespace {
constexpr char id[]="session_check";
const MLApi* api;
unsigned ticks,frames,gaps,unknown,local,errors;
char previous[160]{};
void inspect(uintptr_t site,bool frame) {
    if (frame) ++frames; else ++ticks;
    int player=99;
    int session=api->Session(&player);
    uintptr_t machine=site ? api->Controlled(site) : 0;
    int owner=api->Simulator(site,machine);
    if (session!=api->Session(nullptr)) ++errors;
    if (!site) {
        ++gaps;
        if (session!=1 || player!=-1 || owner!=-1) ++errors;
        return;
    }
    if (api->Simulator(site,0)!=-2 || api->Simulator(0,machine)!=-1) ++errors;
    if (!machine || session) {
        ++unknown;
        if (session!=1 || player!=-1 || owner!=(machine ? -1 : -2)) ++errors;
    } else {
        ++local;
        if (player!=0 || owner!=0) ++errors;
    }
    char name[96]="none";
    if (machine) api->MachineName(machine,name,sizeof name);
    char state[160];
    snprintf(state,sizeof state,"machine=%s session=%d player=%d simulator=%d",name,session,player,owner);
    if (strcmp(previous,state) || (!frame && ticks%600==0)) {
        api->Log(id,"%s ticks=%u frames=%u local=%u unknown=%u gaps=%u mismatches=%u",state,ticks,frames,local,unknown,gaps,errors);
        snprintf(previous,sizeof previous,"%s",state);
    }
}
void tick(uintptr_t site){inspect(site,false);}
void draw(uintptr_t site){inspect(site,true);}
}
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID) {
    if (reason!=DLL_PROCESS_ATTACH) return TRUE;
    api=MLBind();
    return api && api->version>=5 && api->Session && api->Simulator &&
        api->Subscribe(id,ML_TICK,(void*)tick) && api->Subscribe(id,ML_FRAME,(void*)draw);
}
