#pragma once
#include "placement.hpp"
#include "placement-sheet.hpp"

namespace placement {
struct StationPage {
    enum class Intent { none, review, order };
    Intent intent=Intent::none;
    std::vector<station::Quote> rows;
    station::Quote quote;
    std::string status;
    unsigned selected=0;
    bool loaded=false,scroll=false;
    double clicked=0,reviewed=0;
    uint64_t generation=0;
    bool reviewing() const { return !quote.id.empty(); }
    bool canConfirm(double time) const {
        return reviewing() && station::source.order && quote.reason.empty() &&
               time-reviewed>=.6 && time-reviewed<=15 && intent==Intent::none;
    }
    void input(int key,double time) {
        if (intent!=Intent::none) return;
        if (reviewing()) {
            if (key==53) { quote={}; scroll=true; }
            else if (key==16 && canConfirm(time)) { intent=Intent::order; clicked=time; }
            return;
        }
        if (rows.empty()) return;
        if (key==126 || key==125) {
            selected=(selected+(key==126 ? rows.size()-1 : 1))%rows.size(); scroll=true;
        } else if (key==36 || key==76) { intent=Intent::review; clicked=time; }
    }
    // Called after the site's step, never during drawing. A row click or Enter
    // only reads a quote. An order requires a later, distinct confirmation.
    bool step(double time,void(*flushWorld)(),bool& flushed) {
        const auto action=intent;
        intent=Intent::none;
        bool fresh=current.generation==generation+1 && time-clicked<=.4;
        generation=current.generation;
        if (!loaded) {
            loaded=true;
            if (current.walker() && playing()) rows=station::catalog(station::source);
            ml_log("DTM station: %zu listed items, orders=%d",rows.size(),int(station::source.order!=nullptr));
            if (rows.empty()) status="No station catalog available in this session.";
        }
        if (action==Intent::none) return false;
        if (!fresh || selected>=rows.size() || !current.walker() || !playing()) {
            quote={}; status="Selection expired. Review the item again."; return false;
        }
        const auto& row=rows[selected];
        if (action==Intent::review) {
            status.clear();
            quote=station::quote(station::source,current.site,row.id);
            if (!reviewing()) {status=quote.reason;return false;}
            reviewed=time;
            ml_log("DTM station: quote %s type=%x vehicles=%d fee=%.2f refusal=%s",quote.id.c_str(),unsigned(quote.kind),quote.vehicles,quote.price,quote.reason.empty()?"none":quote.reason.c_str());
            return false;
        }
        if (!canConfirm(time) || row.id!=quote.id) {quote={}; status="Review the current fee again."; return false;}
        auto request=reinterpret_cast<decltype(&DTMWorldRequest)>(dlsym(RTLD_DEFAULT,"DTMWorldRequest"));
        const auto* w=provider();
        offerings=station::catalog(station::source);
        permit={quote,current.generation}; delivered=-1; orderStatus.clear();
        w->menuOpen(1);
        bool accepted=request && request(DTM_DELIVER,current.generation,0,quote.id.c_str());
        w->menuOpen(0);
        if (accepted) {flushWorld(); flushed=true;}
        permit={}; quote={};
        if (accepted && delivered>=0) return true;
        status=orderStatus.empty()?"Order not confirmed. Check the station before retrying.":orderStatus;
        return false;
    }
    void draw(float scale,double time) {
        using namespace paper;
        if (reviewing()) {
            { Font f(fBold,19); ImGui::TextWrapped("%s",quote.title.c_str()); }
            { Font f(fMono,15); ImGui::Text("%s   /   %d of 20 vehicles",quote.id.c_str(),quote.vehicles); }
            Rule();
            if (!quote.reason.empty()) {
                Font f(fBold,16); ImGui::TextWrapped("Unavailable: %s",quote.reason.c_str());
            } else {
                { Font f(fBlack,22); ImGui::Text("Delivery fee: $%.2f",quote.price); }
                if (station::source.order) {
                    Font f(fLabel,15);
                    ImGui::TextWrapped("Order one more using the game's delivery rules. This spends in-game funds and autosaves.");
                    if (canConfirm(time)) {
                        if (Button("Confirm order  [Y]",{240*scale,0},true)) input(16,time);
                    } else if (time-reviewed>15) ImGui::TextUnformatted("Quote expired. Go back and review again.");
                } else {
                    Font f(fLabel,16); ImGui::TextUnformatted("Preview only. No order will be placed.");
                }
            }
            if (Button("Back  [Esc]",{150*scale,0},false)) input(53,time);
            return;
        }
        { Font f(fLabel,15); ImGui::TextUnformatted("Select an item to check the delivery fee and availability."); }
        if (!status.empty()) { Font f(fBold,15); ImGui::TextWrapped("%s",status.c_str()); }
        if (rows.empty()) return;
        if (ImGui::BeginChild("##catalog",{0,270*scale},0,ImGuiWindowFlags_NoNav|ImGuiWindowFlags_NoBackground)) {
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
                { Font f(fBold,16); d->PushClipRect(pos,{pos.x+width-104*scale,pos.y+39*scale},true);
                  d->AddText({pos.x+10*scale,pos.y+10*scale},color,row.title.c_str());d->PopClipRect(); }
                { Font f(fMono,13); d->AddText({pos.x+width-99*scale,pos.y+12*scale},color,
                    row.kind==0x100?"VEHICLE":row.kind==0x102?"TRAILER":"ATTACHMENT"); }
                ImGui::PopID();
            }
            scroll=false;
        }
        ImGui::EndChild();
        { Font f(fMonoBold,14); ImGui::TextUnformatted("UP/DOWN  Select    ENTER  Review"); }
    }
};
}
