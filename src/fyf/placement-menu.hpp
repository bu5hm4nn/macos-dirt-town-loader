#pragma once
#include "placement.hpp"
#include "placement-sheet.hpp"
#include "station-panel.hpp"
#include <algorithm>
#include <chrono>
#include <vector>

namespace placement {
// No game handles survive a post-step callback. The UI holds copied labels,
// slot numbers and a short-lived request for the very next simulation step.
struct Row { uint64_t slot; std::string model; double distance=NAN; std::string title{},catalogID{}; };
struct Panel {
    bool open=false, refresh=false, requested=false, scroll=false;
    unsigned selected=0,epoch=0;
    uint64_t generation=0;
    double seen=0, clicked=0, nextDistance=0;
    std::vector<Row> rows;
    std::string status;
    bool shopping=false;
    StationPage shop;
    int tab() const { return shopping ? int(shop.action) : int(station::Action::relocate); }
    void select(int next) {
        if (next==tab() || requested || shop.intent!=StationPage::Intent::none) return;
        int group=next==int(station::Action::relocate) ? 0 : shop.group;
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
        if (shopping || key==48) { shop.input(key,now); return; }
        if (shop.group!=0 || rows.empty()) return;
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
    panel.shop.sampleLimit(time);
    if (!submit && (panel.refresh || time>=panel.nextDistance)) {
        panel.nextDistance=time+.5;
        unsigned epoch=0;
        if (!playing(&epoch) || (panel.epoch && panel.epoch!=epoch)) {
            panel.input(109,time); flushWorld(); return;
        }
        panel.epoch=epoch;
        double origin[3]{}; ml_pose(current.walker(),origin);
        std::vector<Row> fresh;
        unsigned selected=0;
        auto count=w->slots();
        for (uint32_t slot=0;slot<count;++slot) {
            auto id=w->machine(slot);
            if (!id || !w->canChange(id)) continue;
            const auto* entry=current.vehicle(id);
            const char* name=w->name(id);
            if (!name) continue;
            double p[3]{}; ml_pose(current.at(id),p);
            Row row{id,name,std::hypot(p[0]-origin[0],p[2]-origin[2])};
            if (entry) {row.title=entry->title; row.catalogID=entry->id;}
            if (panel.rows.size()>panel.selected && panel.rows[panel.selected].slot==id &&
                panel.rows[panel.selected].model==row.model) selected=unsigned(fresh.size());
            if (panel.refresh) ml_log("DTM: relocate #%u %s station=%s",slot+1,name,entry?entry->id.c_str():"profile");
            fresh.push_back(std::move(row));
        }
        // A replaced row must not inherit a pending mouse press from the
        // previous machine, even if the roster still has the same length.
        bool same=std::equal(fresh.begin(),fresh.end(),panel.rows.begin(),panel.rows.end(),
            [](const Row& a,const Row& b){return a.slot==b.slot && a.model==b.model && a.catalogID==b.catalogID;});
        if (same) std::move(fresh.begin(),fresh.end(),panel.rows.begin());
        else panel.rows=std::move(fresh);
        panel.selected=selected; panel.refresh=false;
        if (panel.rows.empty() && panel.status.empty()) panel.report("No eligible machines on this site.");
        if (!panel.rows.empty() && panel.status=="No eligible machines on this site.") panel.status.clear();
    }
    if (submit && panel.rows.size() > panel.selected) {
        const auto& row=panel.rows[panel.selected];
        auto name=w->name(row.slot);
        auto request=reinterpret_cast<decltype(&DTMWorldRequest)>(dlsym(RTLD_DEFAULT,"DTMWorldRequest"));
        const auto* entry=current.vehicle(row.slot);
        unsigned epoch=0;
        if (!playing(&epoch) || epoch!=panel.epoch || time-panel.clicked>.4 || current.generation!=panel.generation+1 || !name || row.model!=name ||
            (!row.catalogID.empty() && (!entry || row.catalogID!=entry->id)))
            panel.report("Selection expired or machine changed. Reopen the menu.");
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
} // namespace placement
#include "../../platform/macos/spawner.hpp"
namespace placement {
inline void drawPanel(int (*getGui)(MLImGui*)=nullptr) {
    using Input=int(*)(int);
    static auto poll=reinterpret_cast<Input>(dlsym(RTLD_DEFAULT,"DTMMenuInputV1"));
    if (!poll || !ImGui::GetCurrentContext()) return;
    double time=now();
    bool wasOpen=panel.open;
    const bool confirm=panel.shopping && panel.shop.canConfirm(time);
    panel.input(poll(confirm ? 2 : wasOpen ? 3 : 0),time);
    if (!panel.open) { if (wasOpen) poll(0); return; }
    if (time-panel.seen>.5) {panel.input(109,time); poll(0); return;}
    ml_free_mouse();
    MLImGui gui{};
    const bool resolved=getGui && getGui(&gui);
    auto* viewport=ImGui::GetMainViewport();
    float scale=std::min({std::clamp(ml_disp_h/900.f,.8f,2.f),viewport->Size.x/560.f,viewport->Size.y/625.f});
    if (!(scale>0)) return;
    sheet::fonts(resolved ? &gui : nullptr,scale);
    int next=dtm::spawner::draw(panel,time,scale);
    if (next<0) {panel.input(109,time);poll(0);}
    else if (station::source.catalog) panel.select(next);
}
}
