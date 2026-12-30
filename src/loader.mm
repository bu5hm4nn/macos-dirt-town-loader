#import <Foundation/Foundation.h>
#include "events.hpp"
#include "hud.hpp"
#include "input.hpp"
#include "build_id.hpp"
#include "settings.hpp"
#include "reload.hpp"
#include <shared_mutex>
#include <pthread.h>
#include "stats.hpp"
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

void setupWorld(MLApi&, const DTMWorldV1*, bool);
auto luauRetirement() -> decltype(DTMWorldV1::retireFunctions);
namespace fs = std::filesystem;
using std::string;
namespace {
struct Mod {
    dtm::Settings settings;
    bool loaded = false;
    dtm::Subscriber subscriber;
    string id;
    dtm::Watch watch;
    void* image = nullptr;
    bool hooked = false, registeredLua = false, blocked = false;
};
struct State {
    fs::path log, root;
    std::mutex io;
    std::map<string,Mod> mods;
    string initializing;
    bool hot = false, replacing = false, extendedLuau = false;
    double nextPoll = 0;
    std::shared_mutex dispatch;
    dtm::HotCopies copies;
    decltype(MLApi::LuauFunction) registerLua = nullptr;
    DTMBridge bridge{};
    string uuid;
    DTMEngineSink sink{};
    void (*start)(const DTMEngineSink*) = nullptr;
    DTMPlayerPosFn playerPos = nullptr;
    const DTMFleetV1* fleet = nullptr;
    dtm::Events events;
    DTMSharedCall camera{}, cab{};
    MLApi api{};
};
State& state() { static State s; return s; }
thread_local bool inFrame;
thread_local unsigned deliveryDepth;
// Nested engine callbacks share the outer read lock. Never start a swap
// while a frame, tick, physics callback or trailer-mask chain is in flight.
struct Delivery {
    std::shared_lock<std::shared_mutex> guard;
    Delivery() {
        if (state().hot && !deliveryDepth) guard=std::shared_lock(state().dispatch);
        ++deliveryDepth;
    }
    ~Delivery() { --deliveryDepth; }
};

void logLine(const char* mod, const char* fmt, ...) {
    if (!fmt) return;
    std::lock_guard lock(state().io);
    FILE* f = fopen(state().log.c_str(), "a");
    if (!f) f = stderr;
    fprintf(f, "%s: ", mod ? mod : "loader");
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    if (f != stderr) fclose(f);
}

string modKey(string id) {
    for (char& c : id) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return id;
}
bool config(const char* id, const char* name, string& value, bool write) {
    if (!id || !name) return false;
    std::lock_guard lock(state().io);
    auto it = state().mods.find(modKey(id));
    if (it == state().mods.end()) return false;
    auto& settings = it->second.settings;
    auto key = dtm::canonical(name);
    auto def = settings.entries.find(key);
    if (def == settings.entries.end()) return false;
    if (write) return settings.refresh(false,key,value);
    if (!settings.refresh()) return false;
    auto v = settings.values.find(key);
    value = v == settings.values.end() || v->second.empty() ? def->second.fallback : v->second;
    return true;
}
// MLApi returns the full byte count, even for length probes and truncated buffers.
int copyText(const string& value, char* out, int n) {
    if (out && n > 0) snprintf(out, size_t(n), "%s", value.c_str());
    return int(value.size());
}
int setting(const char* id, const char* key, char* out, int n) {
    string value;
    if (!config(id, key, value, false)) value.clear();
    return copyText(value, out, n);
}
int subscribe(const char* id, int event, void* fn) {
    auto& s = state();
    if ((s.hot && !pthread_main_np()) || !fn || !id || s.initializing.empty() || s.initializing != id) return 0;
    return s.events.add(s.mods.at(modKey(id)).subscriber, s.bridge, event, fn);
}
template<int Event, typename... Args> void emit(Args... args) {
    auto& s = state();
    if (s.hot && pthread_main_np() && s.replacing) return;
    Delivery delivery;
    s.events.each(Event, s.api, [&](void* fn) { reinterpret_cast<void(*)(Args...)>(fn)(args...); });
}
uint64_t trailerMask(uintptr_t trailer, uint32_t body, uint64_t mask) {
    auto& s = state();
    if (s.hot && pthread_main_np() && s.replacing) return mask;
    Delivery delivery;
    s.events.each(ML_TRAILER_MASK, s.api, [&](void* fn) {
        mask = reinterpret_cast<decltype(&trailerMask)>(fn)(trailer, body, mask);
    });
    return mask;
}
// Use the main Mach-O image's UUID, not a Steam branch or a stale run log.
// This identifies a build; it does not certify any engine interface.
void identify(MLApi& a) {
    auto h = reinterpret_cast<const mach_header_64*>(a.game);
    if (!h || h->magic != MH_MAGIC_64 || h->cputype != CPU_TYPE_ARM64) return;
    auto p = reinterpret_cast<const uint8_t*>(h + 1);
    size_t left = h->sizeofcmds;
    for (uint32_t i = 0; i < h->ncmds && left >= sizeof(load_command); ++i) {
        load_command cmd;
        memcpy(&cmd, p, sizeof cmd);
        if (cmd.cmdsize < sizeof cmd || cmd.cmdsize > left) return;
        if (cmd.cmd == LC_UUID && cmd.cmdsize == sizeof(uuid_command)) {
            uuid_command uuid;
            memcpy(&uuid, p, sizeof uuid);
            NSString* key = [[NSUUID alloc] initWithUUIDBytes:uuid.uuid].UUIDString;
            state().uuid = key.UTF8String;
            if ([key isEqualToString:@"CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB"]) {
                a.game_id = "8bc760ee0dcf";
                a.game_version = "0.2.0";
            } else {
                unsigned long size = 0;
                auto bytes = getsectiondata(h, "__TEXT", "__cstring", &size);
                if (bytes) a.game_id = dtm::stagingBuild({reinterpret_cast<const char*>(bytes), size});
            }
            logLine("loader", "arm64 uuid=%s game=%s version=%s", key.UTF8String,
                    *a.game_id ? a.game_id : "unknown", *a.game_version ? a.game_version : "unknown");
            return;
        }
        p += cmd.cmdsize;
        left -= cmd.cmdsize;
    }
}
void setupApi() {
    auto& a = state().api;
    a.version = ML_API_VERSION;
    a.loader_version = DTM_LOADER_VERSION;
    for (uint32_t i = 0; i < _dyld_image_count(); ++i) {
        auto h = _dyld_get_image_header(i);
        if (h && h->filetype == MH_EXECUTE) { a.game = (uint8_t*)h; break; }
    }
    a.game_id = a.game_version = a.steam_branch = "";
    identify(a);
    a.Log = logLine;
    a.Subscribe = subscribe;
    a.Setting = setting;
    a.SetSetting = [](const char* id, const char* k, const char* v) -> int {
        if (v && strpbrk(v, "\r\n")) return 0;
        string value(v ? v : "");
        return config(id, k, value, true);
    };
    setupMacInput(a);
    a.KeyName = [](const char* id, const char* key, char* out, int n) {
        string value;
        if (!config(id, key, value, false)) value.clear();
        return copyText(dtm::keyName(value), out, n);
    };
    setupHud(a);
    a.FreeMouse = [](const char*, int) {};
    a.ImGui = [](MLImGui* out) -> int {
        if (!out) return 0;
        *out = {};
        return inFrame && state().bridge.imgui && state().bridge.imgui(out);
    };
    a.Controlled = [](uintptr_t) { return uintptr_t(0); };
    // A provider is selected once, before the first plugin binds.
    a.PlayerPos = [](uintptr_t site, double* out) {
        auto query = state().playerPos;
        if (!query || !site || !out) return 0;
        double xyz[3] = {NAN, NAN, NAN};
        if (!query(site, xyz)) return 0;
        for (auto v : xyz) if (!std::isfinite(v)) return 0;
        memcpy(out, xyz, sizeof xyz);
        return 1;
    };
    a.MachineName = [](uintptr_t, char* out, int n) { if (out && n>0) *out=0; return 0; };
    a.HookCall = [](const char* id, uint32_t site, uint32_t expected, void* fn, void** orig) {
        auto& s = state();
        if ((s.hot && !pthread_main_np()) || !id || s.initializing.empty() || s.initializing != id || !fn || !orig || !site || !expected) return 0;
        for (auto call : {&s.camera,&s.cab}) {
            if (call->site != site || call->expected != expected || !call->eventWrapper || call->eventWrapper == fn) continue;
            if (s.replacing) { logLine(id,"HookCall needs a restart"); return 0; }
            s.mods.at(modKey(id)).hooked = true;
            *orig = call->eventWrapper;
            call->eventWrapper = fn;
            return 1;
        }
        logLine(id, "HookCall refused: no matching shared provider call");
        return 0;
    };
    a.LuauFunction = [](const char*, const char*, const char*, int(*)(void*)) { return 0; };
    // Unknown authority: never grant single-player or host privileges.
    a.Session = [](int* player) { if (player) *player = -1; return 1; };
    a.Simulator = [](uintptr_t, uintptr_t) { return -1; };
}
bool connectEngine(NSString* path) {
    auto& s = state();
    auto& a = s.api;
    if (!path) {
        auto host = reinterpret_cast<decltype(&DTMHostV1)>(dlsym(RTLD_MAIN_ONLY, "DTMHostV1"));
        if (host) { if (auto b = host()) s.bridge = *b; }
        s.playerPos = reinterpret_cast<DTMPlayerPosFn>(dlsym(RTLD_MAIN_ONLY, "DTMHostPlayerPos"));
        s.fleet = DTMFleetQuery(reinterpret_cast<DTMFleetGetter>(dlsym(RTLD_MAIN_ONLY, "DTMHostFleet")));
        auto world = reinterpret_cast<decltype(&DTMHostWorld)>(dlsym(RTLD_MAIN_ONLY, "DTMHostWorld"));
        setupWorld(a, world ? world(1) : nullptr,s.extendedLuau);
        return true;
    }
    void* handle = dlopen(path.fileSystemRepresentation, RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!handle) { logLine("adapter", "%s", dlerror()); return false; }
    auto query = reinterpret_cast<decltype(&DTMAdapterQuery)>(dlsym(handle, "DTMAdapterQuery"));
    const auto* adapter = query ? query(1) : nullptr;
    if (!adapter || adapter->version != 1 || adapter->size < offsetof(DTMEngineAdapter, extraEvents) ||
        !adapter->executableUUID || s.uuid.empty() || s.uuid != adapter->executableUUID ||
        !adapter->start || (adapter->bridge.frame && !adapter->bridge.imgui)) {
        logLine("adapter", "rejected: missing API, invalid capabilities or executable UUID mismatch");
        return false;
    }
    auto fleet = adapter->fleet;
    if (fleet && (fleet->version != DTM_FLEET_VERSION || fleet->size < sizeof *fleet)) {
        logLine("adapter", "rejected: incompatible fleet API");
        return false;
    }
    s.bridge = adapter->bridge;
    s.fleet = fleet;
    s.playerPos = adapter->playerPos;
    if (adapter->controlled) a.Controlled = adapter->controlled;
    if (adapter->machineName) a.MachineName = adapter->machineName;
    if (adapter->session) a.Session = adapter->session;
    if (adapter->simulator) a.Simulator = adapter->simulator;
    if (adapter->freeMouse) a.FreeMouse = adapter->freeMouse;
    setupWorld(a, adapter->world,s.extendedLuau);
    if (adapter->size >= offsetof(DTMEngineAdapter, extraEvents) + sizeof adapter->extraEvents)
        s.events.extra = adapter->extraEvents;
    if (adapter->size >= sizeof *adapter) {
        if (s.events.extra & (1u << ML_CAMERA)) s.camera = adapter->cameraCall;
        if (s.events.extra & (1u << ML_CAB_SCREEN)) s.cab = adapter->cabCall;
        if (s.camera.site && s.camera.site == s.cab.site) {
            logLine("adapter", "rejected: ambiguous shared call IDs");
            return false;
        }
    }
    s.sink = {1, sizeof(DTMEngineSink), a.game_id, s.uuid.c_str(), DTMTick, DTMFrame, DTMWorldFlush,
              emit<ML_DRAW_ITEM>, emit<ML_TRAILER_ITEM>, trailerMask, emit<ML_PHYSICS_STEP>,
              emit<ML_MACHINE_PANEL>, emit<ML_CAB_SCREEN>, emit<ML_CAMERA>,
              [](int ev) -> void* { return ev == ML_CAMERA ? state().camera.eventWrapper :
                                           ev == ML_CAB_SCREEN ? state().cab.eventWrapper : nullptr; }};
    s.start = adapter->start;
    a.engine = s.bridge.tick && s.bridge.frame && s.playerPos && adapter->controlled && adapter->machineName;
    logLine("adapter", "connected for %s", s.uuid.c_str());
    return true;
}
using Init = int(*)();
void initialize(Mod& m, void* h, Init init) {
    auto& s = state();
    const auto camera = s.camera, cab = s.cab;
    s.initializing = m.id;
    m.image = h;
    m.subscriber.failures = 0;
    bool ok = false;
    try { ok = init() != 0; } catch (...) { logLine(m.id.c_str(), "exception in MLModInit"); }
    s.initializing.clear();
    m.loaded = ok;
    if (!ok) {
        s.events.rollback(m.subscriber); s.camera = camera; s.cab = cab;
        if (m.registeredLua && luauRetirement()) luauRetirement()(m.id.c_str());
    }
    logLine(m.id.c_str(), "%s", ok ? "initialized" : "initialization rejected");
}
void configurePlugins(bool reloadRequested) {
    auto& s=state();
    if (s.extendedLuau) logLine("loader", "extended Luau: %s",s.api.luau ? "provider ready" : "full VM provider unavailable");
    // Bind ownership during initialization even without hot reload. A failed
    // initializer must not leave new functions in future script environments.
    if (s.api.luau && s.api.LuauFunction) {
        s.registerLua=s.api.LuauFunction;
        s.api.LuauFunction=[](const char* mod,const char* lib,const char* name,int(*fn)(void*)) {
            auto& host=state();
            if (!pthread_main_np() || !mod || host.initializing.empty() || host.initializing!=mod ||
                modKey(mod)=="loader" || !lib || !*lib || !name || !*name || !fn) return 0;
            int result=host.registerLua(mod,lib,name,fn);
            if (result) host.mods.at(modKey(mod)).registeredLua=true;
            return result;
        };
    }
    if (!reloadRequested) return;
    if (!s.copies.open(s.root)) { logLine("loader","hot reload disabled: unsafe or inaccessible cache"); return; }
    s.hot=true;
    logLine("loader","developer hot reload enabled");
}
void pollReload() {
    auto& s=state();
    if (!s.hot || deliveryDepth || !NSThread.isMainThread || s.replacing) return;
    double now=dtm::nowMs();
    if (now<s.nextPoll) return;
    s.nextPoll=now+500;
    for (auto& [key,m]:s.mods) {
        if (!m.loaded || !m.image || m.blocked || !m.watch.ready(now)) continue;
        auto notify=[&s,id=m.id](const string& text) { logLine(id.c_str(),"%s",text.c_str()); s.api.Toast(text.c_str()); };
        if (m.hooked || (m.registeredLua && !luauRetirement())) {
            m.blocked=true;
            notify("Restart to load the new "+m.id+" ("+(m.hooked?"HookCall":"live Luau registrations")+")");
            continue;
        }
        std::unique_lock lock(s.dispatch,std::try_to_lock);
        if (!lock.owns_lock()) continue;
        auto path=s.copies.copy(m.watch);
        if (path.empty()) { m.watch.candidate.reset(); continue; }
        s.replacing=true;
        struct Reset { ~Reset(){state().replacing=false;} } reset;
        m.watch.accepted=m.watch.candidate;
        // Validate the replacement before asking the current plugin to stop.
        void* h=dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL|RTLD_FIRST);
        auto init=h ? reinterpret_cast<Init>(dlsym(h,"MLModInit")) : nullptr;
        if (!init) {
            logLine(key.c_str(),"replacement refused: %s",h?"missing MLModInit":dlerror());
            if (h) dlclose(h);
            notify("Kept previous "+m.id+"; rebuild failed");
            continue;
        }
        auto cleanup=reinterpret_cast<void(*)()>(dlsym(m.image,"MLUnload"));
        try { if (cleanup) cleanup(); }
        catch (...) {
            m.blocked=true; dlclose(h);
            notify("MLUnload failed; restart for "+m.id); continue;
        }
        s.events.rollback(m.subscriber);
        s.api.FreeMouse(m.id.c_str(),0);
        m.loaded=false;
        if (m.registeredLua) {
            // Deliberately keep this dlopen reference: existing scripts may
            // call their original closures for the rest of the session.
            luauRetirement()(m.id.c_str());
            m.registeredLua=false;
            logLine(key.c_str(),"retired Luau functions; kept previous image for existing scripts");
        } else {
            auto detach=reinterpret_cast<void(*)()>(dlsym(m.image,"DTMModDetachV1"));
            try { if (detach) detach(); }
            catch (...) {
                m.blocked=true; dlclose(h);
                notify("DllMain detach failed; restart for "+m.id); continue;
            }
            if (dlclose(m.image)) logLine(key.c_str(),"previous image retained: %s",dlerror());
        }
        initialize(m,h,init);
        if (!m.loaded) { m.blocked=true; notify("Initialization failed; restart for "+m.id); }
        else notify("Reloaded "+m.id+".dylib");
    }
}
void load(NSDictionary* spec, const fs::path& root) {
    auto& s = state();
    string id = [spec[@"id"] UTF8String];
    for (NSString* dep in spec[@"requires"]) {
        auto it = s.mods.find(dep.UTF8String);
        if (it == s.mods.end() || !it->second.loaded) {
            logLine(id.c_str(), "skipped: required mod %s did not initialize",dep.UTF8String);
            return;
        }
    }
    auto key = modKey(id);
    Mod& m = s.mods[key];
    m.settings.file = root / "mod_configs" / (id + ".ini");
    m.subscriber.name = s.mods.find(key)->first.c_str();
    for (int ev = 1; ev < ML_EVENT_COUNT; ++ev)
        if ([spec[@"events"] containsObject:@(dtm::eventNames[ev])]) m.subscriber.events |= 1u << ev;
    for (NSString* name in spec[@"order"]) {
        auto k = dtm::canonical(name.UTF8String);
        string help = [spec[@"help"][name] UTF8String] ?: "";
        for (char& c : help) if (c == '\n' || c == '\r') c = ' ';
        m.settings.order.push_back(k);
        m.settings.entries[k] = {name.UTF8String,[spec[@"defaults"][name] UTF8String],help};
    }
    if (!m.settings.order.empty() && !m.settings.refresh(true)) {
        logLine(id.c_str(), "skipped: cannot safely read or initialize settings");
        return;
    }
    m.id=id;
    if ([spec[@"dataOnly"] boolValue]) {
        m.loaded=true;
        logLine(id.c_str(), "data-only package (no native code)");
        return;
    }
    fs::path path([spec[@"path"] fileSystemRepresentation]);
    if (s.hot) {
        m.watch.source=path;
        m.watch.accepted=m.watch.candidate=dtm::revision(path);
        path=s.copies.copy(m.watch);
        if (path.empty()) { logLine(id.c_str(),"cannot snapshot plugin for hot reload"); return; }
    }
    void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!h) { logLine(id.c_str(), "%s", dlerror()); return; }
    auto init = reinterpret_cast<int(*)()>(dlsym(h, "MLModInit"));
    if (!init) { logLine(id.c_str(), "missing MLModInit"); return; }
    initialize(m,h,init);
}
} // namespace
extern "C" const char* DTMPluginRootV1() { return state().root.c_str(); }
extern "C" const char* DTMRunLogV1() {
    // The Windows mod reads the active scene from dirttown.log. On macOS each
    // launch writes a distinct run log. Never substitute another process's log.
    static thread_local string path;
    try {
        const char* home = getenv("HOME");
        if (!home) return nullptr;
        const auto suffix = "."+std::to_string(getpid())+".log";
        fs::path newest;
        for (const auto& account : fs::directory_iterator(fs::path(home)/"Library/Application Support/Dirt Town")) {
            auto id = account.path().filename().string();
            if (id.empty() || id.find_first_not_of("0123456789") != string::npos || account.is_symlink()) continue;
            auto logs = account.path()/"log";
            if (!fs::is_directory(logs) || fs::is_symlink(logs)) continue;
            for (const auto& e : fs::directory_iterator(logs)) {
                auto name = e.path().filename().string();
                if (name.rfind("run.",0) || name.size() < suffix.size() || name.compare(name.size()-suffix.size(),suffix.size(),suffix)) continue;
                if (!e.is_symlink() && e.is_regular_file() && (newest.empty() || e.last_write_time() > fs::last_write_time(newest))) newest = e.path();
            }
        }
        path = newest.string();
        return path.empty() ? nullptr : path.c_str();
    } catch (...) { return nullptr; }
}
extern "C" const MLApi* ModLoaderApi(int version) {
    auto& api = state().api;
    return version >= 1 && version <= api.version ? &api : nullptr;
}
const DTMFleetV1* DTMGetFleetApi(uint32_t version) {
    return version == DTM_FLEET_VERSION ? state().fleet : nullptr;
}
extern "C" int DTMReadStatsV1(DTMStatsV1* out) {
    if (!out) return 0;
    *out = dtm::timing().read(dtm::nowMs());
    return 1;
}
void DTMTick(uintptr_t site) {
    dtm::timing().tick(site,dtm::nowMs());
    emit<ML_TICK>(site);
}
void DTMFrame(uintptr_t site) {
    if (inFrame) return;
    inFrame = true;
    pollReload();
    dtm::timing().frame(dtm::nowMs());
    emit<ML_FRAME>(site);
    inFrame = false;
}
__attribute__((constructor)) static void start() {
    @autoreleasepool {
        const char* raw = getenv("DTM_PLAN");
        if (!raw) return;
        NSData* data = [NSData dataWithBytes:raw length:strlen(raw)];
        unsetenv("DTM_PLAN");
        unsetenv("DYLD_INSERT_LIBRARIES");
        NSDictionary* plan = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::vector<char> executable(size);
        std::error_code pathError;
        if (![plan isKindOfClass:NSDictionary.class] || _NSGetExecutablePath(executable.data(), &size) != 0 ||
            !fs::equivalent(executable.data(), [plan[@"game"] fileSystemRepresentation], pathError)) {
            fprintf(stderr, "DTM: launch plan does not match executable\n");
            return;
        }
        fs::path root([plan[@"root"] fileSystemRepresentation]);
        auto& s = state();
        s.root = root;
        s.log = root / "mods/modloader.log";
        std::error_code ec;
        fs::create_directories(root / "mod_configs", ec);
        if (ec) { logLine("loader", "cannot create mod_configs"); return; }
        dtm::Settings config;
        config.file=root/"mod_configs/mod_loader.ini";
        const bool valid=config.refresh();
        auto enabled=[&](const char* name){return valid && dtm::canonical(config.values[name])=="true";};
        s.extendedLuau=enabled("extended luau");
        setupApi();
        logLine("loader", "macOS v%s", s.api.loader_version);
        if (!connectEngine(plan[@"adapter"])) return;
        logLine("loader", "MLApi %d; engine=%d tick=%d frame=%d fleet=%s", ML_API_VERSION,
                s.api.engine, s.bridge.tick, s.bridge.frame, s.fleet ? "v1" : "unavailable");
        configurePlugins(enabled("modder mode") && enabled("hot reload"));
        for (NSDictionary* spec in plan[@"mods"]) load(spec, root);
        // Refresh the capability log after all mods have had a chance to bind.
        for (const auto& [id,mod] : s.mods) if (!mod.loaded) logLine(id.c_str(), "not active");
        if (s.start) s.start(&s.sink);
    }
}
