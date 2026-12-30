#pragma once
#include "paper.h"

namespace placement::sheet {
// Use the original SDK's paper texture, metal clip, font metrics and palette.
// The bridge already draws in the game's own context; no context swap needed.
inline void fonts(const MLImGui* g,float scale) {
    paper::g_k=scale;
    if (!g) return;
    paper::fBlack=static_cast<ImFont*>(g->font_black);
    paper::fBold=static_cast<ImFont*>(g->font_bold);
    paper::fLabel=static_cast<ImFont*>(g->font_regular);
    paper::fMono=static_cast<ImFont*>(g->font_mono);
    paper::fMonoBold=static_cast<ImFont*>(g->font_mono_bold);
}
inline const char* title(const std::string& model) {
    if (model=="large_loader") return "Large loader";
    if (model=="hauler_2") return "Hauler 2";
    if (model=="hauler") return "Hauler";
    if (model=="dozer") return "Dozer";
    return model.c_str();
}
inline bool machine(uint64_t slot,const std::string& model,double distance,bool selected) {
    using namespace paper;
    const float k=S(), h=46*k, width=ImGui::GetContentRegionAvail().x;
    auto* dl=ImGui::GetWindowDrawList();
    ImVec2 a=ImGui::GetCursorScreenPos(), b{a.x+width,a.y+h};
    ImGui::PushID(int(slot));
    const bool clicked=ImGui::InvisibleButton("##bring",{width,h});
    const bool hover=ImGui::IsItemHovered(), down=ImGui::IsItemActive();
    ImGui::PopID();
    if (!ImGui::IsItemVisible()) return clicked;
    if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    auto bg=down ? kRed : selected ? kInk : hover ? IM_COL32(255,244,206,240) : IM_COL32(255,248,213,110);
    auto fg=selected || down ? kPaperTop : kInk;
    dl->AddRectFilled(a,b,bg);
    if (selected || hover) dl->AddRectFilled(a,{a.x+5*k,b.y},down?kInk:kRed);
    auto text=[&](ImFont* font,float size,const char* label,float x,ImU32 color,bool right=false) {
        Font f(font,size);
        auto s=ImGui::CalcTextSize(label);
        float left=right ? x-s.x : x;
        dl->AddText({std::floor(left),std::floor(a.y+(h-s.y)*.5f)},color,label);
        return right ? left : left+s.x;
    };
    char number[18],metres[32];
    snprintf(number,sizeof number,"%02llu",(unsigned long long)slot);
    if (std::isfinite(distance)) snprintf(metres,sizeof metres,"%.0f m",distance);
    else snprintf(metres,sizeof metres,"-- m");
    text(fMonoBold,14,number,a.x+16*k,selected||down ? fg : kMuted);
    float line=a.x+58*k;
    dl->AddLine({line,a.y+11*k},{line,b.y-11*k},Col(fg,.32f),Px(1));
    float left=text(fBold,18,title(model),line+14*k,fg);
    float right=text(fMono,15,metres,b.x-116*k,fg,true);
    if (!selected && !down) Leader(dl,left+10*k,right-9*k,a.y+h*.59f,.32f);
    text(fBlack,13,"BRING",b.x-38*k,selected||down ? fg : kRed,true);
    ImU32 accent=selected||down ? fg : kRed;
    float x=b.x-22*k,y=a.y+h*.5f;
    dl->AddLine({x-6*k,y-5*k},{x,y},accent,2*k);
    dl->AddLine({x,y},{x-6*k,y+5*k},accent,2*k);
    return clicked;
}
}
