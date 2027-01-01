// The VX language for the code editor: colours (keywords, engine API, classes) and suggestions that depend on the context
// (after "e." – methods and fields of an object, after "math." – maths functions, after "self." – fields of the class in the file).
#pragma once

#include <regex>
#include <set>
#include <string>
#include <vector>

#include "TextEditor.h"

namespace vxe {
namespace vxlang {

struct Item { const char* name; const char* sig; };

inline const std::vector<Item>& keywords() {
    static std::vector<Item> v = {{"def", "def name(...):"}, {"class", "class Name(Behaviour):"}, {"if", ""}, {"elif", ""}, {"else", ""}, {"while", ""},
        {"for", "for x in ...:"}, {"in", ""}, {"return", ""}, {"break", ""}, {"continue", ""}, {"pass", ""}, {"and", ""}, {"or", ""}, {"not", ""},
        {"is", ""}, {"None", ""}, {"True", ""}, {"False", ""}, {"global", ""}, {"nonlocal", ""}, {"import", "import math / random / engine"},
        {"from", ""}, {"as", ""}, {"lambda", "lambda x: ..."}, {"del", ""}, {"try", ""}, {"except", ""}, {"finally", ""}, {"raise", ""}};
    return v;
}

inline const std::vector<Item>& globals() {
    static std::vector<Item> v = {
        {"start", "def start():  – once at the beginning"}, {"update", "def update(dt):  – every frame"}, {"draw", "def draw():  – 2D drawing"},
        {"spawn", "spawn(shape|\"model.glb\", x, y, z, size=, color=, body=, …)"}, {"spawn_prefab", "spawn_prefab(name, x, y, z)"},
        {"find", "find(name) → object"}, {"with_tag", "with_tag(tag) → list"}, {"entities", "entities() → list"}, {"clear_scene", "clear_scene()"},
        {"camera", "camera(x, y, z, tx, ty, tz, fov=, up=(x, y, z))"}, {"mouse", "mouse() → x, y, dx, dy, wheel, left, right, middle"}, {"stick", "stick() → x, y, rx, ry, lt, rt, raw of a gamepad or flight stick, or None"}, {"change_sound", "change_sound(id, volume=1, pitch=1, pan=0)"}, {"camera_follow", "camera_follow(obj, distance=8, height=4)"},
        {"sun", "sun(dx, dy, dz, color=, power=)"}, {"ambient", "ambient(color)"}, {"sky", "sky(top, horizon)"}, {"background", "background(color)"},
        {"fog", "fog(color, from, to)"}, {"shadows", "shadows(True, size=25)"}, {"exposure", "exposure(1.0)"}, {"sun_disc", "sun_disc(True)"},
        {"bloom", "bloom(strength, threshold)"}, {"signature", "signature(strength)"}, {"afterglow", "afterglow(\"high\", strength=1, distance=1, speed=0.5)"}, {"phone_quality", "phone_quality(\"light\")"}, {"development", "development() → True while it is made"}, {"vignette", "vignette(strength)"}, {"look", "look(\"cinema\"|\"file.cube\", strength)"}, {"lens", "lens(flare=, streaks=, fringe=, halation=)"}, {"ambient_occlusion", "ambient_occlusion(strength)"},
        {"emit", "emit(x, y, z, count=, color=, speed=, life=)"}, {"particle_effect", "particle_effect(\"snow\", rate=400, life=(4, 6), shape=\"box\", speed=1, gravity=0, turbulence=0, collide=False, size=, color=)"}, {"liquid_fill", "liquid_fill(\"water\", x, y, z, width, height, depth)"}, {"liquid_pour", "liquid_pour(\"honey\", x, y, z, flow=5, wide=0.1)"}, {"liquid_drain", "liquid_drain(x, y, z, width, height, depth) -> litres"}, {"liquid_amount", "liquid_amount(x, y, z, width, height, depth) -> litres"}, {"liquid_detail", "liquid_detail(apart=0.07, most=40000)"}, {"liquid", "liquid(\"paint\", density=1300, thick=0.3, color=, clear=, milky=, glow=, foam=)"}, {"burst", "burst(\"explosion\", x, y, z, size=1, amount=1, speed=1, seconds=0.3, color=)"}, {"gravity", "gravity(20)"}, {"mark", "mark(hit, size=0.3, texture=)"}, {"raycast", "raycast(x,y,z, dx,dy,dz, max) → hit"},
        {"terrain", "terrain(size=200, height=25, seed=1, island=False, grass=1) → object"}, {"ground_height", "ground_height(x, z) → metres"},
        {"water_height", "water_height(x, z) → metres or None"}, {"ripple", "ripple(x, z, radius=0.5, strength=0.15, foam=0)"}, {"quality", "quality(\"high\")"}, {"frame_generation", "frame_generation(\"dlss\", times=2)"}, {"most_frame_generation", "most_frame_generation(\"dlss\") → 0, 2 …"}, {"shown_fps", "shown_fps()"}, {"world_origin", "world_origin(x, z)"}, {"preload", "preload(\"model.glb\", \"picture.png\")"}, {"loading", "loading() → done, total"}, {"real_sky", "real_sky(clouds=0.35, dust=1)"}, {"weathering", "weathering(\"snow\", amount=0.6, scale=1)"}, {"sky_picture", "sky_picture(\"place.hdr\", turn=0, power=1, ground=0, size=40, sun=True)"}, {"hour", "hour(18.5) – puts the sun where it stands at that time"}, {"rain", "rain(0.6, wet=0.8)"}, {"wet", "wet(0.8) – puddles and dark, shining ground"}, {"auto_exposure", "auto_exposure(0.6)"}, {"depth_of_field", "depth_of_field(distance, blur=0.5)"}, {"motion_blur", "motion_blur(0.5)"}, {"ray_tracing", "ray_tracing(\"off\" / \"minimum\" / \"medium\" / \"high\" / \"ultra\" / \"path\")"}, {"ray_option", "ray_option(\"haze\", True) – sun, lamps, reflections, light; extras: haze, mirrors, glass, corners, soft_lamps, rooms"}, {"upscaling", "upscaling(\"vexa\" / \"fsr\" / \"xess\", size=0.67)"}, {"haze", "haze(density, falloff, level)"},
        {"clouds", "clouds(0.5)"}, {"explode", "explode(x, y, z, radius, speed)"}, {"bodies_in", "bodies_in(x, y, z, radius) → list"},
        {"navigation", "navigation(x, z, width, depth, cell=0.5, radius=0.4, height=1.8, step=0.45, slope=45) → number of places"}, {"navigation_changed", "navigation_changed(x, z, radius)"},
        {"navigation_ready", "navigation_ready() → True once navigation() was called"}, {"exists", "e.exists() → False after destroy()"}, {"find_path", "find_path(start, goal, partly=False) → list of (x, y, z)"}, {"nearest_place", "nearest_place(at, reach=4) → (x, y, z) or None"}, {"walk_to", "e.walk_to(goal, speed=3, stop=0.3, turn=True) → True if there is a way"},
        {"reach", "e.reach(bone, target, weight=1, pole=None, speed=5): a hand or foot goes to a place or an object; None lets go"}, {"look_with", "e.look_with(bone, target, weight=1, limit=75, speed=5): the head turns to it"}, {"feet", "e.feet(\"left ankle\", \"right ankle\", height=0.5): they stand on uneven ground"},
        {"shatter", "e.shatter(pieces=12, at=None, force=3, life=0) → list of the pieces"}, {"stop_walking", "e.stop_walking()"}, {"is_walking", "e.is_walking()"}, {"on_arrive", "def on_arrive(self):  – when walk_to() has got there"},
        {"joint", "joint(a, b, length=, stiffness=)"}, {"unjoint", "unjoint(a)"}, {"load_scene", "load_scene(name)"}, {"save_game", "save_game(name, data): numbers, text, lists, dictionaries, Vec3, objects"}, {"load_game", "load_game(name, default=None) → data"},
        {"saved_games", "saved_games() → names, the latest first"}, {"delete_game", "delete_game(name)"}, {"scene_state", "scene_state() → all objects as they are now, for save_game()"}, {"restore_scene", "restore_scene(state)"}, {"scene_name", "scene_name()"},
        {"screen", "screen(width)"}, {"width", "width()"}, {"height", "height()"}, {"rect", "rect(x, y, w, h, color)"},
        {"circle", "circle(x, y, r, color)"}, {"line", "line(x1, y1, x2, y2, color, width)"}, {"tri", "tri(x1,y1,x2,y2,x3,y3,color)"},
        {"poly", "poly(points, color)"}, {"text", "text(text, x, y, size, color)"}, {"text_width", "text_width(text, size)"}, {"ground_look", "ground_look(texture, size=3)"}, {"cover", "cover(picture, x, z, tile, near, far=None, heights=[0], detail=1000, reach=6000, shadow=True)  – models on every tile of a country"}, {"cover_glow", "cover_glow(strength)"}, {"fullscreen", "fullscreen(on)  – or without on: is it?"}, {"canvas", "canvas(name, width, height) → texture; canvas() = back to the screen"},
        {"sprite", "sprite(image, x, y, w, h, cols=, frame=, flip=)"}, {"image_size", "image_size(image) → (w, h)"}, {"pixel_art", "pixel_art(image)"},
        {"use_pad", "use_pad(True)"}, {"pad", "pad() → (x, y)"}, {"taps", "taps() → list"}, {"touches", "touches() → list"},
        {"key", "key(\"left\") → True/False"}, {"pressed", "pressed(\"space\") → True in the frame it goes down"}, {"released", "released(\"space\") → True in the frame it goes up"}, {"sfx", "sfx(\"jump\")"}, {"tone", "tone(hz, seconds)"}, {"music", "music(seed, quality)"},
        {"stop_music", "stop_music()"}, {"play_film", "play_film(name, loop=False, start=0, camera=True) → seconds"}, {"stop_film", "stop_film()"},
        {"film_time", "film_time() → seconds or None"}, {"film_playing", "film_playing() → name or None"}, {"on_film_end", "def on_film_end(name):  – when a film is over"}, {"play_sound", "play_sound(file, volume=, loop=, pitch=) → id"}, {"play_music", "play_music(file, volume=)"},
        {"stop_sound", "stop_sound(id)"}, {"sound_playing", "sound_playing(id)"}, {"volume", "volume(0.9)"}, {"time", "time() → seconds"},
        {"after", "after(seconds, function)"}, {"every", "every(seconds, function)"}, {"tween", "tween(obj, field, to, time)"}, {"every_frame", "every_frame(function)  – function(dt) beside update()"}, {"every_draw", "every_draw(function)  – beside draw()"}, {"not_every", "not_every(function)"}, {"game_speed", "game_speed(1) – 0: pause, only draw goes on"}, {"mouse_lock", "mouse_lock(True)"}, {"escape_quits", "escape_quits(False) – the key escape belongs to the game"}, {"quit_game", "quit_game()"}, {"camera_view", "camera_view() → x y z dir right up fov"}, {"frame_number", "frame_number()"}, {"cancel", "cancel(id)"},
        {"print", "print(...)"}, {"len", "len(x)"}, {"range", "range(n)"}, {"min", "min(a, b)"}, {"max", "max(a, b)"}, {"abs", "abs(x)"},
        {"round", "round(x)"}, {"int", "int(x)"}, {"float", "float(x)"}, {"str", "str(x)"}, {"list", "list()"}, {"dict", "dict()"},
        {"set", "set() / {a, b}"}, {"sorted", "sorted(x, key=, reverse=)"}, {"enumerate", "enumerate(x)"}, {"zip", "zip(a, b)"},
        {"isinstance", "isinstance(x, Class)"}, {"clamp", "clamp(x, min, max)"}, {"lerp", "lerp(a, b, t)"},
        {"on", "on(\"event\", function)  or  @on(\"event\")"}, {"send", "send(\"event\", *args) → number of receivers"},
        {"off", "off(\"event\", function=None)"},
        {"Error", "class MyError(Error):  /  except Error as e: e.message"}, {"ValueError", "ValueError(message)"},
        {"TypeError", "TypeError(message)"}, {"KeyError", "KeyError(message)"}, {"IndexError", "IndexError(message)"},
        {"ZeroDivisionError", "division by zero"}, {"AttributeError", "no such attribute"},
        {"Behaviour", "class X(Behaviour): – behaviour of an object"}, {"Vec3", "Vec3(x, y, z)"}, {"self", ""}, {"math", "import math"}, {"random", "import random"}};
    return v;
}

inline const std::vector<Item>& members() {
    static std::vector<Item> v = {
        {"x", "position"}, {"y", "position"}, {"z", "position"}, {"rx", "rotation °"}, {"ry", "rotation °"}, {"rz", "rotation °"}, {"sx", "scale"}, {"sy", "scale"},
        {"sz", "scale"}, {"vx", "velocity"}, {"vy", "velocity"}, {"vz", "velocity"}, {"color", "color"}, {"visible", "is it drawn"}, {"body", "none/static/dynamic/kinematic"},
        {"model", "\"file.glb\""}, {"texture", "\"image.png\""}, {"normal_map", "\"image_n.png\""}, {"height_map", "\"image_h.png\""}, {"surface_map", "\"image_arm.png\""}, {"uv_scale", "texture repeats"}, {"uv_size", "metres that the texture covers"},
        {"roughness", "0–1"}, {"metal", "0–1"}, {"emissive", "glow"}, {"coat", "varnish 0–1"}, {"light_through", "leaves, skin, wax: 0–1"}, {"velvet", "cloth 0–1"}, {"glass", "glass 0–1"}, {"bend", "how strongly glass bends the light: 1 thin pane, 1.5 glass"}, {"flakes", "car paint 0–1"}, {"pattern", "pattern"}, {"liquid", "water/oil/honey/milk/lava/mercury/blood/slime: full of it at the start"}, {"flow", "litres in a second, 0 a tank"}, {"effect", "smoke/steam/fire/dust/burnout/sparks/embers/explosion/impact"}, {"effect_amount", "0 off … 4"}, {"effect_size", "size of the effect"}, {"effect_speed", "speed of the effect"}, {"effect_start", "seconds until it begins"}, {"effect_color", "color of the smoke"}, {"light", "point/spot"}, {"intensity", "intensity"},
        {"range", "range of the light"}, {"spot_angle", "angle of the spot light"}, {"collider", "box/sphere/capsule/none"}, {"trigger", "a zone: events instead of collisions"}, {"mass", "kilograms"},
        {"bounce", "0–1"}, {"friction", "0–2"}, {"gravity", "gravity factor"}, {"on_ground", "stands on the ground"}, {"in_water", "0–1, how much is under water"}, {"floats", "0 sinks, 1 lies half in the water"}, {"material", "a material of the project"}, {"parent", "object it hangs on"},
        {"parent_bone", "bone of the parent"}, {"name", "name"}, {"tag", "tag"}, {"anim", "current animation"},
        {"destroy", "destroy()"}, {"impulse", "impulse(x, y, z)"}, {"force", "force(x, y, z)"}, {"twist", "twist(x, y, z)"}, {"ragdoll", "ragdoll(strength=0, push=(x, y, z), bone=\"Head\")"}, {"get_up", "get_up(fade=0.5)"}, {"is_ragdoll", "is_ragdoll()"}, {"set_material", "set_material(\"Rust\")"},
        {"height_at", "height_at(x, z) → metres"}, {"normal_at", "normal_at(x, z) → (x, y, z)"}, {"raise_ground", "raise_ground(x, z, radius, metres)"},
        {"flatten_ground", "flatten_ground(x, z, radius, height)"}, {"smooth_ground", "smooth_ground(x, z, radius)"}, {"paint_ground", "paint_ground(x, z, radius, \"rock\")"}, {"look_at", "look_at(obj or x, y, z)"}, {"forward", "forward() → (x, y, z)"}, {"right", "right() → (x, y, z)"},
        {"distance", "distance(obj) → number"}, {"touching", "touching(obj) → True/False"}, {"push", "push(vx, vy, vz)"}, {"add", "add(MyBehaviour())"},
        {"play", "play(\"Run\", fade=0.25, speed=1, loop=True)"}, {"stop_anim", "stop_anim()"}, {"anim_state", "anim_state() → name"}, {"anim_set", "anim_set(\"jump\", True)"}, {"anim_get", "anim_get(\"speed\")"}, {"anim_go", "anim_go(\"Run\", fade=0.2)"}, {"animations", "animations() → list"},
        {"anim_time", "anim_time()"}, {"anim_done", "anim_done()"}, {"bone", "bone(\"Head\") → (x, y, z)"}, {"bones", "bones() → list"},
        {"size", "size() → (w, h, d)"}, {"play_sound", "play_sound(file, volume=, loop=, range=)"}};
    return v;
}

inline const std::vector<Item>& mathItems() {
    static std::vector<Item> v = {{"sin", "sin(x)"}, {"cos", "cos(x)"}, {"tan", "tan(x)"}, {"atan2", "atan2(y, x)"}, {"sqrt", "sqrt(x)"},
        {"pi", "π"}, {"floor", "floor(x)"}, {"ceil", "ceil(x)"}, {"radians", "radians(°)"}, {"degrees", "degrees(rad)"}, {"hypot", "hypot(x, y)"},
        {"pow", "pow(x, y)"}, {"exp", "exp(x)"}, {"log", "log(x)"}, {"asin", "asin(x)"}, {"acos", "acos(x)"}, {"atan", "atan(x)"}};
    return v;
}

inline const std::vector<Item>& randomItems() {
    static std::vector<Item> v = {{"random", "random() → 0–1"}, {"uniform", "uniform(a, b)"}, {"randint", "randint(a, b)"}, {"choice", "choice(list)"},
        {"shuffle", "shuffle(list)"}, {"seed", "seed(n)"}};
    return v;
}

inline TextEditor::Language* definition() {
    static bool init = false;
    static TextEditor::Language lang;
    if (!init) {
        const TextEditor::Language* py = TextEditor::LookupLanguage("Python");
        if (py) lang = *py;
        lang.name = "VX";
        lang.extensions = {".vx"};
        lang.keywords.clear();
        for (auto& k : keywords()) lang.keywords.insert(k.name);
        lang.declarations = {"Behaviour", "Vec3", "self"};
        lang.identifiers.clear();
        for (auto& g : globals()) lang.identifiers.insert(g.name);
        init = true;
    }
    return &lang;
}

/** Suggestions: the context comes from the text of the line before the searched word. */
inline void complete(TextEditor::AutoCompleteState& st, TextEditor* ed) {
    st.suggestions.clear();
    st.labels.clear();
    std::string line = ed->GetLineText(st.searchTermStart.line);
    // glyph index → bytes (UTF-8): characters are counted up to the beginning of the word
    size_t bytes = 0, glyph = 0;
    while (bytes < line.size() && glyph < st.searchTermStart.index) {
        unsigned char c = (unsigned char)line[bytes];
        bytes += c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        glyph++;
    }
    std::string before = line.substr(0, std::min(bytes, line.size()));
    const std::string& term = st.searchTerm;
    auto starts = [&](const std::string& s) { return s.size() >= term.size() && s.compare(0, term.size(), term) == 0 && s != term; };
    auto addList = [&](const std::vector<Item>& items) {
        for (auto& i : items) if (starts(i.name)) { st.suggestions.push_back(i.name); st.labels.push_back(std::string(i.name) + (i.sig[0] ? "   " + std::string(i.sig) : "")); }
    };
    if (!before.empty() && before.back() == '.') {
        // the object before the dot
        size_t k = before.size() - 1;
        while (k > 0 && (std::isalnum((unsigned char)before[k - 1]) || before[k - 1] == '_' || before[k - 1] == '.')) k--;
        std::string obj = before.substr(k, before.size() - 1 - k);
        if (obj == "math") addList(mathItems());
        else if (obj == "random") addList(randomItems());
        else if (obj == "self") {
            // fields assigned in the file: self.something = ...
            std::set<std::string> fields{"entity"};
            std::string all = ed->GetText();
            std::regex re("self\\.([A-Za-z_][A-Za-z0-9_]*)\\s*=");
            for (auto it = std::sregex_iterator(all.begin(), all.end(), re); it != std::sregex_iterator(); ++it) fields.insert((*it)[1]);
            std::regex mre("def ([A-Za-z_][A-Za-z0-9_]*)\\(self");
            for (auto it = std::sregex_iterator(all.begin(), all.end(), mre); it != std::sregex_iterator(); ++it) fields.insert((*it)[1]);
            for (auto& f : fields) if (starts(f)) { st.suggestions.push_back(f); st.labels.push_back(f == "entity" ? "entity   the object this behaviour is attached to" : f); }
        } else addList(members());
        return;
    }
    addList(keywords());
    addList(globals());
    // names from the current file: functions, classes, global variables
    std::set<std::string> local;
    std::string all = ed->GetText();
    std::regex re("(?:def|class)\\s+([A-Za-z_][A-Za-z0-9_]*)");
    for (auto it = std::sregex_iterator(all.begin(), all.end(), re); it != std::sregex_iterator(); ++it) local.insert((*it)[1]);
    // global variables: name = ... at the beginning of a line
    size_t pos = 0;
    while (pos < all.size()) {
        size_t e = all.find('\n', pos);
        if (e == std::string::npos) e = all.size();
        size_t j = pos;
        while (j < e && (std::isalnum((unsigned char)all[j]) || all[j] == '_')) j++;
        size_t q = j;
        while (q < e && all[q] == ' ') q++;
        if (j > pos && q < e && all[q] == '=' && (q + 1 >= e || all[q + 1] != '=') && !std::isdigit((unsigned char)all[pos])) local.insert(all.substr(pos, j - pos));
        pos = e + 1;
    }
    for (auto& n : local) {
        bool dup = false;
        for (auto& s : st.suggestions) if (s == n) dup = true;
        if (!dup && starts(n)) { st.suggestions.push_back(n); st.labels.push_back(n + "   (in this file)"); }
    }
}

}  // namespace vxlang
}  // namespace vxe
