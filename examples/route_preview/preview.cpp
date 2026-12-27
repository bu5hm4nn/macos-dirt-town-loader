// The same source and manifest are used on Windows and macOS. No host-specific API.
#include "network.hpp"
#include <fstream>
#include "modloader.h"

namespace {
constexpr char id[] = "route_preview";
std::string preview(const MLApi& api) {
    char directory[4096]{};
    int n = api.Setting(id, "route directory", directory, sizeof directory);
    if (n <= 0 || n >= int(sizeof directory)) throw std::runtime_error("invalid route directory");
    const std::string prefix = std::string(directory) + "/";
    std::ifstream input(prefix + "network.txt");
    if (!input) throw std::runtime_error("network.txt missing");
    auto graph = route::read(input);
    std::ifstream endpoints(prefix + "endpoints.txt");
    int start, end;
    if (!(endpoints >> start >> end)) throw std::runtime_error("expected two node numbers in endpoints.txt");
    auto path = route::plan(graph,start,end);
    std::ostringstream text;
    text << "Route " << start;
    for (size_t i = 1; i < path.states.size(); ++i)
        text << (path.states[i]%2 ? " reverse " : " forward ") << path.states[i]/2;
    text << " (cost " << path.cost << ')';
    return text.str();
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(instance);
    const MLApi* api = MLBind();
    if (!api) return TRUE;
    try {
        const auto text = preview(*api);
        api->Log(id, "%s", text.c_str());
        api->Toast(text.c_str());
    } catch (const std::exception& e) {
        api->Log(id, "%s", e.what());
    }
    return TRUE;
}
