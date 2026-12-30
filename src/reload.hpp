#pragma once
#include <filesystem>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace dtm {
namespace fs = std::filesystem;
// Watch only the paths authorized at launch. Atomic replacement and same-size
// rebuilds must both be visible. Never follow a replacement symlink.
struct Revision {
    dev_t device;
    ino_t inode;
    off_t size;
    timespec modified;
    bool operator==(const Revision& r) const {
        return device==r.device && inode==r.inode && size==r.size &&
            modified.tv_sec==r.modified.tv_sec && modified.tv_nsec==r.modified.tv_nsec;
    }
};
inline std::optional<Revision> revision(const fs::path& path) {
    struct stat s{};
    if (lstat(path.c_str(),&s) || !S_ISREG(s.st_mode) || s.st_size<=0) return {};
    std::error_code ec;
    if (fs::canonical(path,ec)!=path || ec) return {};
    return Revision{s.st_dev,s.st_ino,s.st_size,s.st_mtimespec};
}
struct Watch {
    fs::path source;
    std::optional<Revision> accepted, candidate;
    double since=0;
    bool ready(double now) {
        auto current=revision(source);
        if (!current || current==accepted) { candidate.reset(); return false; }
        if (!(current==candidate)) { candidate=current; since=now; return false; }
        return now-since>=300;
    }
};
struct HotCopies {
    fs::path directory;
    unsigned serial=0;
    std::vector<fs::path> owned;
    bool open(const fs::path& root) {
        auto base=root/"mods";
        std::error_code ec;
        for (auto part:{".cache","hot"}) {
            base/=part;
            fs::create_directory(base,ec);
            if (ec || fs::canonical(base,ec)!=base || ec) return false;
        }
        auto pattern=(base/"run.XXXXXX").string();
        if (!mkdtemp(pattern.data())) return false;
        directory=pattern;
        return true;
    }
    fs::path copy(const Watch& watch) {
        if (directory.empty() || !watch.candidate || !(revision(watch.source)==watch.candidate)) return {};
        auto path=directory/(std::to_string(++serial)+"-"+watch.source.filename().string());
        std::error_code ec;
        if (!fs::copy_file(watch.source,path,fs::copy_options::none,ec)) return {};
        owned.push_back(path);
        if (!(revision(watch.source)==watch.candidate) || fs::file_size(path,ec)!=uintmax_t(watch.candidate->size) || ec) return {};
        return path;
    }
    ~HotCopies() {
        for (const auto& file:owned) unlink(file.c_str());
        if (!directory.empty()) rmdir(directory.c_str());
    }
};
}
