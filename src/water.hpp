#pragma once
#include "water.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace dtm {
// Portable cell semantics of upstream v4.1.8; the provider owns storage and
// pending-write lookup. No Windows game layouts are assumed here.
class Water {
    struct Edit { double x,z,r,amount; bool add; };
    struct Grid {
        double x0,z0,cell;
        uint32_t width,height;
    };
    const DTMWaterV1* host = nullptr;
    uint64_t generation = 0;
    double start = 0;
    std::vector<Edit> held;
    bool mayWrite() const {
        return generation && host && host->write && host->queued && host->singlePlayer && host->singlePlayer()==1;
    }
    bool grid(Grid& g) const {
        return generation && host && host->grid(&g.x0,&g.z0,&g.cell,&g.width,&g.height) &&
               g.width && g.height && std::isfinite(g.x0) && std::isfinite(g.z0) &&
               std::isfinite(g.cell) && g.cell > 0;
    }
    double apply(const Edit& e) {
        Grid g{};
        if (!mayWrite() || !grid(g)) return 0;
        auto edge = [&](double value, double origin, uint32_t limit) {
            return int64_t(std::clamp(std::floor((value-origin)/g.cell),-1.0,double(limit)));
        };
        auto x0 = std::max<int64_t>(0,edge(e.x-e.r,g.x0,g.width));
        auto z0 = std::max<int64_t>(0,edge(e.z-e.r,g.z0,g.height));
        auto x1 = std::min<int64_t>(g.width-1,edge(e.x+e.r,g.x0,g.width));
        auto z1 = std::min<int64_t>(g.height-1,edge(e.z+e.r,g.z0,g.height));
        if (x1<x0 || z1<z0 || uint64_t(x1-x0+1)*uint64_t(z1-z0+1)>1048576) return 0;
        double volume = 0;
        for (auto z=z0;z<=z1;++z) for (auto x=x0;x<=x1;++x) {
            double dx = g.x0+(x+0.5)*g.cell-e.x, dz = g.z0+(z+0.5)*g.cell-e.z;
            if (dx*dx+dz*dz > e.r*e.r) continue;
            uint32_t queued = 0;
            if (!host->queued(&queued) || queued >= 65535) return volume;
            double before = 0;
            if (!host->read(x,z,&before) || !std::isfinite(before) || before < 0) continue;
            if (e.add && before >= 100) continue;
            double next = e.add ? std::min(100.,before+e.amount) : std::max(0.,before-e.amount);
            if (std::abs(next-before)<1e-5) continue;
            if (!host->write(x,z,next)) return volume;
            volume += std::abs(next-before)*g.cell*g.cell;
        }
        return volume;
    }
public:
    explicit Water(const DTMWaterV1* provider = nullptr) {
        if (provider && provider->version == 1 && provider->size >= sizeof *provider && provider->grid && provider->read) host = provider;
    }
    void selectSite(uint64_t site,double now) {
        if (generation != site) { generation=site; start=now; held.clear(); }
    }
    void update(uint64_t site,double now) {
        selectSite(site,now);
        if (!mayWrite()) { held.clear(); return; }
        if (now-start < 3000 || held.empty()) return;
        auto batch = std::move(held); held.clear();
        for (auto& e : batch) apply(e);
    }
    bool depth(double x,double z,double& value) const {
        Grid g{};
        if (!std::isfinite(x) || !std::isfinite(z) || !grid(g)) return false;
        auto ix=std::floor((x-g.x0)/g.cell), iz=std::floor((z-g.z0)/g.cell);
        return ix>=0 && ix<g.width && iz>=0 && iz<g.height && host->read(uint32_t(ix),uint32_t(iz),&value) && std::isfinite(value) && value>=0;
    }
    double edit(double now, double x,double z,double radius,double amount,bool add) {
        if (!mayWrite() || !std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) ||
            !std::isfinite(amount) || radius<=0 || amount<=0) return 0;
        Edit e{x,z,std::min(radius,12.),std::min(amount,100.),add};
        if (now-start >= 3000) return apply(e);
        if (!held.empty()) {
            auto& prev=held.back();
            if (prev.add==add && prev.x==x && prev.z==z && prev.r==e.r) {
                prev.amount=std::max(prev.amount,e.amount); return 0;
            }
        }
        if (held.size()<64) held.push_back(e);
        return 0;
    }
};
}
