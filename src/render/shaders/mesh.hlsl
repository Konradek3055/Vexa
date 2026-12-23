// Objects of the scene: depth and normals first, then light. One draw covers all instances of a mesh with the same textures.
#include "common.hlsl"

struct Instance {
    float4 row0, row1, row2;            // model → world
    float4 prev0, prev1, prev2;         // the same in the last frame
    float4 color;                       // linear, alpha
    float4 surface;                     // roughness, metalness, strength of the normal map, own light
    float4 emissive;                    // linear; w: alpha below which the pixel is left out
    float4 pattern;                     // linear colour, strength
    float4 pattern2;                    // kind, scale, texture scale
    uint4 flags;                        // bits (see below), first bone, -, -
};
static const uint HAS_COLOR = 1, HAS_NORMAL = 2, HAS_MR = 4, HAS_EMISSIVE = 8, HAS_OCC = 16, UNLIT = 32, CUT = 64, SKINNED = 128, TWO_SIDED = 256, SELECTED = 512, BLENDED = 1024, NEAREST = 2048, MIRRORED = 4096;

struct Light { float4 pos; float4 color; float4 dir; float4 cone; };        // pos.w range; dir.w kind (1 = spot); cone: inner, outer, first shadow map (-1 = none; a point light has six), wants shadows

Texture2DArray<float> SunShadow : PASS(0);
Texture2DArray<float> SpotShadow : PASS(1);
Texture2D<float> Occlusion : PASS(2);
TextureCube EnvSpecular : PASS(3);
TextureCube EnvDiffuse : PASS(4);
Texture2D Reflections : PASS(5);
Texture2D Bounce : PASS(6);            // light from other surfaces, by rays; a: how far they went
StructuredBuffer<Instance> Instances : PASS(10);
StructuredBuffer<Light> Lights : PASS(11);
StructuredBuffer<uint> Clusters : PASS(12);
StructuredBuffer<uint> LightList : PASS(13);
StructuredBuffer<float4> Bones : PASS(14);
StructuredBuffer<float4x4> SpotMatrix : PASS(15);
#ifdef RAYS
#define HAS_LIGHTS
#include "raylib.hlsl"
#endif

Texture2D AlbedoTex : MATERIAL(16);
Texture2D NormalTex : MATERIAL(17);
Texture2D MetalRoughTex : MATERIAL(18);
Texture2D EmissiveTex : MATERIAL(19);
Texture2D OcclusionTex : MATERIAL(20);

cbuffer PassData : register(b1) { float4x4 ShadowViewProj; };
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

ShadowOut shadowVs(VsIn v, uint inst : SV_InstanceID) {
    ShadowOut o;
    const Instance I = Instances[First + inst];
    float3 p = v.pos, n = v.normal;
    skin(p, n, v, I.flags.y);
    o.pos = mul(ShadowViewProj, float4(apply(I.row0, I.row1, I.row2, float4(p, 1.0)), 1.0));
    o.uv = v.uv * I.pattern2.zw;
    o.id = First + inst;
    return o;
}
void shadowCutPs(ShadowOut i) {
    const Instance I = Instances[i.id];
    if ((I.flags.x & HAS_COLOR) != 0 && AlbedoTex.SampleBias(Repeat, i.uv, Ambient.w).a * I.color.a < I.emissive.w) discard;
}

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
};

VsOut meshVs(VsIn v, uint inst : SV_InstanceID) {
    VsOut o;
    const Instance I = Instances[First + inst];
    float3 p = v.pos, n = v.normal;
    skin(p, n, v, I.flags.y);
    o.world = apply(I.row0, I.row1, I.row2, float4(p, 1.0));
    // the inverse transpose of the matrix, up to its length: right normals with any scale
    const float3 c0 = cross(I.row1.xyz, I.row2.xyz), c1 = cross(I.row2.xyz, I.row0.xyz), c2 = cross(I.row0.xyz, I.row1.xyz);
    const float flip = dot(I.row0.xyz, c0) < 0.0 ? -1.0 : 1.0;
    o.normal = float3(dot(c0, n), dot(c1, n), dot(c2, n)) * flip;
    const float3 scale = float3(length(float3(I.row0.x, I.row1.x, I.row2.x)), length(float3(I.row0.y, I.row1.y, I.row2.y)), length(float3(I.row0.z, I.row1.z, I.row2.z)));
    o.local = p * scale;
    o.localNormal = n;
    o.uv = v.uv * I.pattern2.zw;
    o.pos = mul(ViewProj, float4(o.world, 1.0));
    o.now = mul(ViewProjStill, float4(o.world, 1.0));
    o.before = mul(PrevViewProj, float4(apply(I.prev0, I.prev1, I.prev2, float4(p, 1.0)), 1.0));
    o.id = First + inst;
    return o;
}

float patternMask(int kind, float scale, float3 p, float3 n) {
    const float3 an = abs(n);
    float2 uv = an.y > an.x && an.y > an.z ? p.xz : (an.x > an.z ? p.zy : p.xy);
    uv *= scale;
    const float2 w = max(fwidth(uv), 1e-4);                 // far away the pattern melts into its average instead of flickering
    const float far = saturate(max(w.x, w.y) * 1.5 - 0.2);
    float m = 0.0, mean = 0.5;
    if (kind == 1) { const float2 c = floor(uv); m = fmod(abs(c.x + c.y), 2.0); }
    else if (kind == 2) { const float2 g = abs(frac(uv) - 0.5); m = smoothstep(0.46 - max(w.x, w.y) * 0.5, 0.48 + max(w.x, w.y) * 0.5, max(g.x, g.y)); mean = 0.08; }
    else if (kind == 3) { m = fbm(p * scale * 2.0); }
    else if (kind == 4) { m = step(0.5, frac(uv.x)); }
    else if (kind == 5) { float2 b = uv * float2(1.0, 2.0); b.x += step(1.0, fmod(abs(floor(b.y)), 2.0)) * 0.5; const float2 g = frac(b); m = step(0.92, max(g.x, g.y)); mean = 0.15; }
    else if (kind == 6) { const float r = length(p.xz * scale * 3.0) + fbm(p * 4.0) * 2.0; m = smoothstep(0.3, 0.7, frac(r)) * 0.8 + fbm(p * float3(1.0, 12.0, 1.0)) * 0.2; }
    else if (kind == 7) { const float2 g = abs(frac(uv) - 0.5); m = smoothstep(0.40, 0.46, max(g.x, g.y)) * 0.8 + hash13(floor(float3(uv, 0.0))) * 0.2; mean = 0.35; }
    return lerp(m, mean, kind == 3 ? 0.0 : far);
}

struct Surface { float3 base; float alpha; float3 n; float3 face; float rough, metal, occ; float3 emissive; };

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

Surface surfaceAt(VsOut i, bool front) {
    const Instance I = Instances[i.id];
    Surface s;
    float4 c = I.color;
    if (I.flags.x & HAS_COLOR) { const float4 t = (I.flags.x & NEAREST) != 0 ? AlbedoTex.Sample(PointRepeat, i.uv) : AlbedoTex.SampleBias(Repeat, i.uv, Ambient.w); c = float4(c.rgb * t.rgb, c.a * t.a); }       // the texture is in an sRGB format
    if ((I.flags.x & CUT) != 0 && c.a < I.emissive.w) discard;
    s.base = c.rgb;
    s.alpha = c.a;
    float3 n = normalize(i.normal);
    if (front == ((I.flags.x & MIRRORED) != 0)) n = -n;
    s.face = n;
    if (I.flags.x & HAS_NORMAL) {
        float3 tn = NormalTex.SampleBias(Repeat, i.uv, Ambient.w).xyz * 2.0 - 1.0;
        tn.xy *= I.surface.z;
        n = perturb(n, i.world, i.uv, normalize(tn));
    }
    s.n = n;
    const int kind = (int)I.pattern2.x;
    if (kind > 0) s.base = lerp(s.base, I.pattern.rgb, saturate(patternMask(kind, I.pattern2.y, i.local, normalize(i.localNormal))) * I.pattern.a);
    s.rough = I.surface.x;
    s.metal = I.surface.y;
    if (I.flags.x & HAS_MR) { const float4 mr = MetalRoughTex.SampleBias(Repeat, i.uv, Ambient.w); s.rough *= mr.g; s.metal *= mr.b; }
    s.occ = (I.flags.x & HAS_OCC) != 0 ? OcclusionTex.SampleBias(Repeat, i.uv, Ambient.w).r : 1.0;
    s.emissive = I.emissive.rgb;
    if (I.flags.x & HAS_EMISSIVE) s.emissive *= EmissiveTex.SampleBias(Repeat, i.uv, Ambient.w).rgb;
    s.emissive = s.emissive * 2.0 + s.base * I.surface.w * 2.0;
    // a bumpy surface seen from far away is a rough one
    const float3 dx = ddx(n), dy = ddy(n);
    const float wide = min(dot(dx, dx) + dot(dy, dy), 0.18);
    s.rough = clamp(sqrt(sqrt(saturate(pow(s.rough, 4.0) + wide * 0.35))), 0.045, 1.0);
    return s;
}

struct PreOut { float4 normal : SV_Target0; float2 motion : SV_Target1; };
PreOut prePs(VsOut i, bool front : SV_IsFrontFace) {
    const Surface s = surfaceAt(i, front);
    PreOut o;
    o.normal = float4(s.n, s.rough);
    o.motion = (i.now.xy / i.now.w - i.before.xy / i.before.w) * float2(0.5, -0.5);
    return o;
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

float spotShadow(int map, float3 w, float3 n, float2 px) {
    const float4 p = mul(SpotMatrix[map], float4(w + n * 0.03, 1.0));
    if (p.w <= 0.0) return 1.0;
    const float3 q = p.xyz / p.w;
    const float2 uv = toUv(q.xy);
    float2 size; float layers;
    SpotShadow.GetDimensions(size.x, size.y, layers);
    const float angle = ign(px, Look.w) * 6.2831853;
    float s = 0.0;
    [unroll] for (int k = 0; k < 8; k++) {
        const float a = angle + k * 2.39996, r = sqrt((k + 0.5) / 8.0) * 2.2;
        s += SpotShadow.SampleCmpLevelZero(Shadow, float3(uv + float2(cos(a), sin(a)) * r / size, map), q.z + 0.0006);
    }
    return s / 8.0;
}

/** Light from one direction: Lambert and GGX with Smith's shadowing. */
float3 shade(Surface s, float3 V, float3 L, float3 F0, float3 radiance, float size) {
    const float NdL = dot(s.n, L);
    if (NdL <= 0.0) return 0.0;
    const float3 H = normalize(L + V);
    const float NdV = max(dot(s.n, V), 1e-3), NdH = saturate(dot(s.n, H)), VdH = saturate(dot(V, H));
    const float a = s.rough * s.rough, a2 = max(a * a, size);
    const float d = NdH * NdH * (a2 - 1.0) + 1.0;
    const float D = a2 / (PI * d * d);
    const float vis = 0.5 / max(NdL * sqrt(NdV * NdV * (1.0 - a2) + a2) + NdV * sqrt(NdL * NdL * (1.0 - a2) + a2), 1e-5);
    const float3 F = F0 + (1.0 - F0) * pow(1.0 - VdH, 5.0);
    return ((1.0 - F) * (1.0 - s.metal) * s.base / PI + D * vis * F) * radiance * NdL;
}

/** How much of the light from all around is reflected (Karis' approximation of the integral). */
float3 envBrdf(float3 F0, float rough, float NdV) {
    const float4 r = rough * float4(-1.0, -0.0275, -0.572, 0.022) + float4(1.0, 0.0425, 1.04, -0.04);
    const float a = min(r.x * r.x, exp2(-9.28 * NdV)) * r.x + r.y;
    const float2 ab = float2(-1.04, 1.04) * a + r.zw;
    return F0 * ab.x + ab.y;
}

float4 litPs(VsOut i, bool front : SV_IsFrontFace) : SV_Target {
    const Instance I = Instances[i.id];
    const Surface s = surfaceAt(i, front);
    const float3 toCam = CamPos.xyz - i.world;
    const float dist = length(toCam);
    const float3 V = toCam / max(dist, 1e-5);
    float3 col = s.emissive;
    if (I.flags.x & UNLIT) col += s.base;
    else {
        const float2 px = i.pos.xy, uv = px * Screen.zw;
        const float3 F0 = lerp(0.04, s.base, s.metal);
        const float3 sun = -SunDir.xyz;
        const float facing = dot(s.face, sun);
        if (dot(SunColor.rgb, 1.0) > 0.0 && facing > -0.05) {
            const float sh = cascadeShadow(i.world, s.face, dist, px);
            if (sh > 0.0) col += shade(s, V, sun, F0, SunColor.rgb * sh * PI * 0.42, 0.00002);
        }
        // lamps: only those that reach this part of the view
        const float depth = i.now.w;
        const uint3 cell = uint3(min(uint2(px * ClusterScale.xy), uint2(15, 8)), clamp((int)(log(max(depth, 0.1)) * ClusterScale.z + ClusterScale.w), 0, 23));
        const uint entry = Clusters[cell.x + cell.y * 16 + cell.z * 144];
        const uint first = entry >> 8, count = entry & 255;
        [loop] for (uint k = 0; k < count; k++) {
            const Light l = Lights[LightList[first + k]];
            const float3 d = l.pos.xyz - i.world;
            const float r = length(d);
            const float3 L = d / max(r, 1e-4);
            const float x = r / l.pos.w;
            float att = saturate(1.0 - x * x * x * x);
            att = att * att / (r * r * 0.25 + 0.6);
            if (l.dir.w > 0.5) att *= smoothstep(l.cone.y, l.cone.x, dot(-L, l.dir.xyz));
            if (att <= 0.0) continue;
            if (l.cone.z >= 0.0) {
                int map = (int)l.cone.z;
                if (l.dir.w < 0.5) { const float3 m = abs(d); map += m.x > m.y && m.x > m.z ? (d.x < 0.0 ? 0 : 1) : m.y > m.z ? (d.y < 0.0 ? 2 : 3) : (d.z < 0.0 ? 4 : 5); }
                att *= spotShadow(map, i.world, s.face, px);
            }
#ifdef RAYS
            else if (l.cone.w > 0.0 && dot(s.n, L) > 0.0) {         // no map for this lamp: a ray to a point in it
                const float2 u = spread(px + k * 17.0, Look.w);
                const float c = u.x * 2.0 - 1.0, q = sqrt(1.0 - c * c), a = u.y * 6.2831853;
                const float3 to = d + float3(q * cos(a), q * sin(a), c) * 0.06 - s.face * 0.015;
                const float rr = length(to);
                if (blocked(i.world + s.face * 0.015, to / rr, rr - 0.13)) continue;
            }
#endif
            col += shade(s, V, L, F0, l.color.rgb * att * 4.0, 0.00002);
        }
        // light from the surroundings
        const float NdV = saturate(dot(s.n, V));
        const float ao = min(s.occ, (I.flags.x & BLENDED) != 0 ? 1.0 : Occlusion.SampleLevel(Clamp, uv, 0));
        const float3 R = reflect(-V, s.n);
        float3 irr = EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb;
        irr = lerp(luma(irr).xxx, irr, 0.7) * 0.7;                   // light bounces between things and loses its colour
        float3 spec = EnvSpecular.SampleLevel(Clamp, lerp(R, s.n, s.rough * s.rough * 0.5), s.rough * 5.0).rgb * SkyBottom.w * lerp(1.0, Ambient.rgb, 0.5);
        const float3 E = envBrdf(F0, s.rough, NdV);
        const float specOcc = saturate(pow(NdV + ao, exp2(-16.0 * s.rough - 1.0)) - 1.0 + ao);
        // light that surfaces throw at each other: near white ones corners stay brighter
        const float3 bounce = max(ao.xxx, ((2.0404 * s.base - 0.3324) * ao - 4.7951 * s.base + 0.6417) * ao * ao + (2.7552 * s.base + 0.6903) * ao);
        spec *= specOcc;
        float3 around = irr * Ambient.rgb * SkyBottom.w * bounce;
#ifdef RAYS
        if ((I.flags.x & BLENDED) == 0) {
            const float4 b = Bounce.SampleLevel(Clamp, uv, 0);
            const float open = saturate(luma(b.rgb) / max(luma(EnvDiffuse.SampleLevel(Clamp, s.n, 0).rgb * Ambient.rgb) * SkyBottom.w, 1e-4));      // indoors no sky is mirrored
            spec *= lerp(0.06, 1.0, open);
            around = b.rgb * lerp(1.0, bounce, 0.55);
        }
#endif
        if (Look.z > 0.0 && (I.flags.x & BLENDED) == 0) { const float4 ssr = Reflections.SampleLevel(Clamp, uv, 0); spec = lerp(spec, ssr.rgb, ssr.a * Look.z); }
        col += s.base * (1.0 - s.metal) * (1.0 - E) * around + spec * E;
    }
    // fog of the scene
    const float f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
    col = lerp(col, Fog.rgb, f * f * (3.0 - 2.0 * f));
    float alpha = s.alpha;
    if ((I.flags.x & BLENDED) == 0) alpha = 1.0;
    return float4(col, alpha);
}

/** White where a selected object is. */
float4 maskPs(VsOut i) : SV_Target { return 1.0; }
