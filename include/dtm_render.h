#pragma once
#include <stdint.h>
// Native call signatures for the CF5E3BC2 Mac build only. These are not
// the Win64 call signatures. Ordinary mods should use ML_CAMERA/ML_CAB_SCREEN.
#define DTM_MAC_CAMERA_SITE 0x673888u
#define DTM_MAC_CAMERA_TARGET 0x64fe18u
#define DTM_MAC_CAB_SITE 0x695808u
#define DTM_MAC_CAB_TARGET 0xc511d4u
typedef uintptr_t (*DTMCameraUpdate)(uintptr_t site, uintptr_t input, uintptr_t view,
                                     uintptr_t camera, uintptr_t mode, uint32_t flags, float delta);
typedef void (*DTMCabDraw)(uint8_t* screen, void* renderer, void* site);
