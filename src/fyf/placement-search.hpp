#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <vector>

namespace placement {
// Conservative metres from the host's pose origin, estimated from body
// boxes, hinges and working ends. Not dynamic collision bounds.
struct Footprint {
    double rear,front,halfWidth;
    double radius() const { return std::hypot(std::max(rear,front),halfWidth); }
};
struct Profile { std::string_view id; const char* title; Footprint bounds; };
inline const Profile* profile(std::string_view name) {
    static constexpr Profile profiles[]={
        {"dozer","Dozer",{2.35,3.8,2.25}},
        {"large_loader","Large loader",{3.1,7.0,2.4}},
        {"hauler","Hauler",{7.9,1.9,1.75}},
        {"hauler_2","Hauler 2",{7.9,1.9,1.75}},
        // JK K8 v32: 5.5 m blade, chassis rear ~3.04 m, blade reach ~5.23 m.
        {"jk_k8","JK Equipment K8",{3.6,6.0,3.25}}
    };
    constexpr std::string_view prefix="delivered_";
    bool delivered=name.substr(0,prefix.size())==prefix;
    if (delivered) name.remove_prefix(prefix.size());
    for (const auto& p:profiles) if (name==p.id) return &p;
    if (delivered) {
        auto split=name.rfind('_');
        if (split!=name.npos && split+1<name.size() && name.find_first_not_of("0123456789",split+1)==name.npos)
            for (const auto& p:profiles) if (name.substr(0,split)==p.id) return &p;
    }
    return nullptr;
}
inline Footprint footprint(const char* model) {
    auto p=model ? profile(model) : nullptr;
    return p ? p->bounds : Footprint{};
}
struct Target { float x,z,yaw; double ahead,side; };
struct GroundBounds { double x0,z0,x1,z1; };
struct Obstacle { double x,z,radius; };
struct Search {
    double px,py,pz,fx,fz; // walker and normalized horizontal forward
    GroundBounds bounds;
    Footprint size;
    std::vector<Obstacle> obstacles;
    template<class Ground> const char* find(Target& target,Ground ground) const {
        if (!(size.rear>0 && size.front>0 && size.halfWidth>0)) return "Machine dimensions unavailable.";
        // Put the shorter end near the walker. For the hauler this is the cab,
        // not the bed; the loader bucket and dozer blade face away.
        const bool reversed = size.rear > size.front;
        const double near=std::min(size.rear,size.front), far=std::max(size.rear,size.front);
        const double half=size.halfWidth, gap=1.65;
        struct Candidate {double ahead,side;};
        std::array<Candidate,45> choices{};
        size_t used=0;
        for (int step=0;step<5;++step) for (int offset:{0,-1,1,-2,2,-3,3,-4,4})
            choices[used++]={near+gap+step*.75,offset*.75};
        std::stable_sort(choices.begin(),choices.end(),[](auto a,auto b){
            const double da=a.ahead*a.ahead+a.side*a.side;
            const double db=b.ahead*b.ahead+b.side*b.side;
            return da < db;
        });
        bool inBounds=false, unoccupied=false, sampled=false;
        for (auto [ahead,side]:choices) {
            const double x=px+fx*ahead+fz*side,z=pz+fz*ahead-fx*side;
            // Enclose the whole rotated footprint, including its asymmetric ends.
            const double mid=(far-near)*.5, len=(near+far)*.5;
            const double cx=x+fx*mid,cz=z+fz*mid;
            const double ex=std::abs(fx)*len+std::abs(fz)*half+.5;
            const double ez=std::abs(fz)*len+std::abs(fx)*half+.5;
            if (!(cx-ex>=bounds.x0 && cx+ex<=bounds.x1 && cz-ez>=bounds.z0 && cz+ez<=bounds.z1)) continue;
            inBounds=true;
            bool clear=true;
            for (const auto& ob:obstacles) {
                double along=(ob.x-x)*fx+(ob.z-z)*fz, across=(ob.x-x)*fz-(ob.z-z)*fx;
                double dz=along-std::clamp(along,-near,far), dx=std::max(0.,std::abs(across)-half);
                if (!(dx*dx+dz*dz>(ob.radius+.75)*(ob.radius+.75))) { clear=false; break; }
            }
            if (!clear) continue;
            unoccupied=true;
            double centre=ground(x,z);
            if (!std::isfinite(centre)) continue;
            sampled=true;
            if (std::abs(centre-py)>3) continue;
            // Sample the perimeter and interior with spacing <= 1 m. Reject
            // sharp local changes, not just a slope between the four corners.
            int rows=int(std::ceil(near+far)), cols=int(std::ceil(2*half));
            double low=centre,high=centre,previous[8]{};
            if (cols>=8) return "Machine too wide for placement check.";
            for (int i=0;i<=rows && clear;++i) {
                double v=-near+(near+far)*i/rows, left=0;
                for (int j=0;j<=cols;++j) {
                    double u=-half+2*half*j/cols;
                    double y=ground(x+v*fx+u*fz,z+v*fz-u*fx);
                    if (!std::isfinite(y) || (i && std::abs(y-previous[j])>.45) || (j && std::abs(y-left)>.45)) {clear=false;break;}
                    low=std::min(low,y); high=std::max(high,y);
                    if (high-low>1.2) {clear=false;break;}
                    previous[j]=left=y;
                }
            }
            if (!clear) continue;
            target={float(x),float(z),float(reversed?std::atan2(-fx,-fz):std::atan2(fx,fz)),ahead,side};
            return nullptr;
        }
        if (!inBounds) return "Too close to the map edge. Face inland.";
        if (!unoccupied) return "Nearby machines block the space ahead. Turn or move away.";
        if (!sampled) return "Ground height unavailable ahead.";
        return "No level spot nearby. The ground is too steep or uneven.";
    }
};
}
