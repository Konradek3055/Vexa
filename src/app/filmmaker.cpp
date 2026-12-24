#include "filmmaker.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <tuple>

#include "../audio/audio.h"

namespace fs = std::filesystem;

namespace vxe {

namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double radical(int i, int base) { double f = 1, r = 0; for (; i > 0; i /= base) { f /= base; r += f * (i % base); } return r; }
}  // namespace

FilmSample filmSample(int i, int n) {
    FilmSample s;
    if (n <= 1) return s;
    s.time = (i + 0.5) / n - 0.5;
    // the order in which moments, pixels and points of the lens meet must not follow each other
    const int j = (int)((long long)i * 7919 % n);
    const auto tent = [](double u) { return (float)(u < 0.5 ? std::sqrt(2 * u) - 1 : 1 - std::sqrt(2 - 2 * u)); };        // wider than a pixel and soft at its edge: no stairs, no flicker
    s.x = tent(radical(j + 1, 2)) * 0.85f;
    s.y = tent(radical(j + 1, 3)) * 0.85f;
    // points on a disc at even distances (the golden angle)
    const double a = j * 2.399963229728653, d = std::sqrt((j + 0.5) / n);
    s.lensX = (float)(std::cos(a) * d);
    s.lensY = (float)(std::sin(a) * d);
    return s;
}

/** The same for any number of pictures: the more there are, the better they are spread, whenever one stops (Roberts' sequence). */
FilmSample filmSampleOn(int i) {
    static const double G = 1.1347241384015194;                     // the root of x^6 = x + 1: five values that never fall into step
    double u[5], k = 1;
    for (double& x : u) { k /= G; x = 0.5 + k * (i + 1); x -= std::floor(x); }
    const auto tent = [](double x) { return (float)(x < 0.5 ? std::sqrt(2 * x) - 1 : 1 - std::sqrt(2 - 2 * x)); };
    FilmSample s;
    s.time = u[0] - 0.5;
    s.x = tent(u[1]) * 0.85f;
    s.y = tent(u[2]) * 0.85f;
    s.lensX = (float)(std::cos(u[3] * 6.283185307179586) * std::sqrt(u[4]));
    s.lensY = (float)(std::sin(u[3] * 6.283185307179586) * std::sqrt(u[4]));
    return s;
}

void throughLens(FrameData& fd, const film::Shot& shot, const FilmSample& s, int w, int h) {
    fd.smooth = false;
    fd.shiftX = s.x * 2 / (float)w;
    fd.shiftY = s.y * 2 / (float)h;
    if (shot.any && shot.blur > 0 && shot.focus > 0.01f) {
        const float r = shot.blur * 0.01f;                          // centimetres
        const V3 right(fd.view.m[0], fd.view.m[4], fd.view.m[8]), up(fd.view.m[1], fd.view.m[5], fd.view.m[9]);
        const float dx = s.lensX * r, dy = s.lensY * r;
        fd.camPos = fd.camPos + right * dx + up * dy;
        fd.view.m[12] -= dx;
        fd.view.m[13] -= dy;
        // what is at the distance of the focus stays where it is in the picture
        fd.shiftX += fd.proj.m[0] * dx / shot.focus;
        fd.shiftY += fd.proj.m[5] * dy / shot.focus;
    }
}

int filmRays(const std::string& n) {
    static const char* const names[] = {"off", "minimum", "medium", "high", "ultra", "path"};
    for (int i = 0; i < 6; i++) if (n == names[i] || n == std::to_string(i)) return i;
    return -1;
}

bool filmRayPart(RayParts& parts, const std::string& n) {
    const bool off = !n.empty() && n[0] == '-';
    const int i = rayPart(off ? n.substr(1) : n);
    if (i >= 0) parts.on[i] = off ? 0 : 1;
    return i >= 0;
}

Quality filmQuality(int level, const gpu::Caps&) {
    Quality q = Quality::of(std::clamp(level, 0, 3));
    q.scale = 1;
    q.lodPixels = 0.35f;                    // a third of a pixel: nobody sees it, and what is far away costs a part
    if (level >= 2) { q.shadowSize = 4096; q.lampSize = std::max(q.lampSize, 1024); q.lampMaps = std::max(q.lampMaps, 16); q.grassNear = 70; q.grassFar = 260; q.grassGap = 0.13f; }
    return q;
}

std::vector<int16_t> filmSound(const film::Film& f, const std::function<std::shared_ptr<const std::vector<uint8_t>>(const std::string&)>& file, double from, double to) {
    struct Cue { double t; bool on; int i; };
    std::vector<const film::Bar*> bars;
    std::vector<Cue> cues;
    for (const film::Track& k : f.tracks) if (k.kind == film::Track::Sounds && !k.mute) for (const film::Bar& b : k.bars) {
        cues.push_back({std::max(0.0, b.t), true, (int)bars.size()});
        if (b.json.has("len")) cues.push_back({b.end(), false, (int)bars.size()});
        bars.push_back(&b);
    }
    std::vector<int16_t> out;
    if (bars.empty() || to <= from) return out;
    std::stable_sort(cues.begin(), cues.end(), [](const Cue& a, const Cue& b) { return a.t < b.t; });
    audio::Mixer mix;
    std::map<int, int> voices;
    const long long begin = std::llround(from * audio::RATE), end = std::llround(to * audio::RATE);
    out.reserve((size_t)(end - begin) * 2);
    std::vector<float> buf;
    size_t c = 0;
    for (long long s = 0; s < end;) {
        for (; c < cues.size() && std::llround(cues[c].t * audio::RATE) <= s; c++) {
            const film::Bar& b = *bars[(size_t)cues[c].i];
            if (!cues[c].on) { mix.stop(voices[cues[c].i]); continue; }
            if (auto bytes = file(b.what)) voices[cues[c].i] = mix.play(bytes, (float)b.json["volume"].num(1), (float)b.json["pan"].num(0), 1, b.json["loop"].boolean(false), false);
        }
        long long next = std::min(end, s + 4096);
        if (c < cues.size()) next = std::min(next, std::max(s + 1, (long long)std::llround(cues[c].t * audio::RATE)));
        if (s < begin) next = std::min(next, begin);
        buf.assign((size_t)(next - s) * 2, 0);
        mix.mix(buf.data(), (int)(next - s));
        if (s >= begin) for (float x : buf) out.push_back((int16_t)std::lround(std::clamp(x, -1.0f, 1.0f) * 32767));
        s = next;
    }
    return out;
}

std::string recordPhysics(Json& project, const std::string& name, AssetReader files, const std::vector<int>& objects, double from, double to) {
    if (!project["films"][name].isObj()) return "There is no film \"" + name + "\"";
    film::Film f = film::Film::parse(project["films"][name]);
    from = std::clamp(from, 0.0, f.length);
    to = std::clamp(to, from, f.length);
    // the world at the first moment, without scripts
    Json p = project;
    p.set("scripts", Json::object());
    p.set("graphs", Json::object());
    std::vector<int> moving;
    for (Json& e : p.ref("scenes").ref(f.scene).ref("entities").items()) {
        e.remove("script");
        const int id = (int)e["id"].num();
        const bool chosen = std::find(objects.begin(), objects.end(), id) != objects.end();
        for (const film::Track& k : f.tracks) if (k.kind == film::Track::Object && k.object == id) for (const auto& [n, c] : k.curves) e.set(n, c.json(from));
        if (chosen) { if (e["body"].str() != "dynamic") e.set("body", "dynamic"); moving.push_back(id); }
    }
    if (moving.empty()) return "None of these objects is in the scene of the film";
    // those that are recorded are left alone by the film, and so are camera, sound and light
    f.tracks.erase(std::remove_if(f.tracks.begin(), f.tracks.end(), [&](const film::Track& k) { return k.kind != film::Track::Object || std::find(moving.begin(), moving.end(), k.object) != moving.end(); }), f.tracks.end());
    Engine eng;
    eng.setAssetReader(std::move(files));
    if (const std::string e = eng.loadProject(p, false, f.scene); !e.empty()) return e;
    const int steps = std::max(1, (int)std::lround(60 / f.fps)), frames = (int)std::lround((to - from) * f.fps);
    std::map<int, std::pair<Json, Json>> keys;
    std::map<int, V3> before;
    for (int i = 0; i <= frames; i++) {
        const double t = from + i / f.fps;
        for (int id : moving) {
            const Json now = eng.entityJson(id);
            if (now["pos"].size() != 3) continue;
            V3 r((float)now["rot"][0].num(), (float)now["rot"][1].num(), (float)now["rot"][2].num());
            if (before.count(id)) r = film::nearTurn(r, before[id]);
            before[id] = r;
            Json rot = Json::array(), a = Json::object(), b = Json::object();
            for (float x : {r.x, r.y, r.z}) rot.push(std::round((double)x * 1000) / 1000);
            const double at = std::round(t * 100000) / 100000;
            a.set("t", at); a.set("v", now["pos"]);
            b.set("t", at); b.set("v", rot);
            keys[id].first.push(a);
            keys[id].second.push(b);
        }
        for (int s = 0; s < steps; s++) {
            if (!f.tracks.empty()) eng.holdFilm(f, t + (double)s / steps / f.fps, false);
            eng.frame((float)(1 / f.fps / steps), 640, 360, Input());
        }
        if (!eng.error().empty()) return eng.error();
    }
    for (auto& [id, k] : keys) {
        Json& track = film::objectTrack(project.ref("films").ref(name), id);
        Json& curves = track.ref("curves");
        if (!curves.isObj()) curves = Json::object();
        for (auto [prop, made, error] : {std::tuple<const char*, Json*, double>{"pos", &k.first, 0.004}, {"rot", &k.second, 0.25}}) {
            film::thin(*made, error);
            // keys before and after the recorded part stay
            Json all = Json::array();
            for (const Json& x : curves[prop].items()) if (x["t"].num() < from - 1e-4) all.push(x);
            for (const Json& x : made->items()) all.push(x);
            for (const Json& x : curves[prop].items()) if (x["t"].num() > to + 1e-4) all.push(x);
            curves.set(prop, all);
        }
    }
    return "";
}

FilmMaker::FilmMaker(gpu::Device& d, const Json& project, AssetReader files, FilmOrder o) : dev(d), order(std::move(o)), r(d) {
    const Json& j = project["films"][order.name];
    if (!j.isObj()) { err = "There is no film \"" + order.name + "\""; done = true; return; }
    film = film::Film::parse(j);
    if (!order.width) order.width = film.width;
    if (!order.height) order.height = film.height;
    if (!order.samples) order.samples = film.samples;
    if (order.fps <= 0) order.fps = film.fps;
    if (order.shutter < 0) order.shutter = film.shutter;
    order.samples = std::clamp(order.samples, 1, 4096);
    order.width = std::clamp(order.width, 16, 16384);
    order.height = std::clamp(order.height, 16, 16384);
    if (order.to <= 0 || order.to > film.length) order.to = film.length;
    order.from = std::clamp(order.from, 0.0, std::max(0.0, order.to - 1 / order.fps));
    total = std::max(1, (int)std::llround((order.to - order.from) * order.fps));
    eng = std::make_unique<Engine>();
    eng->setAssetReader(std::move(files));
    err = eng->loadProject(project, true, film.scene);
    if (!err.empty()) { done = true; return; }
    eng->showFilm(true);
    if (order.rays < 0) order.rays = order.level >= 3 ? RaysUltra : RaysOff;
    if (!dev.caps().rayQuery) order.rays = RaysOff;
    r.rayWish = std::min(order.rays, (int)RaysPath);
    r.rayParts = order.rayParts;
    r.setQuality(filmQuality(order.level, dev.caps()));
    if (order.samples >= 16) {              // many pictures come together: one ray in each is as good as many in one, and nothing has to be smoothed
        r.quality.sunRays = 1; r.quality.calm = 1; if (order.rays < RaysPath) r.quality.raysPart = std::max(r.quality.raysPart, 2);
    }
    r.exact = true;
    VideoOptions v;
    v.width = order.width; v.height = order.height; v.fps = order.fps; v.quality = order.quality; v.codec = order.codec; v.rate = audio::RATE;
    if (order.sound) v.sound = filmSound(film, [&](const std::string& n) { std::vector<uint8_t> b; return eng->readAsset(n, b) ? std::make_shared<const std::vector<uint8_t>>(std::move(b)) : nullptr; }, order.from, order.to);
    video = openVideo(order.out, std::move(v), err);
    if (!video) { done = true; return; }
    using namespace gpu;
    one = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: one of many"});
    sum = dev.texture({order.width, order.height, r.phone ? Format::RGBA16F : Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "film: gathered"});
    half = dev.texture({order.width, order.height, r.phone ? Format::RGBA16F : Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "film: every second one"});
    doubt = dev.texture({(order.width + 15) / 16, (order.height + 15) / 16, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: how sure"});
    shown = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: frame"});
    began = clockNow();
}

FilmMaker::~FilmMaker() { if (!done) cancel(); drop(); }

void FilmMaker::drop() {
    dev.wait();
    r.drop(view);
    r.drop(assets);
    for (gpu::Texture** t : {&one, &sum, &shown, &half, &doubt}) if (*t) { dev.destroy(*t); *t = nullptr; }
}

void FilmMaker::cancel() {
    done = true;
    if (!video) return;
    video->close();
    video.reset();
    std::error_code ec;
    if (order.out.size() > 4 && order.out.substr(order.out.size() - 4) != ".png") fs::remove(fs::u8path(order.out), ec);
    if (err.empty()) err = "Stopped";
}

void FilmMaker::draw(double t, const FilmSample& s) {
    t = std::clamp(film.sameShot(t, t + s.time * order.shutter / 360 / order.fps), 0.0, film.length);
    eng->holdFilm(film, t, true);
    eng->setTime(t);
    eng->frame(0, order.width, order.height, Input());
    FrameData fd = eng->frameData();
    {   // does anything move while the shutter is open?
        uint64_t h = 1469598103934665603ull;
        const auto add = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (; n >= 8; n -= 8, b += 8) { uint64_t v; memcpy(&v, b, 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 29; } for (; n; n--, b++) h = (h ^ *b) * 1099511628211ull; };
        add(fd.view.m, sizeof fd.view.m); add(fd.proj.m, sizeof fd.proj.m);
        for (const Item3D& it : fd.items) { add(it.model.m, sizeof it.model.m); add(&it.color, sizeof it.color); add(&it.emissive, sizeof it.emissive); if (it.mat.kind == 2) moves = true; }
        if (!fd.bones.empty()) add(fd.bones.data(), fd.bones.size() * sizeof fd.bones[0]);
        for (const Light& l : fd.lights) { add(&l.pos, sizeof l.pos); add(&l.color, sizeof l.color); add(&l.intensity, sizeof l.intensity); }
        if (!fd.particles.empty() || !fd.puffs.empty() || eng->filmShot().blur > 0) moves = true;
        if (sample == 0) looks = h; else if (h != looks) moves = true;
    }
    throughLens(fd, eng->filmShot(), s, order.width, order.height);
    grain = fd.grain;
    fd.grain = 0;                       // the grain of film belongs to the frame, not to the pictures it is made of
    r.draw(view, assets, fd, eng->meshes(), eng->textures(), one);
}

/** Would more pictures still change the frame? All of them are compared with every second one: that difference is as large as what is still wrong. */
bool FilmMaker::settled() {
    if (!dev.read(doubt, px) || px.empty()) return false;
    int count[256] = {};
    const size_t blocks = px.size() / 4;
    for (size_t i = 0; i < blocks; i++) count[px[i * 4]]++;
    const auto above = [&](int v) { size_t n = 0; for (int i = v; i < 256; i++) n += (size_t)count[i]; return n; };
    // 32 = one of the 256 steps of a screen. One block in a hundred may be off by more than 1.7 of them, one in a thousand by more than 3.5; light by rays leaves grain on even walls, which is seen sooner
    const int off = r.quality.rays ? 34 : 55;
    return above(off) <= blocks / 100 + 1 && above(off * 2) <= blocks / 1000 + 1;
}

bool FilmMaker::work(double budget) {
    const double until = clockNow() + budget;
    while (!done) {
        if (!dev.begin(false)) return true;
        const double t = order.from + now / order.fps;
        if (now == 0 && sample == 0) for (int i = 0; i < 3; i++) draw(t, {});                  // sky, light and reflections from the first picture on
        if (sample == 0) moves = false;
        r.holdShadows = sample > 0;
        const bool measured = !order.careful && order.samples > 8;
        if (sample == 0) look = std::max(r.quality.rays ? 16 : 8, needed * 3 / 4) & ~1;
        draw(t, measured ? filmSampleOn(sample) : filmSample((int)((long long)sample * 7919 % order.samples), order.samples));          // mixed, so that any number of them is spread well
        r.gather(sum, one, 1, sample == 0);
        const int enough = order.careful || moves || r.quality.rays ? order.samples : std::min(order.samples, 24);        // only edges have to become smooth
        if (measured && std::popcount((unsigned)sample) % 2 == 0) r.gather(half, one, 1, sample == 0);
        bool whole = ++sample >= enough;
        const bool asks = measured && !whole && sample >= look && sample % 2 == 0;
        if (asks) r.compare(sum, half, doubt);
        if (whole) r.develop(sum, shown, grain, now);
        dev.end();
        if (asks) {
            whole = settled();
            look = sample + std::max(2, sample / 4) + (sample + std::max(2, sample / 4)) % 2;
            if (whole && dev.begin(false)) { r.develop(sum, shown, grain, now); dev.end(); }
        }
        if (!eng->error().empty()) { err = eng->error(); cancel(); break; }
        if (whole) {
            made += sample;
            needed = sample;
            sample = 0;
            if (!dev.read(shown, px)) { err = "The picture cannot be read from the graphics card"; cancel(); break; }
            if (!video->frame(px.data())) { err = video->error; cancel(); break; }
            if (++now >= total) {
                err = video->close();
                says = video->by;
                video.reset();
                done = true;
            }
        }
        if (clockNow() >= until) break;
    }
    return !done;
}

double FilmMaker::seconds() const { return clockNow() - began; }
double FilmMaker::left() const {
    const double part = ((double)now + (double)sample / std::max(1, std::max(needed, sample + 1))) / std::max(1, total);
    return part > 0.001 ? seconds() / part * (1 - part) : 0;
}

}  // namespace vxe
