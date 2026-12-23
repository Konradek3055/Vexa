#include "film.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace vxe {
namespace film {

const char* const EASES[9] = {"smooth", "linear", "hold", "in", "out", "inout", "back", "bounce", "elastic"};

Ease easeOf(const std::string& name) {
    for (int i = 0; i < 9; i++) if (name == EASES[i]) return (Ease)i;
    return Ease::Smooth;
}

double ease(Ease e, double x) {
    x = std::clamp(x, 0.0, 1.0);
    const auto bounce = [](double t) {
        const double n = 7.5625, d = 2.75;
        if (t < 1 / d) return n * t * t;
        if (t < 2 / d) { t -= 1.5 / d; return n * t * t + 0.75; }
        if (t < 2.5 / d) { t -= 2.25 / d; return n * t * t + 0.9375; }
        t -= 2.625 / d;
        return n * t * t + 0.984375;
    };
    switch (e) {
        case Ease::Hold: return x >= 1 ? 1 : 0;
        case Ease::In: return x * x * x;
        case Ease::Out: return 1 - (1 - x) * (1 - x) * (1 - x);
        case Ease::InOut: return x < 0.5 ? 4 * x * x * x : 1 - std::pow(-2 * x + 2, 3) / 2;
        case Ease::Back: { const double c = 1.70158, y = x - 1; return 1 + (c + 1) * y * y * y + c * y * y; }
        case Ease::Bounce: return bounce(x);
        case Ease::Elastic: return x <= 0 ? 0 : x >= 1 ? 1 : std::pow(2, -10 * x) * std::sin((x * 10 - 0.75) * 2.0943951023931953) + 1;
        default: return x;
    }
}

namespace {

bool isColor(const std::string& s) {
    if (s.size() != 4 && s.size() != 5 && s.size() != 7 && s.size() != 9) return false;
    if (s[0] != '#') return false;
    for (size_t i = 1; i < s.size(); i++) if (!std::isxdigit((unsigned char)s[i])) return false;
    return true;
}
std::vector<double> colorOf(const std::string& s) {
    std::string h = s.substr(1);
    if (h.size() < 5) { std::string e; for (char c : h) { e += c; e += c; } h = e; }
    if (h.size() == 6) h += "ff";
    std::vector<double> v;
    for (size_t i = 0; i < 8; i += 2) v.push_back((double)std::stoi(h.substr(i, 2), nullptr, 16));
    return v;
}
bool finite(const std::vector<double>& v) { for (double x : v) if (!std::isfinite(x)) return false; return true; }

}  // namespace

Curve Curve::parse(const Json& keys) {
    Curve c;
    bool first = true;
    std::vector<std::pair<Key, std::string>> all;
    for (const Json& j : keys.items()) {
        const Json& v = j["v"];
        Key k;
        k.t = j["t"].num();
        if (!std::isfinite(k.t)) continue;
        Kind kind = Number;
        std::string text;
        if (v.isNum()) k.v = {v.num()};
        else if (v.isBool()) { kind = Bool; k.v = {v.boolean() ? 1.0 : 0.0}; }
        else if (v.isArr()) { kind = Vector; for (const Json& x : v.items()) k.v.push_back(x.num()); }
        else if (v.isStr() && isColor(v.str())) { kind = Color; k.v = colorOf(v.str()); }
        else if (v.isStr()) { kind = Text; text = v.str(); }
        else continue;
        if (!finite(k.v) || (kind == Vector && k.v.empty())) continue;
        if (first) c.kind = kind;
        // a key of another sort than the first one cannot be on the same way
        if (!first && (kind != c.kind || k.v.size() != all[0].first.v.size())) continue;
        first = false;
        k.ease = easeOf(j["ease"].str());
        for (auto [name, to] : {std::pair<const char*, std::vector<double>*>{"in", &k.in}, {"out", &k.out}})
            if (j[name].isArr() && j[name].size() == k.v.size()) { for (const Json& x : j[name].items()) to->push_back(x.num()); if (!finite(*to)) to->clear(); }
        all.push_back({k, text});
    }
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first.t < b.first.t; });
    for (auto& [k, t] : all) { c.keys.push_back(k); if (c.kind == Text) c.texts.push_back(t); }
    return c;
}

double Curve::slope(size_t i, size_t p, bool after) const {
    const Key& k = keys[i];
    const std::vector<double>& own = after ? k.out : k.in;
    if (p < own.size()) return own[p];
    if (i == 0 || i + 1 >= keys.size()) return 0;                       // begins and ends at rest
    const Key &a = keys[i - 1], &b = keys[i + 1];
    const double h0 = k.t - a.t, h1 = b.t - k.t;
    if (h0 <= 0 || h1 <= 0) return 0;
    const double d0 = (k.v[p] - a.v[p]) / h0, d1 = (b.v[p] - k.v[p]) / h1;
    if (d0 * d1 <= 0) return 0;                                         // a turning point is a turning point
    const double m = (d0 * h1 + d1 * h0) / (h0 + h1), most = 3 * std::min(std::fabs(d0), std::fabs(d1));
    return std::clamp(m, -most, most);
}

void Curve::at(double t, std::vector<double>& out) const {
    out.clear();
    if (keys.empty()) return;
    if (t <= keys.front().t || keys.size() == 1) { out = keys.front().v; return; }
    if (t >= keys.back().t) { out = keys.back().v; return; }
    const size_t i = (size_t)(std::upper_bound(keys.begin(), keys.end(), t, [](double x, const Key& k) { return x < k.t; }) - keys.begin()) - 1;
    const Key &a = keys[i], &b = keys[i + 1];
    const double h = b.t - a.t;
    out = a.v;
    if (h <= 0 || kind == Bool || kind == Text || a.ease == Ease::Hold) return;
    const double x = (t - a.t) / h;
    if (a.ease != Ease::Smooth) {
        const double k = ease(a.ease, x);
        for (size_t p = 0; p < out.size(); p++) out[p] = a.v[p] + (b.v[p] - a.v[p]) * k;
    } else {
        const double x2 = x * x, x3 = x2 * x;
        for (size_t p = 0; p < out.size(); p++)
            out[p] = (2 * x3 - 3 * x2 + 1) * a.v[p] + (x3 - 2 * x2 + x) * h * slope(i, p, true) + (3 * x2 - 2 * x3) * b.v[p] + (x3 - x2) * h * slope(i + 1, p, false);
    }
}

Json Curve::json(double t) const {
    if (keys.empty()) return Json();
    if (kind == Text) {
        size_t i = 0;
        while (i + 1 < keys.size() && keys[i + 1].t <= t) i++;
        return texts[i];
    }
    std::vector<double> v;
    at(t, v);
    const auto round = [](double x) { return std::round(x * 100000) / 100000; };
    if (kind == Bool) return v[0] >= 0.5;
    if (kind == Number) return round(v[0]);
    if (kind == Color) {
        char b[16];
        int c[4];
        for (int i = 0; i < 4; i++) c[i] = (int)std::lround(std::clamp(v[(size_t)i], 0.0, 255.0));
        if (c[3] == 255) snprintf(b, sizeof b, "#%02x%02x%02x", c[0], c[1], c[2]); else snprintf(b, sizeof b, "#%02x%02x%02x%02x", c[0], c[1], c[2], c[3]);
        return std::string(b);
    }
    Json a = Json::array();
    for (double x : v) a.push(round(x));
    return a;
}

Film Film::parse(const Json& j) {
    Film f;
    f.scene = j["scene"].str();
    f.fps = std::clamp(j["fps"].num(30), 1.0, 240.0);
    f.length = std::clamp(j["length"].num(8), 0.05, 36000.0);
    f.width = (int)std::clamp(j["size"][0].num(1920), 16.0, 16384.0);
    f.height = (int)std::clamp(j["size"][1].num(1080), 16.0, 16384.0);
    f.samples = (int)std::clamp(j["samples"].num(16), 1.0, 1024.0);
    f.shutter = std::clamp(j["shutter"].num(180), 0.0, 360.0);
    int index = 0;
    for (const Json& t : j["tracks"].items()) {
        Track k;
        k.index = index++;
        const char* bars = "clips";
        if (t.has("object")) { k.kind = Track::Object; k.object = (int)t["object"].num(); }
        else if (t.has("camera")) { k.kind = Track::Camera; k.name = t["camera"].str(); k.lookAt = (int)t["look_at"].num(0); }
        else if (t.has("cuts")) { k.kind = Track::Cuts; bars = "cuts"; }
        else if (t.has("sounds")) { k.kind = Track::Sounds; bars = "sounds"; }
        else if (t.has("texts")) { k.kind = Track::Texts; bars = "texts"; }
        else if (t.has("world")) k.kind = Track::World;
        else continue;
        k.mute = t["mute"].boolean(false);
        for (const auto& [n, keys] : t["curves"].fields()) if (Curve c = Curve::parse(keys); !c.keys.empty()) k.curves[n] = std::move(c);
        for (const Json& b : t[bars].items()) {
            Bar x;
            x.t = b["t"].num();
            x.len = std::max(0.0, b["len"].num(k.kind == Track::Cuts ? 0 : 1));
            x.what = b[k.kind == Track::Cuts ? "camera" : k.kind == Track::Sounds ? "file" : k.kind == Track::Texts ? "text" : "clip"].str();
            x.json = b;
            if (std::isfinite(x.t) && std::isfinite(x.len)) k.bars.push_back(std::move(x));
        }
        std::stable_sort(k.bars.begin(), k.bars.end(), [](const Bar& a, const Bar& b) { return a.t < b.t; });
        f.tracks.push_back(std::move(k));
    }
    return f;
}

int Film::frames() const { return std::max(1, (int)std::llround(length * fps)); }

double Film::sameShot(double from, double to) const {
    for (const Track& k : tracks) if (k.kind == Track::Cuts && !k.mute) for (const Bar& b : k.bars) {
        const bool after = from >= b.t - 1e-6;
        if (after && to < b.t) to = b.t;
        if (!after && to >= b.t - 1e-5) to = b.t - 1e-5;
    }
    return to;
}

const Track* Film::camera(const std::string& name) const {
    for (const Track& t : tracks) if (t.kind == Track::Camera && t.name == name) return &t;
    return nullptr;
}

std::string Film::cameraAt(double t) const {
    std::string first, now;
    for (const Track& k : tracks) {
        if (k.kind == Track::Camera && first.empty()) first = k.name;
        if (k.kind == Track::Cuts && !k.mute) for (const Bar& b : k.bars) if ((b.t <= t + 1e-6 || now.empty()) && camera(b.what)) now = b.what;
    }
    return now.empty() ? first : now;
}

Shot Film::shot(const std::string& name, double t, const std::function<bool(int, V3&)>& where) const {
    Shot s;
    const Track* k = camera(name);
    if (!k) return s;
    s.any = true;
    std::vector<double> v;
    const auto get = [&](const char* n) { const auto it = k->curves.find(n); if (it == k->curves.end()) return false; it->second.at(t, v); return true; };
    if (get("pos") && v.size() == 3) s.pos = V3((float)v[0], (float)v[1], (float)v[2]);
    if (get("rot") && v.size() == 3) s.rot = V3((float)v[0], (float)v[1], (float)v[2]);
    if (get("fov") && v.size() == 1) s.fov = (float)std::clamp(v[0], 1.0, 170.0);
    if (get("focus") && v.size() == 1) s.focus = (float)std::max(0.0, v[0]);
    if (get("blur") && v.size() == 1) s.blur = (float)std::clamp(v[0], 0.0, 100.0);
    V3 at;
    if (k->lookAt && where && where(k->lookAt, at) && (at - s.pos).len() > 1e-4f) {
        const float roll = s.rot.z;
        s.rot = lookRotation(at - s.pos);
        s.rot.z = roll;
        if (!k->curves.count("focus")) s.focus = (at - s.pos).len();      // what it looks at is sharp
    }
    return s;
}

Shot Film::shot(double t, const std::function<bool(int, V3&)>& where) const {
    const std::string now = cameraAt(t);
    Shot s = shot(now, t, where);
    if (!s.any) return s;
    // a cut may take its time: then the camera travels from the one before
    for (const Track& k : tracks) if (k.kind == Track::Cuts && !k.mute) for (size_t i = 1; i < k.bars.size(); i++) {
        const Bar& b = k.bars[i];
        const double blend = b.json["blend"].num(0);
        if (blend <= 0 || t < b.t || t >= b.t + blend || b.what != now) continue;
        const Shot a = shot(k.bars[i - 1].what, t, where);
        if (!a.any) continue;
        const float x = (float)ease(Ease::InOut, (t - b.t) / blend);
        const V3 r = nearTurn(s.rot, a.rot);
        s.pos = a.pos + (s.pos - a.pos) * x;
        s.rot = a.rot + (r - a.rot) * x;
        s.fov = a.fov + (s.fov - a.fov) * x;
        s.focus = a.focus + (s.focus - a.focus) * x;
        s.blur = a.blur + (s.blur - a.blur) * x;
    }
    return s;
}

// ---------------------------------------------------------------- changes

Json make(const std::string& scene) {
    Json f = Json::object(), size = Json::array();
    size.push(1920); size.push(1080);
    f.set("scene", scene);
    f.set("fps", 30);
    f.set("length", 8);
    f.set("size", size);
    f.set("samples", 16);
    f.set("shutter", 180);
    f.set("tracks", Json::array());
    return f;
}

namespace {
Json& tracksOf(Json& film) { Json& t = film.ref("tracks"); if (!t.isArr()) t = Json::array(); return t; }
Json& added(Json& film, Json track) { Json& t = tracksOf(film); t.push(std::move(track)); return t.items().back(); }
}  // namespace

Json* findObjectTrack(Json& film, int object) {
    for (Json& t : tracksOf(film).items()) if (t.has("object") && (int)t["object"].num() == object) return &t;
    return nullptr;
}
Json& objectTrack(Json& film, int object) {
    if (Json* t = findObjectTrack(film, object)) return *t;
    Json n = Json::object();
    n.set("object", object);
    n.set("curves", Json::object());
    return added(film, n);
}
Json& cameraTrack(Json& film, const std::string& name) {
    for (Json& t : tracksOf(film).items()) if (t["camera"].isStr() && t["camera"].str() == name) return t;
    Json n = Json::object();
    n.set("camera", name);
    n.set("curves", Json::object());
    return added(film, n);
}
Json& barTrack(Json& film, const char* bars) {
    for (Json& t : tracksOf(film).items()) if (t.has(bars) && !t.has("object")) return t;
    Json n = Json::object();
    n.set(bars, Json::array());
    return added(film, n);
}
Json& worldTrack(Json& film) {
    for (Json& t : tracksOf(film).items()) if (t.has("world")) return t;
    Json n = Json::object();
    n.set("world", true);
    n.set("curves", Json::object());
    return added(film, n);
}

V3 nearTurn(V3 r, V3 before) {
    const auto near = [](float a, float b) { return a + 360 * std::round((b - a) / 360); };
    const auto best = [&](V3 x) { return V3(near(x.x, before.x), near(x.y, before.y), near(x.z, before.z)); };
    // the same turn can be written in two ways
    const V3 a = best(r), b = best(V3(180 - r.x, r.y + 180, r.z + 180));
    const auto far = [&](V3 x) { return std::fabs(x.x - before.x) + std::fabs(x.y - before.y) + std::fabs(x.z - before.z); };
    return far(b) + 0.01f < far(a) ? b : a;
}

V3 lookRotation(V3 d) {
    d = d.norm();
    return V3(-std::asin(std::clamp(d.y, -1.0f, 1.0f)) * 57.2957795f, std::atan2(d.x, d.z) * 57.2957795f, 0);
}

void setKey(Json& track, const std::string& prop, double t, const Json& value, const std::string& easing) {
    Json& all = track.ref("curves");
    if (!all.isObj()) all = Json::object();
    Json& keys = all.ref(prop);
    if (!keys.isArr()) keys = Json::array();
    t = std::max(0.0, std::round(t * 100000) / 100000);
    Json v = value;
    if (prop == "rot" && v.isArr() && v.size() == 3) {
        const Json* before = nullptr;
        for (const Json& k : keys.items()) if (k["t"].num() < t - 1e-6 && k["v"].size() == 3) before = &k;
        if (before) {
            const auto vec = [](const Json& a) { return V3((float)a[0].num(), (float)a[1].num(), (float)a[2].num()); };
            const V3 r = vec(v), n = nearTurn(r, vec((*before)["v"]));
            if ((n - r).len() > 0.01f) { v = Json::array(); for (float x : {n.x, n.y, n.z}) v.push(std::round((double)x * 1000) / 1000); }
        }
    }
    size_t at = 0;
    for (; at < keys.size(); at++) {
        Json& k = keys.at(at);
        if (std::fabs(k["t"].num() - t) < 1e-3) { k.set("v", v); if (!easing.empty()) k.set("ease", easing); return; }
        if (k["t"].num() > t) break;
    }
    Json k = Json::object();
    k.set("t", t);
    k.set("v", v);
    if (!easing.empty() && easing != "smooth") k.set("ease", easing);
    keys.items().insert(keys.items().begin() + (long)at, k);
}

void removeKey(Json& track, const std::string& prop, double t) {
    if (!track["curves"].has(prop)) return;
    Json& keys = track.ref("curves").ref(prop);
    for (size_t i = 0; i < keys.size(); i++) if (std::fabs(keys[i]["t"].num() - t) < 1e-3) { keys.erase(i); break; }
    if (!keys.size()) track.ref("curves").remove(prop);
}

void thin(Json& keys, double error) {
    if (!keys.isArr() || keys.size() < 3) return;
    const Curve c = Curve::parse(keys);
    if (c.keys.size() != keys.size()) return;
    std::vector<char> keep(c.keys.size(), 0);
    keep.front() = keep.back() = 1;
    std::vector<std::pair<size_t, size_t>> todo = {{0, c.keys.size() - 1}};
    while (!todo.empty()) {
        const auto [a, b] = todo.back();
        todo.pop_back();
        double worst = error;
        size_t at = 0;
        for (size_t i = a + 1; i < b; i++) {
            const double x = (c.keys[i].t - c.keys[a].t) / (c.keys[b].t - c.keys[a].t);
            double d = 0;
            for (size_t p = 0; p < c.parts(); p++) d = std::max(d, std::fabs(c.keys[a].v[p] + (c.keys[b].v[p] - c.keys[a].v[p]) * x - c.keys[i].v[p]));
            if (d > worst) { worst = d; at = i; }
        }
        if (at) { keep[at] = 1; todo.push_back({a, at}); todo.push_back({at, b}); }
    }
    Json out = Json::array();
    for (size_t i = 0; i < keep.size(); i++) if (keep[i]) { Json k = keys[i]; k.set("ease", "linear"); out.push(k); }
    keys = out;
}

}  // namespace film
}  // namespace vxe
