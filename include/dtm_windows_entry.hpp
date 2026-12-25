#pragma once
// Opt in via -include on the single translation unit defining DllMain.
// This is an entry-point adapter, not a Windows runtime or a valid HMODULE.
#include "modloader.h"
#include <time.h>
using DWORD = uint32_t;
using ULONGLONG = unsigned long long;
using HINSTANCE = void*;
using LPVOID = void*;
using BOOL = int;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define DLL_PROCESS_ATTACH 1
static inline BOOL DisableThreadLibraryCalls(HINSTANCE) { return TRUE; }
static inline ULONGLONG GetTickCount64() {
    return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000ULL;
}
extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID);
ML_MAC_INIT {
    return DllMain(nullptr, DLL_PROCESS_ATTACH, nullptr);
}
