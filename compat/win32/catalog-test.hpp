#pragma once
// Array overload used by the unmodified upstream tests/catalog.cpp only.
#include <cerrno>
#include <cstddef>
#include <cstring>
// Apple Clang cannot convert a variadic lambda to a function pointer.
inline void dtm_test_log(const char*,...) {}
template<size_t N> inline int strcpy_s(char (&out)[N],const char* in) {
    if (!in || std::strlen(in)>=N) {out[0]=0; return in ? ERANGE : EINVAL;}
    std::memcpy(out,in,std::strlen(in)+1);
    return 0;
}
