#include "adapter.h"
#include "../src/fyf/services.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include "../bindings/macos/render.hpp"

namespace {
unsigned phase;
unsigned calls,draws,bindings;
int failAt=-1;
render::items::Leaf paths[3];
void finish(uintptr_t object,uint8_t* item) {
    assert(object==42 && item[0]==draws);
    ++calls;
}
int bindLeaf(uintptr_t address,const uint8_t* bytes,void* fn,void** orig) {
    assert(address==100+16+bindings*20 && *bytes==address-100);
    if (int(bindings)==failAt) return -1;
    paths[bindings++]=reinterpret_cast<render::items::Leaf>(fn);
    *orig=(void*)finish;
    return 0;
}
uintptr_t camera(uintptr_t a,uintptr_t b,uintptr_t c,uintptr_t d,uintptr_t e,uint32_t f,float dt) {
    assert(++phase==2 && a==1 && b==2 && c==3 && d==4 && e==0x100000005ull && f==0x80000006u && dt==0.016667f);
    return 0x200000011ull;
}
void cab(uint8_t* screen,void* renderer,void* site) {
    assert(++phase==4 && *screen==7 && renderer==site);
}
}
int main() {
    DTMEngineSink events{};
    events.camera=[](uintptr_t cam){assert(++phase==1 && cam==4);};
    events.cabScreen=[](uint8_t* item,void* a,void* b,int after){assert(++phase==unsigned(3+after*2) && *item==7 && a==b);};
    render::attach(&events);
    render::cameraOriginal=(void*)camera;
    render::cabOriginal=(void*)cab;
    assert(render::update(1,2,3,4,0x100000005ull,0x80000006u,0.016667f)==0x200000011ull);
    uint8_t screen=7;
    render::draw(&screen,&screen,&screen);
    assert(phase==5);
    puts("PASS: upstream kit_light.cpp preserves Mac camera parameters, return and paired cab events");
    events.drawItem=[](uintptr_t object,uint8_t* item) { assert(object==42); item[0]=++draws; };
    uint8_t code[72]{},item[136]{};
    KitItemSpy(0,item); KitItemSpy(42,nullptr); assert(!draws);
    for (unsigned i=0;i<sizeof code;++i) code[i]=i;
    assert(!render::items::matches(code,71) && !render::items::matches(code,sizeof code));
    render::active=true;
    failAt=2;
    assert(!render::items::install(100,code,bindLeaf));
    paths[0](42,item); paths[1](42,item);
    assert(calls==2 && !draws);
    bindings=0; failAt=-1;
    assert(render::items::install(100,code,bindLeaf));
    for (auto path:paths) path(42,item);
    assert(calls==5 && draws==3);
    render::active=false;
    for (auto path:paths) path(42,item);
    assert(calls==8 && draws==3);
    puts("PASS: draw_item before original on three paths, signature refusal and inactive/partial forwarding");
}
