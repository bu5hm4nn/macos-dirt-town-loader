#pragma once
#include "../upstream/DirtTownModLoader/src/mod_config.h"
namespace dtm {
struct Input;
cfg::Hotkey parseKey(const std::string& text);
bool pressed(const Input& input,const cfg::Hotkey& key,bool shiftFree);
std::string keyName(const std::string& text);
std::string canonical(const std::string& text);
}
