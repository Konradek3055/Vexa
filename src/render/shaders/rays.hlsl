// Ray tracing (cards with ray queries): light that surfaces throw at each other and reflections of things that are not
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

/** Does the sun arrive? Rays to points of its disc: x how much of it, y how far away the thing is that takes it. A.x: rays for a pixel. */
float4 sunRayPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return float4(1, 0, 0, 0);
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz), sun = -SunDir.xyz;
    if (dot(n, sun) < -0.35) return float4(0, 0, 0, 0);
    float3 t, b;
    frameOf(sun, t, b);
    const float dist = distanceOf(d0);
    const float3 from = w + n * (0.004 + dist * 0.0009) + sun * (0.004 + dist * 0.0004);
    const int count = max((int)A.x, 1);
    float seen = 0.0, gap = 0.0, hits = 0.0;
    [loop] for (int k = 0; k < count; k++) {
        const float2 u = spread(i.pos.xy + k * 31.0, Look.w);
        const float r = sqrt(u.x) * 0.0095, a = u.y * 6.2831853;
        const float far = reaches(from, normalize(sun + t * (cos(a) * r) + b * (sin(a) * r)), 500.0);
        if (far < 0.0) seen += 1.0; else { gap += far; hits += 1.0; }
    }
    return float4(seen / count, hits > 0.0 ? gap / hits : 0.0, 0, 0);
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
    else if (A.y < 1.5) l = lightFrom(h, from + dir * h.t, frac(u.x + u.y * 13.0), A.x > 0.5);
    else {
        // path tracing: the light is followed from surface to surface
        float3 keep = 1.0, at = from + dir * h.t;
        RayHit now = h;
        l = 0.0;
        const int most = (int)A.y;
        [loop] for (int k = 0; k < most; k++) {
            const float2 v = frac(u + float2(0.7548776662, 0.5698402910) * (k + 1.0) * 5.0);
            // light that arrives here on the straight way; at the last surface what is around it is guessed
            const float3 all = lightFrom(now, at, frac(v.x + v.y * 13.0), k == most - 1 && A.x > 0.5), guess = k == most - 1 ? 0.0 : now.base * Around.SampleLevel(Clamp, now.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.25;
            l += keep * max(all - guess, 0.0);
            if (k == most - 1) break;
            keep *= now.base;
            if (max(keep.x, max(keep.y, keep.z)) < 0.02) break;
            float3 t2, b2;
            frameOf(now.n, t2, b2);
            const float s2 = sqrt(v.y), p2 = v.x * 2.0 * PI;
            const float3 on = normalize(t2 * (cos(p2) * s2) + b2 * (sin(p2) * s2) + now.n * sqrt(max(1.0 - v.y, 0.0)));
            const RayHit next = trace(at + now.n * 0.012, on, 120.0);
            if (next.t < 0.0) { l += keep * Cube.SampleLevel(Clamp, on, 1.5).rgb * Ambient.rgb * SkyBottom.w; break; }
            at = at + now.n * 0.012 + on * next.t;
            now = next;
        }
    }
    const float limit = 6.0 / max(Look.x, 0.05), y = luma(l);
    if (y > limit) l *= limit / y;                                  // a rare very bright ray would leave a spot for many frames
    return float4(l, h.t < 0.0 ? 40.0 : min(h.t, 40.0));
}

/** Reflections: what the screen shows, and a ray for the rest. T0 depth, T1 normals and roughness, T2 the last picture. */
float4 reflectRayPs(Full i) : SV_Target {
    const float4 seen = reflectPs(i);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    const float4 nr = T1.SampleLevel(Point, i.uv, 0);
    const float fade = 1.0 - smoothstep(0.35 + More.w, 0.65 + More.w, nr.w);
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
        l = lightFrom(h, p, ign(i.pos.xy + 13.0, Look.w), A.y > 0.5);
        const float dist = length(p - CamPos.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
        l = lerp(l, Fog.rgb, f * f * (3.0 - 2.0 * f));
    }
    l = min(l, 24.0);
    const float k = fade > 0.0 ? seen.a / fade : 0.0;
    return float4(lerp(l, seen.rgb, k), fade);
}
