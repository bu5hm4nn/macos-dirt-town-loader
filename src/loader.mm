#import <Foundation/Foundation.h>
#include "bridge.h"
#include "key_name.hpp"
#include <mach-o/dyld.h>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using std::string;
namespace {
struct Mod {
    fs::path ini;
    std::map<string,string> defaults;
    bool tick = false, frame = false;
};
struct State {
    fs::path log;
    std::mutex io;
    std::map<string,Mod> mods;
    string initializing;
    DTMBridge bridge{};
    const DTMFleetV1* fleet = nullptr;
    std::vector<DTMSiteCallback> ticks, frames;
    MLApi api{};
};
State& state() { static State s; return s; }
thread_local bool inFrame;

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

string trim(const string& s) {
    auto first = s.find_first_not_of(" \t\r");
    return first == string::npos ? "" : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

// Keep unknown lines and comments. Never replace an unreadable file.
bool config(const char* id, const char* key, string& value, bool write) {
    if (!id || !key) return false;
    std::lock_guard lock(state().io);
    auto it = state().mods.find(id);
    if (it == state().mods.end()) return false;
    const Mod& mod = it->second;
    auto def = mod.defaults.find(key);
    if (def == mod.defaults.end()) return false;
    if (!write) value = def->second;
    std::error_code ec;
    if (fs::is_symlink(fs::symlink_status(mod.ini, ec))) return false;
    std::ifstream input(mod.ini);
    if (!input && (fs::exists(mod.ini, ec) || ec)) return false;
    string line, text;
    bool found = false;
    while (std::getline(input, line)) {
        auto eq = line.find('=');
        if (eq != string::npos && trim(line.substr(0, eq)) == key) {
            found = true;
            if (write) line = string(key) + " = " + value;
            else value = trim(line.substr(eq + 1));
        }
        if (write) text += line + "\n";
    }
    if (input.bad()) return false;
    if (!write) return true;
    if (!found) text += string(key) + " = " + value + "\n";
    NSString* path = [NSString stringWithUTF8String:mod.ini.c_str()];
    return [[NSData dataWithBytes:text.data() length:text.size()] writeToFile:path atomically:YES];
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
    if (!fn || !id || s.initializing.empty() || s.initializing != id) return 0;
    const Mod& m = s.mods.at(id);
    auto cb = reinterpret_cast<DTMSiteCallback>(fn);
    constexpr size_t maxSubscribers = 32; // per event in both reference loaders
    if (event == ML_TICK && s.bridge.tick && m.tick && s.ticks.size() < maxSubscribers) s.ticks.push_back(cb);
    else if (event == ML_FRAME && s.bridge.frame && m.frame && s.frames.size() < maxSubscribers) s.frames.push_back(cb);
    else return 0;
    return 1;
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
            if ([key isEqualToString:@"CF5E3BC2-DA54-39D5-801C-3FD6C06C0FCB"]) {
                a.game_id = "8bc760ee0dcf";
                a.game_version = "0.2.0";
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
    a.loader_version = "0.1.0-mac";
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
    a.KeyPressed = a.KeyHeld = [](const char*, const char*) { return 0; };
    a.KeyName = [](const char* id, const char* key, char* out, int n) {
        string value;
        if (!config(id, key, value, false)) value.clear();
        return copyText(dtm::keyName(value), out, n);
    };
    a.Card = [](const MLCard*) {};
    a.Toast = [](const char* text) { logLine("toast", "%s", text ? text : ""); };
    a.FreeMouse = [](const char*, int) {};
    a.ImGui = [](MLImGui* out) -> int {
        if (!out) return 0;
        *out = {};
        return inFrame && state().bridge.imgui && state().bridge.imgui(out);
    };
    a.NoticeBottom = [] { return 0.f; };
    a.Controlled = [](uintptr_t) { return uintptr_t(0); };
    a.PlayerPos = [](uintptr_t, double*) { return 0; };
    a.MachineName = [](uintptr_t, char* out, int n) { if (out && n>0) *out=0; return 0; };
    a.HookCall = [](const char* id, uint32_t, uint32_t, void*, void** orig) {
        if (orig) *orig = nullptr;
        logLine(id, "HookCall unavailable on arm64");
        return 0;
    };
    a.LuauFunction = [](const char*, const char*, const char*, int(*)(void*)) { return 0; };
    // Unknown authority: never grant single-player or host privileges.
    a.Session = [](int* player) { if (player) *player = -1; return 1; };
    a.Simulator = [](uintptr_t, uintptr_t) { return -1; };
}
void load(NSDictionary* spec, const fs::path& root) {
    auto& s = state();
    string id = [spec[@"id"] UTF8String];
    Mod& m = s.mods[id];
    m.ini = root / "mod_configs" / (id + ".ini");
    m.tick = [spec[@"events"] containsObject:@"tick"];
    m.frame = [spec[@"events"] containsObject:@"frame"];
    for (NSString* key in spec[@"defaults"])
        m.defaults[key.UTF8String] = [spec[@"defaults"][key] UTF8String];
    void* h = dlopen([spec[@"path"] fileSystemRepresentation], RTLD_NOW | RTLD_LOCAL | RTLD_FIRST);
    if (!h) { logLine(id.c_str(), "%s", dlerror()); return; }
    auto init = reinterpret_cast<int(*)()>(dlsym(h, "MLModInit"));
    if (!init) { logLine(id.c_str(), "missing MLModInit"); return; }
    auto ticks = s.ticks.size(), frames = s.frames.size();
    s.initializing = id;
    bool ok = false;
    try { ok = init() != 0; } catch (...) { logLine(id.c_str(), "exception in MLModInit"); }
    s.initializing.clear();
    if (!ok) { s.ticks.resize(ticks); s.frames.resize(frames); }
    logLine(id.c_str(), "%s", ok ? "initialized" : "initialization rejected");
    // Keep images resident; unloading arbitrary native code is not safe.
}
} // namespace
extern "C" const MLApi* ModLoaderApi(int version) {
    auto& api = state().api;
    return version >= 1 && version <= api.version ? &api : nullptr;
}
const DTMFleetV1* DTMGetFleetApi(uint32_t version) {
    return version == DTM_FLEET_VERSION ? state().fleet : nullptr;
}
void DTMTick(uintptr_t site) { for (auto fn : state().ticks) fn(site); }
void DTMFrame(uintptr_t site) {
    if (inFrame) return;
    inFrame = true;
    for (auto fn : state().frames) fn(site);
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
        s.log = root / "mods/modloader.log";
        std::error_code ec;
        fs::create_directories(root / "mod_configs", ec);
        if (ec) { logLine("loader", "cannot create mod_configs"); return; }
        auto host = reinterpret_cast<const DTMBridge*(*)()>(dlsym(RTLD_MAIN_ONLY, "DTMHostV1"));
        if (host) { if (auto b = host()) s.bridge = *b; }
        setupApi();
        auto fleet = reinterpret_cast<DTMFleetGetter>(dlsym(RTLD_MAIN_ONLY, "DTMHostFleet"));
        s.fleet = DTMFleetQuery(fleet);
        logLine("loader", "MLApi %d; engine=0 tick=%d frame=%d fleet=%s", ML_API_VERSION,
                s.bridge.tick, s.bridge.frame, s.fleet ? "v1" : "unavailable");
        for (NSDictionary* spec in plan[@"mods"]) load(spec, root);
    }
}
