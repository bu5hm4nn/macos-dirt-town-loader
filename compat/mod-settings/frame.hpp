#pragma once
// Private adapter for DrRak72 Mod Settings v1.3.1 only. Its Frame argument is
// an identity used solely for equality tests; it never queries the site. Feed
// it a small generation number, never a cached or fabricated game pointer.
#include "dtm_windows_entry.hpp"
#include <chrono>
#include <cstring>

namespace rak_mac {
struct SceneIdentity {
    uintptr_t lastID = 0, generation = 0;
    using Clock = std::chrono::steady_clock;
    Clock::time_point lastFresh{};
    uintptr_t update(uintptr_t site, Clock::time_point now) {
        if (now-lastFresh > std::chrono::milliseconds(500)) lastID = 0;
        if (site) {
            if (lastID != site) ++generation;
            lastID = site;
            lastFresh = now;
        }
        return lastID ? generation : 0;
    }
};
inline const MLApi* original;
inline void (*draw)(uintptr_t);
inline SceneIdentity scene;
inline void onFrame(uintptr_t site) {
    draw(scene.update(site,SceneIdentity::Clock::now()));
}
inline int subscribe(const char* id,int event,void* fn) {
    if (event != ML_FRAME) return original->Subscribe(id,event,fn);
    if (!fn || !id || std::strcmp(id,"rak_modsettings") || draw) return 0;
    draw = reinterpret_cast<void(*)(uintptr_t)>(fn);
    if (original->Subscribe(id,event,reinterpret_cast<void*>(onFrame))) return 1;
    draw = nullptr;
    return 0;
}
inline const MLApi* bind() {
    original = MLBind();
    if (!original || original->version < 5) return nullptr;
    static MLApi proxy;
    proxy = *original;
    proxy.Subscribe = subscribe;
    return &proxy;
}
}
// Forced into the pinned plugin translation unit only, after the SDK headers.
#define MLBind() rak_mac::bind()
