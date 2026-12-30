#include "adapter.h"
#include "../src/fyf/services.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/fyf/render.hpp"

namespace {
unsigned phase;
uintptr_t camera(uintptr_t a,uintptr_t b,uintptr_t c,uintptr_t d,uintptr_t e,uint32_t f,float dt) {
    assert(++phase==2 && a==1 && b==2 && c==3 && d==4 && e==5 && f==6 && dt==0.125f);
    return 17;
}
void cab(uint8_t* screen,void* renderer,void* site) {
    assert(++phase==4 && *screen==7 && renderer==site);
}
}
int main() {
    DTMEngineSink events{};
    events.camera=[](uintptr_t cam){assert(++phase==1 && cam==4);};
    events.cabScreen=[](uint8_t* item,void* a,void* b,int after){assert(++phase==unsigned(3+after*2) && *item==7 && a==b);};
    render::events=&events;
    render::cameraOriginal=(void*)camera;
    render::cabOriginal=(void*)cab;
    assert(render::update(1,2,3,4,5,6,0.125f)==17);
    uint8_t screen=7;
    render::draw(&screen,&screen,&screen);
    assert(phase==5);
    puts("PASS: native render wrappers preserve camera parameters and bracket cab drawing");
}
