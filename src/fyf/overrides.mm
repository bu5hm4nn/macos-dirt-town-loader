// Source host only. Keep the upstream pack builder unchanged. Its data input
// must never be its executable plugin directory, or the user's entire mods root.
#import <Foundation/Foundation.h>
#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unistd.h>

extern "C" int ml_build_pack(const char*,const char*,const char*,char*,size_t);
extern "C" void ml_log(const char*,...);
namespace {
namespace fs=std::filesystem;
struct Workspace {
    fs::path path;
    ~Workspace() {
        std::error_code ec;
        if (!path.empty()) fs::remove_all(path,ec);
    }
};
[[noreturn]] void reject(const char* reason) {
    ml_log("DTM: data launch refused: %s",reason);
    fprintf(stderr,"DTM: data launch refused: %s\n",reason);
    std::exit(2); // before any game or plugin initialization
}
}
extern "C" int dtm_build_pack(const char* pack,const char* mods,const char* cache,char* out,size_t n) {
    @autoreleasepool {
        const char* raw=getenv("DTM_PLAN");
        if (!raw) return ml_build_pack(pack,mods,cache,out,n);
        NSData* data=[NSData dataWithBytes:raw length:strlen(raw)];
        NSDictionary* plan=[NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (![plan isKindOfClass:NSDictionary.class]) reject("invalid plan");
        NSDictionary* files=plan[@"overrides"];
        if (![files isKindOfClass:NSDictionary.class]) reject("invalid data selection");
        if (!files.count) return ml_build_pack(pack,mods,cache,out,n);
        static Workspace work;
        try {
            auto parent=fs::canonical(fs::path(cache).parent_path());
            if (!work.path.empty() || !parent.is_absolute()) reject("invalid staging root");
            auto pattern=(parent/".data.XXXXXX").string();
            if (pattern.size()+32>=n || !mkdtemp(pattern.data())) reject("cannot create staging area");
            work.path=pattern;
            const auto stage=work.path/"input";
            const auto output=work.path/"cache";
            const auto root=fs::path([plan[@"root"] fileSystemRepresentation]);
            const auto canonical=fs::canonical(root);
            size_t stamp=0;
            for (NSString* relative in files) {
                NSString* source=files[relative];
                if (![source isKindOfClass:NSString.class]) reject("invalid source");
                fs::path rel(relative.fileSystemRepresentation), src(source.fileSystemRepresentation);
                auto local=src.lexically_relative(root/"mods");
                if (rel.empty() || rel.is_absolute() || local.empty() || *local.begin()==".." ||
                    !fs::is_regular_file(src) || fs::canonical(src)!=canonical/"mods"/local) reject("invalid override source");
                for (const auto& part:rel) if (part.empty() || part.native().front()=='.') reject("invalid data path");
                const auto dst=stage/"selected"/"override"/rel;
                stamp+=dst.native().size()+64;
                if (stamp>62000) reject("too many paths for the source host");
                fs::create_directories(dst.parent_path());
                if (!fs::copy_file(src,dst)) reject("cannot stage file");
            }
            int count=ml_build_pack(pack,stage.c_str(),output.c_str(),out,n);
            if (count!=int(files.count) || fs::path(out)!=output/"data.pack" || !fs::is_regular_file(out))
                reject("not all selected files were applied");
            fs::remove_all(stage);
            return count;
        } catch (const std::exception& e) { reject(e.what()); }
    }
}
