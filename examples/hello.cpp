#include "modloader.h"
void showDiagnostics(const MLApi*);
static const MLApi* ml;
static void tick(uintptr_t site) { ml->Log("hello", "tick %zu", (size_t)site); }
static void frame(uintptr_t site) {
    MLImGui gui{};
    ml->Log("hello", "frame %zu gui=%d", (size_t)site, ml->ImGui(&gui));
}
ML_MAC_INIT {
    ml = MLBind();
    if (!ml || ml->version < 5) return 0;
    char greeting[128];
    if (!ml->Setting("hello", "greeting", greeting, sizeof greeting)) return 0;
    ml->Log("hello", "%s; tick=%d frame=%d", greeting,
            ml->Subscribe("hello", ML_TICK, (void*)tick),
            ml->Subscribe("hello", ML_FRAME, (void*)frame));
    showDiagnostics(ml);
    return 1;
}
