// The section "Film" of the editor: cameras, keys and clips on a line of time, a picture of the finished frame, and the video. It has its own windows; the game and the
// film are two uses of the same scenes. How a film is kept and played: src/engine/film.h, how a video is made: src/app/filmmaker.h.
#include "editor.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <misc/cpp/imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>

#include "../../src/app/filmmaker.h"
#include "../../src/app/project.h"
#include "editor_film.h"
#include "editor_rows.h"
#include "settings.h"

#include "lang.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#undef near
#undef far
#undef small
#endif

namespace fs = std::filesystem;

namespace vxe {

using film::Track;

namespace {

/** What can change over time, with the name for it and the value where the project says nothing. */
struct Prop { const char *key, *name, *def; };
const Prop OBJECT[] = {{"pos", "Position", "[0,0,0]"}, {"rot", "Rotation", "[0,0,0]"}, {"scale", "Scale", "[1,1,1]"}, {"visible", "Visible", "true"}, {"color", "Color", "\"#e0e0e0\""}, {"emissive", "Emission", "0"},
                       {"roughness", "Roughness", "0.6"}, {"metal", "Metallic", "0"}, {"coat", "Clearcoat", "0"}, {"light_through", "Translucency", "0"}, {"velvet", "Sheen", "0"}, {"glass", "Glass", "0"}, {"bend", "Index of refraction", "1.5"}, {"flakes", "Metallic flakes", "0"}, {"relief", "Parallax depth", "0.5"}, {"uv_scale", "UV tiling", "1"}, {"pattern_scale", "Pattern scale", "1"}, {"pattern_color", "Pattern color", "\"#999999\""},
                       {"light_color", "Light color", "\"#ffffff\""}, {"intensity", "Intensity", "1"}, {"range", "Range", "10"}, {"spot_angle", "Cone angle", "35"}, {"effect_amount", "Amount", "1"}, {"effect_size", "Effect size", "1"}, {"effect_speed", "Effect speed", "1"}, {"waves", "Waves (m)", "0.25"}, {"wave_dir", "Direction", "0.6"}};
const Prop CAMERA[] = {{"pos", "Position", "[0,2,8]"}, {"rot", "Rotation", "[0,180,0]"}, {"fov", "Field of view", "50"}, {"focus", "Focus distance (m)", "8"}, {"blur", "Aperture", "0"}};
const Prop WORLD[] = {{"fade", "Fade", "0"}, {"exposure", "Exposure", "1"}, {"sun", "Sun direction", "[-0.5,-1,-0.35]"}, {"sun_power", "Sun intensity", "1"}, {"sun_color", "Sun color", "\"#fff4e0\""}, {"sky_top", "Sky – top", "\"#4a90d9\""},
                      {"sky_bottom", "Sky – horizon", "\"#cfe6f5\""}, {"ambient", "Ambient light", "\"#8fa6c4\""}, {"fog.0", "Fog color", "\"#cfe6f5\""}, {"fog.1", "Fog start", "40"}, {"fog.2", "Fog end", "150"}, {"haze", "Haze", "0"},
                      {"clouds", "Clouds", "0"}, {"contrast", "Contrast", "1.3"}, {"saturation", "Saturation", "1.25"}, {"bloom", "Bloom", "0.25"}, {"vignette", "Vignette", "0"}, {"grain", "Film grain", "0"},
                      {"sky_turn", "Panorama rotation angle", "0"}, {"sky_power", "Panorama brightness", "1"}, {"look_power", "Color grading intensity", "1"}, {"halation", "Halation", "0"}, {"flare", "Lens flare", "0"}, {"streaks", "Anamorphic streaks", "0"}, {"fringe", "Chromatic aberration", "0"}};
const char* const EASE_NAMES[] = {"Smooth", "Linear", "Constant", "Ease in", "Ease out", "Ease in and out", "Overshoot", "Rebound", "Elastic"};
const ImU32 PART[4] = {IM_COL32(232, 84, 84, 255), IM_COL32(120, 200, 80, 255), IM_COL32(84, 144, 255, 255), IM_COL32(210, 210, 210, 255)};
#define HOT accent32()
constexpr ImU32 KEY = IM_COL32(222, 226, 234, 255), DIM = IM_COL32(140, 147, 160, 255), TEXT = IM_COL32(214, 218, 226, 255);
float ROW = 24, RULER = 26;                 // larger for fingers

const Prop* propOf(const Json& track, const std::string& key) {
    const auto in = [&](const Prop* p, size_t n) -> const Prop* { for (size_t i = 0; i < n; i++) if (key == p[i].key) return p + i; return nullptr; };
    return track.has("camera") ? in(CAMERA, std::size(CAMERA)) : track.has("world") ? in(WORLD, std::size(WORLD)) : in(OBJECT, std::size(OBJECT));
}
const char* barsOf(const Json& t) { return t.has("object") ? "clips" : t.has("cuts") ? "cuts" : t.has("sounds") ? "sounds" : t.has("texts") ? "texts" : nullptr; }
Json vec(V3 v) { Json a = Json::array(); for (float x : {v.x, v.y, v.z}) a.push(std::round((double)x * 1000) / 1000); return a; }
V3 toV3(const Json& a, V3 d) { return a.size() == 3 ? V3((float)a[0].num(), (float)a[1].num(), (float)a[2].num()) : d; }
bool same(const Json& a, const Json& b) { return a.type() == b.type() && a.dump() == b.dump(); }
void diamond(ImDrawList* d, ImVec2 c, float r, ImU32 col, ImU32 edge = IM_COL32(20, 22, 26, 255)) {
    d->AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, col);
    d->AddQuad({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, edge, 1);
}
std::string clockText(double t, double fps) {
    char b[48];
    const int f = (int)std::llround(t * fps), whole = std::max(1, (int)std::lround(fps));
    snprintf(b, sizeof b, "%d:%02d:%02d", f / whole / 60, f / whole % 60, f % whole);
    return b;
}

}  // namespace

FilmRoom::FilmRoom() = default;
FilmRoom::~FilmRoom() = default;

bool Editor::filmOn() const { return room && room->on; }
Json& Editor::filmJson() { return proj.ref("films").ref(room->name); }
double Editor::filmSnap(double t) const { return std::max(0.0, std::round(t * room->film.fps) / room->film.fps); }

void Editor::filmChanged() { room->stale = true; room->version++; }

/** Between the two sections. */
void Editor::showFilm(bool on) {
    if (filmOn() == on) return;
    if (shell.phone) { sheet.clear(); drawer = false; }
    if (play) stopPlay();
    if (!room) { room = std::make_unique<FilmRoom>(); if (shell.phone) { room->side = 168; room->level = 1; ROW = 34; RULER = 34; } }
    FilmRoom& r = *room;
    r.on = on;
    r.playing = false;
    r.out.close();
    if (on) {
        if (!proj["films"].isObj()) proj.set("films", Json::object());
        if (!proj["films"].has(r.name)) r.name.clear();
        if (r.name.empty() && proj["films"].size()) openFilm(proj["films"].fields()[0].first);
        else if (r.name.empty()) newFilm();
        else openFilm(r.name);
    } else {
        rebuild();                      // everything stands where the scene says
    }
}

void Editor::openFilm(const std::string& name) {
    FilmRoom& r = *room;
    r.name = name;
    r.keys.clear();
    r.bar = r.barTrack = -1;
    r.camera.clear();
    r.t = r.clock = 0;
    filmChanged();
    r.film = film::Film::parse(filmJson());
    const std::string s = proj["films"][name]["scene"].str();
    if (proj["scenes"].has(s) && s != sceneName) switchScene(s); else rebuild();
    if (r.width > 0) r.zoom = std::clamp((r.width - r.side - 60) / (float)r.film.length, 4.0f, 400.0f);
    r.from = -0.25;
}

/** A film that can be played at once: a camera where the view is now. */
void Editor::newFilm() {
    FilmRoom& r = *room;
    std::string n;
    for (int i = 1; i < 1000; i++) if (n = T("Film ") + std::to_string(i); !proj["films"].has(n)) break;
    Json f = film::make(sceneName);
    Json& c = film::cameraTrack(f, T("Camera") + std::string(" 1"));
    const V3 look = film::lookRotation(camFwd());
    film::setKey(c, "pos", 0, vec(camEye));
    film::setKey(c, "rot", 0, vec(look));
    film::setKey(c, "fov", 0, 50);
    Json cut = Json::object();
    cut.set("t", 0); cut.set("camera", T("Camera") + std::string(" 1"));
    film::barTrack(f, "cuts").ref("cuts").push(cut);
    // the switch of cameras stands on top
    std::vector<Json>& all = f.ref("tracks").items();
    std::rotate(all.begin(), all.end() - 1, all.end());
    proj.ref("films").set(n, f);
    openFilm(n);
    snapshot();
}

// ---------------------------------------------------------------- the scene as the film has it now

/** Shows the values of this moment in the scene of the project, so that every panel of the editor works with them. */
void Editor::filmPose() {
    FilmRoom& r = *room;
    r.base.clear();
    for (const Track& k : r.film.tracks) if (k.kind == Track::Object && !k.mute) if (Json* e = project::entity(proj, k.object, sceneName))
        for (const auto& [n, c] : k.curves) {
            const Json v = c.json(r.t);
            r.base.push_back({k.object, n, (*e)[n], v, e->has(n)});
            e->set(n, v);
        }
    Json* s = selEntity();
    r.before = s ? *s : Json();
    r.beforeId = s ? selected : 0;
    r.posed = true;
}

/** Takes them out again; what the user changed meanwhile becomes a key. true: they were in. */
bool Editor::filmUnpose() {
    if (!room || !room->posed) return false;
    FilmRoom& r = *room;
    r.posed = false;
    for (const FilmRoom::Base& b : r.base) {
        Json* e = project::entity(proj, b.id, sceneName);
        if (!e) continue;
        const Json now = (*e)[b.prop];
        if (!same(now, b.shown) && !now.isNull()) {
            if (r.record) { film::setKey(film::objectTrack(filmJson(), b.id), b.prop, r.t, now); filmChanged(); }
            else r.lost = true;
        }
        if (b.had) e->set(b.prop, b.base); else e->remove(b.prop);
    }
    if (Json* e = r.beforeId ? project::entity(proj, r.beforeId, sceneName) : nullptr; e && r.record && !r.before.isNull()) for (const Prop& p : OBJECT) {
        bool held = false;
        for (const FilmRoom::Base& b : r.base) held |= b.id == r.beforeId && b.prop == p.key;
        const Json now = (*e)[p.key], old = r.before[p.key];
        if (held || same(now, old) || now.isNull()) continue;
        Json& k = film::objectTrack(filmJson(), r.beforeId);
        // the first key somewhere in the film: until then it was as the scene has it
        if (r.t > 1e-6) film::setKey(k, p.key, 0, old.isNull() ? Json::parse(p.def) : old);
        film::setKey(k, p.key, r.t, now);
        if (old.isNull()) e->remove(p.key); else e->set(p.key, old);
        filmChanged();
    }
    r.base.clear();
    return true;
}

/** Before the windows of a frame. */
void Editor::filmBegin(float dt) {
    if (!filmOn()) return;
    FilmRoom& r = *room;
    if (!proj["films"].has(r.name)) {
        if (proj["films"].size()) openFilm(proj["films"].fields()[0].first); else { newFilm(); }
    }
    if (r.stale) { r.film = film::Film::parse(filmJson()); r.stale = false; }
    if (r.film.scene != sceneName && proj["scenes"].has(r.film.scene)) switchScene(r.film.scene);
    ImGuiIO& io = ImGui::GetIO();
    if (!io.WantTextInput && !r.maker) {
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) filmRun(!r.playing);
        const double step = 1 / r.film.fps;
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && !io.KeyCtrl) { filmRun(false); r.t = filmSnap(std::max(0.0, r.t - step * (io.KeyShift ? 10 : 1))); }
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && !io.KeyCtrl) { filmRun(false); r.t = filmSnap(std::min(r.film.length, r.t + step * (io.KeyShift ? 10 : 1))); }
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_LeftArrow)) filmJump(-1);
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_RightArrow)) filmJump(1);
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) { filmRun(false); r.t = 0; }
        if (ImGui::IsKeyPressed(ImGuiKey_End, false)) { filmRun(false); r.t = filmSnap(r.film.length); }
        if (ImGui::IsKeyPressed(ImGuiKey_K, false) && !io.KeyCtrl) filmKeyHere();
    }
    if (r.playing) {
        r.clock += dt;
        if (r.clock >= r.film.length) {
            if (r.loop) { r.clock = std::fmod(r.clock, r.film.length); filmSoundsFrom(r.clock); }
            else { r.clock = r.film.length; filmRun(false); }
        }
        r.t = std::min(r.film.length, std::floor(r.clock * r.film.fps + 1e-6) / r.film.fps);
        filmSounds(r.clock);
    }
    filmPose();
    edit->holdFilm(r.film, r.t, false);
    r.shot = r.film.shot(r.t, [this](int id, V3& at) { return edit->entityMiddle(id, at); });
}

/** After them. */
void Editor::filmEnd() {
    if (!filmOn()) return;
    FilmRoom& r = *room;
    filmUnpose();
    if (r.lost && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { r.lost = false; status(T("Recording is off: the change was not saved as a keyframe")); }
    if (r.unsaved && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseDown(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsAnyItemActive()) { r.unsaved = false; snapshot(); }
}

void Editor::filmShow(const char* window) {
    const ImGuiWindow* w = ImGui::FindWindowByName((std::string("###") + window + "Film").c_str());
    if (w && w->DockNode && w->DockNode->TabBar) w->DockNode->TabBar->NextSelectedTabId = w->TabId;
}

// ---------------------------------------------------------------- playing

void Editor::filmRun(bool on) {
    FilmRoom& r = *room;
    if (on == r.playing) return;
    r.playing = on;
    if (on) {
        if (r.t >= r.film.length - 0.5 / r.film.fps) r.t = 0;
        r.clock = r.t;
        bool loud = false;
        for (const Track& k : r.film.tracks) loud |= k.kind == Track::Sounds && !k.bars.empty();
        if (loud) r.out.open(&r.mix);
        filmSoundsFrom(r.clock);
    } else { r.mix.stopAll(); r.voices.clear(); r.out.close(); }
}

/** Sounds that began earlier are in the middle of their way. */
void Editor::filmSoundsFrom(double t) {
    FilmRoom& r = *room;
    r.mix.stopAll();
    r.voices.clear();
    r.heard.clear();
    r.begin = t;
}

void Editor::filmSounds(double t) {
    FilmRoom& r = *room;
    int n = 0;
    for (const Track& k : r.film.tracks) if (k.kind == Track::Sounds) for (const film::Bar& b : k.bars) {
        const int i = n++;
        const bool has = b.json.has("len");
        if (k.mute) continue;
        if (t >= b.t && !r.heard.count(i)) {
            r.heard.insert(i);
            if (has && t >= b.end()) continue;
            std::vector<uint8_t> bytes;
            if (!edit->readAsset(b.what, bytes)) continue;
            const int id = r.mix.play(std::make_shared<const std::vector<uint8_t>>(std::move(bytes)), (float)b.json["volume"].num(1), 0, 1, b.json["loop"].boolean(false), false);
            if (id && r.begin > b.t + 0.02) r.mix.seek(id, r.begin - b.t);
            if (id) r.voices[i] = id;
        }
        if (has && t >= b.end()) if (const auto v = r.voices.find(i); v != r.voices.end()) { r.mix.stop(v->second); r.voices.erase(v); }
    }
}

/** To the next key, cut or clip in a direction. */
void Editor::filmJump(int way) {
    FilmRoom& r = *room;
    filmRun(false);
    double best = way > 0 ? r.film.length : 0;
    const auto look = [&](double t) { if (way > 0 ? t > r.t + 1e-4 && t < best : t < r.t - 1e-4 && t > best) best = t; };
    for (const Track& k : r.film.tracks) { for (const auto& [n, c] : k.curves) for (const film::Key& x : c.keys) look(x.t); for (const film::Bar& b : k.bars) { look(b.t); if (b.len > 0) look(b.end()); } }
    r.t = filmSnap(best);
}

/** K: a key for the place of what is selected. */
void Editor::filmKeyHere() {
    FilmRoom& r = *room;
    if (!r.camera.empty()) {
        Json& k = film::cameraTrack(filmJson(), r.camera);
        const film::Shot s = r.film.shot(r.camera, r.t, nullptr);
        film::setKey(k, "pos", r.t, vec(s.pos));
        film::setKey(k, "rot", r.t, vec(s.rot));
    } else if (Json* e = selEntity()) {
        Json& k = film::objectTrack(filmJson(), selected);
        const film::Track* have = nullptr;
        for (const Track& x : r.film.tracks) if (x.kind == Track::Object && x.object == selected) have = &x;
        for (const char* p : {"pos", "rot", "scale"}) {
            const bool there = have && have->curves.count(p);
            film::setKey(k, p, r.t, there ? have->curves.at(p).json(r.t) : (*e)[p].isNull() ? Json::parse(propOf(k, p)->def) : (*e)[p]);
        }
    } else return;
    filmChanged();
    snapshot();
}

// ---------------------------------------------------------------- the view

/** The camera that films now goes to where the view is. */
void Editor::filmCameraHere() {
    FilmRoom& r = *room;
    const std::string name = r.film.cameraAt(r.t);
    const Track* c = r.film.camera(name);
    if (!c) return;
    Json& k = film::cameraTrack(filmJson(), name);
    film::setKey(k, "pos", r.t, vec(camEye));
    if (!c->lookAt) film::setKey(k, "rot", r.t, vec(film::lookRotation(camFwd())));
    r.camera = name;
    r.unsaved = true;
    filmChanged();
}

/** The frame as it will be in the video: it gets better while nothing changes, and is made of a few pictures while the film plays. */
void Editor::filmPicture(int w, int h) {
    FilmRoom& r = *room;
    Target& to = filmRT;
    ensureTarget(to, pixels(w), pixels(h));
    if (r.stale) { r.film = film::Film::parse(filmJson()); r.stale = false; }
    if (!r.sum || r.sum->d.w != to.w || r.sum->d.h != to.h) {
        if (r.sum) old.push_back(r.sum);
        r.sum = dev.texture({to.w, to.h, gpu::Format::RGBA32F, 1, 1, gpu::SAMPLED | gpu::TARGET, false, "film: gathered"});
        r.gathered = 0;
    }
    const std::vector<double> key = {r.t, (double)r.version, (double)changes, (double)renderer.quality.level, (double)to.w, (double)to.h};
    if (key != r.key) { r.gathered = 0; r.key = key; }
    const int all = std::max(1, r.film.samples);
    int n = all, count;
    if (r.playing) {
        // as many as the card can do in the time of a frame
        const float want = 1.0f / (float)r.film.fps;
        if (frameTime < want * 0.55f) r.live = std::min(r.live + 0.05f, 16.0f); else if (frameTime > want * 0.95f) r.live = std::max(1.0f, r.live * 0.93f);
        n = count = std::max(1, (int)r.live);
        r.gathered = 0;
    } else {
        if (r.gathered >= all) return;
        count = r.gathered == 0 ? std::min(all, 2) : std::min(all - r.gathered, fps > 40 ? 3 : 1);
    }
    const bool selection = selected != 0;
    edit->setSelected(0);
    edit->setEditorOverlay(false);
    edit->showFilm(true);
    const bool exact = renderer.exact;
    renderer.exact = true;
    for (int i = 0; i < count; i++) {
        const int k = r.playing ? i : (int)((long long)r.gathered * 7919 % n);
        const FilmSample s = filmSample(k, n);
        const double t = std::clamp(r.film.sameShot(r.t, r.t + s.time * r.film.shutter / 360 / r.film.fps), 0.0, r.film.length);
        edit->holdFilm(r.film, t, true);
        edit->setTime(t);
        edit->frame(0, w, h, Input());
        FrameData fd = edit->frameData();
        throughLens(fd, edit->filmShot(), s, to.w, to.h);
        const float grain = fd.grain;
        fd.grain = 0;
        fd.grid = false;
        renderer.draw(to.view, editAssets, fd, edit->meshes(), edit->textures(), to.color);
        renderer.gather(r.sum, to.color, 1, r.gathered == 0);
        r.gathered++;
        if (i == count - 1) renderer.develop(r.sum, to.color, grain, (int)std::lround(r.t * r.film.fps));
    }
    renderer.exact = exact;
    edit->showFilm(false);
    edit->setEditorOverlay(true);
    if (selection) edit->setSelected(selected);
    edit->holdFilm(r.film, r.t, false);                       // the panels and the handles want the middle of the frame
}

/** Cameras and ways of the film in the free view. */
void Editor::filmLines(FrameData& fd) {
    FilmRoom& r = *room;
    const auto line = [&](V3 a, V3 b, Color c) { fd.lines.push_back({a, b}); fd.lineColors.push_back(c); };
    const std::string on = r.film.cameraAt(r.t);
    const auto where = [this](int id, V3& at) { return edit->entityMiddle(id, at); };
    for (const Track& k : r.film.tracks) {
        const bool chosen = k.kind == Track::Camera ? k.name == r.camera : k.kind == Track::Object && k.object == selected && r.camera.empty();
        if (k.kind == Track::Camera) {
            const film::Shot s = r.film.shot(k.name, r.t, where);
            const M4 m = M4::rotate(s.rot);
            const V3 f = m.dir(V3(0, 0, 1)), x = m.dir(V3(1, 0, 0)), y = m.dir(V3(0, 1, 0));
            const float d = 0.9f, hh = d * std::tan(s.fov * 0.0087266463f), ww = hh * (float)r.film.width / (float)r.film.height;
            const Color c = chosen ? Color{1, 0.54f, 0.24f, 1} : k.name == on ? Color{1, 1, 1, 0.9f} : Color{0.6f, 0.65f, 0.75f, 0.7f};
            const V3 q[4] = {s.pos + f * d + x * ww + y * hh, s.pos + f * d - x * ww + y * hh, s.pos + f * d - x * ww - y * hh, s.pos + f * d + x * ww - y * hh};
            for (int i = 0; i < 4; i++) { line(s.pos, q[i], c); line(q[i], q[(i + 1) % 4], c); }
            line(q[0] + y * 0.06f, s.pos + f * d + y * (hh + 0.25f), c); line(q[1] + y * 0.06f, s.pos + f * d + y * (hh + 0.25f), c);
        }
        const auto p = k.curves.find("pos");
        if (!chosen || p == k.curves.end() || p->second.keys.size() < 2) continue;
        // the way, with a mark for every key
        const double a = p->second.keys.front().t, b = p->second.keys.back().t;
        std::vector<double> v;
        V3 last;
        for (int i = 0; i <= 120; i++) {
            p->second.at(a + (b - a) * i / 120, v);
            const V3 q((float)v[0], (float)v[1], (float)v[2]);
            if (i) line(last, q, {1, 0.54f, 0.24f, 0.8f});
            last = q;
        }
        for (const film::Key& x : p->second.keys) { const V3 q((float)x.v[0], (float)x.v[1], (float)x.v[2]); for (const V3 e : {V3(0.09f, 0, 0), V3(0, 0.09f, 0), V3(0, 0, 0.09f)}) line(q - e, q + e, {1, 1, 1, 1}); }
    }
}

/** The view is free; what the camera of the film sees is a small picture in its corner. */
void Editor::filmOverlay(ImVec2 origin, float w, float h) {
    FilmRoom& r = *room;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float k = (float)r.film.width / (float)r.film.height, share = r.preview == 2 ? 0.6f : 0.32f, bar = shell.phone ? 38 : 28, pad = 10, big = shell.phone ? 1.4f : 1;
    const bool shown = r.preview > 0 && r.shot.any;
    float W = 250, H = 0;
    if (shown) {
        W = w * share; H = W / k;
        if (H > h * (share + 0.12f)) { H = h * (share + 0.12f); W = H * k; }
        W = std::floor(std::max(W, 120.0f)); H = std::floor(W / k);
        filmPicture((int)W, (int)H);
    }
    const float wide = std::max(W, shell.phone ? 262.0f : 250.0f);
    const ImVec2 b(origin.x + w - pad, origin.y + h - pad), a(b.x - wide, b.y - H - bar);
    r.insetA = a; r.insetB = b;
    d->AddRectFilled(a, b, IM_COL32(20, 21, 24, 240), 6);
    if (shown && filmRT.color) d->AddImage((ImTextureID)(intptr_t)filmRT.color, ImVec2(b.x - wide * 0.5f - W * 0.5f, b.y - H), ImVec2(b.x - wide * 0.5f + W * 0.5f, b.y));
    d->AddRect(a, b, accent32(200), 6, 0, 1.5f);
    const std::string name = r.shot.any ? r.film.cameraAt(r.t) : std::string(T("The film has no camera"));
    d->PushClipRect(a, ImVec2(b.x - 126 * big, b.y), true);
    d->AddText(ImVec2(a.x + 10, a.y + (bar - ImGui::GetFontSize()) * 0.5f), IM_COL32(230, 232, 236, 255), name.c_str());
    d->PopClipRect();
    float x = b.x - 4;
    const auto button = [&](const char* id, const char* text, const char* tip, float size, bool on) {
        size *= big;
        x -= size;
        ImGui::SetCursorScreenPos(ImVec2(x, a.y + 3));
        ImGui::SetNextItemAllowOverlap();
        const bool hit = ImGui::InvisibleButton(id, ImVec2(size - 3, bar - 6));
        const bool hot = ImGui::IsItemHovered();
        if (hot) ImGui::SetTooltip("%s", T(tip));
        d->AddRectFilled(ImVec2(x, a.y + 3), ImVec2(x + size - 3, a.y + bar - 3), hot ? IM_COL32(74, 79, 90, 255) : on ? accent32(70) : IM_COL32(44, 47, 54, 255), 4);
        const ImVec2 t = ImGui::CalcTextSize(text);
        d->AddText(ImVec2(x + (size - 3 - t.x) * 0.5f, a.y + bar * 0.5f - t.y * 0.5f), IM_COL32(230, 232, 236, 255), text);
        return hit;
    };
    if (button("##off", "-", "Hide camera preview", 26, r.preview == 0)) r.preview = 0;
    if (button("##small", "S", "Small preview", 26, r.preview == 1)) r.preview = 1;
    if (button("##large", "L", "Large preview", 26, r.preview == 2)) r.preview = 2;
    if (r.shot.any && button("##here", "+", "Align the camera with the current view and add a keyframe at the playhead", 34, false)) filmCameraHere();
    if (r.shot.any) guideMark("here");
}

// ---------------------------------------------------------------- the line of time

namespace {
std::string barTitle(const Json& t, const Json& b) {
    if (t.has("sounds")) { const std::string f = b["file"].str(); return f.substr(f.find_last_of('/') + 1); }
    return t.has("cuts") ? b["camera"].str() : t.has("texts") ? b["text"].str() : b["clip"].str();
}
}  // namespace

std::string Editor::trackTitle(const Json& t) {
    if (t.has("object")) { const Json* e = project::entity(proj, (int)t["object"].num(), sceneName); return e ? (*e)["name"].str() : std::string(T("(missing object)")); }
    if (t.has("camera")) return t["camera"].str();
    return t.has("cuts") ? T("Cuts") : t.has("sounds") ? T("Sounds") : t.has("texts") ? T("Titles") : T("World");
}

/** The value a property has now, for a new key. */
Json Editor::filmValue(const Json& track, const std::string& prop) {
    FilmRoom& r = *room;
    for (const Track& k : r.film.tracks) if (k.index < (int)filmJson()["tracks"].size() && &filmJson()["tracks"][(size_t)k.index] == &track) if (const auto c = k.curves.find(prop); c != k.curves.end()) return c->second.json(r.t);
    Json v;
    if (track.has("object")) { if (const Json* e = project::entity(proj, (int)track["object"].num(), sceneName)) v = (*e)[prop]; }
    else if (track.has("world")) {
        const Json& env = sceneJson()["environment"];
        const size_t dot = prop.find('.');
        v = dot == std::string::npos ? env[prop] : env[prop.substr(0, dot)][(size_t)std::atoi(prop.c_str() + dot + 1)];
    }
    const Prop* p = propOf(track, prop);
    return v.isNull() ? p ? Json::parse(p->def) : Json(0) : v;
}

void Editor::filmMoveKeys(double by) {
    FilmRoom& r = *room;
    // always from how it was before the drag: keys that are passed on the way are not lost
    filmJson().set("tracks", r.dragFrom);
    std::set<FilmRoom::Pick> moved;
    Json& tracks = filmJson().ref("tracks");
    std::map<std::pair<int, std::string>, std::vector<Json>> taken;
    for (const FilmRoom::Pick& p : r.dragKeys) {
        if (p.track >= (int)tracks.size()) continue;
        Json& keys = tracks.at((size_t)p.track).ref("curves").ref(p.prop);
        for (size_t i = 0; i < keys.size(); i++) if (std::fabs(keys[i]["t"].num() - p.t) < 1e-4) { taken[{p.track, p.prop}].push_back(keys[i]); keys.erase(i); break; }
    }
    for (auto& [where, list] : taken) {
        Json& keys = tracks.at((size_t)where.first).ref("curves").ref(where.second);
        for (Json k : list) {
            const double t = std::round(filmSnap(std::max(0.0, k["t"].num() + by)) * 100000) / 100000;
            k.set("t", t);
            size_t at = 0;
            while (at < keys.size() && keys[at]["t"].num() < t - 1e-4) at++;
            if (at < keys.size() && std::fabs(keys[at]["t"].num() - t) < 1e-4) keys.at(at) = k; else keys.items().insert(keys.items().begin() + (long)at, k);
            moved.insert({where.first, where.second, t});
        }
    }
    r.keys = moved;
    filmChanged();
}

void Editor::filmDeleteSelected() {
    FilmRoom& r = *room;
    Json& tracks = filmJson().ref("tracks");
    if (r.barTrack >= 0 && r.barTrack < (int)tracks.size()) {
        Json& t = tracks.at((size_t)r.barTrack);
        if (const char* b = barsOf(t)) t.ref(b).erase((size_t)std::max(0, r.bar));
        r.bar = r.barTrack = -1;
    } else if (!r.keys.empty()) {
        for (const FilmRoom::Pick& p : r.keys) if (p.track < (int)tracks.size()) film::removeKey(tracks.at((size_t)p.track), p.prop, p.t);
        r.keys.clear();
    } else return;
    filmChanged();
    snapshot();
}

void Editor::filmCopy() {
    FilmRoom& r = *room;
    r.copied.clear();
    double first = 1e18;
    for (const FilmRoom::Pick& p : r.keys) first = std::min(first, p.t);
    const Json& tracks = filmJson()["tracks"];
    for (const FilmRoom::Pick& p : r.keys) for (const Json& k : tracks[(size_t)p.track]["curves"][p.prop].items()) if (std::fabs(k["t"].num() - p.t) < 1e-4) { Json c = k; c.set("t", p.t - first); r.copied.push_back({p.track, p.prop, c}); }
}
void Editor::filmPaste() {
    FilmRoom& r = *room;
    Json& tracks = filmJson().ref("tracks");
    r.keys.clear();
    for (const FilmRoom::Copied& c : r.copied) {
        if (c.track >= (int)tracks.size()) continue;
        const double t = std::round(filmSnap(r.t + c.key["t"].num()) * 100000) / 100000;
        film::setKey(tracks.at((size_t)c.track), c.prop, t, c.key["v"], c.key["ease"].str("smooth"));
        r.keys.insert({c.track, c.prop, t});
    }
    if (r.copied.empty()) return;
    filmChanged();
    snapshot();
}

/** What can be added to a film. */
void Editor::filmAddMenu() {
    FilmRoom& r = *room;
    Json& f = filmJson();
    bool ch = false;
    const auto freeName = [&] { std::string n; for (int i = 1; i < 1000; i++) if (n = T("Camera") + std::string(" ") + std::to_string(i); !r.film.camera(n)) break; return n; };
    if (ImGui::MenuItem("Camera at current view")) {
        // where the free view is, or beside the one that is on
        const std::string n = freeName();
        Json& c = film::cameraTrack(f, n);
        film::setKey(c, "pos", 0, vec(camEye));
        film::setKey(c, "rot", 0, vec(film::lookRotation(camFwd())));
        film::setKey(c, "fov", 0, std::round((double)viewFov));
        if (r.t > 1e-6 || r.film.cameraAt(0).empty()) { Json cut = Json::object(); cut.set("t", r.film.cameraAt(0).empty() ? 0 : r.t); cut.set("camera", n); film::barTrack(f, "cuts").ref("cuts").push(cut); }
        r.camera = n;
        select(0);
        r.camera = n;
        ch = true;
    }
    if (ImGui::MenuItem("Orbit camera around selection", nullptr, false, selected != 0)) {
        V3 at;
        if (edit->entityMiddle(selected, at)) {
            const std::string n = freeName();
            Json& c = film::cameraTrack(f, n);
            const V3 a = edit->entityBoundsMin(selected), b = edit->entityBoundsMax(selected);
            const float size = std::max(0.5f, (b - a).len()), far = size * 1.7f;
            c.set("look_at", selected);
            film::setKey(c, "rot", 0, vec(V3(0, 0, 0)));
            film::setKey(c, "fov", 0, 42);
            Json keys = Json::array();
            const double turn = 6.283185307179586, speed = turn / r.film.length;
            for (int i = 0; i <= 8; i++) {
                // the slopes make a circle out of eight keys
                const double x = turn * i / 8;
                Json k = Json::object(), s = Json::array();
                k.set("t", std::round(r.film.length * i / 8 * 100000) / 100000);
                k.set("v", vec(at + V3((float)std::sin(x) * far, size * 0.35f, (float)std::cos(x) * far)));
                for (double d : {std::cos(x) * far * speed, 0.0, -std::sin(x) * far * speed}) s.push(std::round(d * 10000) / 10000);
                k.set("in", s); k.set("out", s);
                keys.push(k);
            }
            c.ref("curves").set("pos", keys);
            Json cut = Json::object(); cut.set("t", r.t); cut.set("camera", n);
            Json& cuts = film::barTrack(f, "cuts").ref("cuts");
            for (size_t i = 0; i < cuts.size(); i++) if (std::fabs(cuts[i]["t"].num() - r.t) < 1e-4) cuts.erase(i--);
            cuts.push(cut);
            r.camera = n;
            ch = true;
        }
    }
    ImGui::Separator();
    if (ImGui::BeginMenu("Object")) {
        for (const Json& e : sceneJson()["entities"].items()) {
            const int id = (int)e["id"].num();
            ImGui::PushID(id);
            if (ImGui::MenuItem((e["name"].str() + "##o").c_str(), nullptr, film::findObjectTrack(f, id) != nullptr)) { film::objectTrack(f, id); select(id); ch = true; }
            ImGui::PopID();
        }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Title")) {
        Json x = Json::object();
        x.set("t", r.t); x.set("len", std::min(3.0, std::max(0.5, r.film.length - r.t))); x.set("text", T("Title")); x.set("size", 8); x.set("y", 0.5);
        Json& l = film::barTrack(f, "texts").ref("texts");
        l.push(x);
        filmChanged(); ch = true;
        for (size_t i = 0; i < f["tracks"].size(); i++) if (f["tracks"][i].has("texts")) { r.barTrack = (int)i; r.bar = (int)l.size() - 1; r.keys.clear(); }
    }
    if (ImGui::BeginMenu("Sound")) {
        bool any = false;
        scanAssets();
        for (const AssetItem& a : assetList) if (a.kind == "sound") { any = true; if (ImGui::MenuItem((a.name + "##s").c_str())) { filmAddSound(a.name, r.t); ch = true; } }
        if (!any) ImGui::TextDisabled("Import an audio file first (.wav .mp3 .ogg) by dragging it onto the window");
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("World lighting and atmosphere")) { film::worldTrack(f); ch = true; }
    if (ImGui::MenuItem("Fade in and out")) {
        Json& w = film::worldTrack(f);
        const double L = r.film.length, d = std::min(0.7, L / 4);
        w.ref("curves").remove("fade");
        film::setKey(w, "fade", 0, 1); film::setKey(w, "fade", filmSnap(d), 0); film::setKey(w, "fade", filmSnap(L - d), 0); film::setKey(w, "fade", filmSnap(L), 1);
        ch = true;
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Record physics…")) r.askPhysics = true;
    if (ch) { filmChanged(); snapshot(); }
}

void Editor::filmAddSound(const std::string& file, double t) {
    Json x = Json::object();
    x.set("t", filmSnap(t)); x.set("file", file); x.set("volume", 1);
    film::barTrack(filmJson(), "sounds").ref("sounds").push(x);
    filmChanged();
}

void Editor::timelinePanel() {
    if (!panel("Timeline")) { ImGui::End(); return; }
    FilmRoom& r = *room;
    if (r.stale) { r.film = film::Film::parse(filmJson()); r.stale = false; }
    ImGuiIO& io = ImGui::GetIO();
    r.width = ImGui::GetContentRegionAvail().x;
    // ---- which film, and how it runs
    // a narrow phone has two lines of buttons
    const auto beside = [&](float gap, float size) { ImGui::SameLine(0, gap); if (shell.phone && ImGui::GetCursorPosX() + size > ImGui::GetWindowWidth() - 6) ImGui::NewLine(); };
    const float B = shell.phone ? 38 : 28;
    const auto video = [&] {
        ImGui::PushStyleColor(ImGuiCol_Button, accentVec(1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accentVec(1, 0.15f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.1f, 0.07f, 0.04f, 1));
        if (ImGui::Button("Render video", ImVec2(146, B))) r.showRender = true;
        guideMark("video");
        ImGui::PopStyleColor(3);
    };
    const bool narrow = shell.phone && ImGui::GetWindowWidth() < 640;        // the ruler says the time as well
    ImGui::SetNextItemWidth(shell.phone ? 118 : 150);
    if (ImGui::BeginCombo("##film", r.name.c_str())) {
        std::string to;
        for (auto& [n, f] : proj["films"].fields()) if (ImGui::Selectable((n + "##f").c_str(), n == r.name)) to = n;
        ImGui::Separator();
        if (ImGui::Selectable("New film")) { filmUnpose(); newFilm(); filmPose(); }
        if (ImGui::Selectable("Duplicate film")) { std::string n = r.name + T(" (copy)"); while (proj["films"].has(n)) n += "+"; proj.ref("films").set(n, Json(filmJson())); to = n; }
        if (ImGui::Selectable("Delete film", false, proj["films"].size() < 2 ? ImGuiSelectableFlags_Disabled : 0)) { proj.ref("films").remove(r.name); to = proj["films"].fields()[0].first; }
        ImGui::EndCombo();
        if (!to.empty()) { filmUnpose(); openFilm(to); snapshot(); filmPose(); }
    }
    ImGui::SameLine(0, 6);
    if (ImGui::Button("+  Add")) ImGui::OpenPopup("add to the film");
    if (ImGui::BeginPopup("add to the film")) { filmUnpose(); filmAddMenu(); filmPose(); ImGui::EndPopup(); }
    if (narrow) { ImGui::SameLine(0, 6); video(); } else beside(14, B);
    if (icons::button("first", "first", false, "Go to start (Home)", B)) { filmRun(false); r.t = 0; }
    beside(2, B);
    if (icons::button("before", "keyback", false, "Previous keyframe (Ctrl+Left)", B)) filmJump(-1);
    beside(2, B);
    if (icons::button("run", r.playing ? "pause" : "play", r.playing, "Play or pause (Space)", B)) filmRun(!r.playing);
    guideMark("run");
    beside(2, B);
    if (icons::button("after", "keynext", false, "Next keyframe (Ctrl+Right)", B)) filmJump(1);
    beside(2, B);
    if (icons::button("loop", "loop", r.loop, "Loop playback", B)) r.loop = !r.loop;
    beside(10, B);
    if (icons::button("record", "record", r.record, "Recording: every change adds a keyframe at the playhead", B)) r.record = !r.record;
    beside(2, B);
    if (icons::button("keyhere", "key", false, "Add a keyframe for the selected object or camera (K)", B)) filmKeyHere();
    if (!narrow) {
    beside(12, 130);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s  /  %s", clockText(r.t, r.film.fps).c_str(), clockText(r.film.length, r.film.fps).c_str());
    }
    beside(narrow ? 2 : 16, B);
    if (icons::button("curves", "curve", r.curves, "Curve editor", B)) r.curves = !r.curves;
    if (narrow) {} else if (shell.phone) beside(12, 124); else ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8, r.width - 118));
    if (!narrow) video();

    // ---- rows
    struct Row { int track; std::string prop; bool bars; };
    std::vector<Row> rows;
    Json& tracks = filmJson().ref("tracks");
    if (!tracks.isArr()) tracks = Json::array();
    for (int i = 0; i < (int)tracks.size(); i++) {
        const Json& t = tracks[(size_t)i];
        const char* bars = barsOf(t);
        rows.push_back({i, "", bars && !t.has("object")});
        if (r.folded.count(trackTitle(t))) continue;
        if (t.has("object") && (t["clips"].size() || !edit->entityJson((int)t["object"].num())["_clips"].isNull())) rows.push_back({i, "#clips", true});
        for (auto& [n, k] : t["curves"].fields()) rows.push_back({i, n, false});
    }
    const ImVec2 at = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail();
    if (size.x < 200 || size.y < 60) { ImGui::End(); return; }
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float x0 = at.x + r.side, x1 = at.x + size.x, y0 = at.y + RULER, y1 = at.y + size.y;
    const auto X = [&](double t) { return x0 + (float)((t - r.from) * r.zoom); };
    const auto TT = [&](float x) { return r.from + (x - x0) / r.zoom; };
    const float full = (float)rows.size() * ROW + ROW;
    // an object that was selected in the scene is looked up here
    if (const int now = selected; now != r.lastSelected) {
        r.lastSelected = now;
        if (now) for (size_t i = 0; i < rows.size(); i++) if (rows[i].prop.empty() && (int)tracks[(size_t)rows[i].track]["object"].num(0) == now) {
            const float y = (float)i * ROW, room_ = size.y - RULER;
            if (y < r.scroll || y + ROW * 4 > r.scroll + room_) r.scroll = std::max(0.0f, y - room_ * 0.3f);
            if (r.curveTrack != rows[i].track) { r.curveTrack = rows[i].track; r.curveProp.clear(); }
        }
    }
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton("##time", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
    const ImVec2 m = io.MousePos;
    const bool right = m.x >= x0;
    if (over && io.MouseWheel != 0) {
        if (io.KeyCtrl || (r.curves && right && !io.KeyShift)) { const double t = TT(m.x); r.zoom = std::clamp(r.zoom * std::pow(1.18f, io.MouseWheel), 2.0f, 2000.0f); r.from = t - (m.x - x0) / r.zoom; }
        else if (io.KeyShift) r.from -= io.MouseWheel * 60 / r.zoom;
        else r.scroll -= io.MouseWheel * ROW * 2;
    }
    if (over && io.MouseWheelH != 0) r.from -= io.MouseWheelH * 60 / r.zoom;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) r.drag = FilmRoom::Pan;
    if (r.drag == FilmRoom::Pan) { r.from -= io.MouseDelta.x / r.zoom; r.scroll -= io.MouseDelta.y; if (!ImGui::IsMouseDown(shell.phone ? ImGuiMouseButton_Left : ImGuiMouseButton_Middle)) r.drag = FilmRoom::None; }
    if (r.pinching) {                                       // two fingers: closer, further, along
        const float mx = (shell.touches[0].x + shell.touches[1].x) * 0.5f;
        const double t = TT(mx - shell.panX);
        r.zoom = std::clamp(r.zoom * shell.pinch, 2.0f, 2000.0f);
        r.from = t - (mx - x0) / r.zoom;
        r.scroll -= shell.panY;
    }
    r.from = std::clamp(r.from, -20.0 / r.zoom - 0.2, r.film.length);
    r.scroll = std::clamp(r.scroll, 0.0f, std::max(0.0f, full - (y1 - y0)));
    d->AddRectFilled(at, ImVec2(x1, y1), IM_COL32(24, 26, 30, 255), 4);
    d->AddRectFilled(ImVec2(x0, at.y), ImVec2(x1, y0), IM_COL32(32, 35, 41, 255));
    // the ruler: marks at even distances of time
    const double fps = r.film.fps;
    d->PushClipRect(ImVec2(x0, at.y), ImVec2(x1, y1), true);
    d->AddRectFilled(ImVec2(X(r.film.length), at.y), ImVec2(x1 + 1, y1), IM_COL32(0, 0, 0, 70));
    d->AddRectFilled(ImVec2(x0, at.y), ImVec2(std::max(x0, X(0)), y1), IM_COL32(0, 0, 0, 70));
    double name = 1, step = 1;
    for (double s : {1 / fps, 2 / fps, 5 / fps, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0, 300.0, 600.0}) { name = s; if (s * r.zoom > 58) break; }
    // small marks: frames, or parts of a second that are whole frames
    for (int n : {(int)std::lround(name * fps), 10, 5, 4, 3, 2, 1}) if (n > 0 && std::fabs(name * fps / n - std::round(name * fps / n)) < 1e-6 && name / n * r.zoom > 7) { step = name / n; break; }
    if (step > name) step = name;
    for (long i = (long)std::ceil(std::max(0.0, r.from) / step - 1e-6); X((double)i * step) < x1; i++) {
        const double t = (double)i * step;
        const bool big = std::fabs(t / name - std::round(t / name)) < 1e-3;
        d->AddLine(ImVec2(X(t), y0 - (big ? 10.0f : 5.0f)), ImVec2(X(t), y0), IM_COL32(120, 126, 140, 255));
        d->AddLine(ImVec2(X(t), y0), ImVec2(X(t), y1), big ? IM_COL32(255, 255, 255, 16) : IM_COL32(255, 255, 255, 6));
        if (big) { char b[24]; if (t < 60) snprintf(b, sizeof b, name < 1 ? "%.2f" : "%.0f s", t); else snprintf(b, sizeof b, "%d:%02d", (int)t / 60, (int)t % 60); d->AddText(ImGui::GetFont(), 12, ImVec2(X(t) + 4, at.y + 3), DIM, b); }
    }
    d->PopClipRect();

    bool ch = false, hit = false;
    const bool click = over && ImGui::IsMouseClicked(ImGuiMouseButton_Left), menu = over && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    if (click && right && m.y < y0) { r.drag = FilmRoom::Scrub; filmRun(false); }
    if (r.drag == FilmRoom::Scrub) { r.t = std::clamp(filmSnap(TT(std::clamp(m.x, x0, x1))), 0.0, r.film.length); hit = true; }

    if (r.curves) filmCurves(ImVec2(x0, y0), ImVec2(x1, y1), over && right && m.y > y0, hit);
    // ---- the rows
    d->PushClipRect(ImVec2(at.x, y0), ImVec2(x1, y1), true);
    const float mid = (ROW - 24) * 0.5f;
    static int menuTrack = -1; static std::string menuProp; static double menuT = 0;
    for (int n = 0; n < (int)rows.size(); n++) {
        const Row& row = rows[(size_t)n];
        const float y = y0 + (float)n * ROW - r.scroll;
        if (y > y1 || y + ROW < y0) continue;
        Json& t = tracks.at((size_t)row.track);
        const bool head = row.prop.empty(), here = over && m.y >= std::max(y, y0) && m.y < y + ROW;
        const std::string title = trackTitle(t);
        const bool chosen = t.has("object") ? r.camera.empty() && selected == (int)t["object"].num() : t.has("camera") && r.camera == t["camera"].str();
        if (head) d->AddRectFilled(ImVec2(at.x, y), ImVec2(x1, y + ROW - 1), IM_COL32(255, 255, 255, 9));
        if (chosen) d->AddRectFilled(ImVec2(at.x, y), ImVec2(x0, y + ROW - 1), head ? accent32(46) : accent32(18));
        else if (here && !right) d->AddRectFilled(ImVec2(at.x, y), ImVec2(x0, y + ROW - 1), IM_COL32(255, 255, 255, 12));
        const bool mute = t["mute"].boolean(false);
        // left: names and buttons
        d->PushClipRect(ImVec2(at.x, y0), ImVec2(x0 - 1, y1), true);
        const auto small = [&](const char* icon, float x, bool on, const char* tip) {
            const bool h = here && m.x >= x && m.x < x + 20;
            icons::draw(icon, x + 1, y + 3 + mid, 17, h ? IM_COL32(255, 255, 255, 255) : on ? HOT : DIM);
            if (h) { ImGui::SetTooltip("%s", T(tip)); if (click) { hit = true; return true; } }
            return false;
        };
        if (head) {
            const bool closed = r.folded.count(title) > 0, more = !row.bars;
            if (more) {
                const ImVec2 c(at.x + 11, y + ROW * 0.5f);
                if (closed) d->AddTriangleFilled({c.x - 3, c.y - 4}, {c.x - 3, c.y + 4}, {c.x + 4, c.y}, DIM); else d->AddTriangleFilled({c.x - 4, c.y - 3}, {c.x + 4, c.y - 3}, {c.x, c.y + 4}, DIM);
                if (here && click && m.x < at.x + 20) { hit = true; if (closed) r.folded.erase(title); else r.folded.insert(title); }
            }
            icons::draw(t.has("camera") ? "camera" : t.has("cuts") ? "film" : t.has("sounds") ? "sound" : t.has("texts") ? "script" : t.has("world") ? "light" : "cube", at.x + 21, y + 3 + mid, 17, mute ? IM_COL32(110, 115, 125, 255) : IM_COL32(190, 200, 215, 255));
            d->AddText(ImVec2(at.x + 43, y + 4 + mid), mute ? IM_COL32(120, 125, 135, 255) : TEXT, title.c_str());
            if (small(mute ? "eye_off" : "eye", x0 - 24, false, mute ? "Disabled: the track is ignored in the film" : "On")) { if (mute) t.remove("mute"); else t.set("mute", true); ch = true; }
            if (more && small("plus", x0 - 46, false, "Animate another property")) { menuTrack = row.track; ImGui::OpenPopup("more of a track"); }
            if (here && !right && click && !hit) {
                hit = true;
                r.bar = r.barTrack = -1; r.keys.clear();
                if (t.has("object")) { select((int)t["object"].num()); r.camera.clear(); filmShow("Inspector"); }
                else if (t.has("camera")) { const std::string c = t["camera"].str(); select(0); r.camera = c; filmShow("Film"); }
                r.curveTrack = row.track; r.curveProp.clear();
            }
            if (here && !right && menu) { menuTrack = row.track; ImGui::OpenPopup("track menu"); hit = true; }
        } else {
            const Prop* p = row.bars ? nullptr : propOf(t, row.prop);
            const char* label = row.bars ? T("Animations") : p ? T(p->name) : row.prop.c_str();
            const bool curve = r.curves && r.curveTrack == row.track && (r.curveProp == row.prop || (r.curveProp.empty() && row.prop == "pos"));
            d->AddText(ImVec2(at.x + 43, y + 4 + mid), curve ? HOT : IM_COL32(170, 176, 188, 255), label);
            if (!row.bars) {
                const Json& keys = t["curves"][row.prop];
                bool there = false;
                for (const Json& k : keys.items()) there |= std::fabs(k["t"].num() - r.t) < 1e-3;
                if (small("key", x0 - 24, there, there ? "Remove keyframe" : "Add keyframe at the playhead")) {
                    if (there) film::removeKey(t, row.prop, r.t); else film::setKey(t, row.prop, r.t, filmValue(t, row.prop));
                    ch = true;
                }
                if (here && !right && click && !hit) { hit = true; r.curveTrack = row.track; r.curveProp = row.prop; r.keys.clear(); r.bar = r.barTrack = -1; for (const Json& k : keys.items()) r.keys.insert({row.track, row.prop, k["t"].num()}); }
                if (here && !right && menu) { menuTrack = row.track; menuProp = row.prop; ImGui::OpenPopup("row menu"); hit = true; }
            } else if (small("plus", x0 - 24, false, "Add animation at the playhead")) { menuTrack = row.track; menuT = r.t; ImGui::OpenPopup("new clip"); }
        }
        d->PopClipRect();
        d->AddLine(ImVec2(at.x, y + ROW - 1), ImVec2(x1, y + ROW - 1), IM_COL32(0, 0, 0, 60));
        if (r.curves || ch) continue;
        // right: bars or keys
        d->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y1), true);
        if (row.bars) {
            const char* list = barsOf(t);
            Json& bars = t.ref(list);
            if (!bars.isArr()) bars = Json::array();
            for (int i = 0; i < (int)bars.size(); i++) {
                const Json& b = bars[(size_t)i];
                const double from = b["t"].num();
                double len = b["len"].num(t.has("sounds") ? filmSoundLength(b["file"].str()) : 1);
                if (t.has("cuts")) { len = r.film.length - from; for (const Json& o : bars.items()) if (o["t"].num() > from + 1e-6) len = std::min(len, o["t"].num() - from); }
                const float a = X(from), e = std::max(a + 6, X(from + len));
                const bool on = r.barTrack == row.track && r.bar == i;
                const bool h = here && right && m.x >= a - 3 && m.x <= e + 3 && !hit;
                const ImU32 c = t.has("cuts") ? (i % 2 ? IM_COL32(72, 96, 138, 255) : IM_COL32(86, 112, 158, 255)) : t.has("sounds") ? IM_COL32(66, 128, 92, 255) : t.has("texts") ? IM_COL32(134, 92, 150, 255) : IM_COL32(150, 98, 52, 255);
                d->AddRectFilled(ImVec2(a, y + 2), ImVec2(e - 1, y + ROW - 3), mute ? IM_COL32(70, 73, 80, 255) : c, 4);
                if (on) d->AddRect(ImVec2(a, y + 2), ImVec2(e - 1, y + ROW - 3), HOT, 4.0f, 0, 2.0f);
                else if (h) d->AddRect(ImVec2(a, y + 2), ImVec2(e - 1, y + ROW - 3), IM_COL32(255, 255, 255, 120), 4);
                d->PushClipRect(ImVec2(std::max(a, x0), y0), ImVec2(std::max(a, e - 4), y1), true);
                d->AddText(ImVec2(std::max(a, x0) + 7, y + 4 + mid), IM_COL32(240, 243, 248, 255), barTitle(t, b).c_str());
                if (t.has("cuts") && b["blend"].num() > 0) d->AddTriangleFilled(ImVec2(a, y + ROW - 3), ImVec2(X(from + b["blend"].num()), y + ROW - 3), ImVec2(a, y + 2), IM_COL32(255, 255, 255, 40));
                d->PopClipRect();
                const bool sizes = !t.has("cuts");
                const bool left = h && sizes && m.x < a + (shell.phone ? 12 : 5), end = h && sizes && !left && m.x > e - (shell.phone ? 14 : 6);
                if (left || end) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                if (h && (click || menu)) {
                    hit = true;
                    r.barTrack = row.track; r.bar = i; r.keys.clear();
                    filmShow("Film");
                    if (t.has("object")) { select((int)t["object"].num()); r.camera.clear(); }
                    if (menu) ImGui::OpenPopup("bar menu");
                    else { r.drag = left ? FilmRoom::Left : end ? FilmRoom::Right : FilmRoom::Bar; r.grab = TT(m.x); r.dragFrom = b; if (!b.has("len")) r.dragFrom.set("len", len); r.moved = false; }
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) r.t = std::clamp(filmSnap(from), 0.0, r.film.length);
                }
            }
            if (here && right && !hit && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                hit = true;
                menuTrack = row.track; menuT = filmSnap(TT(m.x));
                if (t.has("cuts")) ImGui::OpenPopup("new cut"); else if (t.has("object")) ImGui::OpenPopup("new clip");
            }
        } else {
            std::set<double> times;
            const auto add = [&](const std::string& p) { for (const Json& k : t["curves"][p].items()) times.insert(k["t"].num()); };
            if (head) for (auto& [p, k] : t["curves"].fields()) add(p); else add(row.prop);
            const auto picks = [&](double time) { std::vector<FilmRoom::Pick> v; for (auto& [p, k] : t["curves"].fields()) if (head || p == row.prop) for (const Json& x : k.items()) if (std::fabs(x["t"].num() - time) < 1e-4) v.push_back({row.track, p, x["t"].num()}); return v; };
            if (times.size() > 1) d->AddLine(ImVec2(X(*times.begin()), y + ROW * 0.5f), ImVec2(X(*times.rbegin()), y + ROW * 0.5f), IM_COL32(255, 255, 255, 26), 2);
            float last = -100;
            for (double time : times) {
                const ImVec2 c(X(time), y + ROW * 0.5f - 0.5f);
                if (c.x < x0 - 8 || c.x > x1 + 8) continue;
                const bool close = c.x - last < 3;                              // a recording: a key in every frame
                last = c.x;
                bool on = false;
                const std::vector<FilmRoom::Pick> mine = head || close ? std::vector<FilmRoom::Pick>() : picks(time);
                if (head) { for (const FilmRoom::Pick& p : r.keys) on |= p.track == row.track && std::fabs(p.t - time) < 1e-4; } else on = r.keys.count({row.track, row.prop, time}) > 0;
                const bool h = here && right && !hit && std::fabs(m.x - c.x) < (shell.phone ? 15.0f : 6.0f);
                if (!close || on || h) diamond(d, c, head ? 4.5f : 5.5f, on ? HOT : h ? IM_COL32(255, 255, 255, 255) : head ? IM_COL32(150, 157, 172, 255) : KEY);
                if (h && (click || menu)) {
                    hit = true;
                    const std::vector<FilmRoom::Pick> all = picks(time);
                    if (io.KeyShift || io.KeyCtrl) { for (const auto& p : all) if (on) r.keys.erase(p); else r.keys.insert(p); }
                    else if (!on) { r.keys.clear(); r.keys.insert(all.begin(), all.end()); }
                    r.bar = r.barTrack = -1;
                    if (t.has("object")) { select((int)t["object"].num()); r.camera.clear(); } else if (t.has("camera")) { const std::string cam = t["camera"].str(); select(0); r.camera = cam; }
                    r.curveTrack = row.track; r.curveProp = row.prop;
                    if (!head) filmShow("Film");
                    if (menu) ImGui::OpenPopup("key menu");
                    else if (!r.keys.empty()) { r.drag = FilmRoom::Keys; r.grab = time; r.dragFrom = tracks; r.dragKeys = r.keys; r.moved = false; }
                }
            }
            if (here && right && !hit && !head && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                hit = true;
                const double time = filmSnap(TT(m.x));
                for (const Track& k : r.film.tracks) if (k.index == row.track) if (const auto c = k.curves.find(row.prop); c != k.curves.end()) { film::setKey(t, row.prop, time, c->second.json(time)); r.keys = {{row.track, row.prop, std::round(time * 100000) / 100000}}; ch = true; }
            }
        }
        d->PopClipRect();
    }
    d->PopClipRect();
    d->AddLine(ImVec2(x0, at.y), ImVec2(x0, y1), IM_COL32(0, 0, 0, 160));

    // ---- dragging
    if (shell.phone && click && !hit && m.y > y0 && r.drag == FilmRoom::None) { r.drag = FilmRoom::Pan; r.keys.clear(); r.bar = r.barTrack = -1; }
    else if (!r.curves && click && right && !hit && m.y > y0) { r.drag = FilmRoom::Box; r.boxAt = m; if (!io.KeyShift) r.keys.clear(); r.bar = r.barTrack = -1; }
    if (r.drag == FilmRoom::Box) {
        const ImVec2 a(std::min(r.boxAt.x, m.x), std::min(r.boxAt.y, m.y)), b(std::max(r.boxAt.x, m.x), std::max(r.boxAt.y, m.y));
        d->AddRectFilled(a, b, accent32(26)); d->AddRect(a, b, HOT);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) for (int n = 0; n < (int)rows.size(); n++) {
            const float y = y0 + (float)n * ROW - r.scroll + ROW * 0.5f;
            const Row& row = rows[(size_t)n];
            if (y < a.y || y > b.y || row.bars || row.prop.empty()) continue;
            for (const Json& k : tracks[(size_t)row.track]["curves"][row.prop].items()) if (const float x = X(k["t"].num()); x >= a.x && x <= b.x) r.keys.insert({row.track, row.prop, k["t"].num()});
        }
    }
    if (r.drag == FilmRoom::Keys && (r.moved || std::fabs(TT(m.x) - r.grab) * r.zoom > 3)) { r.moved = true; filmMoveKeys(filmSnap(std::max(0.0, TT(m.x))) - r.grab); }
    if ((r.drag == FilmRoom::Bar || r.drag == FilmRoom::Left || r.drag == FilmRoom::Right) && r.barTrack >= 0 && r.barTrack < (int)tracks.size() && (r.moved || std::fabs(TT(m.x) - r.grab) * r.zoom > 3)) {
        Json& t = tracks.at((size_t)r.barTrack);
        Json& bars = t.ref(barsOf(t));
        if (r.bar < (int)bars.size()) {
            r.moved = true;
            Json& b = bars.at((size_t)r.bar);
            const double by = TT(m.x) - r.grab, from = r.dragFrom["t"].num(), len = r.dragFrom["len"].num(1), frame = 1 / fps;
            if (r.drag == FilmRoom::Bar) b.set("t", filmSnap(std::max(0.0, from + by)));
            else if (r.drag == FilmRoom::Right) b.set("len", std::max(frame, filmSnap(from + len + by) - from));
            else {
                const double to = std::clamp(filmSnap(from + by), 0.0, from + len - frame);
                b.set("t", to); b.set("len", from + len - to);
                if (t.has("object")) b.set("from", std::max(0.0, r.dragFrom["from"].num(0) + (to - from) * r.dragFrom["speed"].num(1)));
            }
            filmChanged();
        }
    }
    if (r.drag != FilmRoom::None && r.drag != FilmRoom::Pan && r.drag < FilmRoom::Point && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        if (r.moved && r.drag != FilmRoom::Scrub && r.drag != FilmRoom::Box) ch = true;
        r.drag = FilmRoom::None;
        r.moved = false;
    }
    // ---- the line
    if (const float x = X(r.t); x >= x0 - 1 && x <= x1) {
        d->AddLine(ImVec2(x, at.y + 12), ImVec2(x, y1), HOT, 1.5f);
        d->AddTriangleFilled(ImVec2(x - 6, at.y + 10), ImVec2(x + 6, at.y + 10), ImVec2(x, at.y + 19), HOT);
    }
    if (r.playing && X(r.t) > x1 - 20) r.from = r.t - 0.1;
    if (over && !io.WantTextInput && (ImGui::IsWindowFocused() || over)) {
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) filmDeleteSelected();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) filmCopy();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) filmPaste();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) { r.keys.clear(); for (int i = 0; i < (int)tracks.size(); i++) for (auto& [p, k] : tracks[(size_t)i]["curves"].fields()) for (const Json& x : k.items()) r.keys.insert({i, p, x["t"].num()}); }
    }
    // sounds and animations from the project
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("VX_ASSET")) {
            const std::string s((const char*)pl->Data, (size_t)pl->DataSize);
            const size_t bar = s.find('|');
            if (s.substr(0, bar) == "sound") { filmAddSound(s.substr(bar + 1), std::max(0.0, right ? TT(m.x) : r.t)); ch = true; }
            else status(T("Drop audio files here. Drop objects into the scene"));
        }
        ImGui::EndDragDropTarget();
    }

    // ---- menus
    if (ImGui::BeginPopup("more of a track") || false) {
        if (menuTrack >= 0 && menuTrack < (int)tracks.size()) {
            Json& t = tracks.at((size_t)menuTrack);
            const auto list = [&](const Prop* p, size_t n) { for (size_t i = 0; i < n; i++) if (!t["curves"].has(p[i].key) && ImGui::MenuItem(L(p[i].name))) { film::setKey(t, p[i].key, r.t, filmValue(t, p[i].key)); r.folded.erase(trackTitle(t)); ch = true; } };
            if (t.has("camera")) list(CAMERA, std::size(CAMERA)); else if (t.has("world")) list(WORLD, std::size(WORLD)); else list(OBJECT, std::size(OBJECT));
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("track menu")) {
        if (menuTrack >= 0 && menuTrack < (int)tracks.size()) {
            const auto swap = [&](int to) { std::swap(tracks.at((size_t)menuTrack), tracks.at((size_t)to)); r.keys.clear(); r.bar = r.barTrack = -1; ch = true; };
            if (ImGui::MenuItem("Move up", nullptr, false, menuTrack > 0)) swap(menuTrack - 1);
            if (ImGui::MenuItem("Move down", nullptr, false, menuTrack + 1 < (int)tracks.size())) swap(menuTrack + 1);
            ImGui::Separator();
            if (ImGui::MenuItem("Remove from film")) { tracks.erase((size_t)menuTrack); r.keys.clear(); r.bar = r.barTrack = -1; r.camera.clear(); ch = true; }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("row menu")) {
        if (menuTrack >= 0 && menuTrack < (int)tracks.size()) {
            if (ImGui::MenuItem("Simplify keyframes", nullptr, false, tracks[(size_t)menuTrack]["curves"][menuProp].size() > 2)) { film::thin(tracks.at((size_t)menuTrack).ref("curves").ref(menuProp), menuProp == "rot" ? 0.5 : 0.01); r.keys.clear(); ch = true; }
            if (ImGui::MenuItem("Delete all keyframes")) { tracks.at((size_t)menuTrack).ref("curves").remove(menuProp); r.keys.clear(); ch = true; }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("key menu")) {
        ImGui::TextDisabled("Interpolation to the next keyframe");
        for (int i = 0; i < 9; i++) if (ImGui::MenuItem(L(EASE_NAMES[i]))) {
            for (const FilmRoom::Pick& p : r.keys) for (Json& k : tracks.at((size_t)p.track).ref("curves").ref(p.prop).items()) if (std::fabs(k["t"].num() - p.t) < 1e-4) { if (i) k.set("ease", film::EASES[i]); else k.remove("ease"); k.remove("in"); k.remove("out"); }
            ch = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Copy", "Ctrl+C")) filmCopy();
        if (ImGui::MenuItem("Paste at the playhead", "Ctrl+V", false, !r.copied.empty())) filmPaste();
        if (ImGui::MenuItem("Delete", "Delete")) filmDeleteSelected();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("bar menu")) {
        if (ImGui::MenuItem("Split at the playhead", nullptr, false, r.barTrack >= 0)) {
            Json& t = tracks.at((size_t)r.barTrack);
            if (!t.has("cuts") && !t.has("sounds")) {
                Json& bars = t.ref(barsOf(t));
                Json a = bars[(size_t)r.bar], b = a;
                const double from = a["t"].num(), len = a["len"].num(1);
                if (r.t > from + 1e-3 && r.t < from + len - 1e-3) { a.set("len", r.t - from); b.set("t", r.t); b.set("len", from + len - r.t); if (t.has("object")) { b.set("from", a["from"].num(0) + (r.t - from) * a["speed"].num(1)); b.set("fade", 0); } bars.at((size_t)r.bar) = a; bars.push(b); ch = true; }
            }
        }
        if (ImGui::MenuItem("Delete", "Delete")) filmDeleteSelected();
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("new cut")) {
        ImGui::TextDisabled("From this point, use camera");
        for (const Track& k : r.film.tracks) if (k.kind == Track::Camera && ImGui::MenuItem((k.name + "##c").c_str())) { Json b = Json::object(); b.set("t", menuT); b.set("camera", k.name); tracks.at((size_t)menuTrack).ref("cuts").push(b); ch = true; }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("new clip")) {
        if (menuTrack >= 0 && menuTrack < (int)tracks.size()) {
            Json& t = tracks.at((size_t)menuTrack);
            const Json live = edit->entityJson((int)t["object"].num());
            const Json* e = project::entity(proj, (int)t["object"].num(), sceneName);
            for (const Json& c : live["_clips"].items()) if (ImGui::MenuItem((c.str() + "##c").c_str())) {
                Json b = Json::object();
                double len = 1;
                if (const ModelAsset* a = e ? edit->model(edit->modelIndex((*e)["model"].str())) : nullptr) for (const auto& x : a->clips) if (x.name == c.str()) len = x.duration;
                b.set("t", menuT); b.set("len", std::max(1 / fps, filmSnap(len))); b.set("clip", c.str());
                if (!t["clips"].isArr()) t.set("clips", Json::array());
                t.ref("clips").push(b);
                ch = true;
            }
            if (!live["_clips"].size()) ImGui::TextDisabled("This model has no animations");
        }
        ImGui::EndPopup();
    }
    ImGui::End();
    if (ch) { filmChanged(); const bool was = filmUnpose(); snapshot(); if (r.stale) { r.film = film::Film::parse(filmJson()); r.stale = false; } if (was) filmPose(); }
}

double Editor::filmSoundLength(const std::string& file) {
    FilmRoom& r = *room;
    if (const auto i = r.lengths.find(file); i != r.lengths.end()) return i->second;
    std::vector<uint8_t> b;
    const double s = edit->readAsset(file, b) ? audio::seconds(b) : 0;
    return r.lengths[file] = s > 0 ? s : 1;
}

/** The curves of the row that was chosen: points and their slopes can be dragged. */
void Editor::filmCurves(ImVec2 a, ImVec2 b, bool over, bool& hit) {
    FilmRoom& r = *room;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGuiIO& io = ImGui::GetIO();
    const film::Track* k = nullptr;
    for (const Track& t : r.film.tracks) if (t.index == r.curveTrack) k = &t;
    const film::Curve* c = nullptr;
    std::string prop = r.curveProp;
    if (k) { if (prop.empty() && k->curves.count("pos")) prop = "pos"; if (const auto i = k->curves.find(prop); i != k->curves.end()) c = &i->second; }
    if (!c || c->keys.empty() || c->kind == film::Curve::Text) { d->AddText(ImVec2(a.x + 24, a.y + 20), DIM, T("Select a track on the left to display its curves")); return; }
    // the range of values, a little wider than the curve; it stands still while something is dragged
    if (r.drag < FilmRoom::Point) {
        double lo = 1e300, hi = -1e300;
        std::vector<double> v;
        for (int i = 0; i <= 200; i++) { c->at(c->keys.front().t + (c->keys.back().t - c->keys.front().t) * i / 200, v); for (double x : v) { lo = std::min(lo, x); hi = std::max(hi, x); } }
        const double pad = std::max((hi - lo) * 0.15, 0.25);
        r.low = lo - pad; r.high = hi + pad;
    }
    const auto X = [&](double t) { return a.x + (float)((t - r.from) * r.zoom); };
    const auto Y = [&](double v) { return b.y - (float)((v - r.low) / (r.high - r.low)) * (b.y - a.y); };
    d->PushClipRect(a, b, true);
    double step = std::pow(10, std::floor(std::log10((r.high - r.low) / 3)));
    if ((r.high - r.low) / step > 12) step *= 5; else if ((r.high - r.low) / step > 6) step *= 2;
    for (double v = std::ceil(r.low / step) * step; v < r.high; v += step) { d->AddLine(ImVec2(a.x, Y(v)), ImVec2(b.x, Y(v)), IM_COL32(255, 255, 255, std::fabs(v) < step * 0.01 ? 40 : 14)); char s[24]; snprintf(s, sizeof s, "%.4g", v); d->AddText(ImGui::GetFont(), 12, ImVec2(a.x + 4, Y(v) - 13), DIM, s); }
    std::vector<double> v;
    const size_t parts = c->parts();
    std::vector<std::vector<ImVec2>> lines(parts);
    for (float x = a.x; x <= b.x; x += 2) { c->at(r.from + (x - a.x) / r.zoom, v); for (size_t p = 0; p < parts; p++) lines[p].push_back(ImVec2(x, Y(v[p]))); }
    for (size_t p = 0; p < parts; p++) d->AddPolyline(lines[p].data(), (int)lines[p].size(), PART[std::min<size_t>(p, 3)], 0, 1.8f);
    Json& keys = filmJson().ref("tracks").at((size_t)k->index).ref("curves").ref(prop);
    const auto find = [&](double t) -> Json* { for (Json& x : keys.items()) if (std::fabs(x["t"].num() - t) < 1e-4) return &x; return nullptr; };
    const bool click = over && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (c->kind != film::Curve::Bool) for (size_t i = 0; i < c->keys.size(); i++) for (size_t p = 0; p < parts; p++) {
        const film::Key& key = c->keys[i];
        const ImVec2 at(X(key.t), Y(key.v[p]));
        const bool on = r.keys.count({k->index, prop, key.t}) > 0;
        const auto arm = [&](bool after) {
            const double s = c->slope(i, p, after) / (r.high - r.low) * (b.y - a.y) / r.zoom;      // pixels up for a pixel to the right
            const float l = 46 / (float)std::sqrt(1 + s * s), way = after ? 1.0f : -1.0f;
            return ImVec2(at.x + way * l, at.y - way * l * (float)s);
        };
        if (on && c->kind != film::Curve::Color) for (const bool after : {false, true}) {
            if ((after ? key.ease : i ? c->keys[i - 1].ease : film::Ease::Linear) != film::Ease::Smooth || (after && i + 1 == c->keys.size())) continue;
            const ImVec2 e = arm(after);
            d->AddLine(at, e, IM_COL32(255, 255, 255, 90)); d->AddCircleFilled(e, 4, IM_COL32(255, 255, 255, 220));
            if (click && !hit && std::hypot(io.MousePos.x - e.x, io.MousePos.y - e.y) < (shell.phone ? 18 : 8)) { hit = true; r.drag = after ? FilmRoom::Out : FilmRoom::In; r.dragKey = key.t; r.dragPart = p; r.moved = false; }
        }
        const bool h = over && std::hypot(io.MousePos.x - at.x, io.MousePos.y - at.y) < 8;
        d->AddCircleFilled(at, h ? 6.0f : 4.5f, on ? HOT : PART[std::min<size_t>(p, 3)]);
        d->AddCircle(at, h ? 6.0f : 4.5f, IM_COL32(20, 22, 26, 255));
        if (h && !hit && (click || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
            hit = true;
            if (!io.KeyShift) r.keys.clear();
            r.keys.insert({k->index, prop, key.t});
            r.bar = r.barTrack = -1;
            if (click) { r.drag = FilmRoom::Point; r.dragKey = key.t; r.dragPart = p; r.moved = false; } else ImGui::OpenPopup("key menu");
        }
    }
    if (click && !hit) { r.keys.clear(); if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { const double t = filmSnap(r.from + (io.MousePos.x - a.x) / r.zoom); film::setKey(filmJson().ref("tracks").at((size_t)k->index), prop, t, c->json(t)); r.unsaved = true; filmChanged(); } }
    d->PopClipRect();
    if (r.drag < FilmRoom::Point) return;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { r.drag = FilmRoom::None; if (r.moved) r.unsaved = true; r.moved = false; return; }
    if (io.MouseDelta.x == 0 && io.MouseDelta.y == 0) return;
    r.moved = true;
    Json* key = find(r.dragKey);
    if (!key) return;
    const double value = r.low + (b.y - io.MousePos.y) / (b.y - a.y) * (r.high - r.low), time = r.from + (io.MousePos.x - a.x) / r.zoom;
    if (r.drag == FilmRoom::Point) {
        Json x = *key;
        const double to = std::round(filmSnap(std::max(0.0, time)) * 100000) / 100000, val = std::round(value * 1000) / 1000;
        Json w = x["v"];
        if (w.isArr() && r.dragPart < w.size()) w.at(r.dragPart) = val; else if (w.isNum()) w = val; else if (w.isStr()) {}
        x.set("v", w);
        if (std::fabs(to - r.dragKey) > 1e-4 && !find(to) && !io.KeyShift) {
            for (size_t i = 0; i < keys.size(); i++) if (&keys.items()[i] == key) { keys.erase(i); break; }
            x.set("t", to);
            size_t i = 0;
            while (i < keys.size() && keys[i]["t"].num() < to) i++;
            keys.items().insert(keys.items().begin() + (long)i, x);
            r.dragKey = to;
            r.keys = {{k->index, prop, to}};
        } else *key = x;
    } else {
        const film::Key* old = nullptr;
        size_t index = 0;
        for (size_t i = 0; i < c->keys.size(); i++) if (std::fabs(c->keys[i].t - r.dragKey) < 1e-4) { old = &c->keys[i]; index = i; }
        if (!old) return;
        const double dt = time - old->t;
        if (r.drag == FilmRoom::Out ? dt < 0.5 / r.zoom : dt > -0.5 / r.zoom) return;
        const double s = (value - old->v[r.dragPart]) / dt;
        // both sides together, so that the curve has no corner; with Alt only one
        for (const bool after : {false, true}) {
            if (io.KeyAlt && after != (r.drag == FilmRoom::Out)) continue;
            Json l = Json::array();
            for (size_t p = 0; p < parts; p++) l.push(std::round((p == r.dragPart ? s : c->slope(index, p, after)) * 10000) / 10000);
            key->set(after ? "out" : "in", l);
        }
    }
    filmChanged();
}

// ---------------------------------------------------------------- what is selected in the film

void Editor::filmPanel() {
    if (!panel("Film")) { ImGui::End(); return; }
    FilmRoom& r = *room;
    labelWidth = std::clamp(ImGui::GetContentRegionAvail().x * 0.44f, 84.0f, 170.0f);
    Json& f = filmJson();
    Json& tracks = f.ref("tracks");
    bool ch = false;
    // ---- a camera
    if (const film::Track* c = r.camera.empty() ? nullptr : r.film.camera(r.camera); c && c->index < (int)tracks.size() && component("Camera", "camera")) {
        Json& t = tracks.at((size_t)c->index);
        static std::string name;
        static std::string of;
        if (of != r.camera) { of = name = r.camera; }
        label("Name");
        if (ImGui::InputText("##cn", &name, ImGuiInputTextFlags_EnterReturnsTrue) || (ImGui::IsItemDeactivatedAfterEdit() && name != r.camera)) {
            if (!name.empty() && !r.film.camera(name)) {
                for (Json& x : tracks.items()) if (x.has("cuts")) for (Json& b : x.ref("cuts").items()) if (b["camera"].str() == r.camera) b.set("camera", name);
                t.set("camera", name);
                r.camera = of = name;
                ch = true;
            } else name = r.camera;
        }
        const film::Shot s = r.film.shot(r.camera, r.t, [this](int id, V3& at) { return edit->entityMiddle(id, at); });
        Json v = Json::object();
        v.set("pos", vec(s.pos)); v.set("rot", vec(s.rot)); v.set("fov", std::round((double)s.fov * 100) / 100); v.set("focus", std::round((double)s.focus * 100) / 100); v.set("blur", std::round((double)s.blur * 100) / 100);
        const auto put = [&](const char* k) { film::setKey(t, k, r.record || !t["curves"].has(k) ? (t["curves"].has(k) ? r.t : 0) : t["curves"][k][0]["t"].num(), v[k]); r.unsaved = true; filmChanged(); };
        if (vec3Row("Position", v, "pos", 0.05f, 0)) put("pos");
        if (c->lookAt) {
            float roll = s.rot.z;
            label("Roll");
            if (ImGui::DragFloat("##tilt", &roll, 0.5f, -180, 180, "%.1f°")) { V3 q = s.rot; q.z = roll; v.set("rot", vec(q)); put("rot"); }
        } else if (vec3Row("Rotation", v, "rot", 0.5f, 0)) put("rot");
        label("Look at");
        const Json* to = c->lookAt ? project::entity(proj, c->lookAt, sceneName) : nullptr;
        if (ImGui::BeginCombo("##look", to ? (*to)["name"].str().c_str() : T("(none: manual rotation)"))) {
            if (ImGui::Selectable("(none: manual rotation)", !c->lookAt)) { t.remove("look_at"); if (c->lookAt) film::setKey(t, "rot", r.t, vec(s.rot)); ch = true; }
            for (const Json& e : sceneJson()["entities"].items()) { ImGui::PushID((int)e["id"].num()); if (ImGui::Selectable((e["name"].str() + "##e").c_str(), c->lookAt == (int)e["id"].num())) { t.set("look_at", (int)e["id"].num()); ch = true; } ImGui::PopID(); }
            ImGui::EndCombo();
        }
        if (floatRow("Field of view", v, "fov", 50, 0.2f, 5, 140, "%.0f°")) put("fov");
        if (floatRow("Aperture", v, "blur", 0, 0.05f, 0, 40, "%.1f")) put("blur");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lens aperture in centimetres. 0 disables depth of field. Strong blur requires 64 or more samples per frame");
        if (s.blur > 0) {
            if (c->lookAt && !c->curves.count("focus")) { label("Focus distance (m)"); ImGui::TextDisabled("%.1f m, %s", (double)s.focus, T("what it looks at")); }
            else if (floatRow("Focus distance (m)", v, "focus", 8, 0.05f, 0.05f, 500, "%.2f")) put("focus");
            if (selected && ImGui::Button("Focus on selected object", ImVec2(-1, 0))) { V3 at; if (edit->entityMiddle(selected, at)) { v.set("focus", std::round((double)(at - s.pos).len() * 100) / 100); put("focus"); } }
        }
        if (ImGui::Button("Align with current view", ImVec2(-1, 0))) { v.set("pos", vec(camEye)); put("pos"); v.set("rot", vec(film::lookRotation(camFwd()))); put("rot"); }
    }
    // ---- a clip, a cut, a sound, a title
    if (r.barTrack >= 0 && r.barTrack < (int)tracks.size()) {
        Json& t = tracks.at((size_t)r.barTrack);
        const char* list = barsOf(t);
        if (list && r.bar >= 0 && r.bar < (int)t[list].size()) {
            Json& b = t.ref(list).at((size_t)r.bar);
            const bool cut = t.has("cuts"), sound = t.has("sounds"), text = t.has("texts");
            if (component(cut ? "Cut" : sound ? "Sound" : text ? "Title" : "Animation", cut ? "film" : sound ? "sound" : text ? "script" : "model")) {
                bool c = false;
                if (text) { std::string s = b["text"].str(); label("Text"); if (ImGui::InputTextMultiline("##tx", &s, ImVec2(-1, 54))) { b.set("text", s); c = true; } }
                if (cut) {
                    label("Camera");
                    if (ImGui::BeginCombo("##cc", b["camera"].str().c_str())) { for (const Track& k : r.film.tracks) if (k.kind == Track::Camera && ImGui::Selectable((k.name + "##k").c_str(), k.name == b["camera"].str())) { b.set("camera", k.name); c = true; } ImGui::EndCombo(); }
                    c |= floatRow("Transition time (s)", b, "blend", 0, 0.02f, 0, 10, "%.2f");
                }
                c |= floatRow("Start (s)", b, "t", 0, 0.02f, 0, 36000, "%.3f");
                if (text || (!cut && !sound)) c |= floatRow("Duration (s)", b, "len", 1, 0.02f, 0.01f, 36000, "%.3f");
                if (sound) {
                    bool all = !b.has("len");
                    label("Full length");
                    if (ImGui::Checkbox("##end", &all)) { if (all) b.remove("len"); else b.set("len", std::max(0.1, std::min(filmSoundLength(b["file"].str()), r.film.length - b["t"].num()))); c = true; }
                    if (!all) c |= floatRow("Duration (s)", b, "len", 1, 0.02f, 0.01f, 36000, "%.3f");
                    c |= floatRow("Volume", b, "volume", 1, 0.01f, 0, 2, "%.2f");
                    c |= boolRow("Loop", b, "loop", false);
                }
                if (text) {
                    c |= floatRow("Size", b, "size", 6, 0.1f, 0.5f, 100, "%.1f %%");
                    c |= floatRow("Horizontal position", b, "x", 0.5f, 0.005f, 0, 1, "%.2f");
                    c |= floatRow("Vertical position", b, "y", 0.85f, 0.005f, 0, 1, "%.2f");
                    c |= colorRow("Color", b, "color", "#ffffff", true);
                    const char *values[] = {"center", "left", "right"}, *names[] = {"Middle", "Left", "Right"};
                    c |= comboRow("Alignment", b, "align", values, names, 3, "center");
                    c |= floatRow("Fade duration (s)", b, "fade", 0.3f, 0.01f, 0, 5, "%.2f");
                }
                if (!cut && !sound && !text) {
                    c |= floatRow("Speed", b, "speed", 1, 0.01f, -10, 10, "%.2f");
                    c |= floatRow("Clip offset (s)", b, "from", 0, 0.01f, 0, 600, "%.2f");
                    c |= floatRow("Blend duration (s)", b, "fade", 0.2f, 0.01f, 0, 5, "%.2f");
                    c |= boolRow("Loop", b, "loop", true);
                }
                if (c) { r.unsaved = true; filmChanged(); }
            }
        }
    }
    // ---- a key
    if (r.keys.size() == 1 && r.barTrack < 0) {
        const FilmRoom::Pick p = *r.keys.begin();
        Json* key = nullptr;
        if (p.track < (int)tracks.size()) for (Json& k : tracks.at((size_t)p.track).ref("curves").ref(p.prop).items()) if (std::fabs(k["t"].num() - p.t) < 1e-4) key = &k;
        if (key && component("Keyframe", "key")) {
            const Prop* q = propOf(tracks[(size_t)p.track], p.prop);
            const char* name = q ? q->name : p.prop.c_str();
            bool c = false;
            const Json v = (*key)["v"];
            label("Time"); ImGui::TextUnformatted(clockText(p.t, r.film.fps).c_str());
            if (v.isArr() && v.size() == 3) c |= vec3Row(name, *key, "v", p.prop == "rot" ? 0.5f : 0.02f, 0);
            else if (v.isNum()) c |= floatRow(name, *key, "v", 0, 0.01f, 0, 0, "%.4g");
            else if (v.isBool()) c |= boolRow(name, *key, "v", true);
            else if (v.isStr()) c |= colorRow(name, *key, "v", "#ffffff", true);
            c |= comboRow("Interpolation", *key, "ease", film::EASES, EASE_NAMES, 9, "smooth");
            if ((*key).has("in") || (*key).has("out")) if (ImGui::Button("Reset to automatic tangents", ImVec2(-1, 0))) { key->remove("in"); key->remove("out"); c = true; }
            if (c) { r.unsaved = true; filmChanged(); }
        }
    }
    // ---- the film
    if (component("Film settings", "film")) {
        static std::string name, of;
        if (of != r.name) of = name = r.name;
        label("Name");
        if (ImGui::InputText("##fn", &name, ImGuiInputTextFlags_EnterReturnsTrue) || (ImGui::IsItemDeactivatedAfterEdit() && name != r.name)) {
            if (!name.empty() && !proj["films"].has(name)) { for (auto& [n, x] : proj.ref("films").fields()) if (n == r.name) { n = name; break; } r.name = of = name; ch = true; } else name = r.name;
        }
        Json& g = filmJson();
        bool c = floatRow("Length (s)", g, "length", 8, 0.05f, 0.1f, 36000, "%.2f");
        label("Frames per second");
        const double rates[] = {24, 25, 30, 50, 60};
        const char* const rateNames[] = {"24 (cinema)", "25", "30", "50", "60"};
        int i = 2;
        for (int k = 0; k < 5; k++) if (std::fabs(rates[k] - r.film.fps) < 0.01) i = k;
        if (ImGui::Combo("##fps", &i, rateNames, 5)) { g.set("fps", rates[i]); c = true; }
        c |= filmSizeRow(g);
        c |= filmSamplesRow(g);
        c |= floatRow("Shutter angle", g, "shutter", 180, 1, 0, 360, "%.0f°");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Shutter opening. 180° equals half a frame, the cinema standard. 0 disables motion blur");
        label("Scene");
        if (ImGui::BeginCombo("##fs", g["scene"].str().c_str())) { for (auto& [n, x] : proj["scenes"].fields()) if (ImGui::Selectable((n + "##s").c_str(), n == g["scene"].str())) { g.set("scene", n); c = true; } ImGui::EndCombo(); }
        if (c) { r.unsaved = true; filmChanged(); }
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::PushTextWrapPos(0);
        ImGui::TextDisabled("In a game, call play_film(\"%s\"); on_film_end(name) is called when it finishes.", r.name.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    if (ch) { filmChanged(); const bool was = filmUnpose(); snapshot(); r.film = film::Film::parse(filmJson()); r.stale = false; if (was) filmPose(); }
}

bool Editor::filmSizeRow(Json& f) {
    static const struct { const char* name; int w, h; } SIZES[] = {{"1920 × 1080 (Full HD)", 1920, 1080}, {"3840 × 2160 (4K)", 3840, 2160}, {"2560 × 1440", 2560, 1440}, {"1280 × 720", 1280, 720}, {"1080 × 1920 (vertical)", 1080, 1920},
                                                                     {"2160 × 3840 (vertical 4K)", 2160, 3840}, {"1080 × 1080 (square)", 1080, 1080}, {"2560 × 1080 (21:9)", 2560, 1080}, {"640 × 360 (preview)", 640, 360}};
    const int w = (int)f["size"][0].num(1920), h = (int)f["size"][1].num(1080);
    char own[48];
    snprintf(own, sizeof own, "%d × %d", w, h);
    const char* shown = own;
    for (const auto& s : SIZES) if (s.w == w && s.h == h) shown = T(s.name);
    bool c = false;
    const auto set = [&](int a, int b) { Json l = Json::array(); l.push(std::clamp(a, 16, 16384)); l.push(std::clamp(b, 16, 16384)); f.set("size", l); c = true; };
    label("Render resolution");
    if (ImGui::BeginCombo("##size", shown)) {
        for (const auto& s : SIZES) if (ImGui::Selectable(L(s.name), s.w == w && s.h == h)) set(s.w, s.h);
        ImGui::Separator();
        int v[2] = {w, h};
        ImGui::SetNextItemWidth(140);
        if (ImGui::InputInt2("##own", v, ImGuiInputTextFlags_EnterReturnsTrue)) set(v[0], v[1]);
        ImGui::EndCombo();
    }
    return c;
}

bool Editor::filmSamplesRow(Json& f) {
    static const int COUNTS[] = {1, 4, 8, 16, 32, 64, 128, 256};
    static const char* const NAMES[] = {"1 (no anti-aliasing)", "4", "8", "16 (standard)", "32 (high)", "64 (depth of field)", "128", "256"};
    int i = 3;
    const double now = f["samples"].num(16);
    for (int k = 0; k < 8; k++) if (std::fabs(COUNTS[k] - now) < std::fabs(COUNTS[i] - now)) i = k;
    label("Samples per frame");
    const bool c = ImGui::Combo("##samples", &i, NAMES, 8);
    if (c) f.set("samples", COUNTS[i]);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Each frame is accumulated from this number of samples, which provides anti-aliasing, motion blur and depth of field without temporal smearing");
    return c;
}

// ---------------------------------------------------------------- the video

void Editor::filmDialogs() {
    FilmRoom& r = *room;
    if (r.askPhysics) { r.askPhysics = false; r.recordFrom = r.t; r.recordTo = r.film.length; ImGui::OpenPopup("Record physics"); }
    if (ImGui::BeginPopupModal("Record physics", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        labelWidth = 150;
        int moving = 0;
        for (const Json& e : sceneJson()["entities"].items()) moving += e["body"].str() == "dynamic";
        ImGui::PushTextWrapPos(shell.phone ? 330.0f : 460.0f);
        ImGui::TextUnformatted("Simulates physics once and converts the result to keyframes that can be edited individually.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(shell.phone ? 300.0f : 420.0f, 6));
        ImGui::RadioButton(L("Selected object"), &r.recordAll, 0);
        ImGui::RadioButton(L("All dynamic bodies"), &r.recordAll, 1);
        ImGui::SameLine();
        ImGui::TextDisabled("(%d)", moving);
        float a = (float)r.recordFrom, b = (float)r.recordTo;
        label("From (s)"); if (ImGui::DragFloat("##a", &a, 0.02f, 0, (float)r.film.length, "%.2f")) r.recordFrom = a;
        label("To (s)"); if (ImGui::DragFloat("##b", &b, 0.02f, 0, (float)r.film.length, "%.2f")) r.recordTo = b;
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::BeginDisabled(r.recordAll ? !moving : !selected);
        if (ImGui::Button("Record", ImVec2(140, 0))) {
            std::vector<int> ids;
            if (r.recordAll) { for (const Json& e : sceneJson()["entities"].items()) if (e["body"].str() == "dynamic") ids.push_back((int)e["id"].num()); } else ids.push_back(selected);
            const std::string e = recordPhysics(proj, r.name, reader(), ids, r.recordFrom, r.recordTo);
            filmChanged();
            if (e.empty()) { snapshot(); status(T("Physics recorded to the film")); } else status(T("Error: ") + e);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(140, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!r.showRender) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float wide = std::min(560.0f, vp->Size.x - shell.edge[0] - shell.edge[2] - 16);
    ImGui::SetNextWindowSize(ImVec2(wide, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSizeConstraints(ImVec2(wide, 0), ImVec2(wide, vp->Size.y - shell.edge[1] - shell.edge[3] - 12));
    ImGui::SetNextWindowPos(vp->GetCenter(), shell.phone ? ImGuiCond_Always : ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    bool open = true;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
    if (ImGui::Begin("Render video", &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
        labelWidth = shell.phone ? 140.0f : 170.0f;
        const std::vector<VideoKind>& kinds = videoKinds();
        r.kind = std::clamp(r.kind, 0, (int)kinds.size() - 1);
        if (r.maker) {
            const FilmMaker& m = *r.maker;
            const float part = (float)m.frame() / (float)std::max(1, m.frames());
            if (const gpu::Texture* t = m.picture(); t && m.frame() > 0) {
                const float k = std::min((wide - 36) / (float)t->d.w, std::min(300.0f, vp->Size.y * 0.5f) / (float)t->d.h);
                ImGui::SetCursorPosX((wide - (float)t->d.w * k) * 0.5f);
                ImGui::Image((ImTextureID)(intptr_t)t, ImVec2((float)t->d.w * k, (float)t->d.h * k));
            }
            ImGui::ProgressBar(part, ImVec2(-1, 24));
            ImGui::Text("Frame %d of %d", m.frame(), m.frames());
            ImGui::SameLine();
            const int s = (int)m.left();
            if (m.looking()) ImGui::TextDisabled("Estimating the render time...");
            else if (m.frame() > 0) { if (s >= 3600) ImGui::TextDisabled("about %d:%02d:%02d left", s / 3600, s / 60 % 60, s % 60); else ImGui::TextDisabled("about %d:%02d left", s / 60, s % 60); }
            if (m.repeated()) ImGui::TextDisabled("Identical frames reused: %d", m.repeated());
            if (m.found()) ImGui::TextDisabled("Existing frames kept: %d", m.found());
            if (!r.next.empty()) ImGui::TextDisabled("Queued: %d", (int)r.next.size());
#ifndef __ANDROID__
            ImGui::Checkbox("Shut down the computer when finished", &r.powerOff);
#endif
            ImGui::Dummy(ImVec2(0, 4));
            if (ImGui::Button("Stop", ImVec2(-1, 34))) { r.maker->cancel(); r.stopped = true; r.next.clear(); r.powerOff = false; }
        } else {
            Json& g = filmJson();
            bool c = false;
            // what was chosen for this film before, or for the last one
            if (r.videoOf != r.name) {
                r.videoOf = r.name;
                const Json& v = g["video"].isObj() ? g["video"] : settings()["film_video"];
                for (int i = 0; i < (int)kinds.size(); i++) if (v["codec"].str() == kinds[(size_t)i].codec) r.kind = i;
                r.level = std::clamp((int)v["level"].num(r.level), 0, 3);
                r.quality = std::clamp((int)v["quality"].num(r.quality), 10, 100);
                r.effort = std::clamp((int)v["effort"].num(settings()["film_careful"].boolean(false) ? FilmOrder::Best : FilmOrder::Good), 0, 4);
                r.gentle = v["gentle"].boolean(false);
                r.asGame = std::clamp((int)v["live"].num(0), 0, 2);
                r.encoder = std::clamp((int)v["encoder"].num(0), 0, 2);
                r.fps = std::clamp(v["fps"].num(0), 0.0, 240.0);
                r.size = (int)v["size"].num(0);
                r.sound = v["sound"].boolean(true);
                r.limit = v["megabytes"].num(0) > 0;
                r.megabytes = r.limit ? std::clamp(v["megabytes"].num(0), 1.0, 1e6) : 100;
                r.rated = !r.limit && v["megabits"].num(0) > 0;
                r.megabits = r.rated ? std::clamp(v["megabits"].num(0), 0.1, 800.0) : 40;
                r.keyEvery = std::clamp(v["key_frames"].num(0), 0.0, 10.0);
                r.soundKbit = std::clamp((int)v["sound_kbit"].num(192), 32, 512);
                r.deep = v["ten_bit"].boolean(false);
                r.care = std::clamp((int)v["encoding"].num(1), 0, 2);
                r.rays = v["rays"].isNum() ? std::clamp((int)v["rays"].num(), 0, (int)RaysPath) : -1;
                if (r.rays >= 0) for (int i = 0; i < RAY_PARTS; i++) r.rayParts.on[i] = (signed char)std::clamp((int)v["ray_parts"][(size_t)i].num(-1), -1, 1);
            }
            static const std::vector<bool> able = [&] { std::vector<bool> v; for (const VideoKind& k : kinds) v.push_back(canVideo(k.codec)); return v; }();
            for (int i = 0; i < (int)kinds.size() && !able[(size_t)r.kind]; i++) if (able[(size_t)i]) r.kind = i;
            label("File");
            if (ImGui::BeginCombo("##kind", T(kinds[(size_t)r.kind].name), ImGuiComboFlags_HeightLargest)) {
                for (int i = 0; i < (int)kinds.size(); i++) { ImGui::BeginDisabled(!able[(size_t)i]); if (ImGui::Selectable(L(kinds[(size_t)i].name), r.kind == i)) r.kind = i; ImGui::EndDisabled(); }
                if (!canVideo("prores")) { ImGui::Separator(); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 340); ImGui::TextDisabled("Greyed-out formats require ffmpeg. Place ffmpeg.exe next to vxengine.exe or install it"); ImGui::PopTextWrapPos(); }
                ImGui::EndCombo();
            }
            const std::string codec = kinds[(size_t)r.kind].codec;
            const bool mp4 = codec == "h264" || codec == "h265" || codec == "av1", onlySound = codec == "wav";
            // ---- how the file differs from the film
            struct Size { const char* name; int side; double part; };
            static const Size sizes[] = {{"Same as film", 0, 1}, {"Half", 0, 0.5}, {"Double", 0, 2}, {"8K (4320)", 4320, 0}, {"4K (2160)", 2160, 0}, {"1440", 1440, 0}, {"1080", 1080, 0}, {"720", 720, 0}, {"480", 480, 0}};
            r.size = std::clamp(r.size, 0, (int)std::size(sizes) - 1);
            const Size& z = sizes[r.size];
            const double k = z.side ? (double)z.side / std::max(1, std::min(r.film.width, r.film.height)) : z.part;
            const int outW = std::clamp((int)std::lround(r.film.width * k / 2) * 2, 16, 16384), outH = std::clamp((int)std::lround(r.film.height * k / 2) * 2, 16, 16384);
            if (!dev.caps().rayQuery) r.rays = 0; else if (r.rays < 0) { r.rays = renderer.quality.rayLevel; r.rayParts = renderer.rayParts; }        // as the film looks here
            if (!onlySound) {
                label("Render mode");
                const char* modes[] = {"Classic (highest quality)", "Real-time (cinematic)", "Real-time (as in the game, fastest)"};
                ImGui::Combo("##mode", &r.asGame, modes, 3);
                label(""); ImGui::PushTextWrapPos(0);
                ImGui::TextDisabled("%s", r.asGame == 1 ? T("Draws like a running game, but with more samples, full-resolution rays, and larger shadow maps.") : r.asGame ? T("Draws each frame once, as in a running game. The result matches the viewport.") : T("Combines many samples per frame for accurate motion blur, depth of field, and light."));
                ImGui::PopTextWrapPos();
            }
            if (ImGui::BeginTabBar("##what")) {
                if (ImGui::BeginTabItem(L("File"))) {
            if (!onlySound) {
                label("Output resolution");
                ImGui::SetNextItemWidth(std::min(220.0f, wide - labelWidth - 150));
                if (ImGui::BeginCombo("##fsize", T(z.name))) { for (int i = 0; i < (int)std::size(sizes); i++) if (ImGui::Selectable(L(sizes[i].name), r.size == i)) r.size = i; ImGui::EndCombo(); }
                ImGui::SameLine(); ImGui::TextDisabled("%d x %d", outW, outH);
                label("Frame rate");
                static const double rates[] = {0, 12, 24, 25, 30, 48, 50, 60, 120};
                char now[24];
                snprintf(now, sizeof now, "%g", r.fps);
                if (ImGui::BeginCombo("##fps", r.fps > 0 ? now : T("Same as film"))) {
                    for (double x : rates) { snprintf(now, sizeof now, "%g", x); if (ImGui::Selectable(x > 0 ? now : L("Same as film"), r.fps == x)) r.fps = x; }
                    ImGui::EndCombo();
                }
                if (!r.asGame) { label("Speed");
                const char* efforts[] = {"Draft (motion preview)", "Fast (slight noise possible)", "Standard (stops when the image is stable)", "Maximum (stops when no difference remains)", "All samples (slowest)"};
                ImGui::Combo("##effort", &r.effort, efforts, 5); }
                label("Reduce load");
                ImGui::Checkbox("##gentle", &r.gentle);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pauses between samples. The computer runs quieter and cooler; rendering takes about 60 % longer.");
            }
            if (mp4) {
                label("Encoder");
                const char* by[] = {"Automatic (GPU, then CPU)", "Graphics card (GPU)", "Processor (CPU), slower"};
                ImGui::Combo("##by", &r.encoder, by, 3);
                label("Rate control");
                const char* ways[] = {"Constant quality", "Bitrate", "File size"};
                int way = r.limit ? 2 : r.rated ? 1 : 0;
                ImGui::SetNextItemWidth(std::min(220.0f, wide - labelWidth - 150));
                if (ImGui::Combo("##way", &way, ways, 3)) { r.limit = way == 2; r.rated = way == 1; }
                if (way == 1) {
                    ImGui::SameLine();
                    float m = (float)r.megabits;
                    ImGui::SetNextItemWidth(130);
                    if (ImGui::DragFloat("##mbit", &m, 0.5f, 0.1f, 800, "%.1f Mbit/s")) r.megabits = std::clamp((double)m, 0.1, 800.0);
                    const double seconds = r.part ? std::max(0.0, (r.recordTo > 0 ? r.recordTo : r.film.length) - r.recordFrom) : r.film.length;
                    label(""); ImGui::TextDisabled("%.0f MB", (r.megabits * 1e6 + (r.sound ? r.soundKbit * 1e3 : 0)) * seconds / 8e6);
                }
                if (way == 2) {
                    ImGui::SameLine();
                    float mb = (float)r.megabytes;
                    ImGui::SetNextItemWidth(130);
                    if (ImGui::DragFloat("##mb", &mb, 1, 1, 1e6f, "%.0f MB")) r.megabytes = std::clamp((double)mb, 1.0, 1e6);
                }
                label("Key frame interval");
                float every = (float)r.keyEvery;
                if (ImGui::SliderFloat("##keys", &every, 0, 10, every > 0 ? "%.1f s" : T("Automatic"))) r.keyEvery = every < 0.05f ? 0 : every;
                if (codec != "h264") { label("Color depth"); int d = r.deep ? 1 : 0; const char* bits[] = {"8 bit", "10 bit (smooth gradients)"}; if (ImGui::Combo("##deep", &d, bits, 2)) r.deep = d == 1; }
                if (r.encoder != 1) { label("Encoding speed (CPU)"); const char* cares[] = {"Fast", "Normal", "Slow (smaller file)"}; ImGui::Combo("##care", &r.care, cares, 3); }
            }
            if (!onlySound) { label("Sound"); ImGui::Checkbox("##sound", &r.sound); if (r.sound && (mp4 || codec == "vp9")) {
                static const int kbits[] = {96, 128, 160, 192, 256, 320};
                char is[24];
                snprintf(is, sizeof is, "%d kbit/s", r.soundKbit);
                ImGui::SameLine(); ImGui::SetNextItemWidth(130);
                if (ImGui::BeginCombo("##kbit", is)) { for (int x : kbits) { snprintf(is, sizeof is, "%d kbit/s", x); if (ImGui::Selectable(is, x == r.soundKbit)) r.soundKbit = x; } ImGui::EndCombo(); }
            } }
            if (kinds[(size_t)r.kind].quality && !(mp4 && (r.limit || r.rated))) { label("Encoding quality"); ImGui::SliderInt("##q", &r.quality, 10, 100, "%d"); }
                    ImGui::EndTabItem();
                }
                if (!onlySound && ImGui::BeginTabItem(L("Image and ray tracing"))) {
            c |= filmSizeRow(g);
            if (!r.asGame) c |= filmSamplesRow(g);
            c |= floatRow("Shutter angle", g, "shutter", 180, 1, 0, 360, "%.0f°");
            if (c) { r.unsaved = true; filmChanged(); }
            label("Rendering method");
            const char* levels[] = {"Low", "Medium", "High", "Ultra"};
            ImGui::Combo("##lv", &r.level, levels, 4);
            if (!dev.caps().rayQuery) { r.rays = 0; label("Ray tracing"); ImGui::TextDisabled("Not supported by this graphics card or graphics API"); }
            else {
                rayRows(r.rays, r.rayParts, -1, labelWidth, std::min(labelWidth + 300, wide - 36));
                if (r.rays == RaysPath && !r.asGame && r.film.samples < 64) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("Path tracing requires at least 64 samples per frame to avoid visible noise"); ImGui::PopTextWrapPos(); }
            }
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            label("Render a range");
            ImGui::Checkbox("##part", &r.part);
            if (r.part) {
                float a = (float)r.recordFrom, b = (float)(r.recordTo > 0 ? r.recordTo : r.film.length);
                ImGui::SameLine(); ImGui::SetNextItemWidth(110); if (ImGui::DragFloat("##pa", &a, 0.02f, 0, (float)r.film.length, "%.2f s")) r.recordFrom = a;
                ImGui::SameLine(); ImGui::SetNextItemWidth(110); if (ImGui::DragFloat("##pb", &b, 0.02f, 0, (float)r.film.length, "%.2f s")) r.recordTo = b;
            }
            {
                Json v = Json::object(), parts = Json::array();
                for (int i = 0; i < RAY_PARTS; i++) parts.push((int)r.rayParts.on[i]);
                v.set("codec", std::string(kinds[(size_t)r.kind].codec)); v.set("level", r.level); v.set("quality", r.quality);
                v.set("effort", r.effort); v.set("gentle", r.gentle); v.set("live", r.asGame); v.set("encoder", r.encoder); v.set("fps", r.fps); v.set("size", r.size); v.set("sound", r.sound); v.set("megabytes", r.limit ? r.megabytes : 0.0); v.set("megabits", r.rated && !r.limit ? r.megabits : 0.0); v.set("key_frames", r.keyEvery); v.set("sound_kbit", r.soundKbit); v.set("ten_bit", r.deep); v.set("encoding", r.care);
                if (dev.caps().rayQuery) { v.set("rays", r.rays); v.set("ray_parts", parts); }
                else if (g["video"].has("rays")) { v.set("rays", g["video"]["rays"]); v.set("ray_parts", g["video"]["ray_parts"]); }       // chosen on another card
                if (v.dump() != g["video"].dump() && !ImGui::IsAnyItemActive()) { g.set("video", v); remember("film_video", v); r.unsaved = true; }
            }
            const double long_ = r.part ? std::max(0.0, (r.recordTo > 0 ? r.recordTo : r.film.length) - r.recordFrom) : r.film.length;
            const double rate = r.fps > 0 ? r.fps : r.film.fps;
            if (!onlySound) ImGui::TextDisabled("%d frames, %d samples", (int)std::lround(long_ * rate), (int)std::lround(long_ * rate) * (r.asGame ? 1 : r.film.samples));
            if (!r.says.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(r.says.c_str()); ImGui::PopTextWrapPos(); }
            ImGui::Dummy(ImVec2(0, 4));
            const bool done = !r.made.empty();
            const auto ordered = [&] {
                std::string file = r.name;
                for (char& x : file) if (strchr("<>:\"/\\|?*", x) || (unsigned char)x < 32) x = '_';
                FilmOrder o;
                const fs::path films = fs::absolute(fs::u8path(path)).parent_path() / "films";
                const std::string end = kinds[(size_t)r.kind].end;
                const auto taken = [&](const std::string& out) { return std::any_of(r.next.begin(), r.next.end(), [&](const FilmOrder& q) { return q.out == out; }); };
                std::string name = file;
                for (int n = 2;; n++) {                          // two in the list do not write over each other
                    o.out = utf8(codec == "png" || codec == "jpg" ? films / fs::u8path(name) / fs::u8path(file + end) : films / fs::u8path(name + end));
                    if (!taken(o.out)) break;
                    name = file + " " + std::to_string(n);
                }
                o.name = r.name; o.quality = r.quality; o.codec = codec; o.level = r.level; o.rays = r.rays; o.rayParts = r.rayParts;
                o.effort = r.effort; o.gentle = r.gentle; o.live = r.asGame > 0; o.fine = r.asGame == 1; o.encoder = r.encoder; o.fps = r.fps; o.sound = r.sound || onlySound; o.megabytes = mp4 && r.limit ? r.megabytes : 0;
                o.megabits = mp4 && r.rated && !r.limit ? r.megabits : 0; o.keys = r.keyEvery; o.soundKbit = r.soundKbit; o.deep = r.deep && codec != "h264"; o.care = r.care;
                o.width = outW; o.height = outH;
                o.resume = r.resume;
                if (r.part) { o.from = r.recordFrom; o.to = r.recordTo; }
                return o;
            };
            if ((codec == "png" || codec == "jpg" || mp4) && !path.empty()) {
                const std::string out = ordered().out;
                std::error_code none;
                if (fs::exists(fs::u8path(out.substr(0, out.size() - 4) + ".unfinished"), none)) ImGui::Checkbox("Resume the interrupted render", &r.resume);
            }
            for (size_t i = 0; i < r.next.size(); i++) {
                ImGui::PushID((int)i);
                if (ImGui::SmallButton("x")) { r.next.erase(r.next.begin() + (long)i); ImGui::PopID(); break; }
                ImGui::SameLine();
                ImGui::TextDisabled("%s, %d x %d", utf8(fs::u8path(r.next[i].out).filename()).c_str(), r.next[i].width, r.next[i].height);
                ImGui::PopID();
            }
#ifndef __ANDROID__
            ImGui::Checkbox("Shut down the computer when finished", &r.powerOff);
#endif
            if (ImGui::Button("Add to queue", ImVec2((wide - 44) * 0.5f, 34))) { if (path.empty()) r.says = T("Save the project first"); else r.next.push_back(ordered()); }
            ImGui::SameLine(0, 8);
            ImGui::BeginDisabled(r.next.empty());
            if (ImGui::Button("Render queue", ImVec2(-1, 34))) { r.order = r.next.front(); r.next.erase(r.next.begin()); r.says.clear(); r.made.clear(); r.report.clear(); filmRun(false); r.start = true; }
            ImGui::EndDisabled();
            if (ImGui::Button("Start rendering", ImVec2(done ? (wide - 44) * 0.5f : -1, 38))) {
                if (path.empty()) r.says = T("Save the project first");
                else {
                    r.order = ordered();
                    r.says.clear(); r.made.clear(); r.report.clear();
                    filmRun(false);
                    r.start = true;
                }
            }
            if (done) { ImGui::SameLine(0, 8); if (shell.exportFile) { if (ImGui::Button("Save…", ImVec2(-1, 38))) shell.exportFile(r.made); } else if (ImGui::Button("Show in folder", ImVec2(-1, 38))) showInFolder(r.made); }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (!open && !r.maker) r.showRender = false;
}

/** The computer is shut down in the way its system wants it. */
static void turnOff() {
#if defined(_WIN32)
    ShellExecuteW(nullptr, nullptr, L"shutdown.exe", L"/s /t 5", nullptr, SW_HIDE);
#elif !defined(__ANDROID__)
    if (system("systemctl poweroff > /dev/null 2>&1") != 0 && system("shutdown -h now > /dev/null 2>&1") != 0) fprintf(stderr, "The computer cannot be turned off from here\n");
#endif
}

/** Between two frames of the window. */
void Editor::filmWork() {
    if (!room) return;
    FilmRoom& r = *room;
    const ImGuiIO& io = ImGui::GetIO();
    if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || io.MouseWheel != 0 || ImGui::IsAnyMouseDown() || io.InputQueueCharacters.Size) r.touched = ImGui::GetTime();
    if (r.offAt > 0) {
        // a minute in which somebody can say no
        const double left = r.offAt - ImGui::GetTime();
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (ImGui::Begin("##off", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::Text("The computer will shut down in %d s", std::max(0, (int)left));
            if (ImGui::Button("Cancel shutdown", ImVec2(300, 40))) r.offAt = 0;
        }
        ImGui::End();
        if (left <= 0 && r.offAt > 0) {
            r.offAt = 0;
            if (dirty && !path.empty()) saveProject(path);
            saveSettings();
            turnOff();
        }
    }
    if (r.start) { r.start = false; r.stopped = false; r.maker = std::make_unique<FilmMaker>(dev, proj, project::folderReader(path), r.order); }
    if (!r.maker) return;
    if (r.maker->work(!shell.phone && ImGui::GetTime() - r.touched > 5 ? 1.0 : 0.22)) return;           // while nobody is there the window is drawn less often: the time goes to the film
    const std::string e = r.maker->error();
    char t[96];
    snprintf(t, sizeof t, T("%d frames in %.0f s"), r.maker->frames(), r.maker->seconds());
    const bool stopped = r.stopped, good = e.empty();
    std::error_code none;
    const bool kept = r.stopped && r.order.out.size() > 4 && fs::exists(fs::u8path(r.order.out.substr(0, r.order.out.size() - 4) + ".unfinished"), none);
    r.says = kept ? T("Stopped. The finished frames are kept: export to the same file to resume") : r.stopped ? T("Stopped") : !e.empty() ? std::string(T("Error: ")) + T(e.c_str()) : T("Export completed: ") + r.order.out + "\n" + t + (r.maker->log().empty() ? "" : ", " + r.maker->log());
    if (good && r.maker->repeated()) { char more[160]; snprintf(more, sizeof more, T("Identical frames reused: %d"), r.maker->repeated()); r.says += std::string("\n") + more; }
    if (e.empty()) { r.made = r.order.out; if (r.order.codec == "png") r.made = r.order.out.substr(0, r.order.out.size() - 4) + "_0001.png"; else if (r.order.codec == "jpg") r.made = r.order.out.substr(0, r.order.out.size() - 4) + "_0001.jpg"; }
    log(r.says);
    dev.wait();
    r.maker.reset();
    r.report += (r.report.empty() ? "" : "\n") + r.says;
    r.says = r.report;
    if (stopped) { r.next.clear(); return; }
    if (!r.next.empty()) { r.order = r.next.front(); r.next.erase(r.next.begin()); r.start = true; return; }                  // one that went wrong does not hold up the others
    r.report.clear();
    if (r.powerOff) { r.powerOff = false; if (good) r.offAt = ImGui::GetTime() + 60; }
}

void Editor::filmDrop() {
    if (!room) return;
    room->maker.reset();
    room->out.close();
    if (room->sum) dev.destroy(room->sum);
    room->sum = nullptr;
    room.reset();
}

}  // namespace vxe
