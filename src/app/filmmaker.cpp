#include "filmmaker.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>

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

Quality filmQuality(int level, const gpu::Caps& caps) {
    Quality q = Quality::of(std::clamp(level, 0, caps.rayQuery ? 3 : 2));
    q.scale = 1;
    q.lodPixels = 0;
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
            if (auto bytes = file(b.what)) voices[cues[c].i] = mix.play(bytes, (float)b.json["volume"].num(1), (float)b.json["pan"].num(0), 1, b.json["loop"].boolean(false), true);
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
    r.setQuality(filmQuality(order.level, dev.caps()));
    r.exact = true;
    VideoOptions v;
    v.width = order.width; v.height = order.height; v.fps = order.fps; v.quality = order.quality; v.rate = audio::RATE;
    if (order.sound) v.sound = filmSound(film, [&](const std::string& n) { std::vector<uint8_t> b; return eng->readAsset(n, b) ? std::make_shared<const std::vector<uint8_t>>(std::move(b)) : nullptr; }, order.from, order.to);
    video = openVideo(order.out, std::move(v), err);
    if (!video) { done = true; return; }
    using namespace gpu;
    one = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: one of many"});
    sum = dev.texture({order.width, order.height, r.phone ? Format::RGBA16F : Format::RGBA32F, 1, 1, SAMPLED | TARGET, false, "film: gathered"});
    shown = dev.texture({order.width, order.height, Format::RGBA8, 1, 1, SAMPLED | TARGET, false, "film: frame"});
    began = clockNow();
}

FilmMaker::~FilmMaker() { if (!done) cancel(); drop(); }

void FilmMaker::drop() {
    dev.wait();
    r.drop(view);
    r.drop(assets);
    for (gpu::Texture** t : {&one, &sum, &shown}) if (*t) { dev.destroy(*t); *t = nullptr; }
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
    throughLens(fd, eng->filmShot(), s, order.width, order.height);
    grain = fd.grain;
    fd.grain = 0;                       // the grain of film belongs to the frame, not to the pictures it is made of
    r.draw(view, assets, fd, eng->meshes(), eng->textures(), one);
}

bool FilmMaker::work(double budget) {
    const double until = clockNow() + budget;
    while (!done) {
        if (!dev.begin()) return true;
        const double t = order.from + now / order.fps;
        if (now == 0 && sample == 0) for (int i = 0; i < 3; i++) draw(t, {});                  // sky, light and reflections from the first picture on
        draw(t, filmSample(sample, order.samples));
        r.gather(sum, one, 1, sample == 0);
        const bool whole = ++sample >= order.samples;
        if (whole) r.develop(sum, shown, grain, now);
        dev.end();
        if (!eng->error().empty()) { err = eng->error(); cancel(); break; }
        if (whole) {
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
    const double part = ((double)now + (double)sample / std::max(1, order.samples)) / std::max(1, total);
    return part > 0.001 ? seconds() / part * (1 - part) : 0;
}

}  // namespace vxe
