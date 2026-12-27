#pragma once
#include <cctype>
#include <map>
#include <sstream>
#include <string>

namespace dtm {
// Key labels follow veilednet v4.1.4 src/mod_config.cpp (MIT, upstream/LICENSE).
// Normalize key labels for display and the native input adapter.
inline std::string chip(std::string key) {
    static const std::map<std::string,std::string> labels = {
        {"pageup","PgUp"},{"pgup","PgUp"},{"pagedown","PgDn"},{"pgdn","PgDn"},{"pgdown","PgDn"},
        {"home","Home"},{"end","End"},{"insert","Ins"},{"ins","Ins"},{"delete","Del"},{"del","Del"},
        {"up","Up"},{"down","Down"},{"left","Left"},{"right","Right"},{"space","Space"},{"spacebar","Space"},
        {"tab","Tab"},{"enter","Enter"},{"return","Enter"},{"backspace","Bksp"},{"capslock","Caps"},
        {"pause","Pause"},{"scrolllock","ScrLk"},{"mouse3","Mouse3"},{"middlemouse","Mouse3"},
        {"mouse4","Mouse4"},{"mouse5","Mouse5"},{"numpadplus","Num+"},{"numpadminus","Num-"},
        {"numpadstar","Num*"},{"numpadslash","Num/"},{"numpaddot","Num."}
    };
    bool ctrl = false, alt = false, shift = false;
    for (auto pos = key.find('+'); pos != std::string::npos; pos = key.find('+')) {
        auto mod = key.substr(0, pos);
        if (mod == "control" || mod == "ctrl") ctrl = true;
        else if (mod == "alt") alt = true;
        else if (mod == "shift") shift = true;
        else return {};
        key.erase(0, pos + 1);
    }
    auto arrow = key.find("arrow");
    if (arrow != std::string::npos) key.erase(arrow, 5);
    std::string label;
    if (auto it = labels.find(key); it != labels.end()) label = it->second;
    else if (key.size() == 1 && (std::isalnum((unsigned char)key[0]) || std::string(";/`[\\]',.-=").find(key[0]) != std::string::npos))
        label = char(std::toupper((unsigned char)key[0]));
    else if (key.size() >= 2 && key[0] == 'f' && key.find_first_not_of("0123456789", 1) == std::string::npos) {
        auto n = std::strtol(key.c_str()+1, nullptr, 10);
        if (n >= 1 && n <= 24) label = "F" + std::to_string(n);
    } else if (!key.empty() && std::isdigit((unsigned char)key.back())) {
        auto prefix = key.substr(0, key.size()-1);
        if (prefix == "num" || prefix == "numpad") label = std::string("Num") + key.back();
    }
    if (label.empty()) return {};
    return std::string(ctrl ? "Ctrl+" : "") + (alt ? "Alt+" : "") + (shift ? "Shift+" : "") + label;
}
inline std::pair<std::string,std::string> bindings(std::string text) {
    for (char& c : text) c = char(std::tolower((unsigned char)c));
    std::istringstream input(text);
    std::string part, first, word;
    while (input >> word) {
        if (word != "or") { part += word; continue; }
        if (!first.empty() || (first = chip(part)).empty()) return {};
        part.clear();
    }
    auto last = chip(part);
    if (last.empty()) return {};
    if (first.empty()) return {last, {}};
    return {first, last};
}
inline std::string keyName(const std::string& text) { return bindings(text).first; }
} // namespace dtm
