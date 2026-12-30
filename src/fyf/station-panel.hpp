#pragma once
#include "placement.hpp"
#include "placement-sheet.hpp"

namespace placement {
struct StationPage {
    enum class Intent { none, review, confirm };
    Intent intent=Intent::none;
    station::Action action=station::Action::bring;
    struct Listing : station::Quote {
        int slot=-1;
        std::string instance;
        double distance=NAN;
        explicit Listing(const station::Quote& q):station::Quote(q) {}
    };
    std::vector<Listing> rows;
    std::vector<station::Quote> snapshot;
    int vehicles=-1;
    double fee=NAN,refreshAt=0;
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
        if (!returning() && key==1 && stock) {
            stockOpen[group]=!stockOpen[group]; selected=0; scroll=true; loaded=false; rows.clear(); return;
        }
        if (rows.empty()) return;
        if (key==126 || key==125) {
            selected=(selected+(key==126 ? rows.size()-1 : 1))%rows.size(); scroll=true;
        } else if (key==36 || key==76) { intent=Intent::review; clicked=time; }
    }
    void roster(const std::vector<station::Quote>& all) {
        auto& src=station::source;
        if (!src.owned || !src.rowOf || !src.sendCheck || !src.send) {status="Send back unavailable on this build.";return;}
        auto walker=current.walker();
        size_t count=0;
        auto list=ml_machines(current.site,&count);
        if (!walker || !list || count>4096) {status="Machine list unavailable.";return;}
        double p[3]{}; ml_pose(walker,p);
        for (size_t i=0;i<count;++i) {
            auto m=list[i];
            if (!m || m==walker || ml_is_walker(m) || !src.owned(current.site,i)) continue;
            const auto* id=src.rowOf(current.site,i);
            if (!id || id->empty() || id->size()>128) continue;
            auto item=std::find_if(all.begin(),all.end(),[&](const auto& r){return r.id==*id;});
            if (item==all.end() || item->returnTab!=group) continue;
            auto name=returnName(int(i),item->id);
            if (name.empty()) continue;
            double q[3]{}; ml_pose(m,q);
            rows.emplace_back(*item);
            auto& row=rows.back();
            row.slot=int(i); row.instance=std::move(name);
            row.distance=std::hypot(q[0]-p[0],q[2]-p[2]);
        }
        if (rows.empty() && status.empty()) status="No owned machines in this category on this site.";
    }
    void refresh() {
        auto all=station::catalog(station::source);
        int previous=selected<rows.size() ? rows[selected].slot : -1;
        rows.clear();
        if (returning()) {
            bool first=!loaded;
            loaded=true; stock=modded=0;
            if (status=="No owned machines in this category on this site.") status.clear();
            roster(all);
            selected=0;
            for (unsigned i=0;i<rows.size();++i) if (rows[i].slot==previous) selected=i;
            if (first) ml_log("DTM station: send back group=%d owned instances=%zu",group,rows.size());
            return;
        }
        for (auto& row:all) if (row.orderTab==group) rows.emplace_back(row);
        modded=std::count_if(rows.begin(),rows.end(),[](auto& r){return r.mod;});
        stock=rows.size()-modded;
        if (!stockOpen[group]) rows.erase(rows.begin()+modded,rows.end());
        snapshot=std::move(all);
        loaded=true;
        ml_log("DTM station: group=%d stock=%zu modded=%zu action=%d",group,stock,modded,int(action));
        if (!stock && !modded) status="No station items in this category.";
    }
    // Quote and confirmation are separate input edges in separate frames.
    // No borrowed machine, catalog or site pointer survives the step.
    bool step(double time,void(*flushWorld)(),bool& flushed) {
        auto todo=intent; intent=Intent::none;
        bool fresh=current.generation==generation+1 && time-clicked<=.4;
        generation=current.generation;
        if (current.walker() && (!loaded || (returning() && !reviewing() && todo==Intent::none && time>=refreshAt))) {
            if (!playing(&epoch)) { rows.clear(); status="Cannot confirm single-player gameplay."; return false; }
            refresh(); refreshAt=returning() ? time+.5 : 0;
        }
        // The upstream sheet asks for these figures every 500 ms. Sample
        // inside the site callback, never in the render pass.
        if (loaded && !returning() && !reviewing() && current.walker() && time>=refreshAt) {
            refreshAt=time+.5;
            const auto& src=station::source;
            if (src.count && src.fee) {
                vehicles=src.count(current.site); fee=NAN;
                for (auto& row:snapshot) if (row.kind==0x100 && !row.mod) {
                    fee=src.fee(current.site,row.id); break;
                }
            }
        }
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
                slot=row.slot; instance=row.instance;
                if (instance.empty() || returnName(slot,row.id)!=instance) quote.reason="This machine changed or is no longer yours.";
                else if (auto refusal=station::source.sendCheck(current.site,0,slot)) {
                    quote.reason=station::text(refusal,220);
                    if (quote.reason.empty()) quote.reason="The station refused this return.";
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
            if (slot!=row.slot || instance.empty() || instance!=row.instance || returnName(slot,row.id)!=instance) {
                quote={}; status="Owned machine changed. Review again."; return false;
            }
        }
        auto request=reinterpret_cast<decltype(&DTMWorldRequest)>(dlsym(RTLD_DEFAULT,"DTMWorldRequest"));
        const auto* w=provider();
        offerings=station::catalog(station::source);
        permit={quote,current.generation,action}; delivered=-1; orderStatus.clear(); returnTarget=slot; returnInstance=instance;
        w->menuOpen(1);
        bool accepted=request && request(returning()?DTM_SEND_BACK:DTM_DELIVER,current.generation,
                                         returning()?uint64_t(slot)+1:0,quote.id.c_str());
        w->menuOpen(0);
        if (accepted) {flushWorld(); flushed=true;}
        permit={}; quote={}; returnTarget=-1; returnInstance.clear();
        if (accepted && delivered>=0) return true;
        status=orderStatus.empty()?"Not confirmed. Check the station before retrying.":orderStatus;
        return false;
    }
    void draw(float scale,double time) {
        using namespace paper;
        if (reviewing()) {
            { Font f(fBold,19); ImGui::TextWrapped("%s",quote.title.c_str()); }
            { Font f(fMono,15);
              if (returning()) ImGui::TextWrapped("#%02d   %s",slot+1,instance.c_str());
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
        if (!returning()) return; // the upstream sheet owns the order lists
        const char* labels[]={"Machines","Attachments","Trailers"};
        int tab=ButtonRow(labels,group,4200,13);
        if (tab>=0) category(tab);
        { Font f(fLabel,15); ImGui::TextUnformatted("Select an owned machine on this site to review its return."); }
        if (!status.empty()) { Font f(fBold,15); ImGui::TextWrapped("%s",status.c_str()); }
        if (rows.empty()) return;
        if (ImGui::BeginChild("##catalog",{0,260*scale},0,ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground)) {
            for (unsigned i=0;i<rows.size();++i) {
                const auto& row=rows[i];
                ImGui::PushID(row.slot);
                auto pos=ImGui::GetCursorScreenPos();
                float width=ImGui::GetContentRegionAvail().x;
                if (ImGui::InvisibleButton("##quote",{width,39*scale}) && intent==Intent::none) {selected=i;input(36,time);}
                if (selected==i && scroll) ImGui::SetScrollHereY(.5f);
                auto* d=ImGui::GetWindowDrawList();
                bool hover=ImGui::IsItemHovered();
                if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                d->AddRectFilled(pos,{pos.x+width,pos.y+39*scale},i==selected?kInk:Col(kInk,hover?.18f:.055f));
                auto color=i==selected?kPaperTop:kInk;
                {
                    char number[16],distance[32]="-- m";
                    snprintf(number,sizeof number,"#%02d",row.slot+1);
                    if (std::isfinite(row.distance)) snprintf(distance,sizeof distance,"%.0f m",row.distance);
                    Font f(fMonoBold,14);
                    d->AddText({pos.x+10*scale,pos.y+11*scale},color,number);
                    d->AddText({pos.x+width-10*scale-ImGui::CalcTextSize(distance).x,pos.y+11*scale},color,distance);
                }
                { Font f(fBold,16); d->PushClipRect(pos,{pos.x+width-80*scale,pos.y+39*scale},true);
                  d->AddText({pos.x+67*scale,pos.y+10*scale},color,row.title.c_str());d->PopClipRect(); }
                ImGui::PopID();
            }
            scroll=false;
        }
        ImGui::EndChild();
        { Font f(fMonoBold,14); ImGui::TextUnformatted("UP/DOWN  Select    TAB  Category    ENTER  Review"); }
    }
};
}
