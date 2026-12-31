// Optional offline integration check: no game process or profile access.
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
extern "C" int dtm_build_pack(const char*,const char*,const char*,char*,size_t);
extern "C" int ml_build_pack(const char*,const char*,const char*,char*,size_t);
extern "C" void* ml_pack_read(const char*,size_t*);
extern "C" void ml_log(const char*,...) {}
int main(int argc,char** argv) {
    assert(argc==3);
    namespace fs=std::filesystem;
    auto root=fs::canonical(argv[2]);
    const auto cache=root/"cache",empty=root/"empty";
    assert(fs::create_directory(empty));
    auto read=[&](const char* pack) {
        char unused[1024]{};
        assert(!ml_build_pack(pack,empty.c_str(),cache.c_str(),unused,sizeof unused));
        size_t n=0;
        void* bytes=ml_pack_read("machines/dozer.toml",&n);
        assert(bytes && n);
        std::string text(static_cast<char*>(bytes),n);
        free(bytes);
        return text;
    };
    auto expected=read(argv[1]);
    while (!expected.empty() && expected.back()=='\n') expected.pop_back();
    expected+="\n\n# offline test\n";
    assert(!setenv("DTM_PLAN",R"({"root":".","overrides":{},"mods":[{"id":"probe","edits":[{"file":"machines/dozer.toml","append":"# offline test"}]}]})",1));
    char copy[1024]{};
    assert(dtm_build_pack(argv[1],empty.c_str(),cache.c_str(),copy,sizeof copy)==1);
    assert(!fs::equivalent(copy,argv[1]) && read(copy)==expected);
    puts("PASS: stock dozer text + site_edit round trip in a private pack");
}
