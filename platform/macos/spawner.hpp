#pragma once
// Shared by the source runtime, preview build and ImGui fixture. The original Sheet
// sees copied catalog strings and numbers, never a borrowed site or machine.
#include "../../upstream/DirtTownModLoader/src/kit_catalog.h"
#include "../../src/fyf/station-panel.hpp"
#include <chrono>

namespace dtm::spawner {
using Row=kit::spawner::Row;
#include "spawner-style.inc"
inline ImVec2 g_pos(-1,-1);
inline uint64_t GetTickCount64() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct SheetView {
    placement::Panel& panel;
    placement::StationPage& page;
    double time;
    int g_tab,g_deliver;
    bool g_spawnerOpen=true,g_light=true,g_stockOpen[3]{};
    char g_keyName[40]="F10";
    std::string note;
    const char* g_note=nullptr;
    uint64_t g_noteAt=GetTickCount64();
    struct {std::vector<Row> items;} g_catalog;

    const char* SheetTitle() const {
#ifdef DTM_STATION_ORDERS
        return station::source.order ? "SPAWNER" : "SPAWNER / UNAVAILABLE";
#else
        return "SPAWNER / PREVIEW";
#endif
    }
    bool instances() const { return !panel.shopping || page.returning(); }
    const char* ChildID() const {
        // Independent scroll positions without replacing the outer sheet.
        if (page.reviewing()) return "##review_details";
        if (!panel.shopping) return "##rows_relocate";
        return page.returning() ? "##rows_return" : "##rows";
    }
    bool DrawReview() {
        if (!page.reviewing()) return false;
        page.drawReview(g_k,time);
        return true;
    }
    std::vector<std::string> labels;
    void instance(const void* token,unsigned slot,const char* title,double distance) {
        char number[24],metres[32]="-- m";
        snprintf(number,sizeof number,"#%02u  ",slot);
        if (std::isfinite(distance)) snprintf(metres,sizeof metres,"%.0f m",distance);
        labels.emplace_back(std::string(number)+title);
        g_catalog.items.push_back({token,title,labels.back().c_str(),0x100,metres,title});
    }
    SheetView(placement::Panel& owner,double now):panel(owner),page(owner.shop),time(now),g_tab(page.group),g_deliver(owner.tab()) {
        auto& p=page;
        std::copy_n(p.stockOpen,3,g_stockOpen);
        note=panel.shopping ? p.status : panel.status;
        if (note.empty()) {
            if (p.reviewing()) note="Esc: back to list";
            else if (!panel.shopping) note="Click or Enter to move an idle, unattached machine for free. Changes autosave.";
            else if (p.returning()) note="Up/Down: select   Enter: review return   Tab: category";
            else note="Up/Down: select   Enter: review   Tab: category   S: stock";
        }
        g_note=note.c_str();
        if (auto api=MLBind(); api && api->KeyName) api->KeyName("mod_loader","spawner menu",g_keyName,sizeof g_keyName);
        if (!panel.shopping) {
            if (p.group!=0) { note="Only machines support relocation."; g_note=note.c_str(); return; }
            labels.reserve(panel.rows.size());
            for (auto& item:panel.rows) instance(&item,unsigned(item.slot),
                item.title.empty()?placement::sheet::title(item.model):item.title.c_str(),item.distance);
        } else if (p.returning()) {
            labels.reserve(p.rows.size());
            for (auto& item:p.rows) instance(&item,unsigned(item.slot+1),item.title.c_str(),item.distance);
        } else if (p.loaded) for (auto& item:p.snapshot)
            g_catalog.items.push_back({&item,item.id.c_str(),item.title.c_str(),item.kind,item.mod?"mod":"",item.id});
    }
    bool Limit(int* n,int* maximum,double* fee) const {
        if (0 > page.vehicles || page.vehicles>4096 || !(page.fee>=0 && page.fee<=1e10)) return false;
        *n=page.vehicles; *maximum=20; *fee=page.fee; return true;
    }
    bool DrawSelection(const Row& row,ImVec2 p,float width,float height,float button) {
        const auto index=panel.shopping?page.selected:panel.selected;
        bool selected=instances() ? size_t(&row-g_catalog.items.data())==index :
            page.rows.size()>page.selected && page.rows[page.selected].id==row.name;
        bool clicked=ImGui::InvisibleButton("##review",{std::max(1.f,width-button-4*S()),height});
        if (selected || ImGui::IsItemHovered()) {
            ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+width,p.y+height},Col(kInk,selected?.16f:.07f));
            if (selected && (panel.shopping?page.scroll:panel.scroll)) ImGui::SetScrollHereY(.5f);
        }
        return clicked;
    }
    void Review(const Row& row) {
        if (page.intent!=placement::StationPage::Intent::none || panel.requested) return;
        if (instances()) {
            unsigned index=unsigned(&row-g_catalog.items.data());
            if (panel.shopping) page.selected=index;
            else panel.selected=index;
            panel.input(36,time);
            return;
        }
        for (unsigned i=0;i<page.rows.size();++i) if (page.rows[i].id==row.name) {
            page.selected=i;
            page.input(36,time); // only queue a quote, never order inside ImGui
            break;
        }
    }
#include "spawner-sheet.inc"
};

inline int draw(placement::Panel& panel,double time,float scale) {
    auto& page=panel.shop;
    fBlack=paper::fBlack; fBold=paper::fBold; fLabel=paper::fLabel;
    fMono=paper::fMono; fMonoBold=paper::fMonoBold; g_k=scale;
    auto& style=ImGui::GetStyle();
    const auto saved=style;
    SheetView frame(panel,time);
    Style(style,scale);
    frame.Sheet(panel.shopping ? page.loaded : !panel.refresh);
    style=saved;
    page.scroll=panel.scroll=false;
    if (!frame.g_spawnerOpen) return -1;
    if (frame.g_tab!=page.group) {
        if (page.reviewing()) page.input(53,time);
        page.category(frame.g_tab);
    }
    else if (frame.g_stockOpen[page.group]!=page.stockOpen[page.group]) page.input(1,time);
    return frame.g_deliver;
}
}
