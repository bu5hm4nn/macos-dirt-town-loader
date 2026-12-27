#pragma once
#define NOMINMAX
#include <windows.h>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <modloader.h>
#include <setting_parser.h>

namespace settings {
using namespace veil_settings;
namespace fs = std::filesystem;
constexpr char id[] = "rak_modsettings";
constexpr char toggle[] = "open settings";
constexpr size_t capacity = 512;

inline bool safe(const std::string& text) {
    return !text.empty() && text.size() < capacity && text == Trim(text) &&
        text.find('#') == text.npos && std::none_of(text.begin(), text.end(),
            [](unsigned char c) { return c < 32; });
}

inline bool numeric(const std::string& text, double& n) {
    auto end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, n);
    return result.ec == std::errc{} && result.ptr == end && std::isfinite(n);
}

struct Field {
    std::string name, help, fallback, kind, saved;
    char draft[capacity]{};
    double low = -DBL_MAX, high = DBL_MAX, step = 0;
    std::vector<std::string> options;

    enum Section { General, Tuning, Keybinds };
    Section section() const {
        if (kind == "key") return Keybinds;
        return kind == "number" || kind == "choice" ? Tuning : General;
    }

    void slide(double value) {
        if (step > 0) value = low + std::round((value-low)/step)*step;
        snprintf(draft,sizeof draft,"%.10g",std::clamp(value,low,high));
    }

    std::string error(const std::string& value, bool opener) const {
        if (!safe(value)) return "Enter a value without # or outer spaces.";
        if (!options.empty())
            return std::find(options.begin(), options.end(), value) != options.end() ? "" : "Choose a listed value.";
        if (kind == "key") {
            Hotkey h;
            if (!Parse(value,h) || (opener && !h.n)) return "Enter a valid shortcut.";
        } else if (kind == "number") {
            double n;
            if (!numeric(value,n) || n < low || n > high) return "Enter a number in range.";
        }
        return {};
    }

    bool read(const MLApi& api, const std::string& folder, std::string& value) const {
        char buf[capacity]{};
        int count = api.Setting(folder.c_str(),name.c_str(),buf,sizeof buf);
        if (count <= 0 || count >= int(sizeof buf) || count != int(strlen(buf))) return false;
        value = buf;
        return true;
    }

    std::string apply(const MLApi& api, const std::string& folder) {
        auto issue = error(draft,folder == id);
        if (!issue.empty()) return issue;
        std::string current;
        if (!read(api,folder,current) || current != saved) return "Value changed. Reopen the menu.";
        if (current == draft) return "No changes.";
        if (!api.SetSetting(folder.c_str(),name.c_str(),draft) ||
            !read(api,folder,current) || current != draft) return "Could not verify the save.";
        saved = current;
        return "Saved on this PC.";
    }
};

struct Mod {
    std::string folder, title;
    std::vector<Field> fields;
};

inline std::string scalar(const TVal* v) {
    if (!v) return {};
    if (v->k == TVal::Str) return v->s;
    if (v->k == TVal::Bool) return v->b ? "true" : "false";
    if (v->k == TVal::Int) return std::to_string(v->i);
    if (v->k != TVal::Float) return {};
    char text[48];
    snprintf(text,sizeof text,"%g",v->f);
    return text;
}

inline Mod manifest(const MLApi& api, const std::string& folder, const std::string& text) {
    TDoc doc;
    if (!ParseToml(text,doc) || scalar(Get(doc.root,"enabled")) == "false") return {};
    Mod mod{folder,GetS(doc.root,"name",folder),{}};
    for (const auto& row : doc.arrays["setting"]) {
        Field f;
        f.name = GetS(row,"name");
        f.fallback = scalar(Get(row,"default"));
        if (!safe(f.name) || f.name.find('=') != f.name.npos || f.name[0] == ';' || f.name[0] == '[' ||
            !safe(f.fallback) || !f.read(api,folder,f.saved)) continue;
        f.help = GetS(row,"help");
        f.kind = GetS(row,"control");
        Hotkey h;
        double n;
        if (f.kind.empty()) {
            if (f.fallback == "true" || f.fallback == "false") f.kind = "bool";
            else if (numeric(f.fallback,n)) f.kind = "number";
            else if (Parse(f.fallback,h)) f.kind = "key";
            else f.kind = "text";
        }
        if (f.kind == "bool") f.options = {"false","true"};
        else if (f.kind == "choice") {
            if (auto list = Get(row,"options"))
                for (auto& item : list->a) if (safe(scalar(&item))) f.options.push_back(scalar(&item));
            if (f.options.empty()) continue;
        } else if (f.kind == "number") {
            if (auto v = Get(row,"min"); v && !numeric(scalar(v),f.low)) continue;
            if (auto v = Get(row,"max"); v && !numeric(scalar(v),f.high)) continue;
            if (auto v = Get(row,"step"); v && (!numeric(scalar(v),f.step) || f.step <= 0)) continue;
        } else if (f.kind != "key" && f.kind != "text") continue;
        if (!f.error(f.fallback,folder == id).empty()) continue;
        strcpy_s(f.draft,f.saved.c_str());
        mod.fields.push_back(std::move(f));
    }
    return mod;
}

inline std::vector<Mod> discover(const MLApi& api, const fs::path& root) {
    std::vector<Mod> result;
    std::error_code ec;
    for (fs::directory_iterator it(root,ec), end; !ec && it != end; it.increment(ec)) {
        const auto path = it->path() / "mod.toml";
        const auto raw = it->path().filename().u8string();
        std::string folder(raw.begin(),raw.end());
        if (folder.empty() || folder.front() == '.' || folder.front() == '_' || Low(folder) == "mod_loader") continue;
        std::error_code err;
        const auto bytes = fs::file_size(path,err);
        if (err || bytes > 1024*1024) continue;
        std::string text(size_t(bytes),'\0');
        if (!std::ifstream(path,std::ios::binary).read(text.data(),bytes)) continue;
        auto m = manifest(api,folder,text);
        if (!m.fields.empty()) result.push_back(std::move(m));
    }
    std::sort(result.begin(),result.end(),[](const Mod& a,const Mod& b) { return a.title < b.title; });
    return result;
}
}  // namespace settings
