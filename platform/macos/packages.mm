#import "manifest.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <vector>
#include <zlib.h>

namespace {
namespace fs=std::filesystem;
std::string Lower(std::string s) {
    for (char& ch:s) ch=char(tolower(static_cast<unsigned char>(ch)));
    return s;
}
FILE* _wfopen(const char* path,const wchar_t*) { return fopen(path,"rb"); }
constexpr auto _fseeki64=fseeko;
constexpr auto _ftelli64=ftello;
bool inflateBounded(std::vector<uint8_t>& input,size_t n,std::string& out) {
    out.resize(n+1);
    z_stream z{};
    z.next_in=input.data(); z.avail_in=uInt(input.size());
    z.next_out=reinterpret_cast<Bytef*>(out.data()); z.avail_out=uInt(out.size());
    if (inflateInit2(&z,-MAX_WBITS)!=Z_OK) return false;
    bool ok=inflate(&z,Z_FINISH)==Z_STREAM_END && z.total_out==n && z.avail_in==0;
    inflateEnd(&z);
    out.resize(n);
    return ok;
}
#include "packages.inc"

NSDictionary* readArchive(const fs::path& path,const std::string& id) {
    Zip zip;
    if (!zip.Open(path)) throw std::runtime_error(zip.err);
    std::string prefix;
    bool found=false;
    for (auto& root:Roots(zip.e)) {
        std::string name=root.empty()?path.stem().string():fs::path(root).parent_path().filename().string();
        if (Lower(name)!=Lower(id)) continue;
        if (found) throw std::runtime_error("duplicate package ID inside ZIP");
        found=true; prefix=root;
    }
    if (!found) return @{};
    NSMutableDictionary* files=[NSMutableDictionary dictionary];
    NSMutableSet* names=[NSMutableSet set];
    uint64_t remaining=512ull<<20;
    for (auto& entry:zip.e) {
        if (!SafeName(entry.name)) throw std::runtime_error("unsafe ZIP path");
        if (!Lower(entry.name).starts_with(prefix) || Ends(entry.name,"/")) continue;
        auto rel=entry.name.substr(prefix.size());
        if (rel.starts_with("__MACOSX/") || rel.ends_with(".DS_Store")) continue;
        if (rel.empty() || !SafeName(rel) || std::count(rel.begin(),rel.end(),'/')>=16) throw std::runtime_error("invalid ZIP path");
        NSString* key=[NSString stringWithUTF8String:rel.c_str()];
        NSString* folded=key.precomposedStringWithCanonicalMapping.lowercaseString;
        if (!key || [names containsObject:folded]) throw std::runtime_error("non-UTF8 or duplicate ZIP path");
        [names addObject:folded];
        if (entry.usize>remaining || entry.usize>(256ull<<20) || entry.csize>(256ull<<20) || entry.local>fs::file_size(path))
            throw std::runtime_error("ZIP exceeds package limits");
        remaining-=entry.usize;
        std::string bytes,why;
        if (!zip.Read(entry,bytes,why)) throw std::runtime_error(why);
        files[key]=[NSData dataWithBytes:bytes.data() length:bytes.size()];
    }
    if (!files.count) throw std::runtime_error("empty ZIP package");
    return @{@"files":files};
}
}
NSDictionary<NSString*,id>* DTMReadArchive(NSString* path,NSString* identifier) {
    try { return readArchive(path.fileSystemRepresentation,identifier.UTF8String); }
    catch (const std::exception& e) {return @{@"error":[NSString stringWithUTF8String:e.what()] ?: @"invalid ZIP"};}
}
BOOL DTMOfficialFormat2(NSString* path) {
    std::string v;
    return TopKey(path.fileSystemRepresentation,"format",v) && v=="2";
}
