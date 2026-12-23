// What the program remembers for its user: vxengine_settings.json beside the layout of the windows.
#pragma once

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "../../src/core/json.h"

namespace vxe {

/** The program was unpacked, not installed: projects, settings and the key stay in its folder. */
inline bool portable() { static const bool p = [] { std::error_code ec; return std::filesystem::exists("portable.txt", ec); }(); return p; }

inline Json& settings() {
    static Json j = [] {
        Json r = Json::object();
        std::ifstream f("vxengine_settings.json");
        std::stringstream ss;
        if (f) { ss << f.rdbuf(); try { Json x = Json::parse(ss.str()); if (x.isObj()) r = x; } catch (std::exception&) {} }
        return r;
    }();
    return j;
}
inline void saveSettingsFile() { std::ofstream f("vxengine_settings.json"); if (f) f << settings().dump(2); }
template <class T> void remember(const char* key, const T& v) { settings().set(key, v); saveSettingsFile(); }

}  // namespace vxe
