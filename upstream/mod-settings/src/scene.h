#pragma once
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <string_view>

namespace fleet {
// The menu simulates a site named 'start'. Check the tail only on site changes
// and during the first seconds of loading, when the log line can lag the tick.
enum class Scene { Unknown, Menu, Playing };

struct SiteName { char text[201]{}; };

inline Scene LastScene(std::string_view log, SiteName* site = nullptr) {
    const size_t line = log.rfind("\nsite '");
    if (line == log.npos) return Scene::Unknown;
    const auto entry = log.substr(line + 7);
    const auto name = entry.substr(0, entry.find('\n'));
    const size_t end = name.find("' loaded");
    if (end == name.npos) return Scene::Unknown;
    if (site) {
        *site = {};
        if (end < sizeof site->text) std::memcpy(site->text, name.data(), end);
    }
    return name.substr(0, end) == "start" ? Scene::Menu : Scene::Playing;
}

// A hotkey can be the first request for the scene long after loading.
// In that case search earlier blocks until we find the newest site line.
// Periodic callers that remember their scene keep the single tail read.
inline Scene ReadLogScene(bool history, SiteName* site = nullptr) {
    wchar_t path[MAX_PATH];
    const auto n = GetEnvironmentVariableW(L"APPDATA", path, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return Scene::Unknown;
    wcscat_s(path, L"\\Dirt Town\\dirttown.log");
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return Scene::Unknown;
    static char tail[65537];
    tail[0] = '\n';
    LARGE_INTEGER size{}, offset{};
    Scene found = Scene::Unknown;
    if (GetFileSizeEx(f, &size)) {
        while (size.QuadPart>0) {
            DWORD bytes = 0;
            offset.QuadPart = std::max<LONGLONG>(0,size.QuadPart-65536);
            const auto count = DWORD(size.QuadPart-offset.QuadPart);
            if (!SetFilePointerEx(f,offset,nullptr,FILE_BEGIN) ||
                !ReadFile(f,tail+1,count,&bytes,nullptr) || bytes!=count) break;
            const auto block = std::string_view(tail,bytes+1).substr(offset.QuadPart ? 1 : 0);
            if (block.find("\nsite '")!=block.npos) {
                found = LastScene(block, site);
                break;  // An incomplete load also supersedes the preceding site.
            }
            if (!history || !offset.QuadPart) break;
            // Keep a split marker and site name together on the next read.
            size.QuadPart = offset.QuadPart+512;
        }
    }
    CloseHandle(f);
    return found;
}

inline Scene ReadScene() { return ReadLogScene(false); }

}  // namespace fleet
