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
#define DLL_PROCESS_DETACH 0
static inline BOOL DisableThreadLibraryCalls(HINSTANCE) { return TRUE; }
static inline ULONGLONG GetTickCount64() {
    return clock_gettime_nsec_np(CLOCK_MONOTONIC) / 1000000ULL;
}
// Give the optional Windows cleanup export C linkage even if the source
// omits extern "C". Only the export attribute is translated here.
#ifndef __declspec
#define DTM_DECL_dllexport __attribute__((visibility("default")))
#define __declspec(attribute) DTM_DECL_##attribute
#endif
extern "C" __attribute__((visibility("default"))) void MLUnload(void);
extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID);
// Private companion export, called only when replacing an unpinned image.
extern "C" __attribute__((visibility("default"))) void DTMModDetachV1(void) {
    DllMain(nullptr, DLL_PROCESS_DETACH, nullptr);
}
ML_MAC_INIT {
    return DllMain(nullptr, DLL_PROCESS_ATTACH, nullptr);
}
