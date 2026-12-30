#include "../src/stats.hpp"
#include "../src/water.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>

namespace {
using Cell = std::pair<unsigned,unsigned>;
std::map<Cell,double> pending;
uint32_t queued;
int single = 1;
DTMWaterV1 provider{
    1,sizeof(DTMWaterV1),
    [](double* x,double* z,double* cell,uint32_t* w,uint32_t* h) {
        *x = -20; *z = -20; *cell = 0.5; *w = 80; *h = 80; return 1;
    },
    [](unsigned x,unsigned z,double* d) { auto i=pending.find({x,z}); *d=i==pending.end()?0:i->second; return 1; },
    [] {return single;},
    [](uint32_t* count){ *count=queued; return 1; },
    [](unsigned x,unsigned z,double depth){pending[{x,z}]=depth; ++queued; return 1;}
};
}
int main() {
    dtm::Timing t;
    t.frame(0); t.tick(1,0);
    assert(!t.read(0).fps && !t.read(0).tick_rate);
    t.frame(30); t.frame(40); t.tick(1,20);
    auto s=t.read(40);
    assert(s.fps==50 && s.frame_ms==20 && s.frame_ms_max==30);
    assert(s.tick_rate==50 && s.tick_ms==20 && s.tick_ms_max==20);
    for (int i=1;i<=60;++i) t.frame(40+i*10);
    assert(t.read(640).fps==100 && t.read(640).frame_ms_max==10);
    t.tick(2,640); assert(t.read(640).tick_rate==0);
    assert(t.read(1640).fps==100 && t.read(1641).fps==0);
    t.frame(1700); assert(t.read(1700).fps==0);
    t.tick(2,1800); assert(t.read(1800).tick_rate==0);
    dtm::Water absent;
    double d;
    assert(!absent.depth(0,0,d) && !absent.edit(4000,0,0,1,1,true));
    dtm::Water w(&provider);
    w.update(1,0);
    assert(!w.depth(20,0,d) && !w.depth(NAN,0,d) && w.depth(-20,-20,d) && d==0);
    auto edit = [&](double now,double amount,bool add=true) {return w.edit(now,0.25,0.25,0.2,amount,add);};
    assert(!edit(1,1) && !edit(2,3) && !edit(3,2));
    w.update(1,2999); assert(pending.empty());
    w.update(1,3000); assert(queued==1 && w.depth(0,0,d) && d==3);
    assert(edit(3100,2)==0.5 && edit(3200,2)==0.5 && w.depth(0,0,d) && d==7);
    assert(edit(3300,200)==23.25 && edit(3350,1)==0);
    assert(edit(3400,200,false)==25 && edit(3410,1,false)==0);
    assert(!edit(3411,NAN) && !edit(3412,-1));
    for (single=-1;single<=0;++single) {
        assert(!edit(3500,2) && !edit(3500,2,false) && w.depth(0,0,d) && d==0);
    }
    single=1; queued=65535; assert(!edit(3600,1));
    queued=0; w.edit(3700,0.25,0.25,80,1,true);
    assert(w.depth(12.25,0.25,d) && d==1 && w.depth(12.75,0.25,d) && d==0);
    pending.clear(); queued=0;
    w.update(2,4000); edit(4100,2); w.update(3,4200); w.update(3,7300); assert(!queued);
    w.update(4,8000); edit(8100,1); single=0; w.update(4,11100); single=1; w.update(4,11101); assert(!queued);
    w.update(5,12000);
    for(int i=0;i<70;++i) w.edit(12500,-19.75+i*0.5,0.25,0.1,1,true);
    w.update(5,15000); assert(queued==64);
    puts("PASS: 4.1.8 timing window, resets, water reads, queued volume, limits, authority and site changes");
}
