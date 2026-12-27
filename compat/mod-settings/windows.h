#pragma once
// Private source adapter for DrRak72's pinned Mod Settings v1.3.1 only.
// This is NOT a general windows.h. Only the exact operations used by this mod
// are supported. It never writes files on the mod's behalf or polls global input.
#include "dtm_windows_entry.hpp"
#include <cerrno>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <unistd.h>
#include "imgui.h"

using ATOM = unsigned short;
using LONGLONG = long long;
using HANDLE = FILE*;
struct LARGE_INTEGER { LONGLONG QuadPart; };
constexpr auto INVALID_HANDLE_VALUE = nullptr;
constexpr DWORD MAX_PATH = 4096;
enum { GENERIC_READ = 1, FILE_SHARE_READ = 2, FILE_SHARE_WRITE = 4, FILE_SHARE_DELETE = 8,
       OPEN_EXISTING = 3, FILE_ATTRIBUTE_NORMAL = 128, FILE_BEGIN = 0 };
enum { VK_MBUTTON=4, VK_XBUTTON1=5, VK_XBUTTON2=6, VK_BACK=8, VK_TAB=9, VK_RETURN=13,
       VK_PAUSE=19, VK_CAPITAL=20, VK_ESCAPE=27, VK_SPACE=32, VK_PRIOR, VK_NEXT, VK_END, VK_HOME,
       VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN, VK_INSERT=45, VK_DELETE=46, VK_NUMPAD0=96, VK_MULTIPLY=106,
       VK_ADD, VK_SUBTRACT=109, VK_DECIMAL, VK_DIVIDE, VK_F1=112, VK_SCROLL=145, VK_OEM_1=186,
       VK_OEM_PLUS, VK_OEM_COMMA, VK_OEM_MINUS, VK_OEM_PERIOD, VK_OEM_2, VK_OEM_3, VK_OEM_4=219,
       VK_OEM_5, VK_OEM_6, VK_OEM_7 };

template<size_t N> inline int strcpy_s(char (&out)[N], const char* text) {
    if (!text || strlen(text) >= N) { out[0] = 0; return ERANGE; }
    std::memmove(out,text,strlen(text)+1);
    return 0;
}
template<size_t N> inline int wcscat_s(wchar_t (&out)[N], const wchar_t* text) {
    if (wcslen(text)+wcslen(out) >= N) { out[0] = 0; return ERANGE; }
    std::wcscat(out,text); return 0;
}
inline int _stricmp(const char* a,const char* b) { return strcasecmp(a,b); }
namespace rak_mac {
inline bool escapeReserved = false;
inline bool escapeAtom(const wchar_t* s) { return s && !wcscmp(s,L"RakModSettings.CaptureEscape.v1"); }
inline DWORD copy(const std::wstring& text, wchar_t* out, DWORD n) {
    if (!out || text.size() >= n) return 0;
    std::wmemcpy(out,text.c_str(),text.size()+1);
    return static_cast<DWORD>(text.size());
}
}
inline ATOM AddAtomW(const wchar_t* s) { return rak_mac::escapeReserved = rak_mac::escapeAtom(s); }
inline ATOM FindAtomW(const wchar_t* s) { return rak_mac::escapeReserved && rak_mac::escapeAtom(s); }
inline ATOM DeleteAtom(ATOM a) { if (a == 1) rak_mac::escapeReserved = false; return 0; }
inline int GetAsyncKeyState(int key) {
    return key == VK_ESCAPE && ImGui::GetCurrentContext() && ImGui::IsKeyDown(ImGuiKey_Escape) ? 0x8000 : 0;
}
inline DWORD GetModuleFileNameW(void*, wchar_t* out, DWORD n) {
    // The mod uses only the parent directory to find mods/<id>/mod.toml.
    auto getRoot = reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMPluginRootV1"));
    if (!getRoot) return 0;
    try { return rak_mac::copy((std::filesystem::path(getRoot())/"Dirt Town").wstring(),out,n); }
    catch (...) { return 0; }
}
inline DWORD GetEnvironmentVariableW(const wchar_t* name,wchar_t* out,DWORD n) {
    return !wcscmp(name,L"APPDATA") ? rak_mac::copy(L"DTM",out,n) : 0;
}
inline HANDLE CreateFileW(const wchar_t* path,DWORD access,DWORD,void*,DWORD mode,DWORD,void*) {
    if (access != GENERIC_READ || mode != OPEN_EXISTING || wcscmp(path,L"DTM\\Dirt Town\\dirttown.log")) return nullptr;
    auto getLog = reinterpret_cast<const char*(*)()>(dlsym(RTLD_DEFAULT,"DTMRunLogV1"));
    const char* file = getLog ? getLog() : nullptr;
    return file && *file ? fopen(file,"rb") : nullptr;
}
inline bool GetFileSizeEx(HANDLE f, LARGE_INTEGER* n) {
    if (fseeko(f,0,SEEK_END)) return false;
    n->QuadPart = ftello(f); return n->QuadPart >= 0;
}
inline bool SetFilePointerEx(HANDLE f,LARGE_INTEGER offset,void*,DWORD origin) {
    return origin == FILE_BEGIN && !fseeko(f,offset.QuadPart,SEEK_SET);
}
inline bool ReadFile(HANDLE f,void* out,DWORD size,DWORD* count,void*) {
    *count = DWORD(fread(out,1,size,f)); return !ferror(f);
}
inline void CloseHandle(HANDLE f) { fclose(f); }
