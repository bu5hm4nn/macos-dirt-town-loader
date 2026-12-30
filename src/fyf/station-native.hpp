#pragma once
#include "station.hpp"
#include "services.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>

namespace station {
// CF5E3BC2 only. The loader has already verified the full UUID. Also check the
// native catalog, site count, fee, refusal and (if requested) delivery entries.
inline Source resolve() {
    static_assert(sizeof(std::string)==24);
    Source s{};
    if (ml_game_build()!=0xCF5E3BC2u) return s;
    for (uint32_t i=0;i<_dyld_image_count();++i) {
        auto h=_dyld_get_image_header(i);
        if (!h || h->filetype!=MH_EXECUTE || h->magic!=MH_MAGIC_64 || h->cputype!=CPU_TYPE_ARM64) continue;
        uintptr_t base=uintptr_t(h);
        unsigned long bytes=0;
        auto text=getsectiondata(reinterpret_cast<const mach_header_64*>(h),"__TEXT","__text",&bytes);
        auto match=[&](uintptr_t offset,unsigned length,const char* expected) {
            uintptr_t address=base+offset;
            if (!text || address<uintptr_t(text) || address+length>uintptr_t(text)+bytes) return false;
            unsigned char hash[CC_SHA256_DIGEST_LENGTH];
            if (!CC_SHA256(reinterpret_cast<const void*>(address),length,hash)) return false;
            constexpr char hex[]="0123456789abcdef";
            for (size_t j=0;j<sizeof hash;++j)
                if (expected[2*j]!=hex[hash[j]>>4] || expected[2*j+1]!=hex[hash[j]&15]) return false;
            return true;
        };
        if (!match(0x3e39ec,212,"fecc70dfa1fd8d974472b16ca5a1339bc3aeb1b7901d2be513189696083a6b9c") ||
            !match(0x902ed8,64,"80793b7de7149cbf9a55f15e3cf9be22aeca956961d36d833c12d579331def32") ||
            !match(0x90ea40,116,"c0bd1fbfea2f2efae159b4ce516051faeba6a914568559671706fdc73aaeac69") ||
            !match(0x902470,64,"b6b2508f306f600dfe3d3b47e577cbb0e6c85ae47670fa5e3a810f98785d9fac")) break;
        s.catalog=reinterpret_cast<decltype(s.catalog)>(base+0x3e39ec);
        s.stockCount=34; // verified stock prefix before the game's mod rows
        s.count=reinterpret_cast<decltype(s.count)>(base+0x902ed8);
        s.fee=reinterpret_cast<decltype(s.fee)>(base+0x90ea40);
        s.refusal=reinterpret_cast<decltype(s.refusal)>(base+0x902470);
#ifdef DTM_STATION_ORDERS
        if (match(0x903354,276,"ae1a6af6c9e40f398dcd380939cfb93fb2b9751c0f958fe3048f33400acbab2e") &&
            match(0xb20274,64,"a4d15b316a9c692ccae8123176b8b570215de43eaec9d7ac471688f565b94dbe")) {
            s.rowOf=reinterpret_cast<decltype(s.rowOf)>(base+0x903354);
            s.owned=[](uintptr_t site,size_t slot) {
                // Offline only. The station records player+1; zero belongs
                // to the site. Never infer ownership from a display name.
                struct Owners {const uint8_t* bytes; size_t count,capacity;} owners{};
                std::memcpy(&owners,reinterpret_cast<const void*>(site+0x14e78),sizeof owners);
                return owners.bytes && slot<owners.count && owners.count<=4096 &&
                       owners.count<=owners.capacity && owners.bytes[slot]==1;
            };
            if (match(0x90933c,784,"aa0893f3bae7db0d503237e9cf23659e90806dbf973d96b8a04a411fad902d97"))
                s.nearby=reinterpret_cast<decltype(s.nearby)>(base+0x90933c);
            if (match(0x8e8448,80,"02fe6d5ec359b0d8a15a9da9eb2d0e6ca96ab76c364a8fc30a09b2341b41df5a") &&
                match(0xb0eee8,64,"e41f6ae5bdc9242b381c69d985c0cb11dd18869e1b6e92d590e1ce33b20e884f") &&
                match(0xb0f7f8,100,"238aa460c304f3f9ba41d8257f6890bde971c150993e7ff6ff065b318f6c9d6d")) {
                s.findMine=reinterpret_cast<decltype(s.findMine)>(base+0x8e8448);
                s.sendCheck=reinterpret_cast<decltype(s.sendCheck)>(base+0xb0eee8);
                s.send=reinterpret_cast<decltype(s.send)>(base+0xb0f7f8);
            }
        }
        if (match(0x911b00,388,"c0e7b26e7225941a0ee852fd6a2fb16f797dcab44ff193c097a8b0af4917badc"))
            s.station=reinterpret_cast<decltype(s.station)>(base+0x911b00);
        // Follow Your Feet v0.13.0, tests/headless/testkit.c, BUY (MIT).
        if (match(0x90e878,72,"a47b56ac3d36a1b6d9235a0bd3e22076523aa169d4b9de134860d2c4dff33994"))
            s.order=reinterpret_cast<decltype(s.order)>(base+0x90e878);
#endif
        break;
    }
    ml_log("DTM station: catalog=%d orders=%d nearby=%d station=%d returns=%d",int(s.catalog!=nullptr),int(s.order!=nullptr),
           int(s.nearby!=nullptr),int(s.station!=nullptr),int(s.send!=nullptr));
    return s;
}
}
