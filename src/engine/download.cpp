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

namespace vxe {
namespace fs = std::filesystem;
using vx::KwArgs; using vx::Value; using vx::VM;

struct Engine::Downloads {
    struct Job { std::string url, path; };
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
        static const char* const kinds[] = {"jpg", "jpeg", "png", "webp", "hdr", "ogg", "mp3", "wav", "json", "txt", "csv", "bin", "glb"};
        for (const char* k : kinds) if (path.compare(dot + 1, std::string::npos, k) == 0) return true;
        return false;
    }
    fs::path at(const std::string& path) const { return fs::u8path(folder) / fs::u8path(path); }
    void work() {
        std::unique_lock l(lock);
        while (true) {
            bell.wait(l, [&] { return stop || !jobs.empty(); });
            if (stop) return;
            const Job j = std::move(jobs.front());
            jobs.pop_front();
            busy++;
            l.unlock();
            std::string out, err = fetch(j.url, out, 64ull << 20);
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
            if (err.empty()) { done++; bytes += out.size(); } else if (failed.size() < 100000) failed[j.path] = err;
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
