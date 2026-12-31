// The Windows reader consumes a 32-byte station row. Keep borrowed pointers
// inside one provider callback and return owned strings to the frame UI.
#include "../../src/fyf/station.hpp"
#include "../../src/fyf/services.hpp"
#include "../../upstream/DirtTownModLoader/src/kit_catalog.h"

namespace {
struct View { const station::Entry* rows; uint32_t count,stock; };
thread_local View view{};
std::vector<kit::SpawnerTrailer> trailers;
std::map<std::string,kit::SpawnerReplacement> replacements;
void quiet(const char*,...) {}
}
namespace kit {
const std::vector<SpawnerTrailer>& SpawnerTrailers() { return trailers; }
const SpawnerReplacement* FindSpawnerReplacement(const char* id) {
    auto found=replacements.find(id);
    return found==replacements.end()?nullptr:&found->second;
}
uint32_t bring::Catalog(const uint8_t** rows,uint32_t* stock) {
    *rows=reinterpret_cast<const uint8_t*>(view.rows);
    *stock=view.stock;
    return view.count;
}
namespace spawner {
namespace {
#include "spawner-tabs.inc"
}
}
}

namespace station {
void configureLabels(const std::string& labels) {
    replacements.clear();
    for (size_t start=0,end; (end=labels.find('\n',start))!=labels.npos; start=end+1) {
        auto row=labels.substr(start,end-start);
        auto a=row.find('\t');
        if (a==row.npos) continue;
        auto b=row.find('\t',a+1);
        if (b!=row.npos) replacements[row.substr(0,a)]={row.substr(b+1),row.substr(a+1,b-a-1)};
    }
}
void configureTrailers(const std::string& list) {
    trailers.clear();
    for (size_t i=0;i<list.size();) {
        size_t end=list.find(',',i);
        auto pair=list.substr(i,end-i);
        auto split=pair.find(':');
        if (split!=pair.npos && split) trailers.push_back({pair.substr(0,split),pair.substr(split+1)});
        if (end==list.npos) break;
        i=end+1;
    }
}
std::vector<Quote> catalog(const Source& source) {
    if (!source.catalog || !ml_site_now) return {};
    const auto list=source.catalog();
    if (!list.rows || !list.count || list.count>4096) return {};
    // Bound C strings before the upstream reader constructs std::strings.
    std::vector<Entry> rows(list.rows,list.rows+list.count);
    for (auto& row:rows) {
        if (!row.id || !row.title || strnlen(row.id,129)>128 || strnlen(row.title,241)>240) row={};
    }
    kit::spawner::StationCatalog snapshot;
    {
        struct Reset { ~Reset(){view={};} } reset;
        view={rows.data(),uint32_t(rows.size()),uint32_t(std::min(source.stockCount,rows.size()))};
        snapshot.Refresh(ml_site_now,quiet,true);
    }
    std::vector<Quote> result;
    for (const auto& row:snapshot.items) {
        if (row.cls=="forward_station" || row.cls=="walker" || row.cls.empty() ||
            row.cls.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")!=std::string::npos) continue;
        auto title=text(row.display,240);
        if (title.empty()) continue;
        Quote q{row.cls,title,{},uint16_t(row.type),0,-1,!row.mod.empty()};
        for (int tab=0;tab<3;++tab) {
            if (kit::spawner::OnSpawnerTab(row,tab,snapshot.items,false)) q.orderTab=tab;
            if (kit::spawner::OnSpawnerTab(row,tab,snapshot.items,true)) q.returnTab=tab;
        }
        result.push_back(std::move(q));
    }
    std::stable_partition(result.begin(),result.end(),[](const Quote& row){return row.mod;});
    return result;
}
}
