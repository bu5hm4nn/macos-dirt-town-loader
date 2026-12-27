#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace dtm {
inline std::string trim(const std::string& s) {
    auto first = s.find_first_not_of(" \t\r");
    return first == std::string::npos ? "" : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}
inline std::string canonical(const std::string& s) {
    std::string result;
    bool space = false;
    for (unsigned char c : s) {
        if (c == ' ' || c == '\t' || c == '_') { space = true; continue; }
        if (space && !result.empty()) result += ' ';
        space = false;
        result += char(c >= 'A' && c <= 'Z' ? c+32 : c);
    }
    return result;
}
struct Settings {
    using Clock = std::chrono::steady_clock;
    struct Entry { std::string name, fallback, help; };
    std::filesystem::path file;
    std::vector<std::string> order;
    std::map<std::string,Entry> entries;
    std::map<std::string,std::string> values;
    Clock::time_point next{};

    // Called with the loader I/O lock. A write always re-reads the latest file,
    // preserves unrelated text and invalidates the one-second polling cache.
    bool refresh(bool seed = false, const std::string& change = {}, const std::string& value = {}) {
        namespace fs = std::filesystem;
        auto now = Clock::now();
        if (!seed && change.empty() && now < next) return true;
        std::error_code ec;
        auto status = fs::symlink_status(file,ec);
        if (ec && ec != std::errc::no_such_file_or_directory) return false;
        if (fs::exists(status) && !fs::is_regular_file(status)) return false;
        if (fs::is_symlink(file.parent_path(),ec) || ec) return false;
        std::ifstream in(file);
        if (!in && fs::exists(status)) return false;
        std::map<std::string,std::string> parsed;
        std::string line, text;
        bool first = true, dirty = false;
        while (std::getline(in,line)) {
            size_t bom = first && line.rfind("\xef\xbb\xbf",0)==0 ? 3 : 0;
            first = false;
            auto eq = line.find('=');
            auto head = trim(line.substr(bom,eq-bom));
            if (eq != line.npos && !head.empty() && head.find_first_of("#;[") != 0) {
                auto key = canonical(head);
                auto hash = line.find('#',eq+1);
                parsed[key] = trim(line.substr(eq+1,hash-eq-1));
                if (!change.empty() && key == change) {
                    line = line.substr(0,eq+1) + " " + value + (hash == line.npos ? "" : " " + line.substr(hash));
                    parsed[key] = value;
                    dirty = true;
                }
            }
            if (seed || !change.empty()) text += line + "\n";
        }
        if (in.bad()) return false;
        for (const auto& key : order) {
            if (parsed.count(key) || (!seed && change != key)) continue;
            const auto& entry = entries.at(key);
            if (!entry.help.empty()) text += "# " + entry.help + "\n";
            parsed[key] = change == key ? value : entry.fallback;
            text += entry.name + " = " + parsed[key] + "\n";
            dirty = true;
        }
        if (dirty) {
            NSString* path = [NSString stringWithUTF8String:file.c_str()];
            if (![[NSData dataWithBytes:text.data() length:text.size()] writeToFile:path atomically:YES]) return false;
        }
        values.swap(parsed);
        next = now + std::chrono::seconds(1);
        return true;
    }
};
} // namespace dtm
