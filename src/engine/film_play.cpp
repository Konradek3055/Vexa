// Films inside the engine: puts everything where the film says, and play_film() for games.
#include <algorithm>
#include <cmath>

#include "bind.h"
#include "film.h"

namespace vxe {

void Engine::holdFilm(const film::Film& f, double t, bool camera) {
    VM& vm = *vmp;
    sync();
    for (const film::Track& k : f.tracks) {
        if (k.mute) continue;
        if (k.kind == film::Track::World && !k.curves.empty()) {
            Json env = project["scenes"][sceneName]["environment"];
            if (!env.isObj()) env = Json::object();
            bool any = false;
            for (const auto& [n, c] : k.curves) if (n != "fade") {
                // "fog.1": one of the values of a list
                const size_t dot = n.find('.');
                if (dot == std::string::npos) env.set(n, c.json(t));
                else if (Json& l = env.ref(n.substr(0, dot)); l.isArr()) { const size_t i = (size_t)std::atoi(n.c_str() + dot + 1); if (i < l.size()) l.at(i) = c.json(t); }
                any = true;
            }
            if (any) {
                env.remove("camera");
                env.remove("screen_width");
                const float g = gravity;
                const std::string smooth = fd.smoothedBy();
                const int level = fd.smoothLevel;
                applyEnvironment(env);
                gravity = g;
                if (!env.has("smoothing")) fd.smoothBy(smooth);
                if (!env.has("smoothing_level")) fd.smoothLevel = level;
            }
            if (const auto c = k.curves.find("fade"); c != k.curves.end()) { std::vector<double> v; c->second.at(t, v); filmFade = (float)std::clamp(v.empty() ? 0.0 : v[0], 0.0, 1.0); } else filmFade = 0;
        }
        if (k.kind != film::Track::Object) continue;
        Entity* e = findById(k.object);
        if (!e || e->dead) continue;
        if (!k.curves.empty()) {
            Json j = Json::object();
            for (const auto& [n, c] : k.curves) j.set(n, c.json(t));
            applyEntityJson(k.object, j);
            if (k.curves.count("pos")) for (const char* v : {"vx", "vy", "vz"}) e->inst->fields[vm.str(v)] = Value::num(0);
        }
        if (k.bars.empty()) continue;
        const ModelAsset* m = model(e->model);
        if (!m) continue;
        // the clip under the line, or the last one before it: it stays in its last pose
        int now = 0;
        for (size_t i = 0; i < k.bars.size(); i++) if (k.bars[i].t <= t + 1e-9) now = (int)i;
        const auto track = [&](const film::Bar& b, double at) {
            Entity::Track r;
            for (size_t i = 0; i < m->clips.size(); i++) if (m->clips[i].name == b.what) r.clip = (int)i;
            if (r.clip < 0) return r;
            const double speed = b.json["speed"].num(1), dur = std::max(1e-4, (double)m->clips[(size_t)r.clip].duration);
            double x = b.json["from"].num(0) + std::clamp(at - b.t, 0.0, b.len) * speed;
            if (b.json["loop"].boolean(true)) { x = std::fmod(x, dur); if (x < 0) x += dur; } else x = std::clamp(x, 0.0, dur);
            r.time = (float)x;
            r.speed = 0;
            return r;
        };
        const film::Bar& b = k.bars[(size_t)now];
        e->anim = track(b, t);
        e->fadeLen = 0;
        const double fade = b.json["fade"].num(0.2);
        if (now > 0 && fade > 0 && t < b.t + fade && t >= b.t) {
            e->prevAnim = track(k.bars[(size_t)now - 1], t);
            e->fadeLen = (float)fade;
            e->fade = (float)(t - b.t);
        }
        e->filmed = true;
    }
    // what has an animation of its own and none in the film goes on with it: the picture depends on the time alone
    if (editMode) for (auto& e : ents) {
        const ModelAsset* m = e->dead || e->anim.clip < 0 ? nullptr : model(e->model);
        if (!m || e->anim.clip >= (int)m->clips.size()) continue;
        bool held = false;
        for (const film::Track& k : f.tracks) held |= k.kind == film::Track::Object && !k.mute && !k.bars.empty() && k.object == (int)fieldNum(vm, e->inst, "_id", 0);
        if (held) continue;
        e->anim.time = (float)std::fmod(t, std::max(1e-4, (double)m->clips[(size_t)e->anim.clip].duration));
        e->fadeLen = 0;
        e->filmed = true;
    }
    if (editMode) filmEffects(f, t);
    filmed = f.shot(t, [this](int id, V3& at) { return entityMiddle(id, at); });
    if (camera && filmed.any) lookThrough(filmed);
    // titles
    filmTexts.clear();
    for (const film::Track& k : f.tracks) if (k.kind == film::Track::Texts && !k.mute) for (const film::Bar& b : k.bars) {
        if (t < b.t || t >= b.end()) continue;
        const double fade = std::max(0.0, b.json["fade"].num(0.3)), in = fade > 0 ? (t - b.t) / fade : 1, out = fade > 0 ? (b.end() - t) / fade : 1;
        FilmText x;
        x.text = b.what;
        x.x = (float)b.json["x"].num(0.5); x.y = (float)b.json["y"].num(0.85); x.size = (float)std::clamp(b.json["size"].num(6), 0.5, 100.0);
        x.align = b.json["align"].str() == "left" ? 0 : b.json["align"].str() == "right" ? 2 : 1;
        try { x.color = parseColor(vm, vm.strv(b.json["color"].str("#ffffff"))); } catch (vx::VxError&) { x.color = {1, 1, 1, 1}; }
        x.color.a *= (float)std::clamp(std::min(in, out), 0.0, 1.0);
        filmTexts.push_back(x);
    }
}

/** The middle of an object in the world now, before the next picture is built. */
bool Engine::entityMiddle(int id, V3& at) {
    sync();
    Entity* e = findById(id);
    if (!e || e->dead) return false;
    M4 w = M4::translate(e->pos) * M4::rotate(e->rot) * M4::scale(e->scale);
    int depth = 0;
    for (Entity* p = e->parent; p && depth < 32; p = p->parent, depth++) w = M4::translate(p->pos) * M4::rotate(p->rot) * w;
    at = w.point((e->lmin + e->lmax) * 0.5f);
    return true;
}

void Engine::lookThrough(const film::Shot& s) {
    const M4 r = M4::rotate(s.rot);
    scene3D = true;
    follow = nullptr;
    camPos = s.pos;
    camTarget = s.pos + r.dir(V3(0, 0, 1));
    camUp = r.dir(V3(0, 1, 0));
    fov = s.fov;
}

/** The curtain and the titles; over everything else that is flat. */
void Engine::drawFilm() {
    if (filmFade > 0) rect(0, 0, fd.virtW, fd.virtH, packColor({0, 0, 0, filmFade}));
    for (const FilmText& t : filmTexts) {
        const float size = t.size * 0.01f * fd.virtH;
        text(t.text, t.x * fd.virtW, t.y * fd.virtH - size * 0.5f, size, packColor(t.color), t.align);
    }
}

void Engine::endFilm(bool told) {
    if (!playing) return;
    const std::string name = playing->name;
    for (const auto& [i, id] : playing->sounds) mix.stop(id);
    if (playing->camera) { camPos = playing->camPos; camTarget = playing->camTarget; camUp = V3(0, 1, 0); fov = playing->fov; follow = playing->follow && !playing->follow->dead ? playing->follow : nullptr; }
    for (auto& e : ents) if (e->filmed) { e->filmed = false; e->anim.speed = 1; }
    playing.reset();
    filmFade = 0;
    filmTexts.clear();
    if (told) callHook("on_film_end", {vmp->strv(name)});
}

void Engine::tickFilm(float step) {
    if (!playing) return;
    Playing& p = *playing;
    p.t += step;
    if (p.t >= p.film.length && p.loop) { p.t = std::fmod(p.t, p.film.length); for (const auto& [i, id] : p.sounds) mix.stop(id); p.sounds.clear(); p.heard.clear(); }
    const double t = std::min(p.t, p.film.length);
    holdFilm(p.film, t, p.camera);
    int n = 0;
    for (const film::Track& k : p.film.tracks) if (k.kind == film::Track::Sounds && !k.mute) for (const film::Bar& b : k.bars) {
        const int i = n++;
        if (t >= b.t && !p.heard.count(i)) {
            p.heard.insert(i);
            if (t - b.t < 0.5) if (auto bytes = soundBytes(b.what)) if (const int id = mix.play(bytes, (float)b.json["volume"].num(1), 0, 1, b.json["loop"].boolean(false), false)) p.sounds[i] = id;
        }
        if (b.json.has("len") && t >= b.end()) if (const auto s = p.sounds.find(i); s != p.sounds.end()) { mix.stop(s->second); p.sounds.erase(s); }
    }
    if (p.t >= p.film.length) endFilm(true);
}

void Engine::bindFilm() {
    VM& vm = *vmp;
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };
    def("play_film", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const std::string name = vm.toStr(argOrKw(argc, a, 0, k, "name"));
        const Json& j = project["films"][name];
        if (!j.isObj()) vm.error("play_film(): the project has no film \"" + name + "\"");
        const Value loop = argOrKw(argc, a, 1, k, "loop"), camera = kw(k, "camera");
        const double from = std::max(0.0, finite(num(vm, 0, a, 9, k, "start", 0)));
        endFilm(false);
        playing = std::make_unique<Playing>();
        playing->name = name;
        playing->film = film::Film::parse(j);
        playing->loop = !loop.isNil() && vm.truthy(loop);
        playing->camera = (camera.isNil() || vm.truthy(camera)) && !playing->film.cameraAt(0).empty();
        playing->t = std::min(from, playing->film.length) - 1e-9;
        playing->camPos = camPos; playing->camTarget = camTarget; playing->fov = fov; playing->follow = follow;
        return Value::num(playing->film.length);
    });
    def("stop_film", [this](VM&, int, Value*, const KwArgs*) { endFilm(false); return Value::nil(); });
    def("film_time", [this](VM&, int, Value*, const KwArgs*) { return playing ? Value::num(std::max(0.0, playing->t)) : Value::nil(); });
    def("film_playing", [this](VM& vm, int, Value*, const KwArgs*) { return playing ? vm.strv(playing->name) : Value::nil(); });
}

}  // namespace vxe
