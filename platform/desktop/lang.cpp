#include "lang.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "../../src/core/json.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace vxe {

namespace {

std::unordered_map<std::string, std::string> texts;              // English → the chosen language
std::unordered_map<std::string, std::string> labels, windows;    // what L() and W() made
std::string chosen, spoken;

/** The conversions of a format, in their order: a translation that has others could read what was never passed. */
std::string conversions(const std::string& s) {
    std::string r;
    for (size_t i = 0; i + 1 < s.size(); i++) {
        if (s[i] != '%') continue;
        if (s[i + 1] == '%') { i++; continue; }
        size_t j = i + 1;
        while (j < s.size() && std::string("-+#0123456789.*").find(s[j]) != std::string::npos) j++;
        while (j < s.size() && std::string("hlLzjt").find(s[j]) != std::string::npos) j++;
        if (j < s.size()) r += s.substr(i, j - i + 1) + "|";
        i = j;
    }
    return r;
}
Json file(const std::string& code) {
    std::ifstream f("examples/lang/" + code + ".json", std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    if (!f) return Json();
    try { return Json::parse(s.str()); } catch (std::exception&) { return Json(); }
}
std::string ofSystem() {
    if (!spoken.empty()) return spoken;
#ifdef _WIN32
    wchar_t w[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(w, LOCALE_NAME_MAX_LENGTH) > 2) return {(char)w[0], (char)w[1]};
#else
    for (const char* n : {"LC_ALL", "LC_MESSAGES", "LANG"}) if (const char* v = getenv(n); v && strlen(v) >= 2 && v[0] != 'C') return std::string(v, 2);
#endif
    return "en";
}

}  // namespace

const std::vector<Language>& languages() {
    static const std::vector<Language> all = [] {
        std::vector<Language> l = {{"en", "English"}};
        std::error_code ec;
        std::vector<std::string> codes;
        for (const auto& e : fs::directory_iterator("examples/lang", ec)) if (e.path().extension() == ".json") codes.push_back(e.path().stem().string());
        std::sort(codes.begin(), codes.end());
        for (const std::string& c : codes) if (const Json j = file(c); !j["name"].str().empty()) l.push_back({c, j["name"].str()});
        return l;
    }();
    return all;
}

void setLanguage(const std::string& code) {
    std::string want = code.empty() ? ofSystem() : code;
    bool there = false;
    for (const Language& l : languages()) there |= l.code == want;
    if (!there) want = "en";
    if (want == chosen) return;
    chosen = want;
    texts.clear(); labels.clear(); windows.clear();
    if (want == "en") return;
    const Json j = file(want);
    // a variant of another language has only what is different
    if (const std::string base = j["base"].str(); !base.empty()) { const Json b = file(base); for (auto& [en, t] : b["texts"].fields()) if (conversions(en) == conversions(t.str()) && t.str().find("##") == std::string::npos) texts[en] = t.str(); }
    for (auto& [en, t] : j["texts"].fields()) if (!t.str().empty() && conversions(en) == conversions(t.str()) && t.str().find("##") == std::string::npos) texts[en] = t.str();
}
const std::string& language() { if (chosen.empty()) chosen = "en"; return chosen; }
void systemLanguage(const std::string& code) { spoken = code.substr(0, 2); }

const char* T(const char* en) {
    if (!en || texts.empty()) return en;
    const auto it = texts.find(en);
    return it == texts.end() ? en : it->second.c_str();
}
const char* L(const char* en) {
    if (!en || texts.empty()) return en;
    if (const auto it = labels.find(en); it != labels.end()) return it->second.c_str();
    const std::string all = en;
    const size_t at = all.find("##");
    const auto it = texts.find(all.substr(0, at));
    // "Open##menu" and "Open" keep what tells them apart
    return (labels[all] = it == texts.end() ? all : it->second + "###" + all).c_str();
}
const char* W(const char* en) {
    if (!en || strstr(en, "##")) return en;
    if (const auto it = windows.find(en); it != windows.end()) return it->second.c_str();
    return (windows[en] = std::string(T(en)) + "###" + en).c_str();
}

}  // namespace vxe
