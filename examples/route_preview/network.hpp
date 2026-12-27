#pragma once
// Adapted from Follow Your Feet's Autopilot network format and Dijkstra costs
// (v0.13.0 examples/autopilot/autopilot.cpp). MIT; see LICENSE in this folder.
#include <algorithm>
#include <cmath>
#include <functional>
#include <istream>
#include <limits>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace route {
struct Node { double x, z; };
struct Link { int a, b, ab, ba; };
struct Network { std::vector<Node> nodes; std::vector<Link> links; };

// Only the road graph is imported. Never restore jobs, drivers or commands.
inline Network read(std::istream& source) {
    Network graph;
    int networks = 0;
    std::string line;
    while (std::getline(source, line)) {
        std::istringstream row(line);
        std::string tag;
        if (!(row >> tag)) continue;
        if (tag == "net") ++networks;
        if (tag == "n") {
            int net;
            double y;
            Node p;
            if (!(row >> net >> p.x >> y >> p.z) || net < 0 || net >= networks ||
                !std::isfinite(p.x) || !std::isfinite(p.z) || graph.nodes.size() >= 2048)
                throw std::runtime_error("invalid node or unsupported legacy network");
            graph.nodes.push_back(p);
        }
        if (tag == "l") {
            Link l;
            if (!(row >> l.a >> l.b >> l.ab >> l.ba) || l.a == l.b || l.a < 0 || l.b < 0 ||
                l.ab < 0 || l.ab > 3 || l.ba < 0 || l.ba > 3 || graph.links.size() >= 4096)
                throw std::runtime_error("invalid link");
            graph.links.push_back(l);
        }
    }
    if (source.bad() || graph.nodes.empty()) throw std::runtime_error("no readable nodes");
    for (auto l : graph.links) if (size_t(l.a) >= graph.nodes.size() || size_t(l.b) >= graph.nodes.size())
        throw std::runtime_error("link references missing node");
    return graph;
}
struct Path { std::vector<int> states; double cost; };
// State = 2 * node + reverse. Keep both possible arrival gears instead of
// discarding a slightly longer arrival that avoids the next gear change.
inline Path plan(const Network& g, int start, int goal) {
    const int count = int(g.nodes.size());
    if (start < 0 || goal < 0 || start >= count || goal >= count) throw std::runtime_error("unknown endpoint");
    using Pair = std::pair<double,int>;
    std::priority_queue<Pair, std::vector<Pair>, std::greater<Pair>> queue;
    std::vector<double> cost(2*count, std::numeric_limits<double>::infinity());
    std::vector<int> from(2*count,-1);
    cost[2*start] = 0;
    queue.emplace(0,2*start);
    while (!queue.empty()) {
        auto [distance,state] = queue.top(); queue.pop();
        if (distance != cost[state]) continue;
        int u = state/2;
        if (u == goal) {
            Path result{{},distance};
            for (int s = state; s != -1; s = from[s]) result.states.push_back(s);
            std::reverse(result.states.begin(),result.states.end());
            return result;
        }
        for (auto l : g.links) {
            int gear = u == l.a ? l.ab : u == l.b ? l.ba : 0;
            if (!gear) continue;
            int v = u == l.a ? l.b : l.a;
            bool reverse = gear == 2 || (gear == 3 && state%2);
            int next = v*2 + reverse;
            const auto& a = g.nodes[u]; const auto& b = g.nodes[v];
            double total = distance + std::hypot(a.x-b.x,a.z-b.z)*(reverse ? 3 : 1) + (reverse != state%2 ? 20 : 0);
            if (total >= cost[next]) continue;
            cost[next] = total; from[next] = state;
            queue.emplace(total,next);
        }
    }
    throw std::runtime_error("no directed route");
}
} // namespace route
