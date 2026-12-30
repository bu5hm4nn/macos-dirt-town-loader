#pragma once
#include "adapter.h"
#include <string>

namespace dtm {
// This object is the stable callback owner across the lifetime of a selected
// manifest. Registration and replacement happen under the loader's reload gate.
struct Subscriber { uint32_t events=0; const char* name=nullptr; unsigned serial=0; };
namespace events {
void initialize(const MLApi& api,const DTMBridge& bridge,uint32_t extra);
const char* name(int event);
int add(Subscriber& owner,int event,void* fn);
void pin(Subscriber& owner);
bool rollback(Subscriber& owner);
int Copy(const std::string& value,char* out,int n);
void Tick(uintptr_t site);
void Frame(uintptr_t site);
void DrawItem(uintptr_t object,uint8_t* item);
void TrailerItem(uintptr_t trailer,uint8_t* item);
uint64_t TrailerMask(uintptr_t trailer,uint32_t body,uint64_t mask);
void PhysicsStep(uintptr_t physics);
void MachinePanel(uintptr_t captures);
void CabScreen(uint8_t* screen,void* a,void* b,int after);
void Camera(uintptr_t camera);
}
}
