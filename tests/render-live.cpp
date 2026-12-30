// Diagnostic only. Forward all arguments, do not inspect or edit game objects.
#include "modloader.h"
#include "dtm_render.h"
#include "dtm_stats.h"
#include <atomic>
#include <cstring>
namespace {
constexpr char id[] = "render_check";
const MLApi* api;
DTMReadStatsFn stats;
void *cameraOriginal, *cabOriginal;
std::atomic<unsigned> cameras{}, cabs{}, failures{};
thread_local uintptr_t expectedCamera;
thread_local uint8_t* expectedScreen;
thread_local int cameraStage, cabStage;
void cameraEvent(uintptr_t camera) {
    if (!camera || camera != expectedCamera || cameraStage != 1) ++failures;
    cameraStage = 2;
}
void cabEvent(uint8_t* screen,void*,void*,int after) {
    if (!screen || screen != expectedScreen || cabStage != 1+after) ++failures;
    ++cabStage;
}
uintptr_t camera(uintptr_t site,uintptr_t input,uintptr_t view,uintptr_t cam,uintptr_t mode,uint32_t flags,float dt) {
    expectedCamera = cam; cameraStage = 1;
    auto result = reinterpret_cast<DTMCameraUpdate>(cameraOriginal)(site,input,view,cam,mode,flags,dt);
    if (cameraStage != 2) ++failures;
    else ++cameras;
    cameraStage = 0; expectedCamera = 0;
    return result;
}
void cab(uint8_t* screen,void* renderer,void* site) {
    expectedScreen = screen; cabStage = 1;
    reinterpret_cast<DTMCabDraw>(cabOriginal)(screen,renderer,site);
    if (cabStage != 3) ++failures;
    else ++cabs;
    cabStage = 0; expectedScreen = nullptr;
}
void frame(uintptr_t) {
    static unsigned frames;
    if (++frames != 60 && frames%300 != 0) return;
    DTMStatsV1 s{};
    if (stats) stats(&s);
    api->Log(id,"frames=%u camera=%u cab_pairs=%u mismatches=%u fps=%.1f tick_rate=%.1f",frames,
             cameras.load(),cabs.load(),failures.load(),s.fps,s.tick_rate);
}
}
ML_MAC_INIT {
    api = MLBind();
    if (!api || api->version != 5 || std::strcmp(api->game_id,"8bc760ee0dcf")) return 0;
    stats = DTMBindStatsV1();
    if (!api->Subscribe(id,ML_FRAME,(void*)frame) || !api->Subscribe(id,ML_CAMERA,(void*)cameraEvent) ||
        !api->Subscribe(id,ML_CAB_SCREEN,(void*)cabEvent)) return 0;
    return api->HookCall(id,DTM_MAC_CAMERA_SITE,DTM_MAC_CAMERA_TARGET,(void*)camera,&cameraOriginal) &&
           api->HookCall(id,DTM_MAC_CAB_SITE,DTM_MAC_CAB_TARGET,(void*)cab,&cabOriginal);
}
