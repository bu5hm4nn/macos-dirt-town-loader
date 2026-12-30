// ABI boundary only. The original kit_light.cpp owns event ordering and
// dispatch. Its seven integer arguments are NOT the native camera signature.
#include "adapter.h"
#include "../../src/fyf/services.hpp"
#include <cstring>
#include <string>
#include "../../bindings/macos/render.hpp"

namespace ml {
void DrawItem(std::uintptr_t obj,std::uint8_t* item) { render::events->drawItem(obj,item); }
void Camera(std::uintptr_t camera) { render::events->camera(camera); }
void CabScreen(std::uint8_t* obj,void* a,void* b,int after) { render::events->cabScreen(obj,a,b,after); }
}

namespace render {
namespace {
using Word=std::uint64_t;
Word nativeCamera(Word site,Word input,Word view,Word camera,Word mode,Word flags,Word deltaBits) {
    uint32_t bits=uint32_t(deltaBits);
    float dt;
    static_assert(sizeof bits==sizeof dt);
    std::memcpy(&dt,&bits,sizeof dt);
    return reinterpret_cast<DTMCameraUpdate>(cameraOriginal)(site,input,view,camera,mode,uint32_t(flags),dt);
}
Word nativeCab(uint8_t* screen,void* renderer,void* site) {
    reinterpret_cast<DTMCabDraw>(cabOriginal)(screen,renderer,site);
    return 0; // the native game call returns void
}
}
void attach(const DTMEngineSink* sink) {
    events=sink;
    kit::light::SetCab((void*)nativeCab,(void*)nativeCamera);
}
uintptr_t update(uintptr_t site,uintptr_t input,uintptr_t view,uintptr_t camera,uintptr_t mode,uint32_t flags,float dt) {
    uint32_t bits;
    std::memcpy(&bits,&dt,sizeof bits);
    return KitCabCamCall(site,input,view,camera,mode,flags,bits);
}
void draw(uint8_t* screen,void* renderer,void* site) {
    (void)KitCabScreenCall(screen,renderer,site);
}
}
