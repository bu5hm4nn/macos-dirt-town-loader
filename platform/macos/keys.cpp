#include "../../src/input.hpp"
#include "../../compat/win32/virtual-keys.hpp"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace cfg {
namespace {
using SHORT=short;
thread_local const dtm::Input* buttons=nullptr;
// Feed the upstream matcher only this application's physical-key snapshot.
SHORT GetAsyncKeyState(int vk) {
    if (!buttons) return 0;
    bool down=false;
    switch (vk) {
        case VK_CONTROL: down=buttons->modifiers & dtm::Input::Ctrl; break;
        case VK_MENU: down=buttons->modifiers & dtm::Input::Alt; break;
        case VK_SHIFT: down=buttons->modifiers & dtm::Input::Shift; break;
        default: {
            Hotkey one{}; one.n=1; one.k[0].vk=static_cast<unsigned short>(vk);
            down=buttons->held.count(Name(one))!=0;
        }
    }
    return down ? -32768 : 0;
}
}
#include "hotkeys.inc"
}

namespace dtm {
std::string canonical(const std::string& text) { return cfg::NameKey(text); }
cfg::Hotkey parseKey(const std::string& text) {
    cfg::Hotkey h{};
    return cfg::Parse(text,h) ? h : cfg::Hotkey{};
}
std::string keyName(const std::string& text) { return cfg::Name(parseKey(text)); }
bool pressed(const Input& input,const cfg::Hotkey& key,bool shiftFree) {
    if (input.modifiers & Input::Command) return false;
    struct Restore { const Input* old; ~Restore(){cfg::buttons=old;} } restore{cfg::buttons};
    cfg::buttons=&input;
    return cfg::Held(key,shiftFree);
}
}
