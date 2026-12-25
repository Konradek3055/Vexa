#include "animator.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace vxe {

int Animator::find(const std::string& n) const {
    for (size_t i = 0; i < states.size(); i++) if (states[i].name == n) return (int)i;
    return -1;
}

std::shared_ptr<const Animator> Animator::parse(const Json& j) {
    auto a = std::make_shared<Animator>();
    const auto number = [](const Json& v, float def, float lo, float hi) { const double x = v.num(def); return std::isfinite(x) ? std::clamp((float)x, lo, hi) : def; };
    if (j["states"].fields().size() > 512 || j["transitions"].size() > 4096) throw std::runtime_error("the animator is too large");
    for (const auto& [n, s] : j["states"].fields()) {
        State st;
        st.name = n;
        st.by = s["by"].str();
        st.speed = number(s["speed"], 1, -20, 20);
        st.loop = s["loop"].boolean(true);
        if (const std::string& one = s["clip"].str(); !one.empty()) st.clips.push_back({one, 0});
        for (const Json& c : s["clips"].items()) if (st.clips.size() < 32) st.clips.push_back({c["clip"].str(), number(c["at"], 0, -1e6f, 1e6f)});
        std::stable_sort(st.clips.begin(), st.clips.end(), [](const Clip& x, const Clip& y) { return x.at < y.at; });
        a->states.push_back(std::move(st));
    }
    if (a->states.empty()) throw std::runtime_error("the animator has no states");
    if (const std::string& n = j["start"].str(); !n.empty() && (a->start = a->find(n)) < 0) throw std::runtime_error("the animator begins with a state that does not exist: " + n);
    for (const Json& t : j["transitions"].items()) {
        Transition x;
        const std::string &from = t["from"].str(), &to = t["to"].str();
        x.from = from == "*" || from.empty() ? -1 : a->find(from);
        x.to = a->find(to);
        if ((x.from < 0 && from != "*" && !from.empty()) || x.to < 0) throw std::runtime_error("a transition of the animator leads from or to a state that does not exist: " + from + " → " + to);
        x.fade = number(t["fade"], 0.2f, 0, 30);
        if (t.has("after")) x.after = number(t["after"], 1, 0, 1000);
        for (const Json& c : t["when"].items()) {
            Condition q;
            q.value = c["value"].str();
            const std::string& is = c["is"].str();
            q.is = is == "once" ? 't' : is.empty() ? '>' : is[0];
            if (q.value.empty() || !strchr("><=!t", q.is)) throw std::runtime_error("a condition of the animator needs a value and one of > < = ! once");
            q.than = number(c["than"], 0, -1e9f, 1e9f);
            x.when.push_back(std::move(q));
        }
        if (x.when.empty() && x.after < 0) x.after = 1;                 // without a condition: when the clip is over
        a->transitions.push_back(std::move(x));
    }
    return a;
}

void AnimatorRun::go(int to, float len) {
    if (to < 0 || to >= (int)a->states.size()) return;
    if (len <= 0 || shown.t.empty()) { before = -1; fadeLen = 0; }
    else if (fadeLen > 0) { frozen = shown; before = -2; fade = 0; fadeLen = len; }            // in the middle of another change: from what is seen now
    else { before = state; ranBefore = ran; fade = 0; fadeLen = len; }
    // steps that go on, from walking to running, keep the foot that is on the ground
    const auto &x = a->states[(size_t)state], &y = a->states[(size_t)to];
    ran = x.loop && y.loop && !x.by.empty() && x.by == y.by ? ran - std::floor(ran) : 0;
    state = to;
}

void AnimatorRun::watch(const V3& pos, float turn, bool ground, float dt) {
    if (dt <= 0) return;
    if (moved) {
        const V3 d = pos - last;
        const float k = 1 - std::exp(-dt * 12);
        const auto follow = [&](const char* n, float x) { float& v = values[n]; v += (x - v) * k; if (std::fabs(v) < 1e-4f) v = 0; };
        if (d.len() < 20 + 200 * dt) {                                  // a jump to another place is no movement
            follow("speed", std::sqrt(d.x * d.x + d.z * d.z) / dt);
            follow("up", d.y / dt);
            follow("turn", (std::fmod(turn - lastTurn + 540.0f, 360.0f) - 180) / dt);
        }
    }
    moved = true;
    last = pos;
    lastTurn = turn;
    values["ground"] = ground ? 1.0f : 0.0f;
}

float AnimatorRun::duration(const ModelAsset& m, int n, int& one, int& two, float& w) const {
    const Animator::State& s = a->states[(size_t)n];
    one = two = -1;
    w = 0;
    if (s.clips.empty()) return 1;
    const auto clip = [&](const std::string& c) { for (size_t i = 0; i < m.clips.size(); i++) if (m.clips[i].name == c) return (int)i; return -1; };
    size_t k = 0;
    float x = 0;
    if (!s.by.empty()) if (const auto v = values.find(s.by); v != values.end()) x = v->second;
    while (k + 1 < s.clips.size() && x > s.clips[k + 1].at) k++;
    one = clip(s.clips[k].name);
    if (!s.by.empty() && k + 1 < s.clips.size()) {
        const float span = s.clips[k + 1].at - s.clips[k].at;
        w = span > 0 ? std::clamp((x - s.clips[k].at) / span, 0.0f, 1.0f) : 1;
        if (w > 0) two = clip(s.clips[k + 1].name);
    }
    if (one < 0) { one = two; two = -1; w = 0; }
    const float d1 = one < 0 ? 1 : std::max(1e-3f, m.clips[(size_t)one].duration), d2 = two < 0 ? d1 : std::max(1e-3f, m.clips[(size_t)two].duration);
    if (two < 0) w = 0;
    return d1 + (d2 - d1) * w;
}

static void mix(AnimatorRun::Pose& a, const AnimatorRun::Pose& b, float w) {
    for (size_t i = 0; i < a.t.size() && i < b.t.size(); i++) {
        a.t[i] = a.t[i] + (b.t[i] - a.t[i]) * w;
        a.s[i] = a.s[i] + (b.s[i] - a.s[i]) * w;
        a.r[i] = Quat::slerp(a.r[i], b.r[i], w);
    }
}

void AnimatorRun::sample(const ModelAsset& m, int n, float times, Pose& p) const {
    const size_t c = m.nodes.size();
    const auto rest = [&](Pose& q) { q.t.resize(c); q.r.resize(c); q.s.resize(c); for (size_t i = 0; i < c; i++) { q.t[i] = m.nodes[i].t; q.r[i] = m.nodes[i].r; q.s[i] = m.nodes[i].s; } };
    int one, two;
    float w;
    duration(m, n, one, two, w);
    const bool loop = a->states[(size_t)n].loop;
    const float part = loop ? times - std::floor(times) : std::clamp(times, 0.0f, 1.0f);
    rest(p);
    if (one >= 0) assets::sampleClip(m.clips[(size_t)one], part * m.clips[(size_t)one].duration, p.t, p.r, p.s);
    if (two >= 0 && w > 0) {
        Pose q;
        rest(q);
        assets::sampleClip(m.clips[(size_t)two], part * m.clips[(size_t)two].duration, q.t, q.r, q.s);
        mix(p, q, w);
    }
}

void AnimatorRun::pose(const ModelAsset& m, float dt, std::vector<V3>& T, std::vector<Quat>& R, std::vector<V3>& S) {
    int one, two;
    float w;
    if (dt > 0) {
        for (const Animator::Transition& t : a->transitions) {
            if ((t.from >= 0 ? t.from != state : t.to == state) || (t.after >= 0 && std::fabs(ran) < t.after)) continue;
            bool yes = true;
            for (const auto& c : t.when) {
                const auto v = values.find(c.value);
                const float x = v == values.end() ? 0 : v->second;
                yes &= c.is == '>' ? x > c.than : c.is == '<' ? x < c.than : c.is == '=' ? std::fabs(x - c.than) < 1e-4f : c.is == '!' ? std::fabs(x - c.than) >= 1e-4f : x != 0;
            }
            if (!yes) continue;
            for (const auto& c : t.when) if (c.is == 't') values[c.value] = 0;
            go(t.to, t.fade);
            break;
        }
        const float all = 1e6f;                                         // a figure that stands for days: the number must not grow beyond what a float can hold
        ran += dt * a->states[(size_t)state].speed / duration(m, state, one, two, w);
        if (std::fabs(ran) > all) ran = std::fmod(ran, 1.0f) + 1000;
        if (fadeLen > 0) {
            fade += dt;
            if (before >= 0) ranBefore += dt * a->states[(size_t)before].speed / duration(m, before, one, two, w);
            if (fade >= fadeLen) { fadeLen = 0; before = -1; }
        }
    }
    Pose p;
    sample(m, state, ran, p);
    if (fadeLen > 0) {
        Pose q;
        if (before >= 0) sample(m, before, ranBefore, q); else q = frozen;
        const float k = std::clamp(fade / fadeLen, 0.0f, 1.0f);
        mix(q, p, k * k * (3 - 2 * k));
        p = std::move(q);
    }
    T = p.t; R = p.r; S = p.s;
    shown = std::move(p);
}

}  // namespace vxe
