// Source host only. Keep the upstream pack builder unchanged. Its data input
// must never be its executable plugin directory, or the user's entire mods root.
#import <Foundation/Foundation.h>
#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <fstream>
#include <map>
#include <set>
#include <vector>
#include <memory>
extern "C" void* ml_pack_read(const char*,size_t*);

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
#include "edit.inc"
std::string value(NSDictionary* row,NSString* key) {
    NSString* s=row[key];
    if (!s) return {};
    if (![s isKindOfClass:NSString.class] || strlen(s.UTF8String)!=[s lengthOfBytesUsingEncoding:NSUTF8StringEncoding]) reject("invalid edit value");
    return s.UTF8String;
}
size_t apply(const fs::path& dir,NSDictionary* files,NSArray* packages,size_t& stamp) {
    std::vector<Edit> edits;
    for (NSDictionary* pkg in packages) for (NSDictionary* row in pkg[@"edits"]) {
        Edit e{value(pkg,@"id"),value(row,@"file"),value(row,@"find"),value(row,@"replace"),value(row,@"append"),value(row,@"spawner_display"),
               row[@"find"]!=nil,row[@"replace"]!=nil,row[@"append"]!=nil};
        fs::path p(e.file);
        if (p.empty() || p.is_absolute() || e.file.size()>512 || edits.size()>=256) reject("invalid edit path or count");
        for (const auto& part:p) if (part.empty() || part.native().front()=='.') reject("invalid edit component");
        edits.push_back(std::move(e));
    }
    std::set<std::string> changed,broken;
    std::map<std::string,std::string> text;
    std::map<std::string,std::pair<std::string,std::string>> spawnerLabels;
    std::vector<std::string> order;
    size_t budget=64*1024*1024;
    auto base=[&](const std::string& rel,std::string& out) {
        const auto src=dir/rel;
        if (files[@(rel.c_str())]) {
            auto size=fs::file_size(src);
            if (size>budget) reject("edit base exceeds memory budget");
            out.resize(size);
            if (!std::ifstream(src,std::ios::binary).read(out.data(),size)) reject("cannot read staged edit base");
        } else {
            size_t size=0;
            std::unique_ptr<void,decltype(&free)> bytes(ml_pack_read(rel.c_str(),&size),free);
            if (!bytes) return false;
            if (size>budget) reject("edit base exceeds memory budget");
            out.assign(static_cast<const char*>(bytes.get()),size);
        }
        if (out.find('\0')!=out.npos) reject("cannot edit binary data");
        budget-=out.size();
        return true;
    };
    auto Log=ml_log;
#include "apply-edits.inc"
    size_t total=files.count;
    std::string labels;
    for (const auto& rel:order) if (changed.count(rel)) {
        auto dest=dir/rel;
        if (!files[@(rel.c_str())]) {
            stamp+=dest.native().size()+64;
            if (stamp>62000 || fs::exists(dest)) reject("too many edit paths or duplicate path");
            ++total;
        }
        fs::create_directories(dest.parent_path());
        std::ofstream file(dest,std::ios::binary|std::ios::trunc);
        file<<text.at(rel); file.close();
        if (!file) reject("could not stage edited text");
        ml_log("DTM: edited %s",rel.c_str());
        if (spawnerLabels.count(rel) && rel.size()>14 && rel.rfind("machines/",0)==0 && rel.compare(rel.size()-5,5,".toml")==0) {
            const auto& label=spawnerLabels.at(rel);
            if ((rel+label.first+label.second).find_first_of("\t\r\n")!=std::string::npos || label.first.size()>240) reject("invalid spawner label");
            labels+=rel.substr(9,rel.size()-14)+"\t"+label.second+"\t"+label.first+"\n";
        }
    }
    if (!labels.empty() && setenv("DTM_EDIT_LABELS",labels.c_str(),1)) reject("cannot pass edit labels");
    return total;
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
        unsetenv("DTM_EDIT_LABELS");
        bool editing=false;
        for (NSDictionary* pkg in plan[@"mods"]) if ([pkg[@"edits"] count]) editing=true;
        if (!files.count && !editing) return ml_build_pack(pack,mods,cache,out,n);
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
            size_t expected=files.count;
            if (editing) {
                // Initialize the host's public pack reader with no overrides before reading originals.
                auto empty=work.path/"empty";
                fs::create_directory(empty);
                if (ml_build_pack(pack,empty.c_str(),output.c_str(),out,n)!=0) reject("cannot open base pack");
                expected=apply(stage/"selected"/"override",files,plan[@"mods"],stamp);
                if (!expected) return 0;
            }
            int count=ml_build_pack(pack,stage.c_str(),output.c_str(),out,n);
            if (count!=int(expected) || fs::path(out)!=output/"data.pack" || !fs::is_regular_file(out))
                reject("not all selected files were applied");
            fs::remove_all(stage);
            return count;
        } catch (const std::exception& e) { reject(e.what()); }
    }
}
