#include "modloader.h"
static const MLApi* ml;
static void tick(uintptr_t site) {
    static bool seen;
    if (!seen && site) { seen = true; ml->Log("hello", "tick %zu", (size_t)site); }
}
static void frame(uintptr_t site) {
    static bool seen;
    if (seen) return;
    seen = true;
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
    return 1;
}
