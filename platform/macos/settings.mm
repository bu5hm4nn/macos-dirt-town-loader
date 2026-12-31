#import <Foundation/Foundation.h>
#include "../../src/settings.hpp"
#include "../../compat/win32/config-files.hpp"
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <sstream>

namespace fs=std::filesystem;
namespace cfg {
// Same translation-unit helpers as upstream, built once in keys.cpp.
std::string Trim(const std::string&);
std::string Low(std::string);
std::string NameKey(const std::string&);
bool Parse(const std::string&,Hotkey&);

// The dylib constructor may run before ordinary C++ static constructors. Put
// veilednet's file declarations and caches in a lazily constructed object.
struct Store {
    fs::path g_dir;
    LogFn Log=nullptr;
    Options options;
    std::shared_mutex files;
    std::mutex g_lock;
#define AcquireSRWLockExclusive(p) std::unique_lock scopedLock(*(p))
#define ReleaseSRWLockExclusive(p) scopedLock.unlock()
#include "settings.inc"
#undef ReleaseSRWLockExclusive
#undef AcquireSRWLockExclusive
};
static Store& store() { static Store s; return s; }
}

// Use the original ReadOptions for the launcher's one developer exception too.
extern "C" NSString* DTMTestMod(NSString* root) {
    cfg::Store reader;
    reader.ReadOptions(root.fileSystemRepresentation);
    return [NSString stringWithUTF8String:reader.options.testMod.c_str()] ?: @"";
}

namespace dtm {
namespace settings {
namespace {
// Mac-specific write path: preserve unrelated lines, BOM and inline comments,
// refuse non-regular inputs, and publish the result by atomic replacement.
bool update(cfg::Store& s,const cfg::Store::FileDef& file,const char* change,const char* value) {
    auto path=s.PathOf(file.file.c_str());
    std::string text;
    FILE* input=cfg::_wfopen(path.c_str(),L"rb");
    const bool existed=input!=nullptr;
    if (!existed && errno!=ENOENT) return false;
    auto wanted=change ? cfg::NameKey(change) : std::string{};
    bool replaced=false;
    if (input) {
        char* line=nullptr; size_t length=0;
        while ((line=fgetln(input,&length))) {
            std::string raw(line,length);
            auto eq=raw.find('=');
            if (change && eq!=raw.npos) {
                size_t bom=text.empty() && raw.rfind("\xef\xbb\xbf",0)==0 ? 3 : 0;
                auto name=cfg::Trim(raw.substr(bom,eq-bom));
                if (!name.empty() && name.find_first_of("#;[")!=0 && cfg::NameKey(name)==wanted) {
                    auto end=raw.find_first_of("#\r\n",eq+1);
                    auto tail=end==raw.npos ? std::string{} : raw.substr(end);
                    raw=raw.substr(0,eq+1)+" "+value+(tail.starts_with('#')?" ":"")+tail;
                    replaced=true;
                }
            }
            text+=raw;
        }
        bool bad=ferror(input)!=0;
        fclose(input);
        if (bad) return false;
    }
    std::map<std::string,std::string> have;
    if (!change && existed) s.ReadInto(path,have);
    char* buffer=nullptr; size_t size=0;
    FILE* lines=open_memstream(&buffer,&size);
    if (!lines) return false;
    if (!existed && !change) fprintf(lines,"# %s\n%s",file.title.c_str(),s.AnyKey(file)?s.kKeyHelp:"# Change a value and save.\n");
    for (const auto& entry:file.entries) {
        auto key=cfg::NameKey(entry.name);
        if (change ? (replaced || key!=wanted) : have.count(key)!=0) continue;
        s.WriteEntry(lines,entry,change ? value : entry.def.c_str());
    }
    bool bad=ferror(lines)!=0;
    if (fclose(lines) || bad) {free(buffer);return false;}
    if (size) text.append(buffer,size);
    free(buffer);
    if (!size && !replaced) return true;
    if (!cfg::realParent(path)) return false;
    NSString* destination=[NSString stringWithUTF8String:path.c_str()];
    if (!destination || ![[NSData dataWithBytes:text.data() length:text.size()] writeToFile:destination atomically:YES]) return false;
    s.g_cache.erase(cfg::Low(file.file));
    return true;
}
}
Options initialize(const fs::path& root,cfg::LogFn log) {
    auto& s=cfg::store();
    s.Log=log;
    s.g_dir=root/"mod_configs";
    s.ReadOptions(root);
    const auto hot=cfg::Low(s.Get("mod_loader","hot reload"));
    return {s.options.luau,s.options.developer && (hot=="true" || hot=="1" || hot=="yes" || hot=="on"),s.options.spawner,s.options.developer};
}
bool declare(const std::string& id,const std::vector<cfg::Setting>& definitions) {
    if (definitions.empty()) return true;
    auto& s=cfg::store();
    std::unique_lock lock(s.files);
    if (s.Def(id.c_str())) return false;
    s.Declare(id.c_str(),id.c_str(),definitions);
    const auto* file=s.Def(id.c_str());
    if (file && file->entries.size()==definitions.size() && update(s,*file,nullptr,nullptr)) return true;
    if (file) s.g_files.pop_back(); // this call appended it; no partially registered defaults
    return false;
}
std::string get(const char* id,const char* key) {
    if (!id || !key) return {};
    auto& s=cfg::store();
    std::shared_lock lock(s.files);
    const auto* d=s.Def(id);
    return d && s.DefEntry(id,key) ? s.Get(d->file.c_str(),key) : std::string{};
}
cfg::Hotkey hotkeys(const char* id,const char* key) {
    if (!id || !key) return {};
    auto& s=cfg::store();
    std::shared_lock lock(s.files);
    const auto* d=s.Def(id);
    return d && s.DefEntry(id,key) ? s.Key(d->file.c_str(),key) : cfg::Hotkey{};
}
bool set(const char* id,const char* key,const char* value) {
    if (!id || !key || (value && strpbrk(value,"\r\n")) || !strcasecmp(id,"mod_loader")) return false;
    auto& s=cfg::store();
    std::unique_lock lock(s.files);
    const auto* d=s.Def(id);
    return d && s.DefEntry(id,key) && update(s,*d,key,value ? value : "");
}
}
}
