// Light that surfaces throw at each other: rays along the screen (quality "High", every card), and what makes few rays a smooth picture,
// for these and for the real ones of rays.hlsl.
#include "screen.hlsl"

Texture2D Bounced : PASS(6);            // the light of the last frame, smoothed; a: how far the rays went
TextureCube Around : PASS(8);
Texture2D Meta : PASS(9);

/** One ray from every second pixel along what is on the screen. T0 depth, T1 normals, T2 the last picture. A.x: 1 when there is one. */
float4 bounceScreenPs(Full i) : SV_Target {
    i.uv = pixelAt(i.uv);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 0.0;
    const float3 w = worldAt(i.uv, d0), n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    const float2 u = float2(ign(i.pos.xy, Look.w), ign(i.pos.yx + 37.0, Look.w + 17.0));
    const float3 t = normalize(abs(n.y) < 0.9 ? cross(n, float3(0, 1, 0)) : cross(n, float3(1, 0, 0))), b = cross(n, t);
    const float s = sqrt(u.y), phi = u.x * 2.0 * PI, dist = distanceOf(d0);
    const float3 dir = normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(max(1.0 - u.y, 0.0)));
    const float3 from = w + n * (0.015 + dist * 0.004), sky = Cube.SampleLevel(Clamp, dir, 1.5).rgb * Ambient.rgb * SkyBottom.w;
    const float reach = 2.0 + dist * 0.8, r = ign(i.pos.xy + 71.0, Look.w);
    const int steps = 14;
    if (A.x > 0.5) {
        [loop] for (int k = 0; k < steps; k++) {
            const float f = (k + r) / steps, go = f * f * reach + 0.02;
            const float4 c = mul(ViewProjStill, float4(from + dir * go, 1.0));
            const float2 uv = toUv(c.xy / c.w);
            if (c.w < CamPos.w * 1.5 || any(uv < 0.0) || any(uv > 1.0)) break;
            const float ds = T0.SampleLevel(Point, uv, 0).r, z = distanceOf(ds), gap = c.w - z;
            if (gap <= 0.0) continue;
            if (gap < 0.25 + go * 0.35) {
                const float3 hn = T1.SampleLevel(Point, uv, 0).xyz;
                const float4 old = mul(PrevViewProj, float4(worldAt(uv, ds), 1.0));
                float3 l = clean(T2.SampleLevel(Clamp, toUv(old.xy / old.w), 2.0).rgb);
                const float limit = B.z / max(Look.x, 0.05), y = luma(l);
                if (y > limit) l *= limit / y;
                // the back of a thing shows nothing on the screen: about the light around it
                if (dot(hn, dir) > 0.1) l = Around.SampleLevel(Clamp, -dir, 0).rgb * Ambient.rgb * SkyBottom.w * 0.2;
                return float4(l, go);
            }
        }
    }
    return float4(sky, 40.0);
}

float2 pack(float3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); return n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); }
float3 unpack(float2 e) { float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y); if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); return normalize(n); }

struct Gathered { float4 light : SV_Target0; float4 meta : SV_Target1; };
/** Adds this frame's rays to those of the frames before. T0 depth, T1 normals, T2 new light, T3 motion, Bounced = the sum so far, Meta = where and how many. */
Gathered gatherPs(Full i) {
    Gathered o;
    const float2 own = i.uv;
    i.uv = pixelAt(i.uv);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r, z = distanceOf(d0);
    const float3 n = normalize(T1.SampleLevel(Point, i.uv, 0).xyz);
    float4 now = T2.SampleLevel(Point, i.uv, 0);
    if (A.w < 0.5 && d0 > 0.0) {
        // one ray that met a tiny bright thing (a lit sign on a dark panel) would lie there as a coloured spot for many frames: it may be brighter than those round it, not a hundred times
        float round_ = 0.0;
        [unroll] for (int j = 0; j < 12; j++) {
            const float a = j * 2.3999632, r = 1.2 + 0.32 * j;
            round_ += luma(T2.SampleLevel(Point, own + float2(cos(a), sin(a)) * r / B.xy, 0).rgb);
        }
        const float limit = round_ + 0.12 / max(Look.x, 0.05), y = luma(now.rgb);      // twelve times their mean
        if (y > limit) now.rgb *= limit / y;
    }
    o.light = now;
    o.meta = float4(pack(n), z, 1.0);
    if (d0 <= 0.0) { o.light = 0.0; o.meta = 0.0; return o; }
    if (A.x < 0.5) return o;
    const float2 back = own - T3.SampleLevel(Point, i.uv, 0).xy;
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
    const float c = min(count / weight + 1.0, max(A.z, 8.0));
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
    const float young = saturate(1.0 - (m.w - 1.0) / 14.0);         // what has just come into the picture: few rays, so its neighbours say how bright it is, and more of them are asked
    float y = luma(here.rgb);
    if (young > 0.0) {
        float all = y, n_ = 1.0;
        [unroll] for (int k = 0; k < 8; k++) {
            const float a_ = k * 0.7854;
            const float2 uv = i.uv + float2(cos(a_), sin(a_)) * A.xy * (k & 1 ? 2.0 : 5.0);
            const float4 q = Meta.SampleLevel(Point, uv, 0);
            if (q.w <= 0.0 || abs(q.z - m.z) > 0.05 * m.z + 0.02 || dot(unpack(q.xy), n) < 0.85) continue;
            all += luma(T2.SampleLevel(Point, uv, 0).rgb); n_ += 1.0;
        }
        y = lerp(y, all / n_, young);
    }
    const float close = saturate(here.a / (0.15 * m.z) + 0.15);      // near a corner the light changes quickly
    static const float g[3] = {1.0, 0.66, 0.17};
    // the same grid at every pixel would leave a weave of dots where few rays have been so far: there each looks at a turned one
    const float turned = young * 6.2831853 * ign(i.pos.xy + A.z * 13.0, Look.w);
    const float2 tilt = float2(cos(turned), sin(turned));
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int v = -2; v <= 2; v++) [unroll] for (int u = -2; u <= 2; u++) {
        const float2 uv = i.uv + (u * tilt.xy + v * float2(-tilt.y, tilt.x)) * A.xy * A.z * (A.z > 1.5 ? 1.0 + 1.3 * young : 1.0);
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

// ---- sunlight by rays: x how much arrives, y how far away what takes it is, z frames that were gathered

/** Adds up the frames, but only what the surroundings of a pixel allow now: a shadow that moves leaves nothing behind. T0 depth, T1 normals, T2 new, T3 motion, Bounced = so far, T7 distances of the last frame. A.y: there is one. */
float4 sunGatherPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return float4(1, 0, 1, 0);
    float2 now = 0.0;
    float m1 = 0.0, m2 = 0.0, n = 0.0, gap = 0.0, hits = 0.0;
    const float z = distanceOf(d0);
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) {
        const float2 uv = i.uv + float2(x, y) * B.xy;
        if (abs(distanceOf(T0.SampleLevel(Point, uv, 0).r) - z) > 0.03 * z + 0.02) continue;
        const float2 s = T2.SampleLevel(Point, uv, 0).xy;
        m1 += s.x; m2 += s.x * s.x; n += 1.0;
        if (s.y > 0.0) { gap += s.y; hits += 1.0; }
        if (x == 0 && y == 0) now = s;
    }
    m1 /= max(n, 1.0); m2 /= max(n, 1.0);
    now.y = hits > 0.0 ? gap / hits : 0.0;
    const float2 back = i.uv - T3.SampleLevel(Point, i.uv, 0).xy;
    if (A.y < 0.5 || any(back < 0.0) || any(back > 1.0)) return float4(now, 1, 0);
    const float4 q = mul(PrevViewProj, float4(worldAt(i.uv, d0), 1.0));
    if (abs(T7.SampleLevel(Point, back, 0).x - q.w) > 0.06 * q.w + 0.03) return float4(now, 1, 0);
    const float4 old = Bounced.SampleLevel(Clamp, back, 0);
    const float wide = sqrt(max(m2 - m1 * m1, 0.0)) * 0.75;
    const float c = min(old.z + 1.0, 16.0);
    return float4(lerp(clamp(old.x, m1 - wide, m1 + wide), now.x, 1.0 / c), lerp(old.y, now.y, max(1.0 / c, 0.2)), c, 0);
}

/** Smooths what lampRayPs says of the lamps. Shadows of small lamps are nearly sharp, but where few rays have been so far only the neighbours know how much arrives. T0 depth, T1 normals, T2 the light; A.xy one pixel, A.z step. */
float4 lampCalmPs(Full i) : SV_Target {
    const float4 here = T2.SampleLevel(Point, i.uv, 0);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0 || here.y <= 0.0) return here;
    const float z = distanceOf(d0), young = saturate(1.0 - (here.z - 1.0) / 12.0);
    const float step = max(clamp(here.y * 0.0095 / z * Proj.y * Screen.y * 0.5 * 0.12, 0.0, 2.0), young * 2.2) * A.z;
    if (step < 0.4) return here;
    const float3 n = T1.SampleLevel(Point, i.uv, 0).xyz, p = worldAt(i.uv, d0);
    const float turned = 6.2831853 * ign(i.pos.xy + A.z * 13.0, Look.w);
    const float2 tilt = float2(cos(turned), sin(turned));
    float sum = 0.0, weight = 0.0;
    static const float g[3] = {1.0, 0.66, 0.25};
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) {
        const float2 uv = i.uv + (x * tilt + y * float2(-tilt.y, tilt.x)) * A.xy * max(step, 1.0);
        const float d = T0.SampleLevel(Point, uv, 0).r;
        if (d <= 0.0) continue;
        const float plane = abs(dot(worldAt(uv, d) - p, n)) / (0.004 * z + 0.01);
        const float w = g[abs(x)] * g[abs(y)] * exp(-plane) * pow(saturate(dot(T1.SampleLevel(Point, uv, 0).xyz, n)), 8.0);
        sum += T2.SampleLevel(Point, uv, 0).x * w;
        weight += w;
    }
    return float4(weight > 1e-4 ? sum / weight : here.x, here.yzw);
}
/** Lays the shadows of small things and those of the lamps into one picture. T0 contact shadows (A.x: there are some), T1 lamps. */
float4 lampMixPs(Full i) : SV_Target { return float4(A.x > 0.5 ? T0.SampleLevel(Point, i.uv, 0).r : 1.0, T1.SampleLevel(Point, i.uv, 0).r, 0, 1); }

/** Smooths half shadows: as wide as the half shadow itself is here, not at all where the shadow is sharp. T0 depth, T1 normals, T2 the light; A.xy one pixel, A.z step. */
float4 sunCalmPs(Full i) : SV_Target {
    const float4 here = T2.SampleLevel(Point, i.uv, 0);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0 || here.y <= 0.0) return here;
    const float z = distanceOf(d0), step = clamp(here.y * 0.0095 / z * Proj.y * Screen.y * 0.5 * 0.5, 0.0, 3.0) * A.z;
    if (step < 0.4) return here;
    const float3 n = T1.SampleLevel(Point, i.uv, 0).xyz, p = worldAt(i.uv, d0);
    float sum = 0.0, weight = 0.0;
    static const float g[3] = {1.0, 0.66, 0.17};
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) {
        const float2 uv = i.uv + float2(x, y) * A.xy * step;
        const float d = T0.SampleLevel(Point, uv, 0).r;
        if (d <= 0.0) continue;
        const float plane = abs(dot(worldAt(uv, d) - p, n)) / (0.004 * z + 0.01);
        const float w = g[abs(x)] * g[abs(y)] * exp(-plane) * pow(saturate(dot(T1.SampleLevel(Point, uv, 0).xyz, n)), 8.0);
        sum += T2.SampleLevel(Point, uv, 0).x * w;
        weight += w;
    }
    return float4(weight > 1e-4 ? sum / weight : here.x, here.yzw);
}
