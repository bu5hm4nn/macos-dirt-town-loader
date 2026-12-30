#pragma once
#include "water-plan.hpp"
#include "imgui.h"
#include <chrono>
namespace probe {
inline double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct WaterMenu {
    bool open=false, ready=false;
    int litres=5000, radius=2, pending=0;
    double seen=0, clicked=0, nextScan=0, available=0, depth=0, limit=0;
    uintptr_t site=0;
    char status[128]="Choose an amount and click Add or Remove.";
};
inline WaterMenu menu;
inline water_check::Plan plan;
inline void closeMenu() {
    menu.open=false; menu.pending=0; menu.ready=false;
    if (auto api=MLBind()) api->FreeMouse("telemetry",0);
}
inline void drawWater() {
    if (!menu.open) return;
    if (seconds()-menu.seen>0.75 || !ImGui::GetCurrentContext()) { closeMenu(); return; }
    auto scale=std::clamp(ml_disp_h/900.f,1.f,2.f);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
    ImGui::SetNextWindowBgAlpha(.97f);
    if (ImGui::Begin("Water tools###dtm_water",&menu.open,ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextUnformatted("At your feet  /  Single player  /  Changes autosave");
        ImGui::Separator();
        ImGui::SetNextItemWidth(240*scale);
        ImGui::InputInt("Litres",&menu.litres,100,1000);
        menu.litres=std::clamp(menu.litres,0,50000);
        for (int n : {200,1000,5000,10000,25000,50000}) {
            if (n!=200) ImGui::SameLine();
            char label[16]; snprintf(label,sizeof label,"%d",n);
            if (ImGui::Button(label)) menu.litres=n;
        }
        ImGui::SetNextItemWidth(240*scale);
        if (ImGui::SliderInt("Radius",&menu.radius,1,5,"%d m",ImGuiSliderFlags_AlwaysClamp)) {
            menu.ready=false; menu.nextScan=0;
        }
        if (menu.ready) {
            ImGui::Text("Depth %.3f m   |   Nearby %.1f L",menu.depth,menu.available);
            ImGui::Text("Add limit here: %.0f L (1 m rise max)",std::floor(menu.limit));
        } else ImGui::TextUnformatted("Waiting for a local terrain sample...");
        bool enabled=menu.ready && menu.litres>0 && !menu.pending;
        auto action=[&](bool add) {
            bool possible=add ? menu.litres <= menu.limit : menu.available >= 0.001;
            ImGui::BeginDisabled(!enabled || !possible);
            if (ImGui::Button(add?"Add water":"Remove water",{160*scale,34*scale})) {
                menu.pending=add?menu.litres:-menu.litres; menu.clicked=seconds();
            }
            ImGui::EndDisabled();
        };
        action(true); ImGui::SameLine(); action(false);
        ImGui::TextUnformatted(menu.status);
        ImGui::TextDisabled("Removal stops at dry ground.  Ctrl+Shift+Y to close.");
    }
    ImGui::End();
    if (!menu.open) closeMenu();
}
inline void updateMenu(lua_State* L,const MLApi* api,bool toggle,bool walking,double px,double pz) {
    if (toggle && menu.open) { closeMenu(); return; }
    if (!walking || !localSite() || !setDepth) {
        if (menu.open) closeMenu();
        if (toggle) api->Toast("Water tools require single player, on foot");
        return;
    }
    if (toggle) {
        menu=WaterMenu{}; menu.open=true; menu.site=activeSite;
        api->FreeMouse("telemetry",1);
    }
    if (!menu.open) return;
    double now=seconds();
    if (menu.site!=activeSite || (menu.seen && now-menu.seen>.75)) { closeMenu(); return; }
    menu.seen=now;
    if (!menu.pending && now<menu.nextScan) return;
    menu.nextScan=now+.25; menu.ready=false;
    int request=menu.pending; menu.pending=0;
    if (request && now-menu.clicked>.4) return;
    double x0,z0,cell; uint32_t nx,nz;
    if (!grid(&x0,&z0,&cell,&nx,&nz)) return;
    double i=std::floor((px-x0)/cell),j=std::floor((pz-z0)/cell);
    if (!(i>=0 && i<nx && j>=0 && j<nz) || !depth(unsigned(i),unsigned(j),&menu.depth) ||
        !plan.scan(int(i),int(j),menu.radius,nx,nz,cell,depth)) return;
    menu.available=plan.available; menu.ready=true;
    menu.limit=std::min(50000.,plan.cells.size()*plan.litresPerMetre);
    if (!request) return;
    auto report=[](const char* text){ snprintf(menu.status,sizeof menu.status,"%s",text); ml_log("DTM water: %s",text); };
    auto log=reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMRunLogV1"));
    const char* path=log ? log() : nullptr;
    std::ifstream run(path ? path : "");
    if (!run || !water_check::gameplay(run)) return report("Cannot confirm local gameplay; no edit made.");
    if (!plan.prepare(request)) return report("Nothing to change, or increase the radius.");
    if (field<uint64_t>(0x1e0)>=65535-plan.cells.size()) return report("Terrain busy; retry later.");
    trial={}; trial.active=true;
    lua_pushvalue(L,2); lua_pushnumber(L,x0+(i+.5)*cell); lua_pushnumber(L,z0+(j+.5)*cell);
    lua_pushnumber(L,plan.change); lua_pushnumber(L,menu.radius);
    int status=lua_pcall(L,4,1,0);
    trial.active=false; menu.nextScan=0;
    double result=!status && lua_isnumber(L,3) ? lua_tonumber(L,3)*1000 : -1;
    lua_settop(L,2);
    if (!plan.writes) return report("No water changed. Wait a few seconds and retry.");
    double target=request>0 ? request : std::min(double(-request),plan.available);
    bool ok=std::abs(result-plan.verified)<.1 && std::abs(target-plan.verified)<.1 && trial.writes==plan.writes;
    snprintf(menu.status,sizeof menu.status,"%s %.2f L%s",request>0?"Added":"Removed",plan.verified,ok?"":" (partial or unverified)");
    ml_log("DTM water: %s; requested=%d L radius=%d m writes=%u",menu.status,request,menu.radius,trial.writes);
}
}
