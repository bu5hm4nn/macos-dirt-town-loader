#pragma once
#include "placement.hpp"
#include "imgui.h"
#include <algorithm>
#include <chrono>
#include <vector>

namespace placement {
// No game handles survive a post-step callback. The UI holds copied labels,
// slot numbers and a short-lived request for the very next simulation step.
struct Row { uint64_t slot; std::string model; };
struct Panel {
    bool open=false, refresh=false, requested=false, scroll=false;
    unsigned selected=0;
    uint64_t generation=0;
    double seen=0, clicked=0;
    std::vector<Row> rows;
    std::string status;
    void input(int key,double now) {
        if (key==109 || (open && key==53)) {
            bool show=!open;
            *this=Panel{};
            open=refresh=show; seen=now;
            ml_log("DTM: in-game machine menu %s",open?"open":"closed");
            return;
        }
        if (!open || requested || rows.empty()) return;
        if (key==126 || key==125) {
            selected=(selected+(key==126 ? rows.size()-1 : 1))%rows.size();
            scroll=true;
        } else if (key==36 || key==76) { requested=true; clicked=now; }
    }
    void report(const char* reason) {
        status=reason;
        ml_log("DTM: machine menu: %s",reason);
    }
};
inline Panel panel;
inline double now() {return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void menuStep(void (*flushWorld)()) {
    if (!panel.open) { flushWorld(); return; }
    const auto time=now();
    const auto* w=provider();
    bool submit=panel.requested;
    panel.requested=false;
    if (time-panel.seen>.5) { panel.input(53,time); flushWorld(); return; }
    panel.seen=time;
    if (!current.walker()) {
        if (panel.refresh || !panel.rows.empty()) panel.report("Stand on foot in single player, then reopen the menu.");
        panel.refresh=false; panel.rows.clear(); flushWorld(); return;
    }
    if (panel.refresh) {
        panel.refresh=false;
        auto count=w->slots();
        for (uint32_t slot=0;slot<count;++slot) {
            auto id=w->machine(slot);
            if (id && w->canChange(id)) panel.rows.push_back({id,w->name(id)});
        }
        if (panel.rows.empty()) panel.report("No eligible machines on this site.");
    }
    if (submit && panel.rows.size() > panel.selected) {
        const auto& row=panel.rows[panel.selected];
        auto name=w->name(row.slot);
        auto request=reinterpret_cast<decltype(&DTMWorldRequest)>(dlsym(RTLD_DEFAULT,"DTMWorldRequest"));
        if (time-panel.clicked>.4 || current.generation!=panel.generation+1 || !name || row.model!=name)
            panel.report("Selection expired or machine changed. Reopen the menu.");
        else if (!playing()) panel.report("Cannot confirm single-player gameplay.");
        else {
            message=nullptr;
            w->menuOpen(1);
            int accepted=request && request(DTM_BRING,w->generation(),row.slot,row.model.c_str());
            w->menuOpen(0);
            if (!accepted) panel.report("Machine unavailable. Stand on foot and reopen the menu.");
            else {
                flushWorld();
                panel.report(message ? message : "Site or machine changed before placement.");
                if (pending.slot) panel.rows.clear();
                panel.generation=current.generation;
                return;
            }
        }
    }
    panel.generation=current.generation;
    flushWorld();
}
inline void drawPanel() {
    using Input=int(*)(int);
    static auto poll=reinterpret_cast<Input>(dlsym(RTLD_DEFAULT,"DTMMenuInputV1"));
    if (!poll || !ImGui::GetCurrentContext()) return;
    double time=now();
    bool wasOpen=panel.open;
    panel.input(poll(wasOpen),time);
    if (!panel.open) { if (wasOpen) poll(0); return; }
    if (time-panel.seen>.5) {panel.input(53,time); poll(0); return;}
    ml_free_mouse();
    float scale=std::clamp(ml_disp_h/900.f,.8f,2.f);
    auto paper=IM_COL32(240,226,181,255),ink=IM_COL32(45,37,23,255),red=IM_COL32(151,47,30,255);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),ImGuiCond_Always,{.5f,.5f});
    ImGui::SetNextWindowSize({480*scale,0},ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{22*scale,18*scale});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{10*scale,9*scale});
    ImGui::PushStyleColor(ImGuiCol_WindowBg,paper);
    ImGui::PushStyleColor(ImGuiCol_Text,ink);
    ImGui::PushStyleColor(ImGuiCol_Border,ink);
    ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(85,62,20,35));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,IM_COL32(85,62,20,65));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,IM_COL32(85,62,20,90));
    constexpr auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|
        ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##dtm_machine_sheet",nullptr,flags)) {
        ImGui::PushFont(nullptr,23*scale);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(red),"BRING TO ME");
        ImGui::PopFont();
        ImGui::PushFont(nullptr,16*scale);
        ImGui::TextUnformatted("12 m ahead of your walker  /  Changes autosave");
        ImGui::TextWrapped("Choose an idle, unattached machine. Leave a clear, flat area ahead.");
        ImGui::Separator();
        if (panel.refresh) ImGui::TextUnformatted("Checking machines...");
        if (!panel.rows.empty()) {
            if (ImGui::BeginChild("##machines",{0, std::min<size_t>(6,panel.rows.size())*41*scale},0,ImGuiWindowFlags_NoNav)) {
                for (unsigned i=0;i<panel.rows.size();++i) {
                    const auto& row=panel.rows[i];
                    char label[128];
                    snprintf(label,sizeof label,"%s  #%llu    %s",i==panel.selected?">":"  ",(unsigned long long)row.slot,row.model.c_str());
                    if (i==panel.selected) ImGui::PushStyleColor(ImGuiCol_Button,IM_COL32(155,57,24,65));
                    bool clicked=ImGui::Button(label,{-1,32*scale});
                    if (i==panel.selected) {
                        ImGui::PopStyleColor();
                        if (panel.scroll) ImGui::SetScrollHereY(.5f);
                    }
                    if (clicked && !panel.requested) panel.selected=i;
                }
                panel.scroll=false;
            }
            ImGui::EndChild();
        }
        if (!panel.status.empty()) ImGui::TextWrapped("%s",panel.status.c_str());
        if (!panel.rows.empty()) {
            if (ImGui::Button("Bring to me   [Enter]",{246*scale,36*scale})) panel.input(36,time);
            ImGui::SameLine();
        }
        if (ImGui::Button("Close   [Esc]",{158*scale,36*scale})) panel.input(53,time);
        ImGui::TextUnformatted("Up / Down to select   ·   F10 to toggle");
        ImGui::PopFont();
    }
    ImGui::End();
    ImGui::PopStyleColor(6); ImGui::PopStyleVar(3);
    if (!panel.open) poll(0);
}
}
