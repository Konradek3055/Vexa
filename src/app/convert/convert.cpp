#include "convert.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif !defined(__ANDROID__)
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace vxe::convert {

namespace fs = std::filesystem;

namespace {
fs::path path8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string low(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }
std::string u8(const fs::path& p) { const auto s = p.u8string(); return std::string(s.begin(), s.end()); }
std::mutex lock;
std::string chosen;

bool slurp(const fs::path& p, Bytes& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// Our own script for Blender, by its public Python interface. What an older or newer version does not know is left out.
const char* const SCRIPT = R"PY(
import sys, bpy, addon_utils
args = sys.argv[sys.argv.index("--") + 1:]
out, source = args[0], args[1] if len(args) > 1 else ""
addon_utils.enable("io_scene_gltf2")

def call(op, **wanted):
    known = op.get_rna_type().properties.keys()
    return op(**{k: v for k, v in wanted.items() if k in known})

if source:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    addon_utils.enable("io_scene_gltf2")
    kind = source.rsplit(".", 1)[-1].lower()
    if kind in ("usd", "usda", "usdc", "usdz"):
        call(bpy.ops.wm.usd_import, filepath=source, import_textures_mode="IMPORT_PACK")
    elif kind == "abc":
        call(bpy.ops.wm.alembic_import, filepath=source)
    elif kind == "dae":
        if not hasattr(bpy.types, "WM_OT_collada_import"):
            print("VEXA-ERROR This version of Blender no longer reads Collada (.dae); export FBX or glTF")
            sys.exit(3)
        call(bpy.ops.wm.collada_import, filepath=source)

call(bpy.ops.export_scene.gltf, filepath=out, export_format="GLB", export_apply=True, export_yup=True, export_animations=True,
     export_animation_mode="ACTIONS", export_skins=True, export_materials="EXPORT", export_image_format="AUTO", use_renderable=True,
     export_cameras=False, export_lights=False, export_extras=False, export_morph=False, use_active_scene=True, export_force_sampling=True)
print("VEXA-DONE")
)PY";

/** Starts a program without a window and waits. Its output goes into `log`. */
bool run(const std::vector<std::string>& args, const fs::path& log, int seconds) {
#ifdef _WIN32
    std::wstring line;
    for (const std::string& a : args) line += (line.empty() ? L"\"" : L" \"") + path8(a).wstring() + L"\"";
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = in; si.hStdOutput = out; si.hStdError = out;
    PROCESS_INFORMATION pi{};
    const bool ok = CreateProcessW(path8(args[0]).c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) return false;
    const bool ended = WaitForSingleObject(pi.hProcess, (DWORD)seconds * 1000) == WAIT_OBJECT_0;
    if (!ended) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return ended;
#elif defined(__ANDROID__)
    (void)args; (void)log; (void)seconds;
    return false;
#else
    std::vector<char*> v;
    for (const std::string& a : args) v.push_back(const_cast<char*>(a.c_str()));
    v.push_back(nullptr);
    posix_spawn_file_actions_t f;
    posix_spawn_file_actions_init(&f);
    posix_spawn_file_actions_addopen(&f, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&f, 1, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    posix_spawn_file_actions_adddup2(&f, 1, 2);
    pid_t id = 0;
    const bool ok = !posix_spawn(&id, v[0], &f, nullptr, v.data(), environ);
    posix_spawn_file_actions_destroy(&f);
    if (!ok) return false;
    for (int i = 0; i < seconds * 20; i++) {
        int s = 0;
        if (waitpid(id, &s, WNOHANG) == id) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    kill(id, SIGKILL);
    int s = 0;
    waitpid(id, &s, 0);
    return false;
#endif
}

std::string search() {
    std::error_code ec;
#ifdef _WIN32
    std::vector<fs::path> roots;
    for (const wchar_t* n : {L"ProgramFiles", L"ProgramW6432", L"ProgramFiles(x86)", L"LOCALAPPDATA"}) if (const wchar_t* e = _wgetenv(n)) roots.push_back(fs::path(e));
    fs::path best;
    double newest = -1;
    for (const fs::path& r : roots) for (const fs::path& base : {r / "Blender Foundation", r / "Programs" / "Blender Foundation"}) for (auto i = fs::directory_iterator(base, ec); !ec && i != fs::directory_iterator(); i.increment(ec)) {
        const fs::path exe = i->path() / "blender.exe";
        std::error_code e2;
        if (!fs::exists(exe, e2)) continue;
        const std::string n = u8(i->path().filename());
        const size_t digit = n.find_first_of("0123456789");
        const double version = digit == std::string::npos ? 0 : std::atof(n.c_str() + digit);
        if (version > newest) { newest = version; best = exe; }
    }
    if (!best.empty()) return u8(best);
    for (const fs::path& r : roots) if (const fs::path exe = r / "Steam" / "steamapps" / "common" / "Blender" / "blender.exe"; fs::exists(exe, ec)) return u8(exe);
    // whatever opens .blend files here
    wchar_t v[2048];
    DWORD n = sizeof v;
    if (RegGetValueW(HKEY_CLASSES_ROOT, L"blendfile\\shell\\open\\command", nullptr, RRF_RT_REG_SZ, nullptr, v, &n) == ERROR_SUCCESS) {
        std::wstring s = v;
        if (!s.empty() && s[0] == L'"') s = s.substr(1, s.find(L'"', 1) - 1); else if (const size_t e = s.find(L".exe"); e != std::wstring::npos) s = s.substr(0, e + 4);
        if (const fs::path exe = fs::path(s).parent_path() / "blender.exe"; fs::exists(exe, ec)) return u8(exe);
    }
    wchar_t found[MAX_PATH];
    if (const DWORD k = SearchPathW(nullptr, L"blender.exe", nullptr, MAX_PATH, found, nullptr); k && k < MAX_PATH) return u8(fs::path(found));
#elif !defined(__ANDROID__)
    std::string path = std::getenv("PATH") ? std::getenv("PATH") : "";
    path += ":/usr/bin:/usr/local/bin:/snap/bin:/Applications/Blender.app/Contents/MacOS";
    for (size_t i = 0; i < path.size();) {
        size_t e = path.find(':', i);
        if (e == std::string::npos) e = path.size();
        if (e > i) if (const fs::path p = fs::path(path.substr(i, e - i)) / "blender"; fs::exists(p, ec)) return u8(p);
        i = e + 1;
    }
#endif
    return "";
}

Converted byBlender(const std::string& exe, const std::string& file, const std::string& ext) {
    Converted r;
    r.byBlender = true;
    std::error_code ec;
    static std::atomic<int> number{0};
    const fs::path dir = fs::temp_directory_path(ec) / ("vexa-convert-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(number++));
    if (!fs::create_directory(dir, ec)) { r.error = "cannot write into the folder for temporary files"; return r; }
    struct Clean { fs::path d; ~Clean() { std::error_code e; fs::remove_all(d, e); } } clean{dir};
    { std::ofstream s(dir / "to_glb.py", std::ios::binary); s << SCRIPT; }
    const fs::path out = dir / "out.glb", log = dir / "log.txt";
    const std::string source = u8(fs::absolute(path8(file), ec));
    // programs hidden in a .blend file do not run
    std::vector<std::string> a = {exe, "--background", "--factory-startup", "--disable-autoexec"};
    if (ext == "blend") a.push_back(source);
    for (const std::string& s : {std::string("--python"), u8(dir / "to_glb.py"), std::string("--"), u8(out)}) a.push_back(s);
    if (ext != "blend") a.push_back(source);
    const bool ran = run(a, log, 900);
    if (!slurp(out, r.glb) || r.glb.size() < 20) {
        r.glb.clear();
        r.error = ran ? "Blender could not convert it" : "Blender does not answer";
        std::ifstream l(log, std::ios::binary);
        std::string line, last;
        while (std::getline(l, line)) {
            if (const size_t p = line.find("VEXA-ERROR "); p != std::string::npos) { r.error = line.substr(p + 11); last.clear(); break; }
            if (line.find("Error") != std::string::npos) last = line;
        }
        if (!last.empty()) r.error += ": " + last.substr(0, 200);
    }
    return r;
}
}  // namespace

bool needsBlender(const std::string& e) { return e == "usd" || e == "usda" || e == "usdc" || e == "usdz" || e == "abc" || e == "dae"; }
bool foreign(const std::string& e) { return e == "fbx" || e == "stl" || e == "ply" || e == "blend" || needsBlender(e); }

void setBlender(const std::string& path) { std::lock_guard<std::mutex> g(lock); chosen = path; }
std::string blender() {
    std::string s;
    { std::lock_guard<std::mutex> g(lock); s = chosen; }
    std::error_code ec;
    if (!s.empty()) return fs::is_regular_file(path8(s), ec) ? s : "";
    return search();
}

Finder finderFor(const std::string& file) {
    std::error_code ec;
    const fs::path f = fs::absolute(path8(file), ec), dir = f.parent_path();
    const std::string own = u8(f.stem()) + ".fbm";
    return [dir, own](const std::string& wanted, Bytes& out) {
        std::string w = wanted;
        std::replace(w.begin(), w.end(), '\\', '/');
        std::error_code ec;
        if (const fs::path p = path8(w); p.is_relative() && fs::is_regular_file(dir / p, ec)) return slurp(dir / p, out);
        const std::string leaf = low(w.substr(w.find_last_of('/') + 1));
        if (leaf.empty()) return false;
        const fs::path up = dir.parent_path();
        for (const fs::path& d : {dir, dir / path8(own), dir / "textures", dir / "Textures", dir / "texture", dir / "tex", dir / "images", dir / "maps", up / "textures", up / "Textures", up / "texture", up / "images", up / "maps", up})
            for (auto i = fs::directory_iterator(d, ec); !ec && i != fs::directory_iterator(); i.increment(ec))
                if (low(u8(i->path().filename())) == leaf) { std::error_code e2; if (fs::is_regular_file(i->path(), e2)) return slurp(i->path(), out); }
        // the path as it is only if nothing lies nearby
        const fs::path p = path8(w);
        return p.is_absolute() && fs::is_regular_file(p, ec) && slurp(p, out);
    };
}

Converted toGlb(const Bytes& b, const std::string& name, const std::string& ext, const Finder& find) {
    Converted r;
    Model m;
    try {
        r.error = ext == "fbx" ? readFbx(b, name, find, m) : ext == "stl" ? readStl(b, name, m) : ext == "ply" ? readPly(b, name, m) : ext == "blend" ? readBlend(b, name, find, m) : "this kind of file is not known";
        if (r.error.empty()) r.glb = writeGlb(m);
    } catch (const std::exception& e) { r.error = e.what(); }
    r.notes = m.notes;
    return r;
}

Converted toGlb(const std::string& file) {
    const fs::path p = path8(file);
    std::string ext = low(u8(p.extension()));
    if (!ext.empty()) ext = ext.substr(1);
    std::string why;
    if (ext == "blend" || needsBlender(ext)) {
        const std::string exe = blender();
        if (!exe.empty()) { Converted r = byBlender(exe, file, ext); if (r.error.empty() || needsBlender(ext)) return r; why = r.error; }
        else if (needsBlender(ext)) { Converted r; r.error = "." + ext + " files need Blender; install it (free, blender.org) or choose where it is in Settings"; return r; }
    }
    Bytes b;
    if (!slurp(p, b)) { Converted r; r.error = "Cannot open " + file; return r; }
    Converted r = toGlb(b, u8(p.stem()), ext, finderFor(file));
    if (!why.empty()) r.notes.insert(r.notes.begin(), why);
    return r;
}

}  // namespace vxe::convert
