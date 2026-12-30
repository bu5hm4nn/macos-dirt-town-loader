#pragma once
#include "dtm_stats.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>

namespace dtm {
// Same 60 timestamps and >1 second expiry as veilednet v4.1.8 (MIT).
inline double nowMs() {
    return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Pace {
    std::array<double,60> times{};
    size_t cursor = 0, count = 0;
    double last() const { return times[(cursor+times.size()-1)%times.size()]; }
    void note(double now) {
        if (count && (now < last() || now-last() > 1000)) count = 0;
        times[cursor] = now;
        cursor = (cursor+1)%times.size();
        count = std::min(count+1,times.size());
    }
    void read(double now, double& rate, double& mean, double& worst) const {
        rate = mean = worst = 0;
        if (count < 2 || now < last() || now-last() > 1000) return;
        const auto first = (cursor+times.size()-count)%times.size();
        mean = (last()-times[first]) / (count-1);
        rate = mean > 0 ? 1000.0/mean : 0;
        for (size_t i=1;i<count;++i)
            worst = std::max(worst,times[(first+i)%times.size()]-times[(first+i-1)%times.size()]);
    }
};
class Timing {
    std::mutex lock;
    Pace frames, ticks;
    uintptr_t site = 0;
public:
    void tick(uintptr_t current, double now) {
        std::lock_guard guard(lock);
        if (site != current) { ticks = {}; site = current; }
        if (site) ticks.note(now);
    }
    void frame(double now) { std::lock_guard guard(lock); frames.note(now); }
    DTMStatsV1 read(double now) {
        std::lock_guard guard(lock);
        DTMStatsV1 out{};
        frames.read(now,out.fps,out.frame_ms,out.frame_ms_max);
        ticks.read(now,out.tick_rate,out.tick_ms,out.tick_ms_max);
        return out;
    }
};
inline Timing& timing() { static Timing t; return t; }
}
