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
        if (!match(0x3e39ec,64,"ba9c909e79f72914c56223cc1239a17fcaa179004bd2305b178e99495d880e14") ||
            !match(0x902ed8,64,"80793b7de7149cbf9a55f15e3cf9be22aeca956961d36d833c12d579331def32") ||
            !match(0x90ea40,116,"c0bd1fbfea2f2efae159b4ce516051faeba6a914568559671706fdc73aaeac69") ||
            !match(0x902470,64,"b6b2508f306f600dfe3d3b47e577cbb0e6c85ae47670fa5e3a810f98785d9fac")) break;
        s.catalog=reinterpret_cast<decltype(s.catalog)>(base+0x3e39ec);
        s.count=reinterpret_cast<decltype(s.count)>(base+0x902ed8);
        s.fee=reinterpret_cast<decltype(s.fee)>(base+0x90ea40);
        s.refusal=reinterpret_cast<decltype(s.refusal)>(base+0x902470);
#ifdef DTM_STATION_ORDERS
        // Follow Your Feet v0.13.0, tests/headless/testkit.c, BUY (MIT).
        if (match(0x90e878,72,"a47b56ac3d36a1b6d9235a0bd3e22076523aa169d4b9de134860d2c4dff33994"))
            s.order=reinterpret_cast<decltype(s.order)>(base+0x90e878);
#endif
        break;
    }
    ml_log("DTM station: catalog=%d orders=%d",int(s.catalog!=nullptr),int(s.order!=nullptr));
    return s;
}
}
