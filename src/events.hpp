#pragma once
#include "adapter.h"
#include <array>
#include <atomic>
#include <vector>

namespace dtm {
inline constexpr const char* eventNames[] = {"", "tick", "frame", "draw_item", "trailer_item",
    "trailer_mask", "physics_step", "machine_panel", "cab_screen", "camera"};
static_assert(std::size(eventNames) == ML_EVENT_COUNT);
struct Subscriber {
    uint32_t events = 0;
    std::atomic<unsigned> failures{0};
    const char* name = nullptr;
};
// Registration is completed before starting the provider. No vector mutations
// while callbacks are dispatched on the main or physics thread.
struct Events {
    struct Entry { Subscriber* owner; void* fn; };
    std::array<std::vector<Entry>, ML_EVENT_COUNT> lists;
    uint32_t extra = 0;
    int add(Subscriber& owner, const DTMBridge& bridge, int ev, void* fn) {
        if (!fn || ev <= 0 || ev >= ML_EVENT_COUNT) return 0;
        auto bit = 1u << ev;
        if (!(owner.events & bit) || lists[ev].size() >= 32) return 0;
        if (!(ev == ML_TICK ? bridge.tick : ev == ML_FRAME ? bridge.frame : (extra & bit))) return 0;
        lists[ev].push_back({&owner,fn});
        return 1;
    }
    void rollback(Subscriber& owner) {
        for (auto& list : lists)
            while (!list.empty() && list.back().owner == &owner) list.pop_back();
    }
    template<class Invoke> void each(int ev, const MLApi& api, Invoke invoke) const {
        for (const auto& entry : lists[ev]) {
            auto& owner = *entry.owner;
            if (owner.failures.load() >= 3) continue;
            try { invoke(entry.fn); }
            catch (...) {
                auto count = ++owner.failures;
                api.Log(owner.name, "exception in %s%s", eventNames[ev], count == 3 ? "; disabling callbacks" : "");
            }
        }
    }
};
}
