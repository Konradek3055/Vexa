// What every shader of the renderer shares. Compiled for Vulkan (SPIR-V), Direct3D 12 (DXIL) and Direct3D 11 (shader model 5.0)
// by tools/build_shaders.py. Depth is reversed: 1 at the near plane, 0 infinitely far away.
#ifdef D3D11
#define PASS(n) register(t##n)
#define MATERIAL(n) register(t##n)
#else
#define PASS(n) register(t##n, space1)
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
    float4 More;                    // 1: light that bounces was worked out (Bounce); the time of the last frame; -, -
};

SamplerState Repeat : register(s0);             // smooth, repeats, anisotropic
SamplerState Clamp : register(s1);              // smooth, to the edge
SamplerState Point : register(s2);              // nearest, to the edge
SamplerComparisonState Shadow : register(s3);   // ≥, smooth
SamplerState Border : register(s4);             // smooth, zero outside
SamplerState PointRepeat : register(s5);        // nearest, repeats

float3 toLinear(float3 c) { return pow(max(c, 0.0), 2.2); }
float luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float2 toUv(float2 ndc) { return ndc * float2(0.5, -0.5) + 0.5; }
float2 toNdc(float2 uv) { return uv * float2(2.0, -2.0) + float2(-1.0, 1.0); }
float distanceOf(float depth) { return CamPos.w / max(depth, 1e-7); }       // along the view direction
float3 worldAt(float2 uv, float depth) { float4 p = mul(InvViewProj, float4(toNdc(uv), depth, 1.0)); return p.xyz / p.w; }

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

/** Colour of the sky in a direction (linear, before exposure). */
float3 skyColor(float3 dir, bool sunToo) {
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
