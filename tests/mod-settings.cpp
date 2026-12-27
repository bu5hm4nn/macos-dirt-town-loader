// Load the actual third-party dylib, not a local reimplementation of the UI.
#include "modloader.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace {
MLApi api{};
void (*tick)(uintptr_t), (*frame)(uintptr_t);
std::string logPath, root;
bool pressed, mouse, ready, readSetting, guiAvailable = true;
uintptr_t frameSite = 42;
void logMod(const char* id,const char* text,...) {
    assert(!strcmp(id,"rak_modsettings"));
    ready = strstr(text,"Ready.") != nullptr;
}
}
extern "C" const MLApi* ModLoaderApi(int version) { return version == 5 ? &api : nullptr; }
extern "C" const char* DTMPluginRootV1() { return root.c_str(); }
extern "C" const char* DTMRunLogV1() { return logPath.c_str(); }
int main(int argc, char** argv) {
    assert(argc == 3);
    root = argv[2];
    logPath = root+"/scene.log";
    api.version = 5; api.game_id = "8bc760ee0dcf";
    api.Log = logMod;
    api.Subscribe = [](const char*,int event,void* fn) {
        assert(event == ML_FRAME || event == ML_TICK);
        (event == ML_FRAME ? frame : tick) = reinterpret_cast<void(*)(uintptr_t)>(fn);
        return 1;
    };
    api.KeyPressed = [](const char*,const char* key) { assert(!strcmp(key,"open settings")); return int(pressed); };
    api.FreeMouse = [](const char*,int on) { mouse = on; };
    api.Setting = [](const char* id,const char* name,char* out,int n) {
        if (strcmp(id,"rak_modsettings") || strcmp(name,"open settings")) return 0;
        readSetting = true;
        return snprintf(out,n,"Ctrl+Insert");
    };
    api.Toast = [](const char* text) { fprintf(stderr,"Unexpected toast: %s\n",text); abort(); };
    api.ImGui = [](MLImGui* g) {
        if (!guiAvailable) return 0;
        g->context = ImGui::GetCurrentContext();
        ImGui::GetAllocatorFunctions(&g->alloc,&g->free,&g->user);
        g->font_regular = g->font_black = g->font_bold = g->font_mono = g->font_mono_bold = ImGui::GetFont();
        g->scale = 1; return 1;
    };
    auto module = dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if (!module) { fprintf(stderr,"%s\n",dlerror()); return 1; }
    auto init = reinterpret_cast<int(*)()>(dlsym(module,"MLModInit"));
    assert(init && init() && ready && tick && frame);
    auto* ctx = ImGui::CreateContext();
    auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.DisplaySize = {1440,900};
    unsigned char* pixels; int width,height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    ImGuiContextHook hook{};
    hook.Type = ImGuiContextHookType_EndFramePre;
    hook.Callback = [](ImGuiContext*,ImGuiContextHook*) { frame(frameSite); };
    ImGui::AddContextHook(ctx,&hook);
    auto render = [](bool key, uintptr_t site = 42) {
        frameSite = site;
        pressed = key;
        if (site) tick(site);
        ImGui::NewFrame(); ImGui::Render();
        return ImGui::GetDrawData()->TotalVtxCount;
    };
    std::ofstream(logPath) << "site 'start' loaded in 1 ms\n";
    assert(!render(true) && !mouse && !readSetting);
    std::ofstream(logPath,std::ios::app) << "site 'Test' loaded in 1 ms\n" << std::string(66000,'x');
    render(true);
    assert(mouse && readSetting && render(false)>0);
    assert(ImGui::FindWindowByName("##rak_modsettings"));
    // The host passes zero on a render frame that has no fresh simulation step.
    int gap = render(false,0);
    if (!mouse || !gap) { fprintf(stderr,"FAIL: settings closed on the first frame without a tick\n"); return 1; }
    for (int i=0;i<60;++i) assert(render(false,i%3 ? 0 : 42)>0 && mouse);
    assert(!render(true,0) && !mouse); // a real second press closes, even between ticks
    render(false);
    render(true,0); // first press between ticks also opens
    assert(mouse && render(false)>0);
    assert(!render(false,43) && !mouse); // genuine site change
    render(true,43);
    assert(mouse);
    guiAvailable = false;
    assert(!render(false,43) && !mouse);
    guiAvailable = true;
    render(true,43);
    assert(mouse);
    usleep(550000);
    assert(!render(false,0) && !mouse); // no steps for longer than the grace period
    ImGui::DestroyContext(ctx);
    puts("PASS: Mod Settings v1.3.1 unchanged source: continuous render across tick gaps, toggle, site change, timeout and context loss");
}
