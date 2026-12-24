// Flat things: text, shapes and pictures of the game, the panels of the editor; lines and particles in the scene.
#include "common.hlsl"

Texture2D Picture : MATERIAL(16);
Texture2D<float> Depth : PASS(0);
cbuffer PassData : register(b1) { float4 Scale; float4 Mode; };         // flat: scale and offset to clip space; mode.x 0 = letters (coverage in red), 1 = picture; y 1 = no smoothing, + 2 on a canvas; z 1 = the picture is linear light; w 1 = the edges do not repeat. Lines and particles: x = distance where they fade

float3 encode(float3 c) { return lerp(1.055 * pow(max(c, 1e-6), 1.0 / 2.4) - 0.055, c * 12.92, step(c, 0.0031308)); }

struct FlatIn { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 color : COLOR; };
struct FlatOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 color : COLOR; };
FlatOut flatVs(FlatIn v) { FlatOut o; o.pos = float4(v.pos * Scale.xy + Scale.zw, 0.0, 1.0); o.uv = v.uv; o.color = v.color; return o; }
float4 flatPs(FlatOut i) : SV_Target {
    float4 t = (Mode.y > 0.5 && Mode.y < 1.5) || Mode.y > 2.5 ? Picture.Sample(PointRepeat, i.uv) : Mode.w > 0.5 ? Picture.Sample(Clamp, i.uv) : Picture.Sample(Repeat, i.uv);
    if (Mode.z > 0.5) t.rgb = encode(t.rgb);
    float4 o = Mode.x > 0.5 ? t * i.color : float4(i.color.rgb, i.color.a * t.r);
    if (Mode.y > 1.5) o.rgb = lerp(o.rgb / 12.92, pow((max(o.rgb, 0.0) + 0.055) / 1.055, 2.4), step(0.04045, o.rgb));       // on a canvas: the target makes the numbers of the screen itself
    return o;
}

struct LineIn { float3 pos : POSITION; float4 color : COLOR; };
struct LineOut { float4 pos : SV_Position; float4 color : COLOR; };
LineOut lineVs(LineIn v) {
    LineOut o;
    o.color = v.color;
    if (Mode.x > 0.0) o.color.a *= 1.0 - smoothstep(Mode.x * 0.4, Mode.x, length(v.pos - CamPos.xyz));
    o.pos = mul(ViewProjStill, float4(v.pos, 1.0));
    return o;
}
/** Mode.y 1: things of the scene hide the line; Scale.xy one pixel of the picture. */
float4 linePs(LineOut i) : SV_Target {
    if (Mode.y > 0.5 && Depth.SampleLevel(Point, i.pos.xy * Scale.xy, 0) > i.pos.z * 1.0005) discard;
    return i.color;
}

struct Particle { float4 pos; float4 color; };                      // pos.w size
StructuredBuffer<Particle> Particles : PASS(10);
struct PartOut { float4 pos : SV_Position; float2 q : TEXCOORD0; float4 color : COLOR; float depth : TEXCOORD1; };
PartOut particleVs(uint id : SV_VertexID) {
    static const float2 corner[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    const Particle p = Particles[id / 6];
    PartOut o;
    o.q = corner[id % 6];
    const float3 right = View[0].xyz, up = View[1].xyz;
    const float4 c = mul(ViewProj, float4(p.pos.xyz + (right * o.q.x + up * o.q.y) * p.pos.w * 0.5, 1.0));
    o.pos = c;
    o.depth = c.w;
    o.color = p.color;
    return o;
}
float4 particlePs(PartOut i) : SV_Target {
    float a = i.color.a * smoothstep(1.0, 0.2, length(i.q));
    const float behind = distanceOf(Depth.Load(int3(i.pos.xy, 0)));
    a *= saturate((behind - i.depth) * 3.0);                        // no hard edge where a particle goes through a wall
    return float4(i.color.rgb * a, a);
}
