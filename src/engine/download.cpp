// Files that a game brings from the internet while it runs: only from the hosts its project names (settings, "internet"), only by https, only into a folder of its own, and only files that are looked at (pictures, sound, data), never programs.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include "engine.h"
#include "assets.h"
#include "bind.h"
#include "citymodel.h"

namespace vxe {
namespace fs = std::filesystem;
using vx::KwArgs; using vx::Value; using vx::VM;

struct Engine::Downloads {
    struct Job { std::string url, path; bool houses = false; CityGrid grid{}; };
    std::string folder;
    Fetcher fetch;
    std::vector<std::string> hosts;
    std::mutex lock;
    std::condition_variable bell;
    std::deque<Job> jobs;
    std::vector<std::thread> hands;
    std::map<std::string, std::string> failed;                          // path -> why
    size_t busy = 0, done = 0;
    uint64_t bytes = 0;
    std::atomic<int> fresh{0};                                          // how many files came in: who looked in vain looks again
    bool stop = false;
    ~Downloads() {
        { std::lock_guard l(lock); stop = true; jobs.clear(); }
        bell.notify_all();
        for (auto& t : hands) t.join();
    }
    bool allowed(const std::string& url) const {
        if (url.compare(0, 8, "https://") != 0 || url.size() > 2000) return false;
        for (const unsigned char c : url) if (c <= ' ' || c >= 127 || c == '"' || c == '\\') return false;
        const std::string host = url.substr(8, url.find_first_of("/?#", 8) - 8);                // a name and nothing else: no port, no user
        return std::find(hosts.begin(), hosts.end(), host) != hosts.end();
    }
    static bool plain(const std::string& path) {
        if (!assets::safeName(path) || path.size() > 180) return false;
        const size_t dot = path.rfind('.');
        if (dot == std::string::npos) return false;
        static const char* const kinds[] = {"vxb", "jpg", "jpeg", "png", "webp", "hdr", "ogg", "mp3", "wav", "json", "txt", "csv", "bin", "glb"};
        for (const char* k : kinds) if (path.compare(dot + 1, std::string::npos, k) == 0) return true;
        return false;
    }
    fs::path at(const std::string& path) const { return fs::u8path(folder) / fs::u8path(path); }
    /** The houses of a packed file into the tiles beside its mark, and the mark: this one is done. A district without a file has none. */
    std::string houses(const Job& j, std::string& zip, const std::string& err) {
        const bool none = err.find("does not have") != std::string::npos;
        if (!err.empty() && !none) return err;
        std::error_code ec;
        const fs::path to = at(j.path), part = at(j.path + ".part");
        fs::create_directories(to.parent_path(), ec);
        size_t made = 0;
        if (!none) {
            { std::ofstream f(part, std::ios::binary); f.write(zip.data(), (std::streamsize)zip.size()); if (!f.flush()) { fs::remove(part, ec); return "There is no room for the file"; } }
            std::string().swap(zip);
            const std::string e = storeBuildings(folder + "/" + j.path + ".part", folder + "/" + j.path.substr(0, j.path.rfind('/')), j.grid, made);
            fs::remove(part, ec);
            if (!e.empty()) return e;
        }
        zip = std::to_string(made);
        return "";
    }
    void work() {
        std::unique_lock l(lock);
        while (true) {
            bell.wait(l, [&] { return stop || !jobs.empty(); });
            if (stop) return;
            const Job j = std::move(jobs.front());
            jobs.pop_front();
            busy++;
            l.unlock();
            std::string out, err = fetch(j.url, out, (j.houses ? 400ull : 64ull) << 20);
            const uint64_t size = out.size();
            if (j.houses) err = houses(j, out, err);
            if (err.empty()) {
                std::error_code ec;
                const fs::path to = at(j.path), part = at(j.path + ".part");
                fs::create_directories(to.parent_path(), ec);
                { std::ofstream f(part, std::ios::binary); f.write(out.data(), (std::streamsize)out.size()); if (!f.flush()) err = "There is no room for the file"; }
                if (err.empty()) { fs::rename(part, to, ec); if (ec) err = "The file cannot be written"; }
                if (!err.empty()) fs::remove(part, ec);
            }
            l.lock();
            busy--;
            if (err.empty()) { done++; bytes += size; fresh++; } else if (failed.size() < 100000) failed[j.path] = err;
        }
    }
};

void Engine::setDownloads(const std::string& folder, Fetcher f) {
    loads = std::make_shared<Downloads>();
    loads->folder = folder;
    loads->fetch = std::move(f);
}

bool Engine::readDownloaded(const std::string& name, std::vector<uint8_t>& out) const {
    if (!loads || loads->hosts.empty() || !Downloads::plain(name)) return false;
    std::ifstream f(loads->at(name), std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return !out.empty();
}

int Engine::cameIn() const { return loads ? loads->fresh.load() : 0; }

void Engine::allowDownloads(const Json& settings) {
    if (!loads) return;
    std::lock_guard l(loads->lock);
    loads->hosts.clear();
    for (const Json& h : settings["internet"].items()) if (loads->hosts.size() < 16) loads->hosts.push_back(h.str());
}

void Engine::downloadApi(VM* vmp) {
    // download(url, path) -> bool: brings a file into the folder of the game; from then on it is read like any file of the project. False: this device has no internet for games
    vmp->defineNative("download", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        if (argc < 2) vm.fail("TypeError", "download: the address and where the file goes, like \"map/a.jpg\"");
        const std::string url = vm.toStr(a[0]), path = vm.toStr(a[1]);
        if (!Downloads::plain(path)) vm.fail("ValueError", "download: only pictures, sounds and data go into the folder of the game: " + path);
        if (!loads || !loads->fetch) return Value::boolean(false);
        if (!loads->allowed(url)) vm.fail("PermissionError", "download: the settings of the project do not name this host (\"internet\"), or the address is not https");
        Downloads& d = *loads;
        std::lock_guard l(d.lock);
        if (d.jobs.size() > 2000) vm.fail("RuntimeError", "download: too many files wait already");
        d.failed.erase(path);
        d.jobs.push_back({url, path});
        if (d.hands.size() < 4 && d.hands.size() < d.jobs.size() + d.busy) d.hands.emplace_back([&d] { d.work(); });
        d.bell.notify_one();
        return Value::boolean(true);
    });
    // download_buildings(url, mark, west=, north=, tile=2048) -> bool: a ZIP with CityGML (LoD1) becomes houses for stream_world(): tiles x_z.vxb beside `mark`, a .txt that says it is done
    vmp->defineNative("download_buildings", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (argc < 2) vm.fail("TypeError", "download_buildings: the address, and a file for the mark, like \"map/h/1465.txt\"");
        Downloads::Job j{vm.toStr(a[0]), vm.toStr(a[1]), true, {}};
        if (!Downloads::plain(j.path) || j.path.size() < 5 || j.path.compare(j.path.size() - 4, 4, ".txt") != 0) vm.fail("ValueError", "download_buildings: the mark is a .txt in the folder of the game: " + j.path);
        j.grid = {num(vm, 0, a, 0, k, "west", 0), num(vm, 0, a, 0, k, "north", 0), num(vm, 0, a, 0, k, "tile", 2048)};
        if (!(j.grid.tile >= 100 && j.grid.tile <= 6500) || !std::isfinite(j.grid.west) || !std::isfinite(j.grid.north)) vm.fail("ValueError", "download_buildings: a tile has 100 to 6500 metres");
        if (!loads || !loads->fetch) return Value::boolean(false);
        if (!loads->allowed(j.url)) vm.fail("PermissionError", "download_buildings: the settings of the project do not name this host (\"internet\"), or the address is not https");
        Downloads& d = *loads;
        std::lock_guard l(d.lock);
        if (d.jobs.size() > 2000) vm.fail("RuntimeError", "download_buildings: too many files wait already");
        d.failed.erase(j.path);
        d.jobs.push_back(std::move(j));
        if (d.hands.size() < 4 && d.hands.size() < d.jobs.size() + d.busy) d.hands.emplace_back([&d] { d.work(); });
        d.bell.notify_one();
        return Value::boolean(true);
    });
    // downloaded_text(path) -> what is written in a .txt, .json or .csv that was brought in, or None
    vmp->defineNative("downloaded_text", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!argc) vm.fail("TypeError", "downloaded_text: which file?");
        const std::string path = vm.toStr(a[0]);
        const size_t dot = path.rfind('.');
        const std::string kind = dot == std::string::npos ? "" : path.substr(dot + 1);
        std::vector<uint8_t> out;
        if ((kind != "txt" && kind != "json" && kind != "csv") || !readDownloaded(path, out) || out.size() > std::min<size_t>(4u << 20, vm.limits.maxString)) return Value::nil();
        return Value::obj(vm.str(std::string(out.begin(), out.end())));
    });
    // downloaded(path) -> bool: is it there?
    vmp->defineNative("downloaded", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!argc || !loads) return Value::boolean(false);
        const std::string path = vm.toStr(a[0]);
        std::error_code ec;
        return Value::boolean(Downloads::plain(path) && fs::is_regular_file(loads->at(path), ec));
    });
    // download_state() -> {"here", "waiting", "done", "failed", "bytes", "error"}
    vmp->defineNative("download_state", [this](VM& vm, int, Value*, const KwArgs*) {
        vx::ObjDict* o = vm.alloc<vx::ObjDict>();
        const Value v = Value::obj(o);
        const VM::RootScope keep(vm);
        vm.roots.push_back(v);
        double wait = 0, done = 0, failed = 0, bytes = 0;
        std::string why;
        bool here = false;
        if (loads) {
            std::lock_guard l(loads->lock);
            here = loads->fetch && !loads->hosts.empty();
            wait = (double)(loads->jobs.size() + loads->busy); done = (double)loads->done; failed = (double)loads->failed.size(); bytes = (double)loads->bytes;
            if (!loads->failed.empty()) why = loads->failed.rbegin()->second;
        }
        const auto set = [&](const char* n, Value x) { vm.roots.push_back(x); const Value key = Value::obj(vm.str(n)); vm.roots.push_back(key); o->set(key, x); };
        set("here", Value::boolean(here)); set("waiting", Value::num(wait)); set("done", Value::num(done)); set("failed", Value::num(failed)); set("bytes", Value::num(bytes)); set("error", Value::obj(vm.str(why)));
        return v;
    });
    // download_stop(): what waits is forgotten; what is there stays
    vmp->defineNative("download_stop", [this](VM&, int, Value*, const KwArgs*) {
        if (loads) { std::lock_guard l(loads->lock); loads->jobs.clear(); loads->failed.clear(); }
        return Value::nil();
    });
    // on_phone() -> bool
    vmp->defineNative("on_phone", [this](VM&, int, Value*, const KwArgs*) {
#ifdef __ANDROID__
        return Value::boolean(true);
#else
        return Value::boolean(touchUi);
#endif
    });
}
}  // namespace vxe
