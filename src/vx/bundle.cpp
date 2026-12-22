// Programs built with `vx build`: the interpreter with the files of the program behind it, in one file.
//
//   [vx itself] [payload] [size of the payload: 8 bytes] [its SHA-256: 32 bytes] ["VXBUNDLE"]
//   payload: "VXB1", number of files (u32), then per file: length of the name (u32), name, flags (u8), size (u32), packed size (u32), data (deflate)
//   flags: 1 = kept in memory (source code), 2 = written to a folder of the user at the first start (data, extension modules)
//
// The hash finds damaged files; it is no signature. Numbers are little-endian. The tool that writes this is lib/vxbuild.vx.
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "vx.h"

namespace vx {
std::string sha256Of(const std::string& s);
bool inflateRaw(const char* data, size_t n, size_t size, std::string& out);     // native_zlib.cpp

namespace {
namespace fs = std::filesystem;
constexpr size_t FOOTER = 48;
uint64_t number(const char* p, int bytes) { uint64_t n = 0; for (int i = bytes; i--;) n = n << 8 | (unsigned char)p[i]; return n; }
std::string hex(const std::string& s) { std::string r; for (unsigned char c : s) { r += "0123456789abcdef"[c >> 4]; r += "0123456789abcdef"[c & 15]; } return r; }
/** Relative, inside the folder, for every system. */
bool goodName(const std::string& n) {
    if (n.empty() || n[0] == '/' || n.find('\\') != std::string::npos || n.find(':') != std::string::npos || n.find('\0') != std::string::npos) return false;
    for (size_t a = 0; a <= n.size();) {
        const size_t b = std::min(n.find('/', a), n.size());
        const std::string part = n.substr(a, b - a);
        if (part.empty() || part == "." || part == "..") return false;
        a = b + 1;
    }
    return true;
}
bool sameFile(const fs::path& p, const std::string& data) {
    std::error_code ec;
    if (fs::is_symlink(p, ec) || !fs::is_regular_file(p, ec) || fs::file_size(p, ec) != data.size() || ec) return false;
    std::ifstream f(p, std::ios::binary);
    std::string have(data.size(), 0);
    return (bool)f.read(have.data(), (std::streamsize)have.size()) && have == data;
}
}  // namespace

/** Reads the program behind the interpreter in `file`. 0: there is none, 1: read, -1: damaged (see error). */
int Bundle::open(const std::string& file) {
    std::ifstream f(fs::u8path(file), std::ios::binary);
    if (!f) return 0;
    f.seekg(0, std::ios::end);
    const uint64_t size = (uint64_t)f.tellg();
    char foot[FOOTER];
    if (size < FOOTER) return 0;
    f.seekg((std::streamoff)(size - FOOTER));
    if (!f.read(foot, FOOTER) || std::memcmp(foot + 40, "VXBUNDLE", 8) != 0) return 0;
    error = "the program file is damaged";
    const uint64_t n = number(foot, 8);
    if (n > size - FOOTER || n < 8) return -1;
    std::string data((size_t)n, 0);
    f.seekg((std::streamoff)(size - FOOTER - n));
    if (!f.read(data.data(), (std::streamsize)n)) return -1;
    const std::string hash = sha256Of(data);
    if (hash.compare(0, 32, foot + 8, 32) != 0 || data.compare(0, 4, "VXB1") != 0) return -1;
    id = hex(hash).substr(0, 32);
    size_t at = 8;
    for (uint64_t count = number(data.data() + 4, 4); count--;) {
        if (data.size() - at < 4) return -1;
        const uint64_t len = number(data.data() + at, 4);
        at += 4;
        if (len > data.size() - at || data.size() - at - len < 9) return -1;
        const std::string name = data.substr(at, (size_t)len);
        at += (size_t)len;
        const int flags = (unsigned char)data[at];
        const uint64_t raw = number(data.data() + at + 1, 4), packed = number(data.data() + at + 5, 4);
        at += 9;
        if (packed > data.size() - at || !goodName(name)) return -1;
        std::string text;
        if (!inflateRaw(data.data() + at, (size_t)packed, (size_t)raw, text) || text.size() != raw) return -1;
        at += (size_t)packed;
        if (name == "vx.manifest") {
            for (size_t a = 0; a < text.size();) {
                const size_t b = std::min(text.find('\n', a), text.size()), eq = text.find('=', a);
                if (eq < b) manifest[text.substr(a, eq - a)] = text.substr(eq + 1, b - eq - 1);
                a = b + 1;
            }
            continue;
        }
        for (size_t s = name.find('/'); s != std::string::npos; s = name.find('/', s + 1)) folders.insert(name.substr(0, s));
        if (flags & 2) onDisk.push_back(name);
        files[name] = std::move(text);
    }
    error.clear();
    return 1;
}

/** Gives the program its folder: base/apps/ID, where its data files are written when they are not there yet. */
bool Bundle::unpack(const std::string& base) {
    root = base + "/apps/" + id;
    if (onDisk.empty()) return true;
    std::error_code ec;
    if (base.empty()) { error = "there is no folder for the files of the program (set VX_CACHE)"; return false; }
    const fs::path apps = fs::u8path(base) / "apps", dir = apps / id;
    fs::create_directories(apps, ec);
    fs::permissions(fs::u8path(base), fs::perms::owner_all, ec);
    fs::permissions(apps, fs::perms::owner_all, ec);
#ifndef _WIN32
    // machine code may be loaded from here: only the user may write to it
    auto mine = [](const fs::path& p) { struct stat s; return !lstat(p.c_str(), &s) && S_ISDIR(s.st_mode) && s.st_uid == geteuid() && !(s.st_mode & 022); };
    if (!mine(fs::u8path(base)) || !mine(apps)) { error = apps.string() + " is not a private folder of this user"; return false; }
#endif
    auto complete = [&] { for (auto& n : onDisk) if (!sameFile(dir / fs::u8path(n), files[n])) return false; return true; };
    if (!complete()) {
        // written beside it and renamed: a second start at the same time never sees half of it
        const fs::path part = apps / (id + "." + std::to_string(std::random_device{}()) + ".part");
        for (auto& n : onDisk) {
            const fs::path to = part / fs::u8path(n);
            fs::create_directories(to.parent_path(), ec);
            std::ofstream o(to, std::ios::binary);
            if (!o.write(files[n].data(), (std::streamsize)files[n].size()) || !o.flush()) { o.close(); fs::remove_all(part, ec); error = "cannot write to " + base; return false; }
        }
        fs::permissions(part, fs::perms::owner_all, ec);
        fs::rename(part, dir, ec);
        if (ec && !complete()) { fs::remove_all(dir, ec); fs::rename(part, dir, ec); }       // changed or half-deleted files: new ones
        fs::remove_all(part, ec);
        if (!complete()) { error = "cannot write to " + base; return false; }
    }
#ifndef _WIN32
    if (!mine(dir)) { error = dir.string() + " is not a private folder of this user"; return false; }
#endif
    const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24 * 60);
    fs::last_write_time(dir, fs::file_time_type::clock::now(), ec);
    std::vector<fs::path> gone;                     // programs nobody has started for two months
    for (auto it = fs::directory_iterator(apps, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->path() != dir && it->is_directory(e2) && !it->is_symlink(e2) && fs::last_write_time(it->path(), e2) < old && !e2) gone.push_back(it->path());
    }
    for (auto& p : gone) fs::remove_all(p, ec);
    return true;
}

/** A file or folder of the program by its full path; nullptr: not one of them. */
const std::string* Bundle::find(const std::string& path) const {
    if (root.empty() || path.size() <= root.size() || path.compare(0, root.size(), root) != 0 || path[root.size()] != '/') return nullptr;
    auto it = files.find(path.substr(root.size() + 1));
    return it == files.end() ? nullptr : &it->second;
}
bool Bundle::folder(const std::string& path) const {
    return !root.empty() && path.size() > root.size() && path.compare(0, root.size(), root) == 0 && folders.count(path.substr(root.size() + 1));
}

#ifdef _WIN32
/** Puts the pictures of an .ico file into the program `file`, before the payload is added. */
std::string setIcon(const std::string& file, const std::string& ico) {
    const size_t count = ico.size() < 6 ? 0 : (size_t)number(ico.data() + 4, 2);
    if (ico.size() < 6 || number(ico.data(), 4) != 0x10000 || !count || ico.size() < 6 + count * 16) return "the icon is not an .ico file";
    std::string group = ico.substr(0, 6);
    const HANDLE h = BeginUpdateResourceW(fs::u8path(file).c_str(), FALSE);
    if (!h) return "the icon cannot be set (error " + std::to_string(GetLastError()) + ")";
    bool ok = true;
    const WORD lang = MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL);
    for (size_t i = 0; i < count && ok; i++) {
        const char* e = ico.data() + 6 + i * 16;
        const uint64_t size = number(e + 8, 4), at = number(e + 12, 4);
        if (at > ico.size() || size > ico.size() - at) { EndUpdateResourceW(h, TRUE); return "the .ico file is damaged"; }
        group.append(e, 12);
        group += (char)((i + 1) & 255);
        group += (char)((i + 1) >> 8);
        ok = UpdateResourceW(h, MAKEINTRESOURCEW(3), MAKEINTRESOURCEW(i + 1), lang, (void*)(ico.data() + at), (DWORD)size);       // RT_ICON
    }
    ok = ok && UpdateResourceW(h, MAKEINTRESOURCEW(14), MAKEINTRESOURCEW(1), lang, group.data(), (DWORD)group.size());          // RT_GROUP_ICON
    const DWORD error = GetLastError();
    if (!EndUpdateResourceW(h, !ok) || !ok) return "the icon cannot be set (error " + std::to_string(ok ? GetLastError() : error) + ")";
    return "";
}
#endif
}  // namespace vx
