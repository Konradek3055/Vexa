// The list of projects at the start of the editor: which folders are not looked into, and which files are one and the same project.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace vxe::project {

/** Folders for work, backups and finished games: a project in them is not one of its own. "_name" and ".name" are how a user or a tool says so. */
inline bool aside(const std::string& folder) {
    if (folder.empty() || folder[0] == '.' || folder[0] == '_') return true;
    std::string n = folder;
    for (char& c : n) c = (char)std::tolower((unsigned char)c);
    return n == "build" || n == "content" || n == "engine";
}

struct Listed { std::string path, folder, name, uid; uint64_t size = 0; long long time = 0; };

/** Groups files that are the same project: one id, or one name and nothing else that differs. Newest first; the first of a group is the one to open. `same`: are the contents equal? */
inline std::vector<std::vector<size_t>> projectsOf(const std::vector<Listed>& l, const std::function<bool(const Listed&, const Listed&)>& same) {
    std::vector<size_t> order(l.size());
    for (size_t i = 0; i < l.size(); i++) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return l[a].time > l[b].time; });
    std::vector<std::vector<size_t>> out;
    for (size_t i : order) {
        const Listed& x = l[i];
        auto g = std::find_if(out.begin(), out.end(), [&](const std::vector<size_t>& have) {
            const Listed& y = l[have[0]];
            if (!x.uid.empty() && !y.uid.empty()) return x.uid == y.uid;
            return x.name == y.name && (x.folder == y.folder || (x.size == y.size && same(x, y)));
        });
        if (g == out.end()) out.push_back({i}); else g->push_back(i);
    }
    return out;
}

/** The version after this one: its last number one higher. "1.0" → "1.1", "2.3.9" → "2.3.10", "beta" → "beta 2". */
inline std::string nextVersion(const std::string& v) {
    size_t end = v.size();
    while (end > 0 && !std::isdigit((unsigned char)v[end - 1])) end--;
    if (!end) return v.empty() ? "1.0" : v + " 2";
    size_t from = end;
    while (from > 0 && std::isdigit((unsigned char)v[from - 1])) from--;
    std::string n = v.substr(from, end - from);
    size_t i = n.size();
    while (i > 0 && n[i - 1] == '9') n[--i] = '0';
    if (i) n[i - 1]++; else n.insert(n.begin(), '1');
    return v.substr(0, from) + n + v.substr(end);
}

}  // namespace vxe::project
