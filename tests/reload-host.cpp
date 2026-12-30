#include "bridge.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
namespace fs=std::filesystem;
const DTMBridge* DTMHostV1() {
    static const DTMBridge bridge{1,1,[](MLImGui*){return 1;}};
    return &bridge;
}
int main() {
    using namespace std::chrono_literals;
    auto tick=(DTMSiteCallback)dlsym(RTLD_DEFAULT,"DTMTick");
    auto frame=(DTMSiteCallback)dlsym(RTLD_DEFAULT,"DTMFrame");
    assert(tick && frame);
    fs::path root=getenv("RELOAD_ROOT"), binary=root/"mods/hello/hello.dylib";
    auto replace=[&](const char* name) {
        auto tmp=root/"next.dylib";
        fs::copy_file(fs::path(getenv("RELOAD_IMAGES"))/name,tmp);
        fs::rename(tmp,binary);
    };
    auto step=[&]{ std::this_thread::sleep_for(530ms); frame(42); tick(42); };
    tick(42); frame(42);
    replace("two.dylib");
    step(); // first observation must not swap
    step();
    if (auto path=getenv("RELOAD_ADAPTER")) {
        void* handle=dlopen(path,RTLD_NOLOAD|RTLD_NOW);
        assert(handle);
        auto version=(int(*)(int))dlsym(handle,"registrationVersion");
        assert(version);
        if (getenv("PIN_HOOK")) assert(version(0)==-1);
        else {
            assert(version(1)==1); // an existing script still owns its old closure
            assert(version(0)==(getenv("PIN_LUA") ? 1 : 2));
        }
        return 0;
    }
    if (!getenv("RELOAD_ENABLED")) return 0;
    // A symlink and a dylib with no initialization export cannot replace v2.
    fs::create_symlink(fs::path(getenv("RELOAD_IMAGES"))/"one.dylib",root/"link");
    fs::rename(root/"link",binary);
    step(); step();
    replace("missing.dylib"); step(); step();
    replace("three.dylib"); step(); step();
    replace("reject.dylib"); step(); step();
    frame(42); tick(42);
}
