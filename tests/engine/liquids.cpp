// Undertow without the rest of the engine: a block of water falls into a box, comes to rest and is as high as it has to be; oil comes up through water; a wooden cube is carried and an iron one sinks.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "engine/liquids.h"
using namespace vxe;

static LiquidWall box(V3 at, V3 half) { LiquidWall w; w.type = LiquidWall::Box; w.at = at; w.half = half; w.lo = at - half; w.hi = at + half; return w; }

int main() {
    bool good = true;
    const auto check = [&](const char* what, bool ok, float v) { printf("%s %.3f: %s\n", what, (double)v, ok ? "right" : "WRONG"); good = good && ok; };
    const std::vector<LiquidWall> tank = {box({0, -.5f, 0}, {3, .5f, 3}), box({-1.5f, 1, 0}, {.5f, 2, 3}), box({1.5f, 1, 0}, {.5f, 2, 3}), box({0, 1, -1.5f}, {3, 2, .5f}), box({0, 1, 1.5f}, {3, 2, .5f})};
    Liquids l;
    l.still = [&](V3 lo, V3 hi, std::vector<LiquidWall>& out) { for (const auto& w : tank) if (w.lo.x < hi.x && w.hi.x > lo.x && w.lo.y < hi.y && w.hi.y > lo.y && w.lo.z < hi.z && w.hi.z > lo.z) out.push_back(w); };
    LiquidKind water, oil;
    water.name = "water"; oil.name = "oil"; oil.density = 850; oil.thick = .2f;
    l.kinds = {water, oil};
    l.detail(.06f, 60000);
    const auto high = [&](int kind) { double s = 0; int n = 0; for (size_t i = 0; i < l.count(); i++) if (l.what[i] == kind) { s += l.pos[i].y; n++; } return (float)(s / std::max(1, n)); };
    const auto top = [&] { int n = 0; std::vector<float> y; for (const V3& p : l.pos) y.push_back(p.y); std::sort(y.begin(), y.end()); (void)n; return y.empty() ? 0 : y[y.size() * 99 / 100]; };
    // half a cubic metre in a box of two by two: an eighth of a metre … the block stands in a corner
    l.fill(0, {-.55f, .5f, 0}, {.84f, 1.0f, 1.0f});
    const float litres = l.litres({0, 2, 0}, {4, 4, 4});
    printf("%zu drops, %.0f litres\n", l.count(), (double)litres);
    float ms = 0, most = 0; int frames = 0;
    for (int i = 0; i < 700 && l.awake(); i++) { l.step(1 / 60.0f, 9.81f); ms += l.ms; most = std::max(most, l.ms); frames++; }
    printf("%d frames, %.2f ms on the average, %.2f at most\n", frames, (double)(ms / (float)frames), (double)most);
    const float want = litres / 1000 / 4;
    check("height", std::abs(top() + .03f - want) < want * .2f, (top() + .03f) / want);
    check("nothing lost", std::abs(l.litres({0, 1, 0}, {1.05f, 1.2f, 1.05f}) - litres) < litres * .002f, l.litres({0, 1, 0}, {1.05f, 1.2f, 1.05f}));
    check("it comes to rest", !l.awake(), (float)frames / 60);
    // a stream lands in the box and does not burst
    l.clear();
    for (int i = 0; i < 180; i++) { l.pour(0, {0, 1.5f, 0}, {0, -1, 0}, 1.3f, 21.0f / 60, .14f); l.step(1 / 60.0f, 9.81f); }
    float wild = 0;
    for (const V3& p : l.pos) wild = std::max(wild, p.y);
    check("a stream stays together", wild < 1.6f && l.litres({0, 1, 0}, {1.05f, 1.2f, 1.05f}) > 62, l.litres({0, 1, 0}, {1.05f, 1.2f, 1.05f}));
    l.clear();
    l.fill(1, {0, .09f, 0}, {1.9f, .18f, 1.9f}); l.fill(0, {0, .27f, 0}, {1.9f, .18f, 1.9f});
    for (int i = 0; i < 1100; i++) l.step(1 / 60.0f, 9.81f);
    check("oil over water", high(1) > high(0) + .005f, high(1) - high(0));
    // cubes: a body of its own here
    for (const float density : {500.0f, 4000.0f}) {
        l.clear(); l.fill(0, {0, .4f, 0}, {1.9f, .8f, 1.9f});
        LiquidWall c = box({0, 1.3f, 0}, {.2f, .2f, .2f});
        const float mass = density * .064f;
        V3 v, at = c.at;
        c.body = (Entity*)1;
        l.push = [&](Entity*, V3, V3 j) { v = v + j * (1 / mass); };
        l.moving = [&](V3, V3, std::vector<LiquidWall>& out) { LiquidWall w = c; w.at = at; w.lo = at - c.half; w.hi = at + c.half; w.vel = v; out.push_back(w); };
        for (int i = 0; i < 420; i++) { v.y -= 9.81f / 60; at = at + v * (1 / 60.0f); if (at.y < .2f) { at.y = .2f; v = {}; } at.x = std::clamp(at.x, -.79f, .79f); at.z = std::clamp(at.z, -.79f, .79f); l.step(1 / 60.0f, 9.81f); }
        printf("at %.2f, %.2f m/s\n", (double)at.y, (double)v.y);
        check(density < 1000 ? "wood is carried" : "iron sinks", density < 1000 ? at.y > .6f && at.y < 1.05f : at.y < .3f, at.y);
    }
    // someone wades through it: a wave goes ahead, the water is taken along, and holds him back
    {
        l.clear(); l.fill(0, {0, .25f, 0}, {1.9f, .5f, 1.9f});
        l.moving = nullptr; l.push = nullptr;
        for (int i = 0; i < 240; i++) l.step(1 / 60.0f, 9.81f);
        float x = -.6f, back = 0, ahead = 0, along = 0, wake = 0; int n = 0;
        l.push = [&](Entity*, V3, V3 j) { back += j.x; };
        l.moving = [&](V3, V3, std::vector<LiquidWall>& out) { LiquidWall w; w.type = LiquidWall::Pill; w.at = {x, .95f, 0}; w.turn = {0, 1, 0, -1, 0, 0, 0, 0, 1}; w.half = {.2f, .7f, 0}; w.lo = {x - .2f, .05f, -.2f}; w.hi = {x + .2f, 1.85f, .2f}; w.vel = {1.5f, 0, 0}; w.body = (Entity*)1; out.push_back(w); };
        for (int i = 0; i < 45; i++) { x += 1.5f / 60; l.step(1 / 60.0f, 9.81f); }
        for (size_t i = 0; i < l.count(); i++) { const V3 p = l.pos[i]; if (std::abs(p.z) < .25f && p.x > x + .2f && p.x < x + .5f) ahead = std::max(ahead, p.y); if (std::abs(p.z) < .2f && p.x < x - .2f && p.x > x - .5f) { along += l.vel[i].x; n++; wake = std::max(wake, p.y); } }
        printf("ahead %.3f, behind %.3f m; %.1f newton seconds\n", (double)ahead, (double)wake, (double)back);
        check("a wave before him", ahead > .48f && ahead < 1.2f, ahead);
        check("a wake goes along", n && along / (float)n > .25f, along / (float)std::max(1, n));
        check("it holds him back", back < -3 && back > -700, back);
        l.moving = nullptr;
        int f = 0; for (; f < 1500 && l.awake(); f++) l.step(1 / 60.0f, 9.81f);
        check("and it comes to rest again", !l.awake(), (float)f / 60);
    }
    printf("liquids: %s\n", good ? "all right" : "FAIL");
    return !good;
}
