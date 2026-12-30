#pragma once
#include "placement.hpp"
#include "placement-sheet.hpp"

namespace placement {
struct StationPage {
    enum class Intent { none, review, confirm };
    Intent intent=Intent::none;
    station::Action action=station::Action::bring;
    std::vector<station::Quote> rows;
    station::Quote quote;
    std::string status,instance;
    unsigned selected=0,epoch=0;
    bool stockOpen[3]{};
    size_t stock=0,modded=0;
    int group=0,slot=-1;
    bool loaded=false,scroll=false;
    double clicked=0,reviewed=0;
    uint64_t generation=0;
    bool returning() const { return action==station::Action::sendBack; }
    bool reviewing() const { return !quote.id.empty(); }
    bool enabled() const { return returning() ? station::source.send!=nullptr : station::source.order!=nullptr; }
    bool canConfirm(double time) const {
        return reviewing() && enabled() && quote.reason.empty() && time-reviewed>=.6 &&
               time-reviewed<=15 && intent==Intent::none;
    }
    void category(int next) {
        if (group==next || reviewing() || intent!=Intent::none) return;
        group=next; selected=0; loaded=false; rows.clear(); status.clear(); scroll=true;
    }
    void input(int key,double time) {
        if (intent!=Intent::none) return;
        if (reviewing()) {
            if (key==53) { quote={}; scroll=true; }
            else if (key==16 && canConfirm(time)) { intent=Intent::confirm; clicked=time; }
            return;
        }
        if (key==48) {category((group+1)%3);return;}
        if (key==1 && stock && modded) {
            stockOpen[group]=!stockOpen[group]; selected=0; scroll=true; loaded=false; rows.clear(); return;
        }
        if (rows.empty()) return;
        if (key==126 || key==125) {
            selected=(selected+(key==126 ? rows.size()-1 : 1))%rows.size(); scroll=true;
        } else if (key==36 || key==76) { intent=Intent::review; clicked=time; }
    }
    void refresh() {
        auto all=station::catalog(station::source);
        rows.clear();
        for (auto& row:all) if (station::groupFor(row,all,returning())==group) rows.push_back(row);
        modded=std::count_if(rows.begin(),rows.end(),[](auto& r){return r.mod;});
        stock=rows.size()-modded;
        if (modded && !stockOpen[group]) rows.resize(modded);
        loaded=true;
        ml_log("DTM station: group=%d stock=%zu modded=%zu action=%d",group,stock,modded,int(action));
        if (rows.empty()) status="No station items in this category.";
    }
    // Quote and confirmation are separate input edges in separate frames.
    // No borrowed machine, catalog or site pointer survives the step.
    bool step(double time,void(*flushWorld)(),bool& flushed) {
        auto todo=intent; intent=Intent::none;
        bool fresh=current.generation==generation+1 && time-clicked<=.4;
        generation=current.generation;
        if (!loaded && current.walker() && playing(&epoch)) refresh();
        if (todo==Intent::none) return false;
        unsigned liveEpoch=0;
        if (!fresh || selected>=rows.size() || !current.walker() || !playing(&liveEpoch) || liveEpoch!=epoch) {
            quote={}; status="Selection expired. Review the item again."; return false;
        }
        const auto& row=rows[selected];
        if (todo==Intent::review) {
            status.clear(); instance.clear(); slot=-1;
            if (returning()) {
                quote=row;
                slot=returnSlot(row.id);
                if (slot<0) quote.reason="No matching machine confirmed as yours on this site.";
                else if (auto refusal=station::source.sendCheck(current.site,0,slot)) {
                    quote.reason=station::text(refusal,220);
                    if (quote.reason.empty()) quote.reason="The station refused this return.";
                } else {
                    char name[201]{}; auto api=MLBind();
                    if (api && api->MachineName && api->MachineName(current.at(uint64_t(slot)+1),name,sizeof name)>0) instance=name;
                    if (instance.empty()) quote.reason="Machine identity unavailable.";
                }
            } else {
                quote=station::quote(station::source,current.site,row.id);
                if (quote.reason.empty() && enabled() && action==station::Action::station && !hasStation())
                    quote.reason="No confirmed forward station. Use Bring to me.";
                if (quote.reason.empty() && enabled() && action==station::Action::bring && !station::source.nearby)
                    quote.reason="Nearby placement unavailable on this build.";
            }
            if (!reviewing()) {status=quote.reason;return false;}
            if (quote.title!=row.title || quote.kind!=row.kind || quote.mod!=row.mod) {
                quote={}; status="Catalog changed. Reopen the menu."; return false;
            }
            reviewed=time;
            ml_log("DTM station: review %s action=%d slot=%d vehicles=%d fee=%.2f refusal=%s",quote.id.c_str(),int(action),slot,
                   quote.vehicles,quote.price,quote.reason.empty()?"none":quote.reason.c_str());
            return false;
        }
        if (!canConfirm(time) || row.id!=quote.id) {quote={}; status="Review the selection again."; return false;}
        if (returning()) {
            char name[201]{}; auto api=MLBind();
            if (slot<0 || returnSlot(row.id)!=slot || !api || !api->MachineName ||
                !api->MachineName(current.at(uint64_t(slot)+1),name,sizeof name) || instance!=name) {
                quote={}; status="Owned machine changed. Review again."; return false;
            }
        }
        auto request=reinterpret_cast<decltype(&DTMWorldRequest)>(dlsym(RTLD_DEFAULT,"DTMWorldRequest"));
        const auto* w=provider();
        offerings=station::catalog(station::source);
        permit={quote,current.generation,action}; delivered=-1; orderStatus.clear(); returnTarget=slot;
        w->menuOpen(1);
        bool accepted=request && request(returning()?DTM_SEND_BACK:DTM_DELIVER,current.generation,
                                         returning()?uint64_t(slot)+1:0,quote.id.c_str());
        w->menuOpen(0);
        if (accepted) {flushWorld(); flushed=true;}
        permit={}; quote={}; returnTarget=-1;
        if (accepted && delivered>=0) return true;
        status=orderStatus.empty()?"Not confirmed. Check the station before retrying.":orderStatus;
        return false;
    }
    void draw(float scale,double time) {
        using namespace paper;
        if (reviewing()) {
            { Font f(fBold,19); ImGui::TextWrapped("%s",quote.title.c_str()); }
            { Font f(fMono,15);
              if (returning()) ImGui::TextWrapped("%s",instance.empty()?quote.id.c_str():instance.c_str());
              else ImGui::Text("%s   /   %d of 20 vehicles",quote.id.c_str(),quote.vehicles); }
            Rule();
            if (!quote.reason.empty()) {
                Font f(fBold,16); ImGui::TextWrapped("Unavailable: %s",quote.reason.c_str());
            } else {
                if (!returning()) { Font f(fBlack,22); ImGui::Text("Delivery fee: $%.2f",quote.price); }
                if (enabled()) {
                    Font f(fLabel,15);
                    if (returning()) ImGui::TextWrapped("Send slot #%d to the depot. This can take attached equipment off the site. Changes autosave.",slot+1);
                    else ImGui::TextWrapped("Order one NEW machine %s. This spends in-game funds and autosaves.%s",
                        action==station::Action::bring?"near you":"at the forward station",
                        action==station::Action::bring?" If placement fails, it stays at the game's delivery spot.":"");
                    if (canConfirm(time)) {
                        if (Button(returning()?"Confirm return  [Y]":"Confirm order  [Y]",{240*scale,0},true)) input(16,time);
                    } else if (time-reviewed>15) ImGui::TextUnformatted("Quote expired. Go back and review again.");
                } else {
                    Font f(fLabel,16); ImGui::TextUnformatted("Preview only. No order will be placed.");
                }
            }
            if (Button("Back  [Esc]",{150*scale,0},false)) input(53,time);
            return;
        }
        const char* labels[]={"Vehicles","Attachments","Trailers"};
        int tab=ButtonRow(labels,group,4200,13);
        if (tab>=0) category(tab);
        if (stock && modded) {
            char label[80]; snprintf(label,sizeof label,"%s stock (%zu)  [S]",stockOpen[group]?"Hide":"Show",stock);
            if (Button(label,{ImGui::GetContentRegionAvail().x,0},false,12,24*scale)) input(1,time);
        }
        { Font f(fLabel,15); ImGui::TextUnformatted(returning()?"Review the game's matching owned machine.":"Select an item to review a NEW order and its fee."); }
        if (!status.empty()) { Font f(fBold,15); ImGui::TextWrapped("%s",status.c_str()); }
        if (rows.empty()) return;
        if (ImGui::BeginChild("##catalog",{0,260*scale},0,ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground)) {
            for (unsigned i=0;i<rows.size();++i) {
                const auto& row=rows[i];
                ImGui::PushID(int(i));
                auto pos=ImGui::GetCursorScreenPos();
                float width=ImGui::GetContentRegionAvail().x;
                if (ImGui::InvisibleButton("##quote",{width,39*scale}) && intent==Intent::none) {selected=i;input(36,time);}
                if (selected==i && scroll) ImGui::SetScrollHereY(.5f);
                auto* d=ImGui::GetWindowDrawList();
                bool hover=ImGui::IsItemHovered();
                if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                d->AddRectFilled(pos,{pos.x+width,pos.y+39*scale},i==selected?kInk:Col(kInk,hover?.18f:.055f));
                auto color=i==selected?kPaperTop:kInk;
                { Font f(fBold,16); d->PushClipRect(pos,{pos.x+width-80*scale,pos.y+39*scale},true);
                  d->AddText({pos.x+10*scale,pos.y+10*scale},color,row.title.c_str());d->PopClipRect(); }
                { Font f(fMono,13); d->AddText({pos.x+width-67*scale,pos.y+12*scale},color,row.mod?"MOD":"STOCK"); }
                ImGui::PopID();
            }
            scroll=false;
        }
        ImGui::EndChild();
        { Font f(fMonoBold,14); ImGui::TextUnformatted("UP/DOWN  Select    TAB  Category    ENTER  Review"); }
    }
};
}
