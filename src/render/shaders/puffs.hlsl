// Smoke, fire and sparks. Every puff is a square that faces the eye, with moving pictures of a real simulation (tools/bake_effects.cpp) that hold how much light comes
// through from each of six sides, so sun, lamps and sky shine on it from where they are. Smoke throws a shadow, on the ground and on the smoke behind it: how much
// light it takes along the way from the sun is kept as a Fourier series (Jansen and Bavoil, "Fourier Opacity Mapping", 2010).
#include "common.hlsl"
#ifdef RAYS
#include "raylib.hlsl"
#include "probes.hlsl"
#else
struct Light { float4 pos; float4 color; float4 dir; float4 cone; };
StructuredBuffer<Light> Lights : PASS(11);
#include "memory.hlsl"
Texture2D Falls : PASS(3);              // the light that Afterglow remembers, in the air, too
#endif
Texture2DArray<float> SunShadow : PASS(0);
Texture2DArray<float> SpotShadow : PASS(1);
Texture2D<float> Depth : PASS(2);
TextureCube SkyLight : PASS(5);
Texture2DArray Sheets : PASS(6);        // smoke a and b, fire a and b. a: light from the right, the left, the top, how much it hides; b: from below, from the eye, from behind, heat
Texture2DArray Shade : PASS(8);
struct Puff { float4 at; float4 color; float4 how; float4 along; };             // at.w: half its size, below 0 mirrored; how: turn, picture 0 … 63, kind (0 smoke, 1 fire, 2 spark), heat
StructuredBuffer<Puff> Puffs : PASS(10);
StructuredBuffer<float4x4> SpotMatrix : PASS(15);
cbuffer PassData : register(b1) { float4 Smoke[3]; float4 Much; float4 Near; float4 Wide; float4 Knows; };         // world → the box that holds all smoke, z away from the sun; Much.x: 1 there is a shadow, y pixels of one picture

static const uint SIDE = 3;              // squares along one side of a puff: light is worked out at their corners

/** How much sunlight the smoke leaves. */
float puffShade(float3 w) {
    if (Much.x < 0.5) return 1.0;
    const float4 p = float4(w, 1.0);
    const float3 q = float3(dot(Smoke[0], p), dot(Smoke[1], p), dot(Smoke[2], p));
    if (any(q.xy < 0.0) || any(q.xy > 1.0) || q.z <= 0.0) return 1.0;
    const float z = min(q.z, 1.0), s = 6.2831853 * z;
    const float4 a = Shade.SampleLevel(Clamp, float3(q.xy, 0.0), 0), b = Shade.SampleLevel(Clamp, float3(q.xy, 1.0), 0);
    const float t = a.x * 0.5 * z + (a.y * sin(s) + a.z * (1.0 - cos(s)) + (b.x * sin(2.0 * s) + b.y * (1.0 - cos(2.0 * s))) * 0.5 + (b.z * sin(3.0 * s) + b.w * (1.0 - cos(3.0 * s))) / 3.0) / 6.2831853;
    return exp(-clamp(t, 0.0, a.x * 0.5));
}

float4 picture(float2 q, float number, int sheet, float lod) {
    const float edge = 1.5 / Much.y;
    const float2 uv = clamp(q * float2(0.5, -0.5) + 0.5, edge, 1.0 - edge) / 8.0;
    const float i = min(floor(number), 63.0), k = min(i + 1.0, 63.0);
    const float2 a = float2(fmod(i, 8.0), floor(i / 8.0)) / 8.0, b = float2(fmod(k, 8.0), floor(k / 8.0)) / 8.0;
    return lerp(Sheets.SampleLevel(Clamp, float3(uv + a, sheet), lod), Sheets.SampleLevel(Clamp, float3(uv + b, sheet), lod), saturate(number - i));
}

struct PuffOut {
    float4 pos : SV_Position;
    float3 q : TEXCOORD0;                                   // where in the picture; how much of the sun arrives
    float4 world : TEXCOORD1;                               // w: distance along the view
    nointerpolation float4 color : TEXCOORD2;
    nointerpolation float4 how : TEXCOORD3;                 // picture, kind, heat, size
    nointerpolation float3 sun : TEXCOORD4;                 // towards it, as the picture lies
    float3 lit[6] : TEXCOORD5;                              // light of lamps and sky from the six sides
};

void onSides(inout float3 lit[6], float3 d, float3 c) {
    const float3 w = d * d;
    lit[0] += d.x > 0.0 ? c * w.x : 0.0; lit[1] += d.x > 0.0 ? 0.0 : c * w.x;
    lit[2] += d.y > 0.0 ? c * w.y : 0.0; lit[3] += d.y > 0.0 ? 0.0 : c * w.y;
    lit[4] += d.z > 0.0 ? c * w.z : 0.0; lit[5] += d.z > 0.0 ? 0.0 : c * w.z;
}

PuffOut puffVs(uint id : SV_VertexID) {
    static const float2 corner[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
    const uint each = SIDE * SIDE * 6;
    const Puff p = Puffs[id / each];
    const uint cell = (id % each) / 6;
    const bool spark = p.how.z > 1.5;
    PuffOut o = (PuffOut)0;
    if (spark && cell > 0) return o;                        // one square is enough: the others have no size
    const float2 q = spark ? corner[id % 6] * 2.0 - 1.0 : (float2(cell % SIDE, cell / SIDE) + corner[id % 6]) * (2.0 / SIDE) - 1.0;
    const float3 eye = normalize(CamPos.xyz - p.at.xyz);
    float3 right = normalize(cross(View[1].xyz, eye)), up = cross(eye, right);
    float3 world;
    o.color = p.color;
    o.how = float4(p.how.y, p.how.z, p.how.w, abs(p.at.w) * 2.0);
    if (p.how.z > 1.5) {
        // a spark: a line along its way, never thinner than a pixel, but then weaker
        const float3 way = p.along.xyz;
        const float far = length(CamPos.xyz - p.at.xyz), pixel = 1.4 * far * 2.0 * Screen.w / Proj.y;
        const float3 side = normalize(cross(length(way) > 1e-5 ? way : up, eye) + right * 1e-4);
        const float wide = max(abs(p.at.w), pixel * 0.5);
        world = p.at.xyz + way * (q.y * 0.5) + side * (q.x * wide) + normalize(way + up * 1e-5) * (q.y * wide);
        o.how.z *= min(1.0, abs(p.at.w) * 2.0 / pixel);
    } else {
        float s, c;
        sincos(p.how.x, s, c);
        const float3 r = right * c + up * s, u = up * c - right * s;
        right = p.at.w < 0.0 ? -r : r;
        up = u;
        world = p.at.xyz + (right * q.x + up * (q.y * p.along.w)) * abs(p.at.w);
    }
    o.pos = mul(ViewProj, float4(world, 1.0));
    o.world = float4(world, o.pos.w);
    o.q = float3(q, 1.0);
    const float3 sun = -SunDir.xyz;
    o.sun = float3(dot(sun, right), dot(sun, up), dot(sun, eye));
    { for (int k = 0; k < 6; k++) o.lit[k] = 0.0; }
    if (p.how.z < 1.5) {
        // a round body: its corners lie nearer to the middle than those of the square
        const float3 inside = p.at.xyz + (world - p.at.xyz) * (0.75 / max(1.0, length(q)));
#ifdef RAYS
        if (dot(SunColor.rgb, 1.0) > 0.0 && blocked(inside, sun, 300.0)) o.q.z = 0.0;
#endif
        o.q.z *= cloudShade(p.at.xyz);
        const uint n = min((uint)Counts.x, 64);
        [loop] for (uint i = 0; i < n; i++) {
            const Light l = Lights[i];
            const float3 d = l.pos.xyz - inside;
            if (dot(d, d) > l.pos.w * l.pos.w) continue;
            const float r = length(d);
            const float x = r / l.pos.w;
            float att = saturate(1.0 - x * x * x * x);
            att = att * att / (r * r * 0.25 + 0.6);
            const float3 L = d / max(r, 1e-4);
            if (l.dir.w > 0.5) att *= smoothstep(l.cone.y, l.cone.x, dot(-L, l.dir.xyz));
            if (att <= 0.001) continue;
            if (l.cone.z >= 0.0) {
                int map = (int)l.cone.z;
                if (l.dir.w < 0.5) { const float3 m = abs(d); map += m.x > m.y && m.x > m.z ? (d.x < 0.0 ? 0 : 1) : m.y > m.z ? (d.y < 0.0 ? 2 : 3) : (d.z < 0.0 ? 4 : 5); }
                const float4 at = mul(SpotMatrix[map], float4(inside, 1.0));
                if (at.w > 0.0) att *= SpotShadow.SampleCmpLevelZero(Shadow, float3(toUv(at.xy / at.w), map), at.z / at.w * 1.004 + min(0.0004, at.z / at.w * 0.002));
            }
#ifdef RAYS
            else if (l.cone.w > 0.0 && r > 0.3 && blocked(inside, L, r - 0.25, 16)) continue;
#endif
            onSides(o.lit, float3(dot(L, right), dot(L, up), dot(L, eye)), l.color.rgb * att * (4.0 / PI));
        }
        // the sky and the light of the room from every side
        const float3 six[6] = {right, -right, up, -up, eye, -eye};
#ifndef RAYS
        float4 air = 0.0;
        if (Knows.z > 0.5) { Gap = Knows.xy; air = airBetween(Falls, Near, Wide, inside); }
        [unroll]
#endif
        for (int k = 0; k < 6; k++) {
            float3 c = SkyLight.SampleLevel(Clamp, six[k], 0).rgb;
            c = lerp(luma(c).xxx, c, 0.7) * 0.7 * Ambient.rgb * SkyBottom.w;
#ifdef RAYS
            c = probeLight(inside, six[k], 0.0, eye, 0.0, c);
#else
            if (air.a > 0.5) c = air.rgb * (six[k].y * 0.25 + 1.0);      // smoke in a cellar is dark, above a fire it is red
#endif
            o.lit[k] += c * 0.26;
        }
    }
    return o;
}

/** What burns at a heat of 0 … 1: dark red, orange, yellow, nearly white. */
float3 glow(float h) { return float3(1.0, 0.36 + 0.42 * h, 0.05 + 0.5 * h * h) * float3(1.0, saturate(0.45 + h), saturate(0.3 + h * 0.9)); }

float4 puffPs(PuffOut i) : SV_Target {
    const float behind = distanceOf(Depth.Load(int3(i.pos.xy, 0)));
    const float dist = length(CamPos.xyz - i.world.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001)), thick = f * f * (3.0 - 2.0 * f);
    if (i.how.y > 1.5) {
        if (behind < i.world.w) return 0.0;
        const float a = saturate((1.0 - abs(i.q.x)) * 1.6) * saturate((1.0 - abs(i.q.y)) * 4.0) * i.color.a;
        const float h = i.how.z;
        return float4(toLinear(i.color.rgb) * a * h * h * 26.0 * (1.0 - thick), a * 0.6 * saturate(h));
    }
    const int sheet = (int)i.how.y * 2;
    const float lod = clamp(log2(max(length(ddx(i.q.xy)), length(ddy(i.q.xy))) * 0.5 * Much.y), 0.0, 3.0);
    const float4 a = picture(i.q.xy, i.how.x, sheet, lod), b = picture(i.q.xy, i.how.x, sheet + 1, lod);
    // no hard edge where a puff goes through a wall, and none in front of the eye
    const float soft = saturate((behind - i.world.w) / (0.28 * i.how.w)) * saturate((i.world.w - CamPos.w) / (0.35 * i.how.w));
    const float alpha = a.a * i.color.a * soft;
    if (alpha < 0.002 && b.a * soft < 0.01) return 0.0;
    float3 light = 0.0;
    if (dot(SunColor.rgb, 1.0) > 0.0 && i.q.z > 0.0) {
        float open = i.q.z;
#ifndef RAYS
        const int count = (int)Counts.z;
        int c = 0;
        while (c < count && dist > CascadeEnd[c]) c++;
        if (c < count) {
            const float4 p = mul(Cascade[c], float4(i.world.xyz, 1.0));
            float2 size; float layers;
            SunShadow.GetDimensions(size.x, size.y, layers);
            float s = 0.0;
            const float turn = ign(i.pos.xy, Look.w) * 6.2831853;
            [unroll] for (int k = 0; k < 4; k++) { const float g = turn + k * 1.5707963; s += SunShadow.SampleCmpLevelZero(Shadow, float3(toUv(p.xy) + float2(cos(g), sin(g)) * (0.06 + 0.03 * k) / CascadeTexel[c] / size, c), p.z); }
            open *= s * 0.25;
        }
#endif
        if (open > 0.0) {
            const float3 w = i.sun * i.sun;
            const float through = (i.sun.x > 0.0 ? a.r : a.g) * w.x + (i.sun.y > 0.0 ? a.b : b.r) * w.y + (i.sun.z > 0.0 ? b.g : b.b * 1.5) * w.z;          // thin smoke is brightest against the sun
            light += SunColor.rgb * (0.62 * through * open * puffShade(i.world.xyz));
        }
    }
    light += i.lit[0] * a.r + i.lit[1] * a.g + i.lit[2] * a.b + i.lit[3] * b.r + i.lit[4] * b.g + i.lit[5] * b.b;
    float3 fog = Fog.rgb;
    if (Air.x > 0.5) fog = SkyLight.SampleLevel(Clamp, normalize(float3(i.world.x - CamPos.x, 0.03, i.world.z - CamPos.z)), 0).rgb;
    float3 col = lerp(toLinear(i.color.rgb) * light, fog, thick) * alpha;
    if (i.how.z > 0.0) {
        const float h = b.a * b.a;                          // the picture holds the root of it
        col += glow(saturate(h * 1.25)) * pow(h, 1.35) * i.how.z * 16.0 * soft * saturate(i.color.a * 1.6) * (1.0 - thick);
    }
    if (FlatOn.y > 0.0) { const float4 far = farAir((i.world.xyz - CamPos.xyz) / max(dist, 1e-3), dist); col = col * far.a + far.rgb * alpha; }
    return float4(clean(col), alpha);
}

// ---- how much light the smoke takes, seen from the sun

struct ShadeOut { float4 pos : SV_Position; float3 q : TEXCOORD0; nointerpolation float4 how : TEXCOORD1; };
ShadeOut puffShadeVs(uint id : SV_VertexID) {
    static const float2 corner[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    const Puff p = Puffs[id / 6];
    const float2 q = corner[id % 6];
    const float4 m = float4(p.at.xyz, 1.0);
    const float3 middle = float3(dot(Smoke[0], m), dot(Smoke[1], m), dot(Smoke[2], m));
    float s, c;
    sincos(p.how.x, s, c);
    const float2 way = float2(q.x * c - q.y * s, q.x * s + q.y * c) * abs(p.at.w) * (p.how.z > 1.5 ? 0.0 : 1.0);
    ShadeOut o;
    o.pos = float4(toNdc(middle.xy + way * float2(length(Smoke[0].xyz), length(Smoke[1].xyz))), 0.5, 1.0);
    o.q = float3(q, saturate(middle.z));
    o.how = float4(p.how.y, p.how.z, p.color.a, 0.0);
    return o;
}
struct ShadeSum { float4 a : SV_Target0; float4 b : SV_Target1; };
ShadeSum puffShadePs(ShadeOut i) {
    const float t = -2.0 * log(1.0 - 0.97 * saturate(picture(i.q.xy, i.how.x, (int)i.how.y * 2, 1.0).a * i.how.z)), s = 6.2831853 * i.q.z;
    ShadeSum o;
    o.a = float4(t, t * cos(s), t * sin(s), 0.0);
    o.b = float4(t * cos(2.0 * s), t * sin(2.0 * s), t * cos(3.0 * s), t * sin(3.0 * s));
    return o;
}

/** The shadow of the smoke on what stands around, over the picture of small shadows. */
float4 puffOverPs(Full i) : SV_Target {
    const float d = Depth.SampleLevel(Point, i.uv, 0);
    if (d <= 0.0) discard;
    return float4(0.0, 0.0, 0.0, 1.0 - puffShade(worldAt(i.uv, d)));
}
