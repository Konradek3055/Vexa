// Undertow: drops as one surface. First how near they are, as balls; then that is made smooth, so that no single ball is seen; then light goes through it and comes back from it.
// The way of van der Laan, Green and Sainz, "Screen Space Fluid Rendering with Curvature Flow" (2009), with a filter of its own for the edges.
#include "screen.hlsl"

struct Drop { float4 at; float4 way; float4 flat; };               // at.w: how far drops are apart; way.w: the kind, and the foam behind the point; flat: the way along which it is thin, and how thin (1: a ball)
StructuredBuffer<Drop> Drops : PASS(10);
struct Kind { float4 color; float4 look; float4 more; };            // color.a: metres one can see through it; look: milky, rough, metal, glow; more: foam
StructuredBuffer<Kind> Kinds : PASS(12);
Texture2D Under : PASS(2);
Texture2D T9 : PASS(9);                 // where the skin of flat drops looks, weighed
TextureCube SkyAll : PASS(6);
TextureCube Around : PASS(8);           // what stands around the camera; a: how much of it is not sky

struct DropOut { float4 pos : SV_Position; float2 q : TEXCOORD0; nointerpolation float4 mid : TEXCOORD1; nointerpolation float3 kind : TEXCOORD2; nointerpolation float2 went : TEXCOORD3; nointerpolation float4 flat : TEXCOORD4; };
DropOut dropVs(uint id : SV_VertexID) {
    static const float2 corner[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
    const Drop d = Drops[id / 6];
    DropOut o;
    const float f = clamp(d.flat.w, 0.2, 4.0), r = d.at.w * A.x * (f > 1.0 ? 1.0 / sqrt(f) : lerp(1.6, 1.0, saturate((f - 0.25) / 0.75)));       // what is thin is wide, what is long is thin
    o.q = corner[id % 6] * max(f, 1.0);
    const float3 p = d.at.xyz + (View[0].xyz * o.q.x + View[1].xyz * o.q.y) * r;
    o.pos = mul(ViewProj, float4(p, 1.0));
    o.mid = float4(d.at.xyz, r);
    const float share = d.at.w / r;
    o.kind = float3(floor(d.way.w), frac(d.way.w) / 0.99, 0.62 * share * share * share / f);                          // of a line through it, the part that is its own: they overlap
    const float4 now = mul(ViewProjStill, float4(d.at.xyz, 1.0)), was = mul(PrevViewProj, float4(d.at.xyz - d.way.xyz, 1.0));
    o.went = toUv(now.xy / max(now.w, 1e-4)) - toUv(was.xy / max(was.w, 1e-4));
    o.flat = float4(d.flat.xyz, 1.0 / f - 1.0);
    return o;
}
/** Where the line of sight goes into the flat ball and out of it, along the view from its middle plane; x < y, or nothing. */
bool through(DropOut i, float3 right, float3 up, float3 z, out float2 t) {
    const float3 q = right * i.q.x + up * i.q.y;
    const float3 a = z + i.flat.xyz * (dot(z, i.flat.xyz) * i.flat.w), b = q + i.flat.xyz * (dot(q, i.flat.xyz) * i.flat.w);
    const float aa = dot(a, a), ab = dot(a, b), in_ = ab * ab - aa * (dot(b, b) - 1.0);
    t = in_ > 0.0 ? (float2(-1.0, 1.0) * sqrt(in_) - ab) / aa * i.mid.w : 0.0;
    return in_ > 0.0;
}
bool through(DropOut i, out float2 t) { return through(i, View[0].xyz, View[1].xyz, View[2].xyz, t); }

// ---- the same drops as the sun sees them: for the light that goes through them (tint.hlsl)
DropOut dropSunVs(uint id : SV_VertexID) {
    DropOut o = dropVs(id);
    const float3 x = normalize(Tint[0].xyz), y = normalize(Tint[1].xyz), p = o.mid.xyz + (x * o.q.x + y * o.q.y) * o.mid.w;
    const float2 uv = float2(dot(p, Tint[0].xyz) + Tint[0].w, dot(p, Tint[1].xyz) + Tint[1].w);
    o.pos = float4(toNdc(uv), 0.5, 1.0);
    return o;
}
float4 dropSunPs(DropOut i) : SV_Target {
    float2 t;
    if (!through(i, normalize(Tint[0].xyz), normalize(Tint[1].xyz), -SunDir.xyz, t)) discard;
    const Kind k = Kinds[(int)i.kind.x];
    const float thick = (t.y - t.x) * 0.5 * i.kind.z * A.z;
    const float3 swallow = -log(clamp(k.color.rgb, 0.004, 0.996)) / max(k.color.a, 1e-4) * 1.6 + k.look.x * 1.2 / max(k.color.a, 1e-4) + k.look.z * 400.0;
    return float4(min(swallow * thick, 20.0), thick);
}
/** How high it is. B.x: how many metres are 1 in the depth. */
float dropSunDepthPs(DropOut i) : SV_Depth {
    float2 t;
    if (!through(i, normalize(Tint[0].xyz), normalize(Tint[1].xyz), -SunDir.xyz, t)) discard;
    return (Tint[2].z - dot(i.mid.xyz, SunDir.xyz) + t.y) / B.x + 0.5;
}
struct Near { float4 a : SV_Target0; float2 motion : SV_Target1; float depth : SV_Depth; };
/** a: how near, the kind, the foam. T0: the depth of the scene. */
Near dropPs(DropOut i) {
    float2 t;
    if (!through(i, t)) discard;
    const float3 p = i.mid.xyz + (View[0].xyz * i.q.x + View[1].xyz * i.q.y) * i.mid.w + View[2].xyz * t.y;
    const float4 c = mul(ViewProj, float4(p, 1.0));
    Near o;
    o.depth = c.z / c.w;
    if (c.w < CamPos.w * 1.2 || o.depth < T0.Load(int3(i.pos.xy, 0)).r) discard;
    o.a = float4(c.w, i.kind.x, i.kind.y, 1.0);
    o.motion = i.went;
    return o;
}
/** How much of it lies behind a pixel, in metres, and its colours weighed by that. Half the size. T1: how near the nearest is. */
struct Much { float4 a : SV_Target0; float4 way : SV_Target1; };
Much thickPs(DropOut i) {
    float2 into;
    if (!through(i, into)) discard;
    const float d = distanceOf(T0.Load(int3(i.pos.xy * A.y, 0)).r);
    const float3 to = i.mid.xyz - CamPos.xyz;
    if (dot(to, -View[2].xyz) > d + i.mid.w) discard;
    const Kind k = Kinds[(int)i.kind.x];
    const float t = (into.y - into.x) * 0.5 * i.kind.z * A.z;
    Much o;
    o.a = float4(k.color.rgb, 1.0) * t;
    // where the skin looks, from the flat ones at the front
    const float front = T1.Load(int3(i.pos.xy * A.y, 0)).x, sheet = saturate(i.flat.w * 0.7) * saturate(1.5 - (dot(to, -View[2].xyz) - front) / i.mid.w) * t;
    o.way = float4(i.flat.xyz * (dot(i.flat.xyz, to) > 0.0 ? -1.0 : 1.0), 1.0) * max(sheet, 0.0);
    return o;
}

/** Makes the distances smooth along one line (A.xy). A.z: how wide the filter is in metres, A.w: what is farther than that in depth is another surface. */
float4 calmDropsPs(Full i) : SV_Target {
    const int2 px = int2(i.pos.xy);
    const float4 mid = T1.Load(int3(px, 0));
    if (mid.a < 0.5) return mid;
    const float reach = clamp(A.z * Proj.y * Screen.y * 0.5 / mid.x, 1.0, 26.0);
    const int n = (int)ceil(reach);
    float sum = mid.x, weight = 1.0, foam = mid.z;
    [loop] for (int k = 1; k <= n; k++) {
        const float w0 = exp(-2.5 * (float)(k * k) / (reach * reach));
        [unroll] for (int s = -1; s <= 1; s += 2) {
            const float4 q = T1.Load(int3(px + int2(A.xy) * k * s, 0));
            if (q.a < 0.5) continue;
            const float d = q.x - mid.x;
            if (d > A.w * 2.0) continue;
            const float w = w0 * (d < -A.w * 2.0 ? 0.0 : 1.0);
            sum += clamp(q.x, mid.x - A.w, mid.x + A.w) * w; weight += w; foam += q.z * w;
        }
    }
    return float4(sum / weight, mid.y, foam / weight, 1.0);
}

float3 placeAt(float2 uv, float dist) {
    const float3 w = worldAt(uv, 0.5), ray = w - CamPos.xyz;
    return CamPos.xyz + ray * (dist / max(dot(ray, -View[2].xyz), 1e-5));
}
float3 bentLight(float3 n, float3 V, float3 L, float rough, float F) {                        // the sun in it
    const float3 H = normalize(L + V);
    const float a = max(rough * rough, 0.0015), nh = saturate(dot(n, H)), q = nh * nh * (a * a - 1.0) + 1.0;
    return F * a * a / (PI * q * q) * 0.25 / max(saturate(dot(n, V)) * 0.6 + 0.4, 0.2);
}
#define TRACE(uv) T0.SampleLevel(Point, uv, 0).r
#include "trace.hlsl"
/** What is seen along a mirrored way: what the screen shows, else the sky. */
float3 mirrorOf(float3 from, float3 dir, float2 px, float3 sky) {
    float2 uv;
    float sure;
    return meets(from, dir, px, Counts.w >= 2.0 ? 28 : 14, uv, sure) ? lerp(sky, Under.SampleLevel(Clamp, uv, 0).rgb, sure) : sky;
}
float valueNoise(float3 p) {
    const float3 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
    float4 a;
    [unroll] for (int k = 0; k < 4; k++) { const float3 o = i + float3(k & 1, k >> 1, 0); a[k] = lerp(hash13(o), hash13(o + float3(0, 0, 1)), u.z); }
    return lerp(lerp(a.x, a.y, u.x), lerp(a.z, a.w, u.x), u.y);
}
/** All together. T1: how near, T3: how thick, T7: the light that is remembered (B.x 1), C, D, E its boxes. A.x: how far drops are apart. */
float4 liquidPs(Full i) : SV_Target {
    const int2 px = int2(i.pos.xy);
    const float4 m = T1.Load(int3(px, 0));
    if (m.a < 0.5) discard;
    // the side of the surface from its neighbours, each time the nearer of two
    const float2 t = Screen.zw;
    const float3 p = placeAt(i.uv, m.x);
    const float4 l = T1.Load(int3(px - int2(1, 0), 0)), r = T1.Load(int3(px + int2(1, 0), 0)), u = T1.Load(int3(px - int2(0, 1), 0)), d = T1.Load(int3(px + int2(0, 1), 0));
    const float3 pl = p - placeAt(i.uv - float2(t.x, 0), l.x), pr = placeAt(i.uv + float2(t.x, 0), r.x) - p, pu = p - placeAt(i.uv - float2(0, t.y), u.x), pd = placeAt(i.uv + float2(0, t.y), d.x) - p;
    const bool hl = l.a > 0.5 && (r.a < 0.5 || abs(l.x - m.x) < abs(r.x - m.x)), hu = u.a > 0.5 && (d.a < 0.5 || abs(u.x - m.x) < abs(d.x - m.x));
    const float3 V = normalize(CamPos.xyz - p);
    float3 dx = hl ? pl : pr, dy = hu ? pu : pd;
    float3 n = normalize(cross(dy, dx) + V * 1e-7);
    if ((l.a < 0.5 && r.a < 0.5) || (u.a < 0.5 && d.a < 0.5)) n = V;
    if (dot(n, V) < 0.0) n = -n;
    // in a sheet the drops know better than the picture of them where it looks
    const float4 sheet = T9.SampleLevel(Clamp, i.uv, 0);
    const float long_ = length(sheet.xyz);
    if (long_ > 1e-6) { const float3 w = sheet.xyz / long_; n = normalize(lerp(n, w, 0.9 * smoothstep(0.6, 0.95, long_ / sheet.w) * smoothstep(0.2, 0.7, dot(n, w)))); if (dot(n, V) < 0.02) n = normalize(n + V * (0.02 - dot(n, V))); }
    const Kind kind = Kinds[(int)(m.y + 0.5)];
    const float4 th = T3.SampleLevel(Clamp, i.uv, 0);
    const float thick = max(th.a, A.x * 0.35);
    const float3 tint = th.a > 1e-4 ? th.rgb / th.a : kind.color.rgb;
    const float web = 1.0 - abs(valueNoise(p * 11.0) * 2.0 - 1.0) * 0.7 - abs(valueNoise(p * 27.0) * 2.0 - 1.0) * 0.5,            // bubbles lie in nets, not as a veil
        foam = kind.look.w > 1.0 ? 0.0 : saturate(m.z * 1.5) * smoothstep(0.95 - m.z, 1.15 - m.z * 0.8, web) * saturate(thick / (A.x * 0.8)) * kind.more.x, rough = lerp(kind.look.y, 0.6, foam);
    // what is under it, bent
    const float bend = (1.0 - exp(-thick * 2.5)) * 0.22 / max(m.x * 0.35, 1.0);
    float2 uv = i.uv + float2(dot(n, View[0].xyz), -dot(n, View[1].xyz)) * bend * float2(Screen.y / Screen.x, 1.0);
    if (distanceOf(T0.SampleLevel(Point, uv, 0).r) < m.x) uv = i.uv;
    const float3 behind = Under.SampleLevel(Clamp, uv, saturate(kind.look.x * 3.0 + kind.look.y * 4.0) * 4.0).rgb;
    const float3 sigma = -log(clamp(tint, 0.004, 0.996)) / max(kind.color.a, 1e-4) * 1.6;
    const float3 left = exp(-sigma * thick);
    const float cloudy = 1.0 - exp(-thick * (kind.look.x * 1.2 / max(kind.color.a, 1e-4) + 0.02));
    // the light around it
    float3 around = lerp(SkyAll.SampleLevel(Clamp, n, 0).rgb, SkyAll.SampleLevel(Clamp, float3(0, 1, 0), 0).rgb, 0.4) * Ambient.rgb * SkyBottom.w, here = 1.0;
    float3 mirror = Cube.SampleLevel(Clamp, reflect(-V, n), rough * 5.0).rgb * SkyBottom.w;
    if (B.x > 0.5) {
        Gap = E.xy;
        const float4 a = airBetween(T7, C, D, p + n * Gap.x * 0.5);
        if (a.a > 0.5) { const float s = luma(around); mirror *= clamp(luma(a.rgb) / max(s, 1e-4), 0.05, 1.5); around = a.rgb; }        // in a cellar there is no sky to mirror
    }
    const float open = sunAt(p, m.x), NdL = dot(n, -SunDir.xyz);
    float3 falls = around + SunColor.rgb * (0.42 * open * (kind.look.x > 0.3 ? saturate(NdL * 0.7 + 0.3) : saturate(NdL)));
    float3 shine = SunColor.rgb * (open * saturate(NdL * 4.0));
    const uint lamps = min((uint)Counts.x, 32);
    const float f0 = lerp(0.022, 0.0, kind.look.z), fres = f0 + (1.0 - f0) * pow(1.0 - saturate(dot(n, V)), 5.0);
    float3 glint = shine * bentLight(n, V, -SunDir.xyz, max(rough, 0.035), lerp(1.0, 1.0, 0.0)) * 0.42 * lerp(fres + 0.02, 1.0, kind.look.z);
    [loop] for (uint j = 0; j < lamps; j++) {
        const HazeLight a = HazeLights[j];
        const float3 v = a.pos.xyz - p;
        const float q = length(v), x = q / a.pos.w;
        if (x >= 1.0) continue;
        const float3 L = v / max(q, 1e-4);
        float g = 1.0 - x * x * x * x;
        g = g * g / (q * q * 0.25 + (a.dir.w < -0.5 ? a.cone.x : 0.6));
        if (a.dir.w > 0.5) g *= smoothstep(a.cone.y, a.cone.x, dot(-L, a.dir.xyz));
        falls += a.color.rgb * g * 4.0 / PI * saturate(dot(n, L) * 0.8 + 0.2);
        glint += a.color.rgb * g * 4.0 * bentLight(n, V, L, max(rough, 0.06), 1.0) * lerp(fres + 0.02, 1.0, kind.look.z) / PI;
    }
    if (NearAt.w > 0.0) { const float4 stands = Around.SampleLevel(Clamp, normalize(p - NearAt.xyz + reflect(-V, n) * 8.0), 0.5 + rough * 4.0); mirror = mirror * (1.0 - stands.a) + stands.rgb; }
    mirror = mirrorOf(p + n * 0.02, reflect(-V, n), i.pos.xy, mirror);
    float3 body = lerp(behind * left, tint * falls, cloudy);
    body = lerp(body, 0.9 * falls, foam * 0.85);
    const float3 metal = lerp(1.0, tint, kind.look.z);
    float3 col = body * (1.0 - kind.look.z) * (1.0 - fres) + mirror * lerp(fres, 1.0, kind.look.z) * metal * (1.0 - foam * 0.7) + glint;
    if (kind.look.w > 0.0) {                                        // what glows is darker where it is cold: at its skin, and where it is thin
        const float hot = saturate(thick / (A.x * 5.0)) * (0.35 + 0.65 * pow(saturate(dot(n, V)), 1.5));
        float3 c = tint * kind.look.w * (0.25 + 0.75 * hot);
        if (kind.look.w > 1.0) {
            const float skin = smoothstep(0.12, 0.75, m.z + 0.35 * (valueNoise(p * 9.0) - 0.5) + 0.2 * (valueNoise(p * 27.0) - 0.5));
            col = lerp(0.0, float3(0.035, 0.03, 0.028) * falls + glint * 0.3, skin);
            c *= lerp(1.0, 0.012, skin) * float3(1.0, 1.0 - 0.45 * skin, 1.0);
        }
        col += c;
    }
    return float4(clean(col), 1.0);
}
/** How near it is now, for everything that is drawn later, and how it moved. */
struct Told { float2 motion : SV_Target0; float depth : SV_Depth; };
Told dropsDepthPs(Full i) {
    const float4 m = T1.Load(int3(i.pos.xy, 0));
    if (m.a < 0.5) discard;
    const float4 c = mul(ViewProj, float4(placeAt(i.uv, m.x), 1.0));
    Told o;
    o.depth = c.z / c.w;
    o.motion = T2.Load(int3(i.pos.xy, 0)).xy;
    return o;
}
