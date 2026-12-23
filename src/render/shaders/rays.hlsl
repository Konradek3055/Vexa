// Ray tracing (quality "Ultra", cards with ray queries): light that surfaces throw at each other and reflections of things that are not
// on the screen. Not for Direct3D 11. The rays see a simpler copy of the scene: no bump maps, one small picture per texture.
#include "screen.hlsl"
#include "raylib.hlsl"

Texture2D Bounced : PASS(6);            // the light of the last frame, smoothed; a: how far the rays went
TextureCube Around : PASS(8);
Texture2D Meta : PASS(9);

/** Light that leaves a point that a ray has hit, towards the ray. */
float3 lightFrom(RayHit h, float3 p, float seed, bool deep) {
    float3 l = SunColor.rgb * 0.42 * saturate(dot(h.n, -SunDir.xyz));
    if (dot(l, 1.0) > 1e-4 && blocked(p + h.n * 0.01, -SunDir.xyz, 200.0)) l = 0.0;
    // one of the lamps, chosen by how much it gives here
    float sum = 0.0;
    float3 best = 0.0, to = 0.0;
    const uint n = min((uint)Counts.x, 96);
    [loop] for (uint i = 0; i < n; i++) {
        const Light a = Lights[i];
        const float3 d = a.pos.xyz - p;
        const float r = length(d);
        if (r > a.pos.w) continue;
        const float3 give = a.color.rgb * lampAt(a, d, r) * saturate(dot(h.n, d / max(r, 1e-4))) * 4.0 / PI;
        const float w = luma(give);
        if (w <= 0.0) continue;
        sum += w;
        seed = frac(seed * 7.31 + 0.6180340);
        if (seed * sum <= w) { best = give / w; to = d; }
    }
    if (sum > 1e-4) { const float r = length(to); if (!blocked(p + h.n * 0.01, to / r, r - 0.12)) l += best * sum; }
    // the light all around it: what this frame's picture knows, else a guess
    float3 around = Around.SampleLevel(Clamp, h.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.25;
    if (deep) {
        const float4 c = mul(ViewProjStill, float4(p, 1.0));
        const float2 uv = toUv(c.xy / c.w);
        if (c.w > 0.0 && all(uv > 0.0) && all(uv < 1.0)) {
            const float z = distanceOf(T0.SampleLevel(Point, uv, 0).r);
            const float4 q = mul(PrevViewProj, float4(p, 1.0));
            if (abs(z - c.w) < 0.05 * c.w + 0.03) around = Bounced.SampleLevel(Clamp, toUv(q.xy / q.w), 0).rgb;
        }
    }
    return h.emissive + h.base * (l + around);
}

/** One ray from every second pixel, into the half space over it. A.x: 1 when there is a last frame. */
float4 bouncePs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 0.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float2 u = spread(i.pos.xy, Look.w);
    float3 t, b;
    frameOf(n, t, b);
    const float s = sqrt(u.y), phi = u.x * 2.0 * PI;
    const float3 dir = normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - u.y, 0.0)));
    const float dist = distanceOf(d0);
    const float3 from = w + n * (0.012 + dist * 0.0015);
    const RayHit h = trace(from, dir, 120.0);
    float3 l;
    if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 1.5).rgb * Ambient.rgb * SkyBottom.w;
    else l = lightFrom(h, from + dir * h.t, frac(u.x + u.y * 13.0), A.x > 0.5);
    const float limit = 6.0 / max(Look.x, 0.05), y = luma(l);
    if (y > limit) l *= limit / y;                                  // a rare very bright ray would leave a spot for many frames
    return float4(l, h.t < 0.0 ? 40.0 : min(h.t, 40.0));
}

float2 pack(float3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); return n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); }
float3 unpack(float2 e) { float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y); if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); return normalize(n); }

struct Gathered { float4 light : SV_Target0; float4 meta : SV_Target1; };
/** Adds this frame's rays to those of the frames before. T0 depth, T1 normals, T2 new light, T3 motion, Bounced = the sum so far, Meta = where and how many. */
Gathered gatherPs(Full i) {
    Gathered o;
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r, z = distanceOf(d0);
    const float3 n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float4 now = T2.SampleLevel(Point, i.uv, 0);
    o.light = now;
    o.meta = float4(pack(n), z, 1.0);
    if (d0 <= 0.0) { o.light = 0.0; o.meta = 0.0; return o; }
    if (A.x < 0.5) return o;
    const float2 back = i.uv - T3.SampleLevel(Point, i.uv, 0).xy;
    if (any(back < 0.0) || any(back > 1.0)) return o;
    const float4 q = mul(PrevViewProj, float4(worldAt(i.uv, d0), 1.0));
    const float2 size = B.xy, base = floor(back * size - 0.5), f = back * size - 0.5 - base;
    float4 sum = 0.0;
    float weight = 0.0, count = 0.0;
    [unroll] for (int k = 0; k < 4; k++) {
        const float2 e = float2(k & 1, k >> 1), uv = (base + e + 0.5) / size;
        const float4 m = Meta.SampleLevel(Point, uv, 0);
        if (m.w <= 0.0 || abs(m.z - q.w) > 0.06 * q.w + 0.02 || dot(unpack(m.xy), n) < 0.7) continue;
        const float w = lerp(1.0 - f.x, f.x, e.x) * lerp(1.0 - f.y, f.y, e.y) + 0.001;
        sum += Bounced.SampleLevel(Point, uv, 0) * w;
        count += m.w * w;
        weight += w;
    }
    if (weight < 0.01) return o;
    const float c = min(count / weight + 1.0, 40.0);
    o.light = lerp(sum / weight, now, 1.0 / c);
    o.meta.w = c;
    return o;
}

/** Smooths the light along surfaces. T0 depth, T1 normals, T2 the light, Meta; A.xy step, A.z how many pixels apart. */
float4 calmPs(Full i) : SV_Target {
    const float4 m = Meta.SampleLevel(Point, i.uv, 0);
    const float4 here = T2.SampleLevel(Point, i.uv, 0);
    if (m.w <= 0.0) return here;
    const float3 n = unpack(m.xy), p = worldAt(i.uv, CamPos.w / max(m.z, 1e-4));
    const float loose = 0.6 + 14.0 / m.w;                           // few rays so far: neighbours may differ a lot
    const float y = luma(here.rgb), close = saturate(here.a / (0.15 * m.z) + 0.15);      // near a corner the light changes quickly
    static const float g[3] = {1.0, 0.66, 0.17};
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int v = -2; v <= 2; v++) [unroll] for (int u = -2; u <= 2; u++) {
        const float2 uv = i.uv + float2(u, v) * A.xy * A.z;
        const float4 q = Meta.SampleLevel(Point, uv, 0);
        if (q.w <= 0.0 || any(uv < 0.0) || any(uv > 1.0)) continue;
        const float3 off = worldAt(uv, CamPos.w / max(q.z, 1e-4)) - p;
        const float4 l = T2.SampleLevel(Point, uv, 0);
        const float plane = abs(dot(off, n)) / (0.004 * m.z + 0.01);
        const float w = g[abs(u)] * g[abs(v)] * pow(saturate(dot(unpack(q.xy), n)), 24.0) * exp(-plane - abs(luma(l.rgb) - y) / (loose * (y + 0.02)) - (u == 0 && v == 0 ? 0.0 : 0.5 * (1.0 - close)));
        sum += l * w;
        weight += w;
    }
    return weight > 1e-4 ? sum / weight : here;
}

/** Half size → full size, without bleeding over edges. T0 depth, T1 normals, T2 the light, Meta; B.xy its size. */
float4 widenPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 0.0;
    const float z = distanceOf(d0);
    const float3 n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float2 base = floor(i.uv * B.xy - 0.5), f = i.uv * B.xy - 0.5 - base;
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int y = -1; y <= 2; y++) [unroll] for (int x = -1; x <= 2; x++) {
        const float2 uv = (base + float2(x, y) + 0.5) / B.xy;
        const float4 m = Meta.SampleLevel(Point, uv, 0);
        if (m.w <= 0.0) continue;
        const float2 e = float2(x, y) - f;
        const float w = exp(-dot(e, e) * 0.9 - abs(m.z - z) / (0.02 * z + 0.01)) * (pow(saturate(dot(unpack(m.xy), n)), 8.0) + 0.002);
        sum += T2.SampleLevel(Point, uv, 0) * w;
        weight += w;
    }
    return weight > 1e-6 ? sum / weight : T2.SampleLevel(Clamp, i.uv, 0);
}

/** Reflections: what the screen shows, and a ray for the rest. T0 depth, T1 normals and roughness, T2 the last picture. */
float4 reflectRayPs(Full i) : SV_Target {
    const float4 seen = reflectPs(i);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    const float4 nr = T1.SampleLevel(Point, i.uv, 0);
    const float fade = 1.0 - smoothstep(0.35, 0.65, nr.w);
    if (d0 <= 0.0 || fade <= 0.0 || seen.a > 0.98 * fade) return seen;
    const float3 w = worldAt(i.uv, d0), V = normalize(CamPos.xyz - w), n = mirrorNormal(nr, i.pos.xy);
    float3 dir = reflect(-V, n);
    if (dot(dir, nr.xyz) <= 0.0) dir = reflect(-V, nr.xyz);
    const float3 from = w + nr.xyz * (0.012 + distanceOf(d0) * 0.0015);
    const RayHit h = trace(from, dir, 150.0);
    float3 l;
    if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 0.0).rgb * SkyBottom.w;
    else {
        const float3 p = from + dir * h.t;
        l = lightFrom(h, p, ign(i.pos.xy + 13.0, Look.w), true);
        const float dist = length(p - CamPos.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
        l = lerp(l, Fog.rgb, f * f * (3.0 - 2.0 * f));
    }
    l = min(l, 24.0);
    const float k = fade > 0.0 ? seen.a / fade : 0.0;
    return float4(lerp(l, seen.rgb, k), fade);
}
