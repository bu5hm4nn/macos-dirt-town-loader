#include "modloader.h"
#include <cassert>
static const MLApi* api;
static int phase;
static void tick(uintptr_t v) { assert(v == 42 && ++phase == 1); }
static void frame(uintptr_t v) { assert(v == 42 && ++phase == 2); }
static void draw(uintptr_t v,uint8_t* item) { assert(v == 42 && ++phase == 3); *item |= 1; }
static void trailer(uintptr_t v,uint8_t* item) { assert(v == 43 && ++phase == 4); *item |= 2; }
static uint64_t twice(uintptr_t v,uint32_t b,uint64_t m) { assert(v == 43 && b == 2 && ++phase == 5); return 2*m; }
static uint64_t add(uintptr_t,uint32_t,uint64_t m) { assert(m == 14 && ++phase == 6); return m + 3; }
static void physics(uintptr_t v) { assert(v == 44 && ++phase == 7); }
static void panel(uintptr_t v) { assert(v == 45 && ++phase == 8); }
static void cab(uint8_t* item,void*,void*,int after) { assert(*item == 3 && ++phase == 9+after); }
static void camera(uintptr_t v) { assert(v == 46 && ++phase == 11); api->Log("hello", "nine event types delivered"); }
ML_MAC_INIT {
    api = MLBind();
    if (!api) return 0;
    auto on = [](int ev, auto fn) { return api->Subscribe("hello",ev,(void*)fn); };
    return on(ML_TICK,tick) && on(ML_FRAME,frame) && on(ML_DRAW_ITEM,draw) &&
           on(ML_TRAILER_ITEM,trailer) && on(ML_TRAILER_MASK,twice) && on(ML_TRAILER_MASK,add) &&
           on(ML_PHYSICS_STEP,physics) && on(ML_MACHINE_PANEL,panel) && on(ML_CAB_SCREEN,cab) && on(ML_CAMERA,camera);
}
