#include "filmmaker.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <thread>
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
    fd.smoothBy("off");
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
    if (order.live) order.samples = 1;
    if (order.rays < 0) order.rays = order.level >= 3 ? RaysUltra : RaysOff;
    if (!dev.caps().rayQuery) order.rays = RaysOff;
    r.rayWish = std::min(order.rays, (int)RaysPath);
    r.rayParts = order.rayParts;
    r.setQuality(filmQuality(order.level, dev.caps()));
    if (order.samples >= 16) {              // many pictures come together: one ray in each is as good as many in one, and nothing has to be smoothed
        r.quality.sunRays = 1; r.quality.calm = 1; if (order.rays < RaysPath) r.quality.raysPart = std::max(r.quality.raysPart, 2);
    }
    r.exact = !order.live;
    if (order.live && order.fine) {
        r.quality.scale = (long long)order.width * order.height <= 2600 * 1500 ? 1.5f : 1.0f;            // 4K has points enough, and no card has room for more
        r.quality.calm = 2;
        if (r.quality.rays) {
            r.quality.sunRays = std::max(r.quality.sunRays, 8);
            if (r.quality.rayBounce) { r.quality.raysPart = 1; r.quality.bounces = std::max(r.quality.bounces, 3); }
            if (r.quality.rayMirror) r.quality.roughMirror = std::max(r.quality.roughMirror, 0.6f);
        }
    }
    VideoOptions v;
    v.width = order.width; v.height = order.height; v.fps = order.fps; v.quality = order.quality; v.codec = order.codec; v.rate = audio::RATE;
    if (order.sound) v.sound = filmSound(film, [&](const std::string& n) { std::vector<uint8_t> b; return eng->readAsset(n, b) ? std::make_shared<const std::vector<uint8_t>>(std::move(b)) : nullptr; }, order.from, order.to);
    v.encoder = order.encoder; v.megabytes = order.megabytes; v.frames = total;
    v.megabits = order.megabits; v.keys = order.keys; v.soundKbit = order.soundKbit; v.deep = order.deep; v.care = order.care;
    least = order.effort == FilmOrder::Draft ? 4 : order.effort == FilmOrder::Fast || !r.quality.rays ? 8 : order.effort == FilmOrder::Good ? 10 : 16;
    const bool pictures = order.out.size() > 4 && (order.out.ends_with(".png") || order.out.ends_with(".jpg"));
    const bool parts = !pictures && inParts(order.out, total);
    if (pictures || parts) {
        // what the pictures were made from lies beside them until all are there: only the same film with the same choices goes on where it was left
        job = order.out.substr(0, order.out.size() - 4) + ".unfinished";
        Json p = project;
        p.remove("editor");
        char choices[320];
        // parts of a video fit together only when the same encoder has made them
        const std::string encoding = pictures ? "" : " " + order.codec + " " + std::to_string(order.encoder) + " " + std::to_string(order.megabytes) + " " + std::to_string(order.megabits) + " " + std::to_string(order.keys) + " " + std::to_string(order.soundKbit) + (order.deep ? " 10 " : " 8 ") + std::to_string(order.care);
        std::string rayParts;
        for (signed char x : order.rayParts.on) rayParts += (char)('1' + x);
        if (order.live) rayParts += order.fine ? " live, fine" : " live";
        snprintf(choices, sizeof choices, "%d %d %d %.6f %.6f %.6f %.6f %d %d %d %d %s%s", order.width, order.height, order.samples, order.fps, order.shutter, order.from, order.to, order.level, order.rays, order.quality, order.effort, rayParts.c_str(), encoding.c_str());
        const std::string mine = std::string(choices) + "\n" + std::to_string(std::hash<std::string>{}(order.name + p.dump()));
        std::string before;
        if (std::ifstream f(fs::u8path(job), std::ios::binary); f) before.assign(std::istreambuf_iterator<char>(f), {});
        std::error_code ec;
        if (pictures && order.resume && before == mine) while (ready < total && fs::exists(fs::u8path(pictureName(order.out, ready + 1)), ec)) ready++;
        if (ready) ready--;                                     // the last one may be only half written
        if (parts) {
            ready = order.resume ? partsThere(order.out, total) : 0;
            // hours of work are not thrown away because a choice is another one now
            if (ready && before != mine) { ready = 0; err = "The interrupted render was made from another state of the project or with other settings. Restore them, choose another file name, or turn off resuming to start again"; done = true; return; }
            if (!ready) forgetParts(order.out);
        }
        fs::create_directories(fs::u8path(job).parent_path(), ec);
        std::ofstream(fs::u8path(job), std::ios::binary) << mine;
    }
    if (order.out.ends_with(".wav")) ready = total;                // the sound is mixed already, nobody looks at pictures
    video = openVideo(order.out, std::move(v), err);
    if (!video) { done = true; return; }
    using namespace gpu;
    one = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: one of many"});
    sum = dev.texture({order.width, order.height, r.phone ? Format::RGBA16F : Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "film: gathered"});
    half = dev.texture({order.width, order.height, r.phone ? Format::RGBA16F : Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "film: every second one"});
    doubt = dev.texture({(order.width + 15) / 16, (order.height + 15) / 16, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: how sure"});
    shown = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: frame"});
    if (!order.out.ends_with(".wav") && !order.live) scouts = Forecast::places(total - ready);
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
    if (order.out.size() > 4 && job.empty()) fs::remove(fs::u8path(order.out), ec);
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
    if (order.live) {
        fd.smoothBy("taa");
        fd.shiftX = fd.shiftY = 0;
        const film::Shot& shot = eng->filmShot();
        fd.motionBlur = (float)std::clamp(order.shutter / 360 * (order.fine ? 2 : 1), 0.0, 1.0);         // of the way since the last picture
        if (shot.any && shot.focus > 0.01f) { fd.focus = shot.focus; fd.focusBlur = std::clamp(shot.blur * 0.01f * fd.proj.m[5] / shot.focus * 0.5f / 0.022f, 0.0f, 1.0f); }           // as wide as the same lens makes it the other way
        r.draw(view, assets, fd, eng->meshes(), eng->textures(), one);           // the grain is in it already
        return;
    }
    throughLens(fd, eng->filmShot(), s, order.width, order.height);
    grain = fd.grain;
    fd.grain = 0;                       // the grain of film belongs to the frame, not to the pictures it is made of
    r.draw(view, assets, fd, eng->meshes(), eng->textures(), one);
}

/** Everything that a picture at this moment is made of, as a number. */
uint64_t FilmMaker::looksLike(double t) {
    t = std::clamp(t, 0.0, film.length);
    eng->holdFilm(film, t, true);
    eng->setTime(t);
    eng->frame(0, order.width, order.height, Input());
    // The lists count by what is in them, all the rest by its bytes: a new field that nobody thought of here makes two frames different and never the same
    const FrameData& fd = eng->frameData();
    std::vector<uint8_t> rest((const uint8_t*)&fd, (const uint8_t*)(&fd + 1));           // not a copy of the thing: its gaps would hold whatever lay there
    const auto leave = [&](const void* p, size_t n) { memset(rest.data() + ((const uint8_t*)p - (const uint8_t*)&fd), 0, n); };
    uint64_t h = 1469598103934665603ull;
    const auto add = [&](const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (; n >= 8; n -= 8, b += 8) { uint64_t v; memcpy(&v, b, 8); h = (h ^ v) * 1099511628211ull; h ^= h >> 29; } for (; n; n--, b++) h = (h ^ *b) * 1099511628211ull; };
    const auto list = [&](const auto& v) { const uint64_t n = v.size(); add(&n, sizeof n); if (n) add(v.data(), n * sizeof v[0]); leave(&v, sizeof v); };
    bool runs = fd.clouds > 0 || fd.rain > 0 || fd.wet > 0;             // what goes on with the time alone
    for (const Item3D& it : fd.items) runs |= it.mat.kind == 2;
    for (const Ground& g : fd.grounds) runs |= g.grass > 0;
    for (const Canvas& c : fd.canvases) runs |= c.now;
    if (runs) return 0;
    leave(&fd.canvases, sizeof fd.canvases);
    leave(&fd.time, sizeof fd.time);
    list(fd.items); list(fd.shadows); list(fd.particles); list(fd.puffs); list(fd.tris2d); list(fd.batches2d); list(fd.bones); list(fd.lights); list(fd.grounds); list(fd.lines); list(fd.lineColors);
    add(rest.data(), rest.size());
    return h ? h : 1;
}

/** The same number for the whole time that the shutter is open, or 0. */
uint64_t FilmMaker::stillness(double t) {
    const double open = order.shutter / 360 / order.fps;
    uint64_t h = 0;
    for (double s : {-0.5, 0.5, 0.0, -0.25, 0.25}) {
        const uint64_t x = looksLike(film.sameShot(t, t + s * open));
        if (!x || (h && x != h)) return 0;
        h = x;
    }
    return h;
}

/** Would more pictures still change the frame? All of them are compared with every second one: that difference is as large as what is still wrong. */
bool FilmMaker::settled() {
    if (!dev.read(doubt, px) || px.empty()) return false;
    int count[256] = {};
    const size_t blocks = px.size() / 4;
    for (size_t i = 0; i < blocks; i++) count[px[i * 4]]++;
    const auto above = [&](int v) { size_t n = 0; for (int i = v; i < 256; i++) n += (size_t)count[i]; return n; };
    // 32 = one of the 256 steps of a screen. One block in a hundred may be off by more than 1.7 of them, one in a thousand by more than 3.5; light by rays leaves grain on even walls, which is seen sooner
    const int off = (int)((r.quality.rays ? 34 : 55) * (order.effort == FilmOrder::Draft ? 2.6 : order.effort == FilmOrder::Fast ? 1.6 : order.effort == FilmOrder::Best ? 0.4 : 1.0));
    if (above(off) <= blocks / 100 + 1 && above(off * 2) <= blocks / 1000 + 1) return true;
    // What is quiet already is not worked out any further. Its neighbours are: light and sharp edges do not end at a square
    const int across = doubt->d.w, down = doubt->d.h, quiet = off * 6 / 10;
    std::vector<uint8_t> wanted(blocks, 0);
    size_t n = 0;
    for (int y = 0; y < down; y++) for (int x = 0; x < across; x++) {
        bool w = false;
        for (int v = std::max(0, y - 1); v <= std::min(down - 1, y + 1) && !w; v++) for (int u = std::max(0, x - 1); u <= std::min(across - 1, x + 1) && !w; u++) w = px[(size_t)(v * across + u) * 4] > quiet;
        wanted[(size_t)(y * across + x)] = w;
        n += w;
    }
    share = (double)n / (double)blocks;
    if (share > 0.9) { share = 1; wanted.clear(); }
    r.onlyParts(wanted, across);
    return false;
}

/** One more of the pictures that a frame is made of. whole: these are enough. */
void FilmMaker::sampleFrame(double t, bool& whole, bool& failed) {
    if (!dev.begin(false)) { failed = true; return; }
    if (sample == 0 && !warm) for (int i = 0; i < 3; i++) draw(t, {}), warm = true;     // sky, light and reflections from the first picture on
    if (sample == 0) moves = false;
    r.holdShadows = sample > 0;
    const bool measured = order.effort < FilmOrder::All && order.samples > least;
    if (sample == 0) { look = least; share = 1; r.onlyParts({}, 0); }
    effort += share;
    draw(t, measured ? filmSampleOn(sample) : filmSample((int)((long long)sample * 7919 % order.samples), order.samples));          // mixed, so that any number of them is spread well
    r.gather(sum, one, 1, sample == 0);
    const int enough = order.effort >= FilmOrder::Best || moves || r.quality.rays ? order.samples : std::min(order.samples, 24);        // only edges have to become smooth
    if (measured && std::popcount((unsigned)sample) % 2 == 0) r.gather(half, one, 1, sample == 0);
    whole = ++sample >= enough;
    const bool asks = measured && !whole && sample >= look && sample % 2 == 0;
    if (asks) r.compare(sum, half, doubt);
    if (whole) r.develop(sum, shown, grain, now);
    dev.end();
    if (asks) {
        whole = settled();
        look = sample + std::max(2, sample / 4) + (sample + std::max(2, sample / 4)) % 2;
        if (whole && dev.begin(false)) { r.develop(sum, shown, grain, now); dev.end(); }
    }
}

/** A frame as a game draws it. What a game has gathered before is missing at the beginning and behind a cut: there the same moment is drawn a few times first. */
void FilmMaker::liveFrame(double t, bool& failed) {
    const bool cut = last < 0 || film.sameShot(t, last) != last;
    if (cut && last >= 0) { dev.wait(); r.drop(view); view = {}; }
    if (!dev.begin(false)) { failed = true; return; }
    for (int i = cut ? last < 0 ? 40 : 24 : 0; i > 0; i--) draw(film.sameShot(t, t - (order.fine ? 0.5 : 0.0) / order.fps - std::min(i, 8) * (order.fine ? 0.5 : 1.0) / order.fps), {});          // the last of them move as the film does: the first one that counts has its motion blur, too
    last = t;
    // two steps for a frame: twice as much is known about every pixel, and what moves is blurred along its real way
    const bool wide = order.shutter > 180;
    if (order.fine) { draw(film.sameShot(t, t - 0.5 / order.fps), {}); if (wide) r.gather(sum, one, 1, true); }
    draw(t, {});
    r.gather(sum, one, 1, !(order.fine && wide));
    r.develop(sum, shown, 0, now);
    dev.end();
    effort = order.fine ? 2 : 1;
}

/** A step of the look ahead: one more picture of a frame somewhere in the film. The frame itself is thrown away. */
void FilmMaker::scout() {
    const int at = Forecast::place(ahead, scouts, ready, total);
    const double t = order.from + at / order.fps;
    if (sample == 0) {
        // what stays as it was before costs nothing in the film
        const uint64_t was = stillness(t - 1 / order.fps);
        if (was && was == stillness(t)) { guess.add(at, 0); ahead++; }
        else {
            if (!dev.begin(false)) return;
            for (int i = 0; i < 2; i++) draw(t, {});           // light and shadows of another place in the film; the first time also what is only loaded once
            dev.end();
            dev.wait();
            warm = true;
            scoutAt = clockNow();
        }
    }
    bool whole = false, failed = false;
    if (ahead < scouts && Forecast::place(ahead, scouts, ready, total) == at) sampleFrame(t, whole, failed);
    if (whole) {
        dev.wait();
        guess.add(at, clockNow() - scoutAt);
        ahead++;
        sample = 0;
    }
    if (ahead < scouts) return;
    // the film begins as if nothing had been looked at
    r.drop(view);
    view = {};
    sample = 0;
    effort = 0;
    warm = false;
    still = 0;
    spent = clockNow() - began;
}

bool FilmMaker::work(double budget) {
    const double until = clockNow() + budget;
    double rested = clockNow();
    while (!done) {
        if (looking()) {
            scout();
            if (!eng->error().empty()) { err = eng->error(); cancel(); break; }
            if (order.gentle) { std::this_thread::sleep_for(std::chrono::duration<double>(std::min(0.5, (clockNow() - rested) * 0.6))); rested = clockNow(); }
            if (clockNow() >= until) break;
            continue;
        }
        const double t = order.from + now / order.fps;
        if (sample == 0 && now < ready) { now++; there++; video->skip(); if (now >= total) finish(); if (clockNow() >= until) break; continue; }
        if (sample == 0) {
            const uint64_t was = std::exchange(still, order.live ? 0 : stillness(t));
            if (still && still == was) {                                                        // nothing has changed: the frame before is this one, too
                if (grain > 0) { if (!dev.begin(false)) { still = 0; return true; } r.develop(sum, shown, grain, now); dev.end(); }
                same++;
                keep();
                if (clockNow() >= until) break;
                continue;
            }
        }
        bool whole = false, failed = false;
        if (order.live) { liveFrame(t, failed); whole = !failed; } else sampleFrame(t, whole, failed);
        if (failed) { if (sample == 0) still = 0; return true; }
        if (order.gentle) { std::this_thread::sleep_for(std::chrono::duration<double>(std::min(0.5, (clockNow() - rested) * 0.6))); rested = clockNow(); }
        if (!eng->error().empty()) { err = eng->error(); cancel(); break; }
        if (whole) {
            made += effort;
            effort = 0;
            needed = std::max(1, sample);
            sample = 0;
            keep();
        }
        if (clockNow() >= until) break;
    }
    return !done;
}

/** The finished frame goes into the file. */
void FilmMaker::keep() {
    if (!dev.read(shown, px)) { err = "The picture cannot be read from the graphics card"; cancel(); return; }
    if (!video->frame(px.data())) { err = video->error; cancel(); return; }
    if (++now >= total) finish();
}

void FilmMaker::finish() {
    err = video->close();
    says = video->by;
    video.reset();
    done = true;
    if (!job.empty() && err.empty()) { std::error_code ec; fs::remove(fs::u8path(job), ec); }
}

double FilmMaker::seconds() const { return clockNow() - began; }
double FilmMaker::left() const {
    if (looking()) return 0;
    if (!guess.empty()) return guess.left(there, now, total, seconds() - spent);
    const double part = ((double)(now - there) + (double)sample / std::max(1, std::max(needed, sample + 1))) / std::max(1, total - there);
    return part > 0.001 ? seconds() / part * (1 - part) : 0;
}

}  // namespace vxe
