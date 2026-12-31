#pragma once
// The game owns its catalog and all accounting. Never cache
// a row pointer across calls, or change money, inventory or owner records.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace station {
struct Entry { const char* id; const char* title; uintptr_t metadata; uint64_t kind; };
static_assert(sizeof(Entry)==32 && offsetof(Entry,kind)==24);
struct List { const Entry* rows; size_t count; };
struct Source {
    List (*catalog)()=nullptr;
    int (*count)(uintptr_t)=nullptr;
    double (*fee)(uintptr_t,const std::string&)=nullptr;
    const char* (*refusal)(uintptr_t,const std::string&)=nullptr;
    int (*order)(uintptr_t,const std::string&,std::string*,bool)=nullptr;
    size_t stockCount=4096;
    const std::string* (*rowOf)(uintptr_t,size_t)=nullptr;
    bool (*owned)(uintptr_t,size_t)=nullptr;
    const char* (*nearby)(uintptr_t,size_t,size_t,float*,float*,float*)=nullptr;
    uintptr_t (*station)(uintptr_t,const double*,uintptr_t)=nullptr;
    const char* (*sendCheck)(uintptr_t,int,int)=nullptr;
    int (*send)(uintptr_t,int,std::string*)=nullptr;
};
inline Source source;
void configureLabels(const std::string& labels);
void configureTrailers(const std::string& list);
enum class Action { bring, station, sendBack, relocate };
struct Quote {
    std::string id,title,reason;
    uint16_t kind=0;
    double price=0;
    int vehicles=-1;
    bool mod=false;
    int orderTab=-1,returnTab=-1;
    bool matches(const Quote& other) const {
        return !id.empty() && id==other.id && title==other.title && kind==other.kind && mod==other.mod && orderTab==other.orderTab &&
               reason.empty() && other.reason.empty() && price==other.price && vehicles==other.vehicles;
    }
};
inline std::string text(const char* p,size_t limit) {
    if (!p) return {};
    size_t n=strnlen(p,limit+1);
    if (n>limit) return {};
    std::string s(p,n);
    for (auto& ch:s) if (static_cast<unsigned char>(ch)<32 || ch==127) ch=' ';
    return s;
}
std::vector<Quote> catalog(const Source& source);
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
    Action action=Action::station;
    bool accepts(uint64_t current,const char* id) const {
        return current && generation==current && id && expected.id==id && expected.reason.empty();
    }
    int deliver(const Source& source,uintptr_t site,uint64_t current,const char* id,std::string& status) {
        bool authorized=accepts(current,id);
        generation=0;
        if (!authorized || (action!=Action::bring && action!=Action::station) || !source.order || !site) {status="No confirmed delivery."; return -1;}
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
