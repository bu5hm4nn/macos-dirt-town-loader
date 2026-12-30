// Read-only MLApi v5 plugin. The optional fleet table enriches the display;
// a Windows host without it still gets position and approximate ground speed.
#include "imgui.h"
#include "motion.hpp"
#include "dtm_fleet.h"
#include "dtm_stats.h"
#include <cstdio>

namespace {
constexpr char id[] = "telemetry";
const MLApi* api;
const DTMFleetV1* fleet;
DTMReadStatsFn stats;
telemetry::Motion motion;
bool visible = true;
struct Reading {
    char name[201]{};
    double xyz[3]{};
    bool active = false, facing = false, ground = false;
    double yaw = 0, height = 0;
};
Reading data;

void tick(uintptr_t site) {
    if (api->KeyPressed(id,"display")) visible = !visible;
    if (!visible || !site) { motion = {}; data = {}; return; }
    auto machine = api->Controlled(site);
    Reading r;
    if (!machine || !api->MachineName(machine,r.name,sizeof r.name) || !api->PlayerPos(site,r.xyz)) {
        motion = {}; data = {}; return;
    }
    for (double v : r.xyz) if (!std::isfinite(v)) { motion = {}; data = {}; return; }
    r.active = true;
    motion.sample(machine,GetTickCount64(),r.xyz[0],r.xyz[2]);
    DTMVehicle vehicle = 0;
    DTMVehicleState state{};
    if (fleet && fleet->Controlled && fleet->Read && fleet->Controlled(site,&vehicle) &&
        fleet->Read(site,vehicle,&state) && (state.valid & DTM_POSE) &&
        std::hypot(state.forward.x,state.forward.z) > 1e-6) {
        r.yaw = telemetry::heading(state.forward.x,state.forward.z);
        r.facing = std::isfinite(r.yaw);
    }
    DTMSurface surface{};
    if (fleet && fleet->Surface && fleet->Surface(site,r.xyz[0],r.xyz[2],&surface) &&
        (surface.valid & DTM_HEIGHT) && std::isfinite(surface.height_m)) {
        r.ground = true; r.height = surface.height_m;
    }
    data = r;
}

void frame(uintptr_t site) {
    MLImGui gui{};
    if (!visible || !data.active || GetTickCount64()-motion.last > 250 || !api->ImGui(&gui) ||
        !gui.context || !gui.alloc || !gui.free) return;
    ImGui::SetAllocatorFunctions(gui.alloc,gui.free,gui.user);
    ImGui::SetCurrentContext(static_cast<ImGuiContext*>(gui.context));
    auto scale = gui.scale > 0 ? gui.scale : 1.f;
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({viewport->Pos.x+18*scale,viewport->Pos.y+145*scale},ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(236,220,160,248));
    ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(42,35,22,255));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{16*scale,12*scale});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.f);
    constexpr auto flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove;
    if (ImGui::Begin("##DTMtelemetry",nullptr,flags)) {
        ImGui::PushFont(static_cast<ImFont*>(gui.font_bold),16*scale);
        ImGui::TextUnformatted(data.name);
        ImGui::PopFont();
        ImGui::PushFont(static_cast<ImFont*>(gui.font_mono),15*scale);
        ImGui::Text("X %.1f  Y %.1f  Z %.1f",data.xyz[0],data.xyz[1],data.xyz[2]);
        if (motion.known) ImGui::Text("Speed     ~%.1f m/s",motion.speed);
        if (data.facing) ImGui::Text("Heading    %.1f deg",data.yaw);
        if (data.ground) ImGui::Text("Ground     %.2f m",data.height);
        DTMStatsV1 timing{};
        if (stats && stats(&timing)) {
            if (timing.fps > 0) ImGui::Text("Frames     %.1f fps",timing.fps);
            if (timing.tick_rate > 0) ImGui::Text("Simulation %.1f Hz",timing.tick_rate);
        }
        ImGui::PopFont();
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    if (!site || !fleet || !fleet->Project || api->Controlled(site) != motion.owner) return;
    double screen[2]{};
    DTMPoint origin{data.xyz[0],data.xyz[1],data.xyz[2]};
    if (!fleet->Project(site,&origin,screen) || !(screen[0] >= 0 && screen[0] < viewport->Size.x &&
        screen[1] >= 0 && screen[1] < viewport->Size.y)) return;
    ImVec2 center{viewport->Pos.x+float(screen[0]),viewport->Pos.y+float(screen[1])};
    auto* layer = ImGui::GetBackgroundDrawList(viewport);
    layer->AddCircle(center,7*scale,IM_COL32(42,35,22,220),20,4*scale);
    layer->AddCircle(center,7*scale,IM_COL32(240,224,166,255),20,2*scale);
    layer->AddCircleFilled(center,2*scale,IM_COL32(178,59,40,255));
}
}
BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(module);
    api = MLBind();
    if (!api) return TRUE;
    fleet = DTMFleetBind();
    stats = DTMBindStatsV1();
    if (!api->Subscribe(id,ML_FRAME,(void*)frame) || !api->Subscribe(id,ML_TICK,(void*)tick))
        api->Log(id,"Telemetry requires both tick and frame callbacks");
    return TRUE;
}
