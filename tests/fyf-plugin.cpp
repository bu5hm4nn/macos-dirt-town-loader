// Integration test for the Windows API plus the optional read-only fleet table.
#include "dtm_fleet.h"
#include <cassert>
#include <cstring>
static const MLApi* api;
static DTMVehicle previous;
static void tick(uintptr_t site) {
    auto f = DTMFleetBind();
    assert(f && !f->Drive && !f->OnDriveStep && !f->PickGround);
    uint32_t count = 0;
    assert(f->Count(site,&count) && count == 1);
    DTMVehicle id = 0;
    DTMVehicleState state{};
    assert(!f->At(site,count,&id) && f->At(site,0,&id) && id != previous);
    assert(!f->Read(site,previous,&state) && f->Read(site,id,&state));
    assert(state.valid == DTM_POSE && state.position.x == 2 && state.forward.z == 1);
    assert(!strcmp(state.model,"delivered_long_machine_name"));
    previous = id;
    DTMSurface surface{};
    assert(f->Surface(site,3,4,&surface) && surface.valid == DTM_HEIGHT && surface.height_m == 7);
    double screen[2]{};
    assert(!f->Project(site,&state.position,screen));
    assert(site && !api->Controlled(site+1));
    MLImGui gui{};
    assert(!api->ImGui(&gui));
    char name[64]{};
    double xyz[3]{};
    assert(!api->MachineName(99,name,sizeof name));
    uintptr_t machine = api->Controlled(site);
    int player=99;
    int online=api->Session(&player);
    assert(online==api->Session(nullptr));
    assert(api->Simulator(site+1,machine)==-1 && api->Simulator(site,99)==-2 && api->Simulator(site,0)==-2);
    if (!machine) assert(online==1 && player==-1);
    else if (online) {
        assert(player==-1 && api->Simulator(site,machine)==-1);
        api->Log("hello","unknown simulator");
    } else {
        assert(!player && api->Simulator(site,machine)==0);
        api->Log("hello","local simulator");
    }
    DTMVehicle active = 0;
    if (!machine) { assert(!f->Controlled(site,&active) && !api->PlayerPos(site,xyz)); api->Log("hello","no machine"); return; }
    assert(api->PlayerPos(site,xyz));
    if (xyz[0] == 1) assert(!f->Controlled(site,&active));
    else assert(f->Controlled(site,&active) && active == id);
    int n = api->MachineName(machine,name,sizeof name);
    assert(n > 0 && n == int(strlen(name)));
    char shortName[3]{};
    assert(api->MachineName(machine,shortName,3) == n && shortName[2] == 0);
    api->Log("hello","%s at %.0f %.0f %.0f",name,xyz[0],xyz[1],xyz[2]);
}
static void frame(uintptr_t site) {
    MLImGui gui{};
    assert(api->ImGui(&gui) && gui.context && gui.alloc && gui.free && gui.scale == 1);
    void* memory = gui.alloc(32,gui.user);
    gui.free(memory,gui.user);
    assert(gui.font_regular && gui.font_bold);
    DTMPoint p{12,34,56}; double xy[2]{};
    if (site) assert(DTMFleetBind()->Project(site,&p,xy) && xy[0] == 12 && xy[1] == 56);
    else assert(!DTMFleetBind()->Project(site,&p,xy));
    int player=7;
    auto m=api->Controlled(site);
    if (m) assert(!api->Session(&player) && player==0 && api->Simulator(site,m)==0);
    else assert(api->Session(&player) && player==-1);
    api->Log("hello",site ? "fresh frame" : "frame without site");
}
BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    api = MLBind();
    return api && api->Subscribe("hello",ML_TICK,(void*)tick) && api->Subscribe("hello",ML_FRAME,(void*)frame);
}
