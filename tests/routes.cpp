#include "../examples/route_preview/network.hpp"
#include <cassert>
#include <cstdio>

int main() {
    std::istringstream input("net 1 1 1 Example\nn 0 0 0 0 0\nn 0 5 0 0 0\nn 0 10 0 0 0\nl 0 1 2 0\nl 1 2 3 0\njob ignored\n");
    auto g = route::read(input);
    auto p = route::plan(g,0,2);
    assert(p.cost == 50 && p.states == std::vector<int>({0,3,5}));
    assert(route::plan(g,0,0).cost == 0);
    try { route::plan(g,2,0); assert(false); } catch (const std::runtime_error&) {}
    try { route::plan(g,0,-1); assert(false); } catch (const std::runtime_error&) {}
    std::istringstream invalid("net 1 1 1 Example\nn 0 0 0 0 0\nl 0 9 1 2\n");
    try { route::read(invalid); assert(false); } catch (const std::runtime_error&) {}
    puts("PASS: reverse routing, one-way links, invalid input");
}
