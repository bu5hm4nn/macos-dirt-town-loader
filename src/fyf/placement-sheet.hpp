#pragma once
#include "paper.h"
#include "placement-search.hpp"

namespace placement::sheet {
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
    if (auto p=profile(model)) return p->title;
    return model.c_str();
}
}
