// Dirt Town Mod Loader 4.0.0, kit.cpp and mod_config.{h,cpp}.
// Copyright (c) 2026 veilednet. MIT license. See LICENSE.
// Standalone manifest and key readers. Limit array nesting in untrusted manifests.
#pragma once
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <windows.h>

namespace veil_settings {
struct TVal {
    enum Kind { None, Str, Int, Float, Bool, Arr } k = None;
    std::string s; long long i = 0; double f = 0; bool b = false; std::vector<TVal> a;
    double Num() const { return k == Int ? double(i) : f; }
};
using TTable = std::map<std::string, TVal>;
struct TDoc { TTable root; std::map<std::string, std::vector<TTable>> arrays; std::string err; };

struct TomlParser {
    const std::string& t; size_t p = 0; std::string err;
    explicit TomlParser(const std::string& s) : t(s) {}
    bool End() const { return p >= t.size(); }
    char C(size_t o = 0) const { return p + o < t.size() ? t[p + o] : '\0'; }
    bool Starts(const char* s) const { return t.compare(p, strlen(s), s) == 0; }
    void Ws() { while (!End() && (C() == ' ' || C() == '\t')) p++; }
    void WsNl() {                                         // whitespace, newlines and comments
        for (;;) {
            Ws();
            if (C() == '#') { while (!End() && C() != '\n') p++; }
            if (C() == '\n' || C() == '\r') { p++; continue; }
            break;
        }
    }
    void Fail(const char* m) { if (err.empty()) { size_t line = 1 + std::count(t.begin(), t.begin() + std::min(p, t.size()), '\n'); err = std::string(m) + " (line " + std::to_string(line) + ")"; } }
    static void Utf8(std::string& o, unsigned long cp) {
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
        else { o += char(0xF0 | (cp >> 18)); o += char(0x80 | ((cp >> 12) & 0x3F)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    }
    bool Escape(std::string& o) {                         // at the char after '\'
        char c = C(); p++;
        switch (c) {
        case 'b': o += '\b'; return true; case 't': o += '\t'; return true; case 'n': o += '\n'; return true;
        case 'f': o += '\f'; return true; case 'r': o += '\r'; return true; case '"': o += '"'; return true;
        case '\\': o += '\\'; return true; case 'e': o += '\x1b'; return true;
        case 'u': case 'U': {
            int n = c == 'u' ? 4 : 8; unsigned long cp = 0;
            for (int i = 0; i < n; i++, p++) {
                char h = C(); int v = isdigit((unsigned char)h) ? h - '0' : (h >= 'a' && h <= 'f') ? h - 'a' + 10 : (h >= 'A' && h <= 'F') ? h - 'A' + 10 : -1;
                if (v < 0) { Fail("bad \\u escape"); return false; }
                cp = cp * 16 + v;
            }
            Utf8(o, cp); return true;
        }
        }
        Fail("bad escape"); return false;
    }
    bool String(std::string& o) {
        if (Starts("\"\"\"")) {                          // multi-line basic
            p += 3; if (C() == '\n') p++;
            for (;;) {
                if (End()) { Fail("unterminated \"\"\" string"); return false; }
                if (Starts("\"\"\"")) {                  // up to two quotes may come right before the closing three
                    size_t q = 0; while (q < 5 && C(q) == '"') q++;
                    o.append(q - 3, '"'); p += q;
                    return true;
                }
                char c = C();
                if (c == '\\') {
                    size_t q = p + 1;                     // line-ending backslash: skip whitespace up to the next text
                    while (q < t.size() && (t[q] == ' ' || t[q] == '\t')) q++;
                    if (q < t.size() && t[q] == '\n') {
                        p = q;
                        while (!End() && (C() == ' ' || C() == '\t' || C() == '\n')) p++;
                        continue;
                    }
                    p++; if (!Escape(o)) return false; continue;
                }
                o += c; p++;
            }
        }
        if (Starts("'''")) {                              // multi-line literal
            p += 3; if (C() == '\n') p++;
            size_t e = t.find("'''", p);
            if (e == std::string::npos) { Fail("unterminated ''' string"); return false; }
            while (e + 3 < t.size() && t[e + 3] == '\'') e++;
            o = t.substr(p, e - p); p = e + 3; return true;
        }
        if (C() == '"') {
            p++;
            for (;;) {
                if (End() || C() == '\n') { Fail("unterminated string"); return false; }
                char c = C();
                if (c == '"') { p++; return true; }
                if (c == '\\') { p++; if (!Escape(o)) return false; continue; }
                o += c; p++;
            }
        }
        if (C() == '\'') {
            p++;
            size_t e = t.find('\'', p);
            if (e == std::string::npos || t.find('\n', p) < e) { Fail("unterminated string"); return false; }
            o = t.substr(p, e - p); p = e + 1; return true;
        }
        return false;
    }
    bool Value(TVal& v, int depthLeft = 32) {
        if (!depthLeft) { Fail("array nesting limit"); return false; }
        char c = C();
        if (c == '"' || c == '\'') { v.k = TVal::Str; return String(v.s); }
        if (c == '[') {
            p++; v.k = TVal::Arr;
            for (;;) {
                WsNl();
                if (C() == ']') { p++; return true; }
                TVal e; if (!Value(e, depthLeft - 1)) return false;
                v.a.push_back(std::move(e));
                WsNl();
                if (C() == ',') { p++; continue; }
                if (C() == ']') { p++; return true; }
                Fail("bad array"); return false;
            }
        }
        if (c == '{') {                                   // inline table: not used by mod.toml, skipped
            int depth = 0;
            do { if (C() == '{') depth++; else if (C() == '}') depth--; else if (C() == '"' || C() == '\'') { std::string s; if (!String(s)) return false; continue; } p++; } while (!End() && depth > 0);
            v.k = TVal::None; return true;
        }
        if (Starts("true")) { p += 4; v.k = TVal::Bool; v.b = true; return true; }
        if (Starts("false")) { p += 5; v.k = TVal::Bool; v.b = false; return true; }
        size_t s = p;
        while (!End() && (isalnum((unsigned char)C()) || strchr("+-._:", C()))) p++;
        std::string w = t.substr(s, p - s);
        w.erase(std::remove(w.begin(), w.end(), '_'), w.end());
        if (w.empty()) { Fail("missing value"); return false; }
        char* e = nullptr;
        if (w.size() > 2 && w[0] == '0' && (w[1] == 'x' || w[1] == 'o' || w[1] == 'b')) {
            v.k = TVal::Int; v.i = (long long)strtoull(w.c_str() + 2, &e, w[1] == 'x' ? 16 : w[1] == 'o' ? 8 : 2);
        } else if (w.find_first_of(".eE") != std::string::npos || w == "inf" || w == "nan" || w == "+inf" || w == "-inf") {
            v.k = TVal::Float; v.f = strtod(w.c_str(), &e);
        } else { v.k = TVal::Int; v.i = strtoll(w.c_str(), &e, 10); }
        if (!e || *e) { Fail("bad value"); return false; }
        return true;
    }
    bool Key(std::string& k) {
        Ws();
        k.clear();
        for (;;) {
            if (C() == '"' || C() == '\'') { std::string s; if (!String(s)) return false; k += s; }
            else { size_t s = p; while (!End() && (isalnum((unsigned char)C()) || C() == '_' || C() == '-')) p++; if (p == s) { Fail("bad key"); return false; } k += t.substr(s, p - s); }
            Ws();
            if (C() == '.') { p++; k += '.'; Ws(); continue; }
            return true;
        }
    }
    bool Parse(TDoc& d) {
        TTable* cur = &d.root;
        TTable ignored;
        for (;;) {
            WsNl();
            if (End()) break;
            if (Starts("[[")) {
                p += 2; std::string name; if (!Key(name)) break;
                if (!Starts("]]")) { Fail("bad [[table]]"); break; }
                p += 2;
                auto& v = d.arrays[name]; v.emplace_back(); cur = &v.back();
            } else if (C() == '[') {
                p++; std::string name; if (!Key(name)) break;
                if (C() != ']') { Fail("bad [table]"); break; }
                p++; ignored.clear(); cur = &ignored;   // plain tables: not used by mod.toml
            } else {
                std::string k; if (!Key(k)) break;
                if (C() != '=') { Fail("expected ="); break; }
                p++; Ws();
                TVal v; if (!Value(v)) break;
                (*cur)[k] = std::move(v);
            }
            Ws();
            if (C() == '#') while (!End() && C() != '\n') p++;
            if (!End() && C() != '\n') { Fail("junk after a value"); break; }
        }
        d.err = err;
        return err.empty();
    }
};

bool ParseToml(std::string text, TDoc& d) {
    size_t w = 0;                                        // CRLF -> LF, like Python's tomllib
    for (size_t r = 0; r < text.size(); r++) { if (text[r] == '\r' && r + 1 < text.size() && text[r + 1] == '\n') continue; text[w++] = text[r]; }
    text.resize(w);
    if (text.size() >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) text.erase(0, 3);
    TomlParser tp(text);
    return tp.Parse(d);
}
const TVal* Get(const TTable& t, const char* k) { auto it = t.find(k); return it == t.end() ? nullptr : &it->second; }
std::string GetS(const TTable& t, const char* k, const std::string& def = "") { auto v = Get(t, k); return v && v->k == TVal::Str ? v->s : def; }

enum : unsigned char { CTRL = 1, ALT = 2, SHIFT = 4 };
struct Hotkey {
    struct One { unsigned short vk; unsigned char mods; };
    int n = 0;                                            // 0 = off ("none")
    One k[4] = {};
};

std::string Trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::string Low(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

struct KeyName { const char* name; unsigned short vk; const char* chip; };
const KeyName kNames[] = {
    { "pageup", VK_PRIOR, "PgUp" }, { "pgup", VK_PRIOR, "PgUp" }, { "pagedown", VK_NEXT, "PgDn" }, { "pgdn", VK_NEXT, "PgDn" },
    { "pgdown", VK_NEXT, "PgDn" }, { "home", VK_HOME, "Home" }, { "end", VK_END, "End" }, { "insert", VK_INSERT, "Ins" },
    { "ins", VK_INSERT, "Ins" }, { "delete", VK_DELETE, "Del" }, { "del", VK_DELETE, "Del" }, { "up", VK_UP, "Up" },
    { "down", VK_DOWN, "Down" }, { "left", VK_LEFT, "Left" }, { "right", VK_RIGHT, "Right" }, { "space", VK_SPACE, "Space" },
    { "spacebar", VK_SPACE, "Space" }, { "tab", VK_TAB, "Tab" }, { "enter", VK_RETURN, "Enter" }, { "return", VK_RETURN, "Enter" },
    { "backspace", VK_BACK, "Bksp" }, { "capslock", VK_CAPITAL, "Caps" }, { "pause", VK_PAUSE, "Pause" },
    { "scrolllock", VK_SCROLL, "ScrLk" }, { "mouse3", VK_MBUTTON, "Mouse3" }, { "middlemouse", VK_MBUTTON, "Mouse3" },
    { "mouse4", VK_XBUTTON1, "Mouse4" }, { "mouse5", VK_XBUTTON2, "Mouse5" },
    { "numpadplus", VK_ADD, "Num+" }, { "numpadminus", VK_SUBTRACT, "Num-" }, { "numpadstar", VK_MULTIPLY, "Num*" },
    { "numpadslash", VK_DIVIDE, "Num/" }, { "numpaddot", VK_DECIMAL, "Num." },
    { ";", VK_OEM_1, ";" }, { "/", VK_OEM_2, "/" }, { "`", VK_OEM_3, "`" }, { "[", VK_OEM_4, "[" }, { "\\", VK_OEM_5, "\\" },
    { "]", VK_OEM_6, "]" }, { "'", VK_OEM_7, "'" }, { ",", VK_OEM_COMMA, "," }, { ".", VK_OEM_PERIOD, "." },
    { "-", VK_OEM_MINUS, "-" }, { "=", VK_OEM_PLUS, "=" },
};

// one key, spaces already gone: "alt+i", "pageup", "f10"; false when it is no key
bool ParseOne(const std::string& t, Hotkey::One& out) {
    out = {};
    std::string rest = t;
    for (;;) {                                            // Ctrl+ / Alt+ / Shift+ in front
        size_t p = rest.find('+');
        if (p == std::string::npos || p + 1 >= rest.size()) break;
        std::string m = rest.substr(0, p);
        if (m == "ctrl" || m == "control") out.mods |= CTRL;
        else if (m == "alt") out.mods |= ALT;
        else if (m == "shift") out.mods |= SHIFT;
        else return false;
        rest = rest.substr(p + 1);
    }
    for (const char* w : { "arrow" }) {                   // "Up arrow", "ArrowUp"
        size_t p = rest.find(w);
        if (p != std::string::npos && rest.size() > strlen(w)) rest.erase(p, strlen(w));
    }
    if (rest.size() == 1 && isalnum((unsigned char)rest[0])) { out.vk = (unsigned short)toupper((unsigned char)rest[0]); return true; }
    if (rest.size() >= 2 && rest[0] == 'f' && isdigit((unsigned char)rest[1])) {
        int f = atoi(rest.c_str() + 1);
        if (f >= 1 && f <= 24 && rest.find_first_not_of("0123456789", 1) == std::string::npos) { out.vk = (unsigned short)(VK_F1 + f - 1); return true; }
        return false;
    }
    for (const char* pre : { "numpad", "num" }) {
        size_t n = strlen(pre);
        if (rest.size() == n + 1 && !rest.compare(0, n, pre) && isdigit((unsigned char)rest[n])) { out.vk = (unsigned short)(VK_NUMPAD0 + rest[n] - '0'); return true; }
    }
    for (auto& k : kNames) if (rest == k.name) { out.vk = k.vk; return true; }
    return false;
}
// "Up or O", "Alt+I", "none"; false when some part is no key
bool Parse(const std::string& text, Hotkey& h) {
    h = {};
    std::string s = Low(Trim(text));
    if (s.empty()) return false;
    if (s == "none" || s == "off" || s == "nothing") return true;
    std::vector<std::string> parts;                       // split on the word "or"
    std::string cur, word;
    auto flushWord = [&]() {
        if (word == "or") { parts.push_back(cur); cur.clear(); }
        else cur += word;                                  // spaces inside a key name drop out: "page up" -> "pageup"
        word.clear();
    };
    for (char c : s) {
        if (c == ' ' || c == '\t') flushWord();
        else word += c;
    }
    flushWord();
    parts.push_back(cur);
    for (auto& p : parts) {
        if (p.empty()) return false;
        if (h.n >= 4) break;
        if (!ParseOne(p, h.k[h.n])) return false;
        h.n++;
    }
    return h.n > 0;
}
}  // namespace veil_settings
