#pragma once
#include "../upstream/DirtTownModLoader/src/mod_config.h"

namespace dtm::settings {
struct Options { bool extendedLuau=false, reload=false, spawner=false, developer=false; };
Options initialize(const std::filesystem::path& root,cfg::LogFn log);
bool declare(const std::string& id,const std::vector<cfg::Setting>& definitions);
std::string get(const char* id,const char* key);
cfg::Hotkey hotkeys(const char* id,const char* key);
bool set(const char* id,const char* key,const char* value);
}
