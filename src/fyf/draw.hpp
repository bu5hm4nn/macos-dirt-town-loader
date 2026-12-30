#pragma once
#include <CommonCrypto/CommonDigest.h>
#include <array>

// CF5E3BC2 draw-item preparation. The entry selects one of three leaf paths.
// The host cannot relocate the selector's PC-relative branches. Each selected
// path still has the original object and item and has not written the item.
// Use only the host's supported position-independent entries, not the selector.
namespace render::items {
using Leaf=void(*)(uintptr_t,uint8_t*);
inline std::array<void*,3> original{};
inline std::atomic<bool> ready{false};

template<size_t Path> void visit(uintptr_t object,uint8_t* item) {
    if (ready.load(std::memory_order_acquire) && active.load(std::memory_order_acquire) && object && item)
        events->drawItem(object,item);
    reinterpret_cast<Leaf>(original[Path])(object,item);
}
inline bool matches(const uint8_t* code,size_t length) {
    constexpr uint8_t digest[CC_SHA256_DIGEST_LENGTH]={
        0xc9,0xfc,0xc8,0xac,0x72,0xb8,0xb3,0x6c,0xfa,0x3d,0xa0,0x17,0xcc,0x72,0xd7,0xfc,
        0xa2,0x69,0xe6,0x91,0x5e,0x82,0x66,0xfd,0x0a,0x3b,0x41,0x20,0xc5,0xe0,0x17,0x53};
    uint8_t actual[CC_SHA256_DIGEST_LENGTH];
    return code && length>=72 && CC_SHA256(code,72,actual) && !std::memcmp(actual,digest,sizeof digest);
}
inline bool install(uintptr_t address,const uint8_t* snapshot,decltype(&ml_hook) bind) {
    constexpr size_t offsets[]={16,36,56};
    constexpr Leaf targets[]={visit<0>,visit<1>,visit<2>};
    // If a later binding fails, earlier paths still forward every call but
    // publish no events. Never attempt to install a second time on that image.
    for (size_t i=0;i<original.size();++i) {
        if (bind(address+offsets[i],snapshot+offsets[i],(void*)targets[i],&original[i]) || !original[i]) return false;
    }
    ready.store(true,std::memory_order_release);
    return true;
}
inline void configure(DTMEngineAdapter& adapter,uintptr_t base,uintptr_t start,uintptr_t end) {
    constexpr uintptr_t offset=0x2df2ac;
    auto address=base+offset;
    std::array<uint8_t,72> snapshot{};
    if (address<start || address>end || end-address<snapshot.size()) return;
    std::memcpy(snapshot.data(),reinterpret_cast<const void*>(address),snapshot.size());
    if (!matches(snapshot.data(),snapshot.size())) { ml_log("DTM: draw_item signature mismatch"); return; }
    if (install(address,snapshot.data(),ml_hook)) adapter.extraEvents |= 1u<<ML_DRAW_ITEM;
    ml_log("DTM: draw_item service registration=%d",int(ready.load()));
}
}
