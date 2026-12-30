#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <istream>
#include <string>
namespace water_check {
// Exclude the title-screen simulation without requiring a named save or a walker log.
inline bool gameplay(std::istream& run) {
    bool building=false, loaded=false, ready=false;
    std::string line;
    while (std::getline(run,line)) {
        if (line.find("world build begins")!=line.npos) {
            building=true; loaded=ready=false;
        } else if (line.rfind("site '",0)==0 && line.find("' loaded in ")!=line.npos) {
            loaded=building && line.rfind("site 'start' loaded in ",0)!=0;
            ready=false;
        } else if (line.find("world build ends")!=line.npos) {
            ready=building && loaded; building=false;
        } else if (line.rfind("net:",0)==0 || line.rfind("main menu:",0)==0 ||
                   line.rfind("exit:",0)==0 || line.rfind("quit:",0)==0 ||
                   (line.rfind("walker ",0)==0 && line.find(" player(s)")!=line.npos && line.find(", 1 player(s)")==line.npos)) {
            building=ready=false;
        }
    }
    return run.eof() && !run.bad() && ready;
}
struct Plan {
    struct Cell { unsigned x,z; double before; bool written=false; };
    std::vector<Cell> cells;
    double available=0, change=0, verified=0;
    unsigned writes=0;
    double litresPerMetre=0;
    unsigned stride=0;
    template<class Read> bool scan(int x,int z,int radius,int width,int height,double cell,Read read) {
        *this=Plan{};
        if (radius<1 || radius>5 || !(cell>=0.05 && cell<=1) || width<1 || height<1 || width>16384 || height>16384 || x<0 || z<0 || x>=width || z>=height) return false;
        stride=width;
        litresPerMetre=1000*cell*cell;
        int r=int(std::ceil(radius/cell));
        if (r>64) return false;
        for (int j=-r;j<=r;++j) for (int i=-r;i<=r;++i) {
            if (x+i<0 || z+j<0 || x+i>=width || z+j>=height || (i*i+j*j)*cell*cell>radius*radius) continue;
            double d=0;
            if (!read(x+i,z+j,&d) || !(d>=0 && d<=100)) return false;
            cells.push_back({unsigned(x+i),unsigned(z+j),d});
            available+=d*litresPerMetre;
        }
        return true;
    }
    bool prepare(int litres) {
        if (cells.empty() || !litres || litres < -50000 || litres>50000) return false;
        if (litres>0) {
            change=litres/(cells.size()*litresPerMetre);
            if (change>1) return false;
            for (auto& c:cells) if (c.before+change>100) return false;
        } else {
            if (!available) return false;
            // Find a uniform drawdown accounting for cells that empty first.
            double lo=0,hi=100;
            for (int k=0;k<44;++k) {
                double d=(lo+hi)/2, total=0;
                for (auto& c:cells) total+=std::min(d,c.before)*litresPerMetre;
                if (total < -litres) lo=d; else hi=d;
            }
            change=-hi;
        }
        return true;
    }
    bool claim(unsigned x,unsigned z,double before,double next) {
        auto it=std::lower_bound(cells.begin(),cells.end(),z*stride+x,[this](const Cell& c,unsigned key){return c.z*stride+c.x<key;});
        if (it==cells.end() || it->x!=x || it->z!=z || it->written || it->before!=before || !change ||
            !(std::abs(next-std::max(0.,before+change))<1e-8)) return false;
        it->written=true; ++writes; return true;
    }
};
}
