#pragma once
// Diagnostic only. The game owns its catalog and all accounting. Never cache
// a row pointer across calls, or change money, inventory or owner records.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace station {
struct Entry { const char* id; const char* title; uintptr_t metadata; uint16_t kind; };
static_assert(sizeof(Entry)==32 && offsetof(Entry,kind)==24);
struct List { const Entry* rows; size_t count; };
struct Source {
    List (*catalog)()=nullptr;
    int (*count)(uintptr_t)=nullptr;
    double (*fee)(uintptr_t,const std::string&)=nullptr;
    const char* (*refusal)(uintptr_t,const std::string&)=nullptr;
    int (*order)(uintptr_t,const std::string&,std::string*,bool)=nullptr;
};
inline Source source;
struct Quote {
    std::string id,title,reason;
    uint16_t kind=0;
    double price=0;
    int vehicles=-1;
    bool matches(const Quote& other) const {
        return !id.empty() && id==other.id && title==other.title && kind==other.kind &&
               reason.empty() && other.reason.empty() && price==other.price && vehicles==other.vehicles;
    }
};
inline bool eligible(uint16_t kind) {
    return kind==0x100 || kind==0x101 || kind==0x102 || kind==1;
}
inline std::string text(const char* p,size_t limit) {
    if (!p) return {};
    size_t n=strnlen(p,limit+1);
    if (n>limit) return {};
    std::string s(p,n);
    for (auto& ch:s) if (static_cast<unsigned char>(ch)<32 || ch==127) ch=' ';
    return s;
}
inline std::vector<Quote> catalog(const Source& source) {
    if (!source.catalog) return {};
    auto list=source.catalog();
    if (!list.rows || !list.count || list.count>4096) return {};
    std::vector<Quote> result;
    for (size_t i=0;i<list.count;++i) {
        auto& row=list.rows[i];
        if (!eligible(row.kind)) continue;
        auto id=text(row.id,128), title=text(row.title,240);
        if (id.empty() || title.empty() || id=="forward_station" || id=="walker") continue;
        if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")!=std::string::npos) continue;
        result.push_back({id,title,{},row.kind,0,-1});
    }
    return result;
}
inline Quote quote(const Source& source,uintptr_t site,const std::string& id) {
    Quote q;
    q.reason="Station unavailable.";
    if (!site || !source.count || !source.fee || !source.refusal || id.empty()) return q;
    auto rows=catalog(source);
    auto match=[&](const Quote& row){return row.id==id;};
    if (std::count_if(rows.begin(),rows.end(),match)!=1) { q.reason="Station list changed. Reopen the menu."; return q; }
    q=*std::find_if(rows.begin(),rows.end(),match);
    q.vehicles=source.count(site);
    if (q.vehicles<0 || q.vehicles>4096) {q.reason="Invalid station vehicle count."; return q;}
    if (auto refusal=source.refusal(site,q.id)) {
        q.reason=text(refusal,220);
        if (q.reason.empty()) q.reason="Delivery refused by the game.";
        return q;
    }
    q.price=source.fee(site,q.id);
    if (!std::isfinite(q.price) || q.price<0 || q.price>1e10) q.reason="Delivery fee unavailable.";
    return q;
}
// Capability exists only between a UI confirmation and its synchronous flush.
// A changed catalog, price or site invalidates it. Refusals also consume it.
struct Permit {
    Quote expected;
    uint64_t generation=0;
    bool accepts(uint64_t current,const char* id) const {
        return current && generation==current && id && expected.id==id && expected.reason.empty();
    }
    int deliver(const Source& source,uintptr_t site,uint64_t current,const char* id,std::string& status) {
        bool authorized=accepts(current,id);
        generation=0;
        if (!authorized || !source.order || !site) {status="No confirmed delivery."; return -1;}
        auto fresh=quote(source,site,id);
        if (!expected.matches(fresh)) {
            status=fresh.reason.empty()?"Price or catalog changed. Review the order again.":fresh.reason;
            return -1;
        }
        // Use the ordinary on-foot station order. The last flag is not a
        // destination toggle. A nonnegative result is a slot, including zero.
        int result=source.order(site,fresh.id,&status,false);
        if (result<0 && status.empty()) status="Game did not confirm delivery. Check the station.";
        return result;
    }
};
}
