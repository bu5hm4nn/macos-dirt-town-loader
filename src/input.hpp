#pragma once
#include "modloader.h"
#include "key_name.hpp"
#include <map>
#include <set>

namespace dtm {
// Process-local buttons only. Never persist events or consume them from the game.
struct Input {
    enum { Ctrl = 1, Alt = 2, Shift = 4, Command = 8 };
    unsigned modifiers = 0;
    std::set<std::string> held;
    std::map<std::pair<std::string,std::string>, bool> previous;
    void reset() { modifiers = 0; held.clear(); previous.clear(); }
    bool matches(std::string key) const {
        if (key.empty() || (modifiers & Command)) return false;
        unsigned wanted = 0;
        for (auto part : {std::pair{"Ctrl+", Ctrl}, {"Alt+", Alt}, {"Shift+", Shift}}) {
            if (key.rfind(part.first, 0) == 0) {
                wanted |= part.second;
                key.erase(0, std::char_traits<char>::length(part.first));
            }
        }
        return wanted == modifiers && held.count(key);
    }
    bool query(const char* mod, const char* name, const std::string& value, bool edge) {
        bool down = false;
        for (const auto& key : bindings(value)) {
            if (matches(key)) { down=true; break; }
        }
        if (!edge) return down;
        auto& last = previous[{mod,name}];
        bool result = down && !last;
        last = down;
        return result;
    }
};
} // namespace dtm
void setupMacInput(MLApi& api);
