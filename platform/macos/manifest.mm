#import "manifest.h"
#include "../../upstream/DirtTownModLoader/src/kit.h"
#include "../../upstream/DirtTownModLoader/src/mod_config.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace { NSString* stringValue(const std::string&); }
namespace kit {
namespace fs=std::filesystem;
namespace {
// This slice closes the upstream anonymous namespace before kit::Inspect.
#include "manifest.inc"

#include "edit.inc"
namespace mods { static bool GameHasMods() { return true; } }
static std::filesystem::path P(const std::string& path) { return path; }
static NSArray* readEdits(const TDoc& doc) {
    const auto name=GetS(doc.root,"name","mod");
    std::vector<Edit> edits;
    auto Log=[](const char* reason,const char*,const char* = nullptr) {
        throw std::invalid_argument(strstr(reason,"relative") ? "site_edit needs a relative path" : "invalid site_edit");
    };
#include "read-edits.inc"
    NSMutableArray* rows=[NSMutableArray arrayWithCapacity:ne];
    for (const auto& e:edits) {
        NSMutableDictionary* row=[@{@"file":stringValue(e.file)} mutableCopy];
        if (e.hasFind) row[@"find"]=stringValue(e.find);
        if (e.hasRep) row[@"replace"]=stringValue(e.rep);
        if (e.hasApp) row[@"append"]=stringValue(e.app);
        if (!e.spawnerDisplay.empty()) row[@"spawner_display"]=stringValue(e.spawnerDisplay);
        [rows addObject:row];
    }
    return rows;
}
static std::vector<cfg::Setting> settings(const TDoc& doc) {
    auto it=doc.arrays.find("setting");
    if (it==doc.arrays.end()) return {};
#include "declare-settings.inc"
    return st;
}
}

namespace {
using namespace kit;
NSString* stringValue(const std::string& value) {
    if (value.find('\0')!=value.npos) throw std::invalid_argument("NUL in manifest value");
    auto s=[[NSString alloc] initWithBytes:value.data() length:value.size() encoding:NSUTF8StringEncoding];
    if (!s) throw std::invalid_argument("invalid Unicode in manifest");
    return s;
}
NSArray* strings(const std::vector<std::string>& values) {
    NSMutableArray* list=[NSMutableArray array];
    for (const auto& value:values) [list addObject:stringValue(value)];
    return list;
}
void require(bool valid,const char* why) {if (!valid) throw std::invalid_argument(why);}
bool scalar(const TVal& v) {
    return v.k==TVal::Str || v.k==TVal::Bool || v.k==TVal::Int || (v.k==TVal::Float && std::isfinite(v.f));
}
void checkSetting(const TTable& row) {
    require(!GetS(row,"name").empty() && Has(row,"default"),"setting needs a name and default");
    for (const auto& [key,v]:row) {
        if (key=="name" || key=="help" || key=="control") require(v.k==TVal::Str,"invalid setting text");
        else if (key=="default" || key=="min" || key=="max" || key=="step") require(scalar(v),"invalid setting value");
        else if (key=="options") {
            require(v.k==TVal::Arr,"options must be an array");
            for (const auto& item:v.a) require(item.k==TVal::Str,"expected string option");
        } else throw std::invalid_argument("unsupported setting field");
    }
}
NSDictionary* inspect(NSString* input) {
    Manifest manifest;
    TDoc doc;
    std::vector<std::string> needs;
    std::string text(input.UTF8String,[input lengthOfBytesUsingEncoding:NSUTF8StringEncoding]);
    require(text.find('\0')==text.npos,"NUL in manifest");
    auto error=Inspect(manifest,doc,std::move(text),needs);
    if (doc.err.empty()) {
        auto enabled=Get(doc.root,"enabled");
        if (enabled && enabled->k==TVal::Bool && !enabled->b) return @{@"disabled":@YES};
    }
    if (!error.empty()) return @{@"error":stringValue(error)};
    NSMutableArray* events=[NSMutableArray array];
    for (const auto& [key,v]:doc.root) {
        if (key=="events") {
            require(v.k==TVal::Arr,"events must be an array");
            for (const auto& item:v.a) {
                require(item.k==TVal::Str && !item.s.empty(),"invalid event");
                [events addObject:stringValue(item.s)];
            }
        } else if (key=="name" || key=="description" || key=="version" || key=="author") {
            require(v.k==TVal::Str,"invalid manifest metadata");
            (void)stringValue(v.s);
        } else require(key=="game" || key=="requires" || key=="needs" || key=="enabled" || key=="loader", "unsupported manifest field");
    }
    require(!Has(doc.root,"game") || !manifest.games.empty(),"game list cannot be empty");
    require(!Has(doc.root,"loader") || !manifest.minLoader.empty(),"loader requirement cannot be empty");
    NSMutableArray* trailers=[NSMutableArray array];
    for (const auto& [table,rows]:doc.arrays) {
        if (table=="setting") { for (const auto& row:rows) checkSetting(row); continue; }
        if (table=="site_edit") continue;
        require(table=="spawner_trailer","unsupported manifest table");
        for (const auto& row:rows) {
            require(Has(row,"trailer"),"missing trailer id");
            NSMutableDictionary* pair=[NSMutableDictionary dictionary];
            for (const auto& [key,v]:row) {
                require((key=="trailer" || key=="combination") && v.k==TVal::Str && !v.s.empty() && v.s.size()<=128 &&
                        v.s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==v.s.npos,"invalid trailer id");
                pair[stringValue(key)]=stringValue(v.s);
            }
            [trailers addObject:pair];
        }
    }
    NSMutableArray* entries=[NSMutableArray array];
    for (const auto& row:settings(doc))
        [entries addObject:@{@"name":stringValue(row.name),@"default":stringValue(row.def),@"help":stringValue(row.help)}];
    return @{@"edits":readEdits(doc),@"events":events,@"settings":entries,@"trailers":trailers,@"games":strings(manifest.games),
             @"requires":strings(manifest.dependencies),@"needs":strings(needs),@"loader":stringValue(manifest.minLoader)};
}
}
NSDictionary<NSString*,id>* DTMInspectManifest(NSString* text) {
    try { return inspect(text); }
    catch (const std::exception& e) { return @{@"error":[NSString stringWithUTF8String:e.what()] ?: @"invalid manifest"}; }
}
BOOL DTMSkipDataPath(NSString* relative,BOOL topLevel) {
    return kit::Skipped(relative.UTF8String,topLevel);
}
