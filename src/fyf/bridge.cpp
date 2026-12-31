// An opt-in guest of Follow Your Feet's macOS loader v0.13.0. Only this
// translation unit speaks its ABI. Plugins still bind the standard MLApi v5.
#include "adapter.h"
#include "services.hpp"
#include "../../bindings/macos/session.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <pthread.h>
#include <set>
#include <string>
#include <vector>
#ifdef DTM_RENDER_BINDINGS
#include "../../bindings/macos/render.hpp"
#endif
#ifdef DTM_SPAWNER
#include "placement-menu.hpp"
#include "inspector.hpp"
#include "../../bindings/macos/station-native.hpp"
#endif
#ifdef DTM_LUAU_PROBE
#include "luau-probe.hpp"
#endif

namespace {
#ifdef DTM_FIXTURE_UUID
constexpr char uuid[] = DTM_FIXTURE_UUID;
#else
constexpr char uuid[] = "CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB";
#endif
constexpr uint32_t build = 0xCF5E3BC2u;
const DTMEngineSink* sink;
bool starting, enabled;
uintptr_t lastStep;
std::set<std::string> mouseUsers;
std::mutex mouseLock;

// Snapshot the list, not the C++ objects. References are borrowed only during
// a callback. Never dereference a mod-supplied pointer without membership.
struct Scope {
    uintptr_t site = 0;
    bool frame = false;
    std::vector<uintptr_t> machines, vehicles;
    uint64_t base = 1;
    bool indexed = false;
    void indexVehicles() {
        if (indexed) return;
        for (auto m : machines) if (!ml_is_walker(m)) vehicles.push_back(m);
        indexed = true;
    }
    bool accepts(uintptr_t s) const { return s && s == site; }
    bool contains(uintptr_t m) const {
        return m && std::find(machines.begin(),machines.end(),m) != machines.end();
    }
};
thread_local Scope current;
int session(int* player);
int imgui(MLImGui* out);
void dispatch(uintptr_t site, bool frame) {
    if (!pthread_main_np() || !enabled || !sink || current.site || current.frame) return;
    if (site) {
        size_t count = 0;
        auto list = ml_machines(site, &count);
        if (count > 4096 || (count && !list)) site = 0;
        else if (count) {
            current.machines.reserve(count);
            for (size_t i = 0; i < count; ++i) if (list[i]) current.machines.push_back(list[i]);
        }
    }
    current.site = site;
    current.frame = frame;
    if (frame) {
        sink->frame(site);
#ifdef DTM_WATER_MENU
        probe::drawWater();
#elif defined(DTM_SPAWNER)
        placement::drawPanel(imgui);
        if (placement::panel.open) dtm::inspector::view.close();
        else dtm::inspector::view.draw(placement::now());
#endif
        std::lock_guard lock(mouseLock);
        if (!mouseUsers.empty()) ml_free_mouse();
    } else if (site) {
        sink->tick(site);
#ifdef DTM_SPAWNER
        static auto toggle=reinterpret_cast<int(*)()>(dlsym(RTLD_DEFAULT,"DTMInspectorToggleV1"));
        auto& inspector=dtm::inspector::view;
        if (toggle && toggle() && !placement::panel.open) {
            if (inspector.open) inspector.close();
            else inspector.open=placement::playing() && dtm::localSession(site);
        }
        if (inspector.open) {
            if (dtm::localSession(site)) inspector.capture(site,MLBind(),placement::now());
            else inspector.close();
        }
        if (sink->flushWorld && (placement::panel.open || placement::pending.slot || placement::receipt.slot>=0))
            placement::flush(site,[]{ placement::menuStep(sink->flushWorld); });
#endif
#ifdef DTM_LUAU_PROBE
        auto m = ml_controlled(site);
        if (current.contains(m)) probe::sample(site,m);
#endif
    }
    current.base += current.vehicles.size();
    current.vehicles.clear();
    current.indexed = false;
    current.machines.clear();
    current.site = 0;
    current.frame = false;
}
void step(uintptr_t site) {
    if (!enabled) return;
    lastStep = site;
    dispatch(site,false);
}
void frame() {
    // Never carry a raw site reference across a paused frame or site switch.
    const uintptr_t fresh = ml_site_age == 1 && ml_site_now == lastStep ? lastStep : 0;
    lastStep = 0;
    dispatch(fresh,true);
}
uintptr_t controlled(uintptr_t site) {
    if (!current.accepts(site)) return 0;
    auto m = ml_controlled(site);
    return current.contains(m) ? m : 0;
}
// As on Windows, offline simulation belongs to player zero. Outside a
// fresh callback, including frames without a step, never guess authority.
int session(int* player) {
    bool local=current.site && enabled && controlled(current.site) && dtm::localSession(current.site);
    if (player) *player=local ? 0 : -1;
    return local ? 0 : 1;
}
int simulator(uintptr_t site,uintptr_t machine) {
    if (!current.accepts(site)) return -1;
    if (!current.contains(machine)) return -2;
    return session(nullptr)==0 ? 0 : -1;
}
int position(uintptr_t site, double* out) {
    auto m = controlled(site);
    if (!m || !out) return 0;
    ml_pose(m,out);
    return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
}
int machineName(uintptr_t m, char* out, int length) {
    if (!out || length < 1) return 0;
    *out = 0;
    if (!current.contains(m)) return 0;
    // macloader.h v0.13.0 documents the name directly after the vtable pointer.
    // This is the one build-specific libc++ layout assumption in the bridge.
    static_assert(sizeof(std::string) == 24 && sizeof(uintptr_t) == 8);
    const auto& name = *reinterpret_cast<const std::string*>(m + sizeof(uintptr_t));
    if (name.empty() || name.size() > 200) return 0;
    size_t take = std::min(name.size(),size_t(length-1));
    memcpy(out,name.data(),take);
    out[take] = 0;
    return int(name.size());
}
int imgui(MLImGui* out) {
    if (!current.frame || !out || strcmp(ImGui::GetVersion(),"1.92.9")) return 0;
    MLImGui info{};
    info.context = ImGui::GetCurrentContext();
    if (!info.context) return 0;
    ImGui::GetAllocatorFunctions(&info.alloc,&info.free,&info.user);
    if (!info.alloc || !info.free) return 0;
    // The local source build can resolve the actual five Windows SDK font roles.
    // The original release and missing roles use the current font as fallback.
    auto font = ImGui::GetFont();
    if (!font) return 0;
    info.font_regular = info.font_bold = info.font_black = info.font_mono = info.font_mono_bold = font;
    using Resolve = unsigned (*)(MLImGui*);
    static auto resolve = reinterpret_cast<Resolve>(dlsym(RTLD_DEFAULT,"DTMResolveFontsV1"));
    if (resolve) {
        unsigned found = resolve(&info);
        static unsigned previous = ~0u;
        if (previous != found) {
            ml_log("DTM: ImGui font roles 0x%02x (all five = 0x1f)",found);
            previous = found;
        }
    }
    const float h = ml_disp_h > 0 ? ml_disp_h : 1080.f;
    info.scale = h < 800 ? 0.8f : h < 1300 ? 1.f : h < 1700 ? 1.25f : h < 2000 ? 1.5f : 2.f;
    *out = info;
    return 1;
}
void freeMouse(const char* mod, int on) {
    if (!mod || !*mod) return;
    std::lock_guard lock(mouseLock);
    if (on) mouseUsers.insert(mod);
    else mouseUsers.erase(mod);
}
// Optional read-only Fleet extension. IDs are intentionally scoped to the
// current callback. No pre-step, authority, motion or placement is inferred.
const DTMFleetV1* fleetApi() {
    static const DTMFleetV1 api = [] {
        DTMFleetV1 f{};
        f.version = DTM_FLEET_VERSION; f.size = sizeof f;
        f.Count = [](uintptr_t site, uint32_t* count) {
            if (!current.accepts(site) || !count) return 0;
            current.indexVehicles();
            *count = uint32_t(current.vehicles.size());
            return 1;
        };
        f.At = [](uintptr_t site, uint32_t index, DTMVehicle* vehicle) {
            if (!current.accepts(site) || !vehicle) return 0;
            current.indexVehicles();
            if (index >= current.vehicles.size()) return 0;
            *vehicle = current.base + index;
            return 1;
        };
        f.Controlled = [](uintptr_t site, DTMVehicle* vehicle) {
            if (!current.accepts(site) || !vehicle) return 0;
            current.indexVehicles();
            auto& v = current.vehicles;
            auto it = std::find(v.begin(),v.end(),controlled(site));
            if (it == v.end()) return 0;
            *vehicle = current.base + (it-v.begin());
            return 1;
        };
        f.Read = [](uintptr_t site, DTMVehicle id, DTMVehicleState* out) {
            if (!current.accepts(site) || !out || id < current.base || id-current.base >= current.vehicles.size()) return 0;
            auto m = current.vehicles[id-current.base];
            DTMVehicleState snapshot{};
            machineName(m,snapshot.model,sizeof snapshot.model);
            double p[3]{}; float forward[3]{};
            ml_pose(m,p); ml_forward(m,forward);
            double length = std::hypot(forward[0],forward[1],forward[2]);
            if (std::isfinite(length) && length > 0 && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2])) {
                snapshot.position = {p[0],p[1],p[2]};
                snapshot.forward = {forward[0]/length,forward[1]/length,forward[2]/length};
                snapshot.valid |= DTM_POSE;
            }
            *out = snapshot;
            return 1;
        };
        f.Surface = [](uintptr_t site, double x, double z, DTMSurface* out) {
            if (!current.accepts(site) || !out || !std::isfinite(x) || !std::isfinite(z) ||
                std::abs(x) > 1e6 || std::abs(z) > 1e6) return 0;
            auto y = ml_ground(site,float(x),float(z));
            if (!std::isfinite(y)) return 0;
            *out = {DTM_HEIGHT, y, 0};
            return 1;
        };
        f.Project = [](uintptr_t site, const DTMPoint* p, double* out) {
            if (!current.frame || !current.accepts(site) || !p || !out ||
                !std::isfinite(p->x) || !std::isfinite(p->y) || !std::isfinite(p->z)) return 0;
            double world[] = {p->x,p->y,p->z}; float screen[2]{};
            if (!ml_to_screen(world,screen) || !std::isfinite(screen[0]) || !std::isfinite(screen[1])) return 0;
            out[0] = screen[0]; out[1] = screen[1];
            return 1;
        };
        return f;
    }();
    return &api;
}
void attach(const DTMEngineSink* services) {
    if (sink || !services || services->version != 1 || !services->tick || !services->frame) return;
    sink = services;
    enabled = true;
#ifdef DTM_RENDER_BINDINGS
    render::attach(services);
    render::active = services->size >= sizeof *services && services->sharedHead;
#endif
    ml_on_site_step(step);
    ml_on_frame(frame);
    ml_log("DTM: registered post-step and ImGui frame callbacks");
}
} // namespace

extern "C" __attribute__((visibility("default"))) const DTMEngineAdapter* DTMAdapterQuery(uint32_t version) {
    if (version != 1 || !starting || ml_game_build() != build) return nullptr;
    static const DTMEngineAdapter adapter = [] {
        DTMEngineAdapter a{};
        a.version = 1; a.size = sizeof a;
        a.executableUUID = uuid;
        a.bridge = {1,1,imgui};
        a.playerPos = position;
        a.controlled = controlled;
        a.machineName = machineName;
        a.session = session;
        a.simulator = simulator;
        a.freeMouse = freeMouse;
        a.fleet = fleetApi();
#ifdef DTM_LUAU_PROBE
        a.world = probe::provider();
#elif defined(DTM_SPAWNER)
        if (const auto* list=std::getenv("DTM_SPAWNER_TRAILERS")) station::configureTrailers(list);
        unsetenv("DTM_SPAWNER_TRAILERS");
        if (const auto* labels=std::getenv("DTM_EDIT_LABELS")) station::configureLabels(labels);
        unsetenv("DTM_EDIT_LABELS");
        station::source=station::resolve();
#if defined(DTM_STATION_ORDERS) && defined(DTM_RENDER_BINDINGS)
        ml_log("DTM: integrated F10 + render runtime");
#else
        ml_log("DTM: F10 preview; orders and returns disabled");
#endif
        a.world = placement::provider();
#endif
        a.start = attach;
#ifdef DTM_RENDER_BINDINGS
        const char* request = std::getenv("DTM_RENDER_EVENTS");
        if (request && *request) render::configure(a,std::strchr(request,'C'),std::strchr(request,'S'),std::strchr(request,'D'));
        unsetenv("DTM_RENDER_EVENTS");
#endif
        return a;
    }();
    return &adapter;
}

extern "C" __attribute__((visibility("default"))) void ml_mod_switched(int on) {
    enabled = on && sink;
#ifdef DTM_RENDER_BINDINGS
    render::active = enabled && sink->size >= sizeof *sink && sink->sharedHead;
#endif
    lastStep = 0;
#ifdef DTM_SPAWNER
    placement::panel={};
    placement::pending={};
    placement::receipt={};
    placement::permit={};
#endif
    std::lock_guard lock(mouseLock);
    mouseUsers.clear();
}
extern "C" __attribute__((visibility("default"))) void ml_mod_start(const char* dir) {
    if (starting || sink || !dir || !getenv("DTM_PLAN") || ml_game_build() != build) return;
    if (dlsym(RTLD_DEFAULT,"ModLoaderApi")) { ml_log("DTM: refusing duplicate loader"); return; }
    // build/macloader/mods/dtm_bridge -> build/libdtm.dylib. The DTM constructor
    // consumes the launcher's plan while the host still owns this registration.
    const auto loader = std::filesystem::path(dir).parent_path().parent_path().parent_path()/"libdtm.dylib";
    starting = true;
    void* handle = dlopen(loader.c_str(), RTLD_NOW | RTLD_GLOBAL);
    starting = false;
    if (!handle) ml_log("DTM: %s",dlerror());
    else if (!sink) ml_log("DTM: adapter not activated; check the build UUID and modloader.log");
}
