// What the program remembers for its user: vxengine_settings.json in the folder of the user (Windows: %APPDATA%\VX Engine), beside the layout of the windows and the key for Android games.
// Not beside the program: a new version, or a build, puts a new folder there.
#pragma once

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../../src/core/json.h"

namespace vxe {

/** The program was unpacked, not installed: projects, settings and the key stay in its folder. */
inline bool portable() { static const bool p = [] { std::error_code ec; return std::filesystem::exists("portable.txt", ec); }(); return p; }

/** What belongs to the user and not to one copy of the program. A portable copy and a finished game keep it beside them. */
inline std::filesystem::path userFolder() {
    static const std::filesystem::path folder = [] {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path p;
#ifdef __ANDROID__
        p = fs::current_path(ec);
#elif defined(_WIN32)
        if (const wchar_t* a = _wgetenv(L"APPDATA")) p = fs::path(a) / "VX Engine";
#else
        if (const char* c = std::getenv("XDG_CONFIG_HOME"); c && *c) p = fs::path(c) / "vxengine";
        else if (const char* h = std::getenv("HOME")) p = fs::path(h) / ".config" / "vxengine";
#endif
        if (p.empty() || portable() || fs::exists("data/game.vxp", ec)) p = fs::current_path(ec);
        fs::create_directories(p, ec);
        return p;
    }();
    return folder;
}

/** Where everything goes that the engine downloads: the folder "library" of the engine itself, on its disk, and not one of the system. A copy that was built from the sources is made anew
    with every build, so there it is the one beside the sources (get_assets.bat uses the same). where.txt in it names another folder. */
inline const std::filesystem::path& engineFolder() {
    static const std::filesystem::path folder = [] {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::path p;
#ifdef __ANDROID__
        p = fs::current_path(ec) / "library";
#else
        p = fs::exists("../../get_assets.bat", ec) ? fs::weakly_canonical("../../library", ec) : fs::absolute("library", ec);
        std::ifstream f(p / "where.txt", std::ios::binary);
        std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
        if (!s.empty()) p = fs::u8path(s);
        // a folder that may not be written to (installed for all users): the one of the user
        fs::create_directories(p, ec);
        const fs::path test = p / ".test";
        const bool can = (bool)(std::ofstream(test) << 1);
        fs::remove(test, ec);
        if (!can) p = userFolder() / "library";
#endif
        return p;
    }();
    return folder;
}

/** Where save_game() of a game writes; `game` is its package name, so that the editor and the finished game have the same saves. */
inline std::string savesFolder(const std::string& game) {
    namespace fs = std::filesystem;
    fs::path p;
#if !defined(__ANDROID__)
    if (!portable()) {
#ifdef _WIN32
        if (const wchar_t* a = _wgetenv(L"APPDATA")) p = fs::path(a) / "VX Games";
#else
        if (const char* c = std::getenv("XDG_DATA_HOME"); c && *c) p = fs::path(c) / "vxgames";
        else if (const char* h = std::getenv("HOME")) p = fs::path(h) / ".local" / "share" / "vxgames";
#endif
    }
#endif
    if (p.empty()) p = userFolder() / "saves";
    const auto u = (p / fs::u8path(game)).u8string();
    return std::string(u.begin(), u.end());
}

inline Json& settings() {
    static Json j = [] {
        Json r = Json::object();
        std::ifstream f(userFolder() / "vxengine_settings.json");
        if (!f) f.open("vxengine_settings.json");                               // of a version that kept them beside the program
        std::stringstream ss;
        if (f) { ss << f.rdbuf(); try { Json x = Json::parse(ss.str()); if (x.isObj()) r = x; } catch (std::exception&) {} }
        return r;
    }();
    return j;
}
/** Only when something is different; whole or not at all, also when the PC goes off in the middle. */
inline bool saveSettingsFile() {
    static std::string last;
    const std::string now = settings().dump(2);
    if (now == last) return true;
    const std::filesystem::path to = userFolder() / "vxengine_settings.json", part = userFolder() / "vxengine_settings.json.new";
    { std::ofstream f(part); if (!(f << now) || !f.flush()) return false; }
    std::error_code ec;
    std::filesystem::rename(part, to, ec);
    if (ec) { std::ofstream f(to); if (!(f << now)) return false; }
    last = now;
    return true;
}
template <class T> void remember(const char* key, const T& v) { settings().set(key, v); saveSettingsFile(); }

}  // namespace vxe
