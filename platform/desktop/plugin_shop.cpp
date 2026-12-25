#include "plugin_shop.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>

#include "../../src/core/sign.h"
#include "../../src/engine/assets.h"
#include "net.h"
#include "settings.h"

namespace fs = std::filesystem;

namespace vxe::shop {

static std::string u8(const fs::path& p) { const auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }
static std::string root() { const char* o = getenv("VXE_CATALOGUE"); return o ? o : "https://raw.githubusercontent.com/Konradek3055/Vexa/beta/"; }

std::string userPlugins() { return u8(engineFolder() / "plugins"); }

static void put(std::vector<Offer>& all, Offer&& o) {
    for (Offer& x : all) if (x.info["id"].str() == o.info["id"].str()) { if (plugins::compare(o.info["version"].str(), x.info["version"].str()) > 0) x = std::move(o); return; }
    all.push_back(std::move(o));
}

std::vector<Offer> here() {
    std::vector<Offer> all;
    for (const fs::path& f : {fs::path("examples/plugins"), engineFolder() / "plugins", userFolder() / "plugins"}) {
        std::error_code ec;
        for (const auto& d : fs::directory_iterator(f, ec)) {
            Offer o;
            if (!d.is_directory(ec) || d.path().extension() == ".part" || !plugins::look(u8(d.path()), o.info) || o.info["id"].str() != u8(d.path().filename())) continue;
            o.folder = u8(fs::absolute(d.path(), ec));
            for (auto it = fs::recursive_directory_iterator(d.path(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) if (it->is_regular_file(ec)) o.size += (double)it->file_size(ec);
            put(all, std::move(o));
        }
    }
    std::sort(all.begin(), all.end(), [](const Offer& a, const Offer& b) { return a.info["name"].str() < b.info["name"].str(); });
    return all;
}

std::string ask(std::vector<Offer>& all) {
    std::string s;
    if (std::string e = fetch(root() + "plugins/catalogue.json", s, 8 << 20); !e.empty()) return e;
    try {
        const Json j = Json::parse(s);
        if (j["format"].str() != "vexa-plugins") return "The catalogue cannot be read";
        for (const Json& p : j["plugins"].items()) {
            if (!plugins::check(p["info"]).empty()) continue;
            Offer* has = nullptr;
            for (Offer& x : all) if (x.info["id"].str() == p["info"]["id"].str()) has = &x;
            if (!has) { all.push_back({}); has = &all.back(); has->info = p["info"]; }
            has->online = p["info"]["version"].str();
            has->files = p["files"];
            has->from = p["from"].str();
            if (has->folder.empty()) for (auto& [n, f] : p["files"].fields()) has->size += f["size"].num();
        }
    } catch (std::exception&) { return "The catalogue cannot be read"; }
    std::sort(all.begin(), all.end(), [](const Offer& a, const Offer& b) { return a.info["name"].str() < b.info["name"].str(); });
    return "";
}

std::string download(const Offer& o) {
    if (o.online.empty() || !o.files.size()) return "This plugin is not in the catalogue";
    plugins::Package p;
    const fs::path part = engineFolder() / "plugins" / (o.info["id"].str() + ".new");
    std::string err;
    std::error_code ec;
    fs::remove_all(part, ec);
    for (auto& [n, f] : o.files.fields()) {
        std::string s, hex;
        if (!assets::safeName(n)) { err = "The catalogue cannot be read"; break; }
        if (err = fetch(root() + o.from + "/" + n, s); !err.empty()) break;
        for (unsigned char c : sign::sha256(s)) { hex += "0123456789abcdef"[c >> 4]; hex += "0123456789abcdef"[c & 15]; }
        if (hex != f["sha256"].str()) { err = "A downloaded file is not the one of the catalogue: " + n; break; }
        const fs::path to = part / fs::u8path(n);
        fs::create_directories(to.parent_path(), ec);
        std::ofstream w(to, std::ios::binary);
        w.write(s.data(), (std::streamsize)s.size());
        if (!w) { err = "Cannot write " + u8(to); break; }
    }
    if (err.empty()) err = plugins::read(u8(part), p);
    if (err.empty() && p.info["id"].str() != o.info["id"].str()) err = "The catalogue cannot be read";
    if (err.empty()) err = plugins::keep(p, userPlugins());
    fs::remove_all(part, ec);
    return err;
}

std::string withNeeds(const std::vector<Offer>& all, const Json& proj, const std::string& id, std::vector<const Offer*>& out) {
    std::string err;
    const std::function<void(const std::string&, int)> go = [&](const std::string& n, int depth) {
        if (depth > 16) { err = "These plugins need each other"; return; }
        for (const Offer* o : out) if (o->info["id"].str() == n) return;
        if (depth && proj["plugins"].has(n)) return;
        const auto o = std::find_if(all.begin(), all.end(), [&](const Offer& x) { return x.info["id"].str() == n; });
        if (o == all.end()) { err = depth ? "This plugin needs another one: " : "There is no such plugin: "; err += n; return; }
        for (const Json& r : o->info["requires"].items()) go(r.str(), depth + 1);
        out.push_back(&*o);
    };
    go(id, 0);
    return err;
}

}  // namespace vxe::shop
