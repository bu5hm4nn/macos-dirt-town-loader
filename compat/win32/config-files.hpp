#pragma once
// Private contracts needed by the original cfg::Fresh, Get and Key. Never
// use these helpers to follow links or to create/truncate the requested file.
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace cfg {
using ULONGLONG=unsigned long long;
inline ULONGLONG GetTickCount64() {return clock_gettime_nsec_np(CLOCK_MONOTONIC)/1000000;}
inline int _stricmp(const char* x,const char* y) {return strcasecmp(x,y);}
struct FILETIME {timespec modified; ino_t inode; off_t size;};
struct WIN32_FILE_ATTRIBUTE_DATA {FILETIME ftLastWriteTime;};
constexpr int GetFileExInfoStandard=0;
inline int CompareFileTime(const FILETIME* a,const FILETIME* b) {
    // Fresh only needs equality. Detect atomic replacements with identical mtimes.
    return a->inode!=b->inode || a->size!=b->size || a->modified.tv_sec!=b->modified.tv_sec ||
           a->modified.tv_nsec!=b->modified.tv_nsec;
}
inline bool realParent(const std::filesystem::path& path) {
    struct stat s{};
    return !lstat(path.parent_path().c_str(),&s) && S_ISDIR(s.st_mode);
}
inline bool GetFileAttributesExW(const char* path,int,WIN32_FILE_ATTRIBUTE_DATA* out) {
    struct stat s{};
    if (!realParent(path) || lstat(path,&s) || !S_ISREG(s.st_mode)) return false;
    out->ftLastWriteTime={s.st_mtimespec,s.st_ino,s.st_size};
    return true;
}
inline FILE* _wfopen(const char* path,const wchar_t* mode) {
    if (wcscmp(mode,L"rb") || !realParent(path)) {errno=EINVAL;return nullptr;}
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (fd<0) return nullptr;
    struct stat s{};
    if (!fstat(fd,&s) && S_ISREG(s.st_mode)) {
        if (FILE* f=fdopen(fd,"rb")) return f;
    }
    close(fd); errno=EINVAL; return nullptr;
}
}
