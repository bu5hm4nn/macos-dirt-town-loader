#include "../../src/key_name.hpp"
#include "../../compat/win32/virtual-keys.hpp"
#include "../../upstream/DirtTownModLoader/src/mod_config.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cfg {
#include "hotkeys.inc"
}

namespace dtm {
std::string canonical(const std::string& text) { return cfg::NameKey(text); }
std::string keyName(const std::string& text) {
    cfg::Hotkey h{};
    return cfg::Parse(text,h) ? cfg::Name(h) : std::string{};
}
std::array<std::string,4> bindings(const std::string& text) {
    cfg::Hotkey h{};
    std::array<std::string,4> result{};
    static_assert(std::size(h.k)==std::size(result));
    if (!cfg::Parse(text,h)) return result;
    for (int i=0;i<h.n;++i) {
        cfg::Hotkey one{};
        one.n=1; one.k[0]=h.k[i];
        result[i]=cfg::Name(one);
    }
    return result;
}
}
