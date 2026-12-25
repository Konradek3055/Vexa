#include "plugins.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../core/sign.h"
#include "../core/zip.h"
#include "../engine/assets.h"
#include "../vx/vx.h"
#include "project.h"

namespace fs = std::filesystem;

namespace vxe::plugins {
namespace {
constexpr uint64_t MOST = 1024ull << 20;
constexpr size_t MANY = 5000;

std::string u8(const fs::path& p) { const auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }
bool slurp(const fs::path& p, std::string& out) { std::ifstream f(p, std::ios::binary); if (!f) return false; out.assign(std::istreambuf_iterator<char>(f), {}); return !f.bad(); }
bool write(const fs::path& p, const std::string& s) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f.write(s.data(), (std::streamsize)s.size());
    f.close();
    return !!f;
}
std::string mark(const std::string& s) { std::string o; for (unsigned char c : sign::sha256(s)) { o += "0123456789abcdef"[c >> 4]; o += "0123456789abcdef"[c & 15]; } return o; }
/** Line ends do not count as a change: git and editors turn them. */
std::string plain(std::string s) { s.erase(std::remove(s.begin(), s.end(), '\r'), s.end()); return s; }

bool idOk(const std::string& s) { return s.size() >= 2 && s.size() <= 40 && std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; }) && s[0] != '-'; }
/** Only what an engine reads: no programs, nothing hidden. */
bool fileOk(const std::string& n) {
    if (!assets::safeName(n) || n[0] == '.' || n.find("/.") != std::string::npos) return false;
    const std::string kind = project::assetKind(n), e = assets::ext(n);
    return kind == "model" || kind == "image" || kind == "sound" || kind == "sky" || kind == "look" || kind == "script" || e == "bin" || e == "mtl" || e == "txt" || e == "md" || e == "json";
}
bool isDoc(const std::string& n) { const std::string e = assets::ext(n); return e == "txt" || e == "md" || e == "json"; }
/** The names of files in materials, prefabs and components: "@/wood.jpg" is a file of the plugin. */
Json placed(const Json& j, const std::string& id) {
    if (j.isStr()) return j.str().rfind("@/", 0) == 0 ? Json("plugins/" + id + "/" + j.str().substr(2)) : j;
    if (j.isArr()) { Json a = Json::array(); for (const Json& x : j.items()) a.push(placed(x, id)); return a; }
    if (j.isObj()) { Json o = Json::object(); for (auto& [k, v] : j.fields()) o.set(k, placed(v, id)); return o; }
    return j;
}
const char* const SHARED[] = {"materials", "prefabs", "animators"};
}  // namespace

int compare(const std::string& a, const std::string& b) {
    std::istringstream x(a), y(b);
    for (int i = 0; i < 6; i++) {
        std::string p, q;
        std::getline(x, p, '.'); std::getline(y, q, '.');
        const long m = std::strtol(p.c_str(), nullptr, 10), n = std::strtol(q.c_str(), nullptr, 10);
        if (m != n) return m < n ? -1 : 1;
    }
    return 0;
}

std::string check(const Json& i) {
    if (!i.isObj()) return "plugin.json is not a description of a plugin";
    if (!idOk(i["id"].str())) return "plugin.json: \"id\" needs 2 to 40 small letters, digits, - or _";
    if (i["name"].str().empty() || i["version"].str().empty()) return "plugin.json: \"name\" and \"version\" are missing";
    if (i["scripts"].size() > 200 || i["components"].size() > 200) return "plugin.json: too many scripts or components";
    for (const Json& s : i["scripts"].items()) if (assets::ext(s.str()) != "vx" || s.str() == "main.vx" || !assets::safeName(s.str()) || s.str().find('/') != std::string::npos) return "plugin.json: a script cannot be called " + s.str();
    for (const Json& c : i["components"].items()) if (c["name"].str().empty()) return "plugin.json: a component has no name";
    for (const Json& r : i["requires"].items()) if (!idOk(r.str())) return "plugin.json: \"requires\" is a list of ids";
    return "";
}

bool look(const std::string& folder, Json& info) {
    std::string s;
    if (!slurp(fs::u8path(folder) / "plugin.json", s)) return false;
    try { info = Json::parse(s); } catch (std::exception&) { return false; }
    return check(info).empty();
}

std::string read(const std::string& path, Package& out) {
    out = {};
    std::string head;
    uint64_t all = 0;
    std::error_code ec;
    const auto take = [&](const std::string& n, std::string&& bytes) -> std::string {
        all += bytes.size();
        if (all > MOST || out.files.size() >= MANY) return "The plugin is too large";
        if (n == "plugin.json") head = std::move(bytes);
        else if (fileOk(n)) out.files[n] = std::move(bytes);
        else return "The plugin contains a file that does not belong into one: " + n;
        return "";
    };
    const fs::path p = fs::u8path(path);
    if (fs::is_directory(p, ec)) {
        for (auto it = fs::recursive_directory_iterator(p, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec) || it->is_symlink(ec)) continue;
            std::string s;
            if (!slurp(it->path(), s)) return "Cannot read " + u8(it->path());
            if (std::string e = take(u8(fs::relative(it->path(), p, ec)), std::move(s)); !e.empty()) return e;
        }
    } else {
        ZipReader z;
        if (!z.open(path)) return "This file is not a plugin";
        // a ZIP of the folder itself has everything one step deeper
        std::string in;
        for (const auto& e : z.entries()) if (e.name.size() >= 11 && !e.name.compare(e.name.size() - 11, 11, "plugin.json") && std::count(e.name.begin(), e.name.end(), '/') <= 1) { in = e.name.substr(0, e.name.size() - 11); break; }
        for (const auto& e : z.entries()) {
            if (e.name.empty() || e.name.back() == '/' || e.name.compare(0, in.size(), in)) continue;
            if (e.size > MOST) return "The plugin is too large";
            std::string s;
            if (!z.read(e, s)) return "The plugin is damaged: " + e.name;
            if (std::string err = take(e.name.substr(in.size()), std::move(s)); !err.empty()) return err;
        }
    }
    if (head.empty()) return "There is no plugin.json in it: this is not a plugin";
    try { out.info = Json::parse(head); } catch (std::exception& e) { return std::string("plugin.json: ") + e.what(); }
    if (std::string e = check(out.info); !e.empty()) return e;
    for (const Json& s : out.info["scripts"].items()) {
        const auto f = out.files.find("scripts/" + s.str());
        if (f == out.files.end()) return "The plugin lacks its script: " + s.str();
        if (std::string e = vx::VM::check(f->second); !e.empty()) return s.str() + ": " + e;
    }
    if (const auto l = out.files.find("library.json"); l != out.files.end()) try { Json::parse(l->second); } catch (std::exception& e) { return std::string("library.json: ") + e.what(); }
    return "";
}

std::string pack(const Package& p, const std::string& file) {
    std::ofstream f(fs::u8path(file), std::ios::binary | std::ios::trunc);
    if (!f) return "Cannot write " + file;
    ZipWriter z(f);
    z.add("plugin.json", p.info.dump(1), true);
    for (auto& [n, s] : p.files) { const std::string k = project::assetKind(n); z.add(n, s, k != "image" && k != "sound"); }
    z.finish();
    f.close();
    return !z.error.empty() ? z.error : f ? "" : "Writing failed: is the disk full?";
}

std::string keep(const Package& p, const std::string& folder) {
    const std::string id = p.info["id"].str();
    const fs::path to = fs::u8path(folder) / id, part = fs::u8path(folder) / (id + ".part");
    std::error_code ec;
    fs::remove_all(part, ec);
    bool good = write(part / "plugin.json", p.info.dump(1));
    for (auto& [n, s] : p.files) good = good && write(part / fs::u8path(n), s);
    if (!good) { fs::remove_all(part, ec); return "Cannot write " + u8(to) + ": is the disk full?"; }
    fs::remove_all(to, ec);
    fs::rename(part, to, ec);
    return ec ? "Cannot write " + u8(to) + ": " + ec.message() : "";
}

std::vector<std::string> usedBy(const Json& proj, const std::string& id) {
    std::vector<std::string> out;
    std::vector<std::string> classes;
    const Json& mine = proj["plugins"][id];
    for (const Json& c : mine["components"].items()) if (!c["class"].str().empty()) classes.push_back(c["class"].str());
    for (auto& [sn, s] : proj["scenes"].fields()) for (const Json& e : s["entities"].items()) {
        const std::string has = "," + e["script"].str() + ",";
        for (const std::string& c : classes) {
            const size_t at = has.find(c);
            if (at == std::string::npos || !strchr(", ", has[at - 1]) || !strchr(", ", has[at + c.size()])) continue;
            if (out.size() < 20) out.push_back(e["name"].str("?") + " (" + sn + ")");
            break;
        }
    }
    for (auto& [n, p] : proj["plugins"].fields()) for (const Json& r : p["requires"].items()) if (r.str() == id) out.push_back(p["name"].str(n));
    return out;
}

Result add(Json& proj, const std::string& projectPath, const Package& p) {
    Result r;
    const std::string id = p.info["id"].str();
    if (!proj["plugins"].isObj()) proj.set("plugins", Json::object());
    const Json had = proj["plugins"][id];
    const fs::path root = fs::u8path(projectPath).parent_path(), dir = root / "plugins" / id;
    if (projectPath.empty()) { r.error = "Save the project first: the files of the plugin are placed beside it"; return r; }
    for (const Json& n : p.info["requires"].items()) if (!proj["plugins"].has(n.str())) { r.error = "This plugin needs another one: " + n.str(); return r; }
    Json lib = Json::object();
    if (const auto l = p.files.find("library.json"); l != p.files.end()) lib = placed(Json::parse(l->second), id);
    // nothing of the project is overwritten by accident
    for (const Json& s : p.info["scripts"].items()) if (proj["scripts"].has(s.str()) && !had["scripts"].has(s.str())) { r.error = "The project already has a script of this name: " + s.str(); return r; }
    Json scripts = Json::object(), files = Json::object(), names = Json::object();
    for (const Json& s : p.info["scripts"].items()) {
        const std::string &n = s.str(), code = plain(p.files.at("scripts/" + n)), now = plain(proj["scripts"][n].str());
        if (proj["scripts"].has(n) && mark(now) != had["scripts"][n].str() && now != code) {
            write(dir / "changed" / (n + ".txt"), now);
            r.notes.push_back("Your changes to this script were saved separately: " + ("plugins/" + id) + "/changed/" + n + ".txt");
        }
        proj.ref("scripts").set(n, code);
        scripts.set(n, mark(code));
    }
    for (auto& [n, x] : had["scripts"].fields()) if (!scripts.has(n) && mark(plain(proj["scripts"][n].str())) == x.str()) proj.ref("scripts").remove(n);
    for (auto& [n, s] : p.files) {
        if (n.rfind("scripts/", 0) == 0 || n == "library.json" || n.rfind("tests/", 0) == 0) continue;
        if (!write(dir / fs::u8path(n), s)) { r.error = "Cannot write " + u8(dir / fs::u8path(n)); return r; }
        files.set(n, mark(s));
    }
    std::error_code ec;
    for (auto& [n, x] : had["files"].fields()) if (!files.has(n)) { std::string s; if (slurp(dir / fs::u8path(n), s) && mark(s) == x.str()) fs::remove(dir / fs::u8path(n), ec); }
    for (const char* k : SHARED) {
        if (!lib[k].isObj()) continue;
        if (!proj[k].isObj()) proj.set(k, Json::object());
        Json mine = Json::object();
        for (auto& [n, x] : lib[k].fields()) {
            const bool own = had["shared"][k].has(n);
            if (proj[k].has(n) && (!own || mark(proj[k][n].dump()) != had["shared"][k][n].str())) { if (own) mine.set(n, had["shared"][k][n]); else r.notes.push_back("Already in the project and left as it is: " + n); continue; }
            proj.ref(k).set(n, x);
            mine.set(n, mark(x.dump()));
        }
        names.set(k, mine);
    }
    Json rec = Json::object();
    for (const char* k : {"name", "version", "author", "license"}) rec.set(k, p.info[k]);
    if (p.info["requires"].size()) rec.set("requires", p.info["requires"]);
    rec.set("components", placed(p.info["components"].isArr() ? p.info["components"] : Json::array(), id));
    rec.set("scripts", scripts); rec.set("files", files); rec.set("shared", names);
    proj.ref("plugins").set(id, rec);
    return r;
}

Result remove(Json& proj, const std::string& projectPath, const std::string& id) {
    Result r;
    if (!idOk(id) || !proj["plugins"].has(id)) { r.error = "The project does not have this plugin"; return r; }
    const Json had = proj["plugins"][id];
    for (auto& [n, x] : had["scripts"].fields()) {
        if (!proj["scripts"].has(n)) continue;
        if (mark(plain(proj["scripts"][n].str())) == x.str()) proj.ref("scripts").remove(n);
        else r.notes.push_back("You have changed this script, it stays in the project: " + n);
    }
    for (const char* k : SHARED) for (auto& [n, x] : had["shared"][k].fields()) if (proj[k].has(n)) {
        if (mark(proj[k][n].dump()) == x.str()) proj.ref(k).remove(n); else r.notes.push_back("You have changed this, it stays in the project: " + n);
    }
    std::error_code ec;
    const fs::path dir = fs::u8path(projectPath).parent_path() / "plugins" / id;
    if (!projectPath.empty()) {
        for (auto& [n, x] : had["files"].fields()) {
            std::string s;
            if (!assets::safeName(n) || !slurp(dir / fs::u8path(n), s)) continue;
            if (mark(s) == x.str()) fs::remove(dir / fs::u8path(n), ec); else r.notes.push_back("You have changed this file, it stays: " + ("plugins/" + id) + "/" + n);
        }
        // empty folders go, the deepest first
        std::vector<fs::path> all;
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) if (it->is_directory(ec)) all.push_back(it->path());
        std::sort(all.rbegin(), all.rend());
        all.push_back(dir);
        for (const fs::path& d : all) if (std::error_code no; fs::is_empty(d, no) && !no) fs::remove(d, no);
    }
    proj.ref("plugins").remove(id);
    if (!proj["plugins"].size()) proj.remove("plugins");
    return r;
}

}  // namespace vxe::plugins
