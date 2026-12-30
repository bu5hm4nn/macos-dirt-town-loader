#include "../src/settings.hpp"
#include "../src/input.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <unistd.h>

namespace fs=std::filesystem;
static void logLine(const char*,...) {}
static std::string read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    assert(in);
    return std::string(std::istreambuf_iterator<char>(in),{});
}
int main() {
    char path[]="build/ini test.XXXXXX";
    assert(mkdtemp(path));
    const fs::path root=path,dir=root/"mod_configs",ini=dir/"sample.ini";
    fs::create_directory(dir);
    std::ofstream(dir/"mod_loader.ini")<<"spawner = false\r\nspawner menu = Alt+F8\r\n"
        "modder mode = YES\r\nhot reload = on\r\nextended luau = 1\r\n";
    const auto before=read(dir/"mod_loader.ini");
    using namespace dtm::settings;
    const auto options=initialize(root,logLine);
    assert(!options.spawner && options.reload && options.extendedLuau);
    assert(cfg::Name(hotkeys("mod_loader","spawner menu"))=="Alt+F8");
    assert(!set("mod_loader","hot reload","false") && read(dir/"mod_loader.ini")==before);
    std::string longValue(3200,'t');
    std::ofstream(ini)<<"\xef\xbb\xbf" "open_key = invalid  # keep me\r\nlabel = "<<longValue<<"\r\n";
    std::vector<cfg::Setting> defs={{"Open Key","F10","Toggle"},{"label","default",""},{"height","3.5","Metres"}};
    assert(declare("sample",defs));
    assert(get("SAMPLE","Open Key")=="invalid" && get("sample","label")==longValue);
    assert(cfg::Name(hotkeys("sample","open__key"))=="F10");
    assert(set("sample","Open Key","H or Alt+I or Shift+F9 or Mouse5"));
    auto keys=hotkeys("sample","open key");
    assert(keys.n==4 && cfg::Name(keys,true)=="H / Alt+I / Shift+F9 / Mouse5");
    dtm::Input input;
    input.held.insert("H"); input.modifiers=dtm::Input::Shift;
    assert(dtm::pressed(input,keys,true) && !dtm::pressed(input,keys,false));
    input.modifiers=dtm::Input::Command;
    assert(!dtm::pressed(input,keys,true));
    auto text=read(ini);
    assert(text.find("# keep me\r\n")!=text.npos && text.find("# Metres\nheight = 3.5")!=text.npos);
    assert(!set("sample","label","two\nlines") && !set("sample","unknown","no"));
    assert(set("sample","Open Key","none") && !hotkeys("sample","Open Key").n);
    assert(get("sample","height")=="3.5");
    std::ofstream(dir/"next")<<"height = 4.5\n";
    fs::rename(dir/"next",ini);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    assert(get("sample","height")=="4.5" && get("sample","label")=="default");
    fs::create_symlink("sample.ini",dir/"alias.ini");
    assert(!declare("alias",defs) && !set("alias","height","7"));
    assert(read(ini)=="height = 4.5\n");
    fs::remove_all(root);
    puts("PASS: upstream INI cache, typed defaults, invalid key fallback, modifiers, feature flags and atomic Mac saves");
}
