#pragma once
#include "placement.hpp"
#include "placement-sheet.hpp"
#include "station-panel.hpp"
#include "../../platform/macos/spawner.hpp"
#include <algorithm>
#include <chrono>
#include <vector>

namespace placement {
// No game handles survive a post-step callback. The UI holds copied labels,
// slot numbers and a short-lived request for the very next simulation step.
struct Row { uint64_t slot; std::string model; double distance=NAN; };
struct Panel {
    bool open=false, refresh=false, requested=false, scroll=false;
    unsigned selected=0;
    uint64_t generation=0;
    double seen=0, clicked=0, nextDistance=0;
    std::vector<Row> rows;
    std::string status;
    bool shopping=false;
    StationPage shop;
    int tab() const { return shopping ? int(shop.action) : int(station::Action::relocate); }
    void select(int next) {
        if (next==tab() || requested || shop.intent!=StationPage::Intent::none) return;
        int group=shop.group;
        bool openGroups[3]; std::copy_n(shop.stockOpen,3,openGroups);
        shopping=next!=int(station::Action::relocate);
        shop={}; shop.action=station::Action(next); shop.group=group;
        std::copy_n(openGroups,3,shop.stockOpen);
        rows.clear(); status.clear(); selected=0; scroll=true; refresh=!shopping; nextDistance=0;
    }
    void input(int key,double now) {
        if (open && shopping && shop.reviewing() && key==53) {shop.input(key,now);return;}
        if (key==109 || (open && key==53)) {
            bool show=!open;
            *this=Panel{};
            open=refresh=show; seen=now;
            if (show && station::source.catalog) select(0);
            ml_log("DTM: in-game machine menu %s",open?"open":"closed");
            return;
        }
        if (!open || requested) return;
        if (station::source.catalog && (key==123 || key==124)) {
            select((tab()+(key==124 ? 1 : 3))%4); return;
        }
        if (shopping) { shop.input(key,now); return; }
        if (rows.empty()) return;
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
    if (time-panel.seen>.5) { panel.input(109,time); flushWorld(); return; }
    panel.seen=time;
    if (!current.walker()) {
        if (panel.shopping) {panel.shop={}; panel.select(3);}
        if (panel.refresh || !panel.rows.empty()) panel.report("Stand on foot in single player, then reopen the menu.");
        panel.refresh=false; panel.rows.clear(); flushWorld(); return;
    }
    if (panel.shopping) {
        bool flushed=false;
        if (panel.shop.step(time,flushWorld,flushed)) panel.input(109,time);
        if (!flushed) flushWorld();
        return;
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
    if (!panel.rows.empty() && time>=panel.nextDistance) {
        panel.nextDistance=time+.25;
        double origin[3]{}; ml_pose(current.walker(),origin);
        for (auto& row:panel.rows) {
            auto name=w->name(row.slot);
            if (!name || row.model!=name) { row.distance=NAN; continue; }
            double p[3]{}; ml_pose(current.at(row.slot),p);
            row.distance=std::hypot(p[0]-origin[0],p[2]-origin[2]);
        }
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
                if (pending.slot) {
                    panel.input(53,time); // close silently; next step still records the readback
                    return;
                }
                panel.report(message ? message : "Site or machine changed before placement.");
                panel.generation=current.generation;
                return;
            }
        }
    }
    panel.generation=current.generation;
    flushWorld();
}
inline void drawPanel(int (*getGui)(MLImGui*)=nullptr) {
    using Input=int(*)(int);
    static auto poll=reinterpret_cast<Input>(dlsym(RTLD_DEFAULT,"DTMMenuInputV1"));
    if (!poll || !ImGui::GetCurrentContext()) return;
    double time=now();
    bool wasOpen=panel.open;
    const bool confirm=panel.shopping && panel.shop.canConfirm(time);
    panel.input(poll(confirm ? 2 : wasOpen && panel.shopping ? 3 : int(wasOpen)),time);
    if (!panel.open) { if (wasOpen) poll(0); return; }
    if (time-panel.seen>.5) {panel.input(109,time); poll(0); return;}
    ml_free_mouse();
    MLImGui gui{};
    const bool resolved=getGui && getGui(&gui);
    auto* viewport=ImGui::GetMainViewport();
    float scale=std::min({std::clamp(ml_disp_h/900.f,.8f,2.f),viewport->Size.x/560.f,viewport->Size.y/625.f});
    if (!(scale>0)) return;
    sheet::fonts(resolved ? &gui : nullptr,scale);
    if (panel.shopping && !panel.shop.returning() && !panel.shop.reviewing()) {
        int next=dtm::spawner::draw(panel.shop,time,scale);
        if (next<0) {panel.input(109,time);poll(0);}
        else panel.select(next);
        return;
    }
    ImGui::SetNextWindowPos(viewport->GetCenter(),ImGuiCond_Always,{.5f,.5f});
    ImGui::SetNextWindowSize({510*scale,0},ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{24*scale,19*scale});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{10*scale,6*scale});
    ImGui::PushStyleColor(ImGuiCol_Text,paper::kInk);
    constexpr auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|
        ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoDocking|ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##dtm_machine_sheet",nullptr,flags)) {
        paper::Sheet();
        bool close=paper::Title(station::source.catalog ? "MACHINES" : "RELOCATE");
        if (station::source.catalog) {
            const char* actions[]={"Bring to me","At the station","Send back","Relocate"};
            int selected=paper::ButtonRow(actions,panel.tab(),4100,12);
            if (selected>=0) panel.select(selected);
        }
        if (panel.shopping) {
            panel.shop.draw(scale,time);
            paper::Rule();
            paper::Font font(paper::fMono,14);
            ImGui::TextUnformatted("LEFT / RIGHT  Change tab     F10  Close");
        } else {
        {
            paper::Font font(paper::fLabel,16);
            ImGui::TextUnformatted("Move an existing machine for free. Keep the area clear.");
            ImGui::TextUnformatted("Idle, unattached machines only. Changes autosave.");
        }
        ImGui::Dummy({0,2*scale});
        if (panel.refresh) ImGui::TextUnformatted("Checking machines...");
        if (!panel.rows.empty()) {
            const float height=(std::min<size_t>(6,panel.rows.size())*52-5)*scale;
            if (ImGui::BeginChild("##machines",{0,height},0,ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground)) {
                for (unsigned i=0;i<panel.rows.size();++i) {
                    const auto& row=panel.rows[i];
                    bool clicked=sheet::machine(row.slot,row.model,row.distance,i==panel.selected);
                    if (i==panel.selected && panel.scroll) ImGui::SetScrollHereY(.5f);
                    if (clicked && !panel.requested) {
                        panel.selected=i;
                        panel.input(36,time);
                        ml_log("DTM: machine row clicked slot=%llu",(unsigned long long)row.slot);
                    }
                }
                panel.scroll=false;
            }
            ImGui::EndChild();
        }
        if (!panel.status.empty()) {
            paper::Font font(paper::fBold,16);
            ImGui::PushStyleColor(ImGuiCol_Text,panel.rows.empty()?paper::kInk:paper::kRed);
            ImGui::TextWrapped("%s",panel.status.c_str());
            ImGui::PopStyleColor();
        }
        paper::Rule();
        if (!panel.rows.empty()) {
            paper::Font font(paper::fMonoBold,14);
            ImGui::TextUnformatted("UP/DOWN  Select    ENTER  Move");
            ImGui::SameLine(370*scale);
        }
        if (paper::Button("Esc  Close",{115*scale,0},false)) close=true;
        }
        if (close) panel.input(109,time);
    }
    ImGui::End();
    ImGui::PopStyleColor(); ImGui::PopStyleVar(2);
    if (!panel.open) poll(0);
}
}
