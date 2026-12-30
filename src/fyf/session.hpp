#pragma once
#include <cstdint>
#include <cstring>

namespace dtm {
// CF5E3BC2 only. Called exclusively on a host-supplied, live site; never
// read from a pointer supplied by a plugin. Do not infer multiplayer owners
// from player indices, compacted machine lists or the absence of a driver.
inline bool localSession(uintptr_t site) {
    if (!site) return false;
    auto bytes=reinterpret_cast<const unsigned char*>(site);
    int32_t player=-1;
    std::memcpy(&player,bytes+0x14bd4,sizeof player);
    return player==0 && !bytes[0x15260] && !bytes[0x14b00] && !bytes[0x15262];
}
}
