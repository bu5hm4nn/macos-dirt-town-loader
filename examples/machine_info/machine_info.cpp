// Read-only single-source plugin for Windows and macOS. No host-specific headers.
#include <stdio.h>
#include "modloader.h"
#include <string.h>

namespace {
constexpr char id[] = "machine_info";
const MLApi* api;
bool visible = true;
char last[201]{};
ULONGLONG updated;

void tick(uintptr_t site) {
    if (api->KeyPressed(id,"display")) {
        visible = !visible;
        api->Toast(visible ? "Machine info on" : "Machine info off");
    }
    if (!visible || !site) return;
    auto machine = api->Controlled(site);
    if (!machine) { last[0] = 0; return; }
    char name[201]{};
    if (!api->MachineName(machine,name,sizeof name)) return;
    bool changed = strcmp(last,name) != 0;
    ULONGLONG now = GetTickCount64();
    if (!changed && now-updated < 100) return;
    updated = now;
    if (changed) {
        snprintf(last,sizeof last,"%s",name);
        api->Log(id,"controlled: %s",name);
    }
    char state[112] = "Position unavailable";
    double xyz[3]{};
    if (api->PlayerPos(site,xyz))
        snprintf(state,sizeof state,"X %.1f   Y %.1f   Z %.1f m",xyz[0],xyz[1],xyz[2]);
    char key[24]{};
    api->KeyName(id,"display",key,sizeof key);
    MLCard card{};
    card.title = "Machine info";
    card.state = name;
    card.hint = state;
    if (*key) { card.keys = 1; card.key[0] = key; card.what[0] = "Hide"; }
    api->Card(&card);
}
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    api = MLBind();
    if (!api) return TRUE;
    if (!api->Subscribe(id,ML_TICK,(void*)tick)) api->Log(id,"No site-step service; display unavailable");
    return TRUE;
}
