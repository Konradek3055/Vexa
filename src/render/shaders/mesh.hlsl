// Objects of the scene: depth and normals first, then light. One draw covers all instances of a mesh with the same textures.
#include "common.hlsl"
#ifndef RAYS
#include "patterns.hlsl"
#endif

struct Instance {
    float4 row0, row1, row2;            // model → world
    float4 prev0, prev1, prev2;         // the same in the last frame
    float4 color;                       // linear, alpha
    float4 surface;                     // roughness, metalness, strength of the normal map, own light
    float4 emissive;                    // linear; w: alpha below which the pixel is left out
    float4 pattern;                     // linear colour, strength
    float4 pattern2;                    // kind, scale, texture scale
    float4 extra;                       // glass: how much goes through, how strongly it is bent, how thick (m); flakes in the paint
    uint4 flags;                        // bits (see below), first bone, clear coat + light through it * 256 + velvet * 65536 (each 0 to 255), first bone in the last frame
};
static const uint HAS_COLOR = 1, HAS_NORMAL = 2, HAS_MR = 4, HAS_EMISSIVE = 8, HAS_OCC = 16, UNLIT = 32, CUT = 64, SKINNED = 128, TWO_SIDED = 256, SELECTED = 512, BLENDED = 1024, NEAREST = 2048, MIRRORED = 4096, TERRAIN = 8192, BOX = 16384, CATCHER = 32768, GROUND = 65536, MELTS = 131072, CLEAN = 262144;

struct Light { float4 pos; float4 color; float4 dir; float4 cone; };        // pos.w range; dir.w kind (1 = spot); cone: inner, outer, first shadow map (-1 = none; a point light has six), wants shadows

Texture2DArray<float> SunShadow : PASS(0);
Texture2DArray<float> SpotShadow : PASS(1);
Texture2D<float> Occlusion : PASS(2);
TextureCube EnvSpecular : PASS(3);
TextureCube EnvDiffuse : PASS(4);
Texture2D Reflections : PASS(5);
Texture2D Bounce : PASS(6);            // light from other surfaces, by rays; a: how far they went
#ifndef RAYS
TextureCube Near : PASS(7);             // the scene around the camera, blurred for rough surfaces; a: how much of it is not sky
TextureCube NearFar : PASS(8);          // the same, sharp; a: how far things are
#endif
Texture2D<float2> Contact : PASS(9);      // x: shadows of small things, from the screen; y: how much of the light of the lamps without a map arrives (Puffs2.z)
StructuredBuffer<Instance> Instances : PASS(10);
StructuredBuffer<Light> Lights : PASS(11);
StructuredBuffer<uint> Clusters : PASS(12);
StructuredBuffer<uint> LightList : PASS(13);
StructuredBuffer<float4> Bones : PASS(14);
StructuredBuffer<float4x4> SpotMatrix : PASS(15);
#ifdef RAYS
Texture2D SunRays : PASS(8);
#define HAS_LIGHTS
#define SKY(dir, blur) (EnvSpecular.SampleLevel(Clamp, dir, blur).rgb * SkyBottom.w)
#include "raylib.hlsl"
#endif

Texture2D AlbedoTex : MATERIAL(16);
Texture2D NormalTex : MATERIAL(17);
Texture2D MetalRoughTex : MATERIAL(18);
Texture2D EmissiveTex : MATERIAL(19);
Texture2D OcclusionTex : MATERIAL(20);
Texture2D SceneColor : MATERIAL(21);    // water: what lies under it
Texture2D<float> SceneDepth : MATERIAL(22);
Texture2DArray SunTint : MATERIAL(23);  // see tint.hlsl
#include "tint.hlsl"

#ifdef GRASS
cbuffer GrassData : register(b1) {
    float4 GrassArea;               // first blade of this tile x, z (whole numbers); blades along a side; distance between blades
    float4 GrassLook;               // height, width, where it begins to thin out, where it ends
    float4 GrassPlace;              // terrain: x, y, z in the world, size
    float4 GrassHeights;            // lowest, range, points along a side, how dense
    float4 GrassColor;              // linear; w: segments
    float4 GrassInner;              // where these blades begin (the nearer ones end)
};
static const float4 Rippled = 0.0;      // no water here
#else
cbuffer PassData : register(b1) { float4x4 ShadowViewProj; float4 Boxes[2]; float4 Knows; float4 Rippled; };       // Rippled, for water: where the sheet of small waves begins (x, z), 1 / its width, 1 when there is one. The two before it for aroundPs: the light that is remembered (memory.hlsl), Knows.x 1 when there is any
#endif
cbuffer DrawData : register(b2) { uint First; };

struct VsIn {
    float3 pos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
#ifdef SKIN
    float4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
#endif
};

/** The colour of a corner is in the length of its normal (cornerColor in engine.h): takes it out. */
float3 tintOf(inout float3 n) {
    const float l = length(n);
    if (l < 1.5) return 1.0;
    n /= l;
    const uint c = (uint)max(l - 1.5, 0.0);
    const float3 r = float3(c & 63, c >> 6 & 63, c >> 12 & 63) / 63.0;
    return r * r;
}
float3 apply(float4 r0, float4 r1, float4 r2, float4 p) { return float3(dot(r0, p), dot(r1, p), dot(r2, p)); }

void skin(inout float3 p, inout float3 n, VsIn v, uint first) {
#ifdef SKIN
    float4 a = 0, b = 0, c = 0;
    [unroll] for (int i = 0; i < 4; i++) {
        const uint at = (first + (uint)v.joints[i]) * 3;
        a += Bones[at] * v.weights[i];
        b += Bones[at + 1] * v.weights[i];
        c += Bones[at + 2] * v.weights[i];
    }
    p = apply(a, b, c, float4(p, 1.0));
    n = float3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n));
#endif
}

struct ShadowOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; nointerpolation uint id : TEXCOORD1; };

#ifndef GRASS
ShadowOut shadowVs(VsIn v, uint inst : SV_InstanceID) {
    ShadowOut o;
    const Instance I = Instances[First + inst];
    float3 p = v.pos, n = v.normal;
    skin(p, n, v, I.flags.y);
    o.pos = mul(ShadowViewProj, float4(apply(I.row0, I.row1, I.row2, float4(p, 1.0)), 1.0));
    o.uv = uvBy(v.uv, I.pattern2.zw, v.normal, float3(length(float3(I.row0.x, I.row1.x, I.row2.x)), length(float3(I.row0.y, I.row1.y, I.row2.y)), length(float3(I.row0.z, I.row1.z, I.row2.z))));
    o.id = First + inst;
    return o;
}
void shadowCutPs(ShadowOut i) {
    const Instance I = Instances[i.id];
    if ((I.flags.x & HAS_COLOR) != 0 && AlbedoTex.SampleBias(Repeat, i.uv, Ambient.w).a * I.color.a < I.emissive.w) discard;
}

// ---- glass as the sun sees it (tint.hlsl): how much each side of it swallows, as a logarithm, so that they add up. The same as seeps() in raylib.hlsl
struct TintOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float3 n : TEXCOORD1; nointerpolation uint id : TEXCOORD2; };
TintOut tintVs(VsIn v, uint inst : SV_InstanceID) {
    const ShadowOut s = shadowVs(v, inst);
    TintOut o;
    const Instance I = Instances[s.id];
    float3 p = v.pos, n = v.normal;
    skin(p, n, v, I.flags.y);
    o.pos = s.pos; o.uv = s.uv; o.id = s.id;
    const float3 a = float3(I.row0.x, I.row1.x, I.row2.x), b = float3(I.row0.y, I.row1.y, I.row2.y), c = float3(I.row0.z, I.row1.z, I.row2.z);
    o.n = a * (n.x / max(dot(a, a), 1e-12)) + b * (n.y / max(dot(b, b), 1e-12)) + c * (n.z / max(dot(c, c), 1e-12));
    return o;
}
float4 tintPs(TintOut i) : SV_Target {
    const Instance I = Instances[i.id];
    float4 c = I.color;
    if (I.flags.x & HAS_COLOR) c *= AlbedoTex.Sample(Repeat, i.uv);
    const float3 n = normalize(i.n);
    float3 t;
    if (I.extra.x <= 0.01) t = (1.0 - c.a) * lerp(1.0, c.rgb / max(max(c.r, c.g), max(c.b, 1e-3)), 0.7);          // a veil: what goes through its holes is not coloured, the rest is
    else if (I.extra.y < 1.001) t = 0.96 * sqrt(saturate(I.extra.x * c.rgb));                       // a pane has two sides
    else {
        // a body, met twice: it gathers the light behind its middle and leaves its rim dark. A flat side gathers nothing
        const float f = dot(n, SunDir.xyz), bent = saturate(length(fwidth(n)) * 400.0), k = saturate((I.extra.y - 1.0) * 2.0) * bent;
        t = 0.95 * sqrt(saturate(I.extra.x * c.rgb)) * lerp(1.0, 0.16 + 1.32 * f * f, k);
    }
    return float4(-log(clamp(t, 0.002, 4.0)), I.surface.x);
}
#endif

struct VsOut {
    precise float4 pos : SV_Position;            // the same in the depth pass and in the light pass, to the last bit
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 local : TEXCOORD3;           // in the scale of the object: patterns stick to it
    float3 localNormal : TEXCOORD4;
    float4 now : TEXCOORD5;
    float4 before : TEXCOORD6;
    nointerpolation uint id : TEXCOORD7;
    float3 tint : TEXCOORD8;            // the colour of the corners
};

VsOut meshVs(VsIn v, uint inst : SV_InstanceID) {
    VsOut o;
    const Instance I = Instances[First + inst];
    float3 p = v.pos, n = v.normal, was = v.pos;
    o.tint = tintOf(n);
    float3 wasN = n;
    skin(p, n, v, I.flags.y);
    skin(was, wasN, v, I.flags.w);                     // the bones of the last frame: arms that swing do not smear
    o.world = apply(I.row0, I.row1, I.row2, float4(p, 1.0));
    // the inverse transpose of the matrix, up to its length: right normals with any scale
    const float3 c0 = cross(I.row1.xyz, I.row2.xyz), c1 = cross(I.row2.xyz, I.row0.xyz), c2 = cross(I.row0.xyz, I.row1.xyz);
    const float flip = dot(I.row0.xyz, c0) < 0.0 ? -1.0 : 1.0;
    o.normal = float3(dot(c0, n), dot(c1, n), dot(c2, n)) * flip;
    const float3 scale = float3(length(float3(I.row0.x, I.row1.x, I.row2.x)), length(float3(I.row0.y, I.row1.y, I.row2.y)), length(float3(I.row0.z, I.row1.z, I.row2.z)));
    o.local = p * scale;
    o.localNormal = n;
    o.uv = uvBy(v.uv, I.pattern2.zw, v.normal, scale);
    o.pos = mul(ViewProj, float4(o.world, 1.0));
    o.now = mul(ViewProjStill, float4(o.world, 1.0));
    o.before = mul(PrevViewProj, float4(apply(I.prev0, I.prev1, I.prev2, float4(was, 1.0)), 1.0));
    o.id = First + inst;
    return o;
}

struct Surface { float3 base; float alpha; float3 n; float3 face; float rough, metal, occ; float3 emissive; float coat, thin, velvet; float buried; float glass, bend, thick; float3 behind; float flakes; float3 flake; };         // buried: how much of the sun its own relief takes away

/** Normal map without tangents in the mesh: a frame from the derivatives on the screen. */
float3 perturb(float3 N, float3 p, float2 uv, float3 tn) {
    const float3 dp1 = ddx(p), dp2 = ddy(p);
    const float2 d1 = ddx(uv), d2 = ddy(uv);
    const float3 a = cross(dp2, N), b = cross(N, dp1);
    const float3 T = a * d1.x + b * d2.x, B = a * d1.y + b * d2.y;
    const float m = max(dot(T, T), dot(B, B));
    if (m < 1e-20) return N;
    const float s = rsqrt(m) * (dot(cross(dp1, dp2), N) < 0.0 ? -1.0 : 1.0);
    return normalize(T * s * tn.x - B * s * tn.y + N * tn.z);      // green points up in the picture, v points down
}

/** One layer of the ground: the picture twice, turned and in another size, so that the eye finds no pattern. a: height. */
float4 layerAt(Texture2D t, float2 p, float2 dx, float2 dy, float part) {
    const float4 a = t.SampleGrad(Repeat, p, dx, dy);
    const float2x2 turn = float2x2(0.61, 0.46, -0.46, 0.61);
    return lerp(a, t.SampleGrad(Repeat, mul(turn, p) + 0.37, mul(turn, dx), mul(turn, dy)), part);
}
/** The four layers of a terrain, mixed by their heights: stones stand out of the grass before the grass ends. */
Surface groundAt(VsOut i, Instance I) {
    Surface s = (Surface)0;
    float4 w = AlbedoTex.Sample(Clamp, i.uv);
    const float3 p = i.local, dx = ddx(p), dy = ddy(p), n = normalize(i.normal);
    const float part = smoothstep(0.35, 0.65, noise3(float3(p.xz * 0.11, 0.0))) * 0.85;
    const float4 rep = I.pattern;                   // repeats per metre
    float4 c[4];
    c[0] = w.x > 0.004 ? layerAt(NormalTex, p.xz * rep.x, dx.xz * rep.x, dy.xz * rep.x, part) : 0.0;
    c[1] = 0.0;
    [branch] if (w.y > 0.004) {                     // cliffs: the picture from the side
        float3 b = pow(abs(n), 4.0);
        b /= b.x + b.y + b.z;
        if (b.x > 0.05) c[1] += b.x * layerAt(MetalRoughTex, p.zy * rep.y, dx.zy * rep.y, dy.zy * rep.y, part);
        if (b.y > 0.05) c[1] += b.y * layerAt(MetalRoughTex, p.xz * rep.y, dx.xz * rep.y, dy.xz * rep.y, part);
        if (b.z > 0.05) c[1] += b.z * layerAt(MetalRoughTex, p.xy * rep.y, dx.xy * rep.y, dy.xy * rep.y, part);
    }
    c[2] = w.z > 0.004 ? layerAt(EmissiveTex, p.xz * rep.z, dx.xz * rep.z, dy.xz * rep.z, part) : 0.0;
    c[3] = w.w > 0.004 ? layerAt(OcclusionTex, p.xz * rep.w, dx.xz * rep.w, dy.xz * rep.w, part) : 0.0;
    float4 h = w * (0.25 + float4(c[0].a, c[1].a, c[2].a, c[3].a));
    const float top = max(max(h.x, h.y), max(h.z, h.w));
    h = max(h - top * 0.7, 0.0);
    h /= max(h.x + h.y + h.z + h.w, 1e-5);
    const float4 col = c[0] * h.x + c[1] * h.y + c[2] * h.z + c[3] * h.w;
    // large soft patches of light and dark
    s.base = col.rgb * I.color.rgb * (0.82 + 0.36 * noise3(float3(p.xz * 0.035, 7.0)));
    s.alpha = 1.0;
    s.face = n;
    // bumps from the heights in the pictures; far away they are too small to be seen
    const float dist = distance(CamPos.xyz, i.world), bump = saturate(1.4 - dist / 60.0);
    s.n = n;
    if (bump > 0.0) {
        const float H = col.a * 0.11;
        const float3 wx = ddx(i.world), wy = ddy(i.world), r1 = cross(wy, n), r2 = cross(n, wx);
        const float det = dot(wx, r1);
        const float3 g = (det < 0.0 ? -1.0 : 1.0) * (ddx(H) * r1 + ddy(H) * r2) * bump;
        s.n = normalize((abs(det) + 1e-12) * n - g);
    }
    s.rough = clamp(dot(h, float4(0.92, 0.78, 0.95, 0.88)) - col.a * 0.08, 0.3, 1.0);
    s.metal = 0.0;
    s.occ = lerp(1.0, 0.55 + 0.45 * smoothstep(0.0, 0.5, col.a), bump);
    s.emissive = 0.0;
    return s;
}

float4 pick(Texture2D t, float2 plain, float2 uv, float2 gx, float2 gy, float deep) {
    [branch] if (deep > 0.0) return t.SampleGrad(Repeat, uv, gx, gy);
    return t.SampleBias(Repeat, plain, Ambient.w);
}
/** Ground from an aerial photograph, seen from nearer than it was taken: what lies between its pixels. `size`: metres of one of its pixels. Edges get ragged, fields their parcels, then come tufts, clods and blades,
    each as long as it is larger than a pixel of the screen. Returns the height of the small things (m). */
/** scan: metres of a tile of the photographed ground (ground_look), 0 = there is none. */
float groundDetail(inout float3 base, float3 tint, float2 uv, float2 here, float size, float scan, float2 wx, float2 wy, float2 ux, float2 uy) {
    const float det = wx.x * wy.y - wx.y * wy.x, longest = max(length(wx), length(wy));
    const float px = max(sqrt(abs(det)) * 1.15, longest / 7.0), seen = saturate(2.2 - px * 1.6 / size);        // a flat look over the ground: pixels are long, but not as wide
    if (px > 9.0 && seen <= 0.0) return 0.0;
    const float2 near_ = here + Origin.yw;                                       // and for what is smaller than a step
    const float2 w = here + Origin.xz;                                           // where it lies in the big world: nothing jumps when its zero moves
    // the photograph itself, its place shaken by less than two of its pixels: what was a soft blot has an edge
    if (seen > 0.0 && abs(det) > 1e-9) {
        const float2 q = w / (size * 1.7);
        const float2 shake = (float2(noise3(float3(q, 1.7)), noise3(float3(q + 31.7, 5.3))) - 0.5) * 1.1 + (float2(noise3(float3(q * 3.1, 9.1)), noise3(float3(q * 3.1 + 11.3, 3.9))) - 0.5) * 0.6;
        const float2 m = shake * size * seen, at = float2(wy.y * m.x - wy.x * m.y, wx.x * m.y - wx.y * m.x) / det;
        const float2 to = uv + ux * at.x + uy * at.y;
        base = AlbedoTex.SampleGrad(Repeat, to, ux, uy).rgb;
        // and what the enlarging has made soft gets its contrast back: the difference to the surroundings of a few pixels counts more
        const float wide = 2.6 * size / max(px, 1e-4);
        const float3 round_ = AlbedoTex.SampleGrad(Repeat, to, ux * wide, uy * wide).rgb;
        base = clamp(base + (base - round_) * 0.75 * seen, base * 0.45, base * 1.7 + 0.01) * tint;
    }
    const float most = max(base.r, max(base.g, base.b)), least = min(base.r, min(base.g, base.b)), colour = (most - least) / max(most, 1e-3);
    const float alive = saturate(colour * 3.2 - 0.25), green = saturate((base.g / max(max(base.r, base.b), 1e-3) - 0.92) * 5.0), wood = saturate(1.6 - luma(base) * 32.0) * green;
    // a photograph from space: the country between its pixels is made up. Blocks of land with a track between them, every block cut into strips of fields, each with its crop
    float rows = 0.0;
    [branch] if (size > 8.0) {
        const float2 c = w / 1350.0 + (float2(noise3(float3(w / 760.0, 2.2)), noise3(float3(w / 760.0, 6.4))) - 0.5) * 0.55, id = floor(c), part = c - id;
        const float a = (hash13(float3(id, 4.0)) - 0.5) * 2.4, sn = sin(a), cs = cos(a);
        const float2 field = float2(260.0 + 300.0 * hash13(float3(id, 9.0)), 48.0 + 95.0 * hash13(float3(id, 6.0))), turned = float2(w.x * cs + w.y * sn, w.y * cs - w.x * sn);
        const float along = turned.x / field.x, shift = hash13(float3(floor(along), id)) * 0.6;
        const float2 r = float2(along, turned.y / field.y + shift), cell = floor(r);
        const float kind = hash13(float3(cell, id.x * 17.0 + id.y)), tone = hash13(float3(cell + 3.1, id.x * 5.0 + id.y * 11.0));
        // grass, young corn, ripe corn, stubble, ploughed, maize, clover
        const float3 crop = kind < 0.26 ? float3(0.082, 0.112, 0.036) : kind < 0.44 ? float3(0.058, 0.104, 0.030) : kind < 0.62 ? float3(0.262, 0.196, 0.086) : kind < 0.74 ? float3(0.200, 0.160, 0.088)
                          : kind < 0.84 ? float3(0.112, 0.080, 0.052) : kind < 0.94 ? float3(0.036, 0.074, 0.021) : float3(0.092, 0.122, 0.044);
        const float show = saturate(2.0 - px / 30.0) * (1.0 - smoothstep(0.25, 0.75, wood)) * alive;
        const float light = clamp(luma(base) / 0.075, 0.62, 1.5);                 // the photograph says how bright the land is
        float3 made = crop * lerp(0.80, 1.22, tone) * lerp(1.0, light, 0.65);
        const float grown = kind < 0.26 ? 0.0 : 1.0;                              // what was sown stands in rows, and the tractor keeps to its lanes
        const float lane = abs(frac(turned.y / 21.0) - 0.5) * 21.0;
        made *= 1.0 - grown * 0.30 * saturate(2.0 - px / 1.6) * smoothstep(1.5, 0.9, abs(lane - 1.4));
        rows = grown * (sin(turned.y * 6.2831853 / 0.62) * 0.5) * saturate(1.6 - px / 0.16);
        made *= 1.0 + rows * 0.45;
        made *= 0.88 + 0.24 * noise3(float3(turned.x / 46.0, turned.y / 9.0, tone * 9.0));
        const float2 e = (0.5 - abs(frac(r) - 0.5)) * field;                      // metres to the edge of the field: a strip of grass
        made = lerp(made, float3(0.070, 0.092, 0.032), (1.0 - smoothstep(0.7, 1.3 + px, min(e.x, e.y))) * saturate(1.8 - px / 5.0));
        const float way = min(min(part.x, 1.0 - part.x), min(part.y, 1.0 - part.y)) * 1350.0;       // and the track between the blocks
        made = lerp(made, float3(0.235, 0.205, 0.150) * (0.85 + 0.3 * noise3(float3(w / 3.0, 1.0))), (1.0 - smoothstep(1.6, 2.4 + px, way)) * saturate(2.0 - px / 5.0));
        base = lerp(base, made, show * 0.88);
    }
    // also a photograph that is seen from the side, where its pixels are smears, has a skin: from the size of a few pixels of the screen on
    const float own_ = min(size * 2.4, 30.0);
    float h = 0.0, body = 0.0, z = clamp(px * 5.0, own_, max(own_, 40.0));
    [loop] for (int k = 0; k < 7 && z > 0.02; k++) {
        const float f = saturate(2.0 - px * 2.6 / z);
        if (f > 0.0) { const float tu = k * 1.9 + 0.6; const float2 on = (z > 1.5 ? w : near_) / z; const float n = (noise3(float3(on.x * cos(tu) - on.y * sin(tu), on.x * sin(tu) + on.y * cos(tu), k * 5.3 + 0.7)) - 0.5) * (z > own_ * 1.01 ? 0.55 : 1.0); h += n * f * 0.62; body += n * f * min(z * 0.10, 0.10); }
        z *= 0.38;
    }
    // the real ground, photographed from a step away: its colours and heights lie on those of the photograph from the air. Two turned copies, so that no tile is seen again
    float real_ = 0.0;
    [branch] if (scan > 0.0) {
        real_ = saturate(1.7 - px * 9.0 / scan) * (1.0 - wood * 0.6);
        if (real_ > 0.0) {
            const float2 a = near_ / scan, b = float2(near_.x * 0.8 - near_.y * 0.6, near_.x * 0.6 + near_.y * 0.8) / (scan * 1.31) + 0.37;
            const float2 ax = wx / scan, ay = wy / scan;
            const float mixed = smoothstep(0.35, 0.65, noise3(float3(near_ / (scan * 0.9), 6.1)));
            const float3 mean = max(MetalRoughTex.SampleLevel(Repeat, a, 16.0).rgb, 0.01), at = lerp(MetalRoughTex.SampleGrad(Repeat, a, ax, ay).rgb, MetalRoughTex.SampleGrad(Repeat, b, ax, ay).rgb, mixed);
            const float3 wide = lerp(1.0, MetalRoughTex.SampleGrad(Repeat, near_ / (scan * 7.3), ax / 7.3, ay / 7.3).rgb / mean, 0.45);
            const float3 part = at / mean * wide;
            base *= lerp(1.0, part, real_ * lerp(0.75, 1.0, alive));
            body = lerp(body, (luma(part) - 1.0) * 0.035, real_);
            h *= 1.0 - 0.75 * real_;
        }
    }
    const float amount = lerp(0.35, lerp(size > 8.0 ? 0.5 : 0.95, 1.7, wood), alive);
    base *= exp(h * amount * 1.5);
    // dry and fresh patches
    const float dry = noise3(float3(w / 5.3, 8.8)) * saturate(2.0 - px / 1.8);
    base *= lerp(1.0, float3(1.20, 1.03, 0.80), saturate(dry * 2.2 - 1.0) * green * (1.0 - wood) * 0.7);
    return body * lerp(0.25, 1.0, alive) * (1.0 + wood * 2.0);
}
Surface objectAt(VsOut i, bool front) {
    const Instance I = Instances[i.id];
    Surface s = (Surface)0;
    float3 n = normalize(i.normal);
    if (front == ((I.flags.x & MIRRORED) != 0)) n = -n;
    // ---- a body of its own: the line of sight goes on into the picture until it meets the heights in it
    float2 uv = i.uv;
    const float2 gx = ddx(i.uv) * exp2(Ambient.w), gy = ddy(i.uv) * exp2(Ambient.w);
    const float deep = (I.flags.x & HAS_NORMAL) != 0 && Counts.w >= 1.0 ? (I.flags.z >> 24) / 255.0 * 0.0625 * saturate(1.6 - max(length(gx), length(gy)) * 90.0) : 0.0;
    float pit = 0.0;
    [branch] if (deep > 0.0) {
        const float3 wx = ddx(i.world), wy = ddy(i.world), r1 = cross(wy, n), r2 = cross(n, wx);
        const float det = dot(wx, r1), k = 1.0 / ((abs(det) + 1e-14) * (det < 0.0 ? -1.0 : 1.0));
        const float2 dx = ddx(i.uv), dy = ddy(i.uv);
        const float3 gu = (r1 * dx.x + r2 * dy.x) * k, gv = (r1 * dx.y + r2 * dy.y) * k;       // how the picture lies in the world
        const float size = 2.0 / max(length(gu) + length(gv), 1e-6);                            // metres of one picture
        const float3 V = normalize(CamPos.xyz - i.world), L = -SunDir.xyz;
        const float NdV = max(dot(n, V), 0.0);
        const float2 all = -float2(dot(V, gu), dot(V, gv)) * size * deep / max(NdV, 0.22);
        const int steps = (int)lerp(Counts.w >= 2.0 ? 30.0 : 14.0, Counts.w >= 2.0 ? 10.0 : 6.0, NdV);
        const float step = 1.0 / steps, part = ign(i.pos.xy, Look.w);
        float t = 0.0, last = 0.0, over = 1.0 - NormalTex.SampleGrad(Repeat, uv, gx, gy).a, was = over;
        [loop] for (int q = 0; q < steps && over > 0.0; q++) {
            last = t; was = over;
            t = min((q + part + 0.001) * step, 1.0);
            over = 1.0 - t - NormalTex.SampleGrad(Repeat, i.uv + all * t, gx, gy).a;
        }
        if (over <= 0.0) t = lerp(last, t, saturate(was / max(was - over, 1e-4)));
        uv = i.uv + all * t;
        pit = t * saturate(deep * 60.0);
        // what stands between this point and the sun
        const float NdL = dot(n, L);
        [branch] if (Counts.w >= 2.0 && NdL > 0.03 && t > 0.02) {
            const float2 out2 = float2(dot(L, gu), dot(L, gv)) * size * deep / max(NdL, 0.15);
            float cover = 0.0;
            [loop] for (int q = 0; q < 8; q++) {
                const float z = t * (q + 0.5 + part * 0.5) / 8.5;
                cover = max(cover, (NormalTex.SampleGrad(Repeat, uv + out2 * z, gx, gy).a - (1.0 - t + z)) * (1.0 - z / t * 0.6));
            }
            s.buried = saturate(cover * 7.0);
        }
    }
    float4 c = I.color;
    if (I.flags.x & HAS_COLOR) { const float4 t = (I.flags.x & NEAREST) != 0 ? AlbedoTex.Sample(PointRepeat, i.uv) : pick(AlbedoTex, i.uv, uv, gx, gy, deep); c = float4(c.rgb * t.rgb, c.a * t.a); }       // the texture is in an sRGB format
    float lump = 0.0;
    [branch] if ((I.flags.x & (GROUND | HAS_COLOR | HAS_NORMAL)) == (GROUND | HAS_COLOR) && n.y > 0.9) { float3 b = c.rgb; lump = groundDetail(b, I.color.rgb, i.uv, i.world.xz, I.extra.y, I.extra.z, ddx(i.world.xz), ddy(i.world.xz), ddx(i.uv), ddy(i.uv)); c.rgb = b; }
    c.rgb *= i.tint;
    if ((I.flags.x & CUT) != 0 && c.a < I.emissive.w) discard;
    s.base = c.rgb;
    s.alpha = c.a;
    s.face = n;
    if (I.flags.x & HAS_NORMAL) {
        float3 tn = pick(NormalTex, i.uv, uv, gx, gy, deep).xyz * 2.0 - 1.0;
        tn.xy *= I.surface.z;
        n = perturb(n, i.world, i.uv, normalize(tn));
    }
    [branch] if ((I.flags.x & GROUND) != 0 && lump != 0.0) {
        const float3 wx = ddx(i.world), wy = ddy(i.world), r1 = cross(wy, n), r2 = cross(n, wx);
        const float det = dot(wx, r1);
        float3 g = (det < 0.0 ? -1.0 : 1.0) * (ddx(lump) * r1 + ddy(lump) * r2) / (abs(det) + 1e-12);
        g /= 1.0 + 1.6 * length(g);                                 // blades and clods are steep, but the eye never looks into black cracks between them
        n = normalize(n - g);
    }
    s.n = n;
    const int kind = (int)I.pattern2.x;
    float worn = 0.0;
    if (kind > 0) {
        const float3 ln = normalize(i.localNormal);
        s.base = lerp(s.base, I.pattern.rgb, saturate(patternMask(kind, I.pattern2.y, i.local, ln, max(fwidth(patternUv(i.local, ln) * I.pattern2.y), 1e-4))) * I.pattern.a);
        if (kind >= 5 || kind == 3) {
            // bricks, planks and tiles have a body: edges, unevenness, one a little different from the next
            float4 h0 = patternRelief(kind, I.pattern2.y, i.local, ln);
            const float3 wx = ddx(i.world), wy = ddy(i.world);
            const float near = saturate(1.5 - max(length(wx), length(wy)) * I.pattern2.y * 14.0);
            if (near > 0.0) {
                const float hx = patternRelief(kind, I.pattern2.y, i.local + ddx(i.local), ln).x - h0.x, hy = patternRelief(kind, I.pattern2.y, i.local + ddy(i.local), ln).x - h0.x;
                const float3 r1 = cross(wy, n), r2 = cross(n, wx);
                const float det = dot(wx, r1), deep = kind == 3 ? min(0.035 / I.pattern2.y, 0.05) : 0.06 / I.pattern2.y;
                s.n = n = normalize((abs(det) + 1e-12) * n - (det < 0.0 ? -1.0 : 1.0) * (hx * r1 + hy * r2) * deep * near);
            }
            s.base *= lerp(1.0, h0.y, 0.4 + 0.6 * near);
            worn = h0.z * near;
            s.occ = 1.0 - h0.w * near;
        }
    }
    s.rough = saturate(I.surface.x + worn);
    // a picture without a map of its relief: what is dark in it lies a little deeper and shines less
    if (World.y > 0.0 && Counts.w >= 2.0 && (I.flags.x & (HAS_COLOR | HAS_NORMAL | HAS_MR | NEAREST | UNLIT | BLENDED | SKINNED | CUT)) == HAS_COLOR) {
        const float2 ux = ddx(i.uv), uy = ddy(i.uv);
        const float h0 = luma(c.rgb / max(I.color.rgb, 0.02)), hx = luma(AlbedoTex.SampleGrad(Repeat, i.uv + ux, ux, uy).rgb), hy = luma(AlbedoTex.SampleGrad(Repeat, i.uv + uy, ux, uy).rgb);
        const float3 wx = ddx(i.world), wy = ddy(i.world), r1 = cross(wy, n), r2 = cross(n, wx);
        const float det = dot(wx, r1), pixel = max(length(wx), length(wy)), deep = min(0.012, pixel * 1.6) * World.y * 2.0;
        s.n = n = normalize((abs(det) + 1e-12) * n - (det < 0.0 ? -1.0 : 1.0) * ((sqrt(hx) - sqrt(h0)) * r1 + (sqrt(hy) - sqrt(h0)) * r2) * deep);
        s.rough = saturate(s.rough + (0.32 - sqrt(h0)) * 0.3 * World.y * 2.0 * min(s.rough * 2.0, 1.0));
    }
    s.metal = I.surface.y;
    s.coat = (I.flags.z & 255) / 255.0; s.thin = (I.flags.z >> 8 & 255) / 255.0; s.velvet = (I.flags.z >> 16 & 255) / 255.0;
    if (I.extra.w > 0.0) {
        // tiny mirrors in the paint, each a little askew; far away only their sheen is left
        const float3 q = i.local / 0.0013, cell = floor(q);
        const float pixel = max(length(ddx(i.world)), length(ddy(i.world))), near = saturate(1.7 - pixel / 0.0013 * 0.8);
        s.flakes = I.extra.w;
        s.flake = near > 0.0 ? normalize(n + (float3(hash13(cell), hash13(cell + 17.0), hash13(cell + 41.0)) - 0.5) * 0.85) : 0.0;
        s.flake *= near;
    }
    if (I.flags.x & HAS_MR) { const float4 mr = pick(MetalRoughTex, i.uv, uv, gx, gy, deep); s.rough *= mr.g; s.metal *= mr.b; }
    if (kind < 5 && kind != 3) s.occ = 1.0;
    if (I.flags.x & HAS_OCC) s.occ = pick(OcclusionTex, i.uv, uv, gx, gy, deep).r;
    s.occ *= 1.0 - 0.75 * pit;                     // less of the sky is seen from down there
    s.emissive = I.emissive.rgb;
    if (I.flags.x & HAS_EMISSIVE) s.emissive *= pick(EmissiveTex, i.uv, uv, gx, gy, deep).rgb;
    // a photograph of the country by night: between its pixels the light belongs to the lamps along the streets
    [branch] if ((I.flags.x & (GROUND | HAS_EMISSIVE)) == (GROUND | HAS_EMISSIVE) && I.extra.y > 8.0 && max(s.emissive.r, s.emissive.g) > 1e-4) {
        const float2 w = i.world.xz + Origin.xz, d = float2(ddx(w).x * ddy(w).y - ddx(w).y * ddy(w).x, max(length(ddx(w)), length(ddy(w))));
        const float px = max(sqrt(abs(d.x)), d.y / 7.0), a = (hash13(float3(floor(w / 1900.0), 3.0)) - 0.5) * 2.0, sn = sin(a), cs = cos(a);
        const float2 r = float2(w.x * cs + w.y * sn, w.y * cs - w.x * sn), block = float2(170.0, 96.0), k = floor(r / block + 0.5), o = r - k * block;
        const float2 q = float2((frac(r.x / 34.0) - 0.5) * 34.0, o.y), t = float2(o.x, (frac(r.y / 32.0) - 0.5) * 32.0);        // streets both ways, a lamp every thirty metres
        const float wide = 3.2 + px * 0.55, sum = 6.2831853 * wide * wide;
        const float lamps = 0.55 * exp(-dot(q, q) / (2.0 * wide * wide)) * 34.0 * block.y / sum + 0.45 * exp(-dot(t, t) / (2.0 * wide * wide)) * 32.0 * block.x / sum;
        s.emissive *= lerp(lerp(1.0, lamps, saturate(2.0 - px / 14.0)), 1.0, 0.06) * lerp(0.75, 1.35, hash13(float3(floor(r / 33.0), 8.0)));
    }
    s.emissive = s.emissive * 2.0 + s.base * I.surface.w * 2.0;
    // a bumpy surface seen from far away is a rough one
    const float3 dx = ddx(n), dy = ddy(n);
    const float wide = min(dot(dx, dx) + dot(dy, dy), 0.18);
    s.rough = clamp(sqrt(sqrt(saturate(pow(s.rough, 4.0) + wide * 0.45))), 0.045, 1.0);
    return s;
}

/** No edge of a real thing is a line without width: the last millimetres of a box are round and catch the light, and there the surface is worn first. */
void roundEdges(inout Surface s, VsOut i, Instance I) {
    const float3 cx = float3(I.row0.x, I.row1.x, I.row2.x), cy = float3(I.row0.y, I.row1.y, I.row2.y), cz = float3(I.row0.z, I.row1.z, I.row2.z);
    const float3 size = float3(length(cx), length(cy), length(cz)), ln = normalize(i.localNormal), e = size * 0.5 - abs(i.local);        // metres to each pair of sides
    const float3 wx = ddx(i.world), wy = ddy(i.world);
    const float pixel = max(length(wx), length(wy)), wide = clamp(min(size.x, min(size.y, size.z)) * 0.06, 0.0015, 0.03);
    const float seen = saturate(wide * 1.6 / max(pixel, 1e-5) - 0.35) * World.w;                                                        // gone before it is smaller than a pixel
    if (seen <= 0.0) return;
    const float3 other = 1.0 - step(0.5, abs(ln)), k = saturate(1.0 - e / wide) * other;
    const float3 l = ln + sign(i.local) * k * k * seen;
    const float3 n = normalize(cx / size.x * l.x + cy / size.y * l.y + cz / size.z * l.z), plain = normalize(cx / size.x * ln.x + cy / size.y * ln.y + cz / size.z * ln.z);
    s.n = normalize(s.n + (n - plain));
    s.face = normalize(s.face + (n - plain));
    const float3 near3 = lerp(1e3, e, other);
    const float near = min(near3.x, min(near3.y, near3.z)), p = noise3(i.local * 7.0 + 5.0) * 0.6 + noise3(i.local * 31.0) * 0.4;
    const float worn = saturate(1.0 - near / (wide * (0.4 + 3.2 * p * p))) * smoothstep(0.35, 0.7, p) * seen * World.y;
    s.base = lerp(s.base, saturate(s.base * 1.5 + 0.05), worn * 0.55);
    s.rough = lerp(s.rough, s.metal > 0.5 ? s.rough * 0.7 : min(s.rough + 0.12, 1.0), worn);
}

/** Nothing real is the same all over: traces of hands and weather in the gloss, a fine grain in the shape. For surfaces that have no pictures of their own. */
void giveLife(inout Surface s, VsOut i, Instance I) {
    const float3 size = float3(length(float3(I.row0.x, I.row1.x, I.row2.x)), length(float3(I.row0.y, I.row1.y, I.row2.y)), length(float3(I.row0.z, I.row1.z, I.row2.z)));
    const float3 p = i.local * size;                                // metres, and it stays on the thing when that moves
    const float3 wx = ddx(p), wy = ddy(p);
    const float pixel = max(length(wx), length(wy)), k = World.y;
    const float soft = 0.55 * noise3(p * 1.3 + 3.1) + 0.3 * noise3(p * 4.7 + 11.0) + 0.15 * noise3(p * 13.0) - 0.5;
    const float smear = smoothstep(0.5, 0.8, noise3(p * float3(2.1, 5.3, 2.1) + 23.0)) * noise3(p * 9.0);
    s.rough = saturate(s.rough + k * (soft * 0.34 + smear * 0.12) * min(s.rough * 3.0 + 0.12, 1.0));
    s.base *= 1.0 + k * soft * lerp(0.20, 0.06, s.metal);
    // the grain is gone before it is smaller than a pixel
    const float fine = saturate(1.6 - pixel * 260.0) * (1.0 - s.metal) * smoothstep(0.25, 0.6, s.rough);
    if (fine > 0.0) {
        const float3 q = p * 190.0;
        const float h0 = noise3(q), hx = noise3(q + wx * 190.0) - h0, hy = noise3(q + wy * 190.0) - h0;
        const float3 dx = ddx(i.world), dy = ddy(i.world), r1 = cross(dy, s.n), r2 = cross(s.n, dx);
        const float det = dot(dx, r1);
        s.n = normalize((abs(det) + 1e-12) * s.n - (det < 0.0 ? -1.0 : 1.0) * (hx * r1 + hy * r2) * 0.0011 * k * fine);
        s.base *= 1.0 + (h0 - 0.5) * 0.10 * k * fine;
    }
}

/** Rings where drops fall: two layers of cells, each with a drop at a time of its own. */
float2 rings(float2 p, float time) {
    float2 sum = 0.0;
    [unroll] for (int j = 0; j < 2; j++) {
        const float2 q = p * (j ? 3.1 : 2.3) + j * 17.3, cell = floor(q);
        const float3 r = float3(hash13(float3(cell, 1.0 + j)), hash13(float3(cell, 5.0 + j)), hash13(float3(cell, 9.0 + j)));
        const float t = frac(time * 1.1 + r.z), far = t * 0.42;
        const float2 d = q - cell - 0.5 - (r.xy - 0.5) * 0.3;
        const float l = length(d), w = (l - far) * 34.0;
        sum += d / max(l, 1e-3) * sin(w) * exp(-w * w * 0.10) * (1.0 - t) * (1.0 - t) * smoothstep(0.5, 0.42, l);
    }
    return sum;
}
/** What falls from the air or grows stays on the thing it lies on: snow, dust, sand, moss, ash, frost. Thick where it is flat, in patches at the edge of that, nothing below. */
void settle(inout Surface s, VsOut i, Instance I) {
    static const float4 LOOK[6] = {float4(0.86, 0.89, 0.93, 0.62), float4(0.36, 0.31, 0.25, 0.95), float4(0.52, 0.38, 0.21, 0.92), float4(0.055, 0.085, 0.018, 0.96), float4(0.13, 0.13, 0.135, 0.97), float4(0.80, 0.86, 0.92, 0.34)};      // colour (linear), roughness
    static const float4 WAY[6] = {float4(0.62, 1.0, 0.0060, 0.10), float4(0.30, 0.62, 0.0004, 0.35), float4(0.72, 1.0, 0.0030, 0.12), float4(0.25, 1.0, 0.0070, 0.16), float4(0.45, 0.90, 0.0008, 0.25), float4(-0.40, 0.55, 0.0006, 0.45)};    // how flat it has to be, how thick at the most, its relief, how soft its edge
    const uint k = clamp((uint)Layer.x, 1u, 6u) - 1u;
    const float3 size = float3(length(float3(I.row0.x, I.row1.x, I.row2.x)), length(float3(I.row0.y, I.row1.y, I.row2.y)), length(float3(I.row0.z, I.row1.z, I.row2.z)));
    const float3 p = i.local * size / max(Layer.z, 0.01), wx = ddx(p), wy = ddy(p);
    const float pixel = max(length(wx), length(wy));
    const float n = 0.50 * noise3(p * 0.9 + 7.0) + 0.30 * noise3(p * 3.1 + 19.0) + 0.20 * lerp(0.5, noise3(p * 11.0 + 3.0), saturate(1.5 - pixel * 14.0));
    const float hollow = 1.0 - s.occ;                                                   // it gathers in the joints
    const float up = lerp(s.face.y, s.n.y, 0.55) + hollow * (k == 3u ? 0.8 : 0.35);
    const float need = lerp(1.25, WAY[k].x - 0.35, saturate(Layer.y));
    const float lies = saturate(smoothstep(need - WAY[k].w, need + WAY[k].w, up + (n - 0.5) * 0.9)) * WAY[k].y * saturate(Layer.y * 8.0);
    if (lies <= 0.002) return;
    float4 look = LOOK[k];
    look.rgb *= 0.86 + 0.28 * n;
    // its own shape: soft, and higher in the middle of a patch than at its rim
    const float fine = saturate(1.6 - pixel * 22.0);
    float3 own = normalize(lerp(s.n, s.face, 0.8 * lies));
    if (fine > 0.0) {
        const float3 q = p * 6.0;
        const float h0 = noise3(q) + 0.35 * noise3(q * 4.3), hx = noise3(q + wx * 6.0) + 0.35 * noise3((q + wx * 6.0) * 4.3) - h0, hy = noise3(q + wy * 6.0) + 0.35 * noise3((q + wy * 6.0) * 4.3) - h0;
        const float3 dx = ddx(i.world), dy = ddy(i.world), r1 = cross(dy, own), r2 = cross(own, dx);
        const float det = dot(dx, r1);
        own = normalize((abs(det) + 1e-12) * own - (det < 0.0 ? -1.0 : 1.0) * (hx * r1 + hy * r2) * WAY[k].z * 3.0 * Layer.z * fine);
        look.rgb *= 1.0 + (h0 - 0.67) * 0.16 * fine;
    }
    // grains that catch the sun
    if (k == 0u || k == 5u) {
        const float3 g = floor(i.local * size * 420.0);
        const float glint = step(0.9965, hash13(g)) * saturate(1.0 - length(wx) * Layer.z * 260.0);
        look.w = lerp(look.w, 0.12, glint);
    }
    s.base = lerp(s.base, look.rgb, lies);
    s.rough = lerp(s.rough, look.w, lies);
    s.metal *= 1.0 - lies;
    s.coat *= 1.0 - lies;
    s.emissive *= 1.0 - lies;
    s.n = normalize(lerp(s.n, own, lies));
}

/** Rain has been here: what soaks it up gets darker, what does not gets a film of it, and it stands where the ground is flat. */
void makeWet(inout Surface s, VsOut i, bool blended) {
    const float wet = World.x, up = s.face.y;
    const float open = smoothstep(-0.3, 0.5, up), soak = (1.0 - s.metal) * smoothstep(0.25, 0.75, s.rough);
    s.base *= lerp(1.0, 0.52, wet * soak * (0.35 + 0.65 * open));
    s.rough = lerp(s.rough, max(s.rough * 0.42, 0.10), wet * (0.35 + 0.65 * open));
    if (blended || up < 0.9) return;
    const float2 p = i.world.xz;
    const float low = 0.62 * noise3(float3(p * 0.33, 4.0)) + 0.28 * noise3(float3(p * 1.1, 9.0)) + 0.10 * noise3(float3(p * 3.7, 2.0)) + (s.n.y - 1.0) * 1.5 + (s.occ - 1.0) * -0.25;
    const float level = lerp(0.80, 0.40, saturate(wet * 1.1 - 0.1)), deep = smoothstep(level, level + 0.07, low) * smoothstep(0.93, 0.985, up) * saturate(wet * 5.0);
    if (deep <= 0.0) return;
    float3 n = normalize(lerp(s.n, s.face, deep));
    const float near = saturate(1.3 - length(CamPos.xyz - i.world) / 26.0);
    if (World.z > 0.0 && near > 0.0) { const float2 r = rings(p, SunDir.w) * 0.24 * World.z * near * deep; n = normalize(n + float3(r.x, 0.0, r.y)); }
    s.n = n;
    s.rough = lerp(s.rough, 0.035, deep);
    s.base *= lerp(1.0, 0.62, deep);
    s.metal *= 1.0 - deep;
    s.occ = lerp(s.occ, 1.0, deep);
}

/** Comes and goes point by point, so that nothing pops up: with the time (flags.y), and with the distance (flags.w: from where on it is seen, up to where, in steps of 2 m). Two versions of a thing that share a distance fit together without a hole. */
void melt(Instance I, float3 world, float2 px) {
    const float n = frac(52.9829189 * frac(dot(floor(px) + 5.588238 * (any(Proj.zw != 0.0) ? fmod(Look.w, 64.0) : 0.0), float2(0.06711056, 0.00583715))));
    if (n >= asfloat(I.flags.y)) discard;
    const float d = distance(world, CamPos.xyz), from = (I.flags.w & 65535) * 2.0, to = (I.flags.w >> 16) * 2.0;
    if (from > 0.0 && n >= saturate((d - from * 0.86) / (from * 0.14))) discard;
    if (to > 0.0 && n < saturate((d - to * 0.86) / (to * 0.14))) discard;
}
Surface surfaceAt(VsOut i, bool front) {
    Surface s = (Surface)0;
    const Instance I = Instances[i.id];
    const uint flags = I.flags.x;
    [branch] if ((flags & MELTS) != 0) melt(I, i.world, i.pos.xy);
    [branch] if ((flags & TERRAIN) != 0) s = groundAt(i, I); else s = objectAt(i, front);
    [branch] if (World.y > 0.0 && (flags & (HAS_COLOR | HAS_NORMAL | HAS_MR | UNLIT | TERRAIN | BLENDED | SKINNED)) == 0) giveLife(s, i, I);
    [branch] if ((flags & (BOX | UNLIT)) == BOX) roundEdges(s, i, I);
    [branch] if (Layer.x > 0.0 && (flags & (UNLIT | BLENDED | CATCHER | CLEAN)) == 0) settle(s, i, I);
    [branch] if (World.x > 0.0 && (flags & UNLIT) == 0) makeWet(s, i, (flags & BLENDED) != 0);
    return s;
}

struct PreOut { float4 normal : SV_Target0; float2 motion : SV_Target1; };
PreOut prePs(VsOut i, bool front : SV_IsFrontFace) {
    const Surface s = surfaceAt(i, front);
    PreOut o;
    // what the reflections go by is the uppermost layer
    o.normal = float4(s.coat > 0.0 ? normalize(lerp(s.n, s.face, s.coat)) : s.n, lerp(s.rough, min(s.rough, 0.06), s.coat));
    o.motion = (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5);
    return o;
}

/** The same when nobody asks for the normals (low quality): what covers a pixel, and how it moved. Phones have the material worked out once and not twice. */
float2 motionPs(VsOut i) : SV_Target { return (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5); }
float2 motionCutPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    surfaceAt(i, front);                    // of all of it only the holes are left
    return (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5);
}

// ---- light

float cascadeShadow(float3 w, float3 n, float dist, float2 px) {
    const int count = (int)Counts.z;
    if (count == 0) return 1.0;
    int c = 0;
    while (c < count && dist > CascadeEnd[c]) c++;
    if (c >= count) return 1.0;
    // near the border of a cascade some pixels already take the next one: no visible edge
    const float start = c > 0 ? CascadeEnd[c - 1] : 0.0, part = (dist - start) / (CascadeEnd[c] - start);
    const float r = ign(px, Look.w);
    if (c + 1 < count && part > 0.85 && (part - 0.85) / 0.15 > r) c++;
    const float texel = CascadeTexel[c];
    const float slope = saturate(1.0 - dot(n, -SunDir.xyz));
    const float4 p = mul(Cascade[c], float4(w + n * texel * (1.0 + 2.5 * slope), 1.0));
    const float2 uv = toUv(p.xy);
    float2 size; float layers;
    SunShadow.GetDimensions(size.x, size.y, layers);
    const float z = p.z + 0.0004;
    float s = 0.0;
    const bool high = Counts.w >= 1.0;
    const float angle = r * 6.2831853;
    // wider where the thing that casts the shadow is far away
    float blur = 1.6;
    if (high) {
        float gap = 0.0, hits = 0.0;
        [unroll] for (int k = 0; k < 6; k++) {
            const float a = angle + k * 2.39996, q = sqrt((k + 0.5) / 6.0) * 0.16 / texel;
            const float d = SunShadow.SampleLevel(Point, float3(uv + float2(cos(a), sin(a)) * min(q, 14.0) / size, c), 0);
            if (d > z) { gap += d - z; hits += 1.0; }
        }
        if (hits > 0.0) blur = clamp(gap / hits / length(Cascade[c][2].xyz) * 0.02 / texel, 1.0, 12.0);
        else return 1.0;
    }
    const int taps = high ? 14 : 6;
    [loop] for (int k = 0; k < taps; k++) {
        const float a = angle + k * 2.39996, q = sqrt((k + 0.5) / taps) * blur;
        s += SunShadow.SampleCmpLevelZero(Shadow, float3(uv + float2(cos(a), sin(a)) * q / size, c), z);
    }
    s /= taps;
    return c == count - 1 ? lerp(s, 1.0, saturate((part - 0.8) / 0.2)) : s;
}

/** How much sunlight gets through to a point inside or behind something: the map of shadows knows how thick the thing is there. far: metres after which a third is left. */
float sunThrough(float3 w, float dist, float2 px, float far) {
    const int count = (int)Counts.z;
    int c = 0;
    while (c < count && dist > CascadeEnd[c]) c++;
    if (c >= count) return 1.0;
    const float4 p = mul(Cascade[c], float4(w, 1.0));
    const float2 uv = toUv(p.xy);
    float2 size; float layers;
    SunShadow.GetDimensions(size.x, size.y, layers);
    const float metres = length(Cascade[c][2].xyz), angle = ign(px, Look.w) * 6.2831853;
    float s = 0.0;
    [unroll] for (int k = 0; k < 6; k++) {
        const float a = angle + k * 2.39996, r = sqrt((k + 0.5) / 6.0) * (1.0 + 0.25 * far / CascadeTexel[c]);
        s += exp(-max(SunShadow.SampleLevel(Point, float3(uv + float2(cos(a), sin(a)) * min(r, 8.0) / size, c), 0) - p.z, 0.0) / metres / far);
    }
    return s / 6.0;
}

float spotShadow(int map, float3 w, float3 n, float2 px) {
    float4 p = mul(SpotMatrix[map], float4(w + n * 0.03, 1.0));
    if (p.w <= 0.0) return 1.0;
    float2 size; float layers;
    SpotShadow.GetDimensions(size.x, size.y, layers);
    const float angle = ign(px, Look.w) * 6.2831853;
    float blur = 2.2 / size.x;
    int taps = 8;
    [branch] if (Counts.w >= 2.0) {
        // a lamp is no point: the farther what casts the shadow is from where it falls, the softer it gets
        const float lamp = 0.07, zoom = length(SpotMatrix[map][0].xyz) * 0.5;       // metres; picture of the map for one metre at a distance of one
        const float wide = min(lamp * zoom / max(p.w * 0.35, 0.05), 0.06);
        const float2 uv = toUv(p.xy / p.w);
        float near = 0.0, hits = 0.0;
        [unroll] for (int k = 0; k < 8; k++) {
            const float a = angle + k * 2.39996, r = sqrt((k + 0.5) / 8.0) * wide;
            const float z = SpotShadow.SampleLevel(Point, float3(uv + float2(cos(a), sin(a)) * r, map), 0);
            if (z > p.z / p.w * 1.02 + min(0.0006, p.z / p.w * 0.01)) { near += 0.15 / z; hits += 1.0; }      // back to metres
        }
        if (hits < 0.5) return 1.0;
        if (hits > 7.5) return 0.0;                                                   // deep in the shadow: no edge is near
        near /= hits;
        const float soft = lamp * max(p.w - near, 0.0) / max(near, 0.1);              // metres of half shadow
        blur = clamp(soft * zoom / p.w, 1.4 / size.x, 0.05);
        p = mul(SpotMatrix[map], float4(w + n * (0.025 + blur / zoom * p.w * 0.6), 1.0));
        taps = 14;
    }
    const float3 q = p.xyz / p.w;
    const float2 at = toUv(q.xy);
    float s = 0.0;
    [loop] for (int k = 0; k < taps; k++) {
        const float a = angle + k * 2.39996, r = sqrt((k + 0.5) / taps) * blur;
        s += SpotShadow.SampleCmpLevelZero(Shadow, float3(at + float2(cos(a), sin(a)) * r, map), q.z * 1.004 + min(0.0004, q.z * 0.002));
    }
    return s / taps;
}

/** Light from one direction: Lambert and GGX with Smith's shadowing. */
float3 shade(Surface s, float3 V, float3 L, float3 F0, float3 radiance, float size, float3 again) {
    const float NdL = dot(s.n, L);
    if (NdL <= 0.0) return 0.0;
    const float3 H = normalize(L + V);
    const float NdV = max(dot(s.n, V), 1e-3), NdH = saturate(dot(s.n, H)), VdH = saturate(dot(V, H));
    const float a = s.rough * s.rough, a2 = max(a * a, size);
    const float d = NdH * NdH * (a2 - 1.0) + 1.0;
    const float D = a2 / (PI * d * d);
    const float vis = 0.5 / max(NdL * sqrt(NdV * NdV * (1.0 - a2) + a2) + NdV * sqrt(NdL * NdL * (1.0 - a2) + a2), 1e-5);
    const float3 F = F0 + (1.0 - F0) * pow(1.0 - VdH, 5.0);
    const float f90 = 0.5 + 2.0 * s.rough * VdH * VdH;                          // rough things are brighter against the light (Burley)
    const float soft = (1.0 + (f90 - 1.0) * pow(1.0 - NdL, 5.0)) * (1.0 + (f90 - 1.0) * pow(1.0 - NdV, 5.0));
    float3 o = (1.0 - F) * (1.0 - s.metal) * s.base / PI * soft + D * vis * F * again;
    if (s.velvet > 0.0) {                                                      // fibres that stand up: bright against the light (Charlie, Neubelt)
        const float e = 1.0 / 0.35, fuzz = (2.0 + e) * pow(max(1.0 - NdH * NdH, 1e-4), e * 0.5) / (2.0 * PI);
        o = o * (1.0 - 0.35 * s.velvet) + s.velvet * lerp(s.base, 1.0, 0.25) * fuzz * 0.6 / (4.0 * (NdL + NdV - NdL * NdV));
    }
    if (s.flakes > 0.0) {
        const float3 tint = lerp(s.base, 1.0, 0.3);
        const float dm = NdH * NdH * (0.10 - 1.0) + 1.0;                        // all of them together: a soft metal
        o = o * (1.0 - 0.45 * s.flakes) + tint * s.flakes * (0.10 / (PI * dm * dm) * 0.32 / max(NdL + NdV, 0.2));
        const float many = dot(s.flake, s.flake);
        if (many > 0.0) { const float h = saturate(dot(s.flake / sqrt(many), H)), df = h * h * (0.0009 - 1.0) + 1.0; o += tint * s.flakes * many * min(0.0009 / (PI * df * df), 40.0) * 0.10; }
    }
    o *= NdL;
    if (s.coat > 0.0) {                                                        // varnish: smooth, over everything, of the shape alone
        const float cL = saturate(dot(s.face, L)), cV = max(dot(s.face, V), 1e-3), cH = saturate(dot(s.face, H)), c2 = max(0.000013, size);
        const float q = cH * cH * (c2 - 1.0) + 1.0, fc = (0.04 + 0.96 * pow(1.0 - VdH, 5.0)) * s.coat;
        o = o * (1.0 - fc) + c2 / (PI * q * q) * 0.5 / max(cL * sqrt(cV * cV * (1.0 - c2) + c2) + cV * sqrt(cL * cL * (1.0 - c2) + c2), 1e-5) * fc * cL;
    }
    return o * radiance;
}

/** Light that goes into a leaf, skin, wax or cloth and comes out elsewhere: past the edge of the shadow, and on the other side. */
float3 inside(Surface s, float3 V, float3 L, float3 radiance) {
    const float NdL = dot(s.n, L);
    const float3 tint = s.base / max(max(s.base.r, max(s.base.g, s.base.b)), 1e-3);
    const float3 w = 0.5 * s.thin * lerp(1.0, tint, 0.8), past = max(saturate((NdL + w) / ((1.0 + w) * (1.0 + w))) - saturate(NdL), 0.0);
    const float behind = saturate(-NdL) * 0.45 + pow(saturate(dot(V, -normalize(L + s.n * 0.35))), 5.0) * 0.9;
    return (past + behind * s.thin * lerp(1.0, tint, 0.7)) * s.base * (1.0 - s.metal) / PI * radiance;
}

/** How much of the light from all around is reflected (Karis' approximation of the integral). */
float3 envBrdf(float3 F0, float rough, float NdV) {
    const float4 r = rough * float4(-1.0, -0.0275, -0.572, 0.022) + float4(1.0, 0.0425, 1.04, -0.04);
    const float a = min(r.x * r.x, exp2(-9.28 * NdV)) * r.x + r.y;
    const float2 ab = float2(-1.04, 1.04) * a + r.zw;
    return F0 * ab.x + ab.y;
}

#ifdef RAYS
/** What is seen in a direction, by one ray. */
float3 seenFrom(float3 from, float3 dir, float2 px) {
    float3 keep = 1.0, gain = 0.0;
    const RayHit h = look(from, dir, 150.0, ign(px + 13.0, Look.w), keep, gain);
    if (h.t < 0.0) return gain + keep * EnvSpecular.SampleLevel(Clamp, dir, 0.0).rgb * SkyBottom.w;
    const float3 p = from + dir * h.t;
    const float3 l = h.emissive + h.base * (straightLight(h, p, ign(px + 13.0, Look.w)) + EnvDiffuse.SampleLevel(Clamp, h.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.3);
    const float dist = length(p - CamPos.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
    return gain + keep * min(lerp(l, Fog.rgb, f * f * (3.0 - 2.0 * f)), 24.0);
}
#endif

/** How much of the light a smooth surface throws back (Fresnel, exact). slow: the index of refraction. */
float mirrored(float c, float slow) {
    const float g = sqrt(max(slow * slow - 1.0 + c * c, 0.0)), a = (g - c) / (g + c), b = (c * (g + c) - 1.0) / (c * (g - c) + 1.0);
    return saturate(0.5 * a * a * (1.0 + b * b));
}

/** What is around, as a surface with this roughness mirrors it: the things near the camera where a cube of them was drawn, and the sky behind them. */
float3 surroundings(float3 world, float3 dir, float rough, float3 sky, float open, float2 px) {
#ifndef RAYS
    if (NearAt.w > 0.0) {
        // the cube was seen from the camera, not from here: look for the point where the reflected line meets what stands there
        const float3 o = world - NearAt.xyz;
        float2 size;
        NearFar.GetDimensions(size.x, size.y);
        // a little beside: the points of the cube become grain, and that the frames together make smooth
        const float3 beside = (float3(ign(px, Look.w), ign(px + 19.0, Look.w), ign(px + 47.0, Look.w)) - 0.5) * 3.4 / size.x;
        const float b = dot(o, dir), c = dot(o, o);
        float t = 60.0;
        [unroll] for (int k = 0; k < 4; k++) {
            const float far = NearFar.SampleLevel(Point, normalize(o + dir * t) + beside, 0.0).a;
            const float reach = far > 0.0 ? far : 500.0;
            const float q = b * b - c + reach * reach;
            t = lerp(t, max(q > 0.0 ? sqrt(q) - b : 0.0, 0.05), k == 0 ? 1.0 : 0.75);
        }
        const float4 near = Near.SampleLevel(Clamp, normalize(o + dir * t) + beside, rough * 5.0);
        return near.rgb * NearAt.w + sky * (1.0 - near.a * NearAt.w) * open;
    }
#endif
    return sky * open;
}

/** All light on a surface, and the fog in front of it. depth: distance along the view; through: how much sun comes through from behind. */
float4 light(in Surface s, float3 world, float depth, float2 px, uint flags, float through) {
    const float3 toCam = CamPos.xyz - world;
    const float dist = length(toCam);
    const float3 V = toCam / max(dist, 1e-5);
    float3 col = s.emissive, behind = 0.0, unshaded = 0.0;
    float alpha = s.alpha;
    if (flags & UNLIT) col += s.base;
    else {
        const float2 uv = px * Screen.zw;
        const float slow = s.bend > 1.001 ? s.bend : 1.5;
        const float3 F0 = (flags & CATCHER) ? 0.0 : lerp(s.glass > 0.0 ? (slow - 1.0) * (slow - 1.0) / ((slow + 1.0) * (slow + 1.0)) : 0.04, s.base, s.metal);
        // what a rough metal loses at the first bounce comes out after the second (Fdez-Agüera, Turquin)
        const float NoV = saturate(dot(s.n, V));
        const float3 whole = envBrdf(1.0, s.rough, NoV), again = 1.0 + F0 * (1.0 / max(whole.x, 0.05) - 1.0);
        const float3 sun = -SunDir.xyz;
        const float facing = dot(s.face, sun);
        if (dot(SunColor.rgb, 1.0) > 0.0 && (facing > -0.05 || through > 0.0 || s.thin > 0.0)) {
            if (s.thin > 0.0) {                                     // the thing itself does not stop this light, others do
                const float open = sunThrough(world, dist, px, 0.04 + 0.22 * s.thin) * cloudShade(world);
                if (open > 0.0) col += inside(s, V, sun, SunColor.rgb * open * PI * 0.42);
            }
            float sh = cascadeShadow(world, s.face, dist, px) * cloudShade(world);
#ifdef RAYS
            // the rays know every small thing; the maps those that rays do not see: figures that are bent by bones
            if (More.z > 0.0 && (flags & BLENDED) == 0) { const float r = SunRays.SampleLevel(Point, uv, 0).x; sh = min(sh, r) * max(r, 1.0); }          // more than all of it: a lens of glass
#endif
            if ((flags & BLENDED) == 0) sh *= Contact.SampleLevel(Point, uv, 0).x;
            float3 sunlight = SunColor.rgb;
            if (sh > 0.0 && (flags & BLENDED) == 0) {
                float3 glass, tinted = sunTint(SunTint, world + s.face * 0.01, px, glass);
#ifdef RAYS
                if (More.z > 0.0) tinted /= max(luma(glass), 0.04);              // how strong it is behind glass, the rays know better: only its colour is missing
#endif
                sunlight *= tinted;
            }
            if (through > 0.0) col += s.base * sunlight * sh * through * (0.25 + 0.75 * pow(saturate(dot(-V, sun)), 3.0));
            sh *= 1.0 - s.buried;
            unshaded += SunColor.rgb * (0.42 * saturate(facing));
            if (sh > 0.0) col += shade(s, V, sun, F0, sunlight * sh * PI * 0.42, 0.00002, again);
        }
        // lamps: only those that reach this part of the view
        const uint3 cell = uint3(min(uint2(px * ClusterScale.xy), uint2(15, 8)), clamp((int)(log(max(depth, 0.1)) * ClusterScale.z + ClusterScale.w), 0, 23));
        const uint entry = Clusters[cell.x + cell.y * 16 + cell.z * 144];
        const uint first = entry >> 8, count = entry & 255;
#ifdef RAYS
        const bool known = Puffs2.z > 0.0 && (flags & BLENDED) == 0;
        const float arrives = known ? Contact.SampleLevel(Point, uv, 0).y : 1.0;
#endif
        [loop] for (uint k = 0; k < count; k++) {
            const Light l = Lights[LightList[first + k]];
            const bool thing = l.dir.w < -0.5;                      // something that glows: near it, it is as bright as it is
            const float3 mid = l.pos.xyz - world;
            float much = 0.0;
            const float3 d = thing && l.color.w > 0.0 ? alongTube(mid, l.dir.xyz, l.color.w, l.cone.x, much) : mid;
            const float r = length(d);
            const float3 L = d / max(r, 1e-4);
            const float x = r / l.pos.w;
            float att = saturate(1.0 - x * x * x * x);
            att *= att;
            att = much > 0.0 ? att * much : att / (r * r * 0.25 + (thing ? l.cone.x : 0.6));
            if (l.dir.w > 0.5) att *= smoothstep(l.cone.y, l.cone.x, dot(-L, l.dir.xyz));
            if (att * max(l.color.r, max(l.color.g, l.color.b)) <= 0.0001) continue;                          // too far to be seen: no shadow has to be looked up for it
            if (s.thin <= 0.0 && dot(s.n, L) <= 0.0) continue;       // it is behind the surface
            if (s.thin > 0.0) col += inside(s, V, L, l.color.rgb * att * 4.0) * (l.cone.z >= 0.0 && dot(s.face, L) <= 0.0 ? 0.6f : 1.0f);
            if (l.cone.z >= 0.0) {
                int map = (int)l.cone.z;
                if (l.dir.w < 0.5) { const float3 m = abs(mid); map += m.x > m.y && m.x > m.z ? (mid.x < 0.0 ? 0 : 1) : m.y > m.z ? (mid.y < 0.0 ? 2 : 3) : (mid.z < 0.0 ? 4 : 5); }
                att *= spotShadow(map, world, s.face, px);
            }
#ifdef RAYS
            else if (known && l.cone.w > 0.0) att *= arrives;       // the rays of all lamps together, smoothed (lampRayPs)
            else if (l.cone.w > 0.0 && dot(s.n, L) > 0.0) {         // no map for this lamp: a ray to a point in it
                const float2 u = spread(px + k * 17.0, Look.w);
                const float c = u.x * 2.0 - 1.0, q = sqrt(1.0 - c * c), a = u.y * 6.2831853;
                const float3 to = (much > 0.0 ? mid + l.dir.xyz * ((frac(u.x * 7.13 + u.y) - 0.5) * l.color.w) : d) + float3(q * cos(a), q * sin(a), c) * l.cone.w - s.face * 0.015;
                const float rr = length(to);
                if (blocked(world + s.face * (thing ? 0.006 : 0.015), to / rr, rr - l.cone.w * (thing ? 1.8 : 1.0) - (thing ? 0.004 : 0.07), thing ? 16 : 2)) continue;
            }
#endif
            // as large as a bulb; a thing that glows is seen itself in what is smooth
            if (thing) { Surface dull = s; dull.coat = 0.0; col += shade(dull, V, L, F0, l.color.rgb * att * 4.0, saturate(l.cone.w * l.cone.w / (r * r + 0.0001)) * 0.3, again * smoothstep(0.25, 0.6, s.rough)); }
            else col += shade(s, V, L, F0, l.color.rgb * att * 4.0, min(0.0009 / (r * r + 0.01), 0.05) + 0.00002, again);
        }
        // light from the surroundings
        const float NdV = saturate(dot(s.n, V));
        const float ao = min(s.occ, (flags & BLENDED) != 0 ? 1.0 : Occlusion.SampleLevel(Clamp, uv, 0));
        const float3 R = reflect(-V, s.n);
        float3 irr = EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb;
        irr = lerp(luma(irr).xxx, irr, 0.7) * 0.7;                   // light bounces between things and loses its colour
        float3 spec = EnvSpecular.SampleLevel(Clamp, lerp(R, s.n, s.rough * s.rough * 0.5), s.rough * 5.0).rgb * SkyBottom.w * lerp(1.0, Ambient.rgb, 0.5);
        const float3 E = min(envBrdf(F0, s.rough, NdV) * again, 1.0);
        const float specOcc = saturate(pow(NdV + ao, exp2(-16.0 * s.rough - 1.0)) - 1.0 + ao);
        // light that surfaces throw at each other: near white ones corners stay brighter
        const float3 bounce = max(ao.xxx, ((2.0404 * s.base - 0.3324) * ao - 4.7951 * s.base + 0.6417) * ao * ao + (2.7552 * s.base + 0.6903) * ao);
        float open = 1.0;
        float3 around = irr * Ambient.rgb * SkyBottom.w * bounce;
        if (More.x > 0.0 && (flags & BLENDED) == 0) {
            const float4 b = Bounce.SampleLevel(Clamp, uv, 0);
            if (flags & CATCHER) unshaded += EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb * Ambient.rgb * SkyBottom.w - irr * Ambient.rgb * SkyBottom.w;
            open = lerp(0.06, 1.0, saturate(luma(b.rgb) / max(luma(EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb * Ambient.rgb) * SkyBottom.w, 1e-4)));      // indoors no sky is mirrored
            around = b.rgb * lerp(1.0, bounce, 0.55) * More.x;
        }
        if (flags & CATCHER) {
            // nothing but the photograph, as much darker or brighter here as the things of the scene make it
            unshaded += irr * Ambient.rgb * SkyBottom.w;
            const float3 seen = AlbedoTex.SampleLevel(Repeat, skyUv(skyWay(CamPos.xyz, -V)), 0).rgb * Air.z;
            return float4(clean(seen * clamp((col + around) / max(unshaded, 1e-4), 0.0, 8.0)), 0.0);
        }
        spec = surroundings(world, normalize(lerp(R, s.n, s.rough * s.rough * 0.5)), s.rough, spec, open, px) * specOcc;
        float3 top = 0.0, under = 1.0;
        if (s.coat > 0.0) {
            const float cV = saturate(dot(s.face, V)), fc = envBrdf(0.04, 0.06, cV).x * s.coat;
            const float3 r = reflect(-V, s.face);
            top = surroundings(world, r, 0.06, EnvSpecular.SampleLevel(Clamp, r, 0.3).rgb * SkyBottom.w * lerp(1.0, Ambient.rgb, 0.5), open, px) * saturate(pow(cV + ao, 0.3) - 1.0 + ao);
            under = 1.0 - fc;
            top *= fc;
            if (Look.z > 0.0 && (flags & BLENDED) == 0) { const float4 ssr = Reflections.SampleLevel(Clamp, uv, 0); top = lerp(top, ssr.rgb * fc, ssr.a * Look.z); spec = lerp(spec, ssr.rgb, ssr.a * Look.z * (1.0 - s.coat)); }
        } else if (Look.z > 0.0 && (flags & BLENDED) == 0) { const float4 ssr = Reflections.SampleLevel(Clamp, uv, 0); spec = lerp(spec, ssr.rgb, ssr.a * Look.z); }
        if (s.thin > 0.0) around += EnvDiffuse.SampleLevel(Clamp, -s.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.35 * s.thin * ao;      // the sky behind it
        if (s.velvet > 0.0) around += irr * Ambient.rgb * SkyBottom.w * ao * s.velvet * pow(1.0 - NdV, 3.0) * 1.2;
        if (s.flakes > 0.0) around = lerp(around, EnvSpecular.SampleLevel(Clamp, R, 3.2).rgb * SkyBottom.w * lerp(1.0, Ambient.rgb, 0.5) * open * ao, s.flakes * 0.5);
        const float3 deep = s.base * (1.0 - s.metal) * (1.0 - E) * around;
        if (s.glass > 0.0) {
            const float F = lerp(mirrored(NdV, slow), E.g, smoothstep(0.1, 0.6, s.rough));
#ifdef RAYS
            if (s.rough < 0.5) spec = lerp(seenFrom(world + s.face * 0.012, dot(R, s.face) > 0.0 ? R : reflect(-V, s.face), px), spec, smoothstep(0.2, 0.5, s.rough));
#endif
            col += deep + spec * F;
            behind = s.behind * (1.0 - F);
        } else
#ifdef RAYS
        if (AirSun.w > 0.5 && (flags & BLENDED) != 0 && s.rough < 0.5) {
            // glass: what it mirrors is as strong as it is, however clear the glass itself may be
            const float3 seen = lerp(seenFrom(world + s.face * 0.012, dot(R, s.face) > 0.0 ? R : reflect(-V, s.face), px), spec, smoothstep(0.2, 0.5, s.rough));
            const float full = 1.0 - (1.0 - alpha) * (1.0 - saturate(luma(E)));
            col = ((col + deep) * alpha + seen * E) / max(full, 1e-3);
            alpha = full;
        } else
#endif
        col += (deep + spec * E) * under + top;
    }
    // fog of the scene
    const float f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
    float3 fog = Fog.rgb;
    if (Air.x > 0.5) fog = EnvSpecular.SampleLevel(Clamp, normalize(float3(-V.x, max(-V.y, 0.03), -V.z)), 1.5).rgb;       // far things take the colour of the sky behind them
    const float thick = f * f * (3.0 - 2.0 * f);
    col = lerp(col, fog, thick) + behind * (1.0 - thick);           // what is behind has its fog already
    if ((flags & BLENDED) != 0 && FlatOn.y > 0.0) { const float4 far = farAir(-V, dist); col = col * far.a + far.rgb; }       // the haze was drawn before these
    col = clean(col);
    if ((flags & BLENDED) == 0) alpha = 0.0;            // alpha of the picture: how much of it is see-through, for the anti-aliasing
    return float4(col, alpha);
}

float4 litPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Surface s = surfaceAt(i, front);
    return light(s, i.world, i.now.w, i.pos.xy, Instances[i.id].flags.x, 0.0);
}

#ifndef GRASS
// ---- bodies of glass: light goes in, is bent, is swallowed a little by the colour, and comes out on the other side, bent again. SceneColor and SceneDepth: the picture without them

/** The picture in the direction of a ray that left the glass: what the screen shows there, else what a ray finds. */
float3 onScreen(float3 p, float need, out bool good) {
    const float4 q = mul(ViewProjStill, float4(p, need < 0.0 ? 0.0 : 1.0));
    const float2 uv = toUv(q.xy / max(q.w, 1e-5));
    good = false;
    if (q.w <= 1e-5 || any(uv < 0.001) || any(uv > 0.999)) return 0.0;
    const float d = SceneDepth.SampleLevel(Point, uv, 0);
    good = need < 0.0 ? d <= 0.0 : d > 0.0 && abs(distanceOf(d) - q.w) < need;
    return SceneColor.SampleLevel(Clamp, uv, 0).rgb;
}
/** The same for what is too far or too thin for rays, land at the horizon or leaves: along the ray until it is behind what the screen shows. `start`: how far to look first. */
float3 alongScreen(float3 at, float3 dir, float start, out bool good) {
    float far = max(start, 0.1);
    float2 uv = 0.0;
    float off = 1.0;
    good = false;
    [unroll] for (int k = 0; k < 6; k++) {
        const float4 c = mul(ViewProjStill, float4(at + dir * far, 1.0));
        if (c.w <= 1e-3) return 0.0;
        uv = toUv(c.xy / c.w);
        if (any(uv < 0.001) || any(uv > 0.999)) return 0.0;
        const float d = SceneDepth.SampleLevel(Point, uv, 0);
        if (d <= 0.0) { off = 0.0; break; }                         // the sky
        const float there = distanceOf(d);
        off = abs(there - c.w) / max(c.w, 0.1);
        if (off < 0.004) break;
        far = max(far * lerp(1.0, there / c.w, 0.9), 0.05);
    }
    good = off < 0.12;
    return SceneColor.SampleLevel(Clamp, uv, 0).rgb;
}
float3 behindGlass(Surface s, float3 tint, float3 world, float3 V, float3 middle, float2 px) {
    float3 n = s.n;
    if (s.rough > 0.06) {                                           // frosted: every ray meets another small face
        const float3 u = chance(px, Look.w, 31);
        const float a = s.rough * s.rough, c = sqrt((1.0 - u.x) / (1.0 + (a * a - 1.0) * u.x)), q = sqrt(max(1.0 - c * c, 0.0)), t = u.y * 6.2831853;
        const float3 x = normalize(abs(n.y) < 0.9 ? cross(n, float3(0, 1, 0)) : cross(n, float3(1, 0, 0))), y = cross(n, x);
        n = normalize(x * (q * cos(t)) + y * (q * sin(t)) + n * c);
        if (dot(n, V) < 0.05) n = s.n;
    }
    const float dist = length(CamPos.xyz - world);
    float3 dir = s.bend > 1.001 ? refract(-V, n, 1.0 / s.bend) : -V, at = world, keep = 1.0;
    float inside = s.bend > 1.001 ? 0.0 : s.thick;
#ifdef RAYS
    if (s.bend > 1.001) {
        at -= s.face * (0.0008 + dist * 0.0003);
        [loop] for (int k = 0; k < 6; k++) {
            const RayHit h = trace(at, dir, 60.0, 5, false);
            if (h.t < 0.0) break;
            inside += h.t;
            at += dir * h.t;
            if (h.clear < 0.01) {                                   // something stands in the glass
                bool good;
                const float3 c = onScreen(at, 0.02 * dist + 0.01, good);
                const float3 l = good ? c : h.emissive + h.base * (straightLight(h, at, ign(px + 29.0, Look.w)) + EnvDiffuse.SampleLevel(Clamp, h.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.3);
                return l * exp(log(max(tint, 0.004)) * inside / s.thick);
            }
            if (!h.back) { at += dir * 0.001; continue; }
            const float3 out_ = refract(dir, h.face, s.bend);
            if (dot(out_, out_) < 0.5) { dir = reflect(dir, h.face); at += h.face * 0.0006; continue; }        // it is thrown back into the glass
            dir = normalize(out_);
            at -= h.face * 0.002;
            break;
        }
    } else at -= s.face * 0.004;
    const float3 swallow = exp(log(max(tint, 0.004)) * min(inside / s.thick, 6.0));
    float3 gain = 0.0;
    const RayHit h = look(at, dir, 200.0, ign(px + 29.0, Look.w), keep, gain);
    bool good;
    // a flat, clear pane: behind it is what the picture has at this very place, however far or fine it is
    if (s.bend <= 1.001 && s.rough <= 0.06) return swallow * (gain + keep * SceneColor.Load(int3(px, 0)).rgb);
    if (h.t < 0.0) {
        float3 c = alongScreen(at, dir, max(distanceOf(SceneDepth.SampleLevel(Point, px * Screen.zw, 0)) - dist, 200.0), good);
        if (good) return swallow * (gain + keep * c);
        c = onScreen(dir, -1.0, good);
        return swallow * (gain + keep * (good ? c : EnvSpecular.SampleLevel(Clamp, dir, 0.0).rgb * SkyBottom.w));
    }
    const float3 p = at + dir * h.t;
    float3 c = onScreen(p, 0.012 * length(p - CamPos.xyz) + 0.02, good);
    if (good) return swallow * (gain + keep * c);
    if (h.t > 3.0) { c = alongScreen(at, dir, h.t, good); if (good) return swallow * (gain + keep * c); }        // leaves: a ray goes past the one that the picture shows
    const float3 l = h.emissive + h.base * (straightLight(h, p, ign(px + 29.0, Look.w)) + EnvDiffuse.SampleLevel(Clamp, h.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.3);
    return swallow * (gain + keep * min(l, 24.0));
#else
    if (s.bend > 1.001) {
        // without rays every body is taken for a ball around its middle: that turns the picture over as a real one does
        const float3 to = middle - world;
        inside = clamp(2.0 * dot(dir, to), s.thick * 0.15, s.thick * 1.2);
        at = world + dir * inside;
        const float3 out_ = refract(dir, normalize(middle - at), s.bend);
        dir = dot(out_, out_) > 0.5 ? normalize(out_) : dir;
    }
    // along the ray until it is behind what the picture shows
    const float2 uv = px * Screen.zw;
    float far = max(distanceOf(SceneDepth.SampleLevel(Point, uv, 0)) - mul(ViewProjStill, float4(at, 1.0)).w, 0.1);
    float2 q = uv;
    bool sky = false;
    [unroll] for (int k = 0; k < 4; k++) {
        const float4 c = mul(ViewProjStill, float4(at + dir * min(far, 400.0), 1.0));
        if (c.w <= 1e-3) { sky = true; break; }
        q = toUv(c.xy / c.w);
        const float there = distanceOf(SceneDepth.SampleLevel(Point, saturate(q), 0));
        far = lerp(far, max(far + there - c.w, 0.05), 0.8);
    }
    const float3 swallow = exp(log(max(tint, 0.004)) * min(inside / s.thick, 6.0));
    const float2 e = saturate(min(q, 1.0 - q) * 16.0);
    const float3 around = EnvSpecular.SampleLevel(Clamp, dir, s.rough * 4.0).rgb * SkyBottom.w;
    if (sky || any(q < 0.0) || any(q > 1.0)) return swallow * around;
    return swallow * lerp(around, SceneColor.SampleLevel(Clamp, q, 0).rgb, e.x * e.y);
#endif
}

float4 glassPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Instance I = Instances[i.id];
    Surface s = surfaceAt(i, front);
    s.glass = I.extra.x; s.bend = I.extra.y; s.thick = I.extra.z;
    const float3 V = normalize(CamPos.xyz - i.world);
    if (dot(s.n, V) < 0.02) s.n = normalize(s.n + V * (0.02 - dot(s.n, V)));
    s.behind = behindGlass(s, s.base, i.world, V, float3(I.row0.w, I.row1.w, I.row2.w), i.pos.xy) * s.glass;
    s.base *= 1.0 - s.glass;
    return float4(light(s, i.world, i.now.w, i.pos.xy, I.flags.x, 0.0).rgb, 0.0);
}
/** Glass is drawn over the finished picture; for the smoothing afterwards its surface is what one sees there. */
float2 glassMotionPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Instance I = Instances[i.id];
    if (I.extra.y > 1.001 && front == ((I.flags.x & MIRRORED) != 0)) discard;       // the far side of a body
    if ((I.flags.x & CUT) != 0 && AlbedoTex.Sample(Repeat, i.uv).a * I.color.a < I.emissive.w) discard;
    return (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5);
}
#endif

#ifndef GRASS
/** A picture on whatever lies in the box of the instance; it comes from above, along Y. SceneDepth: how far things are, SceneColor: normals and roughness. */
float4 decalPs(VsOut i) : SV_Target {
    const Instance I = Instances[i.id];
    const int3 at = int3(i.pos.xy, 0);
    const float z = SceneDepth.Load(at);
    const float3 w = worldAt(i.pos.xy * Screen.zw, max(z, 1e-7));
    const float3 wx = ddx(w), wy = ddy(w);
    const float3 cx = float3(I.row0.x, I.row1.x, I.row2.x), cy = float3(I.row0.y, I.row1.y, I.row2.y), cz = float3(I.row0.z, I.row1.z, I.row2.z);
    const float3 d = w - float3(I.row0.w, I.row1.w, I.row2.w);
    const float3 p = float3(dot(cx, d) / max(dot(cx, cx), 1e-9), dot(cy, d) / max(dot(cy, cy), 1e-9), dot(cz, d) / max(dot(cz, cz), 1e-9));
    if (z <= 0.0 || z >= 1.0 || any(abs(p) > 0.5)) discard;
    const float4 under = SceneColor.Load(at);
    const float3 n = normalize(under.xyz), X = normalize(cx), Y = normalize(cy), Z = normalize(cz);
    float a = I.color.a * smoothstep(0.08, 0.4, dot(n, Y)) * smoothstep(0.5, 0.4, abs(p.y));       // not down the sides of things
    float2 uv = (p.xz + 0.5) * I.pattern2.zw;
    const float pixel = min(length(wx), length(wy));                                                 // at the edges of things one of them is far too long
    Surface s = (Surface)0;
    s.base = I.color.rgb;
    if (I.flags.x & HAS_COLOR) {
        float2 size;
        AlbedoTex.GetDimensions(size.x, size.y);
        const float4 t = AlbedoTex.SampleLevel(Repeat, uv, max(0.0, log2(pixel * max(size.x * I.pattern2.z / length(cx), size.y * I.pattern2.w / length(cz))) + Ambient.w));
        s.base *= t.rgb; a *= t.a;
    } else a *= smoothstep(1.0, 0.55, length(p.xz) * 2.0 + (noise3(float3(p.xz * 9.0, I.row0.w * 7.0 + I.row2.w * 3.0)) - 0.3) * 0.45);      // a spot
    if (a < 0.004) discard;
    s.n = s.face = n;
    if (I.flags.x & HAS_NORMAL) {
        float2 size;
        NormalTex.GetDimensions(size.x, size.y);
        const float3 tn = NormalTex.SampleLevel(Repeat, uv, max(0.0, log2(pixel * size.x * I.pattern2.z / length(cx)) + Ambient.w)).xyz * 2.0 - 1.0;
        s.n = normalize(n * max(tn.z, 0.1) + (X * tn.x - Z * tn.y) * I.surface.z);
    }
    s.rough = clamp(min(I.surface.x, lerp(1.0, under.w, World.x)), 0.045, 1.0);                      // wet, where the ground is wet
    s.metal = I.surface.y;
    s.coat = (I.flags.z & 255) / 255.0; s.thin = (I.flags.z >> 8 & 255) / 255.0; s.velvet = (I.flags.z >> 16 & 255) / 255.0;
    s.occ = 1.0; s.alpha = 1.0;
    s.emissive = s.base * I.surface.w * 2.0;
    return float4(light(s, w, mul(ViewProjStill, float4(w, 1.0)).w, i.pos.xy, I.flags.x & UNLIT, 0.0).rgb, a);
}
#endif

/** White where a selected object is. */
#if !defined(RAYS) && !defined(GRASS)
#include "memory.hlsl"
Texture2D Falls : PASS(5);              // the light that falls on what is around, as it is remembered

/** The scene as the surroundings of the camera are drawn, for mirrors: sun, lamps and a part of the light of the sky. a: how far away. */
float4 aroundPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Instance I = Instances[i.id];
    if (FlatOn.x > 1.5 && dot(float4(i.world, 1.0), Flat) < 0.002) discard;               // what lies behind a flat mirror is not seen in it
    const Surface s = surfaceAt(i, !front);                         // the sides of a cube are drawn as in a mirror
    const float3 to = CamPos.xyz - i.world;
    const float dist = max(length(to), 1e-3);
    float3 col = s.emissive;
    if (I.flags.x & CATCHER) return float4(AlbedoTex.SampleLevel(Repeat, skyUv(skyWay(CamPos.xyz, -to / dist)), 0).rgb * Air.z, dist);
    if (I.flags.x & UNLIT) col += s.base;
    else {
        const float3 V = to / dist, F0 = lerp(0.04, s.base, s.metal), body = s.base * (1.0 - s.metal) + F0 * 0.6;
        const float NdL = dot(s.n, -SunDir.xyz);
        float3 glass;
        if (NdL > 0.0 && dot(SunColor.rgb, 1.0) > 0.0) col += body * SunColor.rgb * sunTint(SunTint, i.world + s.face * 0.01, i.pos.xy, glass) * (NdL * 0.42 * cascadeShadow(i.world, s.face, dist, i.pos.xy) * cloudShade(i.world));
        const uint many = min((uint)Counts.x, 24);
        [loop] for (uint k = 0; k < many; k++) {
            const Light l = Lights[k];
            const float3 d = l.pos.xyz - i.world;
            const float r = length(d), x = r / l.pos.w;
            const float3 L = d / max(r, 1e-4);
            float att = saturate(1.0 - x * x * x * x);
            att = att * att / (r * r * 0.25 + 0.6) * saturate(dot(s.n, L));
            if (l.dir.w > 0.5) att *= smoothstep(l.cone.y, l.cone.x, dot(-L, l.dir.xyz));
            if (att <= 0.001) continue;
            if (l.cone.z >= 0.0) {
                int map = (int)l.cone.z;
                if (l.dir.w < 0.5) { const float3 m = abs(d); map += m.x > m.y && m.x > m.z ? (d.x < 0.0 ? 0 : 1) : m.y > m.z ? (d.y < 0.0 ? 2 : 3) : (d.z < 0.0 ? 4 : 5); }
                att *= spotShadow(map, i.world, s.face, i.pos.xy);
            }
            col += body * l.color.rgb * att * 4.0 / PI;
        }
        float3 falls = EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.45;
        if (Knows.x > 0.5) { Gap = Knows.yz; const float4 known = fallsOn(Falls, Boxes[0], Boxes[1], i.world, s.n, i.pos.xy, 0.0); if (known.a > 0.5) falls = known.rgb; }
        col += body * falls * s.occ;
    }
    const float f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
    float3 fog = Fog.rgb;
    if (Air.x > 0.5) fog = EnvSpecular.SampleLevel(Clamp, normalize(float3(-to.x, max(-to.y, 0.03 * dist), -to.z)), 1.5).rgb;
    return float4(min(clean(lerp(col, fog, f * f * (3.0 - 2.0 * f))), 60.0), dist);
}
#endif
float4 maskPs(VsOut i) : SV_Target { return 1.0; }

#ifdef GRASS
// ---- grass: blades around the camera, made here out of nothing but their number. AlbedoTex: heights of the terrain, NormalTex: its layers.

struct Blade { precise float4 pos : SV_Position; float3 world : TEXCOORD0; float3 normal : TEXCOORD1; float4 now : TEXCOORD2; float4 before : TEXCOORD3; float up : TEXCOORD4; nointerpolation float3 tint : TEXCOORD5; };

float2 hash22(float2 p) { float3 q = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.xx + q.yz) * q.zy); }

/** How far the wind bends a blade at a time. */
float2 sway(float2 at, float2 dir, float turn, float r, float time) {
    const float gust = noise3(float3(at * 0.09 - time * float2(0.9, 0.55), time * 0.12)), flutter = sin(time * (2.5 + r * 2.0) + turn * 3.0 + at.x) * 0.06;
    return dir * (0.22 + 0.3 * r) + float2(0.85, 0.5) * (gust * gust * 0.9 + flutter);
}
float3 blade(float2 bend, float tall, float t) { return float3(0, 1, 0) * tall * t * (1.0 - 0.28 * dot(bend, bend) * t) + float3(bend.x, 0.0, bend.y) * tall * t * t; }
Blade grassVs(uint v : SV_VertexID, uint id : SV_InstanceID) {
    Blade o;
    o.pos = float4(0.0, 0.0, -1.0, 0.0); o.world = 0.0; o.normal = float3(0, 1, 0); o.now = o.before = 1.0; o.up = 0.0; o.tint = 0.0;
    const uint side = (uint)GrassArea.z;
    const float2 cell = GrassArea.xy + float2(id % side, id / side);
    const float2 r = hash22(cell + 0.5), r2 = hash22(cell + 71.3);
    const float2 at = (cell + r) * GrassArea.w;                     // in the world
    const float size = GrassPlace.w;
    const float2 q = (at - GrassPlace.xz) / size + 0.5;
    if (any(q <= 0.002) || any(q >= 0.998)) return o;
    const float dist = distance(at, CamPos.xz);
    const float keep = 1.0 - smoothstep(GrassLook.z, GrassLook.w, dist);
    if (dist < GrassInner.x - r2.y * GrassInner.x * 0.25 || r2.x > keep) return o;
    const float points = GrassHeights.z;
    const float2 g = q * (points - 1.0);
    const int2 c = min((int2)g, (int)points - 2);
    const float2 f = g - c;
    const float4 a = AlbedoTex.Load(int3(c, 0)), b = AlbedoTex.Load(int3(c + int2(1, 0), 0)), d = AlbedoTex.Load(int3(c + int2(0, 1), 0)), e = AlbedoTex.Load(int3(c + int2(1, 1), 0));
    const float4 k = float4(a.r, b.r, d.r, e.r) * (65280.0 / 65535.0) + float4(a.g, b.g, d.g, e.g) * (255.0 / 65535.0);
    const float up = f.x + f.y <= 1.0 ? k.x + (k.y - k.x) * f.x + (k.z - k.x) * f.y : k.w + (k.z - k.w) * (1.0 - f.x) + (k.y - k.w) * (1.0 - f.y);
    const float2 nn = lerp(lerp(a.ba, b.ba, f.x), lerp(d.ba, e.ba, f.x), f.y).yx * 2.0 - 1.0;
    const float3 n = normalize(float3(nn.x, sqrt(saturate(1.0 - dot(nn, nn))), nn.y));
    const float grows = NormalTex.SampleLevel(Clamp, (g + 0.5) / points, 0).r * GrassHeights.w;
    const float patchy = noise3(float3(at * 0.35, 0.0));
    if (grows * (0.55 + 0.9 * patchy) < r.y * 0.9 + 0.12 || n.y < 0.72) return o;
    const float3 root = float3(at.x, GrassPlace.y + GrassHeights.x + up * GrassHeights.y, at.y);
    // the blade: a strip that gets narrower and bends
    const float segs = GrassColor.w, tall = GrassLook.x * (0.55 + 0.75 * r2.y) * (0.6 + 0.8 * patchy) * saturate(grows * 1.5);
    const uint tri = v / 3, corner = v % 3;
    float t, across;
    if (tri == (uint)segs * 2 - 2) { t = corner == 2 ? 1.0f : (segs - 1.0f) / segs; across = corner == 0 ? -1.0f : corner == 1 ? 1.0f : 0.0f; }
    else { const uint s = tri / 2; const bool second = (tri & 1) != 0; const uint row = second ? (corner == 0 ? 0 : 1) : (corner == 2 ? 1 : 0); across = second ? (corner == 1 ? 1.0f : corner == 0 ? 1.0f : -1.0f) : (corner == 0 ? -1.0f : corner == 1 ? 1.0f : -1.0f); t = (s + row) / segs; }
    const float turn = r.x * 6.2831853;
    const float2 dir = float2(cos(turn), sin(turn));
    const float2 bend = sway(at, dir, turn, r2.x, SunDir.w), was = sway(at, dir, turn, r2.x, More.y);
    const float width = GrassLook.y * (0.7 + 0.6 * r.y) * (1.0 - t * t * 0.85) * (1.0 + dist * 0.035);
    const float3 sideways = float3(-dir.y, 0.0, dir.x);
    const float3 edge = sideways * across * width - n * 0.03;
    o.world = root + blade(bend, tall, t) + edge;
    // mostly the light of the ground under it: a meadow is one soft surface, not a million mirrors
    o.normal = normalize(n + sideways * across * 0.45 + float3(bend.x, 0.0, bend.y) * -0.25 * t);
    o.up = t;
    o.tint = lerp(GrassColor.rgb, GrassColor.rgb * float3(1.55, 1.22, 0.75), saturate(patchy * 1.3 - 0.35)) * (0.75 + 0.5 * r2.x);
    o.pos = mul(ViewProj, float4(o.world, 1.0));
    o.now = mul(ViewProjStill, float4(o.world, 1.0));
    o.before = mul(PrevViewProj, float4(root + blade(was, tall, t) + edge, 1.0));
    return o;
}

PreOut grassPrePs(Blade i) {
    PreOut o;
    o.normal = float4(normalize(i.normal), 0.8);
    o.motion = (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5);
    return o;
}
float2 grassMotionPs(Blade i) : SV_Target { return (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5); }
float4 grassPs(Blade i) : SV_Target {
    Surface s = (Surface)0;
    s.base = i.tint * lerp(0.35, 1.15, i.up);
    s.alpha = 1.0;
    s.n = s.face = normalize(i.normal);
    s.rough = 0.72; s.metal = 0.0;
    s.occ = lerp(0.45, 1.0, i.up);                                  // it is dark between the roots
    s.emissive = 0.0;
    return light(s, i.world, i.now.w, i.pos.xy, 0, 0.55 * i.up);
}
#endif

// ---- water: waves, what lies under it seen through them, the world mirrored in them. Instance: color (alpha: how clear), surface.x roughness, emissive.xyz foam colour,
// pattern: height, length, direction of the waves, foam

/** The same waves as Engine::waterHeight. xyz: how far a point moves; the normal in n. */
float3 waves(float2 p, float high, float len, float dir, float t, out float3 n) {
    float3 o = 0.0;
    float2 slope = 0.0;
    float a = high * 0.45, l = len, d = dir;
    [unroll] for (int i = 0; i < 5; i++) {
        const float k = 6.2831853 / l, w = sqrt(9.81 * k), x = (p.x * cos(d) + p.y * sin(d)) * k - t * w;
        o.y += a * sin(x);
        slope += float2(cos(d), sin(d)) * (a * k * cos(x));
        a *= 0.56; l *= 0.61; d += 1.3 + (float)i * 0.7;
    }
    n = normalize(float3(-slope.x, 1.0, -slope.y));
    return o;
}

VsOut waterVs(VsIn v, uint inst : SV_InstanceID) {
    VsOut o;
    const Instance I = Instances[First + inst];
    o.world = apply(I.row0, I.row1, I.row2, float4(v.pos, 1.0));
    float3 n, m;
    const float3 was = o.world + waves(o.world.xz, I.pattern.x, I.pattern.y, I.pattern.z, More.y, m);
    o.world += waves(o.world.xz, I.pattern.x, I.pattern.y, I.pattern.z, SunDir.w, n);
    o.normal = n;
    o.local = o.world; o.localNormal = n; o.uv = v.uv; o.tint = 1.0;
    o.pos = mul(ViewProj, float4(o.world, 1.0));
    o.now = mul(ViewProjStill, float4(o.world, 1.0));
    o.before = mul(PrevViewProj, float4(was, 1.0));
    o.id = First + inst;
    return o;
}

/** The small waves: many that run in all directions, each as fast as water lets a wave of its length run, the longer ones pushing the shorter ones together at their crests. Returns the slope.
    wide: how much of the water lies in one pixel (m); waves finer than that are not drawn, `lost` is how steep they were (squared). curve: how the slope changes (along xx, xz, zz), as it
    is seen `soft` metres of blur away. */
float2 ripple(float2 p, float t, float wide, float soft, out float3 curve, out float lost) {
    float2 g = 0.0, d = float2(0.8, 0.6);
    float k = 1.9, a = 0.19;
    curve = 0.0; lost = 0.0;
    a *= 0.5 + noise3(float3(p * 0.31, t * 0.07));                   // gusts
    [unroll] for (int i = 0; i < 13; i++) {
        float s, c;
        sincos(dot(p, d) * k - t * sqrt(9.81 * k + 7.4e-5 * k * k * k) + i * 1.7, s, c);
        const float keep = saturate(1.6 - k * wide);
        g += d * (a * c * keep);
        lost += a * a * 0.5 * (1.0 - keep * keep);
        curve -= float3(d.x * d.x, d.x * d.y, d.y * d.y) * (a * k * s * exp(-k * soft));
        p -= d * (c * a * 1.1 / k);
        d = float2(d.x * -0.73737 - d.y * 0.67549, d.x * 0.67549 + d.y * -0.73737);
        k *= 1.31; a *= 0.9;
    }
    return g;
}

/** Afterwards, into motion and depth: for the anti-aliasing the surface of the water is what one sees there, not the ground under it. */
float2 waterMotionPs(VsOut i) : SV_Target { return (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5); }

/** How steep the small waves are, by the height of the large ones: a pool lies calmer than a lake. */
float calmOf(float height) { return (0.16 + 0.10 * saturate(height)) * (0.6 + 0.4 * saturate(height * 8.0)); }

/** The net of light on the ground of shallow water: every small wave is a lens. How dense the sunlight arrives at a point `deep` metres under the surface follows from how
    the light that goes in around one place is spread there (the determinant of that map), a little differently for every colour. */
float3 netOfLight(float2 ground, float deep, float height) {
    const float3 in3 = refract(SunDir.xyz, float3(0, 1, 0), 1.0 / 1.33);
    const float2 x = ground - in3.xz / max(-in3.y, 0.2) * deep;             // where that light came in
    float3 curve;
    float none;
    ripple(x, SunDir.w, 0.0, 0.05 + deep * 0.02, curve, none);
    curve *= calmOf(height) * 3.4 * sqrt(deep);                              // more than real waves of this height would bend it
    const float3 k = float3(0.94, 1.0, 1.07);                               // blue is bent more
    const float3 det = (1.0 - curve.x * k) * (1.0 - curve.z * k) - curve.y * curve.y * k * k;
    const float soft = 0.16 + 0.07 * deep;                                  // the sun is a disc: the deeper, the softer
    return min(1.0 / sqrt(det * det + soft * soft), 5.0) * sqrt(1.0 + soft * soft);
}
Texture2D Ripples : MATERIAL(20);        // small waves that things make: height in metres, foam
/** Foam as it lies on water: a net of bubbles with holes, in two sizes. */
float laceOf(float2 p, float t) {
    const float2 drift = float2(t * 0.06, -t * 0.045);
    const float a = abs(noise3(float3(p * 1.3 + drift, t * 0.12)) * 2.0 - 1.0), b = abs(noise3(float3(p * 3.4 - drift * 1.7, t * 0.17 + 5.0)) * 2.0 - 1.0), c = noise3(float3(p * 9.0, t * 0.3));
    return saturate(1.0 - min(a * 1.5, b * 1.9 + 0.12)) * (0.7 + 0.3 * c);
}

#define TRACE(uv) SceneDepth.SampleLevel(Point, uv, 0)
#include "trace.hlsl"

float4 waterPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Instance I = Instances[i.id];
    const float2 px = i.pos.xy, uv = px * Screen.zw;
    const float3 toCam = CamPos.xyz - i.world;
    const float dist = length(toCam);
    const float3 V = toCam / dist;
    float3 big;
    waves(i.world.xz, I.pattern.x, I.pattern.y, I.pattern.z, SunDir.w, big);
    const float steep = calmOf(I.pattern.x), wide = dist / (Proj.y * Screen.y * sqrt(max(abs(V.y), 0.03)));
    float3 curve;
    float lost;
    const float2 r = ripple(i.world.xz, SunDir.w, wide, 0.0, curve, lost) * steep / (1.0 + dist * 0.01);
    lost *= steep * steep;
    // far away many waves lie in one pixel: together they are flat and rough. A slow noise hides that they repeat
    const float calm = saturate(dist / (I.pattern.y * 28.0)), uneven = 0.35 + 1.1 * noise3(float3(i.world.xz / (I.pattern.y * 3.7), SunDir.w * 0.05));
    big = normalize(float3(big.x * uneven * (1.0 - calm * 0.85), big.y, big.z * uneven * (1.0 - calm * 0.85)));
    float stirred = 0.0;
    float2 wake = 0.0;
    if (Rippled.w > 0.5) {
        const float2 w = (i.world.xz - Rippled.xy) * Rippled.z;
        if (all(w > 0.01) && all(w < 0.99)) {
            const float e = 1.0 / 256.0, out_ = saturate(min(min(w.x, w.y), min(1.0 - w.x, 1.0 - w.y)) * 12.0);
            const float l = Ripples.SampleLevel(Clamp, w - float2(e, 0), 0).x, m = Ripples.SampleLevel(Clamp, w + float2(e, 0), 0).x, u = Ripples.SampleLevel(Clamp, w - float2(0, e), 0).x, d = Ripples.SampleLevel(Clamp, w + float2(0, e), 0).x;
            wake = float2(m - l, d - u) * (256.0 * Rippled.z * 0.5) * out_ * 1.5;
            stirred = Ripples.SampleLevel(Clamp, w, 0).y * out_;
        }
    }
    float3 n = normalize(big + float3(-r.x - wake.x, 0.0, -r.y - wake.y));
    if (!front) n = -n;
    const float NdV = saturate(dot(n, V));
    // ---- what lies under it, bent by the waves
    const float here = i.now.w;
    float2 at = uv + n.xz * float2(1.0, -1.0) * 0.06 * saturate(1.0 - here / 80.0);
    float under = distanceOf(SceneDepth.SampleLevel(Point, at, 0));
    if (under < here || any(at < 0.0) || any(at > 1.0)) { at = uv; under = distanceOf(SceneDepth.SampleLevel(Point, uv, 0)); }
    const float slant = dist / max(here, 1e-3);
    const float3 bed = worldAt(uv, SceneDepth.SampleLevel(Point, uv, 0)), color = I.color.rgb;
    const float deep = max(i.world.y - bed.y, 0.0), clear = max(I.color.a, 0.05);
    // light goes down steeper in water than it came: even at a low angle one looks through little of it
    const float straight = max(under - here, 0.0) * slant, way = front ? min(straight, max(i.world.y - worldAt(at, SceneDepth.SampleLevel(Point, at, 0)).y, 0.0) / sqrt(1.0 - (1.0 - NdV * NdV) * 0.565) + 0.02) : straight;
    const float3 swallow = (1.0 - saturate(color * 1.6 + 0.05)) * 2.3 / clear;
    const float3 left = exp(-swallow * way);
    float sh = 1.0;
    const float3 sun = -SunDir.xyz;
    if (dot(SunColor.rgb, 1.0) > 0.0) sh = cascadeShadow(i.world, float3(0, 1, 0), dist, px);
    const float3 sky = EnvDiffuse.SampleLevel(Clamp, float3(0, 1, 0), 0).rgb * SkyBottom.w;
    const float3 glow = color * (sky * 0.4 + SunColor.rgb * sh * saturate(sun.y) * 0.16) + color * SunColor.rgb * sh * pow(saturate(dot(V, -sun) * 0.5 + 0.5), 4.0) * saturate(I.pattern.x) * 0.35 * saturate(i.world.y - I.row1.w + 0.2);
    float3 below = SceneColor.SampleLevel(Clamp, at, 0).rgb;
    if (dot(SunColor.rgb, 1.0) > 0.0 && sun.y > 0.05 && Counts.w >= 1.0) {
        const float3 b = worldAt(at, SceneDepth.SampleLevel(Point, at, 0));
        const float d = i.world.y - b.y;
        if (d > 0.02 && d < 12.0 && dist < 90.0) {
            const float lit = cascadeShadow(b, float3(0, 1, 0), length(CamPos.xyz - b), px) * smoothstep(0.02, 0.35, d) * exp(-d * 0.22) * saturate(1.5 - dist / 60.0) * saturate(sun.y * 3.0);
            if (lit > 0.01) below *= lerp(1.0, netOfLight(b.xz, d, I.pattern.x), lit * 0.75);
        }
    }
    float3 col = below * left + glow * (1.0 - left);
    // ---- the world in the mirror: first what is on the screen, then the sky
    float3 R = reflect(-V, n);
    R.y = abs(R.y) + 0.01;
    R = normalize(R);
    const float3 from = i.world + float3(0, 0.02, 0);
    float2 e = 0.0;
    float sure = 0.0;
    if (Counts.w >= 1.0 && front && meets(from, R, px, Counts.w >= 2.0 ? 40 : 20, e, sure) && worldAt(e, SceneDepth.SampleLevel(Point, e, 0)).y < i.world.y - 0.3) sure = 0.0;      // that is the ground, seen through the water
    float3 mirror = 0.0;
    if (sure < 0.99) {
        // beside the screen and behind the camera: by a ray, else from the picture of what stands around
#ifdef RAYS
        if (AirSun.w > 0.1 && front) mirror = seenFrom(from, R, px); else
#endif
        mirror = surroundings(from, R, 0.08, EnvSpecular.SampleLevel(Clamp, R, 0.6).rgb * SkyBottom.w, 1.0, px);
    }
    if (sure > 0.0) mirror = lerp(mirror, SceneColor.SampleLevel(Clamp, e, 0).rgb, sure);
    const float F = front ? 0.02 + 0.98 * pow(1.0 - NdV, 5.0) : 0.1;
    col = lerp(col, mirror, F * 0.94);
    // the sun on the waves
    if (sh > 0.0 && front) {
        const float3 H = normalize(V + sun);
        const float a2 = 0.0009 + lost * 2.0 + calm * calm * 0.02, NdH = saturate(dot(n, H)), d = NdH * NdH * (a2 - 1.0) + 1.0;
        col += SunColor.rgb * sh * min(a2 / (PI * d * d), 60.0) * (0.02 + 0.98 * pow(1.0 - saturate(dot(V, H)), 5.0)) * 0.6 * saturate(dot(n, sun));
    }
    // ---- foam at the shore and on high waves
    if (I.pattern.w > 0.0 && front) {
        const float f = fbm(float3(i.world.xz * 1.7 + SunDir.w * 0.15, SunDir.w * 0.25));
        const float lace = laceOf(i.world.xz, SunDir.w);
        // at the shore the sea comes and goes: bands that run up, each leaves a thin net behind
        const float come = frac(deep * 0.9 + SunDir.w * 0.11 + f * 0.35), band = smoothstep(0.0, 0.12, come) * exp(-come * 4.5);
        const float shore = saturate(1.0 - deep / (0.7 + 1.3 * f)) * saturate(0.45 + I.pattern.x * 2.0), crest = smoothstep(0.55, 0.95, (i.world.y - I.row1.w) / max(I.pattern.x, 0.05)) * 0.7;
        const float wash = saturate(1.0 - deep / (0.12 + 0.10 * f));
        const float foam = saturate(shore * (band * 2.4 + 0.2) * (0.35 + 0.65 * lace) + wash * 0.85 * (0.4 + 0.6 * lace) + smoothstep(0.5, 0.75, f) * crest * (0.4 + 0.6 * lace) + saturate(stirred * 1.6) * smoothstep(0.75 - stirred * 0.75, 1.0 - stirred * 0.45, lace)) * I.pattern.w * saturate(1.5 - dist / 120.0);
        col = lerp(col, I.emissive.rgb * (sky * 0.9 + SunColor.rgb * sh * 0.3), foam);
    }
    const float g = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
    col = lerp(col, Fog.rgb, g * g * (3.0 - 2.0 * g));
    // the very edge is soft
    return float4(col, saturate(straight * 9.0 / slant + 0.02));
}
