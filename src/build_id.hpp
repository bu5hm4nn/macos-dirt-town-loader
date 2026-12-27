#pragma once
#include <string_view>

namespace dtm {
// Match complete literals only in the main image's __TEXT,__cstring section.
// A build label never implies that the corresponding Windows engine ABI applies.
inline const char* stagingBuild(std::string_view strings) {
    const char* found = "";
    while (!strings.empty()) {
        auto end = strings.find('\0');
        if (end == strings.npos) break;
        auto value = strings.substr(0, end);
        strings.remove_prefix(end + 1);
        if (value.size() != 12) continue;
        for (auto id : {"b9b1e6c63227", "d92831bb5c11", "778e4f870e24", "c0b48cb517ec"}) {
            if (value != id) continue;
            if (*found && value != found) return "";
            found = id;
        }
    }
    return found;
}
} // namespace dtm
