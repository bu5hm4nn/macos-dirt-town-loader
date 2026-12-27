#pragma once
// Minimal host imports for the MIT Follow Your Feet v0.13.0 loader. These are
// private to the adapter; code mods include the Windows SDK, not this file.
#include <cstddef>
#include <cstdint>
extern "C" {
uint32_t ml_game_build();
void ml_log(const char*, ...);
void ml_on_site_step(void (*)(uintptr_t));
void ml_on_frame(void (*)());
uintptr_t* ml_machines(uintptr_t, size_t*);
uintptr_t ml_controlled(uintptr_t);
void ml_pose(uintptr_t, double[3]);
void ml_forward(uintptr_t, float[3]);
int ml_is_walker(uintptr_t);
float ml_ground(uintptr_t, float, float);
int ml_to_screen(const double[3], float[2]);
void ml_free_mouse();
// v0.13.0 src/loader.h: the step owner resets age, EndFramePre increments it.
extern int ml_site_age;
extern uintptr_t ml_site_now;
extern float ml_disp_h;
}
struct ImGuiContext;
struct ImFont;
namespace ImGui {
const char* GetVersion();
ImGuiContext* GetCurrentContext();
ImFont* GetFont();
void GetAllocatorFunctions(void* (**alloc)(size_t,void*), void (**release)(void*,void*), void** user);
}
