#include "mcp.h"
#include "shelf.h"

#include <algorithm>
#include <set>
#include <map>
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
#include "plugin_shop.h"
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
    {"project_new", "New project", "Makes a project and opens it. template: empty3d or the file name of an example (see project_list). kind: game, or film (cameras, a line of time, a video); a project is one of them.",
     R"({"type":"object","properties":{"name":{"type":"string"},"template":{"type":"string"},"kind":{"type":"string","enum":["game","film"]}},"required":["name"]})", false},
    {"project_open", "Open a project", "Opens a .vxp file. The path is relative to the folder of projects, or absolute inside of it.", R"({"type":"object","properties":{"path":{"type":"string"}},"required":["path"]})", false},
    {"project_list", "Projects", "The projects in the folder, and the examples that can be templates.", R"({"type":"object","properties":{}})", true},
    {"project_info", "What is in the project", "Scenes with their objects (id, name, kind, position), scripts, assets, films, prefabs and mistakes in scripts.", R"({"type":"object","properties":{}})", true},
    {"objects_get", "Read objects", "All fields of objects. Without ids: all objects of the scene, and its environment (sky, sun, fog, picture). search: only those with this text in the name, tag, model or script; fields: only these fields (a large scene stays short).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"ids":{"type":"array","items":{"type":"integer"}},"search":{"type":"string"},"fields":{"type":"array","items":{"type":"string"}}}})", true},
    {"objects_add", "Add objects", "Adds objects to a scene and returns their ids. Fields: name, shape (cube sphere plane cylinder cone pyramid disc torus capsule water decal) or model (an asset), pos, rot, scale [x,y,z], color \"#rrggbb\", "
     "texture, normal_map, height_map (white is high) with relief (depth 0-1), surface_map (occlusion red, roughness green, metal blue; roughness and metal then multiply it), roughness, metal, emissive, coat (varnish 0-1), light_through (leaves, skin, wax 0-1), velvet (cloth 0-1), glass (0-1) with bend (1 thin pane, 1.5 glass, 2.4 diamond), flakes (car paint 0-1), pattern (checker grid noise stripes bricks wood tiles stone concrete metal), pattern_color, pattern_scale, body (none static dynamic kinematic character), mass, bounce, friction, light (point spot) with light_color, intensity, range, spot_angle (without a shape only the light is seen), "
     "effect (smoke steam fire dust burnout sparks embers, once: explosion impact; without a shape only the effect is seen) with effect_amount (0-4, 0 is off; a film can animate it, an explosion happens when it leaves 0), effect_size, effect_speed, effect_start (seconds), effect_color, "
     "parent (id), script (name of a class), tag, visible, shadow, animation (a clip of the model), sound.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"objects":{"type":"array","items":{"type":"object"}}},"required":["objects"]})", false},
    {"objects_change", "Change objects", "Changes fields of objects; what is not given stays. null removes a field. The fields are those of objects_add.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"changes":{"type":"array","items":{"type":"object","properties":{"id":{"type":"integer"}},"required":["id"]}}},"required":["changes"]})", false},
    {"objects_remove", "Remove objects", "Removes objects from a scene.", R"({"type":"object","properties":{"scene":{"type":"string"},"ids":{"type":"array","items":{"type":"integer"}}},"required":["ids"]})", false},
    {"objects_arrange", "Copy and arrange objects", "how: ground (puts objects on what is below them), row (count copies, each `step` further and turned by `turn` degrees), grid (count [x,z] places with step [x,_,z]), circle (count places around the first place, radius), scatter (count copies by chance within radius, on the ground, turned; size [least, most], seed). "
     "The objects themselves stay as the first ones; children come along. Returns the ids of the copies.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"ids":{"type":"array","items":{"type":"integer"}},"how":{"type":"string","enum":["ground","row","grid","circle","scatter"]},"count":{},"step":{"type":"array","items":{"type":"number"}},"turn":{"type":"number"},"radius":{"type":"number"},"size":{"type":"array","items":{"type":"number"}},"seed":{"type":"integer"}},"required":["ids","how"]})", false},
    {"undo", "Take back", "Takes back the last changes that were made through this server, steps of them (1). Changes that the user made in the editor in the meantime are never taken back.", R"({"type":"object","properties":{"steps":{"type":"integer"}}})", false},
    {"remove", "Remove a scene, script …", "Takes a scene, script, blueprint, film or prefab out of the project.", R"({"type":"object","properties":{"kind":{"type":"string","enum":["scene","script","blueprint","film","prefab"]},"name":{"type":"string"}},"required":["kind","name"]})", false},
    {"world_set", "Sky, lighting, image", "Changes the environment of a scene: real_sky (true: the sky of the earth for the place of the sun, with dust and clouds 0-1), sky_picture (a .hdr file of the project: the photograph is sky, light and reflections) with sky_turn (degrees), sky_power, sky_sun (true: its sun is the sun), sky_ground (metres above the ground at which it was taken; then its ground is a real one out to sky_ground_size metres; an object with shadow_catcher true shows only shadows on it), auto_exposure (0-1), sky_top, sky_bottom, sun [x,y,z] (where the light goes), sun_color, sun_power, ambient, fog [color, from, to], haze, rain and wet (0-1), weathering (snow, dust, sand, moss, ash or frost on everything that faces up; an object with weathered false stays clean) with weathering_amount (0-1) and weathering_scale, clouds, exposure, local_light and surface_life (0-1), contrast, saturation, bloom, vignette, grain, look (cinema blockbuster golden nordic faded bleach noir night vivid, or a .cube file) with look_power, halation, flare, streaks and fringe (0-1), "
     "gravity, shadows, camera {pos, target, fov} (where a game begins).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"environment":{"type":"object"}},"required":["environment"]})", false},
    {"scene_add", "New scene", "Adds an empty scene. start: the game begins with it.", R"({"type":"object","properties":{"name":{"type":"string"},"start":{"type":"boolean"}},"required":["name"]})", false},
    {"script_read", "Read a script", "The code of a script of the project.", R"({"type":"object","properties":{"file":{"type":"string"}},"required":["file"]})", true},
    {"script_write", "Write a script", "Writes a script and checks it. main.vx has start(), update(dt), draw(); other files have classes: class Name(Behaviour) with start(self), update(self, dt), on_collision(self, other), and self.entity.",
     R"({"type":"object","properties":{"file":{"type":"string"},"code":{"type":"string"}},"required":["file","code"]})", false},
    {"script_edit", "Change a part of a script", "Puts `new` in the place of `old`, which must be in the script exactly once (or all: true), and checks it. Shorter than writing all of it again.",
     R"({"type":"object","properties":{"file":{"type":"string"},"old":{"type":"string"},"new":{"type":"string"},"all":{"type":"boolean"}},"required":["file","old","new"]})", false},
    {"language_help", "Functions of VX", "The functions and fields that scripts have, those with `search` in them, or all.", R"({"type":"object","properties":{"search":{"type":"string"}}})", true},
    {"blueprint_nodes", "Nodes of blueprints", "The nodes for blueprints with their pins, those with `search` in them.", R"({"type":"object","properties":{"search":{"type":"string"}},"required":["search"]})", true},
    {"blueprint_write", "Write a blueprint", "Writes a visual script {nodes:[{id,type,x,y,in:{},params:{}}], links:[{from,out,to,in}]} and returns the code it becomes. Objects get it with script: Graph_<name>.",
     R"({"type":"object","properties":{"name":{"type":"string"},"graph":{"type":"object"}},"required":["name","graph"]})", false},
    {"game_run", "Run the game", "Plays the game without a window and returns its log, errors, the objects at the end and a picture. keys: held down the whole time (left right up down space w a s d …); timeline: [{from, to (seconds), keys}]. watch: names of objects whose place is written down four times a second.",
     R"({"type":"object","properties":{"scene":{"type":"string"},"seconds":{"type":"number"},"keys":{"type":"array","items":{"type":"string"}},"timeline":{"type":"array","items":{"type":"object"}},"watch":{"type":"array","items":{"type":"string"}},"picture":{"type":"boolean"},"save":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"}}})", true},
    {"picture", "Picture of a scene", "A picture of a scene as it is in the editor, from the start camera, from `from` towards `to`, or of some objects: ids, seen from `sides` (corner front back left right top; a picture for each, at most 4). save: also as this .png file in the project (so have game_run and film_picture).",
     R"({"type":"object","properties":{"scene":{"type":"string"},"from":{"type":"array","items":{"type":"number"}},"to":{"type":"array","items":{"type":"number"}},"ids":{"type":"array","items":{"type":"integer"}},"sides":{"type":"array","items":{"type":"string"}},"fov":{"type":"number"},"save":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"}}})", true},
    {"asset_import", "Import file", "Copies a model (.glb .gltf .obj), picture or sound into the project and returns its name. .blend .fbx .stl .ply (with Blender installed also .usd .abc) become .glb; a .unitypackage, or a .prefab or .unity file in its project of Unity, brings its models and scenes.", R"({"type":"object","properties":{"file":{"type":"string"}},"required":["file"]})", false},
    {"plugins", "Plugins", "Ready parts for games: health and weapons, inventory, dialogue, menus, player controllers, cameras, behaviour trees, weather, doors … and libraries of materials. Without add and remove: the list with their components. add: an id, "
     "into the project (what it requires comes along); read the first lines of its script then. online: also looks into the catalogue on GitHub.",
     R"({"type":"object","properties":{"add":{"type":"string"},"remove":{"type":"string"},"online":{"type":"boolean"}}})", false},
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
    {"film_video", "Render video", "Begins to make the video of a film (file inside of the project: .mp4 .mov .webm .mkv .gif .avi .wav, or .png and .jpg for a picture of every frame) and returns at once. codec for .mp4: h264, h265 or av1. Ask film_video_status until it is ready.",
     R"({"type":"object","properties":{"name":{"type":"string"},"file":{"type":"string"},"codec":{"type":"string"},"level":{"type":"integer","description":"0 low … 2 high, 3 ultra"},"rays":{"type":"string","enum":["off","minimum","medium","high","ultra","path"],"description":"ray tracing of the film; path is path tracing, the most real and the slowest. Without it: ultra at level 3, otherwise off"},"ray_options":{"type":"array","items":{"type":"string"},"description":"sun, lamps, reflections, light and the extras haze, mirrors, glass, corners, soft_lamps, rooms; -name turns one off"},"quality":{"type":"integer"},"render":{"type":"string","enum":["classic","realtime","preview"],"description":"classic gathers many pictures for a frame, the best and the slowest; realtime draws as a game does with more points and rays; preview exactly as a game"},"effort":{"type":"string","enum":["draft","fast","good","best","all"]},"megabytes":{"type":"number","description":"about how large the file may become"},"megabits":{"type":"number","description":"Mbit/s for the picture"},"fps":{"type":"number"},"from":{"type":"number"},"to":{"type":"number"},"resume":{"type":"boolean","description":"pictures (.png, .jpg): goes on where an earlier try was stopped"},"width":{"type":"integer"},"height":{"type":"integer"},"samples":{"type":"integer"}},"required":["name"]})", false},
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
                hints.set("title", t.title); hints.set("readOnlyHint", t.reads); hints.set("destructiveHint", std::string(t.name) == "objects_remove" || std::string(t.name) == "remove"); hints.set("openWorldHint", false);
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
            catch (Fail& f) { back(); content = Json::array(); text(f.why); out.set("isError", true); }
            catch (std::exception& e) { back(); content = Json::array(); text(std::string("Something went wrong: ") + e.what()); out.set("isError", true); }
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
    std::string last;                       // the project as it was saved
    std::vector<std::string> before;        // … and earlier, for undo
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
        last = proj.dump();
        before.clear();                                                      // somebody else changed it: those steps are not ours to take back
    }
    /** A tool that failed leaves nothing half done. */
    void back() { if (!file.empty() && !last.empty()) proj = Json::parse(last); }
    /** Before every tool: the editor may have saved in the meantime. */
    void fresh() {
        if (file.empty()) throw Fail{"No project is open: project_open or project_new first"};
        std::error_code ec;
        const auto t = fs::last_write_time(file, ec);
        if (!ec && t != seen) open(file);
    }
    void keep(bool step = true) {
        std::string err;
        if (!project::save(utf8(file), proj, err)) throw Fail{err};
        std::string now = proj.dump();
        if (step && !last.empty() && now != last) { before.push_back(std::move(last)); size_t all = 0; for (const std::string& s : before) all += s.size(); while (before.size() > 50 || (all > (64u << 20) && before.size() > 1)) { all -= before.front().size(); before.erase(before.begin()); } }
        last = std::move(now);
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
            if (fs::exists(dir, ec)) throw Fail{"A project with this name already exists"};
            Json p = project::create(name);
            if (from != "empty3d") {
                std::string err;
                if (!assets::safeName(from) || !project::load("examples/" + from, p, err)) throw Fail{"There is no template " + from + ": see project_list"};
                p.set("name", name);
            }
            project::setKind(p, a["kind"].str(from == "empty3d" ? "game" : project::kind(p).empty() ? project::likelyKind(p) : project::kind(p)));
            fs::create_directories(dir, ec);
            if (from != "empty3d") for (const char* d : {"modele", "dzwieki", "tekstury", "courtyard", "courtyard2"}) if (p.dump().find(std::string(d) + "/") != std::string::npos) fs::copy(fs::path("examples") / d, dir / d, fs::copy_options::recursive, ec);
            shelf::Fetching got;
            std::vector<std::string> missing;
            shelf::bring(shelf::usedBy(p), utf8(dir), got, false, &missing);
            proj = p;
            file = to;
            last.clear(); before.clear();
            keep();
            if (!missing.empty()) { Json l = Json::array(); for (const std::string& m : missing) l.push(m); r.set("not_in_library", l); r.set("note", "These models and materials are not on this computer yet: make the project from the template in the editor, or fetch them in Settings > Asset library"); }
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
                if (const std::string t = lower(a["search"].str()); wanted && !t.empty()) { wanted = false; for (const char* k : {"name", "tag", "model", "script"}) wanted |= lower(e[k].str()).find(t) != std::string::npos; }
                if (!wanted) continue;
                if (!a["fields"].isArr()) { list.push(e); continue; }
                Json x = Json::object();
                x.set("id", e["id"]);
                for (const Json& k : a["fields"].items()) if (e.has(k.str())) x.set(k.str(), e[k.str()]);
                list.push(x);
            }
            r.set("objects", list);
            if (!a["ids"].isArr() && a["search"].str().empty() && !a["fields"].isArr()) r.set("environment", scene["environment"]);
            return r;
        }
        if (n == "objects_add") {
            const std::string s = sceneOf(a);
            Json ids = Json::array();
            for (const Json& o : a["objects"].items()) {
                Json e = project::newEntity(proj, o["shape"].str("cube"));
                if (o["shape"].str() == "plane" && !o.has("scale")) e.set("scale", Json::parse("[20,1,20]"));
                if (!o["effect"].str().empty() && !o.has("shape") && !o.has("model")) { e = project::newEffect(proj, o["effect"].str()); }
                if (!o["light"].str().empty() && !o.has("shape") && !o.has("model")) { e.set("visible", false); e.set("shadow", false); }      // a lamp, not a cube that shines
                for (auto& [k, v] : o.fields()) if (k != "id") e.set(k, v);
                ids.push(e["id"]);
                project::scene(proj, s).ref("entities").push(e);
            }
            keep();
            r.set("ids", ids);
            strange(a["objects"], r);
            return r;
        }
        if (n == "objects_arrange") return arrange(a);
        if (n == "undo") {
            int steps = (int)std::clamp(a["steps"].num(1), 1.0, 50.0), done_ = 0;
            if (before.empty()) throw Fail{"There is nothing to take back"};
            for (; steps > 0 && !before.empty(); steps--, done_++) { proj = Json::parse(before.back()); before.pop_back(); }
            keep(false);
            r.set("taken_back", done_); r.set("left", before.size());
            return r;
        }
        if (n == "remove") {
            const std::string kind = a["kind"].str(), name = a["name"].str(), where = kind == "blueprint" ? "graphs" : kind + "s";
            if (kind != "scene" && kind != "script" && kind != "blueprint" && kind != "film" && kind != "prefab") throw Fail{"kind: scene, script, blueprint, film or prefab"};
            if (!proj[where].has(name)) throw Fail{"There is no " + kind + " " + name};
            if (kind == "scene" && proj["scenes"].size() < 2) throw Fail{"A project keeps at least one scene"};
            proj.ref(where).remove(name);
            if (kind == "scene" && proj["settings"]["start_scene"].str("main") == name) proj.ref("settings").set("start_scene", proj["scenes"].fields()[0].first);
            keep();
            return r;
        }
        if (n == "objects_change") {
            const std::string s = sceneOf(a);
            for (const Json& c : a["changes"].items()) if (!project::entity(proj, (int)c["id"].num(), s)) throw Fail{"There is no object " + c["id"].dump() + " in " + s};
            for (const Json& c : a["changes"].items()) { Json* e = project::entity(proj, (int)c["id"].num(), s); for (auto& [k, v] : c.fields()) if (k != "id") { if (v.isNull()) e->remove(k); else e->set(k, v); } }
            keep();
            strange(a["changes"], r);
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
        if (n == "script_edit") {
            const std::string f = a["file"].str(), old = a["old"].str(), put = a["new"].str();
            if (!proj["scripts"].has(f)) throw Fail{"There is no script " + f};
            std::string code = proj["scripts"][f].str();
            if (old.empty()) throw Fail{"old is empty"};
            int times = 0;
            for (size_t i = code.find(old); i != std::string::npos; i = code.find(old, i + old.size())) times++;
            if (!times) throw Fail{"This text is not in " + f + ": read it again with script_read"};
            if (times > 1 && !a["all"].boolean(false)) throw Fail{"This text is in " + f + " " + std::to_string(times) + " times: give more of what stands around it, or all: true"};
            for (size_t i = code.find(old); i != std::string::npos; i = code.find(old, i + put.size())) code.replace(i, old.size(), put);
            proj.ref("scripts").set(f, code);
            keep();
            r.set("replaced", times);
            if (const std::string err = vx::VM::check(code); !err.empty()) r.set("syntax_error", err);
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
            if (a["ids"].size()) {
                eng.frame(1.0f / 60, w, h, Input());
                V3 lo, hi;
                bool any = false;
                for (const Json& i : a["ids"].items()) {
                    V3 mid;
                    if (!eng.entityMiddle((int)i.num(), mid)) throw Fail{"There is no object " + i.dump() + " in " + s};
                    const V3 p = eng.entityBoundsMin((int)i.num()), q = eng.entityBoundsMax((int)i.num());
                    lo = any ? V3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)) : p;
                    hi = any ? V3(std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)) : q;
                    any = true;
                }
                const float fov = (float)std::clamp(a["fov"].num(45), 5.0, 140.0), far = std::max(0.3f, (hi - lo).len() * 0.55f) / std::sin(fov * 0.0087266463f);
                const V3 mid = (lo + hi) * 0.5f;
                Json sides = a["sides"];
                if (!sides.size()) { sides = Json::array(); sides.push("corner"); }
                int made = 0;
                for (const Json& side : sides.items()) {
                    if (made++ >= 4) break;
                    const std::string k = side.str();
                    const V3 to = k == "corner" ? V3(0.62f, 0.45f, 0.64f) : k == "front" ? V3(0, 0.12f, 1) : k == "back" ? V3(0, 0.12f, -1) : k == "left" ? V3(-1, 0.12f, 0) : k == "right" ? V3(1, 0.12f, 0) : k == "top" ? V3(0, 1, 0.01f) : V3();
                    if (to.len() < 0.5f) throw Fail{"sides: corner, front, back, left, right or top"};
                    eng.setEditorCamera(mid + to.norm() * far, mid, fov);
                    eng.frame(1.0f / 60, w, h, Input());
                    shoot(eng, w, h);
                }
                return r;
            }
            eng.frame(1.0f / 60, w, h, Input());
            shoot(eng, w, h);
            return r;
        }
        if (n == "asset_import") {
            // a file of the user from anywhere, but only what an engine can use
            const std::string f = a["file"].str(), kind = project::assetKind(f);
            if (kind != "model" && kind != "source" && kind != "unity" && kind != "image" && kind != "sound" && kind != "look" && kind != "sky") throw Fail{"Only models, pictures and sounds can be imported"};
            std::string err;
            const std::string name = project::importAsset(proj, utf8(file), f, false, err);
            if (name.empty()) throw Fail{err};
            keep();
            r.set("name", name);
            return r;
        }
        if (n == "plugins") {
            auto all = shop::here();
            if (a["online"].boolean(false)) if (const std::string e = shop::ask(all); !e.empty()) throw Fail{e};
            Json notes = Json::array();
            if (const std::string id = a["remove"].str(); !id.empty()) {
                const auto d = plugins::remove(proj, utf8(file), id);
                if (!d.error.empty()) throw Fail{d.error};
                for (const std::string& s : d.notes) notes.push(s);
                keep();
            } else if (const std::string want = a["add"].str(); !want.empty()) {
                std::vector<const shop::Offer*> need;
                if (const std::string e = shop::withNeeds(all, proj, want, need); !e.empty()) throw Fail{e};
                std::vector<std::string> ids;
                for (const shop::Offer* o : need) { ids.push_back(o->info["id"].str()); if (o->folder.empty()) if (const std::string e = shop::download(*o); !e.empty()) throw Fail{e}; }
                all = shop::here();
                Json now = proj;                              // all of them or none
                for (const std::string& i : ids) for (const shop::Offer& o : all) if (o.info["id"].str() == i) {
                    plugins::Package p;
                    if (const std::string e = plugins::read(o.folder, p); !e.empty()) throw Fail{e};
                    const auto d = plugins::add(now, utf8(file), p);
                    if (!d.error.empty()) throw Fail{d.error};
                    for (const std::string& s : d.notes) notes.push(s);
                }
                proj = now;
                keep();
                r.set("added", proj["plugins"][want]);
            } else {
                Json l = Json::array();
                for (const shop::Offer& o : all) {
                    Json x = Json::object(), c = Json::array();
                    for (const char* k : {"id", "name", "version", "about"}) x.set(k, o.info[k]);
                    for (const Json& q : o.info["components"].items()) c.push(q["class"].str(q["name"].str()));
                    if (c.size()) x.set("components", c);
                    if (proj["plugins"].has(o.info["id"].str())) x.set("in_project", true);
                    if (o.folder.empty()) x.set("online", true);
                    l.push(x);
                }
                r.set("plugins", l);
            }
            if (notes.size()) r.set("notes", notes);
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

    /** Fields that nothing reads are most often misspelled. */
    void strange(const Json& objects, Json& r) {
        static const std::vector<std::string> known = {"id", "name", "shape", "model", "pos", "rot", "scale", "color", "texture", "normal_map", "height_map", "surface_map", "relief", "roughness", "metal", "emissive", "coat", "light_through", "velvet", "glass", "bend", "flakes", "pattern", "pattern_color",
            "pattern_scale", "uv_scale", "material", "body", "mass", "bounce", "friction", "gravity", "damping", "spin_damping", "collider", "trigger", "upright", "fast", "light", "light_color", "intensity", "range", "spot_angle", "parent", "parent_bone", "script", "props",
            "tag", "visible", "shadow", "shadow_catcher", "flat_mirror", "weathered", "lit", "animation", "animator", "sound", "sound_volume", "sound_range", "sound_loop", "waves", "wave_length", "wave_dir", "foam", "clear", "floats", "liquid", "flow", "effect", "effect_amount", "effect_size", "effect_speed", "effect_start", "effect_color", "locked", "group", "prefab", "terrain", "grass", "layers"};
        Json odd = Json::object();
        for (const Json& o : objects.items()) for (auto& [k, v] : o.fields()) {
            if (std::find(known.begin(), known.end(), k) != known.end() || v.isNull() || odd.has(k)) continue;
            std::string best;
            size_t least = 4;
            for (const std::string& x : known) {
                // how many letters have to be changed
                std::vector<size_t> row(x.size() + 1);
                for (size_t i = 0; i < row.size(); i++) row[i] = i;
                for (size_t i = 1; i <= k.size(); i++) { size_t corner = row[0]; row[0] = i; for (size_t j = 1; j <= x.size(); j++) { const size_t up = row[j]; row[j] = std::min({up + 1, row[j - 1] + 1, corner + (k[i - 1] != x[j - 1])}); corner = up; } }
                if (row.back() < least) { least = row.back(); best = x; }
            }
            odd.set(k, best.empty() ? "nothing reads this field (values for a script go into props)" : "nothing reads this field; did you mean " + best + "?");
        }
        if (odd.size()) r.set("unknown_fields", odd);
    }

    Json arrange(const Json& a) {
        const std::string s = sceneOf(a), how = a["how"].str();
        const auto vec = [](const Json& j, V3 d) { return j.size() == 3 ? V3((float)j[0].num(), (float)j[1].num(), (float)j[2].num()) : d; };
        const auto arr = [](V3 v) { Json l = Json::array(); for (float x : {v.x, v.y, v.z}) l.push(std::round((double)x * 10000) / 10000); return l; };
        const std::set<std::string> ways = {"ground", "row", "grid", "circle", "scatter"};
        if (!ways.count(how)) throw Fail{"how: ground, row, grid, circle or scatter"};
        std::vector<Json> tops;
        for (const Json& i : a["ids"].items()) {
            const Json* e = project::entity(proj, (int)i.num(), s);
            if (!e) throw Fail{"There is no object " + i.dump() + " in " + s};
            if ((*e)["parent"].num(0) != 0) throw Fail{"The object " + i.dump() + " hangs on another one: arrange that one"};
            tops.push_back(*e);
        }
        if (tops.empty()) throw Fail{"ids: which objects?"};
        const auto family = [&](int id) {
            std::vector<int> all{id};
            for (size_t k = 0; k < all.size(); k++) for (const Json& e : proj["scenes"][s]["entities"].items()) if ((int)e["parent"].num(0) == all[k] && std::find(all.begin(), all.end(), (int)e["id"].num()) == all.end()) all.push_back((int)e["id"].num());
            return all;
        };
        std::unique_ptr<Engine> eng;
        std::set<int> own;
        for (const Json& e : tops) for (int id : family((int)e["id"].num())) own.insert(id);
        if (how == "ground" || how == "scatter") {
            eng = std::make_unique<Engine>();
            eng->setAssetReader(reader());
            if (const std::string err = eng->loadProject(proj, true, s); !err.empty()) throw Fail{err};
            eng->frame(1.0f / 60, 320, 180, Input());
        }
        Json r = done(), ids = Json::array();
        if (how == "ground") {
            int found = 0;
            for (const Json& e : tops) {
                const int id = (int)e["id"].num();
                const V3 lo = eng->entityBoundsMin(id), hi = eng->entityBoundsMax(id);
                V3 hit, normal;
                if (!eng->surface(V3((lo.x + hi.x) / 2, hi.y + 0.01f, (lo.z + hi.z) / 2), V3(0, -1, 0), own, hit, normal)) continue;
                V3 p = vec(e["pos"], V3());
                p.y += hit.y - lo.y;
                project::entity(proj, id, s)->set("pos", arr(p));
                found++;
            }
            keep();
            r.set("moved", found);
            if (found < (int)tops.size()) r.set("hint", "Some have nothing below them");
            return r;
        }
        const V3 step = vec(a["step"], V3(2, 0, 2));
        const float radius = (float)std::clamp(a["radius"].num(10), 0.01, 10000.0), turn = (float)a["turn"].num(0), least = (float)std::clamp(a["size"][0].num(1), 0.001, 1000.0), most = (float)std::clamp(a["size"][1].num(least), 0.001, 1000.0);
        const int cols = a["count"].isArr() ? (int)std::clamp(a["count"][0].num(3), 1.0, 1000.0) : 0, rows = cols ? (int)std::clamp(a["count"][1].num(1), 1.0, 1000.0) : 0;
        if (how == "grid" && !cols) throw Fail{"A grid needs count: [along x, along z]"};
        const int count = how == "grid" ? cols * rows - 1 : (int)std::clamp(a["count"].num(5), 1.0, 10000.0) - (how == "circle" ? 1 : 0);
        if ((size_t)std::max(count, 0) * own.size() + proj["scenes"][s]["entities"].size() > 20000) throw Fail{"The scene has reached the maximum number of objects"};
        uint64_t luck = (uint64_t)a["seed"].num(1) * 0x9E3779B97F4A7C15ull + 1;
        const auto any = [&] { luck ^= luck << 13; luck ^= luck >> 7; luck ^= luck << 17; return (float)(luck >> 40) / (float)(1 << 24); };
        int next = (int)project::newEntity(proj, "cube")["id"].num();
        for (const Json& top : tops) {
            const int id = (int)top["id"].num();
            std::vector<Json> all;
            for (int i : family(id)) all.push_back(*project::entity(proj, i, s));
            const V3 at = vec(top["pos"], V3()), rot = vec(top["rot"], V3()), size = vec(top["scale"], V3(1, 1, 1));
            const V3 lo = eng ? eng->entityBoundsMin(id) : V3(), hi = eng ? eng->entityBoundsMax(id) : V3();
            for (int i = 1; i <= count; i++) {
                V3 p = at, q = rot;
                float k = 1;
                if (how == "row") { p = at + step * (float)i; q.y += turn * (float)i; }
                else if (how == "grid") p = at + V3(step.x * (float)(i % cols), step.y * (float)i, step.z * (float)(i / cols));
                else if (how == "circle") { const float w = 6.2831853f * (float)i / (float)(count + 1); p = at + V3(radius * std::sin(w), 0, radius * std::cos(w) - radius); q.y += w * 57.29578f; }
                else {
                    const float w = any() * 6.2831853f, far = radius * std::sqrt(any());
                    k = least + (most - least) * any();
                    p = at + V3(std::cos(w) * far, 0, std::sin(w) * far);
                    q.y += any() * 360;
                    V3 hit(p.x, lo.y, p.z), normal;
                    if (!eng->surface(V3(p.x, hi.y + 200, p.z), V3(0, -1, 0), own, hit, normal, 1000)) hit.y = lo.y;
                    p.y = hit.y + (at.y - lo.y) * k;
                }
                std::map<int, int> now;
                for (Json e : all) {
                    const int was = (int)e["id"].num();
                    now[was] = next;
                    e.set("id", next);
                    if (was == id) { ids.push(next); e.set("pos", arr(p)); e.set("rot", arr(q)); if (k != 1) e.set("scale", arr(size * k)); e.remove("prefab"); }
                    else e.set("parent", now[(int)e["parent"].num(0)]);
                    next++;
                    project::scene(proj, s).ref("entities").push(e);
                }
            }
        }
        keep();
        r.set("ids", ids);
        return r;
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
        r.set("kind", project::kind(proj).empty() ? project::likelyKind(proj) : project::kind(proj));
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
        Json watched = Json::object();
        int tick = 0;
        for (; t < seconds && err.empty(); t += 1.0 / 60) {
            Input in;
            for (const Json& k : a["keys"].items()) in.keysDown.push_back(k.str());
            for (const Json& p : a["timeline"].items()) if (t >= p["from"].num(0) && t < p["to"].num(1e9)) for (const Json& k : p["keys"].items()) in.keysDown.push_back(k.str());
            eng.frame(1.0f / 60, w, h, in);
            err = eng.error();
            if (a["watch"].size() && tick++ % 15 == 0) {
                const Json live = eng.listEntities();
                for (const Json& w : a["watch"].items()) for (const Json& e : live.items()) if (e["name"].str() == w.str()) {
                    Json x = Json::array();
                    x.push(std::round(t * 100) / 100);
                    const Json now = eng.entityJson((int)e["id"].num());
                    for (const Json& c : now["pos"].items()) x.push(std::round(c.num() * 1000) / 1000);
                    if (!watched[w.str()].isArr()) watched.set(w.str(), Json::array());
                    watched.ref(w.str()).push(x);
                    break;
                }
            }
            if (std::chrono::steady_clock::now() - began > std::chrono::seconds(45)) break;                     // clients do not wait for ever
        }
        Json r = done(), log = Json::array(), objects = Json::array();
        const auto& lines = eng.log();
        for (size_t i = lines.size() > 200 ? lines.size() - 200 : 0; i < lines.size(); i++) log.push(lines[i]);
        if (!err.empty()) { r.set("ok", false); r.set("error", err); }
        r.set("seconds", std::round(t * 100) / 100);
        r.set("log", log);
        if (a["watch"].size()) r.set("watched", watched);                    // [seconds, x, y, z]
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
        if (const std::string e = "." + assets::ext(o.out); std::none_of(videoKinds().begin(), videoKinds().end(), [&](const VideoKind& k) { return e == k.end; })) throw Fail{"file: .mp4, .mov, .webm, .mkv, .gif, .avi, .wav, .png or .jpg"};
        if (const std::string how = a["render"].str("classic"); how != "classic" && how != "realtime" && how != "preview") throw Fail{"render: classic, realtime or preview"}; else { o.live = how != "classic"; o.fine = how == "realtime"; }
        const std::string effort = a["effort"].str("good");
        o.effort = effort == "draft" ? FilmOrder::Draft : effort == "fast" ? FilmOrder::Fast : effort == "best" ? FilmOrder::Best : effort == "all" ? FilmOrder::All : FilmOrder::Good;
        o.megabytes = std::clamp(a["megabytes"].num(0), 0.0, 1e6); o.megabits = std::clamp(a["megabits"].num(0), 0.0, 800.0); o.fps = std::clamp(a["fps"].num(0), 0.0, 240.0); o.from = a["from"].num(0); o.to = a["to"].num(0); o.resume = a["resume"].boolean();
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
