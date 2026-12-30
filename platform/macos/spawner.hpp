#pragma once
// Included only by the diagnostic and its ImGui fixture. The original Sheet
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
    placement::StationPage& page;
    double time;
    int g_tab,g_deliver;
    bool g_spawnerOpen=true,g_light=true,g_stockOpen[3]{};
    char g_keyName[40]="F10";
    const char* g_note;
    uint64_t g_noteAt=GetTickCount64();
    struct {std::vector<Row> items;} g_catalog;

    SheetView(placement::StationPage& p,double now):page(p),time(now),g_tab(p.group),g_deliver(int(p.action)),
        g_note(p.status.empty()?"Up/Down: select   Enter: review   Tab: category   S: stock":p.status.c_str()) {
        std::copy_n(p.stockOpen,3,g_stockOpen);
        if (auto api=MLBind(); api && api->KeyName) api->KeyName("mod_loader","spawner menu",g_keyName,sizeof g_keyName);
        if (p.loaded) for (auto& item:p.snapshot)
            g_catalog.items.push_back({&item,item.id.c_str(),item.title.c_str(),item.kind,item.mod?"mod":"",item.id});
    }
    bool Limit(int* n,int* maximum,double* fee) const {
        if (0 > page.vehicles || page.vehicles>4096 || !(page.fee>=0 && page.fee<=1e10)) return false;
        *n=page.vehicles; *maximum=20; *fee=page.fee; return true;
    }
    bool DrawSelection(const Row& row,ImVec2 p,float width,float height,float button) {
        bool selected=page.rows.size()>page.selected && page.rows[page.selected].id==row.name;
        bool clicked=ImGui::InvisibleButton("##review",{std::max(1.f,width-button-4*S()),height});
        if (selected || ImGui::IsItemHovered()) {
            ImGui::GetWindowDrawList()->AddRectFilled(p,{p.x+width,p.y+height},Col(kInk,selected?.16f:.07f));
            if (selected && page.scroll) ImGui::SetScrollHereY(.5f);
        }
        return clicked;
    }
    void Review(const Row& row) {
        if (page.intent!=placement::StationPage::Intent::none) return;
        for (unsigned i=0;i<page.rows.size();++i) if (page.rows[i].id==row.name) {
            page.selected=i;
            page.input(36,time); // only queue a quote, never order inside ImGui
            break;
        }
    }
#include "spawner-sheet.inc"
};

inline int draw(placement::StationPage& page,double time,float scale) {
    fBlack=paper::fBlack; fBold=paper::fBold; fLabel=paper::fLabel;
    fMono=paper::fMono; fMonoBold=paper::fMonoBold; g_k=scale;
    auto& style=ImGui::GetStyle();
    const auto saved=style;
    SheetView frame(page,time);
    Style(style,scale);
    frame.Sheet(page.loaded);
    style=saved;
    page.scroll=false;
    if (!frame.g_spawnerOpen) return -1;
    if (frame.g_tab!=page.group) page.category(frame.g_tab);
    else if (frame.g_stockOpen[page.group]!=page.stockOpen[page.group]) page.input(1,time);
    return frame.g_deliver;
}
}
