// Ray tracing (cards with ray queries): light that surfaces throw at each other and reflections of things that are not
// on the screen. Not for Direct3D 11. The rays see a simpler copy of the scene: no bump maps, one small picture per texture.
#include "screen.hlsl"
#include "raylib.hlsl"

Texture2D Bounced : PASS(6);            // the light of the last frame, smoothed; a: how far the rays went
TextureCube Around : PASS(8);
Texture2D Meta : PASS(9);

/** Light that leaves a point that a ray has hit, towards the ray. */
float3 lightFrom(RayHit h, float3 p, float seed, bool deep) {
    const float3 l = straightLight(h, p, seed);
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

/** The shine of a point that is seen in a mirror: the sky in its varnish, and the sun. */
float3 shineOf(RayHit h, float3 on, float3 p) {
    const float c = saturate(-dot(on, h.n)), k = (1.0 - h.rough) * (1.0 - h.rough);
    const float3 F0 = lerp(0.04, saturate(h.base / max(1.0 - 0.6 * h.metal, 0.05)), h.metal), F = F0 + (max(1.0 - h.rough, F0) - F0) * pow(1.0 - c, 5.0), r = reflect(on, h.n), sun = -SunDir.xyz;
    float3 l = Cube.SampleLevel(Clamp, r, h.rough * 5.0).rgb * SkyBottom.w * 0.6;
    const float a2 = max(pow(h.rough, 4.0), 0.0004), d = saturate(dot(h.n, normalize(sun - on))), q = d * d * (a2 - 1.0) + 1.0, NdL = dot(h.n, sun);
    if (NdL > 0.0 && dot(SunColor.rgb, 1.0) > 0.0 && d > 0.7 && !blocked(p + h.n * 0.012, sun, 300.0)) l += SunColor.rgb * min(a2 / (PI * q * q) * 0.25 * NdL, 30.0) * 1.3;
    return l * F * lerp(0.6, 1.0, k);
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
    const float limit = (A.w > 0.5 ? 24.0 : 6.0) / max(Look.x, 0.05), y = luma(l);      // a film takes the average of many pictures: it may be brighter there
    if (y > limit) l *= limit / y;                                  // a rare very bright ray would leave a spot for many frames
    return float4(clean(l), h.t < 0.0 ? 40.0 : min(h.t, 40.0));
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
    float3 l = 0.0;
    if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 0.0).rgb * SkyBottom.w;
    else {
        // A.z: how often a mirror that is seen in a mirror mirrors again
        const int more = (int)A.z;
        float3 keep = 1.0, p = from + dir * h.t, on = dir;
        const float3 first = p;
        RayHit now = h;
        [loop] for (int k = 0; k <= more; k++) {
            const float again = k < more ? now.metal * (1.0 - smoothstep(0.3, 0.55, now.rough)) : 0.0;
            l += keep * lightFrom(now, p, ign(i.pos.xy + 13.0 + k * 29.0, Look.w), A.y > 0.5) * (1.0 - again);
            if (again < 0.5) l += keep * shineOf(now, on, p) * (1.0 - again);
            if (again < 0.02) break;
            keep *= now.base / (1.0 - 0.6 * now.metal) * again;
            on = reflect(on, now.n);
            p += now.n * 0.012;
            now = trace(p, on, 150.0);
            if (now.t < 0.0) { l += keep * Cube.SampleLevel(Clamp, on, 0.0).rgb * SkyBottom.w; break; }
            p += on * now.t;
        }
        const float dist = length(first - CamPos.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
        l = lerp(l, Fog.rgb, f * f * (3.0 - 2.0 * f));
    }
    l = clean(min(l, 24.0));
    const float k = fade > 0.0 ? seen.a / fade : 0.0;
    return float4(lerp(l, seen.rgb, k), fade);
}

/** Corners in the dark, by rays: also behind what the camera sees. T0 depth, T1 normals; A.x how far (m), A.y how dark, A.z rays. */
float aoRayPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 1.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    float3 t, b;
    frameOf(n, t, b);
    const float3 from = w + n * (0.006 + distanceOf(d0) * 0.0012);
    const int count = max((int)A.z, 1);
    float open = 0.0;
    [loop] for (int k = 0; k < count; k++) {
        const float2 u = spread(i.pos.xy + k * 23.0, Look.w);
        const float q = (k + u.y) / count, s = sqrt(q), phi = u.x * 2.0 * PI;
        const float far = reaches(from, normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - q, 0.0))), A.x);
        open += far < 0.0 ? 1.0 : smoothstep(0.0, 1.0, far / A.x);
    }
    return pow(open / count, A.y);
}

/** Haze lit by the sun and by lamps, a ray to them from every step: shafts of light also from what is not on a shadow map. A.x steps, A.y reach. */
float4 hazeRayPs(Full i) : SV_Target {
    const float d = T0.SampleLevel(Point, i.uv, 0).r;
    const float3 end = worldAt(i.uv, max(d, 1e-5)), ray = end - CamPos.xyz;
    const float full = length(ray), len = min(full, A.y);
    const float3 dir = ray / max(full, 1e-4), sun = -SunDir.xyz;
    const int steps = (int)A.x;
    const float jitter = ign(i.pos.xy, Look.w);
    const float c = dot(dir, sun), g = 0.62;
    const float phase = (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * c, 1e-3), 1.5)) + 0.03;
    const float3 around = lerp(SkyBottom.rgb, SkyTop.rgb, 0.35) * 0.32 * Ambient.rgb * SkyBottom.w;
    const uint lamps = min((uint)Counts.x, 64);
    const bool sunny = dot(SunColor.rgb, 1.0) > 0.0;
    float3 light = 0.0;
    float through = 1.0, before = 0.0, seed = ign(i.pos.yx + 91.0, Look.w);
    [loop] for (int k = 0; k < steps; k++) {
        const float f = (k + 1.0) / steps, at = pow(f, 1.4) * len, dt = at - before, s = before + jitter * dt;      // shorter steps near the eye
        before = at;
        const float3 w = CamPos.xyz + dir * s;
        const float dens = Fog2.y * exp(-max(w.y - Fog2.w, 0.0) * Fog2.z), keep = exp(-dens * dt);
        if (dens * dt < 1e-6) continue;
        float3 l = around;
        if (sunny && !blocked(w, sun, 300.0)) l += SunColor.rgb * phase * cloudShade(w);
        float sum = 0.0;
        float3 best = 0.0, to = 0.0;
        [loop] for (uint j = 0; j < lamps; j++) {
            const Light a = Lights[j];
            const float3 v = a.pos.xyz - w;
            const float r = length(v);
            if (r > a.pos.w) continue;
            const float3 give = a.color.rgb * lampAt(a, v, r) / PI;
            const float y = luma(give);
            if (y <= 0.0) continue;
            sum += y;
            seed = frac(seed * 7.31 + 0.6180340);
            if (seed * sum <= y) { best = give / y; to = v; }
        }
        if (sum > 1e-5) { const float r = length(to); if (!blocked(w, to / r, r - 0.12)) l += best * sum; }
        light += l * through * (1.0 - keep);
        through *= keep;
    }
    return float4(light, through);
}
