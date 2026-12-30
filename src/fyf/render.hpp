#pragma once
#include "dtm_render.h"
#include <atomic>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>

// Only requested for declared CF5E3BC2 render events. Use the existing host
// service, never install a second interception for a plugin's shared call.
extern "C" int ml_hook(uintptr_t, const uint8_t[16], void*, void**);
namespace render {
inline void* cameraOriginal;
inline void* cabOriginal;
inline uintptr_t image;
inline std::atomic<bool> active{false};
inline const DTMEngineSink* events;
inline uintptr_t update(uintptr_t site,uintptr_t input,uintptr_t view,uintptr_t camera,uintptr_t mode,uint32_t flags,float dt) {
    events->camera(camera);
    return reinterpret_cast<DTMCameraUpdate>(cameraOriginal)(site,input,view,camera,mode,flags,dt);
}
inline void draw(uint8_t* screen,void* renderer,void* site) {
    events->cabScreen(screen,renderer,site,0);
    reinterpret_cast<DTMCabDraw>(cabOriginal)(screen,renderer,site);
    events->cabScreen(screen,renderer,site,1);
}
__attribute__((noinline)) inline uintptr_t gameCamera(uintptr_t site,uintptr_t input,uintptr_t view,uintptr_t camera,uintptr_t mode,uint32_t flags,float dt) {
    auto fn = reinterpret_cast<DTMCameraUpdate>(cameraOriginal);
    if (active.load() && uintptr_t(__builtin_return_address(0)) == image+DTM_MAC_CAMERA_SITE+4)
        fn = reinterpret_cast<DTMCameraUpdate>(events->sharedHead(ML_CAMERA));
    return fn(site,input,view,camera,mode,flags,dt);
}
__attribute__((noinline)) inline void gameCab(uint8_t* screen,void* renderer,void* site) {
    auto fn = reinterpret_cast<DTMCabDraw>(cabOriginal);
    if (active.load() && uintptr_t(__builtin_return_address(0)) == image+DTM_MAC_CAB_SITE+4)
        fn = reinterpret_cast<DTMCabDraw>(events->sharedHead(ML_CAB_SCREEN));
    fn(screen,renderer,site);
}
}
#include "draw.hpp"
namespace render {
inline void configure(DTMEngineAdapter& a,bool wantCamera,bool wantCab,bool wantItem) {
    if (ml_game_build() != 0xCF5E3BC2u || a.executableUUID != std::string("CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB")) return;
    for (uint32_t i=0; i<_dyld_image_count(); ++i) {
        auto h = _dyld_get_image_header(i);
        if (h && h->filetype == MH_EXECUTE && h->magic == MH_MAGIC_64 && h->cputype == CPU_TYPE_ARM64) {
            image = uintptr_t(h); break;
        }
    }
    if (!image) return;
    unsigned long size = 0;
    auto text = getsectiondata(reinterpret_cast<const mach_header_64*>(image),"__TEXT","__text",&size);
    if (!text) return;
    if (wantItem) items::configure(a,image,uintptr_t(text),uintptr_t(text)+size);
    if ((!wantCamera && !wantCab) || uintptr_t(text) > image+DTM_MAC_CAMERA_TARGET || uintptr_t(text)+size < image+DTM_MAC_CAB_TARGET+16) return;
    // The pinned drawing routines use the same four non-PC-relative register saves.
    constexpr uint32_t entry[] = {0x6db63bef,0x6d0133ed,0x6d022beb,0x6d0323e9};
    auto match = [&](uint32_t at, uint32_t target) {
        uint32_t instruction;
        std::memcpy(&instruction,reinterpret_cast<void*>(image+at),4);
        return instruction == (0x94000000u | (((target-at)>>2)&0x03ffffffu)) &&
               !std::memcmp(reinterpret_cast<void*>(image+target),entry,sizeof entry);
    };
    if (!match(DTM_MAC_CAMERA_SITE,DTM_MAC_CAMERA_TARGET) || !match(DTM_MAC_CAB_SITE,DTM_MAC_CAB_TARGET)) {
        ml_log("DTM: render binding signature mismatch; leaving both off"); return;
    }
    const auto* expected = reinterpret_cast<const uint8_t*>(entry);
    if (wantCamera && ml_hook(image+DTM_MAC_CAMERA_TARGET,expected,(void*)gameCamera,&cameraOriginal) == 0) {
        a.cameraCall = {DTM_MAC_CAMERA_SITE,DTM_MAC_CAMERA_TARGET,(void*)update};
        a.extraEvents |= 1u << ML_CAMERA;
    }
    if (wantCab && ml_hook(image+DTM_MAC_CAB_TARGET,expected,(void*)gameCab,&cabOriginal) == 0) {
        a.cabCall = {DTM_MAC_CAB_SITE,DTM_MAC_CAB_TARGET,(void*)draw};
        a.extraEvents |= 1u << ML_CAB_SCREEN;
    }
    ml_log("DTM: render service registration camera=%d cab=%d",int(a.cameraCall.site!=0),int(a.cabCall.site!=0));
}
}
