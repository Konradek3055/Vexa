// What every shader of the renderer shares. Compiled for Vulkan (SPIR-V), Direct3D 12 (DXIL) and Direct3D 11 (shader model 5.0)
// by tools/build_shaders.py. Depth is reversed: 1 at the near plane, 0 infinitely far away.
#ifdef D3D11
#define PASS(n) register(t##n)
#define MATERIAL(n) register(t##n)
#else
#define PASS(n) register(t##n, space1)         // 0 to 9 are pictures, 10 to 15 are buffers: the sets are made that way
#define MATERIAL(n) register(t##n, space2)
#endif

static const float PI = 3.14159265;

cbuffer Frame : register(b0) {
    float4x4 View;
    float4x4 ViewProj;              // with the jitter of temporal anti-aliasing
    float4x4 InvViewProj;
    float4x4 ViewProjStill;         // without it
    float4x4 PrevViewProj;
    float4x4 Cascade[4];            // world → shadow map
    float4 CascadeEnd;              // distance from the camera
    float4 CascadeTexel;            // size of a texel in the world
    float4 CamPos;                  // w: near plane
    float4 Screen;                  // size, 1 / size
    float4 Proj;                    // proj[0][0], proj[1][1], jitter
    float4 SunDir;                  // towards the ground; w: time
    float4 SunColor;                // linear, with its strength; w: size of the disc (0 = none)
    float4 SkyTop;                  // linear; w: clouds
    float4 SkyBottom;               // linear; w: strength of the light from the surroundings
    float4 Ambient;                 // tint of that light; w: sharper mips for a picture that is drawn small
    float4 Fog;                     // linear; w: near
    float4 Fog2;                    // far, density of the haze, height falloff, ground level
    float4 Look;                    // exposure, ambient occlusion, reflections, frame number
    float4 Counts;                  // lights, shadowed spot lights, cascades, quality (0 low … 2 high)
    float4 ClusterScale;            // tiles per pixel x, y; slice = log(distance) * z + w
    float4 More;                    // 1: light that bounces was worked out (Bounce); the time of the last frame; sunlight by rays; how much rougher surfaces mirror by rays
    float4 Air;                     // x: 1 the sky is that of the earth, worked out from its air; y dust in it; z steps through clouds; w stars
    float4 AirSun;                  // the sun above the air; w: 1 glass and water mirror by rays
    float4 World;                   // how wet it is, how much life surfaces have, rain, round edges
    float4 NearAt;                  // from where the surroundings were seen (Near in mesh.hlsl); w: 1 they were
    float4 Probes[2];               // light of rooms (probes.hlsl): the lowest point of both boxes, counted in points; w: metres between them, 0 there are none
    float4 Puffs2;                  // smoke for rays: how many clouds of it, and where they begin in Lights; z: how much of the light of lamps arrives was worked out before (Contact.y)
    float4 Origin;                  // x, z: where the zero of the scene lies in a world that is too big for it (world_origin); y, w: the same within 8192 m, exact enough for blades of grass
    float4 Layer;                   // what has settled on everything: 1 snow 2 dust 3 sand 4 moss 5 ash 6 frost; how much; how large its patches are
    float4 Flat;                    // the plane of a flat mirror (dot(Flat, (p, 1)) = 0 on it), and the camera that looks out of it
    float4x4 FlatViewProj;
    float4 FlatOn;                  // x: 1 its picture is there, 2 it is being drawn; y: from this distance on the air is one piece, farAir(); 0 there is none
    float4 Tint[3];                 // where the picture of tint.hlsl lies: world → its two axes; then 1 when there is one, 1 / metres across, the height of its zero
};

SamplerState Repeat : register(s0);             // smooth, repeats, anisotropic
SamplerState Clamp : register(s1);              // smooth, to the edge
SamplerState Point : register(s2);              // nearest, to the edge
SamplerComparisonState Shadow : register(s3);   // ≥, smooth
SamplerState Border : register(s4);             // smooth, zero outside
SamplerState PointRepeat : register(s5);        // nearest, repeats

/** A long thing that glows, as a line of light. d: from here to its middle. Gives the way to the place on it that lies nearest, and how much light comes from all of it, where a point gives 4 / r². */
float3 alongTube(float3 d, float3 axis, float len, float soft, out float much) {
    const float m = dot(-d, axis);
    const float3 side = d + axis * m;
    const float h = sqrt(dot(side, side) + soft * 4.0);
    much = 4.0 * (atan((len * 0.5 - m) / h) - atan((-len * 0.5 - m) / h)) / (h * len);
    return d + axis * clamp(m, -len * 0.5, len * 0.5);
}
/** Kilometres of air in a direction, beyond the part that the haze works out step by step: its light, and in the fourth number how much comes through. It takes the colour of the sky low over the horizon, more of it towards the sun. */
float4 farAir(float3 dir, float all) {
    const float rest = all - FlatOn.y;
    if (FlatOn.y <= 0.0 || rest <= 0.0) return float4(0.0, 0.0, 0.0, 1.0);
    const float y = max(CamPos.y + dir.y * FlatOn.y - Fog2.w, 0.0), x = Fog2.z * dir.y * rest;
    const float keep = exp(-min(Fog2.y * exp(-y * Fog2.z) * rest * (abs(x) < 1e-3 ? 1.0 : (1.0 - exp(-max(x, -40.0))) / x), 60.0));
    const float3 low = Air.x > 0.5 && Air.x < 1.5 ? Fog.rgb : SkyBottom.rgb;                // at the horizon the sky is paler than a little above it
    const float3 air = lerp(low, dot(low, float3(0.2126, 0.7152, 0.0722)) * float3(1.03, 1.0, 0.96), 0.5) * 1.15 * (1.0 + 0.7 * pow(saturate(dot(dir, -SunDir.xyz)), 8.0));
    return float4(air * (1.0 - keep), keep);
}
float3 toLinear(float3 c) { return pow(max(c, 0.0), 2.2); }
float luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
/** One pixel that is no number would grow over the whole picture, because light and blur take from their neighbours. */
float3 clean(float3 c) { return luma(abs(c)) < 60000.0 ? c : 0.0; }
float2 toUv(float2 ndc) { return ndc * float2(0.5, -0.5) + 0.5; }
float2 toNdc(float2 uv) { return uv * float2(2.0, -2.0) + float2(-1.0, 1.0); }
float distanceOf(float depth) { return CamPos.w / max(depth, 1e-7); }       // along the view direction
float3 worldAt(float2 uv, float depth) { float4 p = mul(InvViewProj, float4(toNdc(uv), depth, 1.0)); return p.xyz / p.w; }

/** Numbers that have nothing to do with each other, for this pixel, frame and purpose (PCG3D, Jarzynski and Olano 2020). */
float3 chance(float2 px, float frame, uint what) {
    uint3 v = uint3((uint2)px, (uint)frame + what * 7919u) * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return (v >> 8u) / 16777216.0;
}
float hash13(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float noise3(float3 x) {
    float3 i = floor(x), f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(lerp(hash13(i), hash13(i + float3(1, 0, 0)), f.x), lerp(hash13(i + float3(0, 1, 0)), hash13(i + float3(1, 1, 0)), f.x), f.y),
                lerp(lerp(hash13(i + float3(0, 0, 1)), hash13(i + float3(1, 0, 1)), f.x), lerp(hash13(i + float3(0, 1, 1)), hash13(i + float3(1, 1, 1)), f.x), f.y), f.z);
}
float fbm(float3 p) { float s = 0.0, a = 0.5; [unroll] for (int i = 0; i < 4; i++) { s += a * noise3(p); p *= 2.03; a *= 0.5; } return s; }
/** Interleaved gradient noise: another value in every pixel and frame, spread evenly. */
float ign(float2 px, float frame) { px += 5.588238 * fmod(frame, 64.0); return frac(52.9829189 * frac(dot(px, float2(0.06711056, 0.00583715)))); }

// ---- the air of the earth: light that molecules (blue) and dust (white, around the sun) scatter on the way to the eye. The same in scene.cpp (airLight).
static const float EARTH = 6360.0, AIR_M = 8.0, AIR_D = 1.2;                    // kilometres: radius, heights in which the air and its dust thin to a third
static const float3 BLUE = float3(5.802e-3, 13.558e-3, 33.1e-3), OZONE = float3(0.65e-3, 1.881e-3, 0.085e-3);     // per kilometre
/** How much air lies on the way out from a height, against that straight up (Chapman's function, approximation by Schüler). */
float airMass(float height, float scale, float c) {
    const float X = (EARTH + height) / scale, k = sqrt(X);
    if (c >= 0.0) return k / (k * c + 1.0);
    const float x0 = sqrt(max(1.0 - c * c, 0.0)) * X;
    return 2.0 * sqrt(x0) * exp(min(X - x0, 60.0)) - k / (1.0 - k * c);
}
float3 airLost(float height, float c) {
    const float m = AIR_M * exp(-height / AIR_M) * airMass(height, AIR_M, c), d = AIR_D * exp(-height / AIR_D) * airMass(height, AIR_D, c);
    return (BLUE + OZONE) * m + 4.4e-3 * Air.y * d;
}
float3 airLight(float3 dir) {
    const float3 sun = -SunDir.xyz;
    const float from = clamp(CamPos.y * 0.001, 0.0, 30.0) + 0.15, R = EARTH + from;
    // to the ground or out of the air (at 90 km)
    const float b = R * dir.y, toTop = -b + sqrt(max(b * b - R * R + (EARTH + 90.0) * (EARTH + 90.0), 0.0)), g = b * b - R * R + EARTH * EARTH;
    const bool ground = dir.y < 0.0 && g > 0.0;
    const float len = ground ? -b - sqrt(g) : toTop;
    const float c = dot(dir, sun), mie = 0.8, phaseM = 0.0596831 * (1.0 + c * c);
    const float phaseD = 0.1193662 * (1.0 - mie * mie) / (2.0 + mie * mie) * (1.0 + c * c) / pow(max(1.0 + mie * mie - 2.0 * mie * c, 1e-3), 1.5);
    float3 light = 0.0, lost = 0.0;
    const int steps = 14;
    float before = 0.0;
    [loop] for (int i = 0; i < steps; i++) {
        const float f = (i + 1.0) / steps, t = f * f * len, dt = t - before, mid = (t + before) * 0.5;
        before = t;
        const float3 p = float3(0.0, R, 0.0) + dir * mid;
        const float r = length(p), h = max(r - EARTH, 0.0), dm = exp(-h / AIR_M), dd = exp(-h / AIR_D) * Air.y;
        const float3 step = ((BLUE + OZONE) * dm + 4.4e-3 * dd) * dt;
        const float3 through = exp(-lost - step * 0.5);
        const float up = dot(p / r, sun);
        const float3 arrives = exp(-airLost(h, up));
        // light that was scattered more than once comes from everywhere
        const float3 again = exp(-airLost(h, max(up, 0.12)) * 0.6) * 0.085 * smoothstep(-0.16, 0.25, up);
        light += through * dt * (BLUE * dm * (arrives * phaseM + again) + 3.996e-3 * dd * (arrives * phaseD + again));
        lost += step;
    }
    if (ground) light += exp(-lost) * exp(-airLost(0.0, max(sun.y, 0.0))) * saturate(sun.y + 0.02) * float3(0.24, 0.245, 0.25) / PI;
    return light * AirSun.rgb + float3(0.005, 0.0072, 0.0125) * (1.0 - 0.4 * saturate(dir.y));                  // what is left at night
}
/** Where clouds are, seen from above: 0 none … 1 thick. x, z in metres. */
float cloudCover(float2 p) {
    p = (p + Origin.xz) * 0.00042 + SunDir.w * float2(0.0022, 0.0009);
    const float n = noise3(float3(p, 0.7)) * 0.55 + noise3(float3(p * 2.3 + 7.1, 2.9)) * 0.3 + noise3(float3(p * 5.1 + 3.3, 5.1)) * 0.15;
    return smoothstep(0.78 - SkyTop.w * 0.62, 1.02 - SkyTop.w * 0.62, n + 0.06);
}
/** How much of the sun comes through the clouds to a place on the ground. */
float cloudShade(float3 w) {
    if (Air.x < 0.5 || Air.x > 1.5 || SkyTop.w <= 0.0) return 1.0;
    const float3 sun = -SunDir.xyz;
    const float2 at = w.xz + sun.xz / max(sun.y, 0.08) * clamp(1500.0 - w.y, 0.0, 1500.0);
    return 1.0 - 0.82 * smoothstep(0.05, 0.6, cloudCover(at)) * smoothstep(2500.0, 1300.0, w.y);           // nothing above them is in their shadow
}

/** A photograph is the sky (Air.x 2; y turned by, z how bright, w how high its camera stood; AirSun.x how far its ground goes). Where one looks in it from a place: what lies below is a real ground,
    so that things stand on it, and beyond it a far wall. */
float3 skyWay(float3 from, float3 dir) {
    if (Air.w <= 0.0) return dir;
    const float3 o = from - float3(0.0, Air.w, 0.0);
    const float r = AirSun.x, b = dot(o, dir), c = dot(o, o) - r * r;
    float t = -b + sqrt(max(b * b - c, 0.0));
    if (dir.y < -1e-5 && from.y > 0.0) t = min(t, -from.y / dir.y);
    return normalize(o + dir * t);
}
float2 skyUv(float3 d) {
    float s, c;
    sincos(-Air.y, s, c);
    d = float3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    return float2(atan2(d.x, -d.z) / 6.2831853 + 0.5, acos(clamp(d.y, -1.0, 1.0)) / PI);
}
/** Colour of the sky in a direction (linear, before exposure). */
float3 skyColor(float3 dir, bool sunToo) {
    if (Air.x > 0.5) {
        float3 l = airLight(dir);
        if (dir.y < 0.0) l = lerp(l, airLight(normalize(float3(dir.x, 0.012, dir.z))) * 0.92, exp(dir.y * 12.0));          // no edge where the world ends
        const float a = dot(dir, -SunDir.xyz);
        if (sunToo && SunColor.w > 0.0 && dir.y > -0.01) l += AirSun.rgb * exp(-airLost(0.15, max(dir.y, 0.0))) * smoothstep(0.99994, 0.999965, a) * 60.0;
        return l;
    }
    const float h = dir.y;
    float3 col = lerp(SkyBottom.rgb, SkyTop.rgb, pow(saturate(h), 0.55));
    col = lerp(col, SkyBottom.rgb * 0.55, saturate(-h * 3.0));
    const float s = max(dot(dir, -SunDir.xyz), 0.0);
    const float3 sun = SunColor.rgb / 3.0;
    if (SkyTop.w > 0.0 && h > 0.01) {
        // a flat layer of clouds, lit from the side of the sun
        const float2 p = dir.xz / (h + 0.12) * 1.3 + SunDir.w * 0.004;
        const float n = fbm(float3(p, SunDir.w * 0.01)) + 0.35 * fbm(float3(p * 3.1, 3.0)) - 0.17;
        const float cover = smoothstep(0.62 - SkyTop.w * 0.35, 0.95 - SkyTop.w * 0.25, n) * smoothstep(0.01, 0.16, h);
        const float thick = smoothstep(0.55, 1.05, n);
        const float3 lit = lerp(SkyBottom.rgb * 0.9 + sun * (0.35 + 0.9 * pow(s, 6.0)), SkyTop.rgb * 0.5 + SkyBottom.rgb * 0.25, thick * 0.7);
        col = lerp(col, lit, cover * 0.85);
    }
    col += sun * pow(s, 8.0) * 0.25 + sun * pow(s, 64.0) * 0.4;
    if (sunToo && SunColor.w > 0.0) col += sun * smoothstep(0.9993, 0.9997, s) * 40.0;
    return col;
}

struct Full { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

/** Texture coordinates of a box: `by` is how often the picture repeats, or, with y = 0, how often in one metre: then every side is measured, and nothing is stretched. */
float2 uvBy(float2 uv, float2 by, float3 n, float3 size) {
    if (by.y != 0.0) return uv * by;
    const float3 a = abs(n);
    return uv * by.x * (a.x > a.y && a.x > a.z ? size.zy : a.y > a.z ? size.xz : size.xy);
}
