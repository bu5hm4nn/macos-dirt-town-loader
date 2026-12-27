// Included in rak_modsettings.cpp so both entry points share the same style.
constexpr ImU32 ink = IM_COL32(30,43,49,255), rail = IM_COL32(29,40,46,255);
constexpr ImU32 muted = IM_COL32(85,101,108,255), amber = IM_COL32(255,192,64,255);
constexpr ImU32 page = IM_COL32(247,248,245,255), line = IM_COL32(215,222,220,255);
constexpr ImU32 tint = IM_COL32(230,235,233,255), teal = IM_COL32(14,114,105,255);
constexpr ImU32 alert = IM_COL32(169,50,33,255);

struct PanelStyle {
    ImGuiStyle& style = ImGui::GetStyle();
    const ImGuiStyle previous = style;
    explicit PanelStyle(float k) {
        auto color = [&](ImGuiCol slot, ImU32 c) { style.Colors[slot] = ImGui::ColorConvertU32ToFloat4(c); };
        style.WindowPadding = {0,0};
        style.ItemSpacing = {8*k,6*k};
        style.FramePadding = {10*k,7*k};
        style.WindowBorderSize = style.ChildBorderSize = style.FrameBorderSize = 0;
        style.WindowRounding = 12*k;
        style.FrameRounding = style.PopupRounding = style.GrabRounding = 6*k;
        style.ScrollbarSize = 9*k;
        style.GrabMinSize = 12*k;
        color(ImGuiCol_WindowBg,page);
        color(ImGuiCol_ChildBg,0);
        color(ImGuiCol_PopupBg,page);
        color(ImGuiCol_Text,ink);
        color(ImGuiCol_TextDisabled,muted);
        color(ImGuiCol_FrameBg,tint);
        color(ImGuiCol_FrameBgHovered,line);
        color(ImGuiCol_FrameBgActive,line);
        color(ImGuiCol_Button,tint);
        color(ImGuiCol_ButtonHovered,line);
        color(ImGuiCol_ButtonActive,amber);
        color(ImGuiCol_Header,tint);
        color(ImGuiCol_HeaderHovered,line);
        color(ImGuiCol_HeaderActive,line);
        color(ImGuiCol_TextSelectedBg,IM_COL32(255,192,64,135));
        color(ImGuiCol_ScrollbarBg,0);
        color(ImGuiCol_ScrollbarGrab,IM_COL32(136,151,153,170));
        color(ImGuiCol_ScrollbarGrabHovered,muted);
        color(ImGuiCol_ScrollbarGrabActive,teal);
    }
    ~PanelStyle() { style = previous; }
};

std::string DisplayName(std::string s) {
    if (s.size() > 3 && s.compare(0,3,"Rak") == 0 && s[3] >= 'A' && s[3] <= 'Z') {
        s.erase(0,3);
        for (size_t i = s.size()-1; i; --i)
            if (s[i] >= 'A' && s[i] <= 'Z' && s[i-1] >= 'a' && s[i-1] <= 'z') s.insert(i," ");
    }
    std::replace(s.begin(),s.end(),'_',' ');
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0]-32);
    return s;
}

void SlidersIcon(ImVec2 p, float k, ImU32 color) {
    auto* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < 3; ++i) {
        const float y = p.y + (4+8*i)*k;
        d->AddLine({p.x,y},{p.x+23*k,y},color,2*k);
        d->AddCircleFilled({p.x+(i == 1 ? 16 : 7)*k,y},3*k,color);
    }
}

void Control(Mod& mod, Field& f) {
    using namespace ImGui;
    const float k = paper::S(), width = GetContentRegionAvail().x;
    auto* d = GetWindowDrawList();
    if (f.kind == "bool") {
        SetCursorPosX(GetCursorPosX()+width-46*k);
        if (InvisibleButton("##enabled",{46*k,GetFrameHeight()}))
            strcpy_s(f.draft,!strcmp(f.draft,"true") ? "false" : "true");
        bool on = !strcmp(f.draft,"true");
        const auto p = GetItemRectMin();
        float y = (p.y+GetItemRectMax().y)*.5f;
        d->AddRectFilled({p.x,y-12*k},{p.x+46*k,y+12*k},on ? teal : IM_COL32(132,145,149,255),12*k);
        d->AddCircleFilled({p.x+(on ? 34 : 12)*k,y},9*k,IM_COL32_WHITE);
        if (IsItemHovered()) SetMouseCursor(ImGuiMouseCursor_Hand);
        return;
    }
    if (f.kind == "key") PickShortcut(f,mod.folder == id);
    if (f.kind == "number" && f.low > -DBL_MAX/2 && f.high < DBL_MAX/2 && f.low < f.high) {
        double value{};
        if (!numeric(f.draft,value)) numeric(f.fallback,value);
        value = std::clamp(value,f.low,f.high);
        SetNextItemWidth(width - 98*k);
        PushStyleColor(ImGuiCol_FrameBg,0u);
        PushStyleColor(ImGuiCol_FrameBgHovered,0u);
        PushStyleColor(ImGuiCol_FrameBgActive,0u);
        PushStyleColor(ImGuiCol_SliderGrab,0u);
        PushStyleColor(ImGuiCol_SliderGrabActive,0u);
        if (SliderScalar("##slider",ImGuiDataType_Double,&value,&f.low,&f.high,"",
                ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat)) f.slide(value);
        PopStyleColor(5);
        const auto a = GetItemRectMin(), b = GetItemRectMax();
        const float y = (a.y+b.y)*.5f, pad = 8*k;
        const float x = a.x+pad+(b.x-a.x-2*pad)*float((value-f.low)/(f.high-f.low));
        d->AddLine({a.x+pad,y},{b.x-pad,y},line,5*k);
        d->AddLine({a.x+pad,y},{x,y},teal,5*k);
        d->AddCircleFilled({x,y},8*k,IsItemHovered() || IsItemActive() ? ink : teal);
        if (IsItemHovered() || IsItemActive()) SetTooltip("%g to %g",f.low,f.high);
        SameLine();
    }
    SetNextItemWidth(-1);
    if (!f.options.empty()) {
        if (BeginCombo("##value",f.draft)) {
            for (const auto& option : f.options)
                if (Selectable(option.c_str(),option == f.draft)) strcpy_s(f.draft,option.c_str());
            EndCombo();
        }
    } else InputText("##value",f.draft,sizeof f.draft,ImGuiInputTextFlags_AutoSelectAll);
}

void Editor(Mod& mod, Field& f) {
    using namespace ImGui;
    float k = paper::S(), width = GetContentRegionAvail().x;
    auto* d = GetWindowDrawList();
    Dummy({0,2*k});
    const auto p = GetCursorScreenPos();
    const float split = width*.55f;
    BeginGroup();
    PushTextWrapPos(GetCursorPosX()+split-20*k);
    { paper::Font bold(paper::fBold,18); TextUnformatted(DisplayName(f.name).c_str()); }
    if (!f.help.empty()) {
        paper::Font detail(paper::fLabel,15);
        TextColored(ColorConvertU32ToFloat4(muted),"%s",f.help.c_str());
    }
    PopTextWrapPos();
    EndGroup();
    if (BeginPopupContextItem("##reset")) {
        if (MenuItem("Restore default")) strcpy_s(f.draft,f.fallback.c_str());
        if (MenuItem("Undo edit")) strcpy_s(f.draft,f.saved.c_str());
        EndPopup();
    }
    const float bottom = GetItemRectMax().y;
    SetCursorScreenPos({p.x+split,p.y});
    BeginGroup();
    Control(mod,f);
    EndGroup();
    SetCursorScreenPos({p.x,std::max(bottom,GetItemRectMax().y)+6*k});
    const auto error = f.error(f.draft,mod.folder == id);
    if (!error.empty()) TextColored(ColorConvertU32ToFloat4(alert),"%s",error.c_str());
    if (f.saved != f.draft) d->AddCircleFilled({p.x-10*k,p.y+9*k},4*k,amber);
    const auto a = GetCursorScreenPos();
    d->AddLine({a.x,a.y+5*k},{a.x+width,a.y+5*k},line);
    Dummy({0,8*k});
}

bool Changed(const Field& f) { return f.saved != f.draft; }

void Footer(Mod& mod, float width) {
    using namespace ImGui;
    const float k = paper::S();
    const auto n = std::count_if(mod.fields.begin(),mod.fields.end(),Changed);
    const bool invalid = std::any_of(mod.fields.begin(),mod.fields.end(),[&](const Field& f) {
        return Changed(f) && !f.error(f.draft,mod.folder == id).empty();
    });
    const auto p = GetCursorScreenPos();
    if (Button("Defaults",{104*k,38*k}))
        for (auto& f : mod.fields) strcpy_s(f.draft,f.fallback.c_str());
    if (IsItemHovered()) SetTooltip("Preview defaults for %s",mod.title.c_str());
    if (n && width > 490*k) {
        SameLine();
        TextColored(ColorConvertU32ToFloat4(invalid ? alert : muted),"%d unsaved",int(n));
    }
    SameLine(0,0);
    SetCursorScreenPos({p.x+width-249*k,p.y});
    BeginDisabled(!n);
    if (Button("Discard",{95*k,38*k}))
        for (auto& f : mod.fields) strcpy_s(f.draft,f.saved.c_str());
    SameLine();
    BeginDisabled(invalid);
    PushStyleColor(ImGuiCol_Button,amber);
    PushStyleColor(ImGuiCol_ButtonHovered,IM_COL32(255,209,110,255));
    if (Button("Apply changes",{146*k,38*k})) {
        std::string message = "Saved on this PC.";
        for (auto& f : mod.fields) {
            if (!Changed(f)) continue;
            const auto result = f.apply(*ml,mod.folder);
            if (Changed(f)) {
                message = f.name + ": " + result;
                break;
            }
        }
        ml->Toast(message.c_str());
    }
    PopStyleColor(2);
    EndDisabled();
    EndDisabled();
}

constexpr auto fixedWindow = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

bool Draw(const MLImGui& ui) {
    using namespace ImGui;
    paper::Begin(ui);
    const auto screen = GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0) return true;
    const float k = paper::g_k = std::min({std::max(.85f,paper::S()),screen.x/790,screen.y/560});
    const float w = std::min(1030*k,screen.x*.95f), h = std::min(740*k,screen.y*.93f);
    const float side = 242*k;
    PanelStyle style(k);
    paper::Font body(paper::fLabel,17);
    SetNextWindowPos({screen.x*.5f,screen.y*.5f},ImGuiCond_Always,{.5f,.5f});
    SetNextWindowSize({w,h});
    bool close = IsKeyPressed(ImGuiKey_Escape,false);
    if (Begin("##rak_modsettings",nullptr,fixedWindow)) {
        auto* d = GetWindowDrawList();
        const auto p = GetWindowPos();
        d->AddRectFilled(p,{p.x+side,p.y+h},rail,12*k,ImDrawFlags_RoundCornersLeft);
        SlidersIcon({p.x+23*k,p.y+25*k},k,amber);
        SetCursorPos({59*k,22*k});
        { paper::Font bold(paper::fBlack,24); TextColored(ColorConvertU32ToFloat4(page),"Mod Settings"); }
        SetCursorPos({12*k,78*k});
        if (BeginChild("mods",{side-20*k,h-92*k})) {
            PushStyleVar(ImGuiStyleVar_ItemSpacing,{0,2*k});
            for (size_t i = 0; i < mods.size(); ++i) {
                PushID(int(i));
                const auto a = GetCursorScreenPos();
                if (InvisibleButton("##mod",{GetContentRegionAvail().x,37*k})) selected = i;
                const auto b = GetItemRectMax();
                const bool active = selected == i;
                auto* list = GetWindowDrawList();
                if (active || IsItemHovered())
                    list->AddRectFilled(a,b,active ? IM_COL32(54,69,75,255) : IM_COL32(41,55,61,255),6*k);
                if (active) list->AddRectFilled({a.x,a.y+6*k},{a.x+4*k,b.y-6*k},amber,2*k);
                paper::Font label(active ? paper::fBold : paper::fLabel,17);
                PushClipRect(a,{b.x-16*k,b.y},true);
                list->AddText({a.x+15*k,a.y+9*k},active ? amber : IM_COL32(219,227,229,255),
                    DisplayName(mods[i].title).c_str());
                PopClipRect();
                if (std::any_of(mods[i].fields.begin(),mods[i].fields.end(),Changed))
                    list->AddCircleFilled({b.x-9*k,a.y+18*k},4*k,amber);
                if (IsItemHovered()) {
                    SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (IsItemHovered(ImGuiHoveredFlags_DelayNormal)) SetTooltip("%s",mods[i].folder.c_str());
                }
                PopID();
            }
            PopStyleVar();
        }
        EndChild();
        auto& mod = mods[selected];
        SetCursorPos({side+30*k,19*k});
        PushClipRect(p,{p.x+w-68*k,p.y+70*k},true);
        { paper::Font title(paper::fBlack,30); TextUnformatted(DisplayName(mod.title).c_str()); }
        PopClipRect();
        SetCursorPos({w-56*k,17*k});
        close |= InvisibleButton("##close",{36*k,36*k});
        const auto a = GetItemRectMin();
        if (IsItemHovered()) {
            d->AddRectFilled(a,GetItemRectMax(),tint,6*k);
            SetTooltip("Close and discard unsaved changes (Esc)");
        }
        d->AddLine({a.x+11*k,a.y+11*k},{a.x+25*k,a.y+25*k},ink,2*k);
        d->AddLine({a.x+11*k,a.y+25*k},{a.x+25*k,a.y+11*k},ink,2*k);
        SetCursorPos({side,70*k});
        PushStyleVar(ImGuiStyleVar_WindowPadding,{30*k,6*k});
        if (BeginChild(mod.folder.c_str(),{w-side,h-144*k},ImGuiChildFlags_AlwaysUseWindowPadding)) {
            constexpr const char* titles[] = {"General","Tuning","Keybinds"};
            for (auto group : {Field::General,Field::Tuning,Field::Keybinds}) {
                const auto inGroup = [group](const Field& f) { return f.section() == group; };
                if (std::none_of(mod.fields.begin(),mod.fields.end(),inGroup)) continue;
                SetNextItemOpen(group != Field::Keybinds,ImGuiCond_Once);
                bool open;
                { paper::Font bold(paper::fBold,17); open = CollapsingHeader(titles[group]); }
                if (!open) continue;
                for (auto& f : mod.fields) {
                    if (!inGroup(f)) continue;
                    PushID(&f);
                    Editor(mod,f);
                    PopID();
                }
            }
        }
        EndChild();
        PopStyleVar();
        d->AddLine({p.x+side,p.y+h-70*k},{p.x+w,p.y+h-70*k},line);
        SetCursorPos({side+30*k,h-54*k});
        paper::Font action(paper::fBold,17);
        Footer(mod,w-side-60*k);
    }
    End();
    return close;
}

bool PauseButton(const MLImGui& ui) {
    using namespace ImGui;
    paper::Begin(ui);
    auto visible = [](ImGuiWindow* window) {
        return window && window->LastFrameActive >= 0 && window->LastFrameActive >= GetFrameCount()-1
            && !window->Collapsed;
    };
    auto* menu = FindWindowByName("esc card");
    if (!visible(menu) || visible(FindWindowByName("esc menu")) ||
        visible(FindWindowByName("controls")) || visible(FindWindowByName("leave"))) return false;

    const auto screen = GetIO().DisplaySize;
    const float k = paper::S();
    const float below = menu->Pos.y+menu->Size.y+8*k;
    const float right = menu->Pos.x+menu->Size.x+8*k;
    ImVec2 pos{menu->Pos.x,below};
    if (below+50*k > screen.y) {
        if (right+204*k <= screen.x) pos = {right,menu->Pos.y};
        else pos = {menu->Pos.x,std::max(0.f,menu->Pos.y-58*k)};
    }
    PanelStyle style(k);
    paper::Font bold(paper::fBold,19);
    SetNextWindowPos(pos);
    SetNextWindowSize({204*k,50*k});
    bool clicked = false;
    if (Begin("##rak_pause_settings",nullptr,fixedWindow | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoFocusOnAppearing)) {
        const auto p = GetWindowPos();
        clicked = InvisibleButton("Mod Settings",{204*k,50*k});
        const bool hover = IsItemHovered();
        auto* d = GetWindowDrawList();
        d->AddRectFilled(p,GetItemRectMax(),hover ? IM_COL32(255,212,116,255) : amber,7*k);
        SlidersIcon({p.x+17*k,p.y+13*k},k,ink);
        d->AddText({p.x+54*k,p.y+15*k},ink,"Mod Settings");
        if (hover) {
            SetMouseCursor(ImGuiMouseCursor_Hand);
            char key[64]{};
            if (ml->KeyName && ml->KeyName(id,toggle,key,sizeof key) && *key) SetTooltip("%s",key);
        }
    }
    End();
    return clicked;
}
