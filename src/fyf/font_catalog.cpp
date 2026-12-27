// Compiled only into the optional source host against its own ImGui headers.
// This helper is private to the adapter; MLImGui stays identical to Windows.
#include "imgui.h"
#include "modloader.h"
#include <cstring>

extern "C" __attribute__((visibility("default"))) unsigned DTMResolveFontsV1(MLImGui* out) {
    if (!out || !out->context || out->context != ImGui::GetCurrentContext()) return 0;
    auto* atlas = ImGui::GetIO().Fonts;
    if (!atlas) return 0;
    struct Role { const char* file; void** slot; };
    const Role roles[] = {{"Roboto-Regular.ttf", &out->font_regular}, {"Roboto-Bold.ttf", &out->font_bold},
                          {"Roboto-Black.ttf", &out->font_black}, {"CourierPrime-Regular.ttf", &out->font_mono},
                          {"CourierPrime-Bold.ttf", &out->font_mono_bold}};
    unsigned found = 0;
    for (auto* font : atlas->Fonts) {
        if (!font) continue;
        auto* name = font->GetDebugName();
        if (!name) continue;
        for (unsigned i = 0; i < 5; ++i) {
            if (!(found & (1u << i)) && std::strstr(name,roles[i].file)) {
                *roles[i].slot = font;
                found |= 1u << i;
            }
        }
    }
    return found;
}
