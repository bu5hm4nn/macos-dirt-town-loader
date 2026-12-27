#pragma once
#include <cmath>
#include <cstdint>

namespace telemetry {
// No simulation delta is exposed by MLApi. Report planar distance per real
// second, not wheel speed. No pointers are kept for later dereferencing.
struct Motion {
    uintptr_t owner = 0;
    uint64_t start = 0, last = 0;
    double x = 0, z = 0, speed = 0;
    bool known = false;

    void sample(uintptr_t machine, uint64_t now, double px, double pz) {
        if (!machine || !std::isfinite(px) || !std::isfinite(pz)) { *this = {}; return; }
        if (owner != machine || now < last || now-last > 250) {
            *this = {machine,now,now,px,pz,0,false};
            return;
        }
        last = now;
        double distance = std::hypot(px-x,pz-z);
        if (distance > 2.0 + 0.1*double(now-start)) {
            *this = {machine,now,now,px,pz,0,false}; // discontinuity, not a velocity spike
        } else if (now-start >= 200) {
            speed = distance * 1000.0 / double(now-start);
            known = true;
            start = now; x = px; z = pz;
        }
    }
};
inline double heading(double x, double z) {
    return std::fmod(std::atan2(x,z)*180.0/3.141592653589793 + 360.0,360.0);
}
}
