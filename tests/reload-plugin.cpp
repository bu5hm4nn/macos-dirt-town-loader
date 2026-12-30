// Same source builds with either Windows SDK. No macOS entry point here.
#include "modloader.h"
#include <cstdlib>
static const MLApi* api;
static unsigned count;
static void tick(uintptr_t) { api->Log(ID,"tick build=%d count=%u",BUILD,++count); }
static void frame(uintptr_t) { api->Log(ID,"frame build=%d",BUILD); }
#if BUILD == 1
__declspec(dllexport) void MLUnload(void) {
    api->Log(ID,"cleanup build=1");
    api->SetSetting(ID,"greeting","persisted");
}
#endif
BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID) {
    if (why==DLL_PROCESS_DETACH && api) api->Log(ID,"detach build=%d",BUILD);
    if (why!=DLL_PROCESS_ATTACH) return TRUE;
    api=MLBind();
    if (!api || api->version!=5) return FALSE;
    char value[64]{};
    api->Setting(ID,"greeting",value,sizeof value);
    api->Log(ID,"attach build=%d greeting=%s",BUILD,value);
    if (api->luau) {
        if (std::getenv("PIN_HOOK")) {
            static void* original=nullptr;
            if (!api->HookCall(ID,100,101,(void*)tick,&original)) return FALSE;
        } else if (!api->LuauFunction(ID,"hello","version",[](void*){return BUILD;})) return FALSE;
    }
    if (!api->Subscribe(ID,ML_TICK,(void*)tick) || !api->Subscribe(ID,ML_FRAME,(void*)frame)) return FALSE;
    return BUILD!=4;
}
