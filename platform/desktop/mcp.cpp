#include "mcp.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "../../src/app/exporter.h"
#include "../../src/app/filmmaker.h"
#include "../../src/app/project.h"
#include "../../src/app/visual.h"
#include "../../src/core/png.h"
#include "editor.h"
#include "screen.h"
#include "vx_lang.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {

const char* const VERSIONS[] = {"2026-07-28", "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

const char* const GUIDE = "VX Engine is a 2D/3D game engine. A project (.vxp) has scenes with objects, scripts in VX (a language with the syntax of Python), blueprints, assets and films. "
    "Begin with project_open or project_new. Coordinates: metres, y is up, rotations in degrees. Look at your work with picture (a scene), game_run (runs the game and returns its log, errors and a picture) "
    "and film_picture. Every change is saved at once and an open editor shows it. language_help lists all functions of scripts; look there before you write one.";

struct Tool { const char *name, *title, *about, *schema; bool reads; };

// A schema is short on purpose: every model reads all of it before every conversation.
const Tool TOOLS[] = {
    {"project_new", "New project", "Makes a project and opens it. template: empty3d or the file name of an example (see project_list).",
     R"({"type":"object","properties":{"name":{"type":"string"},"template":{"type":"string"}},"required":["name"]})", false},
    {"project_open", "Open a project", "Opens a .vxp file. The path is relative to the folder of projects, or absolute inside of it.", R"({"type":"object","properties":{"path":{"type":"string"}},"required":["path"]})", false},
    {"project_list", "Projects", "The projects in the folder, and the examples that can be templates.", R"({"type":"object","properties":{}})", true},
    {"project_info", "What is in the project", "Scenes with their objects (id, name, kind, position), scripts, assets, films, prefabs and mistakes in scripts.", R"({"type":"object","properties":{}})", true},
    {"objects_get", "Read objects", "All fields of objects. Without ids: all objects of the scene, and its environment (sky, sun, fog, picture).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"ids":{"type":"array","items":{"type":"integer"}}}})", true},
    {"objects_add", "Add objects", "Adds objects to a scene and returns their ids. Fields: name, shape (cube sphere plane cylinder cone pyramid disc torus capsule water decal) or model (an asset), pos, rot, scale [x,y,z], color \"#rrggbb\", "
     "texture, normal_map, height_map (white is high) with relief (depth 0-1), roughness, metal, emissive, coat (varnish 0-1), light_through (leaves, skin, wax 0-1), velvet (cloth 0-1), pattern (checker grid noise stripes bricks wood tiles stone concrete metal), pattern_color, pattern_scale, body (none static dynamic kinematic character), mass, bounce, friction, light (point spot) with light_color, intensity, range, spot_angle (without a shape only the light is seen), "
     "parent (id), script (name of a class), tag, visible, shadow, animation (a clip of the model), sound.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"objects":{"type":"array","items":{"type":"object"}}},"required":["objects"]})", false},
    {"objects_change", "Change objects", "Changes fields of objects; what is not given stays. null removes a field. The fields are those of objects_add.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"changes":{"type":"array","items":{"type":"object","properties":{"id":{"type":"integer"}},"required":["id"]}}},"required":["changes"]})", false},
    {"objects_remove", "Remove objects", "Removes objects from a scene.", R"({"type":"object","properties":{"scene":{"type":"string"},"ids":{"type":"array","items":{"type":"integer"}}},"required":["ids"]})", false},
    {"world_set", "Sky, light, picture", "Changes the environment of a scene: real_sky (true: the sky of the earth for the place of the sun, with dust and clouds 0-1), auto_exposure (0-1), sky_top, sky_bottom, sun [x,y,z] (where the light goes), sun_color, sun_power, ambient, fog [color, from, to], haze, rain and wet (0-1), clouds, exposure, local_light and surface_life (0-1), contrast, saturation, bloom, vignette, grain, look (cinema blockbuster golden nordic faded bleach noir night vivid, or a .cube file) with look_power, halation, flare, streaks and fringe (0-1), "
     "gravity, shadows, camera {pos, target, fov} (where a game begins).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"environment":{"type":"object"}},"required":["environment"]})", false},
    {"scene_add", "New scene", "Adds an empty scene. start: the game begins with it.", R"({"type":"object","properties":{"name":{"type":"string"},"start":{"type":"boolean"}},"required":["name"]})", false},
    {"script_read", "Read a script", "The code of a script of the project.", R"({"type":"object","properties":{"file":{"type":"string"}},"required":["file"]})", true},
    {"script_write", "Write a script", "Writes a script and checks it. main.vx has start(), update(dt), draw(); other files have classes: class Name(Behaviour) with start(self), update(self, dt), on_collision(self, other), and self.entity.",
     R"({"type":"object","properties":{"file":{"type":"string"},"code":{"type":"string"}},"required":["file","code"]})", false},
    {"language_help", "Functions of VX", "The functions and fields that scripts have, those with `search` in them, or all.", R"({"type":"object","properties":{"search":{"type":"string"}}})", true},
    {"blueprint_nodes", "Nodes of blueprints", "The nodes for blueprints with their pins, those with `search` in them.", R"({"type":"object","properties":{"search":{"type":"string"}},"required":["search"]})", true},
    {"blueprint_write", "Write a blueprint", "Writes a visual script {nodes:[{id,type,x,y,in:{},params:{}}], links:[{from,out,to,in}]} and returns the code it becomes. Objects get it with script: Graph_<name>.",
     R"({"type":"object","properties":{"name":{"type":"string"},"graph":{"type":"object"}},"required":["name","graph"]})", false},
    {"game_run", "Run the game", "Plays the game without a window and returns its log, errors, the objects at the end and a picture. keys: held down the whole time (left right up down space w a s d …); timeline: [{from, to (seconds), keys}].",
     R"({"type":"object","properties":{"scene":{"type":"string"},"seconds":{"type":"number"},"keys":{"type":"array","items":{"type":"string"}},"timeline":{"type":"array","items":{"type":"object"}},"picture":{"type":"boolean"},"save":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"}}})", true},
    {"picture", "Picture of a scene", "A picture of a scene as it is in the editor, from the start camera or from `from` towards `to`. save: also as this .png file in the project (so have game_run and film_picture).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"from":{"type":"array","items":{"type":"number"}},"to":{"type":"array","items":{"type":"number"}},"fov":{"type":"number"},"save":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"}}})", true},
    {"asset_import", "Import a file", "Copies a model (.glb .gltf .obj), picture or sound into the project and returns its name. .blend .fbx .stl .ply (with Blender installed also .usd .abc) become .glb; a .unitypackage, or a .prefab or .unity file in its project of Unity, brings its models and scenes.", R"({"type":"object","properties":{"file":{"type":"string"}},"required":["file"]})", false},
    {"film_get", "Read a film", "The films of the project, or everything in one of them.", R"({"type":"object","properties":{"name":{"type":"string"}}})", true},
    {"film_edit", "Make or change a film", "Makes a film when it is missing. settings: length (s), fps, size [w,h], samples (pictures for a frame: 16 good, 64 for lens blur), shutter (degrees), scene. "
     "keys: [{object: id | camera: name | world: true, property, time, value, ease}]; ease of the way to the next key: smooth linear hold in out inout back bounce elastic. Properties of objects: pos rot scale color visible emissive roughness metal intensity …; "
     "of cameras: pos rot fov focus (m) blur (lens, cm); of the world: exposure sun_power sky_top … and fade (1 = black). look_at: [{camera, object}]. cuts: [{t, camera, blend}], clips: [{object, t, len, clip, speed, fade, loop}] (animations of a model), "
     "sounds: [{t, file, volume}], texts: [{t, len, text, x, y, size (% of the height), color, fade}] replace the ones that are there. remove_keys: [{object|camera|world, property, time}]; without a time all of them.",
     R"({"type":"object","properties":{"name":{"type":"string"},"settings":{"type":"object"},"keys":{"type":"array","items":{"type":"object"}},"remove_keys":{"type":"array","items":{"type":"object"}},"look_at":{"type":"array","items":{"type":"object"}},"cuts":{"type":"array","items":{"type":"object"}},"clips":{"type":"array","items":{"type":"object"}},"sounds":{"type":"array","items":{"type":"object"}},"texts":{"type":"array","items":{"type":"object"}}},"required":["name"]})", false},
    {"film_physics", "Record physics into a film", "Lets objects fall and collide from `from` to `to` seconds and writes the movement as keys. Without objects: all with a dynamic body.",
     R"({"type":"object","properties":{"name":{"type":"string"},"objects":{"type":"array","items":{"type":"integer"}},"from":{"type":"number"},"to":{"type":"number"}},"required":["name"]})", false},
    {"film_picture", "Frames of a film", "How the film looks at some moments (at most 6), through its cameras.",
     R"({"type":"object","properties":{"name":{"type":"string"},"times":{"type":"array","items":{"type":"number"}},"save":{"type":"string"},"width":{"type":"integer"}},"required":["name","times"]})", true},
    {"film_video", "Make a video", "Begins to make the video of a film (file inside of the project: .mp4 .mov .webm .mkv .gif .avi or .png) and returns at once. codec for .mp4: h264, h265 or av1. Ask film_video_status until it is ready.",
     R"({"type":"object","properties":{"name":{"type":"string"},"file":{"type":"string"},"codec":{"type":"string"},"level":{"type":"integer","description":"0 low … 2 high, 3 ultra"},"rays":{"type":"string","enum":["off","minimum","medium","high","ultra","path"],"description":"ray tracing of the film; path is path tracing, the most real and the slowest. Without it: ultra at level 3, otherwise off"},"ray_options":{"type":"array","items":{"type":"string"},"description":"sun, lamps, reflections, light and the extras haze, mirrors, glass, corners, soft_lamps, rooms; -name turns one off"},"quality":{"type":"integer"},"width":{"type":"integer"},"height":{"type":"integer"},"samples":{"type":"integer"}},"required":["name"]})", false},
    {"film_video_status", "Is the video ready?", "Waits up to 20 seconds for the video and says how far it is. stop: gives it up.", R"({"type":"object","properties":{"stop":{"type":"boolean"}}})", true},
    {"game_export", "Export the game", "The finished game as one file for windows, linux or android, in the folder build of the project.", R"({"type":"object","properties":{"target":{"type":"string","enum":["windows","linux","android"]}},"required":["target"]})", false},
};

struct Fail { std::string why; };

class Server {
public:
    Server(const std::string& folder, gpu::Api a) : api(a) {
        std::error_code ec;
        root = fs::weakly_canonical(fs::absolute(fs::u8path(folder), ec), ec);
        if (fs::is_regular_file(root, ec)) { const fs::path p = root; root = root.parent_path(); try { open(p); } catch (Fail&) {} }
    }
    ~Server() { stopVideo(); }

    /** One message; Null: nothing to answer. */
    Json handle(const Json& m) {
        const std::string method = m["method"].str();
        if (!m.has("id")) return Json();                                    // a notification
        const Json& params = m["params"];
        Json r = Json::object();
        r.set("jsonrpc", "2.0");
        r.set("id", m["id"]);
        const auto error = [&](int code, const std::string& text) { Json e = Json::object(); e.set("code", code); e.set("message", text); r.set("error", e); };
        const std::string wants = params["_meta"]["io.modelcontextprotocol/protocolVersion"].str();
        if (!wants.empty() && std::find(std::begin(VERSIONS), std::end(VERSIONS), wants) == std::end(VERSIONS)) {
            error(-32022, "This version of the protocol is not known here");
            Json d = Json::object();
            d.set("supported", versions());
            d.set("requested", wants);
            r.ref("error").set("data", d);
            return r;
        }
        Json out = Json::object();
        out.set("resultType", "complete");
        Json info = Json::object();
        info.set("name", "vexa"); info.set("title", "VX Engine"); info.set("version", VXE_VERSION);
        Json can = Json::object();
        can.set("tools", Json::object());
        if (method == "initialize") {
            const std::string v = params["protocolVersion"].str();
            const bool known = std::find(std::begin(VERSIONS) + 1, std::end(VERSIONS), v) != std::end(VERSIONS);
            out.set("protocolVersion", known ? v : VERSIONS[1]);            // the newest version that begins this way
            out.set("capabilities", can);
            out.set("serverInfo", info);
            out.set("instructions", GUIDE);
        } else if (method == "server/discover") {
            Json meta = Json::object();
            meta.set("io.modelcontextprotocol/serverInfo", info);
            out.set("_meta", meta);
            out.set("supportedVersions", versions());
            out.set("capabilities", can);
            out.set("instructions", GUIDE);
            out.set("ttlMs", 3600000); out.set("cacheScope", "public");
        } else if (method == "ping") {}
        else if (method == "tools/list") {
            Json all = Json::array();
            for (const Tool& t : TOOLS) {
                Json x = Json::object(), hints = Json::object();
                x.set("name", t.name); x.set("title", t.title); x.set("description", t.about); x.set("inputSchema", Json::parse(t.schema));
                hints.set("title", t.title); hints.set("readOnlyHint", t.reads); hints.set("destructiveHint", std::string(t.name) == "objects_remove"); hints.set("openWorldHint", false);
                x.set("annotations", hints);
                all.push(x);
            }
            out.set("tools", all);
            out.set("ttlMs", 3600000); out.set("cacheScope", "public");
        } else if (method == "tools/call") {
            content = Json::array();
            const std::string name = params["name"].str();
            if (std::none_of(std::begin(TOOLS), std::end(TOOLS), [&](const Tool& t) { return name == t.name; })) { error(-32602, "There is no tool " + name); return r; }
            try { text(call(name, params["arguments"]).dump()); }
            catch (Fail& f) { content = Json::array(); text(f.why); out.set("isError", true); }
            catch (std::exception& e) { content = Json::array(); text(std::string("Something went wrong: ") + e.what()); out.set("isError", true); }
            out.set("content", content);
        } else { error(-32601, "There is no method " + method); return r; }
        r.set("result", out);
        return r;
    }

private:
    gpu::Api api;
    fs::path root, file;                    // `file`: the open project
    fs::file_time_type seen{};
    Json proj;
    Json content;
    std::unique_ptr<gpu::Device> dev;
    std::unique_ptr<SceneRenderer> renderer;
    // a video is made beside everything else, with a device of its own
    struct Work { std::thread thread; std::atomic<bool> stop{false}, ready{false}; std::atomic<int> frame{0}, frames{0}; std::atomic<double> left{0}; std::string out, says, error; };
    std::unique_ptr<Work> video;

    static Json versions() { Json v = Json::array(); for (const char* x : VERSIONS) v.push(x); return v; }
    void text(const std::string& t) { Json x = Json::object(); x.set("type", "text"); x.set("text", t); content.push(x); }
    std::string keepAs;                     // the pictures of this call go into this file too, as .png
    int kept = 0;
    void image(const std::vector<uint8_t>& px, int w, int h) {
        if (!keepAs.empty()) {
            fs::path p = inside(keepAs, file.parent_path());
            std::error_code ec;
            if (kept++) p.replace_filename(fs::u8path(utf8(p.stem()) + "_" + std::to_string(kept)));
            p.replace_extension(".png");
            fs::create_directories(p.parent_path(), ec);
            if (!writePng(utf8(p), w, h, px.data(), false)) throw Fail{"This picture cannot be written: " + utf8(p)};
            text("Saved: " + utf8(p));
        }
        const std::string j = jpeg(px.data(), w, h, 82);
        Json x = Json::object();
        x.set("type", "image"); x.set("data", assets::base64Encode((const uint8_t*)j.data(), j.size())); x.set("mimeType", "image/jpeg");
        content.push(x);
    }

    // ---- files
    /** A path inside of the folder that was given to the server; anything else is refused. */
    fs::path inside(const std::string& name, const fs::path& base) {
        std::error_code ec;
        fs::path p = fs::u8path(name);
        if (p.is_relative()) p = base / p;
        p = fs::weakly_canonical(p, ec);
        const fs::path rel = p.lexically_relative(root);
        if (ec || rel.empty() || *rel.begin() == "..") throw Fail{"This path is outside of the folder of this server (" + utf8(root) + ")"};
        return p;
    }
    void open(const fs::path& p) {
        std::string err;
        Json j;
        if (!project::load(utf8(p), j, err)) throw Fail{err};
        proj = j;
        file = p;
        std::error_code ec;
        seen = fs::last_write_time(file, ec);
    }
    /** Before every tool: the editor may have saved in the meantime. */
    void fresh() {
        if (file.empty()) throw Fail{"No project is open: project_open or project_new first"};
        std::error_code ec;
        const auto t = fs::last_write_time(file, ec);
        if (!ec && t != seen) open(file);
    }
    void keep() {
        std::string err;
        if (!project::save(utf8(file), proj, err)) throw Fail{err};
        std::error_code ec;
        seen = fs::last_write_time(file, ec);
    }
    AssetReader reader() const { return project::folderReader(utf8(file)); }
    std::string sceneOf(const Json& a) {
        const std::string s = a["scene"].str(proj["settings"]["start_scene"].str("main"));
        if (!proj["scenes"].has(s)) throw Fail{"There is no scene " + s};
        return s;
    }
    static Json done() { Json r = Json::object(); r.set("ok", true); return r; }

    // ---- pictures
    SceneRenderer& drawing() {
        if (!dev) {
            std::string e;
            dev = makeDevice(nullptr, api, e);
            if (!dev) throw Fail{"No pictures here: " + e};
        }
        if (!renderer) renderer = std::make_unique<SceneRenderer>(*dev);
        return *renderer;
    }
    static std::pair<int, int> sizeOf(const Json& a, int w, int h) { return {(int)std::clamp(a["width"].num(w), 64.0, 1920.0), (int)std::clamp(a["height"].num(h), 64.0, 1920.0)}; }
    void shoot(Engine& eng, int w, int h) {
        SceneRenderer& r = drawing();
        ViewState v;
        SceneAssets a;
        gpu::Texture* t = dev->texture({w, h, gpu::Format::RGBA8, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "picture"});
        for (int i = 0; i < 12; i++) if (dev->begin(false)) { r.draw(v, a, eng.frameData(), eng.meshes(), eng.textures(), t); dev->end(); }
        std::vector<uint8_t> px;
        dev->read(t, px);
        dev->wait();
        r.drop(v); r.drop(a);
        dev->destroy(t);
        if (!px.empty()) image(px, w, h);
        dev->messages.clear();
    }

    // ---- films
    Json& trackOf(Json& film, const Json& a) {
        if (a.has("object")) {
            const int id = (int)a["object"].num();
            if (!project::entity(proj, id, film["scene"].str())) throw Fail{"There is no object " + std::to_string(id) + " in the scene " + film["scene"].str()};
            return film::objectTrack(film, id);
        }
        if (a["camera"].isStr() && !a["camera"].str().empty()) return film::cameraTrack(film, a["camera"].str());
        if (a.has("world")) return film::worldTrack(film);
        throw Fail{"A key needs object (id), camera (name) or world (true)"};
    }
    Json filmEdit(const Json& a) {
        const std::string name = a["name"].str();
        if (name.empty()) throw Fail{"The film needs a name"};
        Json& films = proj.ref("films");
        if (!films.isObj()) films = Json::object();
        if (!films.has(name)) films.set(name, film::make(proj["settings"]["start_scene"].str("main")));
        Json f = films[name];                                               // a mistake in the middle must not leave half of the changes
        for (auto& [k, v] : a["settings"].fields()) {
            if (k != "length" && k != "fps" && k != "size" && k != "samples" && k != "shutter" && k != "scene") throw Fail{"A film has no setting " + k};
            f.set(k, v);
        }
        if (!proj["scenes"].has(f["scene"].str())) throw Fail{"There is no scene " + f["scene"].str()};
        for (const Json& k : a["remove_keys"].items()) {
            Json& t = trackOf(f, k);
            const std::string p = k["property"].str();
            if (k.has("time")) film::removeKey(t, p, k["time"].num()); else t.ref("curves").remove(p);
        }
        for (const Json& k : a["keys"].items()) {
            const std::string p = k["property"].str();
            if (p.empty() || k["value"].isNull() || !k["time"].isNum()) throw Fail{"A key needs property, time and value: " + k.dump()};
            Json& t = trackOf(f, k);
            film::setKey(t, p, k["time"].num(), k["value"], k["ease"].str());
            if (film::Curve::parse(t["curves"][p]).keys.size() != t["curves"][p].size()) throw Fail{"This value does not fit the others of " + p + ": " + k["value"].dump()};
        }
        for (const Json& k : a["look_at"].items()) { Json& t = film::cameraTrack(f, k["camera"].str()); if (k["object"].num(0) > 0) t.set("look_at", (int)k["object"].num()); else t.remove("look_at"); }
        for (const char* list : {"cuts", "sounds", "texts"}) if (a[list].isArr()) film::barTrack(f, list).set(list, a[list]);
        if (a["clips"].isArr()) {
            for (Json& t : f.ref("tracks").items()) t.remove("clips");
            for (const Json& c : a["clips"].items()) {
                Json& t = trackOf(f, c);
                Json x = c;
                x.remove("object");
                if (!t["clips"].isArr()) t.set("clips", Json::array());
                t.ref("clips").push(x);
            }
        }
        films.set(name, f);
        keep();
        const film::Film made = film::Film::parse(f);
        Json r = done();
        r.set("tracks", made.tracks.size());
        if (made.cameraAt(0).empty()) r.set("hint", "The film has no camera yet: add keys for one, then a cut to it");
        return r;
    }

    void stopVideo() {
        if (!video) return;
        video->stop = true;
        if (video->thread.joinable()) video->thread.join();
        video.reset();
    }

    // ---- the tools
    Json call(const std::string& n, const Json& a) {
        Json r = done();
        keepAs = a["save"].str();
        kept = 0;
        if (n == "project_list") {
            Json all = Json::array(), examples = Json::array();
            std::error_code ec;
            int left = 4000;
            for (auto i = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); !ec && i != fs::recursive_directory_iterator() && left-- > 0; i.increment(ec)) {
                if (i.depth() > 3 || i->path().filename().u8string()[0] == '.') { if (i->is_directory(ec)) i.disable_recursion_pending(); continue; }
                if (i->path().extension() == ".vxp") all.push(utf8(i->path().lexically_relative(root)));
            }
            for (auto& e : fs::directory_iterator("examples", ec)) if (e.path().extension() == ".vxp" || e.path().extension() == ".vx") examples.push(utf8(e.path().filename()));
            r.set("folder", utf8(root)); r.set("projects", all); r.set("templates", examples);
            return r;
        }
        if (n == "project_new") {
            const std::string name = a["name"].str(), from = a["template"].str("empty3d");
            if (!assets::safeName(name) || name.find_first_of("<>:\"/\\|?*") != std::string::npos) throw Fail{"This name cannot be the name of a folder"};
            std::error_code ec;
            const fs::path dir = inside(name, root), to = dir / fs::u8path(name + ".vxp");
            if (fs::exists(dir, ec)) throw Fail{"There is a project with this name already"};
            Json p = project::create(name);
            if (from != "empty3d") {
                std::string err;
                if (!assets::safeName(from) || !project::load("examples/" + from, p, err)) throw Fail{"There is no template " + from + ": see project_list"};
                p.set("name", name);
            }
            fs::create_directories(dir, ec);
            if (from != "empty3d") for (const char* d : {"modele", "dzwieki", "tekstury", "courtyard"}) if (p.dump().find(std::string(d) + "/") != std::string::npos) fs::copy(fs::path("examples") / d, dir / d, fs::copy_options::recursive, ec);
            proj = p;
            file = to;
            keep();
            r.set("path", utf8(file));
            return r;
        }
        if (n == "project_open") { open(inside(a["path"].str(), root)); return info(); }
        if (n == "language_help") return help(a["search"].str());
        if (n == "blueprint_nodes") {
            const std::string s = lower(a["search"].str());
            const Json nodes = visual::defsJson();
            Json all = Json::array();
            for (const Json& d : nodes.items()) if (lower(d["type"].str() + " " + d["title"].str() + " " + d["group"].str() + " " + d["help"].str()).find(s) != std::string::npos && all.size() < 60) all.push(d);
            r.set("nodes", all);
            return r;
        }
        if (n == "film_video_status") return videoStatus(a["stop"].boolean(false));
        fresh();
        if (n == "project_info") return info();
        if (n == "objects_get") {
            const std::string s = sceneOf(a);
            const Json& scene = proj["scenes"][s];
            Json list = Json::array();
            for (const Json& e : scene["entities"].items()) {
                bool wanted = !a["ids"].isArr();
                for (const Json& i : a["ids"].items()) wanted |= (int)i.num() == (int)e["id"].num();
                if (wanted) list.push(e);
            }
            r.set("objects", list);
            if (!a["ids"].isArr()) r.set("environment", scene["environment"]);
            return r;
        }
        if (n == "objects_add") {
            const std::string s = sceneOf(a);
            Json ids = Json::array();
            for (const Json& o : a["objects"].items()) {
                Json e = project::newEntity(proj, o["shape"].str("cube"));
                if (o["shape"].str() == "plane" && !o.has("scale")) e.set("scale", Json::parse("[20,1,20]"));
                if (!o["light"].str().empty() && !o.has("shape") && !o.has("model")) { e.set("visible", false); e.set("shadow", false); }      // a lamp, not a cube that shines
                for (auto& [k, v] : o.fields()) if (k != "id") e.set(k, v);
                ids.push(e["id"]);
                project::scene(proj, s).ref("entities").push(e);
            }
            keep();
            r.set("ids", ids);
            return r;
        }
        if (n == "objects_change") {
            const std::string s = sceneOf(a);
            for (const Json& c : a["changes"].items()) if (!project::entity(proj, (int)c["id"].num(), s)) throw Fail{"There is no object " + c["id"].dump() + " in " + s};
            for (const Json& c : a["changes"].items()) { Json* e = project::entity(proj, (int)c["id"].num(), s); for (auto& [k, v] : c.fields()) if (k != "id") { if (v.isNull()) e->remove(k); else e->set(k, v); } }
            keep();
            return r;
        }
        if (n == "objects_remove") {
            Json& list = project::scene(proj, sceneOf(a)).ref("entities");
            int gone = 0;
            for (const Json& i : a["ids"].items()) for (size_t k = 0; k < list.size(); k++) if ((int)list[k]["id"].num() == (int)i.num()) { list.erase(k); gone++; break; }
            keep();
            r.set("removed", gone);
            return r;
        }
        if (n == "world_set") {
            Json& env = project::scene(proj, sceneOf(a)).ref("environment");
            for (auto& [k, v] : a["environment"].fields()) { if (v.isNull()) env.remove(k); else env.set(k, v); }
            keep();
            return r;
        }
        if (n == "scene_add") {
            const std::string s = a["name"].str();
            if (s.empty() || proj["scenes"].has(s)) throw Fail{"A scene needs a new name"};
            Json x = Json::object();
            x.set("environment", project::scene(proj)["environment"]);
            x.set("entities", Json::array());
            proj.ref("scenes").set(s, x);
            if (a["start"].boolean(false)) proj.ref("settings").set("start_scene", s);
            keep();
            return r;
        }
        if (n == "script_read") {
            if (!proj["scripts"].has(a["file"].str())) throw Fail{"There is no script " + a["file"].str()};
            r.set("code", proj["scripts"][a["file"].str()]);
            return r;
        }
        if (n == "script_write") {
            std::string f = a["file"].str();
            if (!assets::safeName(f)) throw Fail{"This is no name for a script"};
            if (assets::ext(f) != "vx") f += ".vx";
            proj.ref("scripts").set(f, a["code"].str());
            keep();
            const std::string err = vx::VM::check(a["code"].str());
            if (!err.empty()) r.set("syntax_error", err);
            return r;
        }
        if (n == "blueprint_write") {
            std::string err;
            const std::string name = a["name"].str(), code = visual::compile(name, a["graph"], err);
            if (!err.empty()) throw Fail{err};
            proj.ref("graphs").set(name, a["graph"]);
            keep();
            r.set("class", visual::className(name)); r.set("code", code);
            return r;
        }
        if (n == "game_run") return run(a);
        if (n == "picture") {
            Engine eng;
            eng.setAssetReader(reader());
            const std::string s = sceneOf(a), err = eng.loadProject(proj, true, s);
            if (!err.empty()) throw Fail{err};
            const auto [w, h] = sizeOf(a, 960, 540);
            if (a["from"].size() == 3) {
                const auto v = [](const Json& j, V3 d) { return j.size() == 3 ? V3((float)j[0].num(), (float)j[1].num(), (float)j[2].num()) : d; };
                eng.setEditorCamera(v(a["from"], {}), v(a["to"], {}), (float)std::clamp(a["fov"].num(55), 5.0, 140.0));
            }
            eng.frame(1.0f / 60, w, h, Input());
            shoot(eng, w, h);
            return r;
        }
        if (n == "asset_import") {
            // a file of the user from anywhere, but only what an engine can use
            const std::string f = a["file"].str(), kind = project::assetKind(f);
            if (kind != "model" && kind != "source" && kind != "unity" && kind != "image" && kind != "sound" && kind != "look") throw Fail{"Only models, pictures and sounds can be imported"};
            std::string err;
            const std::string name = project::importAsset(proj, utf8(file), f, false, err);
            if (name.empty()) throw Fail{err};
            keep();
            r.set("name", name);
            return r;
        }
        if (n == "film_get") {
            if (a["name"].str().empty()) { Json l = Json::array(); for (auto& [k, f] : proj["films"].fields()) l.push(k); r.set("films", l); return r; }
            if (!proj["films"].has(a["name"].str())) throw Fail{"There is no film " + a["name"].str()};
            r.set("film", proj["films"][a["name"].str()]);
            return r;
        }
        if (n == "film_edit") return filmEdit(a);
        if (n == "film_physics") {
            std::vector<int> ids;
            for (const Json& i : a["objects"].items()) ids.push_back((int)i.num());
            const Json& f = proj["films"][a["name"].str()];
            if (ids.empty()) for (const Json& e : proj["scenes"][f["scene"].str()]["entities"].items()) if (e["body"].str() == "dynamic") ids.push_back((int)e["id"].num());
            const std::string err = recordPhysics(proj, a["name"].str(), reader(), ids, a["from"].num(0), a["to"].num(f["length"].num(8)));
            if (!err.empty()) throw Fail{err};
            keep();
            r.set("objects", ids.size());
            return r;
        }
        if (n == "film_picture") return filmPicture(a);
        if (n == "film_video") return filmVideo(a);
        if (n == "game_export") {
            const std::string to = a["target"].str();
            const exporter::Target t = to == "windows" ? exporter::Target::Windows : to == "linux" ? exporter::Target::Linux : exporter::Target::Android;
            if (to != "windows" && to != "linux" && to != "android") throw Fail{"target: windows, linux or android"};
            const exporter::Options o = exporter::Options::of(proj);
            const std::string out = utf8(file.parent_path() / "build" / fs::u8path(exporter::fileName(t, o)));
            const std::string err = exporter::run(t, o, proj, utf8(file), exporter::players(utf8(fs::u8path(exporter::selfPath()).parent_path())), signingKeyFile(), out);
            if (!err.empty()) throw Fail{err};
            r.set("file", out);
            return r;
        }
        throw Fail{"There is no tool " + n};
    }

    static std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

    Json info() {
        Json r = done(), scenes = Json::object();
        r.set("name", proj["name"]); r.set("path", utf8(file)); r.set("start_scene", proj["settings"]["start_scene"]);
        for (auto& [n, s] : proj["scenes"].fields()) {
            Json l = Json::array();
            for (const Json& e : s["entities"].items()) {
                if (l.size() >= 300) break;
                Json x = Json::object();
                for (const char* k : {"id", "name", "model", "light", "shape", "pos", "script", "parent"}) if (!e[k].isNull() && !(std::string(k) == "shape" && !e["model"].str().empty())) x.set(k, e[k]);
                l.push(x);
            }
            Json x = Json::object();
            x.set("count", s["entities"].size()); x.set("objects", l);
            scenes.set(n, x);
        }
        r.set("scenes", scenes);
        const auto names = [&](const char* k) { Json l = Json::array(); for (auto& [n, x] : proj[k].fields()) l.push(n); return l; };
        for (const char* k : {"scripts", "graphs", "assets", "prefabs", "films"}) r.set(k, names(k));
        Json bad = Json::object();
        const Json checked = project::check(proj);              // a name of its own: the loop does not keep a temporary alive
        for (auto& [n, e] : checked.fields()) if (!e.str().empty()) bad.set(n, e);
        if (bad.size()) r.set("mistakes", bad);
        return r;
    }

    Json help(const std::string& search) {
        const std::string s = lower(search);
        Json r = done();
        const auto list = [&](const char* title, const std::vector<vxlang::Item>& items) {
            Json l = Json::array();
            for (const auto& i : items) if (*i.sig && (s.empty() || lower(std::string(i.name) + " " + i.sig).find(s) != std::string::npos)) l.push(i.sig);
            if (l.size()) r.set(title, l);
        };
        list("functions", vxlang::globals());
        list("of objects and behaviours", vxlang::members());
        list("math", vxlang::mathItems());
        list("random", vxlang::randomItems());
        r.set("language", "The syntax of Python; no pip packages. Input: key(\"left\"), pressed(\"space\"), taps(). 2D drawing only in draw().");
        return r;
    }

    Json run(const Json& a) {
        Engine eng;
        eng.setTouchUi(false);
        eng.setAssetReader(reader());
        std::string err = eng.loadProject(proj, false, sceneOf(a));
        const auto [w, h] = sizeOf(a, 960, 540);
        const double seconds = std::clamp(a["seconds"].num(3), 0.1, 120.0);
        const auto began = std::chrono::steady_clock::now();
        double t = 0;
        for (; t < seconds && err.empty(); t += 1.0 / 60) {
            Input in;
            for (const Json& k : a["keys"].items()) in.keysDown.push_back(k.str());
            for (const Json& p : a["timeline"].items()) if (t >= p["from"].num(0) && t < p["to"].num(1e9)) for (const Json& k : p["keys"].items()) in.keysDown.push_back(k.str());
            eng.frame(1.0f / 60, w, h, in);
            err = eng.error();
            if (std::chrono::steady_clock::now() - began > std::chrono::seconds(45)) break;                     // clients do not wait for ever
        }
        Json r = done(), log = Json::array(), objects = Json::array();
        const auto& lines = eng.log();
        for (size_t i = lines.size() > 200 ? lines.size() - 200 : 0; i < lines.size(); i++) log.push(lines[i]);
        if (!err.empty()) { r.set("ok", false); r.set("error", err); }
        r.set("seconds", std::round(t * 100) / 100);
        r.set("log", log);
        const Json live = eng.listEntities();
        for (const Json& e : live.items()) { if (objects.size() >= 60) break; Json x = eng.entityJson((int)e["id"].num()), o = Json::object(); for (const char* k : {"id", "name", "pos", "rot", "vel"}) if (!x[k].isNull()) o.set(k, x[k]); objects.push(o); }
        r.set("objects", objects); r.set("count", live.size());
        if (a["picture"].boolean(true)) { try { shoot(eng, w, h); } catch (Fail& f) { r.set("no_picture", f.why); } }
        return r;
    }

    Json filmPicture(const Json& a) {
        const Json& j = proj["films"][a["name"].str()];
        if (!j.isObj()) throw Fail{"There is no film " + a["name"].str()};
        const film::Film f = film::Film::parse(j);
        Engine eng;
        eng.setAssetReader(reader());
        if (const std::string e = eng.loadProject(proj, true, f.scene); !e.empty()) throw Fail{e};
        eng.showFilm(true);
        SceneRenderer& r = drawing();
        const int w = (int)std::clamp(a["width"].num(f.width > f.height ? 768 : 432), 64.0, 1920.0), h = std::max(16, (int)std::lround((double)w * f.height / f.width));
        using namespace gpu;
        Texture *one = dev->texture({w, h, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "one"}), *sum = dev->texture({w, h, Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "sum"});
        ViewState v;
        SceneAssets as;
        const bool exact = r.exact;
        r.exact = true;
        int made = 0;
        const int n = 12;
        for (const Json& x : a["times"].items()) {
            if (made++ >= 6) break;
            const double at = std::clamp(x.num(), 0.0, f.length);
            for (int i = -2; i < n; i++) {
                const FilmSample s = filmSample(std::max(0, i), n);
                const double t = std::clamp(f.sameShot(at, at + s.time * f.shutter / 360 / f.fps), 0.0, f.length);
                eng.holdFilm(f, t, true);
                eng.setTime(t);
                eng.frame(0, w, h, Input());
                FrameData fd = eng.frameData();
                throughLens(fd, eng.filmShot(), s, w, h);
                if (!dev->begin(false)) continue;
                r.draw(v, as, fd, eng.meshes(), eng.textures(), one);
                if (i >= 0) r.gather(sum, one, 1, i == 0);
                if (i == n - 1) r.develop(sum, one);
                dev->end();
            }
            std::vector<uint8_t> px;
            dev->read(one, px);
            char label[32];
            snprintf(label, sizeof label, "%.2f s", at);
            text(label);
            if (!px.empty()) image(px, w, h);
        }
        r.exact = exact;
        dev->wait();
        r.drop(v); r.drop(as);
        dev->destroy(one); dev->destroy(sum);
        dev->messages.clear();
        Json out = done();
        if (!eng.filmShot().any) out.set("hint", "The film has no camera: these pictures are from the start camera of the scene");
        return out;
    }

    Json filmVideo(const Json& a) {
        if (video && !video->ready) throw Fail{"A video is being made already: film_video_status"};
        stopVideo();
        FilmOrder o;
        o.name = a["name"].str();
        if (!proj["films"].has(o.name)) throw Fail{"There is no film " + o.name};
        std::string to = a["file"].str("films/" + o.name + (canMp4() ? ".mp4" : ".avi"));
        o.out = utf8(inside(to, file.parent_path()));
        o.codec = a["codec"].str(); o.level = (int)std::clamp(a["level"].num(2), 0.0, 3.0);
        if (a.has("rays") && (o.rays = filmRays(a["rays"].str())) < 0) throw Fail{"rays: off, minimum, medium, high, ultra or path"};
        for (const Json& n : a["ray_options"].items()) if (!filmRayPart(o.rayParts, n.str())) throw Fail{"ray_options: there is no " + n.str()};
        o.quality = (int)std::clamp(a["quality"].num(85), 1.0, 100.0);
        if (const std::string e = "." + assets::ext(o.out); std::none_of(videoKinds().begin(), videoKinds().end(), [&](const VideoKind& k) { return e == k.end; })) throw Fail{"file: .mp4, .mov, .webm, .mkv, .gif, .avi or .png"};
        o.width = (int)a["width"].num(0); o.height = (int)a["height"].num(0); o.samples = (int)a["samples"].num(0);
        video = std::make_unique<Work>();
        Work* w = video.get();
        w->out = o.out;
        w->thread = std::thread([w, o, p = Json::parse(proj.dump()), files = reader(), which = api] {
            std::string e;
            auto d = makeDevice(nullptr, which, e);
            if (!d) { w->error = "No graphics: " + e; w->ready = true; return; }
            try {
                FilmMaker m(*d, p, files, o);
                w->frames = m.frames();
                while (m.work(0.2)) { w->frame = m.frame(); w->left = m.left(); if (w->stop) { m.cancel(); break; } }
                w->frame = m.frame();
                w->error = m.error();
                w->says = m.log();
            } catch (std::exception& x) { w->error = x.what(); }
            w->ready = true;
        });
        Json r = done();
        r.set("file", o.out);
        r.set("next", "film_video_status");
        return r;
    }

    Json videoStatus(bool stop) {
        if (!video) throw Fail{"No video was begun"};
        if (stop) video->stop = true;
        for (int i = 0; i < 200 && !video->ready; i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        Json r = done();
        r.set("frame", (int)video->frame); r.set("frames", (int)video->frames);
        if (!video->ready) { r.set("ready", false); r.set("seconds_left", std::round((double)video->left)); return r; }
        const std::string e = video->error, f = video->out;
        video->thread.join();
        video.reset();
        if (!e.empty()) throw Fail{e};
        r.set("ready", true); r.set("file", f);
        return r;
    }
};

}  // namespace

int runMcp(const std::string& folder, gpu::Api api) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    Server s(folder, api);
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        Json out;
        try {
            const Json m = Json::parse(line);
            if (m.isArr()) { Json all = Json::array(); for (const Json& x : m.items()) if (Json r = s.handle(x); !r.isNull()) all.push(r); if (all.size()) out = all; }
            else out = s.handle(m);
        } catch (std::exception& e) {
            Json x = Json::object();
            x.set("code", -32700); x.set("message", std::string("This is not JSON: ") + e.what());
            out = Json::object();
            out.set("jsonrpc", "2.0"); out.set("id", Json()); out.set("error", x);
        }
        if (!out.isNull()) std::cout << out.dump() << "\n" << std::flush;
    }
    return 0;
}

std::vector<McpClient> mcpClients(const std::string& program) {
    std::string j;                                          // for JSON: \ has to be written twice
    for (char c : program) { if (c == '\\' || c == '"') j += '\\'; j += c; }
    const std::string q = "\"" + program + "\"";
    std::string t = "'" + program + "'";                    // TOML takes text between ' as it is
    return {
        {"Claude Code", "claude mcp add --scope user vexa -- " + q + " --mcp", true},
        {"Codex", "codex mcp add vexa -- " + q + " --mcp", true},
        {"Gemini CLI", "gemini mcp add --scope user vexa " + q + " --mcp", true},
        {"Codex (~/.codex/config.toml)", "[mcp_servers.vexa]\ncommand = " + t + "\nargs = [\"--mcp\"]\ntool_timeout_sec = 120", false},
        {"Cursor, Claude Desktop, Windsurf, LM Studio (mcp.json)", "{\"mcpServers\": {\"vexa\": {\"command\": \"" + j + "\", \"args\": [\"--mcp\"]}}}", false},
        {"VS Code (.vscode/mcp.json)", "{\"servers\": {\"vexa\": {\"type\": \"stdio\", \"command\": \"" + j + "\", \"args\": [\"--mcp\"]}}}", false},
    };
}

}  // namespace vxe
