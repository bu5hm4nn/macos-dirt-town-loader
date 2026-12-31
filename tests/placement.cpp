#include "../src/fyf/placement.hpp"
#ifdef DTM_TEST_PANEL
#include "../src/fyf/placement-menu.hpp"
#include "imgui_internal.h"
#include "../src/fyf/inspector.hpp"
#endif
#include <cassert>
#include <cstdio>
namespace {
struct Machine { uintptr_t unused; std::string name; } human{0,"walker"}, vehicle{0,"dozer"}, obstacle{0,"hauler"};
uintptr_t machines[]={uintptr_t(&human),0,uintptr_t(&vehicle)};
alignas(16) unsigned char storage[0x15263]{};
uintptr_t player=machines[0];
unsigned placements=0, nearbyMoves=0, returns=0;
bool owner=true,clear=true;
Machine newMachine{0,"delivered_demo"};
static std::string ownedName="dozer";
bool steep=false;
const char* path="build/placement-run.txt";
}
uintptr_t ml_site_now=uintptr_t(storage);
uint32_t ml_game_build(){return 0xCF5E3BC2u;}
void ml_log(const char*,...) {}
uintptr_t ml_controlled(uintptr_t){ return player; }
int ml_is_walker(uintptr_t m){return m==machines[0];}
uintptr_t* ml_machines(uintptr_t,size_t* n){*n=3; return machines;}
void ml_pose(uintptr_t m,double p[3]) {
    p[0]=50;p[1]=0;p[2]=m==machines[0]?50:(m==uintptr_t(&newMachine)?95:(m==machines[1]?55:85));
}
void ml_forward(uintptr_t,float f[3]) { f[0]=0; f[1]=0; f[2]=1; }
float ml_ground(uintptr_t,float,float z){return steep && z>=55.5f ? 3 : 0;}
int ml_place(uintptr_t site,uintptr_t m,float x,float z,float yaw) {
    if (m==uintptr_t(&newMachine)) { assert(x==55 && z==51 && yaw==1); ++nearbyMoves; return 0; }
    assert(site==ml_site_now && m==machines[2] && x==50 && z==54 && yaw==0);
    ++placements; return 0;
}
extern "C" const char* DTMRunLogV1(){return path;}
extern "C" const MLApi* ModLoaderApi(int) {
    static MLApi table{};
    table.Toast=[](const char*){};
    table.MachineName=[](uintptr_t m,char* out,int n){return snprintf(out,n,"%s",reinterpret_cast<Machine*>(m)->name.c_str());};
    return &table;
}
static station::Source stationFixture();
static unsigned orders=0;
#ifdef DTM_TEST_PANEL
float ml_disp_h=900;
static int key;
static unsigned freed,submissions;
static uint64_t queued;
static bool queuedOrder;
static uint64_t queuedReturn=0;
static int expectedSlot=2;
void ml_free_mouse() { ++freed; }
extern "C" int DTMMenuInputV1(int) { int value=key; key=0; return value; }
int DTMWorldRequest(int action,uint64_t generation,uint64_t id,const char* name) {
    if (action==DTM_SEND_BACK) {
        assert(id==uint64_t(expectedSlot)+1 && !strcmp(name,"dozer") && placement::provider()->canChange(id));
        queuedReturn=id; return 1;
    }
    if (action==DTM_DELIVER) {
        assert(!id && generation==placement::current.generation && !strcmp(name,"dozer"));
        assert(placement::provider()->canChange(0)); queuedOrder=true; return 1;
    }
    assert(action==DTM_BRING && generation==placement::current.generation && id==3 && !strcmp(name,"dozer"));
    ++submissions; queued=id; return 1;
}
static void panelTest() {
    using namespace placement;
    auto ctx=ImGui::CreateContext();
    auto& io=ImGui::GetIO(); io.IniFilename=nullptr; io.DisplaySize={1440,900};
    unsigned char* pixels; int width,height;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    dtm::inspector::View inspector;
    inspector.open=true; inspector.capture(ml_site_now,MLBind(),1);
    assert(inspector.rows.size()==2 && inspector.rows[0].controlled && inspector.rows[1].slot==2);
    assert(inspector.rows[1].name=="dozer" && inspector.rows[1].distance==35);
    inspector.selected=2;
    ImGui::NewFrame(); inspector.draw(1.1); ImGui::Render();
    assert(freed==1 && ImGui::FindWindowByName("Machine inspector###dtminspector"));
    inspector.draw(1.6); assert(!inspector.open && inspector.rows.empty()); freed=0;
    puts("PASS: read-only developer inspector, sparse slots, distances and stale frame closure");
    ImGuiContextHook hook{}; hook.Type=ImGuiContextHookType_EndFramePre;
    hook.Callback=[](ImGuiContext*,ImGuiContextHook*){ drawPanel(); };
    ImGui::AddContextHook(ctx,&hook);
    auto frame=[](int code){key=code; ImGui::NewFrame(); ImGui::Render(); return ImGui::GetDrawData()->TotalVtxCount;};
    auto step=[] {flush(ml_site_now,[]{menuStep([]{
        if (queued) {bring(queued); queued=0;}
        if (queuedOrder) {queuedOrder=false; assert(provider()->deliver("dozer"));}
        if (queuedReturn) {auto id=queuedReturn; queuedReturn=0; assert(provider()->sendBack(id));}
    });});};
    auto checkSheet=[] {
        auto* sheet=ImGui::FindWindowByName("##dtspawner");
        assert(sheet && sheet->Active && sheet->Pos.x==900 && sheet->Pos.y==70);
        assert(sheet->Size.x==500 && sheet->Size.y==640);
        assert(!ImGui::FindWindowByName("##dtm_machine_sheet"));
    };
    auto relocate=[&]{frame(109); frame(123); checkSheet(); step();};
    relocate(); assert(frame(0)>0 && panel.rows.size()==1 && panel.open && freed==3);
    panel.rows.push_back({2,"hauler"});
    frame(125); assert(panel.selected==1); frame(126); assert(panel.selected==0);
    steep=true; frame(36); assert(!submissions); step();
    assert(submissions==1 && panel.status.find("steep")!=std::string::npos && placements==1);
    steep=false; frame(36); step(); step();
    assert(placements==2 && submissions==2 && !panel.open && panel.status.empty());
    relocate(); frame(36); panel.clicked-=1; step();
    assert(submissions==2 && panel.status.find("expired")!=std::string::npos);
    frame(109); assert(!panel.open);
    // Click the second row, not the keyboard selection. Exercise ImGui's real
    // mouse press and release handling, not a call to the Enter shortcut.
    relocate();
    panel.rows.insert(panel.rows.begin(),Row{2,"hauler"});
    frame(0); frame(0);
    ImGuiWindow* child=nullptr;
    for (auto window:ctx->Windows) if (window->Active && strstr(window->Name,"##rows")) child=window;
    assert(child);
    auto region=child->InnerRect;
    const auto secondID=ImHashStr("##review",0,child->GetID(static_cast<const void*>(&panel.rows[1])));
    for (float y=region.Min.y+3; y<region.Max.y && ctx->HoveredId!=secondID; y+=6) {
        io.AddMousePosEvent(region.Min.x+region.GetWidth()*.32f,y); frame(0);
    }
    assert(ctx->HoveredId==secondID && !panel.requested && panel.selected==0);
    const auto click=io.MousePos;
    io.AddMouseButtonEvent(0,true); frame(0); assert(!panel.requested);
    io.AddMousePosEvent(5,5); frame(0);
    io.AddMouseButtonEvent(0,false); frame(0);
    assert(!panel.requested && panel.selected==0 && submissions==2);
    io.AddMousePosEvent(click.x,click.y);
    frame(0); io.AddMouseButtonEvent(0,true); frame(0); assert(!panel.requested);
    io.AddMouseButtonEvent(0,false); frame(0);
    assert(panel.selected==1 && panel.requested && submissions==2);
    step(); step(); assert(submissions==3 && placements==3 && !panel.open && panel.status.empty());
    frame(53);
    vehicle.name="delivered_jk_k8";
    relocate(); frame(0);
    assert(panel.rows.size()==1 && panel.rows[0].slot==3 && panel.rows[0].model==vehicle.name);
    assert(!strcmp(sheet::title(panel.rows[0].model),"JK Equipment K8"));
    frame(36); vehicle.name="delivered_jk_k8_2"; step();
    assert(panel.status.find("expired")!=std::string::npos && submissions==3);
    frame(53); vehicle.name="excavator_2";
    auto saved=station::source;
    station::source.catalog=[] {
        static const station::Entry site[]={{"excavator","Excavator",0,0x100},{"excavator_bucket","Bucket",0,0x101},{"demo","Workshop machine",0,0x100}};
        return station::List{site,3};
    };
    station::source.rowOf=[](uintptr_t,size_t i)->const std::string* {
        static const std::string excavator="excavator",bucket="excavator_bucket";
        return i==1 ? &bucket : &excavator;
    };
    Machine bucket{0,"delivered_excavator_bucket"}; machines[1]=uintptr_t(&bucket);
    relocate(); frame(0);
    assert(panel.rows.size()==1 && panel.rows[0].model=="excavator_2" && panel.rows[0].slot==3);
    assert(panel.rows[0].title=="Excavator" && panel.rows[0].catalogID=="excavator");
    station::source.nearby=[](uintptr_t,size_t slot,size_t ref,float* x,float* z,float* yaw)->const char* {
        assert(slot==2 && ref==0); *x=50; *z=57; *yaw=0; return clear?nullptr:"blocked";
    };
    flush(ml_site_now,[]{
        Target result{};
        assert(destination(current,3,result) && result.z==57);
        clear=false; assert(!destination(current,3,result)); clear=true;
    });
    station::source.rowOf=nullptr; bucket.name="delivered_demo_2";
    panel.nextDistance=0; step();
    assert(panel.rows.size()==2 && panel.rows[0].title=="Workshop machine" && panel.selected==1);
    machines[1]=0; panel.nextDistance=0; step();
    assert(panel.rows.size()==1 && panel.rows[0].slot==3 && !panel.selected);
    frame(53); vehicle.name="dozer";
    puts("PASS: dynamic excavator and Workshop relocation rows, bucket exclusion, refresh and clearance refusal");
    station::source=saved; station::source.order=nullptr;
    station::source.stockCount=1;
    frame(109); step(); frame(0);
    assert(panel.shopping && panel.shop.action==station::Action::bring && panel.shop.rows.size()==1);
    assert(panel.shop.rows.front().id=="jk_k8");
    // Locate the upstream row by ImGui ID, not a hardcoded screen position.
    frame(0);
    ImGuiWindow* catalogWindow=nullptr;
    for (auto window:ctx->Windows) if (window->Active && strstr(window->Name,"##rows")) catalogWindow=window;
    assert(catalogWindow && !panel.shop.snapshot.empty());
    const auto rowID=catalogWindow->GetID(static_cast<const void*>(&panel.shop.snapshot.front()));
    const auto targetID=ImHashStr("##review",0,rowID);
    const auto bounds=catalogWindow->InnerRect;
    for (float y=bounds.Min.y+3; y<bounds.Max.y && ctx->HoveredId!=targetID; y+=6) {
        io.AddMousePosEvent(bounds.Min.x+65,y); frame(0);
    }
    assert(ctx->HoveredId==targetID);
    auto oldOrders=orders;
    io.AddMouseButtonEvent(0,true); frame(0); step(); assert(!panel.shop.reviewing());
    io.AddMouseButtonEvent(0,false); frame(0); step();
    assert(panel.shop.quote.id=="jk_k8" && orders==oldOrders);
    frame(0); checkSheet();
    frame(53); step(); assert(!panel.shop.reviewing());
    frame(1); step(); assert(panel.shop.rows.size()==2 && panel.shop.rows.back().id=="dozer");
    station::source.stockCount=4096;
    auto sheet=ImGui::FindWindowByName("##dtspawner");
    assert(sheet && sheet->Active && sheet->Size.x==500 && sheet->Size.y==640);
    assert(panel.shop.vehicles==9 && panel.shop.fee==1234);
    frame(48); step(); assert(panel.shop.stock==1 && panel.shop.rows.empty());
    frame(1); step(); assert(panel.shop.rows.size()==1 && panel.shop.rows[0].kind==1);
    frame(48); step(); assert(panel.shop.stock==1 && panel.shop.rows.empty());
    frame(1); step(); assert(panel.shop.rows.size()==1 && panel.shop.rows[0].kind==0x102);
    frame(48); step(); frame(124); step(); frame(0);
    assert(panel.shop.action==station::Action::station && panel.shop.rows.size()==2 && !panel.shop.reviewing());
    frame(36); step(); frame(0);
    assert(panel.shop.reviewing() && panel.shop.quote.price==1234);
    frame(36); frame(16); step(); assert(submissions==3 && panel.shop.reviewing());
    frame(53); assert(panel.open && !panel.shop.reviewing());
    frame(123); step(); assert(panel.shopping && panel.shop.action==station::Action::bring);
    station::source=stationFixture();
    unsigned before=orders;
    // The exact dozer path from the preview report, now with orders enabled.
    frame(36); step(); frame(0);
    assert(panel.shop.action==station::Action::bring && panel.shop.quote.id=="dozer");
    panel.shop.reviewed-=1;
    assert(panel.shop.canConfirm(now()) && orders==before);
    frame(16); step();
    assert(orders==before+1 && receipt.nearby && !panel.open);
    auto movesBefore=nearbyMoves;
    step(); assert(nearbyMoves==movesBefore && receipt.slot==-1);
    puts("PASS: integrated dozer quote requires explicit confirmation and cannot move an occupied slot");
    before=orders;
    frame(109); step(); frame(1); step();
    frame(124); step(); frame(36); step(); frame(36); frame(16); step();
    assert(panel.shop.reviewing() && orders==before);
    panel.shop.reviewed-=1; frame(16); step(); step();
    assert(!panel.open && orders==before+1 && !queuedOrder);
    frame(109); step(); frame(124); step(); frame(124); step();
    assert(panel.shop.returning() && panel.shop.rows.size()==1 && panel.shop.rows.front().id=="dozer");
    frame(0); checkSheet();
    frame(36); step();
    assert(panel.shop.slot==2 && !returns);
    panel.shop.reviewed-=1; owner=false; frame(16); step(); assert(!returns);
    owner=true; frame(36); step(); panel.shop.reviewed-=1; frame(16); step(); step();
    assert(!panel.open && returns==1 && orders==before+1);
    // Duplicate model, different raw slot, name and distance. Select the
    // farther one. A reused slot must not redirect to the remaining copy.
    Machine duplicate{0,"delivered_dozer_2"}; machines[1]=uintptr_t(&duplicate);
    frame(109); step(); frame(124); step(); frame(124); step(); frame(0);
    const auto& listed=panel.shop.rows;
    assert(listed.size()==2 && listed[0].slot==1 && listed[1].slot==2);
    assert(listed[0].instance==duplicate.name && listed[1].instance==vehicle.name);
    assert(listed[0].distance==5 && listed[1].distance==35);
    frame(125); frame(36); step(); assert(panel.shop.slot==2);
    vehicle.name="delivered_dozer_3"; panel.shop.reviewed-=1; frame(16); step();
    assert(returns==1 && !queuedReturn && !panel.shop.reviewing());
    panel.shop.refreshAt=0; step(); assert(listed[1].instance==vehicle.name);
    frame(126); frame(36); step(); assert(panel.shop.slot==1);
    expectedSlot=1; panel.shop.reviewed-=1; frame(16); step();
    assert(!panel.open && returns==2 && orders==before+1);
    machines[1]=0; vehicle.name="dozer";
    puts("PASS: Send back lists only spawned owned instances; selected slot survives duplicates and rejects replacements");
    ImGui::DestroyContext(ctx);
    puts("PASS: upstream F10 Sheet, stock folds, category switching, fee snapshot, review and confirmation");
    puts("PASS: in-game ImGui draw, single-click placement, Up/Down, Enter, Escape, refusal, retry and stale request rejection");
}
#endif
static station::Entry entries[]={{"dozer","Dozer",0,0x100},{"jk_k8","Demo mod",0,0x100},{"walker","Walker",0,0x100},{"hidden","Hidden",0,0x200},{"box","Box",0,1},{"tipper","Trailer",0,0x102}};
static double fee=1234;
static bool refused=false;
static station::Source stationFixture() {
    station::Source src{[]{return station::List{entries,6};},[](uintptr_t){return 9;},
        [](uintptr_t,const std::string&){return fee;},
        [](uintptr_t,const std::string&)->const char* {return refused ? "capacity" : nullptr;},
        [](uintptr_t site,const std::string& name,std::string*,bool flag){
            assert((site==1 || site==ml_site_now) && name=="dozer" && !flag); ++orders; return 0;
        }};
    src.rowOf=[](uintptr_t,size_t i)->const std::string* {
        if (ownedName=="demo" || (machines[i] && reinterpret_cast<Machine*>(machines[i])->name.find("dozer")!=std::string::npos)) return &ownedName;
        return nullptr;
    };
    src.owned=[](uintptr_t,size_t){return owner;};
    src.station=[](uintptr_t,const double*,uintptr_t){return uintptr_t(1);};
    src.sendCheck=[](uintptr_t,int,int)->const char* {return refused ? "in use" : nullptr;};
    src.send=[](uintptr_t,int slot,std::string*){assert(slot==1 || slot==2); ++returns; return slot;};
    src.nearby=[](uintptr_t,size_t slot,size_t ref,float* x,float* z,float* yaw)->const char* {
        assert(slot==1 && ref==0); *x=55; *z=51; *yaw=1; return clear?nullptr:"blocked";
    };
    return src;
}
static void stationTest() {
    auto s=stationFixture();
    assert(station::catalog(s).size()==4);
    s.stockCount=1;
    station::configureLabels("dozer\teditor\tEdited dozer\n");
    auto labeled=station::catalog(s);
    auto row=std::find_if(labeled.begin(),labeled.end(),[](const auto& x){return x.id=="dozer";});
    assert(row!=labeled.end() && row->mod && row->title=="Edited dozer");
    station::configureLabels("");
    station::configureTrailers("jk_k8:box,other:tipper");
    auto sorted=station::catalog(s);
    assert(sorted[0].orderTab==2 && sorted[0].kind==0x100);
    assert(sorted[1].orderTab==-1 && sorted[1].returnTab==1);
    assert(sorted[2].orderTab==2);
    station::configureTrailers("");
    assert(sorted.front().id=="jk_k8" && sorted.front().mod && sorted.back().id=="dozer" && !sorted.back().mod);
    assert(station::catalog(s).front().orderTab==0 && sorted.front().orderTab==2);
    assert(!station::quote(s,1,"hidden").reason.empty());
    auto q=station::quote(s,1,"dozer");
    assert(q.price==1234 && q.vehicles==9 && q.reason.empty() && !orders);
    std::string reason;
    station::Permit ticket{q,3};
    assert(ticket.deliver(s,1,4,"dozer",reason)==-1 && !orders);
    ticket={q,3}; fee=1235;
    assert(ticket.deliver(s,1,3,"dozer",reason)==-1 && !orders);
    fee=1234; ticket={q,3}; refused=true;
    assert(ticket.deliver(s,1,3,"dozer",reason)==-1 && reason=="capacity" && !orders);
    refused=false; ticket={q,3}; entries[0].title="Replaced";
    assert(ticket.deliver(s,1,3,"dozer",reason)==-1 && !orders);
    entries[0].title="Dozer"; ticket={q,3};
    assert(ticket.deliver(s,1,3,"dozer",reason)==0 && orders==1);
    assert(ticket.deliver(s,1,3,"dozer",reason)==-1 && orders==1);
    puts("PASS: station preview, changed fees, same-size replacement, capacity refusal, stale and single-use orders");
}
int main() {
    stationTest();
#ifdef DTM_TEST_PANEL
    station::source=stationFixture();
    station::source.rowOf=nullptr; // also exercise the no-provider profile fallback
#endif
    uint32_t size=512; float cell=.25;
    std::memcpy(storage+0x3708+0x8c,&size,4); std::memcpy(storage+0x3708+0x90,&size,4);
    std::memcpy(storage+0x3708+0x9c,&cell,4);
    auto w=placement::provider();
    assert(!w->generation() && !w->bring(3) && (!w->sendBack || !w->sendBack(3)) && !w->move && !w->removeMachine);
    assert(!w->deliver || !w->deliver("dozer"));
    std::ofstream(path)<<"site 'start' loaded in 1 ms\n";
    placement::flush(ml_site_now,[]{ assert(!placement::provider()->slots()); });
    std::ofstream(path)<<"focus world build begins\nsite 'Flower Hill' loaded in 1 ms\nfocus world build ends\n";
    placement::flush(ml_site_now,[]{
        auto h=placement::provider();
        assert(h->generation() && h->slots()==3 && h->machine(0)==1 && !h->machine(1) && h->machine(2)==3);
        assert(!h->canChange(1) && h->canChange(3) && !h->canChange(4) && !h->bring(3));
        player=machines[2]; assert(!h->canChange(3)); player=machines[0];
        vehicle.name="unverified"; assert(!h->canChange(3));
        placement::Target target{};
        vehicle.name="delivered_jk_k8";
        assert(h->canChange(3) && !strcmp(h->name(3),"delivered_jk_k8"));
        assert(placement::destination(placement::current,3,target) && std::abs(target.ahead-5.25)<.001);
        assert(placement::footprint(h->name(3)).halfWidth>=2.75);
        vehicle.name="delivered_jk_k8_2";
        assert(h->canChange(3) && !strcmp(h->name(3),"delivered_jk_k8_2"));
        vehicle.name="delivered_jk_k8_trailer"; assert(!h->canChange(3));
        vehicle.name="delivered_unknown"; assert(!h->canChange(3));
        vehicle.name="delivered_dozer"; assert(h->canChange(3));
        vehicle.name="dozer";
        steep=true; assert(!placement::destination(placement::current,3,target));
        assert(strstr(placement::message,"steep")); steep=false;
        machines[1]=uintptr_t(&obstacle); assert(!placement::destination(placement::current,3,target));
        assert(strstr(placement::message,"block")); machines[1]=0;
        vehicle.name="large_loader";
        assert(placement::destination(placement::current,3,target) && target.z==54.75f && target.x==50);
        vehicle.name="hauler";
        assert(placement::destination(placement::current,3,target) && std::abs(target.z-53.55f)<.001f && std::cos(target.yaw)<-.99);
        vehicle.name="dozer";
        storage[0x15260]=1; assert(!h->generation() && !h->canChange(3)); storage[0x15260]=0;
        h->menuOpen(1); assert(!h->bring(3)); h->menuOpen(0);
        assert(h->bring(3) && !h->bring(3));
    });
    assert(placements==1 && !w->generation() && !w->bring(3));
    assert(placement::pending.slot==3 && placement::pending.before==31);
    placement::flush(ml_site_now,[]{assert(placement::pending.slot==0);});
    assert(placements==1);
    placement::Search search{50,0,50,0,1,{0,0,100,100},placement::footprint("dozer"),{}};
    auto level=[](double,double){return 0.;};
    placement::Target target{};
    assert(!search.find(target,level) && target.side==0 && target.ahead==4);
    search.obstacles={{52,54,.5}};
    assert(!search.find(target,level) && target.ahead==4);
    assert(std::signbit(target.side) && target.side!=0);
    search.obstacles.clear();
    auto rough=[](double,double z){return z<52.2 ? 2. : 0.;};
    assert(!search.find(target,rough) && target.ahead>4 && target.side==0);
    search.fx=1; search.fz=0;
    assert(!search.find(target,level) && target.x==54 && target.z==50);
    search.bounds.x1=57;
    assert(strstr(search.find(target,level),"edge"));
    puts("PASS: close placement, three stock footprints, rotated terrain, offset fallback, obstruction, slope and authority");
#ifdef DTM_TEST_PANEL
    station::source=stationFixture();
    machines[1]=uintptr_t(&newMachine); ownedName="demo";
    placement::flush(ml_site_now,[]{
        using namespace placement;
        auto check=[](bool fresh,bool near,const char* id){
            receipt={1,4,200,id,current.generation-1,near,fresh,1}; observeOrder();
        };
        receipt={1,4,200,"demo",current.generation-1,true,true,2}; observeOrder();
        assert(!nearbyMoves);
        check(false,true,"demo"); check(true,false,"demo"); check(true,true,"wrong");
        owner=false; check(true,true,"demo"); owner=true; clear=false; check(true,true,"demo");
        assert(!nearbyMoves); clear=true; check(true,true,"demo"); assert(nearbyMoves==1);
    });
    machines[1]=0; ownedName="dozer";
    puts("PASS: dynamic nearby delivery only for a new owned matching slot; station fallback on refusal");
    panelTest();
#endif
}
