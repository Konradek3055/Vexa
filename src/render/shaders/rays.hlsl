// Ray tracing (cards with ray queries): light that surfaces throw at each other and reflections of things that are not
// on the screen. Not for Direct3D 11. The rays see a simpler copy of the scene: no bump maps, one small picture per texture.
#define WITH_RAYS
#include "screen.hlsl"
#define SKY(dir, blur) (Cube.SampleLevel(Clamp, dir, blur).rgb * SkyBottom.w)
#include "raylib.hlsl"
#include "probes.hlsl"
#include "memory.hlsl"

Texture2D Bounced : PASS(6);            // the light of the last frame, smoothed; a: how far the rays went
TextureCube Around : PASS(8);
Texture2D Falls : PASS(2);              // the light that is remembered (memory.hlsl), where Remembers says so; C and D: its boxes
static bool Remembers = false;

/** The plain side of the surface at a pixel, without bumps, round edges and smooth shading: rays that begin on the wrong side of it would be in the wall beside. Of both neighbours the one counts that
    lies nearer to the pixel. n: what it is shaded with, where the depth says nothing. */
float3 faceAt(float2 uv, float3 w, float3 n) {
    const float2 px = Screen.zw;
    const float3 r = worldAt(uv + float2(px.x, 0), T0.SampleLevel(Point, uv + float2(px.x, 0), 0).r) - w, l = w - worldAt(uv - float2(px.x, 0), T0.SampleLevel(Point, uv - float2(px.x, 0), 0).r);
    const float3 d = worldAt(uv + float2(0, px.y), T0.SampleLevel(Point, uv + float2(0, px.y), 0).r) - w, u = w - worldAt(uv - float2(0, px.y), T0.SampleLevel(Point, uv - float2(0, px.y), 0).r);
    float3 face = cross(dot(r, r) < dot(l, l) ? r : l, dot(d, d) < dot(u, u) ? d : u);
    const float len = length(face);
    face = len > 1e-12 ? face / len : n;
    if (dot(face, w - CamPos.xyz) > 0.0) face = -face;
    return dot(face, n) > 0.2 ? face : n;                           // a thin thing, an edge: its neighbours are something else
}
/** A direction that would go into the surface is thrown back out of it. */
float3 outOf(float3 dir, float3 face) { const float d = dot(dir, face); return d < 0.01 ? normalize(dir - face * (2.0 * min(d, 0.0) - 0.02)) : dir; }

/** Light that leaves a point that a ray has hit, towards the ray. */
float3 lightFrom(RayHit h, float3 p, float3 dir, float seed, bool deep) {
    const float3 l = straightLight(h, p, seed);
    // the light all around it: what this frame's picture knows, else what is remembered of this very surface, else what the points in the air remember, else a guess
    float4 known = 0.0;
    if (Remembers) known = fallsOn(Falls, C, D, p, h.n, float2(seed * 977.0, seed * 3571.0), 0.0);
    float3 around = known.a > 0.5 ? known.rgb : probeLight(p, h.n, h.n, -dir, h.t, Around.SampleLevel(Clamp, h.n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.25);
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
    const float3 from = w + faceAt(i.uv, w, n) * (0.004 + dist * 0.0009) + sun * (0.004 + dist * 0.0004);
    const int count = max((int)A.x, 1);
    float seen = 0.0, gap = 0.0, hits = 0.0;
    [loop] for (int k = 0; k < count; k++) {
        const float2 u = spread(i.pos.xy + k * 31.0, Look.w);
        const float r = sqrt(u.x) * 0.0095, a = u.y * 6.2831853;
        const float far = reaches(from, normalize(sun + t * (cos(a) * r) + b * (sin(a) * r)), 500.0);
        if (far < 0.0) seen += A.z > 0.5 ? seeps(from, normalize(sun + t * (cos(a) * r) + b * (sin(a) * r)), 500.0) : 1.0; else { gap += far; hits += 1.0; }
    }
    return float4(seen / count, hits > 0.0 ? gap / hits : 0.0, 0, 0);
}

StructuredBuffer<uint> LampCells : PASS(12);
StructuredBuffer<uint> LampList : PASS(13);
/** How much of the light of all lamps without a shadow map arrives: a ray to a point in each. One number for all of them can be smoothed, where the light itself, drawn at once, would be full of dots.
    x that part, y how wide the half shadow is (as the distance of what throws a shadow of the sun would make it). */
float4 lampRayPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return float4(1, 0, 0, 0);
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz), face = faceAt(i.uv, w, n);
    const float dist = distanceOf(d0);
    const uint3 cell = uint3(min(uint2(i.pos.xy * ClusterScale.xy), uint2(15, 8)), clamp((int)(log(max(dist, 0.1)) * ClusterScale.z + ClusterScale.w), 0, 23));
    const uint entry = LampCells[cell.x + cell.y * 16 + cell.z * 144], first = entry >> 8, count = entry & 255;
    float whole = 0.0, seen = 0.0, soft = 0.0, hidden = 0.0;
    [loop] for (uint k = 0; k < count; k++) {
        const Light l = Lights[LampList[first + k]];
        if (l.cone.z >= 0.0 || l.cone.w <= 0.0) continue;
        const bool thing = l.dir.w < -0.5;
        const float3 mid = l.pos.xyz - w;
        float3 d = mid;
        float r = length(d);
        const float at = lampAt(l, d, r);
        const float give = luma(l.color.rgb) * at * saturate(dot(n, d / max(r, 1e-4)));
        if (give <= 0.0) continue;
        whole += give;
        const float2 u = spread(i.pos.xy + k * 17.0, Look.w);
        const float c = u.x * 2.0 - 1.0, q = sqrt(1.0 - c * c), a = u.y * 6.2831853;
        const float3 to = (thing && l.color.w > 0.0 ? mid + l.dir.xyz * ((frac(u.x * 7.13 + u.y) - 0.5) * l.color.w) : d) + float3(q * cos(a), q * sin(a), c) * l.cone.w - face * 0.015;
        const float rr = length(to);
        if (dot(to, face) > 0.0 && !blocked(w + face * (thing ? 0.006 : 0.015), to / rr, rr - l.cone.w * (thing ? 1.8 : 1.0) - (thing ? 0.004 : 0.07), thing ? 16 : 2)) seen += give;
        else { hidden += give; soft += give * (l.cone.w + l.color.w * (thing ? 0.5 : 0.0)); }
    }
    return float4(whole > 1e-7 ? seen / whole : 1.0, hidden > 0.0 ? soft / hidden / 0.0095 : 0.0, 0, 0);
}

#define EMBERS Lights
bool hidden(float3 p, float3 n, float3 to, float far) { return blocked(p + n * 0.02, to, far); }
#include "embers.hlsl"

/** One ray from every second pixel, into the half space over it. A.x: 1 when there is a last frame. */
float4 bounceByRays(Full i) {
    i.uv = pixelAt(i.uv);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 0.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float2 u = spread(i.pos.xy, Look.w);
    Remembers = B.w > 0.5;
    Gap = E.xy;
    float3 t, b;
    frameOf(n, t, b);
    const float s = sqrt(u.y), phi = u.x * 2.0 * PI, dist = distanceOf(d0);
    const float3 face = faceAt(i.uv, w, n), dir = outOf(normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - u.y, 0.0))), face);
    const float3 from = w + face * (0.012 + dist * 0.0015);
    RayHit h = trace(from, dir, 120.0);
    if (h.lamp) h.emissive = 0.0;
    float3 l;
    if (h.t >= 0.0 && h.back && h.t < 0.02 * dist + 0.06) return float4(0, 0, 0, h.t);     // it began inside of something that touches this surface
    if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 1.5).rgb * Ambient.rgb * SkyBottom.w;
    else if (A.y < 1.5) l = lightFrom(h, from + dir * h.t, dir, chance(i.pos.xy, Look.w, 0).z, A.x > 0.5);
    else {
        // path tracing: the light is followed from surface to surface
        float3 keep = 1.0, at = from + dir * h.t, on1 = dir;
        RayHit now = h;
        l = 0.0;
        const int most = (int)A.y;
        [loop] for (int k = 0; k < most; k++) {
            const float3 v = chance(i.pos.xy, Look.w, k + 1);            // nothing to do with the turns before: else light would only know a few ways
            // light that arrives here on the straight way; at the last surface what is around it is guessed
            const float seed = v.z;
            l += keep * (k == most - 1 ? lightFrom(now, at, on1, seed, A.x > 0.5) : now.emissive + now.base * straightLight(now, at, seed));
            if (k == most - 1) break;
            keep *= now.base;
            if (max(keep.x, max(keep.y, keep.z)) < 0.02) break;
            float3 t2, b2;
            frameOf(now.n, t2, b2);
            const float s2 = sqrt(v.y), p2 = v.x * 2.0 * PI;
            const float3 on = normalize(t2 * (cos(p2) * s2) + b2 * (sin(p2) * s2) + now.n * sqrt(max(1.0 - v.y, 0.0)));
            RayHit next = trace(at + now.n * 0.012, on, 120.0);
            if (next.lamp) next.emissive = 0.0;
            if (next.t < 0.0) { l += keep * Cube.SampleLevel(Clamp, on, 1.5).rgb * Ambient.rgb * SkyBottom.w; break; }
            at = at + now.n * 0.012 + on * next.t;
            on1 = on;
            now = next;
        }
    }
    const float limit = (A.w > 0.5 ? 24.0 : 6.0) / max(Look.x, 0.05), y = luma(l);      // a film takes the average of many pictures: it may be brighter there
    if (y > limit) l *= limit / y;                                  // a rare very bright ray would leave a spot for many frames
    return float4(clean(l), h.t < 0.0 ? 40.0 : min(h.t, 40.0));
}

float4 bouncePs(Full i) : SV_Target {
    float4 l = bounceByRays(i);
    const float2 uv = pixelAt(i.uv);
    const float d0 = T0.SampleLevel(Point, uv, 0).r;
    if (B.w > 0.5 && d0 > 0.0 && emberCount(E.w) > 0) l.rgb += emberLight(worldAt(uv, d0), normalize(T1.SampleLevel(Point, uv, 0).xyz), chance(i.pos.xy, Look.w, 5).x, E.w);
    return l;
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
    const float3 face = faceAt(i.uv, w, normalize(nr.xyz));
    dir = outOf(dir, face);                                         // it would go into the surface: thrown back up, not as from a clear mirror
    float3 from = w + face * (0.012 + distanceOf(d0) * 0.0015), left = 1.0, gain = 0.0;
    const RayHit h = look(from, dir, 150.0, chance(i.pos.xy, Look.w, 19).x, left, gain);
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
            l += keep * lightFrom(now, p, on, chance(i.pos.xy, Look.w, k + 20).x, A.y > 0.5) * (1.0 - again);
            if (again < 0.5) l += keep * shineOf(now, on, p) * (1.0 - again);
            if (again < 0.02) break;
            keep *= now.base / (1.0 - 0.6 * now.metal) * again;
            on = reflect(on, now.n);
            p += now.n * 0.012;
            now = trace(p, on, 150.0, 1, true);
            if (now.t < 0.0) { l += keep * Cube.SampleLevel(Clamp, on, 0.0).rgb * SkyBottom.w; break; }
            p += on * now.t;
        }
        const float dist = length(first - CamPos.xyz), f = saturate((dist - Fog.w) / max(Fog2.x - Fog.w, 0.001));
        l = lerp(l, Fog.rgb, f * f * (3.0 - 2.0 * f));
    }
    l = clean(min(gain + left * l, 24.0));
    const float k = fade > 0.0 ? seen.a / fade : 0.0;
    return float4(lerp(l, seen.rgb, k), fade);
}

/** Corners in the dark, by rays: also behind what the camera sees. T0 depth, T1 normals; A.x how far (m), A.y how dark, A.z rays. */
float aoRayPs(Full i) : SV_Target {
    i.uv = pixelAt(i.uv);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 1.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    float3 t, b;
    frameOf(n, t, b);
    const float3 face = faceAt(i.uv, w, n), from = w + face * (0.006 + distanceOf(d0) * 0.0012);
    const int count = max((int)A.z, 1);
    float open = 0.0;
    [loop] for (int k = 0; k < count; k++) {
        const float2 u = spread(i.pos.xy + k * 23.0, Look.w);
        const float q = (k + u.y) / count, s = sqrt(q), phi = u.x * 2.0 * PI;
        const float far = reaches(from, outOf(normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - q, 0.0))), face), A.x);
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
    const bool sunny = dot(SunColor.rgb, 1.0) > 0.0, known = Probes[0].w > 0.0;
    float3 light = 0.0;
    float through = 1.0, before = 0.0, seed = ign(i.pos.yx + 91.0, Look.w);
    [loop] for (int k = 0; k < steps; k++) {
        const float f = (k + 1.0) / steps, at = pow(f, 1.4) * len, dt = at - before, s = before + jitter * dt;      // shorter steps near the eye
        before = at;
        const float3 w = CamPos.xyz + dir * s;
        const float dens = Fog2.y * exp(-max(w.y - Fog2.w, 0.0) * Fog2.z), keep = exp(-dens * dt);
        if (dens * dt < 1e-6) continue;
        float3 l = around;
        if (B.x > 0.5) l = airShows(Falls, w, i.pos.xy, k, around);
        else if (known) l = probeLight(w, -dir, 0.0, -dir, s, around / 0.32) * 0.32;
        if (sunny && !blocked(w, sun, 300.0)) l += SunColor.rgb * sunTintAir(SunTint, w) * phase * cloudShade(w);
        float sum = 0.0, stop = 0.12;
        uint mask = 2;
        float3 best = 0.0, to = 0.0;
        [loop] for (uint j = 0; j < lamps; j++) {
            const Light a = Lights[j];
            float3 v = a.pos.xyz - w;
            float r = length(v);
            if (r > a.pos.w + a.color.w) continue;
            const float3 give = a.color.rgb * lampAt(a, v, r) / PI;
            const float y = luma(give);
            if (y <= 0.0) continue;
            sum += y;
            seed = frac(seed * 7.31 + 0.6180340);
            if (seed * sum <= y) { best = give / y; to = v; const bool thing = a.dir.w < -0.5; stop = thing ? a.cone.w * 1.8 + 0.01 : 0.12; mask = thing ? 16 : 2; }
        }
        if (sum > 1e-5) { const float r = length(to); if (!blocked(w, to / r, r - stop, mask)) l += best * sum; }
        light += l * through * (1.0 - keep);
        through *= keep;
    }
    return float4(light, through);
}

// ---- the light of rooms, see probes.hlsl. A.x which box, A.y rays of a point, A.z a number for the frame, A.w: everything is new; B.xyz the lowest point the box had before

/** The directions of the rays: evenly over a ball, turned differently in every frame. */
float3 probeDir(int k) {
    const float y = 1.0 - (2.0 * k + 1.0) / A.y, r = sqrt(max(1.0 - y * y, 0.0)), a = k * 2.39996323;
    const float3 d = float3(cos(a) * r, y, sin(a) * r);
    const float3 u = frac(A.z * float3(0.8191725134, 0.6710436067, 0.5497004779));
    const float s = sqrt(1.0 - u.x), t = sqrt(u.x);
    const float4 q = float4(s * sin(6.2831853 * u.y), s * cos(6.2831853 * u.y), t * sin(6.2831853 * u.z), t * cos(6.2831853 * u.z));
    return d + 2.0 * cross(q.xyz, cross(q.xyz, d) + q.w * d);
}
bool probeFresh(int3 cell) { return A.w > 0.5 || any(cell < (int3)B.xyz) || any(cell >= (int3)B.xyz + PROBES); }
int3 cellOf(int3 tile, int box) { const int3 low = (int3)Probes[box].xyz; return low + around3(tile - low); }

/** A row for a point, a pixel for a ray: the light that comes from there, and how far it is (< 0: seen from inside). */
float4 probeRaysPs(Full i) : SV_Target {
    const int k = (int)i.pos.x, n = (int)i.pos.y, box = (int)A.x;
    const int3 cell = cellOf(int3(n % PROBES.x, n / PROBES.x % PROBES.y, n / (PROBES.x * PROBES.y)), box);
    const float3 from = (cell + 0.5 + (probeFresh(cell) ? 0.0 : ProbeAt.Load(int3(probeTile(cell, box), 0)).xyz)) * Probes[box].w, dir = probeDir(k);
    RayHit h = trace(from, dir, 150.0);
    if (h.lamp) h.emissive = 0.0;
    if (h.t < 0.0) return float4(clean(Cube.SampleLevel(Clamp, dir, 2.0).rgb * Ambient.rgb * SkyBottom.w), 1000.0);
    if (h.back) return float4(0, 0, 0, -h.t);
    const float3 l = lightFrom(h, from + dir * h.t, dir, frac(k * 0.6180340 + n * 0.7548777 + A.z * 0.5698403), false);
    return float4(clean(min(l, 40.0)), h.t);
}


/** Adds the rays to what a point remembers. T2 the rays. */
float4 probeLightPs(Full i) : SV_Target {
    const int2 px = (int2)i.pos.xy, tile = px / LIGHT_SIZE;
    const int box = tile.y / PROBES.z;
    const float4 old = ProbeLight.Load(int3(px, 0));
    if (box != (int)A.x) return old;
    const int3 t = int3(tile.x % PROBES.x, tile.x / PROBES.x, tile.y % PROBES.z);
    const float3 dir = unfoldDir((px - tile * LIGHT_SIZE - 0.5) / (LIGHT_SIZE - 2) * 2.0 - 1.0);
    float3 sum = 0.0;
    float weight = 0.0;
    const int row = t.x + (t.y + t.z * PROBES.y) * PROBES.x;
    [loop] for (int k = 0; k < (int)A.y; k++) {
        const float w = dot(dir, probeDir(k));
        if (w <= 0.0) continue;
        const float4 l = T2.Load(int3(k, row, 0));
        if (l.a < 0.0) continue;
        sum += l.rgb * w; weight += w;
    }
    const float count = probeFresh(cellOf(t, box)) ? 0.0 : old.a;
    if (weight < 1e-3) return float4(count > 0.0 ? old.rgb : 0.0, count + 1.0);
    sum /= weight;
    // a lamp that goes on or off must not take seconds: a big change counts for more
    const float a = max(luma(old.rgb), 1e-4), b = max(luma(sum), 1e-4), jump = saturate(max(a / b, b / a) - 2.0);
    const float keep = min(count / (count + 2.0), lerp(B.w, 0.75, jump * step(0.004, abs(a - b) * Look.x)));
    return float4(lerp(sum, old.rgb, keep), min(count + 1.0, 200.0));
}
float4 probeFarPs(Full i) : SV_Target {
    const int2 px = (int2)i.pos.xy, tile = px / FAR_SIZE;
    const int box = tile.y / PROBES.z;
    const float4 old = ProbeFar.Load(int3(px, 0));
    if (box != (int)A.x) return old;
    const int3 t = int3(tile.x % PROBES.x, tile.x / PROBES.x, tile.y % PROBES.z);
    const float3 dir = unfoldDir((px - tile * FAR_SIZE - 0.5) / (FAR_SIZE - 2) * 2.0 - 1.0);
    const float most = Probes[box].w * 1.8;
    float2 sum = 0.0;
    float weight = 0.0;
    const int row = t.x + (t.y + t.z * PROBES.y) * PROBES.x;
    [loop] for (int k = 0; k < (int)A.y; k++) {
        const float far = T2.Load(int3(k, row, 0)).a;
        const float w = pow(max(dot(dir, probeDir(k)), 0.0), 60.0);
        const float r = min(far < 0.0 ? -far * 0.2 : far, most);
        sum += float2(r, r * r) * w; weight += w;
    }
    const bool fresh = probeFresh(cellOf(t, box));
    const float2 now = weight > 1e-4 ? sum / weight : fresh ? float2(most, most * most) : old.xy;
    const float keep = fresh || weight <= 1e-4 ? 0.0 : min(old.w > 0.0 ? 0.93 : 0.0, B.w);
    return float4(lerp(now, old.xy, keep), 0.0, 1.0);
}
/** Points beside a wall see it everywhere and those in it nothing: they step aside. T2 the rays. */
float4 probeAtPs(Full i) : SV_Target {
    const int2 tile = (int2)i.pos.xy;
    const int box = tile.y / PROBES.z;
    const float4 old = ProbeAt.Load(int3(tile, 0));
    if (box != (int)A.x) return old;
    const int3 t = int3(tile.x % PROBES.x, tile.x / PROBES.x, tile.y % PROBES.z);
    const int row = t.x + (t.y + t.z * PROBES.y) * PROBES.x;
    const bool fresh = probeFresh(cellOf(t, box));
    const float gap = Probes[box].w;
    float inside = 0.0, front = 1e6, back = 1e6;
    float3 toFront = 0.0, toBack = 0.0;
    [loop] for (int k = 0; k < (int)A.y; k++) {
        const float far = T2.Load(int3(k, row, 0)).a;
        if (far < 0.0) { inside += 1.0; if (-far < back) { back = -far; toBack = probeDir(k); } }
        else if (far < front) { front = far; toFront = probeDir(k); }
    }
    inside /= A.y;
    float3 at = fresh ? 0.0 : old.xyz;
    if (inside > 0.25) { if (back < gap * 0.6) at += toBack * (back / gap + 0.12); }        // out through the nearest side
    else if (front < gap * 0.22) at -= toFront * (0.22 - front / gap) * 0.7;
    else if (front > gap * 0.4) at *= 0.985;                        // slowly back when there is room
    return float4(clamp(at, -0.45, 0.45), inside > 0.25 ? 0.0 : 1.0);
}
/** The light of the points on what the camera sees, for a level of rays that has no bounced ones. */
float4 probeSeenPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 0.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float3 face = faceAt(i.uv, w, n);
    return float4(probeLight(w, n, face, normalize(CamPos.xyz - w), distanceOf(d0), Around.SampleLevel(Clamp, n, 0).rgb * Ambient.rgb * SkyBottom.w * 0.4), 40.0);
}

struct Kept { float4 light : SV_Target0; float4 looks : SV_Target1; float4 falls : SV_Target2; };
Texture2D OldLight : PASS(3);
Texture2D OldLooks : PASS(9);
/** The light that is remembered, filled by rays: exact also where nobody has looked. As rememberPs in bounce.hlsl, without the picture: a short ray finds the surface in a cell, a long one what shines on it. A.z 1 the memory begins anew. */
Kept rememberRayPs(Full i) {
    Kept o;
    Gap = E.xy;
    const int2 px = int2(i.pos.xy);
    const int which = px.x >= 512 ? 1 : 0, x = px.x & 511, frame = (int)fmod(Look.w, 4096.0);
    const Box box = boxOf(which ? D : C, which);
    const int3 t = int3(x & 63, px.y & 63, (x >> 6) + (px.y >> 6) * 8), local = (t - box.first) & 63;
    o.light = OldLight.Load(int3(px, 0));
    o.looks = OldLooks.Load(int3(px, 0));
    o.falls = Falls.Load(int3(px, 0));
    const float mark = markOf(box, local);
    const bool fresh = A.z > 0.5 || abs(o.looks.w - mark) > 0.5;
    if (fresh) { o.light = 0.0; o.falls = 0.0; o.looks = float4(0.0, 0.0, 0.0, mark); }
    o.looks.w = mark;
    const float3 middle = box.low + (float3(local) + 0.5) * box.gap;
    const bool solid = o.light.a > 0.5;
    float3 at = 0.0, n = 0.0;
    bool met = false;
    // every fourth cell in a frame; near the camera and where something is known twice as often
    if (fresh || ((px.x + px.y * 3 + frame) & (solid ? 1 : 3)) == 0) {
        const float3 c = dice(px, Look.w, 3), d = dice(px, Look.w, 7);
        float3 from, dir;
        float len;
        if (solid && c.z < 0.75) { from = middle + o.looks.xyz * (box.gap * (0.3 + c.z)) + (d - 0.5) * box.gap * 0.7; dir = -o.looks.xyz; len = box.gap * 2.0; }
        else {
            const float up = d.x * 2.0 - 1.0, side = sqrt(max(1.0 - up * up, 0.0));
            from = middle + (c - 0.5) * box.gap; dir = float3(cos(d.y * 2.0 * PI) * side, up, sin(d.y * 2.0 * PI) * side); len = box.gap * 1.2;
        }
        RayHit h = trace(from, dir, len);
        const float3 p = from + dir * h.t;
        if (h.t >= 0.0 && !h.back && all(int3(floor((p - box.low) / box.gap)) == local)) {
            if (h.lamp) h.emissive = 0.0;
            const float3 l = clean(h.emissive + h.base * (straightLight(h, p, d.z) + (manyOf(o.falls.a) > 0.5 ? o.falls.rgb : 0.0)));
            const float share = solid ? lerp(0.15, 0.45, E.z) : 1.0;
            o.light = float4(lerp(o.light.rgb, l, share), 1.0);
            o.looks.xyz = normalize(lerp(o.looks.xyz, h.n, share) + 1e-5);
            at = p; n = h.n; met = true;
        } else if (h.t < 0.0) o.light.a = solid ? o.light.a * (c.z < 0.75 ? 0.94 : 0.995) : -1.0;
    }
    if (o.light.a <= 0.5) {
        if (o.falls.a > 0.0) o.falls = 0.0;
        if (A.w < 0.5 || ((px.x + px.y * 3 + frame) & 3) != 0) return o;
        const float3 u = dice(px, Look.w, 5), from = box.low + (float3(local) + dice(px, Look.w, 6)) * box.gap;
        const float up = u.x * 2.0 - 1.0, side = sqrt(max(1.0 - up * up, 0.0));
        const float3 dir = float3(cos(u.y * 2.0 * PI) * side, up, sin(u.y * 2.0 * PI) * side);
        RayHit h = trace(from, dir, 120.0);
        if (h.t >= 0.0 && h.back) return o;
        if (h.lamp) h.emissive = 0.0;
        float3 l;
        if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 1.5).rgb * Ambient.rgb * SkyBottom.w;
        else {
            const float4 known = fallsOn(Falls, C, D, from + dir * h.t, h.n, i.pos.xy, Look.w);
            l = h.emissive + h.base * (straightLight(h, from + dir * h.t, u.z) + (known.a > 0.5 ? known.rgb : 0.0));
        }
        const float limit = 12.0 / max(Look.x, 0.05), y = luma(l), many = min(manyOf(o.falls.a) + 1.0, lerp(31.0, 12.0, E.z));
        if (y > limit) l *= limit / y;
        o.falls = float4(lerp(o.falls.rgb, clean(l + emberLight(from, 0.0, dice(px, Look.w, 9).x, E.w)), 1.0 / many), packAir(many, mark));
        return o;
    }
    if (!met) return o;                                             // from the surface itself, never from a place that may lie behind another
    const float3 u = dice(px, Look.w, 11);
    float3 a, b;
    frameOf(n, a, b);
    const float s = sqrt(u.y), phi = u.x * 2.0 * PI;
    const float3 dir = normalize(a * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - u.y, 0.0)));
    const float3 from = at + n * 0.015;
    RayHit h = trace(from, dir, 120.0);
    if (h.lamp) h.emissive = 0.0;
    if (h.t >= 0.0 && h.back) return o;
    float3 l;
    if (h.t < 0.0) l = Cube.SampleLevel(Clamp, dir, 1.5).rgb * Ambient.rgb * SkyBottom.w;
    else {
        const float3 p = from + dir * h.t;
        const float4 known = fallsOn(Falls, C, D, p, h.n, i.pos.xy, Look.w);
        l = h.emissive + h.base * (straightLight(h, p, u.z) + (known.a > 0.5 ? known.rgb : 0.0));
    }
    const float limit = 12.0 / max(Look.x, 0.05), y = luma(l), many = min(manyOf(o.falls.a) + 1.0, lerp(31.0, 12.0, E.z));
    if (y > limit) l *= limit / y;
    l += emberLight(from, n, dice(px, Look.w, 9).x, E.w);
    o.falls = float4(lerp(o.falls.rgb, clean(l), 1.0 / many), packFall(many, mark, o.looks.xyz));
    return o;
}
