// Real ImGui context, synthetic positions, no game or display required.
#include "imgui.h"
#include "imgui_internal.h"
#include "dtm_fleet.h"
#include "dtm_stats.h"
#include "../examples/telemetry/motion.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <initializer_list>

extern "C" unsigned DTMResolveFontsV1(MLImGui*);
static MLApi api{};
static DTMFleetV1 fleet{};
static void (*tick)(uintptr_t), (*frame)(uintptr_t);
static int projections;
static bool toggle, haveStats;
extern "C" int DTMReadStatsV1(DTMStatsV1* out) {
    *out = haveStats ? DTMStatsV1{75,13.33,15,60,16.67,18} : DTMStatsV1{};
    return 1;
}
static double positionX = 12;
extern "C" const MLApi* ModLoaderApi(int version) { return version == 5 ? &api : nullptr; }
extern "C" const DTMFleetV1* DTMGetFleetApi(uint32_t version) { return version == 1 ? &fleet : nullptr; }

int main(int argc, char** argv) {
    assert(argc == 2);
    telemetry::Motion motion;
    motion.sample(1,100,0,0);
    assert(!motion.known);
    motion.sample(1,300,0,2);
    assert(motion.known && motion.speed == 10);
    motion.sample(1,500,0,2);
    assert(motion.known && motion.speed == 0);
    motion.sample(1,510,0,200);
    assert(!motion.known);
    motion.sample(1,900,0,201);
    assert(!motion.known);
    motion.sample(2,1100,0,202);
    assert(!motion.known);
    assert(telemetry::heading(1,0) == 90 && telemetry::heading(-1,0) == 270);
    auto* context = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.DisplaySize = {1440,900};
    for (auto file : {"Roboto-Regular.ttf","Roboto-Bold.ttf","Roboto-Black.ttf","CourierPrime-Regular.ttf","CourierPrime-Bold.ttf"}) {
        ImFontConfig cfg;
        snprintf(cfg.Name,sizeof cfg.Name,"%s",file);
        io.Fonts->AddFontDefault(&cfg);
    }
    unsigned char* pixels; int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    api.version = 5;
    api.Subscribe = [](const char*,int event,void* fn) {
        assert(event == ML_FRAME || event == ML_TICK);
        (event == ML_FRAME ? frame : tick) = reinterpret_cast<void(*)(uintptr_t)>(fn);
        return 1;
    };
    api.ImGui = [](MLImGui* g) {
        g->context = ImGui::GetCurrentContext();
        ImGui::GetAllocatorFunctions(&g->alloc,&g->free,&g->user);
        g->scale = 1;
        assert(DTMResolveFontsV1(g) == 31 && g->font_regular != g->font_bold);
        return 1;
    };
    api.Controlled = [](uintptr_t) { return uintptr_t(7); };
    api.KeyPressed = [](const char*,const char*) { return int(toggle); };
    api.MachineName = [](uintptr_t,char* buf,int n) { return snprintf(buf,n,"loader"); };
    api.PlayerPos = [](uintptr_t,double* xyz) { xyz[0] = positionX; xyz[1] = 4; xyz[2] = 56; return 1; };
    fleet.version = 1; fleet.size = sizeof fleet;
    fleet.Controlled = [](uintptr_t,DTMVehicle* v) { *v = 1; return 1; };
    fleet.Read = [](uintptr_t,DTMVehicle,DTMVehicleState* s) { s->valid = DTM_POSE; s->forward.x = 1; return 1; };
    fleet.Surface = [](uintptr_t,double x,double z,DTMSurface* s) {
        assert(x == positionX && z == 56); *s = {DTM_HEIGHT,3.8,0}; return 1;
    };
    fleet.Project = [](uintptr_t,const DTMPoint* p,double* xy) {
        assert(p->x == positionX && p->y == 4 && p->z == 56);
        ++projections; xy[0] = 300; xy[1] = 200; return 1;
    };
    auto handle = dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if (!handle) { fprintf(stderr,"%s\n",dlerror()); return 1; }
    auto init = reinterpret_cast<int(*)()>(dlsym(handle,"MLModInit"));
    assert(init && init() && tick && frame);
    // Match the native host: dispatch from EndFramePre, not a stand-in timer.
    static uintptr_t currentSite;
    ImGuiContextHook hook{};
    hook.Type = ImGuiContextHookType_EndFramePre;
    hook.Callback = [](ImGuiContext* ctx, ImGuiContextHook*) {
        assert(ctx->WithinFrameScope);
        frame(currentSite);
    };
    ImGui::AddContextHook(context,&hook);
    auto render = [](uintptr_t site) {
        currentSite = site;
        tick(site); ImGui::NewFrame(); ImGui::Render();
        return ImGui::GetDrawData()->TotalVtxCount;
    };
    render(1);
    int withMarker = render(1);
    assert(projections == 2 && withMarker > 0);
    fleet.Project = nullptr;
    int panel = render(1);
    assert(panel > 0 && panel < withMarker && projections == 2);
    haveStats = true;
    render(1);
    assert(render(1) > panel);
    assert(render(0) == 0);
    fleet.Controlled = nullptr; fleet.Surface = nullptr;
    render(1);
    assert(render(1) > 0);
    toggle = true;
    assert(render(1) == 0);
    ImGui::DestroyContext(context);
    puts("PASS: native telemetry plugin, five font roles, ImGui draw data, projection, motion and toggle");
}
