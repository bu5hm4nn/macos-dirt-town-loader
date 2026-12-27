#pragma once
#include "modloader.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace dtm {
// Match the Windows SDK's bounded, immediately copied strings. Avoid splitting
// UTF-8 characters at a buffer boundary.
inline std::string hudText(const char* p, size_t limit) {
    if (!p) return {};
    size_t n = 0;
    while (n < limit && p[n]) ++n;
    while (n && (static_cast<unsigned char>(p[n]) & 0xc0) == 0x80) --n;
    return {p, n};
}
struct Hud {
    struct Card {
        std::string title, state, hint;
        std::vector<std::pair<std::string,std::string>> keys;
        bool operator==(const Card& b) const {
            return title == b.title && state == b.state && hint == b.hint && keys == b.keys;
        }
    };
    struct Slot { Card content; uint64_t until = 0; };
    std::array<Slot,4> slots{};
    std::string toast;
    uint64_t toastUntil = 0;
    void card(const MLCard* c, uint64_t now) {
        if (!c || !c->title) return;
        auto title = hudText(c->title, 47);
        Slot* slot = nullptr;
        for (auto& s : slots) {
            if (s.content.title == title) { slot = &s; break; }
            if (!slot && (!s.until || now > s.until)) slot = &s;
        }
        if (!slot) return;
        Card data{title, hudText(c->state,111), hudText(c->hint,95), {}};
        for (int i = 0; i < std::clamp(c->keys,0,3); ++i)
            data.keys.emplace_back(hudText(c->key[i],15), hudText(c->what[i],55));
        *slot = {std::move(data), now + 300};
    }
    void notice(const char* message, uint64_t now) {
        if (!message || !*message) return;
        toast = hudText(message,95);
        toastUntil = now + 2500;
    }
    std::vector<Card> cards(uint64_t now) const {
        std::vector<Card> out;
        for (const auto& s : slots) if (s.until && now <= s.until) out.push_back(s.content);
        return out;
    }
};
}
void setupHud(MLApi& api);
