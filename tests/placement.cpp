#include "../src/fyf/placement.hpp"
#ifdef DTM_TEST_PANEL
#include "../src/fyf/placement-menu.hpp"
#include "imgui_internal.h"
#endif
#include <cassert>
#include <cstdio>
namespace {
struct Machine { uintptr_t unused; std::string name; } human{0,"walker"}, vehicle{0,"dozer"};
uintptr_t machines[]={uintptr_t(&human),0,uintptr_t(&vehicle)};
alignas(16) unsigned char storage[0x15263]{};
uintptr_t player=machines[0];
unsigned placements=0;
bool steep=false, blocked=false;
const char* path="build/placement-run.txt";
}
uintptr_t ml_site_now=uintptr_t(storage);
uint32_t ml_game_build(){return 0xCF5E3BC2u;}
void ml_log(const char*,...) {}
uintptr_t ml_controlled(uintptr_t){ return player; }
int ml_is_walker(uintptr_t m){return m==machines[0];}
uintptr_t* ml_machines(uintptr_t,size_t* n){*n=3; return machines;}
void ml_pose(uintptr_t m,double p[3]) {
    p[0]=50;p[1]=0;p[2]=m==machines[0]?50:(blocked?63:85);
}
void ml_forward(uintptr_t,float f[3]) { f[0]=0; f[1]=0; f[2]=1; }
float ml_ground(uintptr_t,float x,float){return steep && x>50 ? 3 : 0;}
int ml_place(uintptr_t site,uintptr_t m,float x,float z,float yaw) {
    assert(site==ml_site_now && m==machines[2] && x==50 && z==62 && yaw==0);
    ++placements; return 0;
}
extern "C" const char* DTMRunLogV1(){return path;}
extern "C" const MLApi* ModLoaderApi(int) {
    static MLApi table{};
    table.Toast=[](const char*){};
    return &table;
}
#ifdef DTM_TEST_PANEL
float ml_disp_h=900;
static int key;
static unsigned freed,submissions;
static uint64_t queued;
void ml_free_mouse() { ++freed; }
extern "C" int DTMMenuInputV1(int) { int value=key; key=0; return value; }
int DTMWorldRequest(int action,uint64_t generation,uint64_t id,const char* name) {
    assert(action==DTM_BRING && generation==placement::current.generation && id==3 && !strcmp(name,"dozer"));
    ++submissions; queued=id; return 1;
}
static void panelTest() {
    using namespace placement;
    auto ctx=ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.DisplaySize={1440,900};
    unsigned char* pixels; int width,height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    ImGuiContextHook hook{}; hook.Type=ImGuiContextHookType_EndFramePre;
    hook.Callback=[](ImGuiContext*,ImGuiContextHook*){ drawPanel(); };
    ImGui::AddContextHook(ctx,&hook);
    auto frame=[](int code){key=code; ImGui::NewFrame(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount;};
    auto step=[] {flush(ml_site_now,[]{menuStep([]{ if (queued) {bring(queued); queued=0;} });});};
    frame(109); step(); assert(frame(0)>0 && panel.rows.size()==1 && panel.open && freed==2);
    panel.rows.push_back({2,"hauler"});
    frame(125); assert(panel.selected==1); frame(126); assert(panel.selected==0);
    steep=true; frame(36); assert(!submissions); step();
    assert(submissions==1 && panel.status.find("steep")!=std::string::npos && placements==1);
    steep=false; frame(36); step(); step();
    assert(placements==2 && submissions==2 && panel.rows.empty());
    frame(53); assert(!panel.open); frame(109); step(); frame(36); panel.clicked-=1; step();
    assert(submissions==2 && panel.status.find("expired")!=std::string::npos);
    frame(109); assert(!panel.open);
    // Click the second row, not the keyboard selection. Exercise ImGui's real
    // mouse press and release handling, not a call to the Enter shortcut.
    frame(109); step();
    panel.rows.insert(panel.rows.begin(),Row{2,"hauler"});
    frame(0); frame(0);
    ImGuiWindow* child=nullptr;
    for (auto window:ctx->Windows) if (window->Active && strstr(window->Name,"##machines")) child=window;
    assert(child);
    auto region=child->InnerRect;
    io.AddMousePosEvent(region.Min.x+region.GetWidth()*.32f,region.Min.y+region.GetHeight()*.75f);
    frame(0); assert(!panel.requested && panel.selected==0);
    io.AddMouseButtonEvent(0,true); frame(0); assert(!panel.requested);
    io.AddMousePosEvent(5,5); frame(0);
    io.AddMouseButtonEvent(0,false); frame(0);
    assert(!panel.requested && panel.selected==0 && submissions==2);
    io.AddMousePosEvent(region.Min.x+region.GetWidth()*.32f,region.Min.y+region.GetHeight()*.75f);
    frame(0); io.AddMouseButtonEvent(0,true); frame(0); assert(!panel.requested);
    io.AddMouseButtonEvent(0,false); frame(0);
    assert(panel.selected==1 && panel.requested && submissions==2);
    step(); step(); assert(submissions==3 && placements==3 && panel.rows.empty());
    frame(53);
    ImGui::DestroyContext(ctx);
    puts("PASS: in-game ImGui draw, single-click placement, Up/Down, Enter, Escape, refusal, retry and stale request rejection");
}
#endif
int main() {
    uint32_t size=512; float cell=.25;
    std::memcpy(storage+0x3708+0x8c,&size,4); std::memcpy(storage+0x3708+0x90,&size,4);
    std::memcpy(storage+0x3708+0x9c,&cell,4);
    auto w=placement::provider();
    assert(!w->generation() && !w->bring(3) && !w->sendBack && !w->deliver && !w->move);
    std::ofstream(path)<<"site 'start' loaded in 1 ms\n";
    placement::flush(ml_site_now,[]{ assert(!placement::provider()->slots()); });
    std::ofstream(path)<<"focus world build begins\nsite 'Flower Hill' loaded in 1 ms\nfocus world build ends\n";
    placement::flush(ml_site_now,[]{
        auto h=placement::provider();
        assert(h->generation() && h->slots()==3 && h->machine(0)==1 && !h->machine(1) && h->machine(2)==3);
        assert(!h->canChange(1) && h->canChange(3) && !h->canChange(4) && !h->bring(3));
        player=machines[2]; assert(!h->canChange(3)); player=machines[0];
        vehicle.name="unverified"; assert(!h->canChange(3)); vehicle.name="dozer";
        placement::Target target{};
        steep=true; assert(!placement::destination(placement::current,3,target));
        assert(strstr(placement::message,"steep")); steep=false;
        blocked=true; assert(!placement::destination(placement::current,3,target));
        assert(strstr(placement::message,"already within 8 m")); blocked=false;
        storage[0x15260]=1; assert(!h->generation() && !h->canChange(3)); storage[0x15260]=0;
        h->menuOpen(1); assert(!h->bring(3)); h->menuOpen(0);
        assert(h->bring(3) && !h->bring(3));
    });
    assert(placements==1 && !w->generation() && !w->bring(3));
    assert(placement::pending.slot==3 && placement::pending.before==23);
    placement::flush(ml_site_now,[]{assert(placement::pending.slot==0);});
    assert(placements==1);
    puts("PASS: opt-in placement scope, site, sparse slots, model, occupancy, slope, authority and one action per menu");
#ifdef DTM_TEST_PANEL
    panelTest();
#endif
}
