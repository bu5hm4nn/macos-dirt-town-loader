#pragma once
#include "modloader.h"
#include "key_name.hpp"
#include <map>
#include <set>

namespace dtm {
// Process-local buttons only. Never persist events or poll other applications.
struct Input {
    enum { Ctrl = 1, Alt = 2, Shift = 4, Command = 8 };
    unsigned modifiers = 0;
    std::set<std::string> held;
    std::map<std::pair<std::string,std::string>, bool> previous;
    void reset() { modifiers = 0; held.clear(); previous.clear(); }
    bool query(const char* mod,const char* name,const std::string& value,bool edge) {
        return query(mod,name,parseKey(value),edge);
    }
    bool query(const char* mod,const char* name,const cfg::Hotkey& key,bool edge) {
        bool down = pressed(*this,key,true);
        if (!edge) return down;
        auto& last = previous[{mod,name}];
        bool result = down && !last;
        last = down;
        return result;
    }
};
} // namespace dtm
void setupMacInput(MLApi& api);
