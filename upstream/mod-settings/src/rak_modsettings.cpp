#include "settings.h"
#include "scene.h"
#include "preferences.h"
#include <paper.h>

namespace {
using namespace settings;
const MLApi* ml;
uintptr_t activeSite;
std::vector<Mod> mods;
size_t selected;
ATOM escapeCapture{};

void ReleaseCapture(bool escapeDown) {
    if (escapeCapture && !activeSite && !escapeDown)
        escapeCapture = DeleteAtom(escapeCapture);
}

void Close() {
    if (activeSite) ml->FreeMouse(id,0);
    activeSite = 0;
    mods.clear();
}

// Other mods poll the keyboard directly, even when an ImGui input has focus.
void PickShortcut(Field& f, bool opener) {
    Hotkey binding;
    Parse(f.draft,binding);
    int mask = binding.n ? binding.k[0].mods : 0;
    static const char* prefixes[] = {"","Ctrl+","Alt+","Ctrl+Alt+","Shift+","Ctrl+Shift+","Alt+Shift+","Ctrl+Alt+Shift+"};
    // A modifier can be selected before the key when a binding is off.
    if (!binding.n)
        for (int i = 1; i < 8; ++i) if (!strcmp(f.draft,prefixes[i])) mask = i;
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(width*.48f);
    if (ImGui::BeginCombo("##modifier",mask ? prefixes[mask] : "No modifier")) {
        for (int i = 0; i < 8; ++i) {
            if (ImGui::Selectable(i ? prefixes[i] : "No modifier",mask == i)) {
                const std::string old = f.draft;
                const auto first = old.substr(0,Low(old).find(" or "));
                const auto key = first.substr(first.rfind('+')+1);
                const auto next = prefixes[i] + (binding.n ? key : std::string{});
                if (next.size() < sizeof f.draft) strcpy_s(f.draft,next.c_str());
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##key","Choose key")) {
        auto item = [&](std::string key) {
            if (ImGui::Selectable(key.c_str())) strcpy_s(f.draft,(prefixes[mask]+key).c_str());
        };
        if (!opener && ImGui::Selectable("Unbound")) strcpy_s(f.draft,"none");
        for (int i = 1; i <= 24; ++i) item("F" + std::to_string(i));
        for (const auto& name : kNames) item(name.name);
        for (char c = 'A'; c <= 'Z'; ++c) item(std::string(1,c));
        for (char c = '0'; c <= '9'; ++c) item(std::string(1,c));
        ImGui::EndCombo();
    }
}

#include "panel.h"

void Frame(uintptr_t site) {
    // An Escape press can span several simulation ticks after the panel closes.
    if (escapeCapture && !activeSite) ReleaseCapture((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0);
    const bool pressed = ml->KeyPressed(id,toggle) != 0;
    if (activeSite && (pressed || activeSite != site)) return Close();
    if (!site) return;
    MLImGui ui{};
    if (!ml->ImGui(&ui) || !ui.context) return Close();
    if (!activeSite) {
        if (!pressed && !PauseButton(ui)) return;
        if (fleet::ReadLogScene(true) != fleet::Scene::Playing) return;
        wchar_t exe[MAX_PATH];
        const auto n = GetModuleFileNameW(nullptr,exe,MAX_PATH);
        if (!n || n >= MAX_PATH) return;
        mods = discover(*ml,fs::path(exe).parent_path() / "mods");
        if (mods.empty()) {
            ml->Toast("No configurable mods found.");
            return;
        }
        std::sort(mods.begin(),mods.end(),[](const Mod& a,const Mod& b) {
            return DisplayName(a.title) < DisplayName(b.title);
        });
        selected = 0;
        if (!escapeCapture) escapeCapture = AddAtomW(prefs::menuAtom);
        if (!escapeCapture) {
            ml->Toast("Cannot reserve Escape for Mod Settings.");
            return;
        }
        activeSite = site;
        ml->FreeMouse(id,1);
    }
    if (Draw(ui)) Close();
}

// The resident host checks for replacements at the tick boundary.
void Tick(uintptr_t) {}

bool Attach(const MLApi* api) {
    ml = api;
    if (!ml || ml->version < 5 || !ml->game_id || strcmp(ml->game_id,"8bc760ee0dcf")) return false;
    if (!ml->Subscribe(id,ML_TICK,reinterpret_cast<void*>(&Tick)) ||
        !ml->Subscribe(id,ML_FRAME,reinterpret_cast<void*>(&Frame))) {
        ml->Log(id,"Inactive. Cannot register the settings callbacks.");
        return false;
    }
    ml->Log(id,"Ready. Open Mod Settings in a match.");
    return true;
}
}  // namespace

#ifndef LIVE_SETTINGS
BOOL WINAPI DllMain(HINSTANCE, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) Attach(MLBind());
    return TRUE;
}
#endif
