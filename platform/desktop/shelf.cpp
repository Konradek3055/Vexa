#include "shelf.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <chrono>
#include <future>

#include "../../src/core/sign.h"
#include "../../src/engine/assets.h"
#include "net.h"
#include "settings.h"

namespace fs = std::filesystem;

namespace vxe::shelf {

static std::string u8(const fs::path& p) { const auto s = p.generic_u8string(); return std::string(s.begin(), s.end()); }

const std::vector<Item>& items() {
    static const std::vector<Item> all = [] {
        std::vector<Item> l;
        std::ifstream f("examples/library/index.json", std::ios::binary);
        const std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        try {
            const Json j = Json::parse(s);
            for (const Json& e : j["items"].items()) {
                Item i{e["id"].str(), e["kind"].str(), e["category"].str(), e["name"].str(), e["author"].str(), "", e["files"], e["relief"].num(0), e["size"].num(1), e["triangles"].num(0)};
                i.words = i.name + " " + e["tags"].str() + " " + i.category;
                for (char& c : i.words) if (c >= 'A' && c <= 'Z') c += 32;
                bool good = !i.id.empty() && assets::safeName(i.id) && i.id.find('/') == std::string::npos;
                for (auto& [n, q] : i.files.fields()) { good = good && assets::safeName(n); i.bytes += q["size"].num(); }
                if (good) l.push_back(std::move(i));
            }
        } catch (std::exception&) { l.clear(); }
        return l;
    }();
    return all;
}

const Item* find(const std::string& id) { for (const Item& i : items()) if (i.id == id) return &i; return nullptr; }
std::string userLibrary() { return u8(engineFolder()); }
/** Where versions of 25 December 2026 have put it: only read, get_assets moves it. */
static const fs::path& before() {
    static const fs::path p = [] {
#ifdef _WIN32
        if (const wchar_t* a = _wgetenv(L"LOCALAPPDATA")) return fs::path(a) / "Vexa" / "library";
#endif
        return fs::path();
    }();
    return p;
}

static bool whole(const Item& i, const fs::path& d) {
    std::error_code ec;
    for (auto& [n, q] : i.files.fields()) if (fs::file_size(d / fs::u8path(n), ec) != (uint64_t)q["size"].num() || ec) return false;
    return true;
}

std::string folderOf(const Item& i) {
    for (const fs::path& r : {fs::u8path(userLibrary()), fs::path("examples/library"), before()}) if (!r.empty() && whole(i, r / fs::u8path(i.id))) return u8(r / fs::u8path(i.id));
    return "";
}

std::string download(const Item& i, const std::string& to, std::atomic<uint64_t>* got) {
    const fs::path end = fs::u8path(to) / fs::u8path(i.id), part = fs::u8path(to) / fs::u8path(i.id + ".new");
    std::error_code ec;
    if (whole(i, end)) { if (got) *got += (uint64_t)i.bytes; return ""; }
    fs::remove_all(part, ec);
    std::string err;
    for (auto& [n, q] : i.files.fields()) {
        std::string s, hex;
        for (int tries = 0; tries < 3 && (!tries || !err.empty()); tries++) {
            if (tries) std::this_thread::sleep_for(std::chrono::seconds(tries * 2));
            err = fetch(q["url"].str(), s, 256ull << 20);
        }
        if (!err.empty()) break;
        for (unsigned char c : sign::sha256(s)) { hex += "0123456789abcdef"[c >> 4]; hex += "0123456789abcdef"[c & 15]; }
        if (hex != q["sha256"].str()) { err = "A downloaded file is not the one of the catalogue: " + n; break; }
        const fs::path f = part / fs::u8path(n);
        fs::create_directories(f.parent_path(), ec);
        std::ofstream w(f, std::ios::binary);
        w.write(s.data(), (std::streamsize)s.size());
        w.close();
        if (!w) { err = "Cannot write " + u8(f); break; }
        if (got) *got += s.size();
    }
    if (err.empty()) { fs::remove_all(end, ec); fs::rename(part, end, ec); if (ec) err = "Cannot write " + u8(end); }
    fs::remove_all(part, ec);
    return err;
}

std::string fetchAll(const std::string& to, const std::string& kind, Fetching& p) { return fetchKinds(to, kind.empty() ? std::vector<std::string>{"material", "model", "sky"} : std::vector<std::string>{kind}, p); }

std::string fetchKinds(const std::string& to, const std::vector<std::string>& kinds, Fetching& p) {
    std::vector<const Item*> all;
    for (const Item& i : items()) if (std::count(kinds.begin(), kinds.end(), i.kind)) { all.push_back(&i); p.of += (uint64_t)i.bytes; }
    if (all.empty()) return "The list of the library is missing in this installation.";
    std::atomic<size_t> next{0};
    std::mutex m;
    std::string err;
    std::vector<std::thread> t;
    for (int k = 0; k < 8; k++) t.emplace_back([&] {
        for (size_t i; !p.stop && (i = next++) < all.size();) {
            const std::string e = folderOf(*all[i]).empty() ? download(*all[i], to, &p.got) : (p.got += (uint64_t)all[i]->bytes, "");
            const std::lock_guard<std::mutex> l(m);
            if (!e.empty()) { err = e; p.stop = true; }
        }
    });
    for (auto& x : t) x.join();
    return err;
}

namespace {
struct Getter {
    Fetching now;
    std::future<std::string> work;
    std::string error;
    std::chrono::steady_clock::time_point looked{};
    std::vector<Pack> packs;
    ~Getter() { now.stop = true; if (work.valid()) work.wait(); }
} getter;
}  // namespace

const std::vector<Pack>& packs(bool again) {
    const auto t = std::chrono::steady_clock::now();
    if (!again && !getter.packs.empty() && t - getter.looked < std::chrono::seconds(2)) return getter.packs;
    getter.looked = t;
    std::vector<Pack> all = {{"material", "Materials"}, {"model", "Models"}, {"sky", "Skies"}};
    for (const Item& i : items()) for (Pack& p : all) if (i.kind == p.kind) {
        p.bytes += (uint64_t)i.bytes; p.count++;
        if (!folderOf(i).empty()) { p.here += (uint64_t)i.bytes; p.have++; }
    }
    return getter.packs = all;
}

void get(const std::vector<std::string>& kinds) {
    if (getter.work.valid() && getter.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    getter.now.got = getter.now.of = 0;
    getter.now.stop = false;
    getter.error.clear();
    getter.work = std::async(std::launch::async, [kinds] { return fetchKinds(userLibrary(), kinds, getter.now); });
}
void stopGetting() { getter.now.stop = true; }
float getting(std::string& error) {
    if (getter.work.valid() && getter.work.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { getter.error = getter.work.get(); packs(true); }
    error = getter.error;
    if (!getter.work.valid()) return -1;
    return std::clamp(getter.now.of ? (float)((double)getter.now.got / (double)getter.now.of) : 0.0f, 0.0f, 1.0f);
}
void removePack(const std::string& kind) {
    std::error_code ec;
    for (const Item& i : items()) if (i.kind == kind) fs::remove_all(fs::u8path(userLibrary()) / fs::u8path(i.id), ec);
    packs(true);
}

std::vector<std::string> usedBy(const Json& proj) {
    const std::string s = proj.dump(), mark = "library/";
    std::vector<std::string> l;
    for (size_t at = s.find(mark); at != std::string::npos; at = s.find(mark, at + 1)) {
        const size_t from = at + mark.size(), to = s.find('/', from);
        if (to == std::string::npos || to - from > 80) continue;
        const std::string id = s.substr(from, to - from);
        if (find(id) && !std::count(l.begin(), l.end(), id)) l.push_back(id);
    }
    return l;
}

/** Its files into the folder `to`, those that are not there yet. */
static std::string copyTo(const Item& i, const std::string& from, const fs::path& to) {
    std::error_code ec;
    if (!whole(i, to)) for (auto& [n, q] : i.files.fields()) {
        fs::create_directories((to / fs::u8path(n)).parent_path(), ec);
        if (!fs::copy_file(fs::u8path(from) / fs::u8path(n), to / fs::u8path(n), fs::copy_options::none, ec) && !fs::exists(to / fs::u8path(n))) return "Cannot write " + u8(to / fs::u8path(n));
    }
    return "";
}

std::string bring(const std::vector<std::string>& ids, const std::string& projectFolder, Fetching& p, bool fetch, std::vector<std::string>* missing) {
    std::vector<const Item*> all;
    for (const std::string& id : ids) if (const Item* i = find(id)) { all.push_back(i); p.of += (uint64_t)i->bytes; }
    std::atomic<size_t> next{0};
    std::mutex m;
    std::string err;
    std::vector<std::thread> t;
    for (int k = 0; k < 6; k++) t.emplace_back([&] {
        for (size_t n; !p.stop && (n = next++) < all.size();) {
            const Item& i = *all[n];
            std::string e, from = folderOf(i);
            if (!from.empty()) p.got += (uint64_t)i.bytes;
            else if (!fetch) { const std::lock_guard<std::mutex> l(m); if (missing) missing->push_back(i.id); continue; }
            else if (e = download(i, userLibrary(), &p.got); e.empty()) from = folderOf(i);
            if (e.empty()) e = copyTo(i, from, fs::u8path(projectFolder) / "library" / fs::u8path(i.id));
            const std::lock_guard<std::mutex> l(m);
            if (!e.empty()) { err = e; p.stop = true; }
        }
    });
    for (auto& x : t) x.join();
    return err;
}

std::string place(const Item& i, Json& proj, const std::string& projectPath, std::string& name) {
    if (projectPath.empty()) return "Save the project first: the files are placed beside it";
    const std::string from = folderOf(i), dir = "library/" + i.id + "/";
    if (from.empty()) return "This item has not been downloaded yet";
    if (const std::string e = copyTo(i, from, fs::u8path(projectPath).parent_path() / fs::u8path(dir)); !e.empty()) return e;
    if (i.kind != "material") {
        for (auto& [n, q] : i.files.fields()) if (n.find('/') == std::string::npos && !n.ends_with(".bin")) name = dir + n;
        return "";
    }
    // the same material is not made twice; one that the user has under this name stays his
    for (auto& [n, m] : proj["materials"].fields()) if (m["texture"].str() == dir + "color.jpg") { name = n; return ""; }
    name = i.name;
    for (int k = 2; proj["materials"].has(name); k++) name = i.name + " " + std::to_string(k);
    Json m = Json::object();
    m.set("color", "#ffffff");
    for (const auto& [f, k] : {std::pair<const char*, const char*>{"color.jpg", "texture"}, {"normal.jpg", "normal_map"}, {"surface.jpg", "surface_map"}, {"height.jpg", "height_map"}}) if (i.files.has(f)) m.set(k, dir + f);
    if (i.relief > 0) m.set("relief", i.relief);
    m.set("uv_size", i.size);
    if (!proj["materials"].isObj()) proj.set("materials", Json::object());
    proj.ref("materials").set(name, m);
    return "";
}

}  // namespace vxe::shelf
