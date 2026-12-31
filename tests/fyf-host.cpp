// ABI fixture: reproduces public v0.13.0 registration order and RTLD_LOCAL
// visibility. No gameplay, private game symbols or third-party binary required.
#include "../src/fyf/services.hpp"
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <filesystem>
#include <fstream>

namespace {
void (*stepFn)(uintptr_t);
void (*frameFn)();
void (*toggle)(int);
int mouseCount;
uintptr_t local;
uintptr_t list[3];
bool gui;
alignas(16) unsigned char storage[0x15263]{};
const uintptr_t site = reinterpret_cast<uintptr_t>(storage);
struct Machine { uintptr_t unused; std::string name; };
}
int ml_site_age;
uintptr_t ml_site_now;
float ml_disp_h = 1080;
uint32_t ml_game_build() { return 0xCF5E3BC2u; }
void ml_log(const char* fmt, ...) {
    va_list ap; va_start(ap,fmt); vfprintf(stderr,fmt,ap); va_end(ap); fputc('\n',stderr);
}
void ml_on_site_step(void (*fn)(uintptr_t)) { assert(!stepFn); stepFn = fn; }
void ml_on_frame(void (*fn)()) { assert(!frameFn); frameFn = fn; }
void ml_free_mouse() { assert(gui); ++mouseCount; }
uintptr_t ml_controlled(uintptr_t s) { assert(s == site); return local; }
uintptr_t* ml_machines(uintptr_t s, size_t* n) { assert(s == site); *n = 3; return list; }
void ml_pose(uintptr_t m, double* out) {
    assert(m && (m == list[0] || m == list[2]));
    out[0] = m == list[0] ? 1 : 2; out[1] = 3; out[2] = 4;
}
void ml_forward(uintptr_t, float* out) { out[0] = out[1] = 0; out[2] = 1; }
int ml_is_walker(uintptr_t m) { return m == list[0]; }
float ml_ground(uintptr_t s, float x, float z) { assert(s == site); return x+z; }
int ml_to_screen(const double* p, float* xy) { assert(gui); xy[0] = p[0]; xy[1] = p[2]; return 1; }
const char* ImGui::GetVersion() { return "1.92.9"; }
ImFont* ImGui::GetFont() { assert(gui); return reinterpret_cast<ImFont*>(&gui); }
ImGuiContext* ImGui::GetCurrentContext() { return gui ? reinterpret_cast<ImGuiContext*>(&gui) : nullptr; }
void ImGui::GetAllocatorFunctions(void* (**alloc)(size_t,void*),void (**release)(void*,void*),void** user) {
    *alloc = [](size_t n,void*) { return malloc(n); };
    *release = [](void* p,void*) { free(p); };
    *user = nullptr;
}
// Exercise the real staging boundary, substituting only the pack builder.
extern "C" int dtm_build_pack(const char*,const char*,const char*,char*,size_t);
extern "C" void* ml_pack_read(const char* rel,size_t* n) {
    if (strcmp(rel,"machines/demo.toml")) return nullptr;
    auto* data=strdup("mass=42\nold\nrepeat repeat\n");
    *n=strlen(data);
    return data;
}
extern "C" int ml_build_pack(const char*,const char* mods,const char* cache,char* out,size_t size) {
    namespace fs=std::filesystem;
    if (fs::path(mods).filename()=="mods" || fs::path(mods).filename()=="empty") return 0;
    const auto data=fs::path(mods)/"selected/override";
    unsigned count=0;
    for (const auto& file:fs::recursive_directory_iterator(mods)) if (file.is_regular_file()) ++count;
    bool editing=getenv("DTM_EDIT_LABELS")!=nullptr;
    assert(count==(editing?3u:2u));
    std::string first,second;
    std::ifstream(data/"lang/sample.toml")>>first;
    std::ifstream(data/"props.toml")>>second;
    assert(first==(editing?"edited":"winner") && second=="base");
    if (editing) {
        std::ifstream f(data/"machines/demo.toml");
        std::string text((std::istreambuf_iterator<char>(f)),{});
        assert(text=="mass=44\nrepeat repeat\n\nextra\n");
        assert(!strcmp(getenv("DTM_EDIT_LABELS"),"demo\teditor\tDemo 44\n"));
    }
    fs::create_directory(cache);
    snprintf(out,size,"%s/data.pack",cache);
    std::ofstream(out)<<"fixture";
    return int(count);
}
__attribute__((constructor)) static void launch() {
    assert(getenv("ML_ROOT"));
    std::string root=getenv("ML_ROOT");
    char copy[1024]{};
    dtm_build_pack("fixture",(root+"/mods").c_str(),(root+"/cache").c_str(),copy,sizeof copy);
    auto dir = std::string(getenv("ML_ROOT"))+"/mods/dtm_bridge";
    auto handle = dlopen((dir+"/dtm_bridge.dylib").c_str(),RTLD_LOCAL | RTLD_NOW);
    if (!handle) { fprintf(stderr,"%s\n",dlerror()); abort(); }
    auto init = reinterpret_cast<void(*)(const char*)>(dlsym(handle,"ml_mod_start"));
    toggle = reinterpret_cast<void(*)(int)>(dlsym(handle,"ml_mod_switched"));
    assert(init && toggle);
    init(dir.c_str());
}
extern "C" void fixtureRun() {
    assert(stepFn && frameFn);
    Machine human{0,"walker"}, vehicle{0,"delivered_long_machine_name"};
    list[0] = (uintptr_t)&human; list[2] = (uintptr_t)&vehicle;
    auto step = [](uintptr_t m) { local = m; ml_site_now = site; ml_site_age = 0; stepFn(site); };
    auto frame = [] { gui = true; ++ml_site_age; frameFn(); gui = false; };
    step(list[0]); frame(); frame(); // paused, no stale site
    step(list[2]); frame();
    step(99); frame(); // bogus controlled handle
    step(list[2]); toggle(0); step(list[2]); frame(); toggle(1); frame();
    step(list[2]); ++ml_site_now; frame(); // site changed between phases
    // Keep a valid machine even during each independent authority rejection.
    for (auto offset : {0x15260,0x14b00,0x15262,0x14bd4}) {
        storage[offset]=1; step(list[2]); storage[offset]=0;
    }
    step(list[0]); // local again, with no sticky stale decision
}
extern "C" int fixtureMouseCount() { return mouseCount; }
