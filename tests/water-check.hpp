#pragma once
// Private test mode only. No user-provided coordinates, script, radius or depth.
#include <cmath>
#include <cstdint>
#include <istream>
#include <string>

namespace water_check {
inline bool savedDemo(std::istream& run) {
    bool building=false, save=false, site=false, one=false, ready=false;
    std::string line;
    while (std::getline(run,line)) {
        if (line.find("world build begins")!=line.npos) {
            building=true; save=site=one=ready=false;
        } else if (line.rfind("save: loaded at tick ",0)==0) {
            // Only the disposable second slot. Never accept the original,
            // other numbered saves, or a filename with an appended suffix.
            if (!line.empty() && line.back()=='\r') line.pop_back();
            const std::string suffix="/saves/flower_hill.2.save";
            save=building && line.size()>=suffix.size() &&
                 line.compare(line.size()-suffix.size(),suffix.size(),suffix)==0;
            ready=false;
        } else if (line.rfind("site '",0)==0 && line.find("' loaded in ")!=line.npos) {
            site=building && line.rfind("site 'Flower Hill' loaded in ",0)==0;
            ready=false;
        } else if (line.rfind("walker ",0)==0 && line.find(" player(s)")!=line.npos) {
            one=line.find(", 1 player(s)")!=line.npos;
            if (!one) ready=false;
        } else if (line.find("world build ends")!=line.npos) {
            ready=building && save && site && one; building=false;
        } else if (line.rfind("net:",0)==0 || line.rfind("main menu:",0)==0 ||
                   line.rfind("exit:",0)==0 || line.rfind("quit:",0)==0) ready=false;
    }
    return run.eof() && !run.bad() && ready;
}
// A 60 cm disc centred on a 25 cm cell covers 21 cell centres.
struct Pour {
    static constexpr unsigned count=21;
    static constexpr double amount=0.200/(count*0.25*0.25);
    uint32_t mask=0;
    static uint32_t bit(int dx,int dz) {
        if (dx < -2 || dx > 2 || dz < -2 || dz > 2 || dx*dx+dz*dz>5) return 0;
        return 1u<<((dz+2)*5+dx+2);
    }
    bool claim(int dx,int dz,double value,double before) {
        auto b=bit(dx,dz);
        if (!b || (mask&b) || before!=0 || !(std::abs(value-amount)<1e-8)) return false;
        mask|=b;
        return true;
    }
};
struct Trial {
    bool used=false, active=false;
    uint32_t x=0,z=0;
    unsigned writes=0;
    bool arm(double px,double pz,double x0,double z0,double cell,uint32_t width,uint32_t height) {
        if (used || active || cell!=0.25 || width!=512 || height!=1056) return false;
        double i=std::floor((px-x0)/cell),j=std::floor((pz-z0)/cell);
        if (!(i>=1 && j>=1 && i<width-1 && j<height-1)) return false;
        x=uint32_t(i); z=uint32_t(j); active=true; return true;
    }
    bool allow(uint32_t i,uint32_t j,double value,double before) const {
        if (!active || i!=x || j!=z || !std::isfinite(before)) return false;
        if (!writes) return before==0 && std::abs(value-0.01)<1e-8;
        return writes==1 && std::abs(before-0.01)<1e-6 && value==0;
    }
};
}
