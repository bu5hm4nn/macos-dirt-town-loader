#include "water-check.hpp"
#include "water-plan.hpp"
#include <cassert>
#include <cstdio>
#include <sstream>
#include <iostream>
#include "../src/water.hpp"
int main(int argc, char**) {
    if (argc == 2) {
        bool accepted = water_check::savedDemo(std::cin);
        puts(accepted ? "accepted" : "blocked");
        return accepted ? 0 : 1;
    }
    auto valid=[](const std::string& log){ std::istringstream input(log); return water_check::savedDemo(input); };
    std::string log="focus world build begins\nwalker shown at tick 5, 1 player(s)\nsave: loaded at tick 5, from /test/saves/flower_hill.save\nsite 'Flower Hill' loaded in 12 ms\nfocus world build ends\n";
    auto original=log;
    log.replace(log.find("flower_hill.save"),16,"flower_hill.2.save");
    assert(!valid(original) && !valid(log+original));
    for (auto name : {"flower_hill.3.save","flower_hill.2.save.bak","flower_hill.20.save"}) {
        auto other=log;
        other.replace(other.find("flower_hill.2.save"),18,name);
        assert(!valid(other));
    }
    assert(valid(original+log));
    assert(valid(log) && !valid(log+"net: joined\n") && !valid(log+"walker shown at tick 6, 2 player(s)\n"));
    assert(!valid(log+"focus world build begins\n") && !valid(log+"site 'start' loaded in 1 ms\n"));
    static water_check::Pour pour;
    static double litres=0;
    static unsigned writes=0;
    DTMWaterV1 provider{1,sizeof(DTMWaterV1),
        [](double* x,double* z,double* cell,uint32_t* w,uint32_t* h){
            *x=0; *z=-96; *cell=.25; *w=512; *h=1056; return 1;
        },
        [](uint32_t,uint32_t,double* d){*d=0; return 1;},
        []{return 1;}, [](uint32_t* n){*n=writes; return 1;},
        [](uint32_t x,uint32_t z,double d){
            assert(pour.claim(int(x)-5,int(z)-379,d,0));
            litres+=float(d)*62.5; ++writes; return 1;
        }};
    dtm::Water service(&provider);
    service.selectSite(1,0);
    double amount=water_check::Pour::amount;
    assert(!pour.claim(2,2,amount,0) && !pour.claim(0,0,amount,0.1) && !pour.claim(0,0,2*amount,0));
    double total=service.edit(5000,1.375,-1.125,.60,amount,true);
    assert(std::abs(total-.2)<1e-8 && std::abs(litres-200)<.001 && writes==21);
    assert(!pour.claim(0,0,amount,0));
    puts("PASS: 200 L across 21 distinct dry cells through the loader water service");
    auto playing=[](const std::string& log){ std::istringstream input(log); return water_check::gameplay(input); };
    std::string fresh="focus world build begins\nsite 'Valley' loaded in 1 ms\nfocus world build ends\n";
    assert(playing(fresh) && playing(log) && playing(original));
    assert(!playing(fresh+"net: joined\n") && !playing(fresh+"main menu: 1 site\n") && !playing(fresh+"walker shown, 2 player(s)\n"));
    assert(!playing("focus world build begins\nsite 'start' loaded in 1 ms\nfocus world build ends\n"));
    water_check::Plan plan;
    auto read=[](unsigned x,unsigned z,double* d){ *d=x%2 ? .4 : (z%2 ? .1 : 0); return 1; };
    for (double cell:{.125,.25,.5}) for (int centre:{0,40}) {
        assert(plan.scan(centre,centre,3,640,1024,cell,read));
        assert(!plan.prepare(0) && !plan.prepare(50001) && plan.prepare(1000));
        assert(std::abs(plan.change*plan.cells.size()*plan.litresPerMetre-1000)<.0001);
        assert(plan.prepare(-1000));
        double removed=0;
        for (auto c:plan.cells) {
            double next=std::max(0.,c.before+plan.change);
            removed+=(c.before-next)*plan.litresPerMetre;
            assert(plan.claim(c.x,c.z,c.before,next) && !plan.claim(c.x,c.z,c.before,next));
        }
        assert(std::abs(removed-std::min(1000.,plan.available))<.001);
        assert(plan.prepare(-50000) && plan.change<=-.4);
    }
    assert(plan.scan(2,2,1,32,32,.25,[](int,int,double* d){*d=0;return 1;}));
    assert(!plan.prepare(-10) && !plan.prepare(50000));
    puts("PASS: multi-map water menu, clipped edges, uneven drawdown, dry and volume limits");
    water_check::Trial t;
    assert(!t.arm(2,2,0,0,0.25,512,512));
    assert(!t.arm(NAN,2,0,0,0.25,512,1056));
    assert(t.arm(1.3,-1.2,0,-96,0.25,512,1056));
    assert(t.x==5 && t.z==379 && t.allow(5,379,0.01,0));
    assert(!t.allow(5,379,0.01,0.1) && !t.allow(5,380,0.01,0) && !t.allow(5,379,1,0));
    ++t.writes; t.used=true;
    assert(t.allow(5,379,0,0.01f) && !t.allow(5,379,0,1.0));
    ++t.writes; t.active=false;
    assert(!t.arm(2,2,0,0,0.25,512,1056) && !t.allow(5,379,0.01,0));
    puts("PASS: saved-site, one-cell, dry-only and one-shot restrictions");
}
