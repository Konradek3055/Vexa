#include "project.h"
#include "visual.h"

#include <cstdio>
#include <random>
#include <mutex>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <unordered_map>

#include "../core/png.h"
#include "../engine/film.h"
#include "convert/convert.h"
#include "convert/unity.h"

namespace vxe {

namespace project {

Json create(const std::string& name) {
    Json p = Json::parse(R"({"format":"vx-project","version":1,"name":"","settings":{"start_scene":"main","screen_width":360},
      "scenes":{"main":{"environment":{"real_sky":true,"clouds":0.4,"auto_exposure":0.5,"signature":1,"sky_top":"#4a90d9","sky_bottom":"#cfe6f5","sun":[-0.5,-1,-0.35],"sun_color":"#fff4e0","sun_power":1,
      "ambient":"#8fa6c4","fog":["#cfe6f5",80,600],"shadows":true,"shadow_size":25,"camera":{"pos":[0,6,12],"target":[0,0,0],"fov":60}},
      "entities":[{"id":1,"name":"Floor","shape":"plane","pos":[0,0,0],"rot":[0,0,0],"scale":[400,1,400],"color":"#7fa86a","pattern":"noise",
      "pattern_color":"#2e4d2266","pattern_scale":0.5,"body":"static"}]}},
      "scripts":{"main.vx":"def start():\n    pass\n\ndef update(dt):\n    pass\n\ndef draw():\n    pass\n"},"assets":{}})");
    p.set("name", name);
    return withId(p);
}

Json withId(const Json& proj) {
    static std::mt19937_64 dice(((uint64_t)std::random_device{}() << 32) ^ std::random_device{}() ^ (uint64_t)std::chrono::system_clock::now().time_since_epoch().count());
    static std::mutex one;
    char id[20];
    { const std::lock_guard<std::mutex> hold(one); snprintf(id, sizeof id, "%016llx", (unsigned long long)dice()); }
    Json p = Json::object();
    if (!proj.has("name")) p.set("uid", id);
    for (auto& [k, v] : proj.fields()) { if (k != "uid") p.set(k, v); if (k == "name") p.set("uid", id); }
    return p;
}

std::string kind(const Json& proj) {
    const std::string k = proj["kind"].str();
    return k == "film" || k == "game" ? k : "";
}

std::string likelyKind(const Json& proj) {
    if (proj["workspace"].str() == "film") return "film";
    if (proj["films"].size() == 0) return "game";
    // films and code that does something: a game with films in between
    if (proj["graphs"].size() > 0) return "game";
    for (const auto& [n, s] : proj["scenes"].fields()) for (const Json& e : s["entities"].items()) if (!e["script"].str().empty()) return "game";
    const std::string code = proj["scripts"]["main.vx"].str();
    return proj["scripts"].size() > 1 || (!code.empty() && code != create("")["scripts"]["main.vx"].str()) ? "game" : "film";
}

void setKind(Json& proj, const std::string& k) {
    proj.set("kind", k == "film" ? "film" : "game");
    proj.remove("workspace");                    // how it was written down before
}

Json& scene(Json& proj, const std::string& name) {
    std::string sn = name.empty() ? proj["settings"]["start_scene"].str("main") : name;
    return proj.ref("scenes").ref(sn);
}

Json* entity(Json& proj, int id, const std::string& sceneName) {
    for (auto& e : scene(proj, sceneName).ref("entities").items()) if ((int)e["id"].num() == id) return &e;
    return nullptr;
}

int nextId(const Json& proj) {
    int m = 0;
    for (auto& [sn, sc] : proj["scenes"].fields()) for (auto& e : sc["entities"].items()) m = std::max(m, (int)e["id"].num());
    return m + 1;
}

Json newEntity(Json& proj, const std::string& shape) {
    Json e = Json::object();
    int id = nextId(proj);
    e.set("id", id);
    std::string nm = shape;
    if (!nm.empty()) nm[0] = (char)std::toupper((unsigned char)nm[0]);
    e.set("name", nm + " " + std::to_string(id));
    e.set("shape", shape);
    Json pos = Json::array(); pos.push(0.0); pos.push(shape == "plane" ? 0.0 : 1.0); pos.push(0.0);
    e.set("pos", pos);
    Json rot = Json::array(); rot.push(0.0); rot.push(0.0); rot.push(0.0);
    e.set("rot", rot);
    Json sc = Json::array();
    double s = shape == "plane" ? 10 : 1;
    sc.push(s); sc.push(1.0); sc.push(s);
    e.set("scale", sc);
    e.set("color", "#e0e0e0");
    e.set("body", shape == "plane" ? "static" : "none");
    return e;
}

Json newEffect(Json& proj, const std::string& effect) {
    Json e = newEntity(proj, effect);
    e.set("shape", "sphere");
    e.set("effect", effect);
    e.set("visible", false);
    Json pos = Json::array(); for (int i = 0; i < 3; i++) pos.push(0.0);
    e.set("pos", pos);
    return e;
}

Json newLiquid(Json& proj, const std::string& liquid) {
    Json e = newEffect(proj, "");
    e.remove("effect");
    e.set("name", liquid);
    e.set("shape", "cube");
    e.set("liquid", liquid);
    return e;
}

bool load(const std::string& path, Json& out, std::string& err) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
    if (!f) { err = "Cannot open " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string src = ss.str();
    try {
        if (path.size() > 3 && path.substr(path.size() - 3) == ".vx") {
            // a script alone → a project with one file main.vx and an empty scene
            out = create("Script");
            scene(out).ref("entities") = Json::array();
            out.ref("scripts").set("main.vx", src);
            return true;
        }
        out = Json::parse(src);
        if (out["format"].str() != "vx-project") { err = "This is not a VX project"; return false; }
        // a panel that looks for one of these must not make the project look changed
        for (const char* k : {"scripts", "assets", "prefabs", "materials", "graphs", "settings"}) if (!out.has(k)) out.set(k, Json::object());
        return true;
    } catch (std::exception& e) {
        err = e.what();
        return false;
    }
}

bool save(const std::string& path, const Json& proj, std::string& err) {
    // first beside the old file, then in its place: a full disk or a crash must not cost the project
    const std::filesystem::path to = std::filesystem::u8path(path), part = std::filesystem::u8path(path + ".part");
    std::error_code ec;
    {
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        if (f) f << proj.dump(2) << "\n";
        f.close();
        if (!f) { err = "Cannot save " + path; std::filesystem::remove(part, ec); return false; }
    }
    std::filesystem::rename(part, to, ec);
    if (ec) { err = "Cannot save " + path + ": " + ec.message(); std::error_code e2; std::filesystem::remove(part, e2); return false; }
    return true;
}

Json check(const Json& proj) {
    Json out = Json::object();
    for (auto& [name, code] : proj["scripts"].fields()) out.set(name, vx::VM::check(code.str()));
    for (auto& [name, g] : proj["graphs"].fields()) {
        std::string err, code = visual::compile(name, g, err);
        out.set("graph " + name, err.empty() ? vx::VM::check(code) : err);
    }
    return out;
}

Json makePrefab(Json& proj, int id, const std::string& sceneName) {
    Json* root = entity(proj, id, sceneName);
    if (!root) return Json();
    // root + all children (recursively), position of the root relative to the prefab = 0
    std::vector<int> ids{id};
    auto& list = scene(proj, sceneName).ref("entities").items();
    for (size_t k = 0; k < ids.size(); k++)
        for (auto& e : list) if ((int)e["parent"].num(0) == ids[k]) ids.push_back((int)e["id"].num());
    Json pf = Json::object(), ents = Json::array();
    for (int i : ids) {
        Json e = *entity(proj, i, sceneName);
        if (i == id) { e.remove("parent"); Json z = Json::array(); z.push(0.0); z.push(0.0); z.push(0.0); e.set("pos", z); }
        ents.push(e);
    }
    pf.set("entities", ents);
    return pf;
}

Json instancePrefab(Json& proj, const std::string& name, V3 at, const std::string& sceneName) {
    const Json& pf = proj["prefabs"][name];
    Json added = Json::array();
    if (!pf.isObj()) return added;
    int next = nextId(proj);
    std::unordered_map<int, int> remap;
    for (auto& e : pf["entities"].items()) remap[(int)e["id"].num()] = next++;
    for (auto& src : pf["entities"].items()) {
        Json e = src;
        e.set("id", remap[(int)src["id"].num()]);
        if (src.has("parent") && remap.count((int)src["parent"].num())) e.set("parent", remap[(int)src["parent"].num()]);
        else {
            Json p = Json::array(); p.push(at.x); p.push(at.y); p.push(at.z);
            e.set("pos", p);
            e.set("prefab", name);
        }
        scene(proj, sceneName).ref("entities").push(e);
        added.push(e["id"]);
    }
    return added;
}

bool isCountry(const std::filesystem::path& folder) {
    std::error_code e;
    return std::filesystem::is_regular_file(folder / "map.json", e) && (std::filesystem::is_directory(folder / "g0", e) || std::filesystem::is_directory(folder / "g1", e));
}

AssetReader folderReader(const std::string& projectPath) {
    std::string dir = assets::dirOf(projectPath);
    AssetReader r = [dir](const std::string& n, std::vector<uint8_t>& out) {
        std::ifstream in(std::filesystem::u8path(dir + n), std::ios::binary | std::ios::ate);
        if (!in) return false;
        const std::streamoff size = in.tellg();
        if (size < 0) return false;                               // a folder
        out.resize((size_t)size);
        in.seekg(0);
        return size == 0 || (bool)in.read((char*)out.data(), size);            // in one piece: letter by letter a gigabyte takes half a minute
    };
    r.stamp = [dir](const std::string& n) -> std::string {
        std::error_code e;
        const std::filesystem::path p = std::filesystem::u8path(dir + n);
        const auto size = std::filesystem::file_size(p, e);
        if (e) return {};
        const auto when = std::filesystem::last_write_time(p, e);
        if (e) return {};
        return p.u8string().empty() ? std::string() : dir + n + "|" + std::to_string(size) + "|" + std::to_string((long long)when.time_since_epoch().count());
    };
    return r;
}

std::string assetKind(const std::string& name) {
    std::string e = assets::ext(name);
    if (e == "glb" || e == "gltf" || e == "obj" || e == "terrain") return "model";
    if (convert::foreign(e)) return "source";
    if (e == "png" || e == "jpg" || e == "jpeg" || e == "tga" || e == "bmp" || e == "gif") return "image";
    if (e == "wav" || e == "mp3" || e == "ogg" || e == "flac") return "sound";
    if (e == "cube") return "look";
    if (e == "hdr") return "sky";
    if (e == "vx") return "script";
    if (e == "unitypackage" || e == "unity" || e == "prefab") return "unity";
    return "other";
}

double changedAt(const std::string& file) {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(std::filesystem::u8path(file), ec);
    return ec ? 0 : (double)std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count();
}

std::string sourcePath(const std::string& projectPath, const std::string& written) {
    const auto p = std::filesystem::u8path(written);
    return p.is_absolute() || projectPath.empty() ? written : assets::dirOf(projectPath) + written;
}

std::string sourceName(const std::string& projectPath, const std::string& file) {
    namespace fs = std::filesystem;
    if (projectPath.empty()) return file;
    std::error_code ec;
    const fs::path rel = fs::absolute(fs::u8path(file), ec).lexically_normal().lexically_relative(fs::absolute(fs::u8path(projectPath), ec).lexically_normal().parent_path());
    if (rel.empty() || *rel.begin() == "..") return file;
    const auto s = rel.generic_u8string();
    return std::string(s.begin(), s.end());
}

static bool tooLarge(size_t bytes, std::string& err) {
    if (bytes <= 24 * 1024 * 1024) return false;
    err = "The file is too large to embed (more than 24 MB) – save the project and add it as a file";
    return true;
}

std::string addFile(Json& proj, const std::string& projectPath, const std::string& name, const std::vector<uint8_t>& bytes, bool embed, const std::string& source, std::string& err) {
    namespace fs = std::filesystem;
    Json a = Json::object();
    a.set("type", assetKind(name));
    if (embed || projectPath.empty()) {
        if (tooLarge(bytes.size(), err)) return "";
        a.set("data", assets::base64Encode(bytes.data(), bytes.size()));
    } else {
        std::error_code ec;
        const fs::path to = fs::u8path(assets::dirOf(projectPath)) / fs::u8path(name), part = fs::u8path(assets::dirOf(projectPath) + name + ".part");
        fs::create_directories(to.parent_path(), ec);
        std::ofstream f(part, std::ios::binary | std::ios::trunc);
        f.write((const char*)bytes.data(), (std::streamsize)bytes.size());
        f.close();
        if (!f) { fs::remove(part, ec); err = "Cannot save " + name; return ""; }
        fs::rename(part, to, ec);
        if (ec) { err = "Cannot save " + name + ": " + ec.message(); fs::remove(part, ec); return ""; }
    }
    if (!source.empty()) { a.set("source", sourceName(projectPath, source)); a.set("source_time", changedAt(source)); }
    proj.ref("assets").set(name, a);
    return name;
}

Brought importUnity(Json& proj, const std::string& projectPath, const std::string& file) {
    Brought b;
    if (projectPath.empty()) { b.error = "Save the project before importing a Unity package"; return b; }
    return importUnity(proj, projectPath, file, convert::readUnity(file));
}

Brought importUnity(Json& proj, const std::string& projectPath, const std::string& file, const convert::UnityResult& r) {
    Brought b;
    if (projectPath.empty()) { b.error = "Save the project before importing a Unity package"; return b; }
    b.notes = r.notes;
    if (!r.error.empty()) { b.error = r.error; return b; }
    std::string stem = file.substr(file.find_last_of("/\\") + 1), folder;
    stem = stem.substr(0, stem.rfind('.'));
    for (char c : stem) folder += (unsigned char)c < 32 || strchr("<>:\"|?*@", c) ? '_' : c;
    folder = "models/" + folder + "/";
    for (const convert::UnityFile& f : r.files) {
        if (addFile(proj, projectPath, folder + f.name, f.data, false, "", b.error).empty()) return b;
        if (assetKind(f.name) == "model") b.models.push_back(folder + f.name);
    }
    for (auto& [name, s] : r.scenes) {
        std::string n = name;
        for (int i = 2; proj["scenes"].has(n); i++) n = name + " " + std::to_string(i);
        Json made = s;
        for (Json& e : made.ref("entities").items()) if (const std::string m = e["model"].str(); !m.empty() && m[0] == '@') e.set("model", folder + m.substr(1));
        proj.ref("scenes").set(n, made);
        b.scenes.push_back(n);
    }
    return b;
}

namespace {
double rounded(double x, double k) { return std::round(x * k) / k; }
Json three(V3 v, double k) { Json a = Json::array(); for (float x : {v.x, v.y, v.z}) a.push(rounded(x, k)); return a; }
/** Turned as the engine turns, looking along +Z, from a place that looks along -Z. */
V3 turnOf(const M4& m) {
    const V3 x = V3(-m.m[0], -m.m[1], -m.m[2]).norm(), y = V3(m.m[4], m.m[5], m.m[6]).norm(), z = V3(-m.m[8], -m.m[9], -m.m[10]).norm();
    const float k = 57.2957795f, s = std::clamp(-z.y, -1.0f, 1.0f);
    if (std::fabs(s) > 0.99999f) return V3(s > 0 ? 90.0f : -90.0f, 0, std::atan2(s > 0 ? -y.x : y.x, x.x) * k * (s > 0 ? 1.0f : -1.0f));
    return V3(std::asin(s) * k, std::atan2(z.x, z.z) * k, std::atan2(x.y, y.y) * k);
}
std::string hexOf(double r, double g, double b) {
    char t[8];
    const auto c = [](double x) { x = std::clamp(x, 0.0, 1.0); return (int)std::lround((x <= 0.0031308 ? x * 12.92 : 1.055 * std::pow(x, 1 / 2.4) - 0.055) * 255); };
    std::snprintf(t, sizeof t, "#%02x%02x%02x", c(r), c(g), c(b));
    return t;
}
/** Keys for everything that moves; one key when it stands. */
void moves(Json& track, const convert::Eye& e, bool lens) {
    Json pos = Json::array(), rot = Json::array(), fov = Json::array(), focus = Json::array(), blur = Json::array();
    V3 last;
    for (size_t i = 0; i < e.keys.size(); i++) {
        const convert::Pose& p = e.keys[i];
        const V3 r = i ? film::nearTurn(turnOf(p.m), last) : turnOf(p.m);
        last = r;
        const auto key = [&](Json& to, Json v) { Json k = Json::object(); k.set("t", rounded(p.t, 1e5)); k.set("v", v); k.set("ease", "linear"); to.push(k); };
        key(pos, three(V3(p.m.m[12], p.m.m[13], p.m.m[14]), 1e5)); key(rot, three(r, 1e4));
        if (!lens) continue;
        key(fov, rounded(p.fov, 1e4)); key(focus, rounded(p.focus, 1e4)); key(blur, rounded(std::clamp(p.blur / 0.022, 0.0, 1.0), 1e4));
    }
    Json& c = track.ref("curves");
    if (!c.isObj()) c = Json::object();
    const auto put = [&](const char* n, Json& k, double error) {
        film::thin(k, error);
        if (k.size() == 2 && k[0]["v"].same(k[1]["v"])) k.erase(1);
        c.set(n, k);
    };
    put("pos", pos, 2e-4); put("rot", rot, 4e-3);
    if (!lens) return;
    put("fov", fov, 4e-3);
    if (e.keys[0].focus > 0) { put("focus", focus, 2e-3); put("blur", blur, 1e-3); }
}
}  // namespace

std::string filmOf(Json& proj, const std::string& name, const std::string& model, const convert::Stage& s, const std::string& sceneName) {
    std::string in = sceneName.empty() ? proj["settings"]["start_scene"].str("main") : sceneName;
    if (!proj["scenes"].has(in) || proj["scenes"][in]["entities"].size()) {
        in = name;
        for (int i = 2; proj["scenes"].has(in); i++) in = name + " " + std::to_string(i);
        Json n = create("")["scenes"]["main"];
        n.set("entities", Json::array());
        proj.ref("scenes").set(in, n);
    }
    if (!proj["films"].isObj()) proj.set("films", Json::object());
    std::string title = name;
    for (int i = 2; proj["films"].has(title); i++) title = name + " " + std::to_string(i);
    Json f = film::make(in);
    f.set("fps", rounded(s.fps, 1e4)); f.set("length", rounded(std::max(0.04, s.length), 1e5));
    Json size = Json::array();
    size.push(std::clamp(s.width, 16, 16384)); size.push(std::clamp(s.height, 16, 16384));
    f.set("size", size);

    // the sky as it was: a plain colour, or a real one where a picture or a model of the sky stood
    Json& env = proj.ref("scenes").ref(in).ref("environment");
    const std::string sky = hexOf(s.sky[0], s.sky[1], s.sky[2]);
    env.set("real_sky", s.realSky); env.set("auto_exposure", s.realSky ? 0.5 : 0.0); env.set("clouds", s.realSky ? env["clouds"].num(0) : 0.0);
    if (!s.realSky) { for (const char* k : {"sky_top", "sky_bottom", "ambient"}) env.set(k, sky); env.remove("fog"); env.set("sun_power", 0); }

    int id = nextId(proj);
    std::vector<Json> made;
    Json thing = Json::object();
    thing.set("id", id); thing.set("name", name); thing.set("model", model);
    for (const char* k : {"pos", "rot"}) thing.set(k, three(V3(), 1));
    thing.set("scale", three(V3(1, 1, 1), 1));
    made.push_back(thing);
    if (!s.clip.empty()) {
        Json bar = Json::object();
        bar.set("t", 0); bar.set("len", rounded(s.length, 1e5)); bar.set("clip", s.clip); bar.set("loop", false); bar.set("fade", 0);
        Json& t = film::objectTrack(f, id);
        t.set("clips", Json::array());
        t.ref("clips").push(bar);
    }
    // light: what a surface gets in the other program, in the numbers of this one
    bool sun = false;
    for (const convert::Lamp& l : s.lamps) {
        const M4& m = l.eye.keys[0].m;
        const double most = std::max({(double)l.color[0], (double)l.color[1], (double)l.color[2], 1e-6}), power = l.power * most;
        const std::string colour = hexOf(l.color[0] / most, l.color[1] / most, l.color[2] / most);
        if (l.kind == 1) {
            if (sun) continue;                                  // there is one sun
            sun = true;
            const V3 d = V3(-m.m[8], -m.m[9], -m.m[10]).norm();
            env.set("sun", three(d, 1e4)); env.set("sun_color", colour); env.set("sun_power", rounded(std::clamp(power / 3.96, 0.0, 20.0), 1e3));
            continue;
        }
        const double strong = std::min(5000.0, power / (l.kind == 4 ? 50.3 : 201.0));
        Json e = Json::object();
        e.set("id", ++id); e.set("name", l.eye.name); e.set("pos", three(V3(m.m[12], m.m[13], m.m[14]), 1e5)); e.set("rot", three(turnOf(m), 1e4));
        e.set("light", l.kind == 0 ? "point" : "spot"); e.set("light_color", colour); e.set("intensity", rounded(strong, 1e4)); e.set("range", rounded(std::clamp(std::sqrt(strong * 16 / 0.004), 2.0, 200.0), 10));
        if (l.kind) e.set("spot_angle", l.kind == 4 ? 165.0 : rounded(std::clamp((double)l.angle, 1.0, 170.0), 100));
        made.push_back(e);
        if (std::any_of(l.eye.keys.begin(), l.eye.keys.end(), [&](const convert::Pose& k) { for (int i = 0; i < 16; i++) if (std::fabs(k.m.m[i] - m.m[i]) > 1e-5f) return true; return false; })) moves(film::objectTrack(f, id), l.eye, false);
    }
    Json& all = proj.ref("scenes").ref(in).ref("entities");
    if (!all.isArr()) all = Json::array();
    for (Json& e : made) all.push(e);

    Json cuts = Json::array();
    const auto cut = [&](double t, const std::string& camera) { Json c = Json::object(); c.set("t", rounded(t, 1e5)); c.set("camera", camera); cuts.push(c); };
    if (!s.cameras.empty()) {
        if (s.cuts.empty() || s.cuts[0].first > 1e-6) cut(0, s.cameras[0].name);
        for (const auto& [t, c] : s.cuts) if (t < s.length && (!cuts.size() || cuts[cuts.size() - 1]["camera"].str() != c)) cut(t, c);
        film::barTrack(f, "cuts").set("cuts", cuts);
    }
    for (const convert::Eye& e : s.cameras) moves(film::cameraTrack(f, e.name), e, true);
    if (!s.cameras.empty()) {                                   // what one sees in the scene itself
        const M4& m = s.cameras[0].keys[0].m;
        const V3 p(m.m[12], m.m[13], m.m[14]), d = V3(-m.m[8], -m.m[9], -m.m[10]).norm();
        Json c = Json::object();
        c.set("pos", three(p, 1e3)); c.set("target", three(p + d * 5, 1e3)); c.set("fov", rounded(s.cameras[0].keys[0].fov, 100));
        env.set("camera", c);
    }
    proj.ref("films").set(title, f);
    return title;
}

std::string openAnimation(Json& proj, const std::string& projectPath, const std::string& file, std::vector<std::string>& notes, std::string& err) {
    const convert::Converted c = convert::toFilm(file);
    notes = c.notes;
    if (!(err = c.error).empty()) return "";
    const auto u = std::filesystem::u8path(file).stem().u8string();
    const std::string stem(u.begin(), u.end()), model = addFile(proj, projectPath, "models/" + stem + ".glb", c.glb, false, file, err);
    if (model.empty()) return "";
    proj.ref("assets").ref(model).set("film", true);            // when the file changes, it is read this way again
    return filmOf(proj, stem, model, c.stage);
}

std::string newAnimation(const std::string& file, const std::string& projectPath, std::vector<std::string>& notes) {
    const auto u = std::filesystem::u8path(projectPath).stem().u8string();
    Json p = create(std::string(u.begin(), u.end()));
    scene(p).ref("entities") = Json::array();
    setKind(p, "film");
    std::string err;
    openAnimation(p, projectPath, file, notes, err);
    if (err.empty()) save(projectPath, p, err);
    return err;
}

std::string importAsset(Json& proj, const std::string& projectPath, const std::string& file, bool embed, std::string& err) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (assetKind(file) == "unity") {
        const Brought b = importUnity(proj, projectPath, file);
        err = b.error;
        return !err.empty() ? "" : !b.models.empty() ? b.models[0] : !b.scenes.empty() ? b.scenes[0] : "models";
    }
    if (convert::foreign(assets::ext(file))) {                   // a model of another program becomes .glb
        const convert::Converted c = convert::toGlb(file);
        if (!c.error.empty()) { err = c.error; return ""; }
        const auto stem = fs::u8path(file).stem().u8string();
        return addFile(proj, projectPath, "models/" + std::string(stem.begin(), stem.end()) + ".glb", c.glb, embed, file, err);
    }
    fs::path src = fs::u8path(file);
    std::ifstream in(src, std::ios::binary);
    if (!in) { err = "Cannot open " + file; return ""; }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string kind = assetKind(file);
    std::string folder = kind == "model" ? "models/" : kind == "image" ? "textures/" : kind == "sound" ? "sounds/" : kind == "look" ? "looks/" : kind == "sky" ? "skies/" : "files/";
    std::string name = folder + src.filename().string();
    Json a = Json::object();
    a.set("type", kind);
    if (embed || projectPath.empty()) {
        if (tooLarge(bytes.size(), err)) return "";
        a.set("data", assets::base64Encode(bytes.data(), bytes.size()));
    } else {
        fs::path dst = fs::path(assets::dirOf(projectPath)) / name;
        fs::create_directories(dst.parent_path(), ec);
        if (fs::absolute(src, ec) != fs::absolute(dst, ec)) fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        if (ec) { err = "Copying: " + ec.message(); return ""; }
        // .gltf model: .bin files and textures from the same folder
        if (assets::ext(file) == "gltf") {
            for (auto& f : fs::directory_iterator(src.parent_path(), ec)) {
                std::string e2 = assets::ext(f.path().string());
                if (e2 == "bin" || assetKind(f.path().string()) == "image")
                    fs::copy_file(f.path(), dst.parent_path() / f.path().filename(), fs::copy_options::overwrite_existing, ec);
            }
        }
        if (assets::ext(file) == "obj") {
            for (auto& f : fs::directory_iterator(src.parent_path(), ec)) {
                std::string e2 = assets::ext(f.path().string());
                if (e2 == "mtl" || assetKind(f.path().string()) == "image")
                    fs::copy_file(f.path(), dst.parent_path() / f.path().filename(), fs::copy_options::overwrite_existing, ec);
            }
        }
    }
    proj.ref("assets").set(name, a);
    return name;
}

}  // namespace project

static Json ok() { Json r = Json::object(); r.set("ok", true); return r; }
static Json fail(const std::string& e) { Json r = Json::object(); r.set("ok", false); r.set("error", e); return r; }

Json Api::handle(const Json& c) {
    std::string cmd = c["cmd"].str();
    try {
        if (cmd == "help") {
            Json r = ok();
            r.set("commands", "new{name} open{path} save{path?} get_project set_project{project} list add{entity} set{id,entity} remove{id} "
                              "env{environment} set_script{file,code} get_script{file} delete_script{file} check run{frames,keys,screenshot,width,height} "
                              "screenshot{path,edit,width,height} assets import_asset{file,embed} add_asset{name,data_base64} remove_asset{name} "
                              "scenes add_scene{name} set_start_scene{name} prefabs make_prefab{id,name} delete_prefab{name} "
                              "graph_nodes set_graph{name,graph} get_graph{name}");
            return r;
        }
        if (cmd == "new") { proj = project::create(c["name"].str("New project")); path.clear(); return ok(); }
        if (cmd == "open") {
            std::string err;
            if (!project::load(c["path"].str(), proj, err)) return fail(err);
            path = c["path"].str();
            return ok();
        }
        if (cmd == "save") {
            std::string p = c["path"].str(path);
            if (p.empty()) return fail("Podaj path");
            std::string err;
            if (!project::save(p, proj, err)) return fail(err);
            path = p;
            return ok();
        }
        if (cmd == "get_project") { Json r = ok(); r.set("project", proj); return r; }
        if (cmd == "set_project") {
            if (c["project"]["format"].str() != "vx-project") return fail("project: no format=vx-project");
            proj = c["project"];
            return ok();
        }
        if (cmd == "list") {
            Json r = ok(), list = Json::array();
            for (auto& e : project::scene(proj)["entities"].items()) {
                Json x = Json::object();
                x.set("id", e["id"]); x.set("name", e["name"]); x.set("shape", e["shape"]); x.set("pos", e["pos"]); x.set("script", e["script"]);
                list.push(x);
            }
            r.set("entities", list);
            return r;
        }
        if (cmd == "add") {
            Json e = project::newEntity(proj, c["entity"]["shape"].str("cube"));
            for (auto& [k, v] : c["entity"].fields()) if (k != "id") e.set(k, v);
            int id = (int)e["id"].num();
            project::scene(proj).ref("entities").push(e);
            Json r = ok(); r.set("id", id); return r;
        }
        if (cmd == "set") {
            Json* e = project::entity(proj, (int)c["id"].num());
            if (!e) return fail("There is no object with id " + std::to_string((int)c["id"].num()));
            for (auto& [k, v] : c["entity"].fields()) if (k != "id") e->set(k, v);
            return ok();
        }
        if (cmd == "remove") {
            auto& list = project::scene(proj).ref("entities").items();
            int id = (int)c["id"].num();
            for (size_t i = 0; i < list.size(); i++) if ((int)list[i]["id"].num() == id) { list.erase(list.begin() + i); return ok(); }
            return fail("There is no such object");
        }
        if (cmd == "env") {
            Json& env = project::scene(proj).ref("environment");
            for (auto& [k, v] : c["environment"].fields()) env.set(k, v);
            return ok();
        }
        if (cmd == "set_script") {
            std::string f = c["file"].str();
            if (f.empty()) return fail("file: the name of a script, for example main.vx");
            proj.ref("scripts").set(f, c["code"].str());
            Json r = ok();
            std::string err = vx::VM::check(c["code"].str());
            if (!err.empty()) r.set("syntax_error", err);
            return r;
        }
        if (cmd == "assets") {
            Json r = ok(), list = Json::array();
            for (auto& [n, a] : proj["assets"].fields()) {
                Json x = Json::object();
                x.set("name", n); x.set("type", a["type"].str(project::assetKind(n))); x.set("embedded", a["data"].isStr());
                list.push(x);
            }
            r.set("assets", list);
            return r;
        }
        if (cmd == "import_asset") {
            std::string err, name = project::importAsset(proj, path, c["file"].str(), c["embed"].boolean(path.empty()), err);
            if (name.empty()) return fail(err);
            Json r = ok(); r.set("name", name); return r;
        }
        if (cmd == "add_asset") {
            std::string n = c["name"].str();
            if (!assets::safeName(n)) return fail("Bad asset name (relative, without ..)");
            Json a = Json::object();
            a.set("type", project::assetKind(n));
            a.set("data", c["data_base64"].str());
            proj.ref("assets").set(n, a);
            return ok();
        }
        if (cmd == "remove_asset") { proj.ref("assets").remove(c["name"].str()); return ok(); }
        if (cmd == "scenes") {
            Json r = ok(), list = Json::array();
            for (auto& [n, sc] : proj["scenes"].fields()) list.push(n);
            r.set("scenes", list);
            r.set("start_scene", proj["settings"]["start_scene"].str("main"));
            return r;
        }
        if (cmd == "add_scene") {
            std::string n = c["name"].str();
            if (n.empty() || proj["scenes"].has(n)) return fail("Give a new name for the scene");
            Json sc = project::scene(proj);   // a copy of the environment of the current scene, without objects
            sc.set("entities", Json::array());
            proj.ref("scenes").set(n, sc);
            return ok();
        }
        if (cmd == "set_start_scene") {
            if (!proj["scenes"].has(c["name"].str())) return fail("There is no such scene");
            proj.ref("settings").set("start_scene", c["name"].str());
            return ok();
        }
        if (cmd == "prefabs") {
            Json r = ok(), list = Json::array();
            for (auto& [n, p] : proj["prefabs"].fields()) list.push(n);
            r.set("prefabs", list);
            return r;
        }
        if (cmd == "make_prefab") {
            Json pf = project::makePrefab(proj, (int)c["id"].num());
            if (!pf.isObj()) return fail("There is no object with id " + std::to_string((int)c["id"].num()));
            std::string n = c["name"].str(pf["entities"][0]["name"].str("Prefab"));
            proj.ref("prefabs").set(n, pf);
            Json r = ok(); r.set("name", n); return r;
        }
        if (cmd == "delete_prefab") { proj.ref("prefabs").remove(c["name"].str()); return ok(); }
        if (cmd == "graph_nodes") { Json r = ok(); r.set("nodes", visual::defsJson()); return r; }
        if (cmd == "set_graph") {
            if (!c["graph"].isObj()) return fail("Give a graph: {nodes:[...], links:[...]}");
            proj.ref("graphs").set(c["name"].str("graph"), c["graph"]);
            std::string err, code = visual::compile(c["name"].str("graph"), c["graph"], err);
            Json r = err.empty() ? ok() : fail(err);
            r.set("class", visual::className(c["name"].str("graph")));
            r.set("code", code);
            return r;
        }
        if (cmd == "get_graph") { Json r = ok(); r.set("graph", proj["graphs"][c["name"].str()]); return r; }
        if (cmd == "get_script") { Json r = ok(); r.set("code", proj["scripts"][c["file"].str()]); return r; }
        if (cmd == "delete_script") { proj.ref("scripts").remove(c["file"].str()); return ok(); }
        if (cmd == "check") { Json r = ok(); r.set("scripts", project::check(proj)); return r; }
        if (cmd == "run" || cmd == "screenshot") {
            int w = (int)c["width"].num(720), h = (int)c["height"].num(1280);
            int frames = (int)c["frames"].num(cmd == "run" ? 120 : 1);
            bool edit = c["edit"].boolean(false);
            Engine eng;
            eng.setTouchUi(c["touch_ui"].boolean(false));
            if (!path.empty()) eng.setAssetReader(project::folderReader(path));
            std::string err = eng.loadProject(proj, edit);
            std::vector<uint8_t> px;
            for (int i = 0; i < frames && err.empty(); i++) {
                Input in;
                // control input: {"keys": ["right","space"]} for the whole test or {"timeline":[{"from":0,"to":30,"keys":[...]}]}
                for (auto& k : c["keys"].items()) in.keysDown.push_back(k.str());
                for (auto& t : c["timeline"].items())
                    if (i >= t["from"].num() && i < t["to"].num(1e9)) {
                        for (auto& k : t["keys"].items()) in.keysDown.push_back(k.str());
                        if (t["mouse"].size() == 2) { in.mouseX = (float)t["mouse"][0].num(); in.mouseY = (float)t["mouse"][1].num(); }        // in pixels; "click": the left button is down
                        in.mouse[0] |= t["click"].boolean(false);
                    }
                eng.frame(1.0f / 60, w, h, in);
                if (!eng.error().empty()) err = eng.error();
            }
            Json r = Json::object();
            r.set("ok", err.empty());
            if (!err.empty()) r.set("error", err);
            Json log = Json::array();
            for (auto& l : eng.log()) log.push(l);
            r.set("log", log);
            r.set("entities", (double)eng.entityCount());
            std::string shot = c["screenshot"].str(c["path"].str());
            if (!shot.empty() && render) {
                px = render(eng, w, h);
                if (!px.empty() && writePng(shot, w, h, px.data(), false)) r.set("screenshot", shot);
            }
            return r;
        }
        return fail("Unknown command '" + cmd + "' (try {\"cmd\":\"help\"})");
    } catch (std::exception& e) {
        return fail(e.what());
    }
}

}  // namespace vxe
