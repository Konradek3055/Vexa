// Flat things: text, shapes and pictures of the game, the panels of the editor; lines and particles in the scene.
#include "common.hlsl"
#include "memory.hlsl"

Texture2D Picture : MATERIAL(16);
Texture2D<float> Depth : PASS(0);
cbuffer PassData : register(b1) { float4 Scale; float4 Mode; float4 Near; float4 Wide; float4 Knows; };         // flat: scale and offset to clip space; mode.x 0 = letters (coverage in red), 1 = picture; y 1 = no smoothing, + 2 on a canvas; z 1 = the picture is linear light; w 1 = the edges do not repeat. Lines and particles: x = distance where they fade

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

// ---- particles that a game has described: drawn out along their way, with moving pictures, in the light of the scene
struct One { float4 pos; float4 color; float4 along; float4 more; float4 step; };            // pos.w size; along.w turn; more: picture, adds its light; step: how far it came in this frame; more.zw and step.w: light of the lamps
StructuredBuffer<One> Swarm : PASS(11);
Texture2D Falls : PASS(3);              // the light that Afterglow remembers; Near, Wide: its boxes, Knows: how wide their cells are, 1 when there is any
struct SwarmOut { float4 pos : SV_Position; float2 q : TEXCOORD0; float4 color : COLOR; float2 depth : TEXCOORD1; nointerpolation float4 cells : TEXCOORD2; float2 uv : TEXCOORD3; float4 now : TEXCOORD4; float4 before : TEXCOORD5; };
/** Scale: columns, rows, 1 = it has a picture, 1 = lit. Mode.x: the first one. */
SwarmOut swarmVs(uint id : SV_VertexID) {
    static const float2 corner[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    const One p = Swarm[id / 6 + (uint)Mode.x];
    SwarmOut o;
    o.q = corner[id % 6];
    const float3 to = p.pos.xyz - CamPos.xyz;
    float3 right = View[0].xyz, up = View[1].xyz;
    float tall = 1.0;
    const float3 way = p.along.xyz - to * (dot(p.along.xyz, to) / max(dot(to, to), 1e-6));           // as the eye sees it
    const float far = length(way);
    if (far > p.pos.w * 0.05) { up = way / far; right = normalize(cross(to, up)); tall = 1.0 + far / max(p.pos.w, 1e-4); }
    else { const float c = cos(p.along.w), s = sin(p.along.w); const float3 r = right * c + up * s; up = up * c - right * s; right = r; }
    // what is smaller than a pixel is drawn as one, and as much fainter: otherwise it flickers
    const float dist = max(mul(ViewProj, float4(p.pos.xyz, 1.0)).w, 0.01), least = dist * Mode.y * 1.3, wide = max(p.pos.w, least);
    const float3 at = p.pos.xyz + (right * (o.q.x * wide) + up * (o.q.y * wide * tall)) * 0.5;
    const float4 c = mul(ViewProj, float4(at, 1.0));
    o.now = mul(ViewProjStill, float4(at, 1.0));
    o.before = mul(PrevViewProj, float4(at - p.step.xyz, 1.0));
    o.pos = c;
    o.depth = float2(c.w, max(p.pos.w, 0.02));
    o.color = p.color;
    o.color.a *= (p.pos.w / wide) * (p.pos.w / wide);
    if (Scale.w > 0.5) {
        float3 around = (SkyTop.rgb + SkyBottom.rgb) * 0.5 * SkyBottom.w * Ambient.rgb;
        if (Knows.z > 0.5) { Gap = Knows.xy; const float4 a = airBetween(Falls, Near, Wide, p.pos.xyz); if (a.a > 0.5) around = a.rgb; }
        o.color.rgb *= SunColor.rgb * 0.3 + around + float3(p.more.zw, p.step.w);       // and the lamps
    }
    if (FlatOn.y > 0.0) { const float l = length(to); const float4 air = farAir(to / max(l, 1e-3), l); o.color.rgb = o.color.rgb * air.a + air.rgb * (1.0 - p.more.y); }
    const float f = floor(p.more.x);
    o.uv = o.q * float2(0.5, -0.5) + 0.5;
    o.cells = float4(f, min(f + 1.0, Scale.x * Scale.y - 1.0), p.more.x - f, p.more.y);
    return o;
}
float2 cellOf(float2 uv, float n) { return (float2(fmod(n, Scale.x), floor(n / Scale.x)) + clamp(uv, 0.01, 0.99)) / Scale.xy; }
float2 swarmMotionPs(SwarmOut i) : SV_Target {
    const float a = i.color.a * (Scale.z > 0.5 ? Picture.Sample(Clamp, cellOf(i.uv, i.cells.x)).a : smoothstep(1.0, 0.15, length(i.q)));
    if (a < 0.2 && i.cells.w < 0.5 || a < 0.05) discard;
    return toUv(i.now.xy / i.now.w) - toUv(i.before.xy / i.before.w);
}
float4 swarmPs(SwarmOut i) : SV_Target {
    float4 c = i.color;
    if (Scale.z > 0.5) c *= lerp(Picture.Sample(Clamp, cellOf(i.uv, i.cells.x)), Picture.Sample(Clamp, cellOf(i.uv, i.cells.y)), i.cells.z);
    else c.a *= smoothstep(1.0, 0.15, length(i.q));
    const float behind = distanceOf(Depth.Load(int3(i.pos.xy, 0)));
    c.a *= saturate((behind - i.depth.x) / (i.depth.y * 0.5));                  // no hard edge where it goes through a wall
    return float4(c.rgb * c.a, c.a * (1.0 - i.cells.w));
}
