// Engine: scene, physics, camera, input, 2D drawing and the bindings to the VX language.
#include "engine.h"
#include "navigation.h"
#include "preload.h"
#include "bind.h"

#include <thread>
#include <set>
#include <deque>
#include <condition_variable>
#include <map>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <cstring>
#include <functional>
#include <unordered_set>

#include "../app/visual.h"
#include "../render/font_atlas.h"

namespace vxe {

// Standard library of the engine written in VX (like the modules of Unity/Unreal): behaviours, vectors, timers, animations.
static const char* PRELUDE = R"VX(
import math

class Behaviour:
    def start(self):
        pass
    def update(self, dt):
        pass


# Vec3 is native (core of the VX language, C++)

_timers = []
_tweens = []
_drawers = []            # libraries that draw, before draw() of the game
_frames = []

def every_frame(fn):
    """fn(dt) in every frame, before update(). A method of a behaviour goes with its object"""
    _frames.append(fn)
    return fn

def every_draw(fn):
    """fn() in every frame, before draw(). A method of a behaviour goes with its object"""
    _drawers.append(fn)
    return fn

def not_every(fn):
    """Ends every_frame() or every_draw()"""
    for l in (_frames, _drawers):
        if fn in l: l.remove(fn)

def _gone(f):
    e = getattr(getattr(f, "__self__", None), "entity", None)
    return e is not None and not e.exists()

def _engine_draw():
    for f in list(_drawers):
        if _gone(f): _drawers.remove(f)
        else: f()

def _engine_frame(dt):
    for f in list(_frames):
        if _gone(f): _frames.remove(f)
        else: f(dt)

def after(seconds, fn):
    t = [time() + seconds, 0, fn, True]
    _timers.append(t)
    return t

def every(seconds, fn):
    t = [time() + seconds, seconds, fn, True]
    _timers.append(t)
    return t

def cancel(t):
    t[3] = False

def _ease(kind, t):
    if kind == "in": return t * t
    if kind == "out": return 1 - (1 - t) * (1 - t)
    if kind == "bounce":
        if t < 1 / 2.75: return 7.5625 * t * t
        if t < 2 / 2.75:
            t -= 1.5 / 2.75
            return 7.5625 * t * t + 0.75
        if t < 2.5 / 2.75:
            t -= 2.25 / 2.75
            return 7.5625 * t * t + 0.9375
        t -= 2.625 / 2.75
        return 7.5625 * t * t + 0.984375
    if kind == "elastic":
        if t == 0 or t == 1: return t
        return math.pow(2, -10 * t) * math.sin((t * 10 - 0.75) * (2 * math.pi / 3)) + 1
    if kind == "linear": return t
    return t * t * (3 - 2 * t)

def tween(obj, attr, to, duration=0.5, ease="smooth", done=None):
    _tweens.append([obj, attr, getattr(obj, attr), to, time(), max(0.001, duration), ease, done])

def _engine_tick():
    now = time()
    for t in list(_timers):
        if not t[3]:
            _timers.remove(t)
        elif now >= t[0]:
            t[2]()
            if t[1] > 0:
                t[0] = now + t[1]
            elif t in _timers:
                _timers.remove(t)
    for tw in list(_tweens):
        k = min(1, (now - tw[4]) / tw[5])
        setattr(tw[0], tw[1], tw[2] + (tw[3] - tw[2]) * _ease(tw[6], k))
        if k >= 1:
            _tweens.remove(tw)
            if tw[7]:
                tw[7]()
    if _waiting and scene_name() == _waiting[0]["scene"]:
        _put_back(_waiting.pop())
)VX"
R"VX(

# ---- saved games
def save_game(name, data):
    import json
    _save(name, json.dumps(_pack(data), separators=(",", ":")))

def load_game(name, default=None):
    import json
    text = _saved(name)
    if text is None: return default
    try:
        return _unpack(json.loads(text), {})
    except ValueError:
        print(f"load_game(): the save {name!r} is damaged")
        return default

def delete_game(name):
    _save(name, None)

class _No(Exception):
    pass

def _pack(v, inside=0):
    if v is None or isinstance(v, (bool, int, float, str)): return v
    if inside > 40: raise _No("it contains itself, or is nested too deeply")
    if isinstance(v, (list, tuple)): return [_pack(x, inside + 1) for x in v]
    if isinstance(v, (set, frozenset)): return {"_set": [_pack(x, inside + 1) for x in v]}
    if isinstance(v, dict):
        if all(isinstance(k, str) and not k.startswith("_") for k in v): return {k: _pack(x, inside + 1) for k, x in v.items()}
        return {"_dict": [[_pack(k, inside + 1), _pack(x, inside + 1)] for k, x in v.items()]}
    if isinstance(v, Vec3): return {"_vec": [v.x, v.y, v.z]}
    if isinstance(v, Entity): return {"_object": v._id}
    raise _No(f"{type(v).__name__} cannot be saved: use numbers, text, lists, dictionaries, Vec3 and objects of the scene")

def _unpack(v, objects):
    if isinstance(v, list): return [_unpack(x, objects) for x in v]
    if not isinstance(v, dict): return v
    if len(v) == 1:
        if "_vec" in v: return Vec3(*v["_vec"])
        if "_set" in v: return set(_hashable(_unpack(x, objects)) for x in v["_set"])
        if "_dict" in v: return {_hashable(_unpack(k, objects)): _unpack(x, objects) for k, x in v["_dict"]}
        if "_object" in v: return objects.get(v["_object"]) or _with_id(v["_object"])
    return {k: _unpack(x, objects) for k, x in v.items()}

def _hashable(v):
    return tuple(_hashable(x) for x in v) if isinstance(v, list) else v

_waiting = []
_OF_THE_ENGINE = ("on_ground", "in_water", "entity")

def _kept(o):
    r = {}
    for k, v in _fields(o).items():
        if k.startswith("_") or k in _OF_THE_ENGINE: continue
        try:
            r[k] = _pack(v)
        except _No:
            pass
    return r

def scene_state():
    objects = []
    for e in entities():
        f = _fields(e)
        if str(f.get("model", "")).startswith("piece "): continue            # what shatter() left lying about
        objects.append({"id": f["_id"], "fields": _kept(e), "scripts": [[type(s).__name__, _kept(s)] for s in f.get("_scripts") or []]})
    return {"scene": scene_name(), "objects": objects}

def restore_scene(state):
    if state["scene"] == scene_name():
        _put_back(state)
    else:
        _waiting[:] = [state]
        load_scene(state["scene"])

def _put_back(state):
    here = {e._id: e for e in entities()}
    objects = {}
    for s in state["objects"]:
        f = s["fields"]
        e = here.get(s["id"])
        if e is not None and all(getattr(e, k, None) == f.get(k) for k in ("shape", "model", "name")):
            del here[s["id"]]
        else:
            e = spawn(f.get("model") or f.get("shape", "cube"), body=f.get("body", "none"))
        objects[s["id"]] = e
    for e in here.values():
        e.destroy()
    for s in state["objects"]:
        e = objects[s["id"]]
        for k, v in s["fields"].items():
            setattr(e, k, _unpack(v, objects))
        have = _fields(e).get("_scripts") or []
        for i, (kind, f) in enumerate(s["scripts"]):
            if i < len(have) and type(have[i]).__name__ == kind:
                b = have[i]
            else:
                kind = _class(kind)
                if kind is None: continue
                b = kind.__new__(kind)
                e.add(b)
            for k, v in f.items():
                setattr(b, k, _unpack(v, objects))
)VX";

uint32_t packColor(Color c) {
    auto ch = [](float v) { return (uint32_t)std::lround(std::max(0.0f, std::min(1.0f, v)) * 255); };
    return ch(c.r) | (ch(c.g) << 8) | (ch(c.b) << 16) | (ch(c.a) << 24);
}

static Color unpack(uint32_t p) { return {(p & 255) / 255.0f, ((p >> 8) & 255) / 255.0f, ((p >> 16) & 255) / 255.0f, ((p >> 24) & 255) / 255.0f}; }

V3 Entity::halfExt() const {
    V3 h = (lmax - lmin) * 0.5f;
    return {std::fabs(h.x * scale.x), std::fabs(h.y * scale.y), std::fabs(h.z * scale.z)};
}
V3 Entity::center() const {
    V3 c = (lmin + lmax) * 0.5f;
    return pos + M4::rotate(rot).dir(c * scale);
}
// Bounds in the world: rotated box → the smallest axis-aligned box that contains it
static V3 worldHalf(const Entity& e) {
    V3 h = e.halfExt();
    if (e.rot.x == 0 && e.rot.y == 0 && e.rot.z == 0) return h;
    M4 r = M4::rotate(e.rot);
    return {std::fabs(r.m[0]) * h.x + std::fabs(r.m[4]) * h.y + std::fabs(r.m[8]) * h.z,
            std::fabs(r.m[1]) * h.x + std::fabs(r.m[5]) * h.y + std::fabs(r.m[9]) * h.z,
            std::fabs(r.m[2]) * h.x + std::fabs(r.m[6]) * h.y + std::fabs(r.m[10]) * h.z};
}
V3 Entity::aabbMin() const { return center() - worldHalf(*this); }
V3 Entity::aabbMax() const { return center() + worldHalf(*this); }

namespace {

/** The place and size of an object as a box, ball or capsule: for outlines in the editor and for rays. */
struct Shape {
    int kind;        // 0 OBB, 1 sphere, 2 capsule
    V3 c, ax[3], h;  // centre, axes, half extents
    float r = 0;     // radius (sphere, capsule)
    V3 p0, p1;       // segment of the capsule
};

Shape shapeOf(const Entity& e) {
    Shape s;
    s.kind = e.collider == 1 ? 1 : e.collider == 2 ? 2 : 0;
    s.c = e.center();
    M4 r = M4::rotate(e.rot);
    s.ax[0] = V3(r.m[0], r.m[1], r.m[2]); s.ax[1] = V3(r.m[4], r.m[5], r.m[6]); s.ax[2] = V3(r.m[8], r.m[9], r.m[10]);
    s.h = e.halfExt();
    if (s.kind == 1) s.r = std::max(s.h.x, std::max(s.h.y, s.h.z));
    if (s.kind == 2) {
        s.r = std::max(s.h.x, s.h.z);
        float half = std::max(0.0f, s.h.y - s.r);
        s.p0 = s.c - s.ax[1] * half; s.p1 = s.c + s.ax[1] * half;
    }
    return s;
}

}  // namespace

// ====================================================================== colours

static const std::unordered_map<std::string, uint32_t> NAMED = {
    {"white", 0xffffff}, {"black", 0x000000}, {"red", 0xe53935}, {"green", 0x43a047}, {"blue", 0x1e88e5}, {"yellow", 0xfdd835},
    {"orange", 0xfb8c00}, {"purple", 0x8e24aa}, {"pink", 0xec407a}, {"gray", 0x9e9e9e}, {"grey", 0x9e9e9e}, {"cyan", 0x00bcd4},
    {"brown", 0x795548}, {"lime", 0xc0ca33}, {"teal", 0x00897b}, {"navy", 0x1a237e}, {"gold", 0xffc107}, {"silver", 0xbdbdbd},
    {"sky", 0x87ceeb}, {"grass", 0x5d9e3a}, {"sand", 0xe6c98a}, {"water", 0x2b7bb9}, {"dark", 0x1b1f27}, {"light", 0xeceff1},
};

Color parseColor(VM& vm, Value v, Color def) {
    if (v.isNil()) return def;
    if (v.isObj() && v.o()->type == vx::OT::Str) {
        std::string s = ((ObjStr*)v.o())->s;
        if (!s.empty() && s[0] == '#') {
            std::string h = s.substr(1);
            if (h.size() == 3 || h.size() == 4) { std::string e; for (char c : h) { e += c; e += c; } h = e; }
            if (h.size() != 6 && h.size() != 8) vm.error("Bad color: " + s);
            unsigned long x = std::stoul(h, nullptr, 16);
            Color c;
            if (h.size() == 8) { c.r = ((x >> 24) & 255) / 255.0f; c.g = ((x >> 16) & 255) / 255.0f; c.b = ((x >> 8) & 255) / 255.0f; c.a = (x & 255) / 255.0f; }
            else { c.r = ((x >> 16) & 255) / 255.0f; c.g = ((x >> 8) & 255) / 255.0f; c.b = (x & 255) / 255.0f; }
            return c;
        }
        std::string low = s;
        for (auto& ch : low) ch = (char)std::tolower((unsigned char)ch);
        auto it = NAMED.find(low);
        if (it == NAMED.end()) vm.error("Unknown color '" + s + "' (use e.g. \"#ff8800\", \"red\" or (r, g, b))");
        uint32_t x = it->second;
        return {((x >> 16) & 255) / 255.0f, ((x >> 8) & 255) / 255.0f, (x & 255) / 255.0f, 1};
    }
    if (v.isObj() && v.o()->type == vx::OT::List) {
        auto& l = ((ObjList*)v.o())->v;
        if (l.size() < 3) vm.error("A color as a tuple: (r, g, b) or (r, g, b, a)");
        float c[4] = {1, 1, 1, 1};
        bool big = false;
        for (size_t i = 0; i < l.size() && i < 4; i++) { c[i] = (float)vm.numArg(l[i], "color"); if (i < 3 && c[i] > 1.0f) big = true; }
        if (big) { for (int i = 0; i < 3; i++) c[i] /= 255.0f; if (l.size() > 3 && c[3] > 1) c[3] /= 255.0f; }
        return {c[0], c[1], c[2], c[3]};
    }
    vm.error(std::string("Bad color (type ") + vm.typeName(v) + ")");
}

/** What can settle on things: its number in shaders/mesh.hlsl, 0 nothing. */
static int layerOf(const std::string& kind) {
    static const char* const KINDS[] = {"snow", "dust", "sand", "moss", "ash", "frost"};
    for (int i = 0; i < 6; i++) if (kind == KINDS[i]) return i + 1;
    return 0;
}
static uint32_t argColor(VM& vm, Value v, uint32_t def = 0xffffffff) { return v.isNil() ? def : packColor(parseColor(vm, v)); }

// ====================================================================== 2D drawing

static constexpr float SOLID_U = (font::ATLAS_W - 1.5f) / font::ATLAS_W, SOLID_V = (font::ATLAS_H - 1.5f) / font::ATLAS_H;

void Engine::use2DTex(int t) {
    if (fd.batches2d.empty() || fd.batches2d.back().tex != t) {
        if (!fd.batches2d.empty() && fd.batches2d.back().start == fd.tris2d.size()) fd.batches2d.back().tex = t;
        else fd.batches2d.push_back({t, (uint32_t)fd.tris2d.size(), 0});
    }
}

void Engine::sprite(int t, float x, float y, float w, float h, float rot, uint32_t c, float u0, float v0, float u1, float v1) {
    if (fd.tris2d.size() > 600000) return;
    use2DTex(t);
    float cx = x + w * 0.5f, cy = y + h * 0.5f, cs = std::cos(rot * 0.0174533f), sn = std::sin(rot * 0.0174533f);
    auto P = [&](float px, float py, float u, float v) {
        float dx = px - cx, dy = py - cy;
        return V2{cx + dx * cs - dy * sn, cy + dx * sn + dy * cs, u, v, c};
    };
    V2 a = P(x, y, u0, v0), b = P(x + w, y, u1, v0), d = P(x + w, y + h, u1, v1), e = P(x, y + h, u0, v1);
    fd.tris2d.insert(fd.tris2d.end(), {a, b, d, a, d, e});
}

/** Any polygon: hollows, and stars whose edges cross (what lies inside twice is outside). Turning always the same way, once round, it is a fan; otherwise it is cut into bands
    between the heights of its corners, and every band into quadrangles. */
void Engine::fillPoly(const std::vector<std::pair<float, float>>& v, uint32_t c) {
    const size_t n = v.size();
    double turns = 0;
    int left = 0, right = 0;
    for (size_t i = 0; i < n; i++) {
        const auto &p = v[i], &q = v[(i + 1) % n], &r = v[(i + 2) % n];
        const double ax = (double)q.first - p.first, ay = (double)q.second - p.second, bx = (double)r.first - q.first, by = (double)r.second - q.second, z = ax * by - ay * bx;
        turns += std::atan2(z, ax * bx + ay * by);
        left += z > 1e-9; right += z < -1e-9;
    }
    if ((!left || !right) && std::fabs(turns) < 7) { for (size_t i = 1; i + 1 < n; i++) tri(v[0].first, v[0].second, v[i].first, v[i].second, v[i + 1].first, v[i + 1].second, c); return; }
    std::vector<double> ys;
    for (const auto& p : v) ys.push_back(p.second);
    if (n <= 200) for (size_t i = 0; i < n; i++) for (size_t j = i + 2; j < n; j++) {
        const auto &p = v[i], &q = v[(i + 1) % n], &r = v[j], &s = v[(j + 1) % n];
        const double ax = (double)q.first - p.first, ay = (double)q.second - p.second, bx = (double)s.first - r.first, by = (double)s.second - r.second, d = ax * by - ay * bx;
        if (std::fabs(d) < 1e-12) continue;
        const double t = ((r.first - p.first) * by - (r.second - p.second) * bx) / d, u = ((r.first - p.first) * ay - (r.second - p.second) * ax) / d;
        if (t > 0 && t < 1 && u > 0 && u < 1) ys.push_back(p.second + ay * t);
    }
    std::sort(ys.begin(), ys.end());
    struct Cut { double mid, a, b; };
    std::vector<Cut> cuts;
    for (size_t k = 0; k + 1 < ys.size(); k++) {
        const double y0 = ys[k], y1 = ys[k + 1], m = (y0 + y1) / 2;
        if (y1 - y0 < 1e-6) continue;
        cuts.clear();
        for (size_t i = 0; i < n; i++) {
            const auto &p = v[i], &q = v[(i + 1) % n];
            if ((p.second > m) == (q.second > m)) continue;
            const auto at = [&](double y) { return p.first + ((double)q.first - p.first) * (y - p.second) / ((double)q.second - p.second); };
            cuts.push_back({at(m), at(y0), at(y1)});
        }
        std::sort(cuts.begin(), cuts.end(), [](const Cut& a, const Cut& b) { return a.mid < b.mid; });
        for (size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const float a0 = (float)cuts[i].a, a1 = (float)cuts[i].b, b0 = (float)cuts[i + 1].a, b1 = (float)cuts[i + 1].b;
            tri(a0, (float)y0, b0, (float)y0, b1, (float)y1, c);
            tri(a0, (float)y0, b1, (float)y1, a1, (float)y1, c);
        }
    }
}

void Engine::tri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c) {
    if (fd.tris2d.size() > 600000) return;
    use2DTex(-1);
    fd.tris2d.push_back({x1, y1, SOLID_U, SOLID_V, c});
    fd.tris2d.push_back({x2, y2, SOLID_U, SOLID_V, c});
    fd.tris2d.push_back({x3, y3, SOLID_U, SOLID_V, c});
}

void Engine::rect(float x, float y, float w, float h, uint32_t c) {
    tri(x, y, x + w, y, x + w, y + h, c);
    tri(x, y, x + w, y + h, x, y + h, c);
}

/** A rectangle with round corners (left top, right top, right bottom, left bottom), plain (tex -1) or with a picture; its edge is soft for one pixel of the screen. */
void Engine::rounded(int tex, float x, float y, float w, float h, const float r[4], uint32_t c, float u0, float v0, float u1, float v1) {
    if (!(w > 0) || !(h > 0) || !std::isfinite(x + y + w + h) || fd.tris2d.size() > 600000) return;
    use2DTex(tex);
    const float most = std::min(w, h) / 2, soft = std::min(most, fd.width > 0 ? 0.5f * (float)(fd.virtW / fd.width) : 0.5f);
    constexpr int STEPS = 10;
    V2 in[4 * (STEPS + 1)], out[4 * (STEPS + 1)];
    const auto at = [&](float px, float py, uint32_t color) {
        const float u = std::clamp((px - x) / w, 0.0f, 1.0f), v = std::clamp((py - y) / h, 0.0f, 1.0f);
        return tex < 0 ? V2{px, py, SOLID_U, SOLID_V, color} : V2{px, py, u0 + (u1 - u0) * u, v0 + (v1 - v0) * v, color};
    };
    int n = 0;
    for (int k = 0; k < 4; k++) {
        const float q = std::clamp(std::isfinite(r[k]) ? r[k] : 0.0f, 0.0f, most);
        const float mx = k == 1 || k == 2 ? x + w - q : x + q, my = k >= 2 ? y + h - q : y + q;
        for (int i = 0; i <= STEPS; i++, n++) {
            const float a = 3.14159265f * (1.0f + 0.5f * (float)k + 0.5f * (float)i / STEPS), cs = std::cos(a), sn = std::sin(a);
            // a corner that is not round keeps its point: both edges move by the same bit
            const float dx = q > 0 ? cs : (k == 1 || k == 2 ? 1.0f : -1.0f), dy = q > 0 ? sn : (k >= 2 ? 1.0f : -1.0f);
            in[n] = at(mx + cs * q - dx * soft, my + sn * q - dy * soft, c);
            out[n] = at(mx + cs * q + dx * soft, my + sn * q + dy * soft, c & 0x00ffffffu);
        }
    }
    const V2 mid = at(x + w / 2, y + h / 2, c);
    for (int i = 0; i < n; i++) {
        const int j = (i + 1) % n;
        fd.tris2d.insert(fd.tris2d.end(), {mid, in[i], in[j], in[i], out[i], out[j], in[i], out[j], in[j]});
    }
}

void Engine::circle(float x, float y, float r, uint32_t c, int seg) {
    for (int i = 0; i < seg; i++) {
        float a0 = 6.2831853f * i / seg, a1 = 6.2831853f * (i + 1) / seg;
        tri(x, y, x + std::cos(a0) * r, y + std::sin(a0) * r, x + std::cos(a1) * r, y + std::sin(a1) * r, c);
    }
}

void Engine::line(float x1, float y1, float x2, float y2, float w, uint32_t c) {
    float dx = x2 - x1, dy = y2 - y1, l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-6f) return;
    float nx = -dy / l * w * 0.5f, ny = dx / l * w * 0.5f;
    tri(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, c);
    tri(x1 + nx, y1 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny, c);
}

static uint32_t nextCp(const std::string& s, size_t& i) {
    unsigned char c = s[i];
    if (c < 0x80) { i++; return c; }
    int n = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4;
    uint32_t cp = c & (n == 2 ? 0x1F : n == 3 ? 0x0F : 0x07);
    for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 0x3F);
    i += n;
    return cp;
}

static const font::Glyph* glyphFor(uint32_t cp) {
    static std::unordered_map<uint32_t, const font::Glyph*> map;
    if (map.empty()) for (int i = 0; i < font::GLYPHS; i++) map[font::glyphs[i].cp] = &font::glyphs[i];
    auto it = map.find(cp);
    if (it != map.end()) return it->second;
    it = map.find('?');
    return it->second;
}

float Engine::textWidth(const std::string& s, float size) {
    float k = size / font::LINE_H, w = 0, best = 0;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCp(s, i);
        if (cp == '\n') { best = std::max(best, w); w = 0; continue; }
        w += glyphFor(cp)->adv * k;
    }
    return std::max(best, w);
}

float Engine::text(const std::string& s, float x, float y, float size, uint32_t c, int align) {
    use2DTex(-1);
    float k = size / font::LINE_H;
    float w = textWidth(s, size);
    float x0 = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
    float cx = x0, cy = y;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = nextCp(s, i);
        if (cp == '\n') { cx = x0; cy += size * 1.2f; continue; }
        const font::Glyph* g = glyphFor(cp);
        if (cp != ' ') {
            float gx = cx + g->xoff * k, gw = g->w * k, gh = g->h * k;
            float u0 = (float)g->x / font::ATLAS_W, v0 = (float)g->y / font::ATLAS_H;
            float u1 = (float)(g->x + g->w) / font::ATLAS_W, v1 = (float)(g->y + g->h) / font::ATLAS_H;
            if (fd.tris2d.size() < 600000) {
                fd.tris2d.push_back({gx, cy, u0, v0, c}); fd.tris2d.push_back({gx + gw, cy, u1, v0, c}); fd.tris2d.push_back({gx + gw, cy + gh, u1, v1, c});
                fd.tris2d.push_back({gx, cy, u0, v0, c}); fd.tris2d.push_back({gx + gw, cy + gh, u1, v1, c}); fd.tris2d.push_back({gx, cy + gh, u0, v1, c});
            }
        }
        cx += g->adv * k;
    }
    return w;
}

// ====================================================================== VX bindings


/** Files that a game asked for, read one after another by some threads. */
struct Engine::Ahead {
    Progress p;
    std::mutex m;
    std::condition_variable wake;
    std::deque<std::pair<std::string, AssetReader>> work;
    std::set<std::string> asked;
    std::vector<std::thread> t;
    bool stop = false;
    void more(std::vector<std::string> names, const AssetReader& read) {
        {
            const std::lock_guard<std::mutex> l(m);
            for (std::string& n : names) if (asked.insert(n).second) { work.push_back({std::move(n), read}); p.total++; }
        }
        const size_t want = std::clamp(std::thread::hardware_concurrency(), 2u, 9u) - 1;
        while (t.size() < want) t.emplace_back([this] {
            for (;;) {
                std::pair<std::string, AssetReader> w;
                {
                    std::unique_lock<std::mutex> l(m);
                    wake.wait(l, [&] { return stop || !work.empty(); });
                    if (stop) return;
                    w = std::move(work.front());
                    work.pop_front();
                }
                std::string e;
                const std::string x = assets::ext(w.first);
                try {
                    if (x == "glb" || x == "gltf" || x == "obj") p.keep(readModel(w.first, w.second, e));
                    else if (x == "png" || x == "jpg" || x == "jpeg" || x == "tga" || x == "bmp") { TextureData d; if (assets::readImage(w.first, w.second, d, e)) p.keep(d.rgba); }
                } catch (const std::exception&) {}                              // who needs it asks again and says what is wrong
                p.done++;
            }
        });
        wake.notify_all();
    }
    ~Ahead() { { const std::lock_guard<std::mutex> l(m); stop = true; } wake.notify_all(); for (std::thread& x : t) x.join(); }
};

void Engine::bind() {
    VM& vm = *vmp;
    auto def = [&](const char* n, vx::NativeFn f) { vm.defineNative(n, std::move(f)); };

    // ---- class Entity (scene objects)
    entityClass = vm.alloc<vx::ObjClass>(vm.str("Entity"));
    vm.roots.push_back(Value::obj(entityClass));
    auto method = [&](const char* n, vx::NativeFn f) { entityClass->methods[vm.str(n)] = Value::obj(vm.alloc<vx::ObjNative>(n, std::move(f))); };
    method("destroy", [](VM& vm, int, Value* a, const KwArgs*) { ent(vm, a[0])->dead = true; return Value::nil(); });
    method("look_at", [](VM& vm, int argc, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        V3 t;
        if (argc >= 2 && a[1].isObj() && a[1].o()->type == vx::OT::Inst) { Entity* o = ent(vm, a[1]); t = V3((float)fieldNum(vm, o->inst, "x", 0), (float)fieldNum(vm, o->inst, "y", 0), (float)fieldNum(vm, o->inst, "z", 0)); }
        else t = V3((float)vm.numArg(a[1], "look_at"), (float)vm.numArg(a[2], "look_at"), (float)vm.numArg(a[3], "look_at"));
        V3 p((float)fieldNum(vm, e->inst, "x", 0), (float)fieldNum(vm, e->inst, "y", 0), (float)fieldNum(vm, e->inst, "z", 0));
        V3 d = t - p;
        e->inst->fields[vm.str("ry")] = Value::num(std::atan2(d.x, d.z) * 57.29578);
        e->inst->fields[vm.str("rx")] = Value::num(-std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) * 57.29578);
        return Value::nil();
    });
    method("forward", [](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        double ry = fieldNum(vm, e->inst, "ry", 0) * 0.0174533, rx = fieldNum(vm, e->inst, "rx", 0) * 0.0174533;
        return tuple(vm, {std::sin(ry) * std::cos(rx), -std::sin(rx), std::cos(ry) * std::cos(rx)});
    });
    method("right", [](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        double ry = fieldNum(vm, e->inst, "ry", 0) * 0.0174533;
        return tuple(vm, {std::cos(ry), 0, -std::sin(ry)});
    });
    method("distance", [](VM& vm, int argc, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        double x = fieldNum(vm, e->inst, "x", 0), y = fieldNum(vm, e->inst, "y", 0), z = fieldNum(vm, e->inst, "z", 0);
        double ox, oy, oz;
        if (argc >= 2 && a[1].isObj() && a[1].o()->type == vx::OT::Inst) { Entity* o = ent(vm, a[1]); ox = fieldNum(vm, o->inst, "x", 0); oy = fieldNum(vm, o->inst, "y", 0); oz = fieldNum(vm, o->inst, "z", 0); }
        else { ox = vm.numArg(a[1], "distance"); oy = vm.numArg(a[2], "distance"); oz = argc > 3 ? vm.numArg(a[3], "distance") : 0; }
        return Value::num(std::sqrt((x - ox) * (x - ox) + (y - oy) * (y - oy) + (z - oz) * (z - oz)));
    });
    method("touching", [](VM& vm, int argc, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        if (argc < 2) {
            ObjList* l = vm.list();
            for (Entity* c : e->contacts) if (!c->dead) l->v.push_back(Value::obj(c->inst));
            return Value::obj(l);
        }
        Entity* o = ent(vm, a[1]);
        for (Entity* c : e->contacts) if (c == o) return Value::boolean(true);
        // without physics: plain overlap of boxes
        V3 a0 = e->aabbMin(), a1 = e->aabbMax(), b0 = o->aabbMin(), b1 = o->aabbMax();
        return Value::boolean(a0.x <= b1.x && a1.x >= b0.x && a0.y <= b1.y && a1.y >= b0.y && a0.z <= b1.z && a1.z >= b0.z);
    });
    method("push", [](VM& vm, int argc, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        auto& f = e->inst->fields;
        auto add = [&](const char* k, int i) { if (i < argc) { auto key = vm.str(k); double v = fieldNum(vm, e->inst, k, 0); f[key] = Value::num(v + vm.numArg(a[i], "push")); } };
        add("vx", 1); add("vy", 2); add("vz", 3);
        return Value::nil();
    });
    // pushes that depend on the mass; `at` is a point in the world
    auto vec3 = [](VM& vm, int argc, Value* a, const char* f) { V3 v; for (int i = 1; i <= 3 && i < argc; i++) (i == 1 ? v.x : i == 2 ? v.y : v.z) = (float)vm.numArg(a[i], f); return v; };
    method("impulse", [vec3](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        e->impulse += vec3(vm, argc, a, "impulse");
        Value at = kw(k, "at");
        if (!at.isNil()) { e->impulsePos = point(vm, at, "impulse"); e->impulseAt = true; }
        return Value::nil();
    });
    method("force", [vec3](VM& vm, int argc, Value* a, const KwArgs*) { ent(vm, a[0])->force += vec3(vm, argc, a, "force"); return Value::nil(); });
    method("twist", [vec3](VM& vm, int argc, Value* a, const KwArgs*) { ent(vm, a[0])->twist += vec3(vm, argc, a, "twist"); return Value::nil(); });
    method("car", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        Value w = argOrKw(argc, a, 1, k, "wheels");
        if (!w.isObj() || w.o()->type != vx::OT::List || ((ObjList*)w.o())->v.empty()) vm.error("car(wheels=[…]): the wheels are objects placed where they belong");
        CarSpec s;
        for (Value v : ((ObjList*)w.o())->v) s.wheels.push_back(ent(vm, v));
        if (s.wheels.size() > 32) vm.error("car(): at most 32 wheels");
        sync();
        for (Entity* q : s.wheels) q->wheel = true;
        auto f = [&](const char* n, float d, float lo, float hi) { return std::clamp((float)num(vm, 0, a, 9, k, n, d), lo, hi); };
        s.power = f("power", s.power, 0, 1000); s.top = f("top_speed", s.top, 0.1f, 1000); s.brakes = f("brakes", s.brakes, 0, 1000); s.steer = f("steer", s.steer, 0, 89);
        s.spring = f("spring", s.spring, 0.5f, 100); s.damping = f("damping", s.damping, 0, 5); s.travel = f("travel", s.travel, 0.02f, 5); s.grip = f("grip", s.grip, 0, 20);
        const Value dr = kw(k, "drive");
        const std::string d = dr.isNil() ? "rear" : vm.toStr(dr);
        s.front = d != "rear"; s.rear = d != "front";
        phys.car(e, s);
        return Value::nil();
    });
    method("drive", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        if (!phys.isCar(e)) vm.error("drive(): call car() for this object first");
        phys.drive(e, (float)num(vm, argc, a, 1, k, "throttle", 0), (float)num(vm, argc, a, 2, k, "steer", 0), (float)num(vm, argc, a, 3, k, "brake", 0));
        return Value::nil();
    });
    method("speed", [this](VM& vm, int, Value* a, const KwArgs*) { Entity* e = ent(vm, a[0]); return Value::num(phys.isCar(e) ? phys.carSpeed(e) : e->vel.len()); });
    // e.behaviour("Health"): the behaviour of that class on this object, or None
    method("behaviour", [](VM& vm, int argc, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        if (argc < 2) vm.error("behaviour(): needs the name of a class");
        const Value want = a[1];
        const std::string n = want.isObj() && want.o()->type == vx::OT::Str ? ((ObjStr*)want.o())->s : "";
        auto it = e->inst->fields.find(vm.str("_scripts"));
        if (it != e->inst->fields.end() && it->second.isObj() && it->second.o()->type == vx::OT::List)
            for (Value s : ((ObjList*)it->second.o())->v) if (s.isObj() && s.o()->type == vx::OT::Inst)
                for (const vx::ObjClass* c = ((ObjInst*)s.o())->cls; c; c = c->base) if (n.empty() ? want.isObj() && want.o() == c : c->name->s == n) return s;
        return Value::nil();
    });
    method("add", [](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        Value b = a[1];
        if (!b.isObj() || b.o()->type != vx::OT::Inst) vm.error("add(): expected an object of a (behaviour) class with a method update")
            ;
        ((ObjInst*)b.o())->fields[vm.str("entity")] = a[0];
        auto key = vm.str("_scripts");
        auto it = e->inst->fields.find(key);
        ObjList* l;
        if (it == e->inst->fields.end() || !it->second.isObj()) { l = vm.list(); e->inst->fields[key] = Value::obj(l); }
        else l = (ObjList*)it->second.o();
        l->v.push_back(b);
        auto* in = (ObjInst*)b.o();
        if (Value* st = in->cls->lookup(vm.str("start"))) vm.callValue(Value::obj(vm.alloc<vx::ObjBound>(b, *st)), 0, nullptr);
        return b;
    });

    // ---- skeletal animations (glTF models)
    method("play", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        sync(e);
        const ModelAsset* m = model(e->model);
        if (!m) vm.error("play(): the object has no model with animations (set e.model = \"file.glb\")");
        std::string name = argc > 1 ? vm.toStr(a[1]) : (m->clips.empty() ? "" : m->clips[0].name);
        int clip = -1;
        for (size_t i = 0; i < m->clips.size(); i++) if (m->clips[i].name == name) clip = (int)i;
        if (clip < 0) {
            // regardless of case, then by number
            std::string low = name;
            for (auto& c : low) c = (char)std::tolower((unsigned char)c);
            for (size_t i = 0; i < m->clips.size() && clip < 0; i++) {
                std::string n = m->clips[i].name;
                for (auto& c : n) c = (char)std::tolower((unsigned char)c);
                if (n == low) clip = (int)i;
            }
            if (clip < 0 && a[1].isNum() && a[1].n() >= 0 && a[1].n() < m->clips.size()) clip = (int)a[1].n();
        }
        if (clip < 0) {
            std::string list;
            for (auto& c : m->clips) list += (list.empty() ? "" : ", ") + c.name;
            vm.error("play(): the model has no animation '" + name + "' (it has: " + (list.empty() ? "none" : list) + ")");
        }
        Value restart = kw(k, "restart");
        bool loop = kw(k, "loop").isNil() ? true : vm.truthy(kw(k, "loop"));
        float speed = (float)num(vm, 0, a, 9, k, "speed", 1), fadeT = (float)num(vm, 0, a, 9, k, "fade", 0.25);
        if (e->anim.clip == clip && !vm.truthy(restart)) { e->anim.loop = loop; e->anim.speed = speed; return Value::nil(); }
        if (e->anim.clip >= 0 && fadeT > 0) { e->prevAnim = e->anim; e->fade = 0; e->fadeLen = fadeT; } else e->fadeLen = 0;
        e->anim = Entity::Track{clip, 0, speed, loop, 1};
        if (e->mind) e->mind->off = true;
        e->inst->fields[vm.str("anim")] = vm.strv(m->clips[clip].name);
        return Value::nil();
    });
    method("stop_anim", [](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        e->anim.clip = -1; e->fadeLen = 0;
        if (e->mind) e->mind->off = false;                               // the animator goes on
        e->inst->fields[vm.str("anim")] = Value::nil();
        return Value::nil();
    });
    const auto mind = [this](VM& vm, const Value& v, const char* f) -> AnimatorRun& {
        Entity* e = ent(vm, v);
        sync(e);
        if (!e->mind) vm.error(std::string(f) + "(): the object has no animator (set e.animator = \"name\")");
        return *e->mind;
    };
    method("anim_state", [mind](VM& vm, int, Value* a, const KwArgs*) { const AnimatorRun& m = mind(vm, a[0], "anim_state"); return vm.strv(m.a->states[(size_t)m.state].name); });
    method("anim_set", [mind](VM& vm, int argc, Value* a, const KwArgs*) {
        AnimatorRun& m = mind(vm, a[0], "anim_set");
        if (argc < 2) vm.error("anim_set() needs a name, and a value when it is not True");
        const std::string n = vm.toStr(a[1]);
        if (m.values.size() > 1000 && !m.values.count(n)) vm.error("anim_set(): too many values");
        const double x = argc < 3 ? 1 : a[2].isBool() ? (a[2].b() ? 1 : 0) : vm.numArg(a[2], "anim_set");
        m.values[n] = std::isfinite(x) ? (float)std::clamp(x, -1e9, 1e9) : 0;
        return Value::nil();
    });
    method("anim_get", [mind](VM& vm, int argc, Value* a, const KwArgs*) {
        const AnimatorRun& m = mind(vm, a[0], "anim_get");
        const auto v = m.values.find(argc > 1 ? vm.toStr(a[1]) : "");
        return Value::num(v == m.values.end() ? 0 : v->second);
    });
    method("anim_go", [mind](VM& vm, int argc, Value* a, const KwArgs* k) {
        AnimatorRun& m = mind(vm, a[0], "anim_go");
        const std::string n = argc > 1 ? vm.toStr(a[1]) : "";
        const int to = m.a->find(n);
        if (to < 0) vm.error("anim_go(): the animator has no state \"" + n + "\"");
        m.go(to, (float)std::clamp(num(vm, argc, a, 2, k, "fade", 0.2), 0.0, 30.0));
        return Value::nil();
    });
    method("animations", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        sync(e);
        ObjList* l = vm.list();
        if (const ModelAsset* m = model(e->model)) for (auto& c : m->clips) l->v.push_back(vm.strv(c.name));
        return Value::obj(l);
    });
    method("anim_time", [](VM& vm, int, Value* a, const KwArgs*) { return Value::num(ent(vm, a[0])->anim.time); });
    method("anim_done", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        const ModelAsset* m = model(e->model);
        if (!m || e->anim.clip < 0) return Value::boolean(true);
        return Value::boolean(!e->anim.loop && e->anim.time >= m->clips[e->anim.clip].duration);
    });
    method("bone", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        const ModelAsset* m = model(e->model);
        std::string n = vm.toStr(a[1]);
        if (!m || e->nodeWorld.size() != m->nodes.size()) {                 // asked before the first picture
            sync();
            m = model(e->model);
            if (m) animate(e, 0);
            if (!e->parent) e->world = M4::translate(e->pos) * M4::rotate(e->rot) * M4::scale(e->scale);
        }
        if (m) for (size_t i = 0; i < m->nodes.size() && i < e->nodeWorld.size(); i++)
            if (m->nodes[i].name == n) { V3 p = (e->world * e->nodeWorld[i]).point(V3()); return tuple(vm, {p.x, p.y, p.z}); }
        vm.error("bone(): there is no bone '" + n + "'");
    });
    method("bones", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        ObjList* l = vm.list();
        if (const ModelAsset* m = model(e->model)) for (auto& n : m->nodes) l->v.push_back(vm.strv(n.name));
        return Value::obj(l);
    });
    method("size", [this](VM& vm, int, Value* a, const KwArgs*) {
        Entity* e = ent(vm, a[0]);
        sync(e);
        V3 h = e->halfExt() * 2.0f;
        return tuple(vm, {h.x, h.y, h.z});
    });
    method("play_sound", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        Entity* e = ent(vm, a[0]);
        auto bytes = soundBytes(vm.toStr(argOrKw(argc, a, 1, k, "name")));
        if (!bytes) return Value::num(0);
        float vol = (float)num(vm, argc, a, 2, k, "volume", 1);
        const float pitch = (float)num(vm, 0, a, 9, k, "pitch", 1);
        int id = mix.play(bytes, 0, 0, pitch, vm.truthy(kw(k, "loop")), false);
        if (id) { positional.push_back({id, e, vol, (float)num(vm, 0, a, 9, k, "range", 25), pitch}); updatePositional(); }
        return Value::num(id);
    });

    bindWorld();
    defineCover();
    defineStream();
    bindFilm();
    bindWalk();
    bindSaves();
    bindShatter();
    bindLimbs();
    bindEffects();
    bindLiquids();
    // ---- making objects
    const vx::NativeFn spawn = [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        std::string shape = "cube";
        Value sv = argOrKw(argc, a, 0, k, "shape");
        if (sv.isObj() && sv.o()->type == vx::OT::Str) shape = ((ObjStr*)sv.o())->s;
        int mesh = -1;
        for (int i = 0; i < MESH_BUILTIN_COUNT; i++) if (shape == SHAPES[i]) mesh = i;
        // spawn("fox.glb") or spawn(model="fox.glb") – a 3D model instead of a shape
        std::string ex = assets::ext(shape);
        const bool isModel = ex == "glb" || ex == "gltf" || ex == "obj" || ex == "terrain";
        if (mesh < 0 && isModel) mesh = MESH_CUBE;
        // spawn("smoke", x, y, z): something that is not seen itself and gives off smoke, fire, sparks (effects.h)
        const bool gives = effectIndex(shape) >= 0, unseen = shape == "light" || shape == "effect" || gives;
        if (mesh < 0 && unseen) mesh = MESH_SPHERE;
        if (mesh < 0) vm.error("spawn(): unknown shape '" + shape + "' (cube, sphere, plane, cylinder, cone, pyramid, disc, torus, capsule, water, decal, light, or an effect: smoke, steam, fire, dust, burnout, sparks, embers, explosion, impact)");
        if (ents.size() >= 20000) vm.error("Too many objects in the scene (limit 20000)");
        auto e = std::make_unique<Entity>();
        e->order = ++made;
        e->mesh = mesh;
        ObjInst* in = vm.alloc<ObjInst>(entityClass);
        in->host = e.get();
        e->inst = in;
        auto& f = in->fields;
        f[vm.str("shape")] = vm.strv(unseen || isModel ? "cube" : shape);
        if (isModel) f[vm.str("model")] = vm.strv(shape);
        if (shape == "effect" || gives) { f[vm.str("effect")] = vm.strv(gives ? shape : "smoke"); f[vm.str("visible")] = Value::boolean(false); }
        if (shape == "light") { f[vm.str("light")] = vm.strv("point"); f[vm.str("visible")] = Value::boolean(false); }
        f[vm.str("x")] = Value::num(num(vm, argc, a, 1, k, "x", 0));
        f[vm.str("y")] = Value::num(num(vm, argc, a, 2, k, "y", 0));
        f[vm.str("z")] = Value::num(num(vm, argc, a, 3, k, "z", 0));
        for (const char* n : {"rx", "ry", "rz", "vx", "vy", "vz"}) f[vm.str(n)] = Value::num(0);
        double sx = 1, sy = 1, sz = 1;
        Value size = kw(k, "size");
        if (size.isNum()) sx = sy = sz = size.n();
        else if (size.isObj() && size.o()->type == vx::OT::List) {
            auto& l = ((ObjList*)size.o())->v;
            if (l.size() != 3) vm.error("size=(width, height, depth)");
            sx = vm.numArg(l[0], "size"); sy = vm.numArg(l[1], "size"); sz = vm.numArg(l[2], "size");
        }
        if (mesh == MESH_PLANE && !size.isObj() && !size.isNum()) { sx = sz = 10; }
        if (mesh == MESH_DECAL && !size.isObj()) sy = 0.5;
        if (mesh == MESH_WATER) { if (!size.isObj() && !size.isNum()) sx = sz = 200; sy = 1; }
        f[vm.str("sx")] = Value::num(sx); f[vm.str("sy")] = Value::num(sy); f[vm.str("sz")] = Value::num(sz);
        f[vm.str("color")] = kw(k, "color").isNil() ? vm.strv(mesh == MESH_WATER ? "#1c6a78" : "white") : kw(k, "color");
        if (!unseen) f[vm.str("visible")] = Value::boolean(true);
        f[vm.str("name")] = vm.strv("");
        f[vm.str("tag")] = vm.strv("");
        f[vm.str("_id")] = Value::num(nextRuntimeId++);
        f[vm.str("on_ground")] = Value::boolean(false);
        f[vm.str("in_water")] = Value::num(0);
        Value body = kw(k, "body");
        f[vm.str("body")] = body.isNil() ? (mesh == MESH_PLANE || ex == "terrain" ? vm.strv("static") : vm.strv("none")) : body;
        // the other named arguments → fields (name, tag, gravity, bounce, emissive...)
        if (k) for (auto& [kk, v] : *k) {
            const std::string& n = kk->s;
            if (n == "shape" || n == "x" || n == "y" || n == "z" || n == "size" || n == "color" || n == "body") continue;
            f[kk] = v;
        }
        if (Value m = kw(k, "material"); !m.isNil()) { const std::string n = vm.toStr(m); if (!project["materials"].has(n)) vm.error("spawn(): the project has no material '" + n + "'"); wear(e.get(), project["materials"][n]); }
        ents.push_back(std::move(e));
        return Value::obj(in);
    };
    def("spawn", spawn);
    // mark(hit, size=0.3, texture=…, color=…): a decal where a raycast met something, turned to the surface: holes of bullets, dirt, blood, paint. The oldest of more than 256 go
    def("mark", [this, spawn](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value hit = argOrKw(argc, a, 0, k, "hit");
        if (!hit.isObj() || hit.o()->type != vx::OT::Dict) vm.error("mark(): needs what raycast() gave");
        const auto part = [&](const char* n) { const Value* v = ((vx::ObjDict*)hit.o())->look(vm.strv(n)); if (!v || !v->isNum()) vm.error("mark(): needs what raycast() gave"); return finite(v->n()); };
        const double nx = part("nx"), ny = part("ny"), nz = part("nz"), size = std::clamp(finite(num(vm, argc, a, 1, k, "size", 0.3)), 0.001, 1000.0);
        KwArgs more;
        bool colored = false;
        if (k) for (auto& [n, v] : *k) if (n->s != "hit" && n->s != "size") { more.push_back({n, v}); colored |= n->s == "color" || n->s == "texture" || n->s == "material"; }
        Value at[4] = {vm.strv("decal"), Value::num(part("x")), Value::num(part("y")), Value::num(part("z"))};
        const Value made = spawn(vm, 4, at, &more);
        auto& f = ((ObjInst*)made.o())->fields;
        f[vm.str("sx")] = f[vm.str("sz")] = Value::num(size);
        f[vm.str("sy")] = Value::num(std::max(0.1, size * 0.5));
        f[vm.str("rx")] = Value::num(std::acos(std::clamp(ny, -1.0, 1.0)) * 57.29578);
        f[vm.str("ry")] = Value::num(std::atan2(nx, nz) * 57.29578);
        if (!colored) f[vm.str("color")] = vm.strv("#15120f");
        marks.push_back(ents.back()->order);
        if (marks.size() > 256) { for (auto& e : ents) if (e->order == marks.front()) e->dead = true; marks.pop_front(); }
        return made;
    });
    def("find", [this](VM& vm, int, Value* a, const KwArgs*) {
        for (auto& e : ents) {
            if (e->dead) continue;
            auto it = e->inst->fields.find(vm.str("name"));
            if (it != e->inst->fields.end() && vm.equal(it->second, a[0])) return Value::obj(e->inst);
        }
        return Value::nil();
    });
    def("with_tag", [this](VM& vm, int, Value* a, const KwArgs*) {
        ObjList* l = vm.list();
        for (auto& e : ents) {
            if (e->dead) continue;
            auto it = e->inst->fields.find(vm.str("tag"));
            if (it != e->inst->fields.end() && vm.equal(it->second, a[0])) l->v.push_back(Value::obj(e->inst));
        }
        return Value::obj(l);
    });
    def("entities", [this](VM& vm, int, Value*, const KwArgs*) {
        ObjList* l = vm.list();
        for (auto& e : ents) if (!e->dead) l->v.push_back(Value::obj(e->inst));
        return Value::obj(l);
    });
    def("clear_scene", [this](VM&, int, Value*, const KwArgs*) { for (auto& e : ents) e->dead = true; flat.clear(); follow = nullptr; return Value::nil(); });

    // ---- camera and world
    def("camera", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        scene3D = true;
        camPos = V3((float)num(vm, argc, a, 0, k, "x", camPos.x), (float)num(vm, argc, a, 1, k, "y", camPos.y), (float)num(vm, argc, a, 2, k, "z", camPos.z));
        camTarget = V3((float)num(vm, argc, a, 3, k, "tx", camTarget.x), (float)num(vm, argc, a, 4, k, "ty", camTarget.y), (float)num(vm, argc, a, 5, k, "tz", camTarget.z));
        fov = (float)num(vm, argc, a, 6, k, "fov", fov);
        camUp = V3(0, 1, 0);
        if (const Value u = kw(k, "up"); !u.isNil()) if (const auto& p = arg<ObjList>(u)->v; p.size() == 3) {             // a camera that leans, in an aircraft
            const V3 v((float)vm.numArg(p[0], "camera"), (float)vm.numArg(p[1], "camera"), (float)vm.numArg(p[2], "camera"));
            if (v.len() > 1e-4f) camUp = v.norm();
        }
        follow = nullptr;
        return Value::nil();
    });
    // camera_view(): where the camera is and looks: x, y, z, dir, right, up (lists of three), fov
    def("camera_view", [this](VM& vm, int, Value*, const KwArgs*) {
        const V3 f = (camTarget - camPos).norm(), r = f.cross(std::fabs(f.dot(camUp)) > 0.999f ? V3(0, 0, 1) : camUp).norm(), u = r.cross(f);
        vx::ObjDict* d = vm.dict();
        const auto list = [&](const V3& v) { ObjList* l = vm.list(); for (float x : {v.x, v.y, v.z}) l->v.push_back(Value::num(x)); return Value::obj(l); };
        const std::pair<const char*, float> parts[] = {{"x", camPos.x}, {"y", camPos.y}, {"z", camPos.z}, {"fov", fov}};
        for (auto& [n, v] : parts) d->set(vm.strv(n), Value::num(v));
        d->set(vm.strv("dir"), list(f)); d->set(vm.strv("right"), list(r)); d->set(vm.strv("up"), list(u));
        return Value::obj(d);
    });
    def("frame_number", [this](VM&, int, Value*, const KwArgs*) { return Value::num((double)frameNo); });
    def("camera_follow", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        scene3D = true;
        follow = a[0].isNil() ? nullptr : ent(vm, a[0]);
        followDist = (float)num(vm, argc, a, 1, k, "distance", 8);
        followHeight = (float)num(vm, argc, a, 2, k, "height", 4);
        followSmooth = (float)num(vm, argc, a, 3, k, "smooth", 6);
        Value rot = kw(k, "rotate");
        camFollowRot = rot.isNil() ? true : vm.truthy(rot);
        fov = (float)num(vm, 0, a, 9, k, "fov", fov);
        return Value::nil();
    });
    def("sun", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.sunDir = V3((float)num(vm, argc, a, 0, k, "dx", -0.4), (float)num(vm, argc, a, 1, k, "dy", -1), (float)num(vm, argc, a, 2, k, "dz", -0.3)).norm();
        Color c = parseColor(vm, argOrKw(argc, a, 3, k, "color"), {1, 0.97f, 0.9f});
        float p = (float)num(vm, argc, a, 4, k, "power", 1);
        fd.sunColor = {c.r * p, c.g * p, c.b * p, 1};
        return Value::nil();
    });
    def("ambient", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.ambient = parseColor(vm, argOrKw(argc, a, 0, k, "color")); return Value::nil(); });
    def("sky", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.skyTop = parseColor(vm, argOrKw(argc, a, 0, k, "top"));
        fd.skyBottom = parseColor(vm, argOrKw(argc, a, 1, k, "bottom"), fd.skyTop);
        fd.fogColor = fd.skyBottom;
        fd.realSky = false;
        fd.panorama = nullptr;
        return Value::nil();
    });
    // sky_picture("studio.hdr", turn=0, power=1, ground=0, size=40, sun=True): a photograph of all around (HDRI) is the sky, the light and what mirrors in things. ground: metres above
    // the ground at which it was taken; then what lies below is a real ground out to `size` metres
    def("sky_picture", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value n = argOrKw(argc, a, 0, k, "file");
        fd.panorama = n.isNil() ? nullptr : panoramaOf(vm.toStr(n));
        if (!fd.panorama) return Value::nil();
        fd.realSky = false;
        fd.skyTurn = (float)(finite(num(vm, argc, a, 1, k, "turn", 0)) * 0.0174532925);
        fd.skyPower = (float)std::clamp(finite(num(vm, argc, a, 2, k, "power", 1)), 0.0, 100.0);
        fd.skyGround = (float)std::clamp(finite(num(vm, argc, a, 3, k, "ground", 0)), 0.0, 1000.0);
        fd.skyGroundSize = (float)std::clamp(finite(num(vm, argc, a, 4, k, "size", 40)), 1.0, 10000.0);
        const Value own = argOrKw(argc, a, 5, k, "sun");
        if (own.isNil() || vm.truthy(own)) {
            const Panorama& p = *fd.panorama;
            const float s = std::sin(fd.skyTurn), c = std::cos(fd.skyTurn);
            if (p.sun.len() > 0.5f) fd.sunDir = V3(p.sun.x * c - p.sun.z * s, p.sun.y, p.sun.x * s + p.sun.z * c) * -1;
            const auto back = [&](int i) { return std::pow(std::max(0.0f, p.sunLight[i] * fd.skyPower / 3), 1 / 2.2f); };
            fd.sunColor = {back(0), back(1), back(2), 1};
        }
        return Value::nil();
    });
    // real_sky(clouds, dust): the sky of the earth for the place of the sun (see sun() and hour()), clouds with a body; the picture adapts to the light
    def("real_sky", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.realSky = true;
        fd.panorama = nullptr;
        fd.clouds = (float)std::clamp(num(vm, argc, a, 0, k, "clouds", 0.35), 0.0, 1.0);
        fd.dust = (float)std::clamp(num(vm, argc, a, 1, k, "dust", 1), 0.0, 20.0);
        if (fd.eye <= 0) fd.eye = 0.6f;
        return Value::nil();
    });
    // rain(strength, wet): drops, rings in puddles; wet(amount): the ground after it
    def("rain", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.rain = (float)std::clamp(num(vm, argc, a, 0, k, "strength", 0.6), 0.0, 1.0); fd.wet = (float)std::clamp(num(vm, argc, a, 1, k, "wet", fd.rain > 0 ? 0.8 : fd.wet), 0.0, 1.0); return Value::nil(); });
    def("wet", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.wet = (float)std::clamp(num(vm, argc, a, 0, k, "amount", 0.8), 0.0, 1.0); return Value::nil(); });
    // weathering("snow", 0.7, scale=1): what falls from the air lies on everything that faces up. snow, dust, sand, moss, ash, frost; none takes it away
    def("weathering", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const std::string kind = argc < 1 ? "snow" : a[0].isObj() && a[0].o()->type == vx::OT::Str ? ((ObjStr*)a[0].o())->s : "";
        fd.layer = layerOf(kind);
        if (!fd.layer && kind != "none") vm.error("weathering: snow, dust, sand, moss, ash, frost or none, not '" + kind + "'");
        fd.layerAmount = (float)std::clamp(num(vm, argc, a, 1, k, "amount", 0.6), 0.0, 1.0);
        fd.layerScale = (float)std::clamp(num(vm, argc, a, 2, k, "scale", 1), 0.05, 100.0);
        return Value::nil();
    });
    // auto_exposure(strength): 0 off, 1 dark and bright places look the same
    def("auto_exposure", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.eye = (float)std::clamp(num(vm, argc, a, 0, k, "strength", 0.6), 0.0, 1.0); return Value::nil(); });
    // hour(18.5): puts the sun where it stands at that time (6 rises, 12 highest, 18 sets)
    def("hour", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const double h = num(vm, argc, a, 0, k, "time", 12), top = num(vm, argc, a, 1, k, "highest", 60) * 0.017453292519943295;
        if (!std::isfinite(h) || !std::isfinite(top)) vm.fail("ValueError", "hour: 0 … 24");
        const double w = (h - 6) / 12 * 3.141592653589793;
        fd.sunDir = V3((float)-std::cos(w), (float)(-std::sin(w) * std::sin(top)), (float)(-std::sin(w) * std::cos(top))).norm();
        return Value::nil();
    });
    def("background", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.skyTop = fd.skyBottom = parseColor(vm, argOrKw(argc, a, 0, k, "color")); return Value::nil(); });
    def("fog", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if ((argc > 0 && (a[0].isNil() || (a[0].isBool() && !a[0].b()))) && !k) { fd.fogNear = 1e8f; fd.fogFar = 2e8f; return Value::nil(); }          // fog(None): none
        fd.fogColor = parseColor(vm, argOrKw(argc, a, 0, k, "color"), fd.skyBottom);
        fd.fogNear = (float)num(vm, argc, a, 1, k, "near", 30);
        fd.fogFar = (float)num(vm, argc, a, 2, k, "far", 120);
        return Value::nil();
    });
    def("shadows", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        shadowsOn = argc == 0 || vm.truthy(a[0]);
        shadowSize = (float)std::max(5.0, std::min(200.0, num(vm, argc, a, 1, k, "size", shadowSize)));
        return Value::nil();
    });
    def("exposure", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.exposure = (float)num(vm, argc, a, 0, k, "value", 1); return Value::nil(); });
    def("sun_disc", [this](VM& vm, int argc, Value* a, const KwArgs*) { fd.sunDisc = argc == 0 || vm.truthy(a[0]); return Value::nil(); });
    def("emit", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        V3 p((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "z", 0));
        int count = (int)std::max(1.0, std::min(500.0, num(vm, argc, a, 3, k, "count", 20)));
        Color c0 = parseColor(vm, kw(k, "color"), {1, 0.8f, 0.3f, 1});
        Color c1 = parseColor(vm, kw(k, "color2"), Color{c0.r, c0.g * 0.3f, c0.b * 0.2f, 0});
        float speed = (float)num(vm, 0, a, 9, k, "speed", 4), life = (float)num(vm, 0, a, 9, k, "life", 0.8);
        float size = (float)num(vm, 0, a, 9, k, "size", 0.25), grav = (float)num(vm, 0, a, 9, k, "gravity", 0.3);
        float spread = (float)num(vm, 0, a, 9, k, "spread", 1);
        V3 dir((float)num(vm, 0, a, 9, k, "dx", 0), (float)num(vm, 0, a, 9, k, "dy", 1), (float)num(vm, 0, a, 9, k, "dz", 0));
        static uint32_t seed = 12345;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0f; };
        for (int i = 0; i < count && parts.size() < 4000; i++) {
            V3 r(rnd() * 2 - 1, rnd() * 2 - 1, rnd() * 2 - 1);
            V3 v = (dir.norm() * (1 - spread) + r.norm() * spread).norm() * (speed * (0.5f + rnd()));
            float l = life * (0.6f + rnd() * 0.8f);
            parts.push_back({p, v, l, l, size, size * 0.2f, grav, 1.5f, c0, c1});
        }
        return Value::nil();
    });
    def("gravity", [this](VM& vm, int argc, Value* a, const KwArgs* k) { gravity = (float)num(vm, argc, a, 0, k, "g", 20); return Value::nil(); });
    auto hitDict = [](VM& vm, const RayHit& h) {
        vx::ObjDict* r = vm.dict();
        r->set(vm.strv("entity"), Value::obj(h.entity->inst));
        r->set(vm.strv("distance"), Value::num(h.distance));
        const std::pair<const char*, float> parts[] = {{"x", h.at.x}, {"y", h.at.y}, {"z", h.at.z}, {"nx", h.normal.x}, {"ny", h.normal.y}, {"nz", h.normal.z}};
        for (auto& [n, v] : parts) r->set(vm.strv(n), Value::num(v));
        return Value::obj(r);
    };
    // raycast(x, y, z, dx, dy, dz, max=100, ignore=None, radius=0): the first thing on the way; radius > 0 throws a ball
    def("raycast", [this, hitDict](VM& vm, int argc, Value* a, const KwArgs* k) {
        V3 o((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "z", 0));
        V3 d = V3((float)num(vm, argc, a, 3, k, "dx", 0), (float)num(vm, argc, a, 4, k, "dy", -1), (float)num(vm, argc, a, 5, k, "dz", 0)).norm();
        const float maxd = (float)num(vm, argc, a, 6, k, "max", 100), radius = (float)num(vm, 0, a, 9, k, "radius", 0);
        Value ignore = kw(k, "ignore");
        const Entity* skip = ignore.isObj() && ignore.o()->type == vx::OT::Inst ? (Entity*)((ObjInst*)ignore.o())->host : nullptr;
        sync();
        RayHit best;
        rayAll(o, d, maxd, radius, skip, best);
        return best.entity ? hitDict(vm, best) : Value::nil();
    });
    def("bodies_in", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        ObjList* l = vm.list();
        for (Entity* e : phys.inside(V3((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "z", 0)), (float)num(vm, argc, a, 3, k, "radius", 5))) l->v.push_back(Value::obj(e->inst));
        return Value::obj(l);
    });
    def("explode", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        sync();
        phys.explode(V3((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "z", 0)), (float)num(vm, argc, a, 3, k, "radius", 6), (float)num(vm, argc, a, 4, k, "speed", 12));
        for (auto& e : ents) if (e->kicked) { e->kicked = false; auto& f = e->inst->fields; f[vm.str("vx")] = Value::num(e->vel.x); f[vm.str("vy")] = Value::num(e->vel.y); f[vm.str("vz")] = Value::num(e->vel.z); }
        return Value::nil();
    });
    def("physics_stats", [this](VM& vm, int, Value*, const KwArgs*) {
        const Physics::Stats s = phys.stats();
        vx::ObjDict* r = vm.dict();
        const std::pair<const char*, double> parts[] = {{"bodies", s.bodies}, {"awake", s.awake}, {"joints", s.joints}, {"ms", (double)s.ms}};
        for (auto& [n, v] : parts) r->set(vm.strv(n), Value::num(v));
        return Value::obj(r);
    });

    // ---- 2D
    def("ground_look", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value n = argOrKw(argc, a, 0, k, "texture");
        fd.groundTex = n.isNil() ? -1 : textureIndex(vm.toStr(n), true);
        fd.groundSize = (float)std::clamp(finite(num(vm, argc, a, 1, k, "size", 3)), 0.2, 100.0);
        return Value::nil();
    });
    def("screen", [this](VM& vm, int argc, Value* a, const KwArgs* k) { virtW = (float)std::max(50.0, std::min(4000.0, num(vm, argc, a, 0, k, "width", 360))); return Value::nil(); });
    def("canvas", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value n = argOrKw(argc, a, 0, k, "name");
        drawOn(-1);
        if (n.isNil()) return Value::nil();
        const std::string name = vm.toStr(n);
        if (name.empty() || name.size() > 100) vm.error("canvas(name, width=512, height=512): a name of 1 to 100 letters");
        if (fd.canvases.size() >= 64) { bool known = texByName.count("canvas:" + name) > 0; if (!known) vm.error("There are 64 canvases already"); }
        const int i = canvasOf(name);
        Canvas& c = fd.canvases[(size_t)i];
        const int w = (int)std::clamp(num(vm, argc, a, 1, k, "width", 512), 16.0, 2048.0), h = (int)std::clamp(num(vm, argc, a, 2, k, "height", 512), 16.0, 2048.0);
        if (!c.now) { c.tris.clear(); c.batches.clear(); c.now = true; }
        c.w = (float)w; c.h = (float)h;
        if (TextureData& t = texList[(size_t)c.tex]; t.w != w || t.h != h) { t.w = w; t.h = h; t.version = nextVersion(); }
        drawOn(i);
        return vm.strv("canvas:" + name);
    });
    def("width", [this](VM&, int, Value*, const KwArgs*) { return Value::num(fd.virtW); });
    def("height", [this](VM&, int, Value*, const KwArgs*) { return Value::num(fd.virtH); });
    // round=12, or round=(left top, right top, right bottom, left bottom)
    static const auto corners = [](VM& vm, const KwArgs* k, float r[4]) {
        const Value v = kw(k, "round");
        if (v.isNil()) return false;
        if (v.isObj() && v.o()->type == vx::OT::List) {
            const auto& l = ((ObjList*)v.o())->v;
            if (l.size() != 4) vm.error("round: one number, or four of them: left top, right top, right bottom, left bottom");
            for (int i = 0; i < 4; i++) r[i] = (float)vm.numArg(l[(size_t)i], "round");
        } else for (int i = 0; i < 4; i++) r[i] = (float)vm.numArg(v, "round");
        return true;
    };
    def("rect", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (float r[4]; corners(vm, k, r)) {
            rounded(-1, (float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "w", 10), (float)num(vm, argc, a, 3, k, "h", 10), r,
                    argColor(vm, argOrKw(argc, a, 4, k, "color")));
            return Value::nil();
        }
        rect((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), (float)num(vm, argc, a, 2, k, "w", 10), (float)num(vm, argc, a, 3, k, "h", 10),
             argColor(vm, argOrKw(argc, a, 4, k, "color")));
        return Value::nil();
    });
    def("circle", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        float r = (float)num(vm, argc, a, 2, k, "r", 10);
        circle((float)num(vm, argc, a, 0, k, "x", 0), (float)num(vm, argc, a, 1, k, "y", 0), r, argColor(vm, argOrKw(argc, a, 3, k, "color")),
               std::max(16, std::min(72, (int)(r * 1.2f))));
        return Value::nil();
    });
    def("line", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        line((float)num(vm, argc, a, 0, k, "x1", 0), (float)num(vm, argc, a, 1, k, "y1", 0), (float)num(vm, argc, a, 2, k, "x2", 0), (float)num(vm, argc, a, 3, k, "y2", 0),
             (float)num(vm, argc, a, 5, k, "width", 2), argColor(vm, argOrKw(argc, a, 4, k, "color")));
        return Value::nil();
    });
    def("tri", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (argc < 6) vm.error("tri(x1, y1, x2, y2, x3, y3, color)");
        tri((float)vm.numArg(a[0], "tri"), (float)vm.numArg(a[1], "tri"), (float)vm.numArg(a[2], "tri"), (float)vm.numArg(a[3], "tri"),
            (float)vm.numArg(a[4], "tri"), (float)vm.numArg(a[5], "tri"), argColor(vm, argOrKw(argc, a, 6, k, "color")));
        return Value::nil();
    });
    def("poly", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        auto pts = arg<ObjList>(a[0])->v;
        uint32_t c = argColor(vm, argOrKw(argc, a, 1, k, "color"));
        auto P = [&](size_t i, float& x, float& y) { auto& p = ((ObjList*)pts[i].o())->v; x = (float)vm.numArg(p[0], "poly"); y = (float)vm.numArg(p[1], "poly"); };
        if (pts.size() < 3) return Value::nil();
        std::vector<std::pair<float, float>> v(pts.size());
        for (size_t i = 0; i < v.size(); i++) { P(i, v[i].first, v[i].second); if (!std::isfinite(v[i].first) || !std::isfinite(v[i].second)) return Value::nil(); }
        fillPoly(v, c);
        return Value::nil();
    });
    def("text", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        std::string s = vm.toStr(argOrKw(argc, a, 0, k, "text"));
        Value al = argOrKw(argc, a, 5, k, "align");
        int align = 0;
        if (al.isObj() && al.o()->type == vx::OT::Str) { auto& t = ((ObjStr*)al.o())->s; align = t == "center" ? 1 : t == "right" ? 2 : 0; }
        float w = text(s, (float)num(vm, argc, a, 1, k, "x", 0), (float)num(vm, argc, a, 2, k, "y", 0), (float)num(vm, argc, a, 3, k, "size", 20),
                       argColor(vm, argOrKw(argc, a, 4, k, "color")), align);
        return Value::num(w);
    });
    def("text_width", [this](VM& vm, int argc, Value* a, const KwArgs* k) { return Value::num(textWidth(vm.toStr(a[0]), (float)num(vm, argc, a, 1, k, "size", 20))); });

    // ---- input
    def("use_pad", [this](VM& vm, int argc, Value* a, const KwArgs* k) { padOn = argc == 0 || vm.truthy(a[0]); padButtons = (int)num(vm, argc, a, 1, k, "buttons", 2); return Value::nil(); });
    def("pad", [this](VM& vm, int, Value*, const KwArgs*) {
        vx::ObjDict* d = vm.dict();
        auto b = [&](const char* n, bool v) { d->set(vm.strv(n), Value::boolean(v)); };
        b("left", pad.left); b("right", pad.right); b("up", pad.up); b("down", pad.down); b("a", pad.a); b("b", pad.b);
        d->set(vm.strv("x"), Value::num(pad.sx)); d->set(vm.strv("y"), Value::num(pad.sy));
        return Value::obj(d);
    });
    // mouse(): x, y in the units of the screen, dx, dy since the last frame, wheel, left, right, middle
    // game_speed(0.3): slow motion; 0: everything stands still, only draw() and every_draw() go on, for a pause
    def("game_speed", [this](VM& vm, int argc, Value* a, const KwArgs* k) { if (argc) pace = (float)std::clamp(finite(num(vm, argc, a, 0, k, "speed", 1)), 0.0, 4.0); return Value::num(pace); });
    // mouse_lock(True): the pointer is hidden and held, mouse() gives only dx and dy; Esc lets it go in the editor
    def("mouse_lock", [this](VM& vm, int argc, Value* a, const KwArgs*) { if (argc) holdMouse = vm.truthy(a[0]); return Value::boolean(holdMouse); });
    // escape_quits(False): the key "escape" belongs to the game, for its menu; quit_game() ends it
    def("escape_quits", [this](VM& vm, int argc, Value* a, const KwArgs*) { escQuits = !argc || vm.truthy(a[0]); return Value::nil(); });
    // fullscreen(True): the whole screen or a window, on a computer; fullscreen() tells what it is
    def("fullscreen", [this](VM& vm, int argc, Value* a, const KwArgs*) { if (argc) { isFull = vm.truthy(a[0]); askFull = isFull ? 1 : 0; } return Value::boolean(isFull); });
    def("quit_game", [this](VM&, int, Value*, const KwArgs*) { quit = true; return Value::nil(); });
    def("mouse", [this](VM& vm, int, Value*, const KwArgs*) {
        vx::ObjDict* d = vm.dict();
        const double s = fd.width > 0 ? fd.virtW / fd.width : 1;
        const auto put = [&](const char* n, double v) { d->set(vm.strv(n), Value::num(v)); };
        put("x", input.mouseX * s); put("y", input.mouseY * s); put("dx", mouseMoved[0] * s); put("dy", mouseMoved[1] * s); put("wheel", input.wheel);
        const char* const names[] = {"left", "right", "middle"};
        for (int i = 0; i < 3; i++) d->set(vm.strv(names[i]), Value::boolean(input.mouse[i]));
        return Value::obj(d);
    });
    // stick(): a gamepad or a flight stick: x, y (left), rx, ry (right), lt, rt (0 … 1), raw (all axes as they come); None when there is none. Its buttons are keys: pressed("pad_a")
    def("stick", [this](VM& vm, int, Value*, const KwArgs*) {
        if (!input.padThere) return Value::nil();
        vx::ObjDict* d = vm.dict();
        const char* const names[] = {"x", "y", "rx", "ry", "lt", "rt"};
        for (int i = 0; i < 6; i++) d->set(vm.strv(names[i]), Value::num(input.axes[i]));
        ObjList* l = vm.list();
        d->set(vm.strv("raw"), Value::obj(l));
        for (float v : input.raw) l->v.push_back(Value::num(v));
        return Value::obj(d);
    });
    def("taps", [this](VM& vm, int, Value*, const KwArgs*) {
        ObjList* l = vm.list();
        for (auto& [x, y] : tapsNow) l->v.push_back(tuple(vm, {x, y}));
        return Value::obj(l);
    });
    // touches() -> [(x, y), …]; touches(ids=True) -> [(x, y, id), …]: a finger keeps its number as long as it is down
    def("touches", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const bool ids = vm.truthy(argOrKw(argc, a, 0, k, "ids"));
        ObjList* l = vm.list();
        for (const TouchNow& t : touchesNow) l->v.push_back(ids ? tuple(vm, {t.x, t.y, (float)t.id}) : tuple(vm, {t.x, t.y}));
        return Value::obj(l);
    });
    def("key", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        if (!argc) vm.fail("TypeError", "key: the name of a key, like \"space\"");
        std::string n = vm.toStr(a[0]);
        for (auto& k : input.keysDown) if (k == n) return Value::boolean(true);
        return Value::boolean(false);
    });

    // pressed("space"), released("space"): only in the frame in which it happens
    auto edge = [this](VM& vm, Value* a, bool down) {
        const std::string n = vm.toStr(a[0]);
        const auto in = [&](const std::vector<std::string>& l) { return std::find(l.begin(), l.end(), n) != l.end(); };
        return Value::boolean(in(input.keysDown) == down && in(keysBefore) != down);
    };
    def("pressed", [edge](VM& vm, int argc, Value* a, const KwArgs*) { if (!argc) vm.fail("TypeError", "pressed: the name of a key, like \"space\""); return edge(vm, a, true); });
    def("released", [edge](VM& vm, int argc, Value* a, const KwArgs*) { if (!argc) vm.fail("TypeError", "released: the name of a key, like \"space\""); return edge(vm, a, false); });

    // ---- sound (played by the platform)
    def("sfx", [this](VM& vm, int, Value* a, const KwArgs*) { emitAudio("sfx:" + vm.toStr(a[0])); return Value::nil(); });
    def("tone", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        emitAudio("tone:" + vx::fmtNum(num(vm, argc, a, 0, k, "freq", 440)) + ":" + vx::fmtNum(num(vm, argc, a, 1, k, "duration", 0.2)));
        return Value::nil();
    });
    def("music", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        emitAudio("music:" + vx::fmtNum(num(vm, argc, a, 0, k, "seed", 1)) + ":" + vx::fmtNum(num(vm, argc, a, 1, k, "quality", 0.8)));
        return Value::nil();
    });
    def("stop_music", [this](VM&, int, Value*, const KwArgs*) { emitAudio("music:stop"); return Value::nil(); });
    def("time", [this](VM&, int, Value*, const KwArgs*) { return Value::num(time); });

    // ---- assets, sprites, image effects, sound from files
    def("sprite", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        std::string name = vm.toStr(argOrKw(argc, a, 0, k, "image"));
        int t = textureIndex(name, true);
        if (t < 0) vm.error("sprite(): there is no image '" + name + "'");
        const TextureData& td = texList[t];
        int cols = (int)std::max(1.0, num(vm, 0, a, 9, k, "cols", 1)), rows = (int)std::max(1.0, num(vm, 0, a, 9, k, "rows", 1));
        int frame = (int)num(vm, 0, a, 9, k, "frame", 0);
        frame = ((frame % (cols * rows)) + cols * rows) % (cols * rows);
        float fw = (float)td.w / cols, fh = (float)td.h / rows;
        float w = (float)num(vm, argc, a, 3, k, "w", fw), h = (float)num(vm, argc, a, 4, k, "h", (kw(k, "w").isNil() && argc <= 3) ? fh : w * fh / fw);
        float x = (float)num(vm, argc, a, 1, k, "x", 0), y = (float)num(vm, argc, a, 2, k, "y", 0);
        if (vm.truthy(kw(k, "center"))) { x -= w / 2; y -= h / 2; }
        float u0 = (float)(frame % cols) / cols, v0 = (float)(frame / cols) / rows, u1 = u0 + 1.0f / cols, v1 = v0 + 1.0f / rows;
        // area=(left, top, right, bottom), 0 to 1: only this part of the picture
        if (const Value part = kw(k, "area"); !part.isNil()) {
            if (!part.isObj() || part.o()->type != vx::OT::List || ((ObjList*)part.o())->v.size() != 4) vm.error("sprite(): area=(left, top, right, bottom), numbers from 0 to 1");
            float q[4];
            for (size_t i = 0; i < 4; i++) q[i] = std::clamp((float)finite(vm.numArg(((ObjList*)part.o())->v[i], "area")), 0.0f, 1.0f);
            const float uw = u1 - u0, vh = v1 - v0;
            u1 = u0 + uw * q[2]; u0 += uw * q[0]; v1 = v0 + vh * q[3]; v0 += vh * q[1];
        }
        if (vm.truthy(kw(k, "flip"))) std::swap(u0, u1);
        if (vm.truthy(kw(k, "flip_y"))) std::swap(v0, v1);
        if (float r[4]; corners(vm, k, r)) { rounded(t, x, y, w, h, r, argColor(vm, kw(k, "color")), u0, v0, u1, v1); return Value::nil(); }
        sprite(t, x, y, w, h, (float)num(vm, argc, a, 5, k, "rot", 0), argColor(vm, kw(k, "color")), u0, v0, u1, v1);
        return Value::nil();
    });
    def("image_size", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        int t = textureIndex(vm.toStr(argOrKw(argc, a, 0, k, "image")), true);
        if (t < 0) return Value::nil();
        return tuple(vm, {(double)texList[t].w, (double)texList[t].h});
    });
    def("pixel_art", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        int t = textureIndex(vm.toStr(argOrKw(argc, a, 0, k, "image")), true);
        if (t >= 0) { texList[t].nearest = argc < 2 || vm.truthy(a[1]); texList[t].version = nextVersion(); }
        return Value::nil();
    });
    // signature(strength): the way of this engine with light: glow that keeps its colour, deep colours in bright light, shadows of the other colour
    def("signature", [this](VM& vm, int argc, Value* a, const KwArgs* k) { const double x = num(vm, argc, a, 0, k, "strength", 1); fd.signature = std::isfinite(x) ? (float)std::clamp(x, 0.0, 2.0) : 0; return Value::nil(); });
    def("bloom", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.bloom = (float)std::max(0.0, std::min(3.0, num(vm, argc, a, 0, k, "strength", 0.6)));
        fd.bloomThreshold = (float)std::max(0.1, std::min(2.0, num(vm, argc, a, 1, k, "threshold", 0.85)));
        return Value::nil();
    });
    def("vignette", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.vignette = (float)std::max(0.0, std::min(1.0, num(vm, argc, a, 0, k, "strength", 0.4))); return Value::nil(); });
    def("ambient_occlusion", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.ssao = (float)std::max(0.0, std::min(1.0, num(vm, argc, a, 0, k, "strength", 0.6))); return Value::nil(); });
    // broadcast(name, value=None): on_message(name, value) of every behaviour, and of the main script
    def("broadcast", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value name = argOrKw(argc, a, 0, k, "name"), value = argOrKw(argc, a, 1, k, "value");
        std::vector<Value> hear;
        for (auto& e : ents) {
            if (e->dead) continue;
            auto it = e->inst->fields.find(vm.str("_scripts"));
            if (it != e->inst->fields.end() && it->second.isObj() && it->second.o()->type == vx::OT::List) for (Value s : ((ObjList*)it->second.o())->v) hear.push_back(s);
        }
        for (Value s : hear) if (Value* m = ((ObjInst*)s.o())->cls->lookup(vm.str("on_message"))) vm.call(Value::obj(vm.alloc<vx::ObjBound>(s, *m)), {name, value});
        const Value f = vm.global("on_message");
        if (f.isObj() && f.o()->type == vx::OT::Closure) vm.call(f, {name, value});
        return Value::nil();
    });
    // label(name, text, x=14, y=14, size=20, color="white"): text on the screen until it is changed; an empty text takes it away
    def("label", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const std::string name = vm.toStr(argOrKw(argc, a, 0, k, "name"));
        const Value t = argOrKw(argc, a, 1, k, "text");
        const std::string text = t.isNil() ? "" : vm.toStr(t);
        if (text.empty()) { labels.erase(name); return Value::nil(); }
        if (labels.size() >= 500 && !labels.count(name)) vm.error("label(): too many texts on the screen");
        const Value c = argOrKw(argc, a, 5, k, "color");
        labels[name] = {text.substr(0, 2000), (float)num(vm, argc, a, 2, k, "x", 14), (float)num(vm, argc, a, 3, k, "y", 14), (float)std::clamp(num(vm, argc, a, 4, k, "size", 20), 4.0, 200.0), c.isNil() ? 0xffffffffu : argColor(vm, c)};
        return Value::nil();
    });
    def("_trace", [this](VM& vm, int argc, Value* a, const KwArgs*) { if (argc) { const int id = (int)vm.numArg(a[0], "_trace"); if (id >= 0 && id < 100000) traced[id] = time; } return Value::nil(); });
    // the look of the picture; everything is optional and can change in every frame
    def("haze", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.haze = (float)std::clamp(num(vm, argc, a, 0, k, "density", 0.01), 0.0, 2.0);
        fd.hazeFalloff = (float)std::clamp(num(vm, argc, a, 1, k, "falloff", 0.15), 0.0, 10.0);
        fd.hazeLevel = (float)num(vm, argc, a, 2, k, "level", 0);
        fd.hazeFar = num(vm, argc, a, 3, k, "far", 0) != 0;
        return Value::nil();
    });
    // preload("a.glb", "b.png", …): reads files beside the game, so that spawn() finds them ready and nothing stops; loading() → how many are done, how many there are
    def("preload", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        std::vector<std::string> names;
        const std::function<void(Value)> take = [&](Value v) {
            if (v.isObj() && v.o()->type == vx::OT::List) { const auto all = ((ObjList*)v.o())->v; for (size_t i = 0; i < all.size(); i++) take(all[i]); return; }
            const std::string n = vm.toStr(v);
            if (assets::safeName(n) && names.size() < 20000) names.push_back(n);
        };
        for (int i = 0; i < argc; i++) take(a[i]);
        if (!ahead) ahead = std::make_unique<Ahead>();
        ahead->more(std::move(names), files());
        return Value::nil();
    });
    def("loading", [this](VM& vm, int, Value*, const KwArgs*) { return tuple(vm, {ahead ? (double)ahead->p.done : 0.0, ahead ? (double)ahead->p.total : 0.0}); });
    // world_origin(x, z): a world of many kilometres is moved so that the camera stays near zero, because places far from it are not exact; also in every frame, with what the player sits in. Clouds, smoke and the maps of shadows go along
    def("world_origin", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const double x = num(vm, argc, a, 0, k, "x", 0), z = num(vm, argc, a, 1, k, "z", 0);
        if (!std::isfinite(x) || !std::isfinite(z)) vm.fail("ValueError", "world_origin: x and z in metres");
        const double was[2] = {fd.origin[0], fd.origin[1]};
        fd.origin[0] = std::clamp(x, -1e7, 1e7); fd.origin[1] = std::clamp(z, -1e7, 1e7);
        const V3 by((float)(fd.origin[0] - was[0]), 0, (float)(fd.origin[1] - was[1]));
        if (by.x != 0 || by.z != 0) {
            for (Particle& p : parts) p.pos = p.pos - by;
            small.clear();
            liquids.finish();
            liquids.move(by);
            showLiquids();
            for (auto& e : ents) if (e->cloud) e->cloud->move(by);
            for (Burst& b : bursts) { b.at.pos = b.at.pos - by; if (b.cloud) b.cloud->move(by); }
        }
        return Value::nil();
    });
    def("clouds", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.clouds = (float)std::clamp(num(vm, argc, a, 0, k, "amount", 0.5), 0.0, 1.0); return Value::nil(); });
    def("development", [this](VM&, int, Value*, const KwArgs*) { return Value::boolean(developing); });
    // afterglow("high", strength=1, distance=1, speed=0.5): light that bounces; without a quality it says which one is on
    def("afterglow", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        static const char* names[] = {"auto", "off", "low", "medium", "high", "ultra"};
        if (const Value q = argOrKw(argc, a, 0, k, "quality"); !q.isNil()) {
            const std::string s = vm.toStr(q);
            int found = -2;
            for (int i = 0; i < 6; i++) if (s == names[i]) found = i - 1;
            if (found < -1) vm.fail("ValueError", "afterglow: auto, off, low, medium, high or ultra");
            fd.afterglow.level = found;
        }
        const auto part = [&](int i, const char* n, float now, double lo, double hi) { const double x = num(vm, argc, a, i, k, n, now); return std::isfinite(x) ? (float)std::clamp(x, lo, hi) : now; };
        fd.afterglow.strength = part(1, "strength", fd.afterglow.strength, 0, 2);
        fd.afterglow.distance = part(2, "distance", fd.afterglow.distance, 0.25, 4);
        fd.afterglow.speed = part(3, "speed", fd.afterglow.speed, 0, 1);
        return Value::obj(vm.str(names[fd.afterglow.level + 1]));
    });
    def("sky_light", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.skyLight = (float)std::clamp(num(vm, argc, a, 0, k, "strength", 1), 0.0, 10.0); return Value::nil(); });
    def("reflections", [this](VM& vm, int argc, Value* a, const KwArgs* k) { fd.reflections = (float)std::clamp(num(vm, argc, a, 0, k, "strength", 1), 0.0, 1.0); return Value::nil(); });
    // quality("low" | "medium" | "high" | "ultra"): how much the graphics card has to do
    def("quality", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        static const char* names[] = {"low", "medium", "high", "ultra"};
        if (argc) {
            const std::string q = vm.toStr(a[0]);
            int found = -1;
            for (int i = 0; i < 4; i++) if (q == names[i]) found = i;
            if (found < 0) vm.fail("ValueError", "quality: low, medium, high or ultra");
            fd.quality = found;
        }
        return Value::obj(vm.str(names[fd.quality < 0 ? 2 : fd.quality]));
    });
    // phone_quality("light" | "advanced" | "pc"): what a phone draws; on a PC it changes nothing
    def("phone_quality", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        static const char* names[] = {"light", "advanced", "pc"};
        if (argc) {
            const std::string q = vm.toStr(a[0]);
            int found = -1;
            for (int i = 0; i < 3; i++) if (q == names[i]) found = i;
            if (found < 0) vm.fail("ValueError", "phone_quality: light, advanced or pc");
            fd.phoneTier = found;
        }
        return Value::obj(vm.str(names[std::max(0, fd.phoneTier)]));
    });
    // ray_tracing("off" | "minimum" | "medium" | "high" | "ultra"): sunlight, then reflections, then light that surfaces throw at each other; on cards that can
    def("ray_tracing", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        static const char* names[] = {"off", "minimum", "medium", "high", "ultra", "path"};
        if (argc) {
            const std::string q = vm.toStr(a[0]);
            int found = -1;
            for (int i = 0; i < 6; i++) if (q == names[i]) found = i;
            if (found < 0) vm.fail("ValueError", "ray_tracing: off, minimum, medium, high, ultra or path");
            fd.rayTracing = found;
        }
        return Value::obj(vm.str(names[fd.rayTracing >= 0 ? fd.rayTracing : fd.quality == 3 ? 3 : 0]));
    });
    // ray_option("haze", True): one part of the rays, whatever the level is
    def("ray_option", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        static const char* names[] = {"sun", "lamps", "reflections", "light", "haze", "mirrors", "glass", "corners", "soft_lamps", "rooms"};
        const Value name = argOrKw(argc, a, 0, k, "name"), on = argOrKw(argc, a, 1, k, "on");
        const std::string n = name.isNil() ? std::string() : vm.toStr(name);
        for (int i = 0; i < 10; i++) if (n == names[i]) { fd.rayParts[i] = on.isNil() ? 1 : on.isObj() && on.o()->type == vx::OT::Str ? -1 : vm.truthy(on) ? 1 : 0; return Value::nil(); }
        vm.fail("ValueError", "ray_option: sun, lamps, reflections, light, haze, mirrors, glass, corners, soft_lamps or rooms");
        return Value::nil();
    });
    // upscaling("vexa" | "fsr" | "xess" | "dlss" | "gsr", size): the scene is drawn smaller than the picture, size 0.33 … 2 of its width and height; what a PC does not have is done by the engine
    def("upscaling", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        static const char* names[] = {"vexa", "fsr", "xess", "dlss", "gsr"};
        if (const Value by = argOrKw(argc, a, 0, k, "by"); !by.isNil()) {
            const std::string n = vm.toStr(by);
            int found = -1;
            for (int i = 0; i < 5; i++) if (n == names[i]) found = i;
            if (found < 0) vm.fail("ValueError", "upscaling: vexa, fsr, xess, dlss or gsr");
            fd.upscaler = found;
        }
        const double size = num(vm, argc, a, 1, k, "size", fd.sceneSize);
        if (!std::isfinite(size)) vm.fail("ValueError", "upscaling: size is 0.33 … 2");
        fd.sceneSize = size <= 0 ? 0 : (float)std::clamp(size, 0.33, 2.0);
        return Value::obj(vm.str(names[fd.upscaler < 0 ? 0 : fd.upscaler]));
    });
    // smoothing("taa" | "tsr" | "msaa" | "smaa" | "fxaa" | "ssaa" | "off", sharpness, level): what makes the edges smooth; level 2, 4, 8 or 16. True is "taa", False "off"
    def("smoothing", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value how = argOrKw(argc, a, 0, k, "how");
        const bool named = how.isObj() && how.o()->type == vx::OT::Str;
        if (!fd.smoothBy(named ? vm.toStr(how) : how.isNil() || vm.truthy(how) ? "taa" : "off")) vm.fail("ValueError", "smoothing: taa, tsr, msaa, smaa, fxaa, ssaa or off");
        const double level = num(vm, argc, a, 2, k, "level", 0);
        if (level != 0 && level != 2 && level != 4 && level != 8 && level != 16) vm.fail("ValueError", "smoothing: level is 2, 4, 8 or 16");
        fd.smoothLevel = (int)level;
        fd.sharpness = (float)std::clamp(num(vm, argc, a, 1, k, "sharpness", 0.6), 0.0, 1.0);
        return Value::obj(vm.str(fd.smoothedBy()));
    });
    // frame_generation("fsr" | "dlss" | "off", times): a library works out pictures between the frames. How many are shown for each frame is given back, 1: it does not work here
    def("frame_generation", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        static const char* names[] = {"off", "fsr", "dlss"};
        const Value by = argOrKw(argc, a, 0, k, "by");
        if (by.isNil()) return Value::num(fd.betweenTimes);
        const std::string n = vm.toStr(by);
        int found = -1;
        for (int i = 0; i < 3; i++) if (n == names[i]) found = i;
        if (found < 0) vm.fail("ValueError", "frame_generation: fsr, dlss or off");
        const double times = num(vm, argc, a, 1, k, "times", 2);
        if (!std::isfinite(times) || times < 1) vm.fail("ValueError", "frame_generation: times is 1 or more");
        const int most = found && mostBetween ? mostBetween(found) : 0;
        fd.betweenTimes = std::clamp((int)std::min(times, 64.0), 1, std::max(most, 1));
        fd.between = fd.betweenTimes > 1 ? found : 0;
        return Value::num(fd.betweenTimes);
    });
    // most_frame_generation("dlss"): how many pictures for each frame the graphics card can show with it, 0: none
    def("most_frame_generation", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value by = argOrKw(argc, a, 0, k, "by");
        const std::string n = by.isNil() ? "" : vm.toStr(by);
        if (n != "fsr" && n != "dlss") vm.fail("ValueError", "most_frame_generation: fsr or dlss");
        return Value::num(mostBetween ? mostBetween(n == "fsr" ? 1 : 2) : 0);
    });
    // shown_fps(): pictures that the window shows in a second, with those between the frames
    def("shown_fps", [this](VM&, int, Value*, const KwArgs*) { return Value::num(shownFps > 0 ? shownFps : countedFps); });
    // depth_of_field(distance, blur): what is that far away is sharp, the rest blurs; motion_blur(strength): 0 none, 0.5 as in films
    def("depth_of_field", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const double f = num(vm, argc, a, 0, k, "distance", 5), b = num(vm, argc, a, 1, k, "blur", 0.5);
        if (!std::isfinite(f) || !std::isfinite(b)) vm.fail("ValueError", "depth_of_field: distance in metres, blur 0 … 1");
        fd.focus = (float)std::clamp(f, 0.0, 1e5); fd.focusBlur = (float)std::clamp(b, 0.0, 1.0);
        return Value::nil();
    });
    def("motion_blur", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const double b = num(vm, argc, a, 0, k, "strength", 0.5);
        fd.motionBlur = std::isfinite(b) ? (float)std::clamp(b, 0.0, 1.0) : 0;
        return Value::nil();
    });
    // look("cinema" | "file.cube", strength): the colours of a film; look() takes it away
    def("look", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value n = argOrKw(argc, a, 0, k, "name");
        fd.look = n.isNil() ? -1 : lookIndex(vm.toStr(n));
        fd.lookPower = (float)std::clamp(num(vm, argc, a, 1, k, "strength", 1), 0.0, 1.0);
        return Value::nil();
    });
    // lens(flare, streaks, fringe, halation): what glass and film add to the picture
    def("lens", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        fd.flare = (float)std::clamp(num(vm, argc, a, 0, k, "flare", 0), 0.0, 1.0);
        fd.streaks = (float)std::clamp(num(vm, argc, a, 1, k, "streaks", 0), 0.0, 1.0);
        fd.fringe = (float)std::clamp(num(vm, argc, a, 2, k, "fringe", 0), 0.0, 1.0);
        fd.halation = (float)std::clamp(num(vm, argc, a, 3, k, "halation", 0), 0.0, 1.0);
        return Value::nil();
    });
    // film("agx" | "aces", contrast, saturation, grain): how light becomes the colours of the screen
    def("film", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        const Value curve = argOrKw(argc, a, 0, k, "curve");
        fd.tone = curve.isNil() || vm.toStr(curve) != "aces" ? 1 : 0;
        fd.contrast = (float)std::clamp(num(vm, argc, a, 1, k, "contrast", 1.2), 0.5, 2.0);
        fd.saturation = (float)std::clamp(num(vm, argc, a, 2, k, "saturation", 1.2), 0.0, 3.0);
        fd.grain = (float)std::clamp(num(vm, argc, a, 3, k, "grain", 0), 0.0, 0.5);
        return Value::nil();
    });
    def("play_sound", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        auto bytes = soundBytes(vm.toStr(argOrKw(argc, a, 0, k, "name")));
        if (!bytes) return Value::num(0);
        return Value::num(mix.play(bytes, (float)num(vm, argc, a, 1, k, "volume", 1), (float)num(vm, 0, a, 9, k, "pan", 0),
                                   (float)num(vm, 0, a, 9, k, "pitch", 1), vm.truthy(kw(k, "loop")), false, (float)num(vm, 0, a, 9, k, "muffle", 0)));
    });
    def("play_music", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        auto bytes = soundBytes(vm.toStr(argOrKw(argc, a, 0, k, "name")));
        if (!bytes) return Value::num(0);
        emitAudio("music:stop");
        Value loop = kw(k, "loop");
        musicId = mix.play(bytes, (float)num(vm, argc, a, 1, k, "volume", 0.7), 0, 1, loop.isNil() ? true : vm.truthy(loop), true);
        return Value::num(musicId);
    });
    def("stop_sound", [this](VM& vm, int argc, Value* a, const KwArgs*) { if (argc > 0) mix.stop((int)vm.numArg(a[0], "stop_sound")); return Value::nil(); });
    // change_sound(id, volume=1, pitch=1, pan=0, muffle=0): of one that is playing, an engine for example
    def("change_sound", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (argc < 1) vm.error("change_sound(id, volume=1, pitch=1, pan=0, muffle=0)");
        mix.set((int)vm.numArg(a[0], "change_sound"), (float)std::clamp(num(vm, argc, a, 1, k, "volume", 1), 0.0, 8.0), (float)std::clamp(num(vm, 0, a, 9, k, "pan", 0), -1.0, 1.0), (float)num(vm, argc, a, 2, k, "pitch", 1), (float)num(vm, 0, a, 9, k, "muffle", 0));
        return Value::nil();
    });
    def("sound_playing", [this](VM& vm, int argc, Value* a, const KwArgs*) { return Value::boolean(argc > 0 && mix.playing((int)vm.numArg(a[0], "sound_playing"))); });
    def("volume", [this](VM& vm, int argc, Value* a, const KwArgs* k) { mix.setMaster((float)std::max(0.0, std::min(1.0, num(vm, argc, a, 0, k, "value", 0.9)))); return Value::nil(); });
    // joint(a, b=None, length=None, stiffness=1, kind="distance", anchor=(x, y, z), axis=(0, 1, 0), limits=(low, high), motor=0, force=0, breaks=0)
    def("joint", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        if (argc < 1) vm.error("joint(a, b=None, length=None, stiffness=1, kind=\"distance\", anchor=None, axis=(0, 1, 0), limits=None, motor=0, force=0, breaks=0)");
        JointSpec s;
        s.a = ent(vm, a[0]);
        const Value b = argOrKw(argc, a, 1, k, "b"), kind = kw(k, "kind"), anchor = kw(k, "anchor"), axis = kw(k, "axis"), limits = kw(k, "limits");
        if (!b.isNil()) s.b = ent(vm, b);
        if (s.a == s.b) vm.error("joint(): an object cannot be joined with itself");
        if (!kind.isNil()) s.kind = vm.toStr(kind);
        static const char* kinds[] = {"distance", "fixed", "hinge", "ball", "slider", "spring"};
        if (std::none_of(std::begin(kinds), std::end(kinds), [&](const char* n) { return s.kind == n; })) vm.error("joint(): kind is distance, fixed, hinge, ball, slider or spring");
        sync();
        if (!anchor.isNil()) { s.anchor = point(vm, anchor, "joint"); s.hasAnchor = true; }
        else if (!s.b) { s.anchor = s.a->pos; s.hasAnchor = true; }
        if (!axis.isNil()) s.axis = point(vm, axis, "joint");
        if (!limits.isNil()) {
            if (!limits.isObj() || limits.o()->type != vx::OT::List || ((ObjList*)limits.o())->v.size() != 2) vm.error("joint(): limits=(low, high)");
            s.lo = (float)vm.numArg(((ObjList*)limits.o())->v[0], "limits"); s.hi = (float)vm.numArg(((ObjList*)limits.o())->v[1], "limits"); s.hasLimits = true;
        }
        const V3 other = s.hasAnchor ? s.anchor : s.b->pos;
        s.length = (float)num(vm, argc, a, 2, k, "length", (other - s.a->pos).len());
        s.stiffness = (float)std::clamp(num(vm, argc, a, 3, k, "stiffness", 1), 0.0, 1.0);
        s.damping = (float)num(vm, 0, a, 9, k, "damping", 0);
        s.motor = (float)num(vm, 0, a, 9, k, "motor", 0);
        s.force = (float)num(vm, 0, a, 9, k, "force", 0);
        s.breakForce = (float)num(vm, 0, a, 9, k, "breaks", 0);
        phys.joint(s);
        return Value::nil();
    });
    def("unjoint", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        phys.unjoint(argc > 0 && !a[0].isNil() ? ent(vm, a[0]) : nullptr, argc > 1 && !a[1].isNil() ? ent(vm, a[1]) : nullptr);
        return Value::nil();
    });
    def("load_scene", [this](VM& vm, int argc, Value* a, const KwArgs*) {
        std::string n = argc > 0 ? vm.toStr(a[0]) : "";
        if (!project.isObj() || !project["scenes"][n].isObj()) vm.error("load_scene(): there is no scene '" + n + "'");
        pendingScene = n;
        return Value::nil();
    });
    def("scene_name", [this](VM& vm, int, Value*, const KwArgs*) { return vm.strv(sceneName); });
    def("spawn_prefab", [this](VM& vm, int argc, Value* a, const KwArgs* k) {
        std::string n = argc > 0 ? vm.toStr(a[0]) : "";
        const Json& pf = project["prefabs"][n];
        if (!pf.isObj()) vm.error("spawn_prefab(): there is no prefab '" + n + "'");
        V3 at((float)num(vm, argc, a, 1, k, "x", 0), (float)num(vm, argc, a, 2, k, "y", 0), (float)num(vm, argc, a, 3, k, "z", 0));
        Value root = instantiate(pf, at);
        if (!root.isNil() && !started) {}
        return root;
    });

    flat.bind(vm);

    // What a field is before anybody has set it, so that `e.emissive += 1` works on every object. Only fields that mean the same for all of them; sync() looks at the object itself, not here
    static const std::pair<const char*, double> USUAL[] = {{"emissive", 0}, {"glow", 1}, {"ground", 0}, {"relief", 0.5}, {"uv_scale", 1}, {"uv_size", 0}, {"pattern_scale", 1}, {"mass", 1}, {"gravity", 1}, {"bounce", 0}, {"friction", 0.6},
        {"damping", 0}, {"spin_damping", 0.05}, {"spin_x", 0}, {"spin_y", 0}, {"spin_z", 0}, {"floats", 1}, {"intensity", 1}, {"range", 10}, {"spot_angle", 35}, {"effect_amount", 1}, {"effect_size", 1}, {"effect_speed", 1}, {"effect_start", 0}};
    for (const auto& [n, v] : USUAL) entityClass->methods[vm.str(n)] = Value::num(v);
    for (const char* n : {"lit", "weathered"}) entityClass->methods[vm.str(n)] = Value::boolean(true);
    for (const char* n : {"trigger", "fast", "flat_mirror", "shadow_catcher"}) entityClass->methods[vm.str(n)] = Value::boolean(false);
    for (const char* n : {"parent", "parent_bone", "model", "material", "texture", "normal_map", "height_map", "surface_map", "pattern", "light", "effect", "animation", "animator", "anim"}) entityClass->methods[vm.str(n)] = Value::nil();

    // the engine as a module: import engine / from engine import *
    vx::ObjDict* mod = vm.module("engine");
    for (size_t i = 0; i < vm.globals->size(); i++) mod->set(vm.globals->keys()[i], vm.globals->vals()[i]);
    mod->set(vm.strv("Entity"), Value::obj(entityClass));
    vm.setGlobal("Entity", Value::obj(entityClass));
    // Base class of behaviours, as in Unity: class Player(Behaviour)
    vm.run(PRELUDE, "engine");
    for (const char* n : {"Behaviour", "Vec3", "after", "every", "tween", "cancel", "save_game", "load_game", "delete_game", "scene_state", "restore_scene", "_drawers"}) mod->set(vm.strv(n), vm.global(n));
    vm.markHost = [this](VM& v) { for (auto& e : ents) v.markObj(e->inst); flat.mark(v); };
}

// ====================================================================== life cycle

Engine::Engine() : vmp(std::make_unique<VM>()) {
    navigation = std::make_unique<Navigation>();
    for (int i = 0; i < MESH_BUILTIN_COUNT; i++) meshList.push_back(buildMesh(i));
    vmp->print = [this](const std::string& s) { logLines.push_back(s); if (logLines.size() > 200) logLines.erase(logLines.begin()); };
    vmp->limits.instructionsPerRun = 20'000'000;
    phys.meshes = &meshList;
    phys.model = [this](int i) { return model(i); };
    phys.water = [this](float x, float z, float& y) { return waterAt(x, z, y); };
    nameFields();
    bind();
}

Engine::~Engine() { ahead.reset(); }              // its threads still read with what lies in here


std::string Engine::load(const std::string& src) {
    err.clear();
    try {
        vmp->run(src, "game");
    } catch (vx::VxError& e) {
        err = e.full();
    } catch (std::exception& e) {
        err = e.what();
    }
    return err;
}

void Engine::scriptError(const std::string& e) {
    if (err.empty()) err = e;
}

void Engine::callHook(const char* name, std::vector<Value> args) {
    if (!err.empty()) return;
    Value fn = vmp->global(name);
    if (fn.isNil()) return;
    try { vmp->call(fn, args); } catch (vx::VxError& e) { scriptError(e.full()); } catch (std::exception& e) { scriptError(e.what()); }
}

// ====================================================================== zasoby

bool Engine::readAsset(const std::string& name, std::vector<uint8_t>& out) {
    if (!assets::safeName(name)) return false;
    auto it = embedded.find(name);
    if (it != embedded.end()) { out.assign(it->second.begin(), it->second.end()); return true; }
    return readDownloaded(name, out) || (reader && reader(name, out));
}

AssetReader Engine::files() const {
    AssetReader r = [this](const std::string& n, std::vector<uint8_t>& o) { return const_cast<Engine*>(this)->readAsset(n, o); };
    if (reader.stamp) r.stamp = [this](const std::string& n) { return assets::safeName(n) && !embedded.count(n) ? reader.stamp(n) : std::string(); };
    return r;
}

/** Surfaces that the engine makes itself look the same every time: made once. */
static bool surfaceOnce(const std::string& name, bool normals, TextureData& out) {
    static std::mutex lock;
    static std::map<std::pair<std::string, bool>, TextureData> made;
    const std::lock_guard<std::mutex> l(lock);
    const auto key = std::make_pair(name, normals);
    if (const auto it = made.find(key); it != made.end()) { out = it->second; return true; }
    if (!makeSurface(name, normals, out)) return false;
    made[key] = out;
    return true;
}

/** The 2D functions draw there from now on. What waits for the other place is put aside. */
void Engine::drawOn(int c) {
    if (c == onCanvas) return;
    auto change = [&](int i) { Canvas& k = fd.canvases[(size_t)i]; std::swap(fd.tris2d, k.tris); std::swap(fd.batches2d, k.batches); std::swap(fd.virtW, k.w); std::swap(fd.virtH, k.h); };
    if (onCanvas >= 0) change(onCanvas);
    if (c >= 0) change(c);
    onCanvas = c;
}

int Engine::canvasOf(const std::string& name) {
    const int t = textureIndex("canvas:" + name, true);
    for (size_t i = 0; i < fd.canvases.size(); i++) if (fd.canvases[i].tex == t) return (int)i;
    fd.canvases.emplace_back();
    fd.canvases.back().tex = t;
    return (int)fd.canvases.size() - 1;
}

int Engine::textureIndex(const std::string& name, bool srgb) {
    if (name.empty()) return -1;
    if (!name.compare(0, 7, "canvas:")) {
        if (const auto it = texByName.find(name); it != texByName.end()) return it->second;
        TextureData td;
        td.name = name; td.w = td.h = 512; td.drawn = true;
        texList.push_back(std::move(td));
        return texByName[name] = (int)texList.size() - 1;
    }
    std::string key = name + (srgb ? "" : "#L");
    auto it = texByName.find(key);
    if (it != texByName.end()) return it->second;
    TextureData td;
    std::string e;
    int idx = -1;
    if (surfaceOnce(name, !srgb, td)) { texList.push_back(std::move(td)); idx = (int)texList.size() - 1; }           // "rock", "grass", …
    else if (assets::safeName(name) && assets::readImage(name, files(), td, e)) {
        td.name = name;
        td.srgb = srgb;
        td.steps = true;
        if (!srgb) td.version = -td.version - (1 << 30);          // the same pixels, but numbers and not colours: another picture for the card
        texList.push_back(std::move(td));
        idx = (int)texList.size() - 1;
    } else logLines.push_back("There is no image '" + name + "'" + (e.empty() ? "" : ": " + e));
    texByName[key] = idx;
    return idx;
}

int Engine::reliefIndex(const std::string& normals, const std::string& heights) {
    if (heights.empty()) return textureIndex(normals, false);
    const std::string key = normals + "#H" + heights;
    if (const auto it = texByName.find(key); it != texByName.end()) return it->second;
    std::vector<uint8_t> b;
    TextureData hi, no;
    std::string e;
    if (!readAsset(heights, b) || !assets::decodeImage(b, hi, e)) { logLines.push_back("There is no image '" + heights + "'" + (e.empty() ? "" : ": " + e)); return texByName[key] = textureIndex(normals, false); }
    const auto h = [&](int x, int y) { x = (x % hi.w + hi.w) % hi.w; y = (y % hi.h + hi.h) % hi.h; return (float)hi.rgba[((size_t)y * (size_t)hi.w + (size_t)x) * 4] / 255; };
    TextureData made;
    if (const int at = textureIndex(normals, false); at >= 0) made = texList[(size_t)at];
    else {
        made.w = hi.w; made.h = hi.h;
        made.rgba.assign((size_t)hi.w * (size_t)hi.h * 4, 255);
        const float k = (float)hi.w / 512 * 3;
        for (int y = 0; y < hi.h; y++) for (int x = 0; x < hi.w; x++) {
            const V3 n = V3((h(x - 1, y) - h(x + 1, y)) * k, (h(x, y + 1) - h(x, y - 1)) * k, 1).norm();
            uint8_t* o = &made.rgba.own()[((size_t)y * (size_t)hi.w + (size_t)x) * 4];
            o[0] = (uint8_t)((n.x * 0.5f + 0.5f) * 255 + 0.5f); o[1] = (uint8_t)((n.y * 0.5f + 0.5f) * 255 + 0.5f); o[2] = (uint8_t)((n.z * 0.5f + 0.5f) * 255 + 0.5f);
        }
    }
    for (int y = 0; y < made.h; y++) for (int x = 0; x < made.w; x++) made.rgba.own()[((size_t)y * (size_t)made.w + (size_t)x) * 4 + 3] = (uint8_t)(h((int)((float)x * (float)hi.w / (float)made.w), (int)((float)y * (float)hi.h / (float)made.h)) * 255 + 0.5f);
    made.name = heights; made.steps = true; made.srgb = false; made.deep = true; made.version = nextVersion();
    texList.push_back(std::move(made));
    return texByName[key] = (int)texList.size() - 1;
}

std::shared_ptr<const Panorama> Engine::panoramaOf(const std::string& name) {
    if (const auto it = panoramas.find(name); it != panoramas.end()) return it->second;
    std::shared_ptr<const Panorama> p;
    std::vector<uint8_t> b;
    std::string e;
    if (readAsset(name, b)) p = keptPanorama(b, name, e);
    if (!p) logLines.push_back("There is no picture of a sky '" + name + "'" + (e.empty() ? "" : ": " + e));
    return panoramas[name] = p;
}

static const char* const SMOOTHERS[] = {"off", "fxaa", "smaa", "ssaa", "msaa", "taa", "tsr"};
bool FrameData::smoothBy(const std::string& name) {
    for (int i = 0; i < 7; i++) if (name == SMOOTHERS[i]) { smooth = i >= 5; finer = i == 6; edges = smooth ? Edges::Off : (Edges)i; return true; }
    return false;
}
const char* FrameData::smoothedBy() const { return SMOOTHERS[smooth ? finer ? 6 : 5 : (int)edges]; }

int Engine::lookIndex(const std::string& name) {
    if (name.empty() || name == "none") return -1;
    const std::string key = "look:" + name;
    if (const auto it = texByName.find(key); it != texByName.end()) return it->second;
    std::vector<uint8_t> b;
    TextureData td;
    std::string e;
    int idx = -1;
    if (makeLook(name, td) || (readAsset(name, b) && readLook(b, td, e))) { texList.push_back(std::move(td)); idx = (int)texList.size() - 1; }
    else logLines.push_back("There is no look '" + name + "'" + (e.empty() ? "" : ": " + e));
    return texByName[key] = idx;
}

std::pair<int, int> Engine::loadingNow() const { return ahead ? std::pair<int, int>{(int)ahead->p.done, (int)ahead->p.total} : std::pair<int, int>{0, 0}; }

int Engine::modelIndex(const std::string& name) {
    if (name.empty()) return -1;
    auto it = modelByName.find(name);
    if (it != modelByName.end()) return it->second;
    modelByName[name] = -1;
    if (assets::ext(name) == "terrain") {
        std::vector<uint8_t> b;
        Terrain t;
        std::string why;
        if (!readAsset(name, b)) { logLines.push_back("There is no model '" + name + "'"); return -1; }
        if (!t.load(b.data(), b.size(), why)) { logLines.push_back("Terrain '" + name + "': " + why); return -1; }
        return addTerrain(name, std::move(t));
    }
    std::string e;
    const std::shared_ptr<const ReadModel> read = readModel(name, files(), e);
    if (!read) { logLines.push_back(e == NO_FILE ? "There is no model '" + name + "'" : "Model '" + name + "': " + e); return -1; }
    held.push_back(read);
    // its numbers count from 0, here they go on behind what is there
    const int mesh0 = (int)meshList.size(), mat0 = (int)matList.size();
    std::vector<int> tex;
    for (const ReadModel::Picture& p : read->pictures) {
        if (!p.inside) { tex.push_back(textureIndex(p.name, p.srgb)); continue; }
        if (const auto f = texByName.find(p.name); f != texByName.end()) { tex.push_back(f->second); continue; }
        // another model may have brought the same picture: once on the graphics card is enough
        int same = -1;
        const auto [a, z] = texByContent.equal_range(p.what);
        for (auto i = a; i != z && same < 0; ++i) {
            const TextureData& t = texList[(size_t)i->second];
            if (t.w == p.data->w && t.h == p.data->h && t.srgb == p.data->srgb && t.deep == p.data->deep && t.nearest == p.data->nearest && t.rgba == p.data->rgba) same = i->second;
        }
        if (same < 0) { texList.push_back(*p.data); same = (int)texList.size() - 1; texByContent.emplace(p.what, same); }
        tex.push_back(texByName[p.name] = same);
    }
    meshList.insert(meshList.end(), read->meshes.begin(), read->meshes.end());
    for (Material x : read->materials) {
        for (int* t : {&x.texAlbedo, &x.texNormal, &x.texMR, &x.texEmissive, &x.texOcc, &x.texFar}) *t = *t >= 0 && *t < (int)tex.size() ? tex[(size_t)*t] : -1;
        matList.push_back(x);
    }
    ModelAsset m = read->model;
    for (auto& g : m.groups) for (ModelPrim& p : g) { if (p.mesh >= 0) p.mesh += mesh0; if (p.mat >= 0) p.mat += mat0; }
    for (int& x : m.materials) if (x >= 0) x += mat0;
    // leaves are cut out of many small sheets: a simpler version of those is one without trees
    for (const auto& g : m.groups) for (const ModelPrim& p : g) if (p.mesh >= 0 && p.mat >= 0 && matList[(size_t)p.mat].alpha == 1) meshList[(size_t)p.mesh].keepBorder = true;
    models.push_back(std::move(m));
    modelByName[name] = (int)models.size() - 1;
    return (int)models.size() - 1;
}

std::shared_ptr<const std::vector<uint8_t>> Engine::soundBytes(const std::string& name) {
    auto it = soundCache.find(name);
    if (it != soundCache.end()) return it->second;
    auto v = std::make_shared<std::vector<uint8_t>>();
    std::shared_ptr<const std::vector<uint8_t>> r;
    if (readAsset(name, *v) && !v->empty()) r = v;
    else logLines.push_back("There is no sound '" + name + "'");
    soundCache[name] = r;
    return r;
}

void Engine::emitAudio(const std::string& ev) {
    if (audio.size() < 64) audio.push_back(ev);
    if (ev == "music:stop" && musicId) { mix.stop(musicId); musicId = 0; }
    if (!editMode) mix.event(ev);
}

void Engine::updatePositional() {
    V3 fwd = (camTarget - camPos).norm(), right = fwd.cross(V3(0, 1, 0)).norm();
    for (auto it = positional.begin(); it != positional.end();) {
        if (!mix.playing(it->id) || !it->e || it->e->dead) { if (it->e && it->e->dead) mix.stop(it->id); it = positional.erase(it); continue; }
        V3 d = it->e->pos - camPos;
        float dist = d.len();
        float att = std::max(0.0f, 1.0f - dist / std::max(0.1f, it->range));
        float pan = dist > 0.01f ? std::max(-0.9f, std::min(0.9f, d.norm().dot(right))) : 0;
        mix.set(it->id, it->vol * att * att, pan, it->pitch, std::clamp(dist / 900, 0.0f, 0.6f));        // the air takes the high notes away
        ++it;
    }
}

Value Engine::instantiate(const Json& prefab, V3 at) {
    VM& vm = *vmp;
    // prefab: {"entities": [...]} – the first object is the root; ids inside a prefab are local
    const Json& list = prefab["entities"];
    if (!list.isArr() || list.size() == 0) return Value::nil();
    std::unordered_map<int, int> remap;
    for (auto& e : list.items()) remap[(int)e["id"].num(0)] = nextRuntimeId++;
    Value root = Value::nil();
    std::vector<std::pair<Entity*, const Json*>> made;
    for (auto& e : list.items()) {
        Json j = e;
        int nid = remap[(int)e["id"].num(0)];
        j.set("id", Json((double)nid));
        bool isRoot = !e.has("parent") || !remap.count((int)e["parent"].num(0));
        if (isRoot) {
            const Json& p = e["pos"];
            V3 off = p.isArr() && p.size() == 3 ? V3((float)p[0].num(), (float)p[1].num(), (float)p[2].num()) : V3();
            Json np = Json::array();
            np.push(Json((double)(at.x + (root.isNil() ? 0 : off.x)))); np.push(Json((double)(at.y + (root.isNil() ? 0 : off.y)))); np.push(Json((double)(at.z + (root.isNil() ? 0 : off.z))));
            j.set("pos", np);
        }
        addEntityJson(j);
        Entity* me = findById(nid);
        if (!me) continue;
        if (root.isNil()) root = Value::obj(me->inst);
        made.push_back({me, &e});
    }
    vm.roots.push_back(root);
    for (auto& [me, e] : made) {
        int pid = (int)(*e)["parent"].num(0);
        if (pid && remap.count(pid)) if (Entity* par = findById(remap[pid])) me->inst->fields[vm.str("parent")] = Value::obj(par->inst);
        attachScript(me, (*e)["script"].str());
    }
    vm.roots.pop_back();
    return root;
}

Entity* Engine::findById(int id) {
    VM& vm = *vmp;
    if (const auto it = byId.find(id); it != byId.end() && !it->second->dead && (int)fieldNum(vm, it->second->inst, "_id", 0) == id) return it->second;
    for (auto& e : ents) if (!e->dead && (int)fieldNum(vm, e->inst, "_id", 0) == id) { byId[id] = e.get(); return e.get(); }
    return nullptr;
}

void Engine::attachScript(Entity* me, const std::string& cls) {
    if (editMode || cls.empty()) return;
    VM& vm = *vmp;
    if (cls.find(',') != std::string::npos) {                                // several behaviours, in their order
        for (size_t i = 0; i <= cls.size();) {
            const size_t end = std::min(cls.find(',', i), cls.size());
            size_t a = i, b = end;
            while (a < b && cls[a] == ' ') a++;
            while (b > a && cls[b - 1] == ' ') b--;
            attachScript(me, cls.substr(a, b - a));
            i = end + 1;
        }
        return;
    }
    Value c = vm.global(cls);
    if (c.isNil()) throw std::runtime_error("Object '" + vm.toStr(me->inst->fields[vm.str("name")]) + "': there is no behaviour class '" + cls + "'");
    Value b = vm.call(c, {});
    vm.roots.push_back(b);
    Value* add = entityClass->lookup(vm.str("add"));
    Value args[2] = {Value::obj(me->inst), b};
    vm.callValue(*add, 2, args);
    vm.roots.pop_back();
}

void Engine::loadSceneNow(const std::string& name) {
    // new scene: the objects disappear, the scripts and the global state of the game stay (like SceneManager.LoadScene)
    for (auto& e : ents) e->dead = true;
    follow = nullptr;
    walks.clear();
    mortal.clear();
    if (navigation) navigation->clear();
    phys.clear();
    flat.clear();
    labels.clear();
    parts.clear();
    bursts.clear();
    liquids.finish();
    liquids.clear();
    drops.reset();
    sceneSince = time;
    for (auto& p : positional) mix.stop(p.id);
    positional.clear();
    destroyMarked();
    const Json& scene = project["scenes"][name];
    sceneName = name;
    applyEnvironment(scene["environment"]);
    try {
        for (auto& e : scene["entities"].items()) addEntityJson(e);
        for (auto& e : scene["entities"].items()) {
            Entity* me = findById((int)e["id"].num(0));
            if (!me) continue;
            int pid = (int)e["parent"].num(0);
            if (pid) if (Entity* par = findById(pid)) me->inst->fields[vmp->str("parent")] = Value::obj(par->inst);
            attachScript(me, e["script"].str());
        }
        startSounds(scene["entities"]);
        callHook("on_scene", {vmp->strv(name)});
    } catch (vx::VxError& er) { scriptError(er.full()); } catch (std::exception& er) { scriptError(er.what()); }
}


void Engine::startSounds(const Json& list) {
    for (auto& e : list.items()) {
        std::string snd = e["sound"].str();
        if (snd.empty()) continue;
        Entity* me = findById((int)e["id"].num(0));
        auto bytes = soundBytes(snd);
        if (!me || !bytes) continue;
        int id = mix.play(bytes, 0, 0, 1, e["sound_loop"].boolean(true), false);
        if (id) positional.push_back({id, me, (float)e["sound_volume"].num(1), (float)e["sound_range"].num(25)});
    }
}

Json Engine::entityJson(int id) {
    VM& vm = *vmp;
    sync();
    Entity* e = findById(id);
    Json j = Json::object();
    if (!e) return j;
    auto arr = [](V3 v) { Json a = Json::array(); a.push(std::round(v.x * 1000) / 1000); a.push(std::round(v.y * 1000) / 1000); a.push(std::round(v.z * 1000) / 1000); return a; };
    j.set("id", id);
    j.set("pos", arr(e->pos));
    j.set("rot", arr(e->rot));
    j.set("scale", arr(e->scale));
    j.set("vel", arr(e->vel));
    for (auto [k, v] : e->inst->fields) {
        const std::string& n = k->s;
        if (n.empty() || n[0] == '_' || n == "x" || n == "y" || n == "z" || n == "rx" || n == "ry" || n == "rz" || n == "sx" || n == "sy" || n == "sz" ||
            n == "vx" || n == "vy" || n == "vz") continue;
        if (v.isNum()) j.set(n, v.n());
        else if (v.isBool()) j.set(n, v.b());
        else if (v.isObj() && v.o()->type == vx::OT::Str) j.set(n, ((ObjStr*)v.o())->s);
        else if (v.isObj() && v.o()->type == vx::OT::Inst && ((ObjInst*)v.o())->host) {
            if (n == "parent") j.set("parent", (int)fieldNum(vm, ((ObjInst*)v.o()), "_id", 0));
        } else if (!v.isNil()) j.set(n, vm.toStr(v));
    }
    j.set("on_ground", e->onGround);
    if (const ModelAsset* m = model(e->model)) {
        Json clips = Json::array();
        for (auto& c : m->clips) clips.push(c.name);
        j.set("_clips", clips);
        if (e->anim.clip >= 0) j.set("_anim", m->clips[e->anim.clip].name);
    }
    return j;
}

Json Engine::listEntities() {
    VM& vm = *vmp;
    Json out = Json::array();
    for (auto& e : ents) {
        if (e->dead) continue;
        Json x = Json::object();
        x.set("id", (int)fieldNum(vm, e->inst, "_id", 0));
        auto nm = e->inst->fields.find(vm.str("name"));
        x.set("name", nm != e->inst->fields.end() ? vm.toStr(nm->second) : "");
        x.set("parent", e->parent ? (int)fieldNum(vm, e->parent->inst, "_id", 0) : 0);
        x.set("kind", e->light ? "light" : e->model >= 0 ? "model" : "shape");
        x.set("shape", e->mesh >= 0 && e->mesh < MESH_BUILTIN_COUNT ? SHAPES[e->mesh] : "cube");
        out.push(x);
    }
    return out;
}

void Engine::animPreview(int id, const std::string& clip, float t, float speed) {
    sync();
    Entity* e = findById(id);
    if (!e) return;
    const ModelAsset* m = model(e->model);
    if (!m) return;
    for (size_t i = 0; i < m->clips.size(); i++)
        if (m->clips[i].name == clip) { e->anim.clip = (int)i; e->anim.time = t; e->anim.speed = speed; e->anim.loop = true; e->fadeLen = 0; if (e->mind) e->mind->off = true; }
}

bool Engine::rayAll(V3 o, V3 d, float maxd, float radius, const Entity* skip, RayHit& best) {
    best = RayHit();
    best.distance = maxd;
    RayHit h;
    if (phys.ray(o, d, maxd, radius, skip, h)) best = h;
    // things that are only seen: their boxes
    for (auto& e : ents) {
        if (e->dead || !e->visible || e.get() == skip || e->light || e->mesh == MESH_DECAL || ((e->body != 0 || e->trigger) && e->collider != 3)) continue;
        const Shape s = shapeOf(*e);
        const V3 rel = s.c - o;
        const float half[3] = {s.h.x + radius, s.h.y + radius, s.h.z + radius};
        float t0 = 0, t1 = best.distance;
        V3 n;
        bool hit = true;
        for (int i = 0; i < 3 && hit; i++) {
            const float p = s.ax[i].dot(rel), q = s.ax[i].dot(d);
            if (std::fabs(q) < 1e-8f) { hit = std::fabs(p) <= half[i]; continue; }
            float ta = (p - half[i]) / q, tb = (p + half[i]) / q;
            if (ta > tb) std::swap(ta, tb);
            if (ta > t0) { t0 = ta; n = s.ax[i] * (q > 0 ? -1.0f : 1.0f); }
            t1 = std::min(t1, tb);
            hit = t0 <= t1;
        }
        if (hit && t0 < best.distance) { best.entity = e.get(); best.distance = t0; best.at = o + d * t0; best.normal = n; }
    }
    return best.entity != nullptr;
}

bool Engine::surface(V3 from, V3 dir, const std::set<int>& without, V3& at, V3& normal, float reach) {
    if (!editMode || placedIn != frameNo) sync();
    if (editMode && placedIn != frameNo) {                  // in the editor physics stands still; for a ray the bodies have to be there
        placedIn = frameNo;
        std::vector<Entity*> bodies;
        for (auto& e : ents) bodies.push_back(e.get());
        phys.step(bodies, gravity, -1);
    }
    dir = dir.norm();
    for (int tries = 0; tries < 24; tries++) {
        RayHit h;
        if (!rayAll(from, dir, reach, 0, nullptr, h)) return false;
        if (h.normal.len() > 0.5f && !without.count((int)fieldNum(*vmp, h.entity->inst, "_id", 0))) { at = h.at; normal = h.normal; return true; }
        // through it, and on from the other side
        const V3 a = h.entity->aabbMin(), b = h.entity->aabbMax();
        float out = 0.002f;
        const float o3[3] = {h.at.x, h.at.y, h.at.z}, d3[3] = {dir.x, dir.y, dir.z}, lo[3] = {a.x, a.y, a.z}, hi[3] = {b.x, b.y, b.z};
        float leave = 1e9f;
        for (int k = 0; k < 3; k++) if (std::fabs(d3[k]) > 1e-6f) leave = std::min(leave, ((d3[k] > 0 ? hi[k] : lo[k]) - o3[k]) / d3[k]);
        if (leave < 1e8f && leave > 0) out += leave;
        from = h.at + dir * out;
        reach -= h.distance + out;
        if (reach <= 0) return false;
    }
    return false;
}

bool Engine::entityWorld(int id, M4& out) {
    Entity* e = findById(id);
    if (!e) return false;
    out = e->world;
    return true;
}

V3 Engine::entityBoundsMin(int id) { Entity* e = findById(id); return e ? e->aabbMin() : V3(); }
V3 Engine::entityBoundsMax(int id) { Entity* e = findById(id); return e ? e->aabbMax() : V3(); }

std::string Engine::animatorState(int id) {
    const Entity* e = findById(id);
    return e && e->mind && !e->mind->off ? e->mind->a->states[(size_t)e->mind->state].name : "";
}

float Engine::animTime(int id) {
    Entity* e = findById(id);
    return e ? e->anim.time : 0;
}

// ====================================================================== projects

Value Engine::jsonToValue(const Json& j) {
    VM& vm = *vmp;
    switch (j.type()) {
        case Json::Null: return Value::nil();
        case Json::Bool: return Value::boolean(j.boolean());
        case Json::Num: return Value::num(j.num());
        case Json::Str: return vm.strv(j.str());
        case Json::Arr: {
            ObjList* l = vm.list();
            l->tuple = j.size() <= 4;
            vm.roots.push_back(Value::obj(l));
            for (auto& x : j.items()) l->v.push_back(jsonToValue(x));
            vm.roots.pop_back();
            return Value::obj(l);
        }
        case Json::Obj: {
            vx::ObjDict* d = vm.dict();
            vm.roots.push_back(Value::obj(d));
            for (auto& [k, v] : j.fields()) d->set(vm.strv(k), jsonToValue(v));
            vm.roots.pop_back();
            return Value::obj(d);
        }
    }
    return Value::nil();
}

Value Engine::callNative(const char* name, std::vector<Value> args, std::vector<std::pair<std::string, Value>> kw) {
    VM& vm = *vmp;
    Value fn = vm.global(name);
    KwArgs k;
    for (auto& [n, v] : kw) k.push_back({vm.str(n), v});
    std::vector<Value> keep = args;
    for (auto& [n, v] : kw) keep.push_back(v);
    vm.roots.insert(vm.roots.end(), keep.begin(), keep.end());
    Value r;
    try { r = vm.callValue(fn, (int)args.size(), args.data(), k.empty() ? nullptr : &k); }
    catch (...) { vm.roots.resize(vm.roots.size() - keep.size()); throw; }
    vm.roots.resize(vm.roots.size() - keep.size());
    return r;
}

void Engine::applyEnvironment(const Json& env) {
    VM& vm = *vmp;
    auto col = [&](const char* k, const char* def) { return vm.strv(env[k].str(def)); };
    auto v3 = [&](const Json& a, V3 d) { return a.isArr() && a.size() == 3 ? V3((float)a[0].num(), (float)a[1].num(), (float)a[2].num()) : d; };
    callNative("sky", {col("sky_top", "#4a90d9"), col("sky_bottom", "#cfe6f5")});
    V3 sd = v3(env["sun"], V3(-0.5f, -1, -0.35f));
    callNative("sun", {Value::num(sd.x), Value::num(sd.y), Value::num(sd.z), col("sun_color", "#fff4e0"), Value::num(env["sun_power"].num(1))});
    callNative("ambient", {col("ambient", "#8fa6c4")});
    const Json& fogj = env["fog"];
    if (env.has("fog") && (fogj.isNull() || (fogj.isBool() && !fogj.boolean()))) callNative("fog", {Value::nil()});          // "fog": null – there is none
    else callNative("fog", {vm.strv(fogj[0].str(env["sky_bottom"].str("#cfe6f5"))), Value::num(fogj[1].num(40)), Value::num(fogj[2].num(150))});
    callNative("shadows", {Value::boolean(env["shadows"].boolean(true)), Value::num(env["shadow_size"].num(25))});
    callNative("exposure", {Value::num(env["exposure"].num(1))});
    callNative("gravity", {Value::num(env["gravity"].num(20))});
    const Json& cam = env["camera"];
    if (cam.isObj()) {
        V3 p = v3(cam["pos"], V3(0, 5, 12)), t = v3(cam["target"], V3(0, 0, 0));
        callNative("camera", {Value::num(p.x), Value::num(p.y), Value::num(p.z), Value::num(t.x), Value::num(t.y), Value::num(t.z), Value::num(cam["fov"].num(60))});
    }
    if (env.has("screen_width")) virtW = (float)env["screen_width"].num(360);
    const FrameData base{};
    fd.bloom = (float)env["bloom"].num(base.bloom);
    fd.signature = (float)std::clamp(env["signature"].num(0), 0.0, 2.0);
    {
        const Json& g = env["afterglow"];
        static const char* names[] = {"auto", "off", "low", "medium", "high", "ultra"};
        fd.afterglow = Afterglow();
        for (int i = 0; i < 6; i++) if (g["quality"].str("auto") == names[i]) fd.afterglow.level = i - 1;
        fd.afterglow.strength = (float)std::clamp(g["strength"].num(1), 0.0, 2.0);
        fd.afterglow.distance = (float)std::clamp(g["distance"].num(1), 0.25, 4.0);
        fd.afterglow.speed = (float)std::clamp(g["speed"].num(0.5), 0.0, 1.0);
    }
    fd.bloomThreshold = (float)env["bloom_threshold"].num(base.bloomThreshold);
    fd.vignette = (float)env["vignette"].num(base.vignette);
    fd.ssao = (float)env["ssao"].num(base.ssao);
    fd.haze = (float)env["haze"].num(base.haze);
    fd.hazeFalloff = (float)env["haze_falloff"].num(base.hazeFalloff);
    fd.hazeLevel = (float)env["haze_level"].num(base.hazeLevel);
    fd.wet = (float)std::clamp(env["wet"].num(0), 0.0, 1.0); fd.rain = (float)std::clamp(env["rain"].num(0), 0.0, 1.0);
    fd.layer = layerOf(env["weathering"].str());
    fd.layerAmount = (float)std::clamp(env["weathering_amount"].num(0.6), 0.0, 1.0); fd.layerScale = (float)std::clamp(env["weathering_scale"].num(1), 0.05, 100.0);
    fd.life = (float)std::clamp(env["surface_life"].num(base.life), 0.0, 1.0); fd.localLight = (float)std::clamp(env["local_light"].num(base.localLight), 0.0, 1.0);
    fd.clouds = (float)env["clouds"].num(base.clouds);
    fd.realSky = env["real_sky"].boolean(false);
    fd.dust = (float)std::clamp(env["dust"].num(1), 0.0, 20.0);
    if (const std::string pic = env["sky_picture"].str(); !pic.empty())
        callNative("sky_picture", {vm.strv(pic), Value::num(env["sky_turn"].num(0)), Value::num(env["sky_power"].num(1)), Value::num(env["sky_ground"].num(0)), Value::num(env["sky_ground_size"].num(40)), Value::boolean(env["sky_sun"].boolean(true))});
    else fd.panorama = nullptr;
    fd.eye = (float)std::clamp(env["auto_exposure"].num(0), 0.0, 1.0);
    fd.skyLight = (float)env["sky_light"].num(base.skyLight);
    fd.reflections = (float)env["reflections"].num(base.reflections);
    fd.tone = env["tone"].str("agx") == "aces" ? 0 : 1;
    fd.contrast = (float)env["contrast"].num(base.contrast);
    fd.saturation = (float)env["saturation"].num(base.saturation);
    fd.grain = (float)env["grain"].num(base.grain);
    fd.look = lookIndex(env["look"].str());
    fd.lookPower = (float)std::clamp(env["look_power"].num(1), 0.0, 1.0);
    fd.halation = (float)std::clamp(env["halation"].num(0), 0.0, 1.0); fd.flare = (float)std::clamp(env["flare"].num(0), 0.0, 1.0);
    fd.streaks = (float)std::clamp(env["streaks"].num(0), 0.0, 1.0); fd.fringe = (float)std::clamp(env["fringe"].num(0), 0.0, 1.0);
    if (!env["smoothing"].isStr() || !fd.smoothBy(env["smoothing"].str())) fd.smoothBy(env["smoothing"].boolean(true) ? "taa" : "off");
    { const int l = (int)env["smoothing_level"].num(0); fd.smoothLevel = l == 2 || l == 4 || l == 8 || l == 16 ? l : 0; }
    fd.sharpness = (float)env["sharpness"].num(base.sharpness);
    fd.focus = (float)std::clamp(env["focus"].num(5), 0.0, 1e5); fd.focusBlur = (float)std::clamp(env["focus_blur"].num(0), 0.0, 1.0); fd.motionBlur = (float)std::clamp(env["motion_blur"].num(0), 0.0, 1.0);
    fd.sunDisc = env["sun_disc"].boolean(true);
}


void Engine::applyEntityJson(int id, const Json& j) {
    VM& vm = *vmp;
    Entity* e = findById(id);
    if (!e) return;
    auto& f = e->inst->fields;
    auto setv = [&](const char* k, Value v) { f[vm.str(k)] = v; };
    auto trip = [&](const Json& a, const char* x, const char* y, const char* z) {
        if (a.isArr() && a.size() == 3) { setv(x, Value::num(a[0].num())); setv(y, Value::num(a[1].num())); setv(z, Value::num(a[2].num())); }
    };
    trip(j["pos"], "x", "y", "z");
    trip(j["rot"], "rx", "ry", "rz");
    trip(j["scale"], "sx", "sy", "sz");
    if (j.has("shape")) {
        std::string sh = j["shape"].str("cube");
        for (int i = 0; i < MESH_BUILTIN_COUNT; i++) if (sh == SHAPES[i]) e->mesh = i;
        setv("shape", vm.strv(sh));
    }
    for (const char* k : {"color", "body", "name", "tag", "pattern", "pattern_color", "script", "model", "texture", "normal_map", "height_map", "surface_map", "animation",
                          "light", "light_color", "collider", "parent_bone", "sound", "effect", "effect_color", "animator"})
        if (j.has(k)) setv(k, j[k].isStr() && j[k].str().empty() ? Value::nil() : jsonToValue(j[k]));
    for (const char* k : {"roughness", "metal", "emissive", "glow", "ground", "coat", "light_through", "velvet", "glass", "bend", "flakes", "relief", "pattern_scale", "gravity", "bounce", "friction", "uv_scale", "uv_size", "intensity", "range",
                          "spot_angle", "mass", "sound_volume", "sound_range", "damping", "spin_damping",
                          "waves", "wave_length", "wave_dir", "foam", "clear", "floats", "wake", "flow", "effect_amount", "effect_size", "effect_speed", "effect_start"})
        if (j.has(k)) setv(k, Value::num(j[k].num()));
    for (const char* k : {"visible", "shadow", "trigger", "lit", "sound_loop", "fast", "upright", "shadow_catcher", "flat_mirror", "weathered"})
        if (j.has(k)) setv(k, Value::boolean(j[k].boolean(true)));
    // a lamp or smoke that says nothing of being seen is what spawn("light") makes: only its light, not the shape at its place. One that glows itself, or has a model, is a thing
    if (!j.has("visible") && (!j["light"].str().empty() || !j["effect"].str().empty()) && j["model"].str().empty() && j["emissive"].num(0) <= 0) setv("visible", Value::boolean(false));
    if (j.has("material")) {
        const std::string n = j["material"].str();
        setv("material", n.empty() ? Value::nil() : vm.strv(n));
        if (project["materials"].has(n)) wear(e, project["materials"][n]);
    }
    // the animation changed in the editor → the new clip shows at once
    if (j.has("animation")) e->modelName = "\x01";
    const Json& props = j["props"];
    if (props.isObj()) for (auto& [k, v] : props.fields()) f[vm.str(k)] = jsonToValue(v);
}

void Engine::addEntityJson(const Json& j) {
    VM& vm = *vmp;
    Value inst = callNative("spawn", {vm.strv(j["shape"].str("cube"))});
    auto* in = (ObjInst*)inst.o();
    int id = (int)j["id"].num(0);
    in->fields[vm.str("_id")] = Value::num(id);
    byId[id] = (Entity*)in->host;
    applyEntityJson(id, j);
    // Parent (by id) – set in loadProject after all objects have been made
}

void Engine::removeEntities(const std::vector<int>& ids) {
    for (int id : ids) if (Entity* e = findById(id)) e->dead = true;
    destroyMarked();
}

void Engine::linkParent(int id, int parent) {
    Entity *me = findById(id), *par = parent ? findById(parent) : nullptr;
    if (me) me->inst->fields[vmp->str("parent")] = par ? Value::obj(par->inst) : Value::nil();
}

std::string Engine::loadProject(const Json& proj, bool edit, const std::string& sceneName) {
    err.clear();
    editMode = edit;
    VM& vm = *vmp;
    try {
        if (proj["format"].str() != "vx-project") throw std::runtime_error("This is not a VX project (no \"format\": \"vx-project\")");
        std::string sn = sceneName.empty() ? proj["settings"]["start_scene"].str("main") : sceneName;
        project = proj;
        this->sceneName = sn;
        allowDownloads(proj["settings"]);
        embedded.clear();
        for (auto& [name, a] : proj["assets"].fields())
            if (a["data"].isStr()) embedded[name] = assets::base64Decode(a["data"].str());
        const Json& scene = proj["scenes"][sn];
        if (!scene.isObj()) throw std::runtime_error("There is no scene '" + sn + "'");
        if (proj["settings"].has("screen_width")) virtW = (float)proj["settings"]["screen_width"].num(360);
        applyEnvironment(scene["environment"]);
        // Scripts: every file except main.vx (behaviour classes), main.vx last (start/update/draw)
        const Json& scripts = proj["scripts"];
        if (!edit) {
            for (auto& [name, code] : scripts.fields()) {
                if (name == "main.vx") continue;
                try { vm.run(code.str(), name); } catch (vx::VxError& e) { throw std::runtime_error(name + ": " + e.full()); }
            }
            // visual scripts → classes Graph_<name>
            for (auto& [name, g] : proj["graphs"].fields()) {
                std::string gerr, code = visual::compile(name, g, gerr, traceGraphs);
                if (!gerr.empty()) throw std::runtime_error("graph " + name + ": " + gerr);
                try { vm.run(code, "graph " + name); } catch (vx::VxError& e) { throw std::runtime_error("graph " + name + ": " + e.full()); }
            }
        } else {
            for (auto& [name, code] : scripts.fields()) {
                std::string c = vx::VM::check(code.str());
                if (!c.empty()) logLines.push_back(name + ": " + c);
            }
        }
        for (auto& e : scene["entities"].items()) addEntityJson(e);
        // hierarchy and behaviours
        for (auto& e : scene["entities"].items()) {
            int pid = (int)e["parent"].num(0);
            Entity* me = findById((int)e["id"].num(0));
            if (!me) continue;
            if (pid) if (Entity* par = findById(pid)) me->inst->fields[vm.str("parent")] = Value::obj(par->inst);
            attachScript(me, e["script"].str());
        }
        if (!edit) startSounds(scene["entities"]);
        if (!edit && scripts.has("main.vx")) {
            try { vm.run(scripts["main.vx"].str(), "main.vx"); } catch (vx::VxError& e) { throw std::runtime_error("main.vx: " + e.full()); }
        }
    } catch (vx::VxError& e) {
        err = e.full();
    } catch (std::exception& e) {
        err = e.what();
    }
    if (edit) started = true;   // start() is not called in the editor
    return err;
}

int Engine::pick(float px, float py) {
    if (!fd.has3D) return 0;
    sync();
    float x = 2 * px / fd.width - 1, y = 1 - 2 * py / fd.height;
    // inverse of the projection: direction of the ray in camera space
    float t = 1.0f / std::tan(fov * 0.0087266463f), aspect = (float)fd.width / std::max(1, fd.height);
    V3 dirCam(x * aspect / t, y / t, -1);
    V3 f = (camTarget - camPos).norm(), up = camUp;
    if (std::fabs(f.dot(up)) > 0.999f) up = V3(0, 0, 1);
    V3 r = f.cross(up).norm(), u = r.cross(f);
    V3 d = (r * dirCam.x + u * dirCam.y + f * -dirCam.z).norm();
    Entity* best = nullptr;
    float bt = 1e9f;
    for (auto& e : ents) {
        if (e->dead || (!e->visible && e->effect < 0) || (!locked.empty() && locked.count((int)fieldNum(*vmp, e->inst, "_id", 0)))) continue;
        V3 mn = e->aabbMin(), mx = e->aabbMax();
        float t0 = 0, t1 = bt;
        bool hit = true;
        for (int ax = 0; ax < 3 && hit; ax++) {
            float oo = ax == 0 ? camPos.x : ax == 1 ? camPos.y : camPos.z, dd = ax == 0 ? d.x : ax == 1 ? d.y : d.z;
            float lo = ax == 0 ? mn.x : ax == 1 ? mn.y : mn.z, hi = ax == 0 ? mx.x : ax == 1 ? mx.y : mx.z;
            if (std::fabs(dd) < 1e-8f) { if (oo < lo || oo > hi) hit = false; continue; }
            float ta = (lo - oo) / dd, tb = (hi - oo) / dd;
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta); t1 = std::min(t1, tb);
            if (t0 > t1) hit = false;
        }
        if (hit && lands.count(e->model)) hit = rayLand(*e, camPos, d, t0, t1, t0);
        // planes are "behind" objects – they are picked only when nothing else was hit
        if (hit && e->model < 0 && (e->mesh == MESH_PLANE || e->mesh == MESH_WATER)) t0 += 1000;
        if (hit && e->model < 0 && e->mesh == MESH_DECAL) t0 += 500;
        if (hit && t0 < bt) { bt = t0; best = e.get(); }
    }
    return best ? (int)fieldNum(*vmp, best->inst, "_id", 0) : 0;
}

std::vector<std::string> Engine::takeAudio() { std::vector<std::string> a; a.swap(audio); return a; }

/** The names of the fields that sync() reads, looked up once and kept: called when the engine is made. */
void Engine::nameFields() {
    static const char* const NAMES[] = {"x", "y", "z", "rx", "ry", "rz", "sx", "sy", "sz", "vx", "vy", "vz", "gravity", "bounce", "friction", "spin_x", "spin_y", "spin_z", "damping", "spin_damping", "floats", "fast", "upright", "emissive", "visible", "shadow", "lit", "roughness", "metal", "pattern_scale", "coat", "light_through", "velvet", "uv_scale", "mass", "trigger", "waves", "wave_length", "wave_dir", "foam", "clear", "intensity", "range", "spot_angle", "_scripts", "pattern_color", "color", "parent", "light_color", "pattern", "body", "model", "animation", "texture", "normal_map", "light", "collider", "parent_bone", "relief", "height_map", "glass", "bend", "flakes", "effect", "effect_amount", "effect_size", "effect_speed", "effect_color", "shadow_catcher", "glow", "ground", "animator", "surface_map", "uv_size", "flat_mirror", "weathered", "wake", "liquid", "flow"};
    for (const char* n : NAMES) { fieldNames.push_back(vmp->str(n)); vmp->roots.push_back(Value::obj(fieldNames.back())); }
}

void Engine::sync() { for (auto& e : ents) sync(e.get()); }

void Engine::sync(Entity* e) {
    if (e->dead) return;
    VM& vm = *vmp;
    static const char* bodies[] = {"none", "dynamic", "static", "kinematic", "character"};
    vx::ObjStr* const* S = fieldNames.data();
    ObjInst* in = e->inst;
    const auto F = [&](int k, double def) { const size_t at = in->fields.index(S[k]); if (at == in->fields.size()) return def; const Value& v = in->fields.read(at); return v.isNum() ? v.n() : v.isBool() ? (v.b() ? 1.0 : 0.0) : def; };
    const auto text = [&](int k) -> const std::string* { const size_t at = in->fields.index(S[k]); if (at == in->fields.size()) return nullptr; const Value& v = in->fields.read(at); return v.isObj() && v.o()->type == vx::OT::Str ? &((ObjStr*)v.o())->s : nullptr; };
    // all the rest only when a field is another one than before; a list (a colour) may change inside, so that it is always read
    uint64_t h = 1469598103934665603ull ^ in->fields.size();
    bool plain = !(e->modelName.size() == 1 && e->modelName[0] == 1) && !lands.count(e->model);
    for (size_t n = in->fields.size(), q = 0; q < n && plain; q++) {
        const Value& v = in->fields.read(q);
        h = (h ^ v.w) * 1099511628211ull; h ^= h >> 31;
        if (v.isObj()) if (const auto type = v.o()->type; type != vx::OT::Str && type != vx::OT::Inst && !(type == vx::OT::List && in->fields.index(S[44]) == q)) plain = false;
    }
    if (editMode && plain && h == e->seen) return;          // nothing but the fields moves things here
    e->pos = V3((float)F(0, 0), (float)F(1, 0), (float)F(2, 0));
    e->rot = V3((float)F(3, 0), (float)F(4, 0), (float)F(5, 0));
    e->scale = V3((float)F(6, 1), (float)F(7, 1), (float)F(8, 1));
    e->vel = V3((float)F(9, 0), (float)F(10, 0), (float)F(11, 0));
    e->spin = V3((float)F(15, 0), (float)F(16, 0), (float)F(17, 0));
    {
        if (plain && h == e->seen) return;
        e->seen = plain ? h : 0;
    }
    e->grav = (float)F(12, 1);
    e->bounce = (float)F(13, 0);
    e->friction = (float)F(14, 0.6);
    e->damping = (float)F(18, 0);
    e->spinDamping = (float)F(19, 0.05);
    e->floats = (float)std::clamp(finite(F(20, 1)), 0.0, 10.0);
    e->fast = F(21, 0) != 0;
    e->upright = (int)F(22, -1);
    { auto sc = in->fields.find(S[44]); e->hasScripts = sc != in->fields.end() && sc->second.isObj(); }
    e->emissive = (float)F(23, 0);
    e->glow = (float)std::clamp(finite(F(69, 1)), 0.0, 100.0);
    e->ground = (float)std::clamp(finite(F(70, 0)), 0.0, 1000.0);
    e->visible = F(24, 1) != 0;
    e->shadow = F(25, e->mesh == MESH_PLANE || e->mesh == MESH_DISC || e->mesh == MESH_WATER || e->mesh == MESH_DECAL ? 0 : 1) != 0;
    e->lit = F(26, 1) != 0;
    e->catcher = F(68, 0) != 0;
    e->flatMirror = F(74, 0) != 0;
    e->weathered = F(75, 1) != 0;
    e->flow = (float)std::clamp(finite(F(78, 0)), 0.0, 10000.0);
    { const std::string* l = text(77); e->liquid = l && !l->empty() ? liquids.kind(*l) : -1; }
    e->wake = (float)std::clamp(finite(F(76, -1)), -1.0, 10.0);
    // a map of the surface has its own roughness and metal, the numbers then multiply them
    { const std::string* sm = text(72); const std::string& now = sm ? *sm : std::string(); if (now != e->surfaceName) { e->surfaceName = now; e->surfaceTex = textureIndex(now, false); } }
    e->mat.rough = (float)F(27, e->surfaceTex >= 0 ? 1 : 0.6);
    e->mat.metal = (float)F(28, e->surfaceTex >= 0 ? 1 : 0);
    e->mat.patScale = (float)F(29, 1);
    e->mat.coat = (float)F(30, -1); e->mat.thin = (float)F(31, -1); e->mat.velvet = (float)F(32, -1); e->mat.glass = (float)F(60, -1); e->mat.bend = (float)F(61, -1); e->mat.flakes = (float)F(62, -1);      // below 0: as the model has it
    e->mat.pattern = 0;
    e->uvScale = (float)F(33, 1);
    e->uvSize = (float)std::clamp(finite(F(73, 0)), 0.0, 10000.0);
    e->mass = (float)std::max(0.01, F(34, 1));
    e->trigger = F(35, 0) != 0;
    if (const std::string* pat = text(49)) {
        static const char* names[] = {"", "checker", "grid", "noise", "stripes", "bricks", "wood", "tiles", "stone", "concrete", "metal"};
        for (int i = 1; i < 11; i++) if (*pat == names[i]) e->mat.pattern = i;
    }
    auto pc = in->fields.find(S[45]);
    if (pc != in->fields.end()) { try { e->mat.patColor = parseColor(vm, pc->second); } catch (vx::VxError& er) { scriptError(er.what()); } }
    else e->mat.patColor = Color{0, 0, 0, 0.25f};
    auto it = in->fields.find(S[46]);
    try { e->color = it == in->fields.end() ? Color{} : parseColor(vm, it->second); } catch (vx::VxError& er) { scriptError(er.what()); }
    e->body = 0;
    if (const std::string* b = text(50)) for (int i = 0; i < 5; i++) if (*b == bodies[i]) e->body = i;
    auto pt = in->fields.find(S[47]);
    e->parent = (pt != in->fields.end() && pt->second.isObj() && pt->second.o()->type == vx::OT::Inst && ((ObjInst*)pt->second.o())->host)
                    ? (Entity*)((ObjInst*)pt->second.o())->host : nullptr;
    if (e->parent && e->parent->dead) e->parent = nullptr;
    // model 3D
    const std::string* mn = text(51);
    std::string want = mn ? *mn : "";
    if (want != e->modelName) {
        e->modelName = want;
        e->model = modelIndex(want);
        e->anim = {}; e->prevAnim = {}; e->fadeLen = 0;
        e->nodeWorld.clear();
        e->animDirty = true;
        if (const ModelAsset* m = model(e->model)) {
            // automatic animation from the field "animation" (editor / project)
            if (const std::string* an = text(52))
                for (size_t i = 0; i < m->clips.size(); i++) if (m->clips[i].name == *an) e->anim = Entity::Track{(int)i, 0, 1, true, 1};
        }
    }
    if (const std::string* an = text(71); (an ? *an : "") != e->animatorName) useAnimator(e, an ? *an : "");
    if (const ModelAsset* m = model(e->model)) { e->lmin = m->bmin; e->lmax = m->bmax; }
    else if (e->mesh == MESH_WATER) {
        e->lmin = {-0.5f, -0.02f, -0.5f}; e->lmax = {0.5f, 0.02f, 0.5f};
        e->waves = std::clamp((float)finite(F(36, 0.25)), 0.0f, 20.0f);
        e->waveLength = std::clamp((float)finite(F(37, 9)), 0.5f, 500.0f);
        e->waveDir = (float)finite(F(38, 35)) * 0.0174533f;
        e->foam = std::clamp((float)finite(F(39, 0.8)), 0.0f, 2.0f);
        e->clearness = std::clamp((float)finite(F(40, 4)), 0.05f, 100.0f);
        e->body = 0;
    } else if (e->mesh == MESH_DECAL) { e->lmin = {-0.5f, -0.5f, -0.5f}; e->lmax = {0.5f, 0.5f, 0.5f}; e->body = 0; }
    else if (e->mesh == MESH_PLANE) { e->lmin = {-0.5f, -0.25f, -0.5f}; e->lmax = {0.5f, 0.0f, 0.5f}; }
    else { e->lmin = {-0.5f, -0.5f, -0.5f}; e->lmax = {0.5f, 0.5f, 0.5f}; }
    // textures on shapes and models
    const std::string* tn = text(53);
    std::string tw = tn ? *tn : "";
    if (tw != e->texName) { e->texName = tw; e->tex = textureIndex(tw, true); }
    const std::string* nn = text(54);
    std::string nw = nn ? *nn : "";
    const std::string* hn = text(59);
    const std::string high = hn ? *hn : "";
    // the surfaces that the engine makes have a body: their relief comes along by itself
    if (nw.empty() && high.empty() && e->tex >= 0 && std::find(surfaceNames().begin(), surfaceNames().end(), tw) != surfaceNames().end()) nw = tw;
    if (nw + "|" + high != e->normalName) { e->normalName = nw + "|" + high; e->normalTex = reliefIndex(nw, high); }
    e->mat.relief = e->normalTex >= 0 && texList[(size_t)e->normalTex].deep ? (float)std::clamp(finite(F(58, 0.5)), 0.0, 1.0) : 0;
    // light
    e->light = 0;
    if (const std::string* l = text(55)) e->light = *l == "point" ? 1 : *l == "spot" ? 2 : 0;
    if (e->light) {
        auto lc = in->fields.find(S[48]);
        try { e->lightColor = lc == in->fields.end() ? e->color : parseColor(vm, lc->second); } catch (vx::VxError& er) { scriptError(er.what()); }
        e->intensity = (float)F(41, 1);
        e->range = (float)std::max(0.1, F(42, 10));
        e->spotAngle = (float)std::max(1.0, std::min(170.0, F(43, 35)));
    }
    // smoke, fire, sparks
    { const std::string* what = text(63); const int kind = what ? effectIndex(*what) : -1; if (kind != e->effect) { e->effect = kind; e->been.clear(); e->cloud.reset(); } }
    if (e->effect >= 0) {
        e->effectAmount = (float)std::clamp(finite(F(64, 1)), 0.0, 10.0); e->effectSize = (float)std::clamp(finite(F(65, 1)), 0.01, 100.0); e->effectSpeed = (float)std::clamp(finite(F(66, 1)), 0.05, 20.0);
        const auto c = in->fields.find(S[67]);
        e->effectTinted = c != in->fields.end() && !c->second.isNil();
        if (e->effectTinted) try { e->effectColor = parseColor(vm, c->second); } catch (vx::VxError& er) { scriptError(er.what()); }
    }
    // collider
    e->collider = 0;
    if (const std::string* c = text(56)) e->collider = *c == "sphere" ? 1 : *c == "capsule" ? 2 : *c == "none" ? 3 : *c == "mesh" ? 4 : *c == "hull" ? 5 : 0;
    else if (e->model < 0 && e->mesh == MESH_SPHERE) e->collider = 1;
    else if ((e->model < 0 && e->mesh == MESH_CAPSULE) || e->body == 4) e->collider = 2;
    else if (e->model >= 0 && e->body) { const ModelAsset* m = model(e->model); e->collider = m && !m->skins.empty() ? 0 : e->body == 1 ? 5 : 4; }
    else if (e->model < 0 && (e->mesh == MESH_CONE || e->mesh == MESH_PYRAMID || e->mesh == MESH_CYLINDER)) e->collider = 5;
    else if (e->model < 0 && e->mesh == MESH_TORUS) e->collider = e->body == 1 ? 5 : 4;
    const std::string* bn = text(57);
    e->boneName = bn ? *bn : "";
}

// ====================================================================== physics (done by src/physics) and what scripts hear of it

void Engine::physics(float step) {
    VM& vm = *vmp;
    std::vector<Entity*> bodies;
    bodies.reserve(ents.size());
    for (auto& e : ents) bodies.push_back(e.get());
    water(step);
    phys.step(bodies, gravity, step);
    flowLiquids(step);
    auto set = [&](Entity* e, const char* x, const char* y, const char* z, V3 v) { auto& f = e->inst->fields; f[vm.str(x)] = Value::num(v.x); f[vm.str(y)] = Value::num(v.y); f[vm.str(z)] = Value::num(v.z); };
    for (Entity* e : bodies) {
        if (e->dead) continue;
        if (e->body == 1 || e->body == 3 || e->body == 4 || e->wheel || e->limp) set(e, "x", "y", "z", e->pos);
        if (e->body == 1 || e->body == 3 || e->wheel) set(e, "rx", "ry", "rz", e->rot);
        if (e->body == 1 || e->body == 4 || e->limp) {
            set(e, "vx", "vy", "vz", e->vel);
            e->inst->fields[vm.str("on_ground")] = Value::boolean(e->onGround);
        }
        if (e->body == 1 && !e->limp) set(e, "spin_x", "spin_y", "spin_z", e->spin);
    }
    bodies.erase(std::remove_if(bodies.begin(), bodies.end(), [](Entity* e) { return e->contacts.empty() && e->hadContacts.empty() && e->triggerNow.empty() && e->triggerPrev.empty(); }), bodies.end());
    // Events for scripts: on_collision, on_trigger_enter, on_trigger_exit
    auto fire = [&](Entity* e, const char* name, const std::vector<Entity*>& others) -> bool {
        if (others.empty()) return true;
        auto it = e->inst->fields.find(vm.str("_scripts"));
        if (it == e->inst->fields.end() || !it->second.isObj()) return true;
        auto scripts = ((ObjList*)it->second.o())->v;
        for (Value s : scripts) {
            Value* m = ((ObjInst*)s.o())->cls->lookup(vm.str(name));
            if (!m) continue;
            for (Entity* o : others) {
                if (o->dead || !o->inst) continue;
                try { Value arg = Value::obj(o->inst); vm.call(Value::obj(vm.alloc<vx::ObjBound>(s, *m)), {arg}); }
                catch (vx::VxError& er) { scriptError(er.full()); return false; }
            }
        }
        return true;
    };
    for (Entity* e : bodies) {
        std::vector<Entity*> hits, left;
        for (Entity* o : e->contacts) if (std::find(e->hadContacts.begin(), e->hadContacts.end(), o) == e->hadContacts.end()) hits.push_back(o);
        for (Entity* o : e->hadContacts) if (std::find(e->contacts.begin(), e->contacts.end(), o) == e->contacts.end()) left.push_back(o);
        e->hadContacts = e->contacts;
        if (!fire(e, "on_collision_enter", hits) || !fire(e, "on_collision", e->contacts) || !fire(e, "on_collision_exit", left)) return;
        std::vector<Entity*> enter, exit;
        for (Entity* o : e->triggerNow) if (std::find(e->triggerPrev.begin(), e->triggerPrev.end(), o) == e->triggerPrev.end()) enter.push_back(o);
        for (Entity* o : e->triggerPrev) if (std::find(e->triggerNow.begin(), e->triggerNow.end(), o) == e->triggerNow.end()) exit.push_back(o);
        if (!fire(e, "on_trigger_enter", enter) || !fire(e, "on_trigger_exit", exit)) return;
        if (!e->triggerNow.empty() && !fire(e, "on_trigger_stay", e->triggerNow)) return;
    }
}

void Engine::destroyMarked() {
    std::unordered_set<Entity*> dead;
    for (auto& e : ents) if (e->dead) dead.insert(e.get());
    if (dead.empty()) return;
    for (auto it = byId.begin(); it != byId.end();) it = dead.count(it->second) ? byId.erase(it) : std::next(it);
    if (follow && dead.count(follow)) follow = nullptr;
    if (playing && playing->follow && dead.count(playing->follow)) playing->follow = nullptr;
    // The script object lives on in the VM (other scripts may hold it) but loses its connection to the engine.
    for (Entity* e : dead) if (e->inst) e->inst->host = nullptr;
    for (auto& p : positional) if (p.e && dead.count(p.e)) { mix.stop(p.id); p.e = nullptr; }
    positional.erase(std::remove_if(positional.begin(), positional.end(), [](const Positional& p) { return !p.e; }), positional.end());
    for (Entity* e : dead) { phys.remove(e); walks.erase(e); }
    for (auto& [e, w] : walks) if (w.whom && dead.count(w.whom)) { w.whom = nullptr; }
    for (auto& e : ents) if (e->limbs) for (auto& g : e->limbs->goals) if (g.whom && dead.count(g.whom)) { g.at = V3(g.whom->pos.x, g.whom->pos.y, g.whom->pos.z) + g.at; g.whom = nullptr; g.away = true; }
    for (auto& e : ents) {
        if (e->dead) continue;
        if (e->parent && dead.count(e->parent)) e->parent = nullptr;
        for (auto* c : {&e->contacts, &e->hadContacts, &e->triggerNow, &e->triggerPrev})
            c->erase(std::remove_if(c->begin(), c->end(), [&](Entity* x) { return dead.count(x) > 0; }), c->end());
    }
    ents.erase(std::remove_if(ents.begin(), ents.end(), [](auto& e) { return e->dead; }), ents.end());
}

void Engine::updatePad() {
    pad = {};
    float W = fd.virtW, H = fd.virtH;
    for (auto& k : input.keysDown) {
        if (k == "left" || k == "a") pad.left = true;
        if (k == "right" || k == "d") pad.right = true;
        if (k == "up" || k == "w") pad.up = true;
        if (k == "down" || k == "s") pad.down = true;
        if (k == "space" || k == "z" || k == "enter") pad.a = true;
        if (k == "x" || k == "shift") pad.b = true;
    }
    pad.a = pad.a || input.a;
    pad.b = pad.b || input.b;
    float sx = input.stickX, sy = input.stickY;
    if (padOn && touchUi) {
        // left half of the bottom of the screen = stick, right = buttons
        float cx = W * 0.2f, cy = H - W * 0.22f, rad = W * 0.13f;
        float bx = W * 0.84f, by = H - W * 0.2f, br = W * 0.085f;
        for (const auto& [x, y, id] : touchesNow) {
            if (x < W * 0.5f && y > H * 0.55f) { sx = std::max(-1.0f, std::min(1.0f, (x - cx) / rad)); sy = std::max(-1.0f, std::min(1.0f, (y - cy) / rad)); }
            if (std::hypot(x - bx, y - by) < br * 1.4f) pad.a = true;
            if (padButtons > 1 && std::hypot(x - (bx - br * 2.3f), y - (by + br * 0.6f)) < br * 1.4f) pad.b = true;
        }
    }
    if (pad.left) sx = -1; if (pad.right) sx = 1; if (pad.up) sy = -1; if (pad.down) sy = 1;
    pad.sx = sx; pad.sy = sy;
    pad.left = pad.left || sx < -0.4f; pad.right = pad.right || sx > 0.4f;
    pad.up = pad.up || sy < -0.4f; pad.down = pad.down || sy > 0.4f;
}

void Engine::drawPad() {
    if (!padOn || !touchUi) return;
    float W = fd.virtW, H = fd.virtH;
    float cx = W * 0.2f, cy = H - W * 0.22f, rad = W * 0.13f;
    circle(cx, cy, rad, 0x30ffffff, 40);
    circle(cx + pad.sx * rad * 0.6f, cy + pad.sy * rad * 0.6f, rad * 0.45f, 0x70ffffff, 32);
    float bx = W * 0.84f, by = H - W * 0.2f, br = W * 0.085f;
    circle(bx, by, br, pad.a ? 0xc0ffffff : 0x50ffffff, 32);
    text("A", bx, by - br * 0.45f, br * 0.9f, 0xff202020, 1);
    if (padButtons > 1) {
        circle(bx - br * 2.3f, by + br * 0.6f, br * 0.85f, pad.b ? 0xc0ffffff : 0x50ffffff, 32);
        text("B", bx - br * 2.3f, by + br * 0.6f - br * 0.4f, br * 0.8f, 0xff202020, 1);
    }
}

// ====================================================================== skeletal animation

/** The figure follows the animator of that name in the project. */
void Engine::useAnimator(Entity* e, const std::string& name) {
    e->animatorName = name;
    e->mind.reset();
    if (name.empty()) return;
    auto& a = animators[name];
    if (!a) {
        try {
            if (!project["animators"].has(name)) throw std::runtime_error("there is none of this name in the project");
            a = Animator::parse(project["animators"][name]);
        } catch (std::exception& x) { const std::string why = x.what(); animators.erase(name); scriptError("animator \"" + name + "\": " + why); return; }
    }
    e->mind = std::make_unique<AnimatorRun>(a);
}

void Engine::animate(Entity* e, float step) {
    const ModelAsset* m = model(e->model);
    if (!m) { e->nodeWorld.clear(); return; }
    size_t n = m->nodes.size();
    std::vector<V3> T(n), S(n);
    std::vector<Quat> R(n);
    if (e->limp && !phys.fallen(e)) e->limp = false;
    for (size_t i = 0; i < n; i++) { T[i] = m->nodes[i].t; R[i] = m->nodes[i].r; S[i] = m->nodes[i].s; }
    auto advance = [&](Entity::Track& tr) {
        if (tr.clip < 0 || tr.clip >= (int)m->clips.size()) return;
        float dur = std::max(1e-4f, m->clips[tr.clip].duration);
        tr.time += step * tr.speed;
        if (tr.loop) { tr.time = std::fmod(tr.time, dur); if (tr.time < 0) tr.time += dur; }
        else tr.time = std::max(0.0f, std::min(dur, tr.time));
    };
    const bool thinks = e->mind && !e->mind->off && !e->filmed;
    if (thinks) {
        e->mind->watch(e->pos, e->rot.y, e->onGround, step);
        e->mind->pose(*m, step, T, R, S);
    } else advance(e->anim);
    if (!thinks && e->anim.clip >= 0 && e->anim.clip < (int)m->clips.size()) assets::sampleClip(m->clips[e->anim.clip], e->anim.time, T, R, S);
    if (!thinks && e->fadeLen > 0 && e->prevAnim.clip >= 0 && e->prevAnim.clip < (int)m->clips.size()) {
        advance(e->prevAnim);
        e->fade += step;
        float w = std::min(1.0f, e->fade / e->fadeLen);
        std::vector<V3> T2(n), S2(n);
        std::vector<Quat> R2(n);
        for (size_t i = 0; i < n; i++) { T2[i] = m->nodes[i].t; R2[i] = m->nodes[i].r; S2[i] = m->nodes[i].s; }
        assets::sampleClip(m->clips[e->prevAnim.clip], e->prevAnim.time, T2, R2, S2);
        for (size_t i = 0; i < n; i++) {
            T[i] = T2[i] + (T[i] - T2[i]) * w;
            S[i] = S2[i] + (S[i] - S2[i]) * w;
            R[i] = Quat::slerp(R2[i], R[i], w);
        }
        if (w >= 1) e->fadeLen = 0;
    }
    if (e->riseLen > 0 && e->risen.size() == n && !e->limp) {              // out of the pose in which it lay
        e->rise += step;
        float w = std::clamp(e->rise / e->riseLen, 0.0f, 1.0f);
        if (w >= 1) { e->riseLen = 0; e->risen.clear(); }
        else {
            w = w * w * (3 - 2 * w);
            for (size_t i = 0; i < n; i++) { const auto& o = e->risen[i]; T[i] = o.t + (T[i] - o.t) * w; S[i] = o.s + (S[i] - o.s) * w; R[i] = Quat::slerp(o.r, R[i], w); }
        }
    }
    e->nodeWorld.assign(n, M4::identity());
    std::vector<char> done(n, 0);
    std::function<const M4&(size_t, int)> world = [&](size_t i, int depth) -> const M4& {
        if (done[i]) return e->nodeWorld[i];
        M4 local = trs(T[i], R[i], S[i]);
        int p = m->nodes[i].parent;
        e->nodeWorld[i] = (p >= 0 && p < (int)n && depth < 128) ? world((size_t)p, depth + 1) * local : local;
        done[i] = 1;
        return e->nodeWorld[i];
    };
    for (size_t i = 0; i < n; i++) world(i, 0);
    if (e->limp) {
        const M4 own = M4::translate(e->pos) * M4::rotate(e->rot) * M4::scale(e->scale), back = inverse(own);
        for (M4& x : e->nodeWorld) x = own * x;
        phys.aim(e, e->nodeWorld);
        // bones with a body are where it is, the others hang on them as in the animation
        std::fill(done.begin(), done.end(), 0);
        phys.figure(e, e->nodeWorld, done);
        for (size_t i = 0; i < n; i++) if (done[i]) e->nodeWorld[i] = back * e->nodeWorld[i];
        for (size_t i = 0; i < n; i++) world(i, 0);
    }
    else if (e->limbs) bendLimbs(e, *m, step);
    e->boneNode = -1;
}

void Engine::build3D() {
    fd.items.clear();
    fd.wanted.clear();
    fd.puffs.clear();
    fd.shadows.clear();
    fd.bones.clear();
    fd.lights.clear();
    fd.grounds.clear();
    fd.lines.clear();
    fd.lineColors.clear();
    fd.grid = overlay;
    fd.has3D = scene3D || !ents.empty();
    if (!fd.has3D) return;
    for (auto& e : ents) if (e->model >= 0) animate(e.get(), e->filmed || (editMode && !overlay) ? 0 : dt);
    // World matrices with the hierarchy parent → child (attachment to a bone of the parent's model included)
    for (auto& e : ents) {
        const float now[9] = {e->pos.x, e->pos.y, e->pos.z, e->rot.x, e->rot.y, e->rot.z, e->scale.x, e->scale.y, e->scale.z};
        if (std::memcmp(now, e->placedAs, sizeof now) != 0) { std::memcpy(e->placedAs, now, sizeof now); e->placed = M4::translate(e->pos) * M4::rotate(e->rot) * M4::scale(e->scale); }
        e->world = e->placed;
    }
    std::function<M4(Entity*, int)> parentChain = [&](Entity* e, int depth) -> M4 {
        Entity* p = e->parent;
        if (!p || depth > 32) return M4::identity();
        M4 pm = parentChain(p, depth + 1) * M4::translate(p->pos) * M4::rotate(p->rot);
        if (!e->boneName.empty() && p->model >= 0) {
            const ModelAsset* m = model(p->model);
            for (size_t i = 0; m && i < m->nodes.size() && i < p->nodeWorld.size(); i++)
                if (m->nodes[i].name == e->boneName) { pm = pm * M4::scale(p->scale) * p->nodeWorld[i]; break; }
        }
        return pm;
    };
    for (auto& e : ents) if (e->parent) e->world = parentChain(e.get(), 0) * e->world;
    if (follow && !follow->dead) {
        float ry = camFollowRot ? follow->rot.y * 0.0174533f : 0;
        V3 want = follow->pos + V3(-std::sin(ry) * followDist, followHeight, -std::cos(ry) * followDist);
        float k = std::min(1.0f, followSmooth * dt);
        if (frameNo <= 1) k = 1;
        camPos = camPos + (want - camPos) * k;
        camTarget = camTarget + ((follow->pos + V3(0, 1, 0)) - camTarget) * std::min(1.0f, k * 1.5f);
    }
    float aspect = (float)fd.width / std::max(1, fd.height);
    fd.view = M4::lookAt(camPos, camTarget, camUp);
    fd.proj = M4::perspective(fov, aspect, 0.1f, 500);
    fd.camPos = camPos;
    fd.shadowMap = shadowsOn;
    fd.shadowSize = shadowSize;
    {
        V3 fwd = (camTarget - camPos).norm();
        fd.shadowCenter = camTarget + V3(fwd.x, 0, fwd.z) * (shadowSize * 0.3f);
    }
    // particles
    fd.particles.clear();
    for (auto& p : parts) {
        float t = 1 - p.life / p.maxLife;
        Color c{p.c0.r + (p.c1.r - p.c0.r) * t, p.c0.g + (p.c1.g - p.c0.g) * t, p.c0.b + (p.c1.b - p.c0.b) * t, (p.c0.a + (p.c1.a - p.c0.a) * t) * std::min(1.0f, p.life * 4)};
        float sz = p.size0 + (p.size1 - p.size0) * t;
        fd.particles.insert(fd.particles.end(), {p.pos.x, p.pos.y, p.pos.z, sz, c.r, c.g, c.b, c.a});
    }
    VM& vm = *vmp;
    for (auto& e : ents) {
        const int own = selectedId || !selectedMore.empty() ? (int)fieldNum(vm, e->inst, "_id", 0) : 0;
        const bool sel = own && (own == selectedId || selectedMore.count(own));
        if (e->light) {
            Light L;
            L.pos = V3(e->world.m[12], e->world.m[13], e->world.m[14]);
            L.dir = e->world.dir(V3(0, 0, 1)).norm();
            L.color = e->lightColor;
            L.intensity = e->intensity;
            L.shadow = e->shadow;
            L.range = e->range;
            L.type = e->light == 2 ? 1 : 0;
            if (L.type == 1) { L.outer = std::cos(e->spotAngle * 0.5f * 0.0174533f); L.inner = std::cos(e->spotAngle * 0.4f * 0.0174533f); }
            fd.lights.push_back(L);
            if (overlay) {
                // light icon: a small cross, the range for the selected one
                Color c{1, 0.85f, 0.3f, 1};
                for (int ax = 0; ax < 3; ax++) { V3 d(ax == 0 ? 0.3f : 0, ax == 1 ? 0.3f : 0, ax == 2 ? 0.3f : 0); fd.lines.push_back({L.pos - d, L.pos + d}); fd.lineColors.push_back(c); }
                if (sel) for (int i = 0; i < 48; i++) {
                    float a0 = 6.2831853f * i / 48, a1 = 6.2831853f * (i + 1) / 48;
                    fd.lines.push_back({L.pos + V3(std::cos(a0), 0, std::sin(a0)) * L.range, L.pos + V3(std::cos(a1), 0, std::sin(a1)) * L.range}); fd.lineColors.push_back(c);
                    if (L.type == 1) { fd.lines.push_back({L.pos, L.pos + L.dir * L.range}); fd.lineColors.push_back(c); break; }
                }
            }
        }
        if (!e->visible) continue;
        const ModelAsset* m = model(e->model);
        if (const auto land = lands.find(e->model); m && land != lands.end()) {
            const Land& l = *land->second;
            fd.grounds.push_back({l.heightTex, l.paintTex, l.t.n, V3(e->world.m[12], e->world.m[13], e->world.m[14]), l.t.size * e->scale.x, l.low * e->scale.y, l.range * e->scale.y, l.t.grass, l.t.grassHeight, l.t.grassColor});
        }
        if (m) {
            for (size_t ni = 0; ni < m->nodes.size(); ni++) {
                const ModelNode& node = m->nodes[ni];
                if (node.group < 0 || node.group >= (int)m->groups.size()) continue;
                int boneOff = -1, boneCnt = 0;
                M4 mm = e->world * (ni < e->nodeWorld.size() ? e->nodeWorld[ni] : M4::identity());
                if (node.skin >= 0 && node.skin < (int)m->skins.size() && !e->nodeWorld.empty()) {
                    const ModelSkin& sk = m->skins[node.skin];
                    boneOff = (int)(fd.bones.size() / 16);
                    boneCnt = (int)sk.joints.size();
                    for (size_t j = 0; j < sk.joints.size(); j++) {
                        int jn = sk.joints[j];
                        M4 jm = (jn >= 0 && jn < (int)e->nodeWorld.size() ? e->nodeWorld[jn] : M4::identity()) * sk.invBind[j];
                        fd.bones.insert(fd.bones.end(), jm.m, jm.m + 16);
                    }
                    mm = e->world;
                }
                for (const ModelPrim& p : m->groups[node.group]) {
                    Item3D it{p.mesh, mm, e->color, e->emissive, e->lit};
                    it.mat = p.mat >= 0 && p.mat < (int)matList.size() ? matList[p.mat] : Material();
                    if (e->tex >= 0) it.mat.texAlbedo = e->tex;
                    if (e->tex >= 0 && e->emissive > 0 && texList[(size_t)e->tex].drawn) it.mat.texEmissive = e->tex;           // a screen shines with what it shows
                    if (e->normalTex >= 0) { it.mat.texNormal = e->normalTex; it.mat.relief = e->mat.relief; }
                    if (e->surfaceTex >= 0) { it.mat.texMR = it.mat.texOcc = e->surfaceTex; it.mat.rough = e->mat.rough; it.mat.metal = e->mat.metal; }
                    it.mat.ground = e->ground;
                    if (e->ground > 0 && it.mat.texMR < 0) it.mat.texMR = fd.groundTex;
                    it.mat.emissive.r *= e->glow; it.mat.emissive.g *= e->glow; it.mat.emissive.b *= e->glow;
                    it.color = Color{e->color.r * it.mat.base.r, e->color.g * it.mat.base.g, e->color.b * it.mat.base.b, e->color.a * it.mat.base.a};
                    if (e->mat.coat >= 0) it.mat.coat = e->mat.coat;
                    if (e->mat.thin >= 0) it.mat.thin = e->mat.thin;
                    if (e->mat.velvet >= 0) it.mat.velvet = e->mat.velvet;
                    if (e->mat.glass >= 0) it.mat.glass = e->mat.glass;
                    if (e->mat.bend >= 0) it.mat.bend = e->mat.bend;
                    if (e->mat.flakes >= 0) it.mat.flakes = e->mat.flakes;
                    if (e->mat.pattern) { it.mat.pattern = e->mat.pattern; it.mat.patColor = e->mat.patColor; it.mat.patScale = e->mat.patScale; }
                    it.castShadow = e->shadow;
                    it.flat = e->flatMirror; it.clean = !e->weathered;
                    it.id = (uint64_t)(uintptr_t)e.get() * 1024 + ni * 32 + (size_t)(&p - m->groups[node.group].data()) + 1;
                    it.boneOffset = boneOff;
                    it.boneCount = boneCnt;
                    it.selected = sel && editMode;
                    if (it.mat.alpha == 2 || it.color.a < 0.999f || it.mat.glass > 0) it.depth = (V3(mm.m[12], mm.m[13], mm.m[14]) - camPos).len();
                    fd.items.push_back(it);
                }
            }
        } else {
            Item3D it{e->mesh, e->world, e->color, e->emissive, e->lit};
            it.id = (uint64_t)(uintptr_t)e.get() * 1024;
            it.mat = e->mat;
            it.mat.texAlbedo = e->tex;
            if (e->tex >= 0 && e->emissive > 0 && texList[(size_t)e->tex].drawn) it.mat.texEmissive = e->tex;
            it.mat.texNormal = e->normalTex;
            it.mat.texMR = it.mat.texOcc = e->surfaceTex;
            e->uvOf(it.mat);
            it.castShadow = e->shadow;
            it.flat = e->flatMirror; it.clean = !e->weathered;
            it.selected = sel && editMode;
            if (e->catcher && fd.panorama && e->mesh != MESH_WATER && e->mesh != MESH_DECAL) {          // the photograph goes on where it stands, with the shadows of the scene in it
                it.mat = Material();
                it.mat.kind = 4; it.mat.rough = 1; it.mat.texAlbedo = -2;
                it.color = {1, 1, 1, 1}; it.emissive = 0; it.lit = true;
                it.castShadow = false;
            }
            if (e->mesh == MESH_WATER) {
                it.mat = Material();
                it.mat.kind = 2;
                it.mat.extra[0] = e->waves; it.mat.extra[1] = e->waveLength; it.mat.extra[2] = e->waveDir; it.mat.extra[3] = e->foam;
                it.color.a = e->clearness;
                it.castShadow = false;
                it.model = M4::translate(V3(e->world.m[12], e->world.m[13], e->world.m[14])) * M4::scale(V3(e->scale.x, 1, e->scale.z));
                fd.items.push_back(it);
                continue;
            }
            if (e->mesh == MESH_DECAL) {
                it.mat.kind = 3;
                it.castShadow = false;
                if (overlay && sel) {
                    const V3 c = e->world.point(V3(0, 0, 0)), x = e->world.dir(V3(0.5f, 0, 0)), y = e->world.dir(V3(0, 0.5f, 0)), z = e->world.dir(V3(0, 0, 0.5f));
                    const auto corner = [&](int i) { return c + x * (i & 1 ? 1.0f : -1.0f) + y * (i & 2 ? 1.0f : -1.0f) + z * (i & 4 ? 1.0f : -1.0f); };
                    for (int i = 0; i < 8; i++) for (int b = 0; b < 3; b++) if (!(i & (1 << b))) { fd.lines.push_back({corner(i), corner(i | (1 << b))}); fd.lineColors.push_back(Color{1, 0.75f, 0.35f, 1}); }
                }
                fd.items.push_back(it);
                continue;
            }
            if (it.color.a < 0.999f || it.mat.glass > 0) it.depth = (V3(e->world.m[12], e->world.m[13], e->world.m[14]) - camPos).len();
            fd.items.push_back(it);
        }
        if (overlay && sel && (e->body != 0 || e->trigger) && e->collider != 3) {
            // collider outline of the selected object (green as in Unity)
            Shape s = shapeOf(*e);
            Color c{0.45f, 1, 0.45f, 1};
            if (s.kind == 0) {
                V3 h[3] = {s.ax[0] * s.h.x, s.ax[1] * s.h.y, s.ax[2] * s.h.z};
                auto corner = [&](int i) { return s.c + h[0] * (i & 1 ? 1.0f : -1.0f) + h[1] * (i & 2 ? 1.0f : -1.0f) + h[2] * (i & 4 ? 1.0f : -1.0f); };
                for (int i = 0; i < 8; i++) for (int b = 0; b < 3; b++) if (!(i & (1 << b))) { fd.lines.push_back({corner(i), corner(i | (1 << b))}); fd.lineColors.push_back(c); }
            } else {
                V3 a = s.kind == 2 ? s.p0 : s.c, b = s.kind == 2 ? s.p1 : s.c;
                for (int plane = 0; plane < 3; plane++)
                    for (int i = 0; i < 32; i++) {
                        float a0 = 6.2831853f * i / 32, a1 = 6.2831853f * (i + 1) / 32;
                        auto P = [&](float ang, V3 c0) {
                            V3 u = plane == 0 ? s.ax[0] : plane == 1 ? s.ax[1] : s.ax[0], v = plane == 0 ? s.ax[2] : plane == 1 ? s.ax[2] : s.ax[1];
                            if (plane == 1) { u = s.ax[0]; v = s.ax[2]; }
                            return c0 + (u * std::cos(ang) + v * std::sin(ang)) * s.r;
                        };
                        V3 c0 = plane == 1 ? b : a;
                        fd.lines.push_back({P(a0, c0), P(a1, c0)}); fd.lineColors.push_back(c);
                        if (s.kind == 2 && plane == 1) { fd.lines.push_back({P(a0, a), P(a1, a)}); fd.lineColors.push_back(c); }
                    }
                if (s.kind == 2) for (int i = 0; i < 4; i++) {
                    V3 d = (i & 1 ? s.ax[0] : s.ax[2]) * (i & 2 ? s.r : -s.r);
                    fd.lines.push_back({a + d, b + d}); fd.lineColors.push_back(c);
                }
            }
        }
    }
    buildStream();
    buildCover();
    // Shadows: a blob under the object on the nearest surface below (when there is no shadow map)
    if (!shadowsOn) {
        std::vector<Entity*> ground;
        for (auto& e : ents) if (e->visible && (e->body == 2 || e->mesh == MESH_PLANE)) ground.push_back(e.get());
        for (auto& e : ents) {
            if (!e->visible || !e->shadow || fd.shadows.size() > 400) continue;
            V3 p = V3(e->world.m[12], e->world.m[13], e->world.m[14]);
            float bottom = e->aabbMin().y, bestY = -1e9f;
            for (Entity* g : ground) {
                if (g == e.get()) continue;
                V3 mn = g->aabbMin(), mx = g->aabbMax();
                if (p.x < mn.x || p.x > mx.x || p.z < mn.z || p.z > mx.z) continue;
                if (mx.y <= bottom + 0.05f && mx.y > bestY) bestY = mx.y;
            }
            if (bestY < -1e8f) continue;
            float h = bottom - bestY;
            V3 he = e->halfExt();
            float size = std::max(he.x, he.z) * 2 * (1.1f + h * 0.08f);
            float alpha = std::max(0.0f, 0.45f - h * 0.04f);
            if (alpha <= 0.01f) continue;
            fd.shadows.push_back({MESH_DISC, M4::translate(V3(p.x, bestY + 0.02f, p.z)) * M4::scale(V3(size, 1, size)), Color{0, 0, 0, alpha}, 0, false});
        }
    }
    // transparent ones, farthest first
    std::vector<Item3D> clear;
    size_t solid = 0;
    for (size_t i = 0; i < fd.items.size(); i++) {
        if (fd.items[i].depth > 0) { clear.push_back(std::move(fd.items[i])); continue; }
        if (solid != i) fd.items[solid] = std::move(fd.items[i]);
        solid++;
    }
    std::vector<std::pair<float, size_t>> far;
    for (size_t i = 0; i < clear.size(); i++) far.push_back({-clear[i].depth, i});
    std::sort(far.begin(), far.end());
    for (const auto& f : far) fd.items[solid++] = std::move(clear[f.second]);
    buildEffects();
    buildLiquids();
    if (small.awake()) {
        if (!fd.ripples || smallShown != small.changed) { auto p = std::make_shared<std::vector<uint16_t>>(); small.picture(*p, fd.ripplesAt[0], fd.ripplesAt[1]); fd.ripples = p; smallShown = small.changed; fd.ripplesNow++; }
    } else fd.ripples.reset();
}

void Engine::frame(float step, int width, int height, const Input& from) {
    Input in = from;
    dt = std::max(0.0f, std::min(step, 0.1f)) * (editMode ? 1 : pace);
    time += dt;
    frameNo++;
    // the picture rate for shown_fps(), where the platform does not count pictures made between the frames
    countedTime += std::max(0.0f, step);
    countedFrames++;
    if (countedTime >= 0.5f) { countedFps = (float)countedFrames / countedTime; countedTime = 0; countedFrames = 0; }
    keysBefore = std::move(input.keysDown);
    // where there is no mouse the first finger is one, and it stays where it was lifted
    if (!in.mouse[0] && !in.mouse[1] && !in.mouse[2]) {
        if (!in.touches.empty() && in.touches[0].down) { if (!input.mouse[0]) mouseKnown = false; finger = true; in.mouse[0] = true; in.mouseX = in.touches[0].x; in.mouseY = in.touches[0].y; }
        else if (finger && in.mouseX == 0 && in.mouseY == 0) { in.mouseX = input.mouseX; in.mouseY = input.mouseY; }
    }
    if (in.relative) { mouseMoved[0] = in.moveX; mouseMoved[1] = in.moveY; }
    else if (mouseKnown) { mouseMoved[0] = in.mouseX - input.mouseX; mouseMoved[1] = in.mouseY - input.mouseY; }
    mouseKnown = true;
    input = in;
    fd.time = (float)time;
    fd.width = std::max(1, width);
    fd.height = std::max(1, height);
    // 2D units: the shorter side of the screen = screen() (360 by default) – text and HUD have the same size in portrait and landscape
    if (fd.width >= fd.height) { fd.virtH = virtW; fd.virtW = virtW * fd.width / fd.height; }
    else { fd.virtW = virtW; fd.virtH = virtW * fd.height / fd.width; }
    drawOn(-1);
    for (Canvas& c : fd.canvases) c.now = false;
    fd.tris2d.clear();
    fd.batches2d.clear();
    VM& vm = *vmp;
    vm.setGlobal("__time", Value::num(time));
    if (!pendingScene.empty() && !editMode) { std::string n = pendingScene; pendingScene.clear(); loadSceneNow(n); }
    // touch in 2D units
    float k = fd.virtW / fd.width;
    touchesNow.clear();
    tapsNow.clear();
    std::vector<int> ids;
    for (auto& t : in.touches) {
        if (!t.down) continue;
        touchesNow.push_back({t.x * k, t.y * k, t.id});
        ids.push_back(t.id);
        if (std::find(prevTouchIds.begin(), prevTouchIds.end(), t.id) == prevTouchIds.end()) tapsNow.push_back({t.x * k, t.y * k});
    }
    prevTouchIds = ids;
    updatePad();

    if (err.empty() && !editMode) {
        if (!started) { started = true; callHook("start", {}); }
    }
    if (err.empty() && !editMode && (pace > 0 || step <= 0)) {
        callHook("_engine_tick", {});
        callHook("_engine_frame", {Value::num(dt)});
        callHook("update", {Value::num(dt)});
        // behaviours of objects (Behaviour.update)
        for (size_t i = 0; i < ents.size() && err.empty(); i++) {
            Entity* e = ents[i].get();
            if (e->dead) continue;
            auto it = e->inst->fields.find(vm.str("_scripts"));
            if (it == e->inst->fields.end() || !it->second.isObj() || it->second.o()->type != vx::OT::List) continue;
            auto scripts = ((ObjList*)it->second.o())->v;
            for (Value s : scripts) {
                Value* m = ((ObjInst*)s.o())->cls->lookup(vm.str("update"));
                if (!m) continue;
                try { vm.call(Value::obj(vm.alloc<vx::ObjBound>(s, *m)), {Value::num(dt)}); }
                catch (vx::VxError& er) { scriptError(er.full()); break; }
            }
        }
        tickFilm(dt);
        walk(dt);
        buryPieces();
        sync();
        physics(dt);
        flat.step(*vmp, dt, [this](const std::string& m) { scriptError(m); });
        destroyMarked();
        sync();
    }
    if (editMode) { sync(); parts.clear(); }
    for (auto& p : parts) {
        p.life -= dt;
        p.vel.y -= gravity * p.grav * dt;
        p.vel = p.vel * std::max(0.0f, 1.0f - p.drag * dt);
        p.pos += p.vel * dt;
    }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0; }), parts.end());
    build3D();
    if (!positional.empty()) updatePositional();
    if (!editMode) for (auto& [n, l] : labels) text(l.text, l.x, l.y, l.size, l.color, 0);
    if (err.empty() && !editMode) { callHook("_engine_draw", {}); callHook("draw", {}); }
    drawOn(-1);
    if (!editMode || filmShown) drawFilm();
    if (!editMode) drawPad();
    if (!err.empty()) {
        rect(0, 0, fd.virtW, fd.virtH, 0xd0101018);
        text("Error in the game script", 16, 24, 22, 0xff6a6aff, 0);
        // wrapping of the message
        std::string msg = err, lineTxt;
        float y = 60;
        size_t pos = 0;
        while (pos < msg.size() && y < fd.virtH - 30) {
            size_t n = std::min<size_t>(38, msg.size() - pos);
            text(msg.substr(pos, n), 16, y, 16, 0xffeeeeee, 0);
            pos += n;
            y += 22;
        }
    }
}

}  // namespace vxe
