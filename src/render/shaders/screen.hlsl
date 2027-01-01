// Passes over the whole picture: sky, light from the surroundings, occlusion, reflections, haze, anti-aliasing, glow, the final image.
#include "common.hlsl"
#include "memory.hlsl"

Texture2D T0 : PASS(0);
Texture2DMS<float4> Points : PASS(0);
Texture2D T1 : PASS(1);
Texture2D T2 : PASS(2);
Texture2D T3 : PASS(3);
Texture2DArray<float> SunShadow : PASS(4);
TextureCube Cube : PASS(5);
Texture2D T7 : PASS(7);
Texture2D Around2 : PASS(6);            // how bright it is around, see localPs
Texture2D Grade : PASS(8);              // the look: 32 squares of 32 × 32 colours side by side
Texture2D Glass : PASS(9);              // light that wanders in the lens
Texture2DArray<float> SpotShadow2 : PASS(1);
struct HazeLight { float4 pos; float4 color; float4 dir; float4 cone; };        // as in mesh.hlsl
StructuredBuffer<HazeLight> HazeLights : PASS(11);
StructuredBuffer<float4x4> HazeMatrix : PASS(15);
cbuffer PassData : register(b1) { float4 A; float4 B; float4 C; float4 D; float4 E; };

Full fullVs(uint id : SV_VertexID) {
    Full o;
    const float2 p = float2(id == 1 ? 3.0 : -1.0, id == 2 ? 3.0 : -1.0);
    o.uv = toUv(p);
    o.pos = float4(p, 0.0, 1.0);                                    // the far plane
    return o;
}

/** Only a part of the picture: squares, each two triangles; x and y as in a picture, 0 … 1 from the upper left corner. */
struct PartIn { float3 pos : POSITION; float4 color : COLOR; };
Full partVs(PartIn v) {
    Full o;
    const float2 p = float2(v.pos.x * 2.0 - 1.0, 1.0 - v.pos.y * 2.0);
    o.uv = toUv(p);
    o.pos = float4(p, 0.0, 1.0);
    return o;
}
/** The depth of these squares; all around them is the near plane, so that nothing is drawn there. */
float partDepthPs(Full i) : SV_Depth { return T0.Load(int3(i.pos.xy, 0)).r; }

/** Passes of half the size stand between four pixels: they take one of them whole, its place and its depth. Mixed, a point would lie in front of or behind the surface. */
float2 pixelAt(float2 uv) { return (floor(uv * Screen.xy + 0.25) + 0.5) * Screen.zw; }

// ---- clouds with a body: a layer from 1.2 to 2.7 km, light goes through them towards the sun. T7: noise in 64 slices, x billows, y and z finer and finer cells
Texture2DArray CloudNoise : PASS(7);
Texture2D Photo : PASS(6);              // of all around, instead of a sky
float3 cloudNoise(float3 p) {
    const float z = frac(p.z) * 64.0, a = floor(z);
    return lerp(CloudNoise.SampleLevel(Repeat, float3(p.xy, a), 0).xyz, CloudNoise.SampleLevel(Repeat, float3(p.xy, fmod(a + 1.0, 64.0)), 0).xyz, z - a);
}
static const float LOW = 1200.0, HIGH = 2700.0;
/** `fine`: how much of the small shapes is seen, 0: only their average (steps longer than they are would turn them into stripes). */
float cloudAt(float3 p, float h, float fine) {
    if (h <= 0.0 || h >= 1.0) return 0.0;
    const float cover = cloudCover(p.xz);
    if (cover <= 0.0) return 0.0;
    const float3 wind = float3(SunDir.w * 6.0, 0.0, SunDir.w * 2.5);
    const float3 at = p + wind + float3(Origin.x, 0.0, Origin.z);
    const float tall = 0.35 + 0.65 * cover, up = h / tall;                       // small clouds are flat
    if (up >= 1.0) return 0.0;
    // heaps: broad and level where the air begins to condense, narrower towards the top
    float shape = cloudNoise(float3(at.x, at.z, at.y * 0.7) / 4200.0).x;
    if (fine >= 0.0) shape += (cloudNoise(float3(at.z + 700.0, at.x, at.y) / 1330.0).x - 0.56) * 0.34;
    const float least = 1.0 - cover * 0.78;
    float d = saturate((shape - least - up * up * 0.16) / max(1.0 - least, 0.05)) * smoothstep(0.0, 0.05, h) * smoothstep(1.0, 0.62, up);
    if (d <= 0.0 || fine < 0.0) return d;
    // cauliflower at the edges, threads where a cloud dissolves at its foot
    float small_ = 0.5;
    if (fine > 0.0) {
        const float3 s = cloudNoise((at + wind * 0.4).xzy / 760.0);
        small_ = s.y * 0.6 + s.z * 0.4;
        if (fine > 0.55 && Air.z > 20.0) { const float3 q = cloudNoise((at + wind * 0.8).zxy / 173.0); small_ = lerp(small_, small_ * 0.62 + (q.y * 0.55 + q.z * 0.45) * 0.38, saturate(fine * 2.2 - 1.2)); }
        small_ = lerp(small_, 1.0 - small_, saturate(1.0 - h * 7.0));
        small_ = lerp(0.5, small_, fine);
    }
    return saturate((d - (1.0 - small_) * 0.68 * (1.0 - d * 0.35)) * 2.6);
}
/** The part of the way along `dir` that lies between the heights of the clouds, from below, from inside or from above; the earth is round. false: there is none. */
bool cloudSpan(float3 dir, out float t0, out float t1) {
    const float y = dir.y, a = max((1.0 - y * y) / 12720000.0, 1e-12), low = LOW - CamPos.y, high = HIGH - CamPos.y;
    t0 = 0.0; t1 = 0.0;
    const float up = 2.0 * high / max(y + sqrt(max(y * y + 4.0 * a * high, 0.0)), 1e-4);              // out at the top, for one who is under it
    if (low > 0.0) {
        if (y < -0.005) return false;
        t0 = 2.0 * low / max(y + sqrt(y * y + 4.0 * a * low), 1e-4);
        t1 = min(up, t0 + 9000.0 + t0 * 0.15);
        return t0 < 60000.0;
    }
    const float lowRoot = y * y + 4.0 * a * low;
    const bool through = y < 0.0 && lowRoot > 0.0;                                                     // it comes out at the bottom
    const float down = through ? 2.0 * low / (y - sqrt(lowRoot)) : 0.0;
    if (high > 0.0) { t1 = min(through ? down : up, 26000.0); return true; }
    const float highRoot = y * y + 4.0 * a * high;
    if (y >= 0.0 || highRoot <= 0.0) return false;
    t0 = 2.0 * high / (y - sqrt(highRoot));
    t1 = min(through ? down : (-y + sqrt(highRoot)) / (2.0 * a), t0 + 26000.0);
    return t0 < 120000.0;
}
/** rgb: their light; a: how much of what is behind them comes through. `until`: what is there hides the rest. */
float4 clouds3d(float3 dir, float jitter, int steps, float until) {
    float t0, t1;
    if (SkyTop.w <= 0.0 || !cloudSpan(dir, t0, t1) || t0 >= until) return float4(0, 0, 0, 1);
    t1 = min(t1, until);
    const float3 sun = -SunDir.xyz;
    const float reach = t1 - t0, c = dot(dir, sun);
    #define HG(g) ((1.0 - (g) * (g)) / (4.0 * PI * pow(max(1.0 + (g) * (g) - 2.0 * (g) * c, 1e-3), 1.5)))
    const float phase = lerp(HG(-0.25), HG(0.72), 0.6), wide = 0.0796;
    const float3 lamp = SunColor.rgb * 0.42 * PI, above = SkyTop.rgb, below = SkyBottom.rgb * 0.55;
    float3 light = 0.0;
    float through = 1.0, far = 0.0, weight = 0.0;
    // long steps through clear air, short ones in a cloud; both grow with the distance, as what is far is small in the picture
    const float finer = min(32.0 / steps, 1.8), most = 0.055 * finer;
    float t = t0;
    bool cloudy = false;
    int empty_ = 0, deep = 0;
    float edge = 0.0;                                                            // as far as the long step had come that met this cloud
    { const float first = clamp(t0 * most, 24.0 * finer, 1100.0 * finer); t += first * jitter; }
    [loop] for (int k = 0; k < max(steps * 5, 90) && t < t1; k++) {
        const float big_ = clamp(t * most, 24.0 * finer, 1100.0 * finer);
        // the skin of a cloud in short steps: one long one more or less there is what made its edge grainy
        const float dt = max(big_ * 0.27, min(reach / (steps * 2.0), min(60.0, t * 0.02 + 6.0))) * lerp(0.45, 1.0, saturate(deep / 5.0));
        const float3 p = float3(CamPos.x, 0.0, CamPos.z) + dir * t;
        const float high = CamPos.y + dir.y * t + (1.0 - dir.y * dir.y) * t * t / 12720000.0, h = (high - LOW) / (HIGH - LOW);
        if (!cloudy) {
            if (cloudAt(float3(p.x, high, p.z), h, -1.0) <= 0.0) { t += big_; continue; }
            cloudy = true; empty_ = 0; deep = 0; edge = t;
            t = max(t0, t - big_ * (1.0 - 0.27 * jitter));                       // its edge lies behind: back to the last place that was clear
            continue;
        }
        const float d = cloudAt(float3(p.x, high, p.z), h, saturate(1.9 - dt / 190.0) * saturate(1.6 - t / 45000.0));
        if (d <= 0.002) { if (++empty_ > 5 && t > edge) cloudy = false; t += dt; continue; }
        empty_ = 0; deep++;
        // towards the sun: how much cloud lies in between
        float depth = 0.0, go = 60.0, at = 0.0;
        [unroll] for (int j = 0; j < 5; j++) {
            at += go;
            const float3 q = float3(p.x, high, p.z) + sun * at;
            depth += cloudAt(q, (q.y - LOW) / (HIGH - LOW), j == 0 && Air.z > 20.0 ? 0.5 * saturate(1.6 - t / 12000.0) - 0.001 : -1.0) * go * (j == 0 ? 1.8 : 1.0);       // the nearest with its small shapes: they throw shadows on each other
            go *= 1.75;
        }
        depth *= 0.026;
        const float powder = 1.0 - 0.45 * exp(-d * 7.0);
        const float3 s = lamp * (exp(-depth) * phase + exp(-depth * 0.32) * 0.60 * lerp(wide, phase, 0.3) + exp(-depth * 0.1) * 0.34 * wide) * powder * 5.4 + lerp(below, above, 0.25 + 0.75 * h) * (0.42 + 0.55 * h);
        const float keep = exp(-d * 0.034 * dt);
        light += s * through * (1.0 - keep);
        far += t * through * (1.0 - keep); weight += through * (1.0 - keep);
        through *= keep;
        if (through < 0.02) { through = 0.0; break; }
        t += dt;
    }
    // the air in front of them; the higher one is, the less there is of it
    const float dist = weight > 1e-4 ? far / weight : 0.0, seen = exp(-dist / (30000.0 + max(CamPos.y, 0.0) * 8.0));
    const float gone = 1.0 - (1.0 - through) * seen;
    return float4(light * seen, gone);
}
/** The clouds in front of what stands behind or below them, for a camera among or above them and for things that are higher than they. T0 depth */
float4 cloudsOverPs(Full i) : SV_Target {
    const float d = T0.SampleLevel(Point, i.uv, 0).r;
    if (d <= 0.0) return 0.0;                                                    // the sky has them already
    const float3 way = worldAt(i.uv, d) - CamPos.xyz;
    const float r = length(way);
    const float4 c = clouds3d(way / max(r, 1e-4), ign(i.pos.xy, Look.w), (int)Air.z, r);
    return float4(c.rgb, 1.0 - c.a);
}
float4 skyPs(Full i) : SV_Target {
    const float3 dir = normalize(worldAt(i.uv, 0.5) - CamPos.xyz);
    if (Air.x > 1.5) return float4(Photo.SampleLevel(Repeat, skyUv(skyWay(CamPos.xyz, dir)), 0).rgb * Air.z, 0.0);
    float3 l = skyColor(dir, true);
    if (Air.x > 0.5) {
        if (Air.w > 0.0 && dir.y > 0.0) {                                       // stars, one in some cells of a grid around the earth
            const float3 g = dir * 190.0, q = floor(g);
            const float r = hash13(q);
            if (r > 0.986) { const float3 at = q + 0.5 + (float3(hash13(q + 3.1), hash13(q + 5.7), hash13(q + 9.2)) - 0.5) * 0.5; l += Air.w * saturate(1.0 - length(g - at) * 3.2) * (r - 0.986) * 70.0 * lerp(float3(1.0, 0.8, 0.62), float3(0.72, 0.84, 1.0), hash13(q + 1.3)); }
        }
        const float4 c = clouds3d(dir, ign(i.pos.xy, Look.w), (int)Air.z, 1e9);
        l = l * c.a + c.rgb;
    }
    return float4(l, 0.0);
}

// ---- light from the surroundings: the sky as a cube, blurred for rough surfaces; A.x face, A.y roughness, A.z size of the source
float3 faceDir(float2 uv, int face) {
    const float2 p = uv * 2.0 - 1.0;
    if (face == 0) return normalize(float3(1.0, -p.y, -p.x));
    if (face == 1) return normalize(float3(-1.0, -p.y, p.x));
    if (face == 2) return normalize(float3(p.x, 1.0, p.y));
    if (face == 3) return normalize(float3(p.x, -1.0, -p.y));
    if (face == 4) return normalize(float3(p.x, -p.y, 1.0));
    return normalize(float3(-p.x, -p.y, -1.0));
}
float2 hammersley(uint i, uint n) { return float2((float)i / n, reversebits(i) * 2.3283064365386963e-10); }
void frameOf(float3 n, out float3 t, out float3 b) { t = normalize(cross(abs(n.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0), n)); b = cross(n, t); }

float4 envSkyPs(Full i) : SV_Target {
    const float3 dir = faceDir(i.uv, (int)A.x);
    if (Air.x > 1.5) {
        float3 p = Photo.SampleLevel(Repeat, skyUv(dir), A.w).rgb * Air.z;
        // the sun is a light of its own: here it must not shine once more
        const float most = A.y * Air.z;
        if (most > 0.0 && dot(dir, -SunDir.xyz) > 0.99) p *= min(1.0, most / max(luma(p), 1e-4));
        return float4(min(p, 200.0), 1.0);
    }
    float3 l = skyColor(dir, false);
    if (Air.x > 0.5) { const float4 c = clouds3d(dir, 0.5, 14, 1e9); l = l * c.a + c.rgb; }
    return float4(min(l, 60.0), 1.0);
}
/** The surroundings of the camera before they are blurred: a says no longer how far, but whether anything is there. */
float4 aroundPackPs(Full i) : SV_Target { const float4 c = Cube.SampleLevel(Clamp, faceDir(i.uv, (int)A.x), 0); return float4(c.rgb, c.a > 0.0 ? 1.0 : 0.0); }
float4 envSpecularPs(Full i) : SV_Target {
    const float3 n = faceDir(i.uv, (int)A.x);
    if (A.y <= 0.0) return Cube.SampleLevel(Clamp, n, 0);
    float3 t, b;
    frameOf(n, t, b);
    const float a = A.y * A.y;
    float4 sum = 0.0;
    float weight = 0.0;
    [loop] for (uint k = 0; k < 64; k++) {
        const float2 u = hammersley(k, 64);
        const float c = sqrt((1.0 - u.y) / (1.0 + (a * a - 1.0) * u.y)), s = sqrt(1.0 - c * c), phi = u.x * 2.0 * PI;
        const float3 h = t * (cos(phi) * s) + b * (sin(phi) * s) + n * c;
        const float3 l = reflect(-n, h);
        const float w = dot(n, l);
        if (w <= 0.0) continue;
        const float d = (c * a * a - c) * c + 1.0, pdf = a * a / (PI * d * d) * 0.25;
        const float mip = 0.5 * log2(6.0 * A.z * A.z / (4.0 * PI * 64.0 * max(pdf, 1e-4)));
        sum += Cube.SampleLevel(Clamp, l, max(mip, 0.0)) * w;
        weight += w;
    }
    return sum / max(weight, 1e-3);
}
float4 envDiffusePs(Full i) : SV_Target {
    const float3 n = faceDir(i.uv, (int)A.x);
    float3 t, b;
    frameOf(n, t, b);
    float3 sum = 0.0;
    [loop] for (uint k = 0; k < 64; k++) {
        const float2 u = hammersley(k, 64);
        const float s = sqrt(u.y), phi = u.x * 2.0 * PI;
        float3 l = t * (cos(phi) * s) + b * (sin(phi) * s) + n * sqrt(1.0 - u.y);
        sum += Cube.SampleLevel(Clamp, l, 3.0).rgb;
    }
    sum /= 64.0;
    return float4(sum, 1.0);
}
float4 cubeDownPs(Full i) : SV_Target { return Cube.SampleLevel(Clamp, faceDir(i.uv, (int)A.x), 0); }

// ---- ambient occlusion: how high the horizon is around a point (T0 depth, T1 normals)
float3 viewAt(float2 uv) {
    const float z = distanceOf(T0.SampleLevel(Point, uv, 0).r);
    return float3((toNdc(uv) - Proj.zw) / Proj.xy * z, z);
}
float4 aoPs(Full i) : SV_Target {
    i.uv = pixelAt(i.uv);
    const float d = T0.SampleLevel(Point, i.uv, 0).r;
    if (d <= 0.0) return 1.0;
    float3 p = viewAt(i.uv);
    p *= 0.999;
    const float3 wn = T1.SampleLevel(Point, i.uv, 0).xyz;
    const float3 n = normalize(float3(dot(View[0].xyz, wn), dot(View[1].xyz, wn), -dot(View[2].xyz, wn)));
    const float3 v = -normalize(p);
    const float radius = A.x, noise = ign(i.pos.xy, Look.w), noise2 = ign(i.pos.xy + 37.0, Look.w);
    const float px = clamp(radius * Proj.y / p.z * 0.5, 0.004, 0.16);                   // in heights of the picture
    const int slices = (int)A.z, steps = (int)A.w;
    float sum = 0.0;
    [loop] for (int k = 0; k < slices; k++) {
        const float phi = PI * (k + noise) / slices;
        const float2 dir = float2(cos(phi), sin(phi));
        const float3 d3 = float3(dir, 0.0);
        const float3 ortho = d3 - dot(d3, v) * v, axis = normalize(cross(ortho, v));
        const float3 pn = n - axis * dot(n, axis);
        const float len = max(length(pn), 1e-4);
        const float gamma = (dot(ortho, pn) < 0.0 ? -1.0 : 1.0) * acos(clamp(dot(pn, v) / len, -1.0, 1.0));
        float2 h = float2(cos(gamma + PI * 0.5), cos(gamma - PI * 0.5));
        [loop] for (int j = 0; j < steps; j++) {
            float t = (j + noise2) / steps;
            t = t * t + 0.004;
            const float2 o = float2(dir.x * Screen.y * Screen.z, -dir.y) * t * px;
            const float3 a = viewAt(i.uv + o) - p, b = viewAt(i.uv - o) - p;
            const float la = length(a), lb = length(b);
            const float fa = saturate(1.0 - la * la / (radius * radius)), fb = saturate(1.0 - lb * lb / (radius * radius));
            h.x = max(h.x, lerp(h.x, dot(a, v) / max(la, 1e-4), fa));
            h.y = max(h.y, lerp(h.y, dot(b, v) / max(lb, 1e-4), fb));
        }
        const float h1 = -acos(clamp(h.y, -1.0, 1.0)), h2 = acos(clamp(h.x, -1.0, 1.0));
        const float a1 = gamma + max(h1 - gamma, -PI * 0.5), a2 = gamma + min(h2 - gamma, PI * 0.5);
        const float cn = cos(gamma), sn = sin(gamma);
        sum += len * 0.25 * ((cn + 2.0 * a1 * sn - cos(2.0 * a1 - gamma)) + (cn + 2.0 * a2 * sn - cos(2.0 * a2 - gamma)));
    }
    return pow(saturate(sum / slices), A.y);
}
/** Smooths without crossing edges in the depth. T0 depth, T1 the noisy picture; A.xy step, A.z how much depth matters. */
float4 edgeBlurPs(Full i) : SV_Target {
    const float z = distanceOf(T0.SampleLevel(Point, i.uv, 0).r);
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) {
        const float2 uv = i.uv + float2(x, y) * A.xy;
        const float d = distanceOf(T0.SampleLevel(Point, uv, 0).r);
        const float w = exp(-abs(d - z) / (z * A.z + 0.001)) * (1.0 - 0.09 * (x * x + y * y));
        sum += T1.SampleLevel(Point, uv, 0) * w;
        weight += w;
    }
    return sum / max(weight, 1e-4);
}

/** Is there something small between this point and the sun? T0 depth, T1 normals; A.x how far to look (m), A.y steps. */
float contactPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0) return 1.0;
    const float3 w = worldAt(i.uv, d0), n = T1.SampleLevel(Point, i.uv, 0).xyz, sun = -SunDir.xyz;
    if (dot(n, sun) <= 0.0) return 1.0;
    const float z0 = distanceOf(d0), reach = A.x * clamp(z0 * 0.12, 0.4, 3.0);
    const float3 from = w + n * (0.004 + z0 * 0.0012);
    const int steps = (int)A.y;
    const float r = ign(i.pos.xy + 23.0, Look.w);
    float shade = 0.0;
    [loop] for (int k = 0; k < steps; k++) {
        const float f = (k + r) / steps, go = f * f * reach + 0.002 * z0;
        const float4 c = mul(ViewProj, float4(from + sun * go, 1.0));
        const float2 uv = toUv(c.xy / c.w);
        if (c.w < CamPos.w * 1.5 || any(uv < 0.0) || any(uv > 1.0)) break;
        const float gap = c.w - distanceOf(T0.SampleLevel(Point, uv, 0).r);
        // in front of the ray, but not so far that it is another thing in the foreground
        if (gap > 0.0015 * z0 + go * 0.02 && gap < 0.05 + 0.6 * go) { shade = 1.0 - f * f; break; }
    }
    return 1.0 - shade * smoothstep(60.0, 40.0, z0) * saturate(dot(n, sun) * 6.0);
}

// ---- reflections of what is on the screen: T0 depth, T1 normals and roughness, T2 the last picture
/** A rough surface: a slightly different mirror in every pixel and frame, averaged over time. */
float3 mirrorNormal(float4 nr, float2 px) {
    float3 n = normalize(nr.xyz);
    if (nr.w <= 0.08) return n;
    const float r1 = ign(px, Look.w), r2 = chance(px, Look.w, 40).x;
    float3 t, b;
    frameOf(n, t, b);
    const float a = nr.w * nr.w, u = r2 * 0.75, c = sqrt((1.0 - u) / (1.0 + (a * a - 1.0) * u)), s = sqrt(1.0 - c * c), phi = r1 * 2.0 * PI;
    return normalize(t * (cos(phi) * s) + b * (sin(phi) * s) + n * c);
}
float4 reflectPs(Full i) : SV_Target {
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    const float4 nr = T1.SampleLevel(Point, i.uv, 0);
    const float fadeRough = 1.0 - smoothstep(0.35 + More.w, 0.65 + More.w, nr.w);
    if (d0 <= 0.0 || fadeRough <= 0.0) return 0.0;
    const float3 w = worldAt(i.uv, d0), V = normalize(CamPos.xyz - w);
    const float r1 = ign(i.pos.xy, Look.w);
#ifndef WITH_RAYS
    [branch] if (FlatOn.x > 0.5 && dot(nr.xyz, Flat.xyz) > 0.8 && abs(dot(float4(w, 1.0), Flat)) < 0.03 + distanceOf(d0) * 0.001) {
        // a flat mirror: the scene was drawn once more from behind it. Its bumps shift what is seen, and a rough one takes from a wider place
        const float4 c = mul(FlatViewProj, float4(w, 1.0));
        const float3 off = nr.xyz - Flat.xyz * dot(nr.xyz, Flat.xyz);
        const float4 far = mul(FlatViewProj, float4(w + Flat.xyz * 0.01 + off * 2.0, 1.0));
        float2 uv = toUv(c.xy / c.w);
        uv += clamp((toUv(far.xy / far.w) - uv) * 0.9, -0.12, 0.12);
        const float wide = nr.w * nr.w * 0.16;
        float4 sum = 0.0;
        [loop] for (int k = 0; k < 10; k++) {
            const float a = r1 * 6.2831853 + k * 2.39996, q = sqrt((k + 0.5) / 10.0) * wide;
            const float4 v = T3.SampleLevel(Clamp, uv + float2(cos(a), sin(a) * 1.6) * q, 0);
            sum += float4(min(v.rgb, 24.0), 1.0) * (v.a > 0.0 ? 1.0 : 0.0);
        }
        if (sum.w > 0.0) return float4(sum.rgb / sum.w, sum.w / 10.0 * fadeRough);
        return 0.0;
    }
#endif
    const float3 n = mirrorNormal(nr, i.pos.xy);
    const float3 dir = reflect(-V, n);
    if (dot(dir, nr.xyz) <= 0.0) return 0.0;
    const float dist0 = distanceOf(d0);
    const float3 start = w + nr.xyz * dist0 * 0.002;
    const float reach = 30.0;
    const float4 c0 = mul(ViewProj, float4(start, 1.0));
    float len = reach;
    const float4 dc = mul(ViewProj, float4(dir, 0.0));
    if (dc.w < 0.0) len = min(len, (c0.w - CamPos.w * 1.5) / -dc.w);
    const float4 c1 = c0 + dc * len;
    // equal steps on the screen
    const float3 s0 = float3(toUv(c0.xy / c0.w), 1.0 / c0.w), s1 = float3(toUv(c1.xy / c1.w), 1.0 / c1.w);
    float2 span = s1.xy - s0.xy;
    float cut = 1.0;
    if (span.x > 0.0) cut = min(cut, (1.0 - s0.x) / span.x); else if (span.x < 0.0) cut = min(cut, -s0.x / span.x);
    if (span.y > 0.0) cut = min(cut, (1.0 - s0.y) / span.y); else if (span.y < 0.0) cut = min(cut, -s0.y / span.y);
    const float3 e = lerp(s0, s1, saturate(cut));
    const int steps = (int)A.x;
    float before = 0.0;
    float t = 0.0;
    [loop] for (int k = 1; k <= steps; k++) {
        const float f = (k - 1.0 + r1) / steps;
        t = f * f * 0.6 + f * 0.4;
        const float3 q = lerp(s0, e, t);
        const float ray = 1.0 / q.z, scene = distanceOf(T0.SampleLevel(Point, q.xy, 0).r);
        if (ray > scene * 1.0005) {
            float lo = before, hi = t;
            [unroll] for (int j = 0; j < 5; j++) {
                const float mid = (lo + hi) * 0.5;
                const float3 m = lerp(s0, e, mid);
                if (1.0 / m.z > distanceOf(T0.SampleLevel(Point, m.xy, 0).r)) hi = mid; else lo = mid;
            }
            const float3 m = lerp(s0, e, hi);
            const float ds = T0.SampleLevel(Point, m.xy, 0).r, hit = distanceOf(ds), gap = 1.0 / m.z - hit;
            const float3 hn = T1.SampleLevel(Point, m.xy, 0).xyz;
            if (gap < 0.12 + hit * 0.02 && ds > 0.0 && dot(hn, dir) < 0.05) {
                const float4 old = mul(PrevViewProj, float4(worldAt(m.xy, ds), 1.0));
                const float2 uv = toUv(old.xy / old.w);
                const float2 edge = smoothstep(0.0, 0.07, m.xy) * smoothstep(0.0, 0.07, 1.0 - m.xy);
                if (any(uv < 0.0) || any(uv > 1.0)) return 0.0;
                const float3 c = min(T2.SampleLevel(Clamp, uv, 0).rgb, 24.0);
                return float4(c, edge.x * edge.y * fadeRough * smoothstep(1.0, 0.75, t));
            }
            before = t;
            continue;
        }
        before = t;
    }
    return 0.0;
}

/** Smooths the reflections of rough surfaces, the more the rougher. T0 depth, T1 normals and roughness, T2 the reflections; A.xy one pixel, A.z how far. */
float4 mirrorSmooth(Full i) {
    const float4 here = T2.SampleLevel(Point, i.uv, 0), nr = T1.SampleLevel(Point, i.uv, 0);
    const float d0 = T0.SampleLevel(Point, i.uv, 0).r;
    if (d0 <= 0.0 || nr.w <= 0.08 || here.a <= 0.0) return here;
    const float z = distanceOf(d0), step = A.z * smoothstep(0.08, 0.4, nr.w);
    const float3 n = nr.xyz, p = worldAt(i.uv, d0);
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) {
        const float2 uv = i.uv + float2(x, y) * A.xy * step;
        const float d = T0.SampleLevel(Point, uv, 0).r;
        if (d <= 0.0) continue;
        const float4 q = T1.SampleLevel(Point, uv, 0), c = T2.SampleLevel(Point, uv, 0);
        const float plane = abs(dot(worldAt(uv, d) - p, n)) / (0.004 * z + 0.01);
        // a single bright ray does not count for all
        const float w = exp(-0.22 * (x * x + y * y) - plane - 12.0 * abs(q.w - nr.w)) * pow(saturate(dot(q.xyz, n)), 32.0) / (1.0 + luma(c.rgb));
        sum += c * w;
        weight += w;
    }
    return weight > 1e-5 ? sum / weight : here;
}
/** ... and over time: a ray that finds something in one picture and nothing in the next would flicker, most of all in curved metal. T3 motion, T7 the result of the last picture; A.w how much of it stays. */
float4 mirrorCalmPs(Full i) : SV_Target {
    const float4 now = mirrorSmooth(i);
    if (A.w <= 0.0) return now;
    const float2 uv = i.uv - T3.SampleLevel(Point, i.uv, 0).xy;
    if (any(uv < 0.0) || any(uv > 1.0) || T0.SampleLevel(Point, i.uv, 0).r <= 0.0) return now;
    // nothing is kept that does not lie near by in this picture
    float4 lo = now, hi = now;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
        const float4 q = T2.SampleLevel(Point, i.uv + float2(x, y) * A.xy * 1.5, 0);
        lo = min(lo, q); hi = max(hi, q);
    }
    const float4 last = clamp(T7.SampleLevel(Clamp, uv, 0), lo, hi);
    // what is bright counts less: single sparks do not stay for long
    const float a = A.w / (1.0 + luma(last.rgb)), b = (1.0 - A.w) / (1.0 + luma(now.rgb));
    return (last * a + now * b) / (a + b);
}

// ---- glass and liquids as the sun sees them (tint.hlsl)
/** Makes the drops one body: T0 what they swallow (as a logarithm), a how thick; A.xy the way, A.z how wide in points. */
float4 tintBlurPs(Full i) : SV_Target {
    float4 sum = 0.0;
    float all = 0.0;
    [loop] for (int k = -6; k <= 6; k++) { const float w = exp(-k * k / 12.0); sum += T0.SampleLevel(Clamp, i.uv + A.xy * (k * A.z / 6.0), 0) * w; all += w; }
    return sum / all;
}
/** T0: glass, T1: liquids made smooth, T2: how high. A.x one step for the slope, in uv; A.y the same in metres; A.z 1: glass alone, and how rough it is; A.w 1: there are liquids; B.x: how high is 1 in the depth. */
float4 sunTintPs(Full i) : SV_Target {
    const float d = T2.SampleLevel(Point, i.uv, 0).r;
    if (d <= 0.0) return float4(1, 1, 1, A.z > 0.5 ? 0.0 : 1000.0);
    const float4 g = T0.SampleLevel(Point, i.uv, 0);
    float3 t = exp(-g.rgb);
    if (A.z > 0.5) return float4(min(t, 4.0), saturate(g.a * 0.5));             // both sides were counted
    if (A.w > 0.5) {
        const float4 m = T1.SampleLevel(Clamp, i.uv, 0);
        const float2 x = float2(A.x, 0), y = float2(0, A.x);
        const float l = T1.SampleLevel(Clamp, i.uv - x, 0).a, r = T1.SampleLevel(Clamp, i.uv + x, 0).a, u = T1.SampleLevel(Clamp, i.uv - y, 0).a, o = T1.SampleLevel(Clamp, i.uv + y, 0).a;
        const float across = (T1.SampleLevel(Clamp, i.uv + x + y, 0).a + T1.SampleLevel(Clamp, i.uv - x - y, 0).a - T1.SampleLevel(Clamp, i.uv + x - y, 0).a - T1.SampleLevel(Clamp, i.uv - x + y, 0).a) * 0.25;
        // every hump is a lens, every hollow spreads the light: how dense it arrives below follows from how the way through it is bent
        const float3 h = float3(l + r - 2.0 * m.a, across, u + o - 2.0 * m.a) / (A.y * A.y) * (0.25 * clamp(m.a, 0.1, 1.5) * 1.6);
        const float det = (1.0 + h.x) * (1.0 + h.z) - h.y * h.y;
        const float gathers = clamp(1.0 / sqrt(det * det + 0.09), 0.25, 3.0) * 1.04;
        t *= exp(-m.rgb) * lerp(1.0, gathers, smoothstep(0.01, 0.08, m.a));
    }
    return float4(min(t, 4.0), (d - 0.5) * B.x);
}

// ---- haze lit by the sun, with shafts of light: T0 depth, SunShadow; A.x steps, A.y reach
Texture2DArray SunTint : PASS(6);
#include "tint.hlsl"
float sunAt(float3 w, float dist) {
    const int count = (int)Counts.z;
    if (count == 0) return 1.0;
    int c = 0;
    while (c < count && dist > CascadeEnd[c]) c++;
    if (c >= count) return 1.0;
    const float4 p = mul(Cascade[c], float4(w, 1.0));
    return SunShadow.SampleCmpLevelZero(Shadow, float3(toUv(p.xy), c), p.z + 0.0005);
}
/** What the air shows of the light around it, where Afterglow knows it: bright by a window, dark in a room without one. B.x 1 when it does, T2 what it knows. */
float3 airShows(Texture2D falls, float3 w, float2 px, int k, float3 around) {
    if (B.x < 0.5) return around;
    Gap = E.xy;
    const float4 a = airAt(falls, C, D, w, dice(int2(px), fmod(Look.w, 4096.0), k) - 0.5);
    return a.a > 0.5 ? a.rgb * (0.36 * B.y) : around * 0.5;
}
float4 hazePs(Full i) : SV_Target {
    const float d = T0.SampleLevel(Point, i.uv, 0).r;
    const float3 end = worldAt(i.uv, max(d, 1e-5)), ray = end - CamPos.xyz;
    const float full = length(ray), len = min(full, A.y);
    const float3 dir = ray / max(full, 1e-4);
    const int steps = (int)A.x;
    const float dt = len / steps, jitter = ign(i.pos.xy, Look.w);
    const float c = dot(dir, -SunDir.xyz), g = 0.62;
    const float phase = (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * c, 1e-3), 1.5)) + 0.03;
    const float3 around = lerp(SkyBottom.rgb, SkyTop.rgb, 0.35) * 0.32 * Ambient.rgb * SkyBottom.w;
    const uint lamps = min((uint)Counts.x, (uint)A.z);
    float3 light = 0.0;
    float through = 1.0, seed = ign(i.pos.yx + 91.0, Look.w);
    [loop] for (int k = 0; k < steps; k++) {
        const float s = (k + jitter) * dt;
        const float3 w = CamPos.xyz + dir * s;
        const float dens = Fog2.y * exp(-max(w.y - Fog2.w, 0.0) * Fog2.z);
        const float keep = exp(-dens * dt);
        float3 l = SunColor.rgb * sunTintAir(SunTint, w) * sunAt(w, s) * phase + airShows(T2, w, i.pos.xy, k, around);
        // lamps: one for a step, chosen by how much it gives here; its shadow map says whether it arrives
        float sum = 0.0;
        int found = -1;
        float3 give = 0.0;
        [loop] for (uint j = 0; j < lamps; j++) {
            const HazeLight a = HazeLights[j];
            const float3 v = a.pos.xyz - w;
            const float r = length(v), x = r / a.pos.w;
            if (x >= 1.0) continue;
            float g2 = 1.0 - x * x * x * x;
            g2 = g2 * g2 / (r * r * 0.25 + (a.dir.w < -0.5 ? a.cone.x : 0.6)) / PI;
            if (a.dir.w > 0.5) g2 *= smoothstep(a.cone.y, a.cone.x, dot(-v / max(r, 1e-4), a.dir.xyz));
            const float y = luma(a.color.rgb) * g2;
            if (y <= 1e-6) continue;
            sum += y;
            seed = frac(seed * 7.31 + 0.6180340);
            if (seed * sum <= y) { found = (int)j; give = a.color.rgb * g2 / y; }
        }
        if (found >= 0) {
            const HazeLight a = HazeLights[found];
            float arrives = 1.0;
            if (a.cone.z >= 0.0) {
                int map = (int)a.cone.z;
                const float3 d = a.pos.xyz - w, m = abs(d);
                if (a.dir.w < 0.5) map += m.x > m.y && m.x > m.z ? (d.x < 0.0 ? 0 : 1) : m.y > m.z ? (d.y < 0.0 ? 2 : 3) : (d.z < 0.0 ? 4 : 5);
                const float4 p = mul(HazeMatrix[map], float4(w, 1.0));
                if (p.w > 0.0) arrives = SpotShadow2.SampleCmpLevelZero(Shadow, float3(toUv(p.xy / p.w), map), p.z / p.w + 0.001);
            }
            l += give * sum * arrives;
        }
        light += l * through * (1.0 - keep);
        through *= keep;
    }
    return float4(light, through);
}
/** Puts the haze (T1, half size) over the picture. T0 depth, T2 depth in half size is not kept: the four nearest pixels are weighed by depth. */
float4 hazeOverPs(Full i) : SV_Target {
    const float z = distanceOf(T0.SampleLevel(Point, i.uv, 0).r);
    const float2 texel = A.xy, base = floor(i.uv / texel - 0.5) * texel + texel * 0.5;
    float4 sum = 0.0;
    float weight = 0.0;
    [unroll] for (int k = 0; k < 4; k++) {
        const float2 uv = base + float2(k & 1, k >> 1) * texel, f = 1.0 - abs(i.uv - uv) / texel;
        const float zz = distanceOf(T0.SampleLevel(Point, uv, 0).r);
        const float w = (f.x * f.y + 0.02) / (abs(min(zz, 400.0) - min(z, 400.0)) + 0.05);
        sum += T1.SampleLevel(Point, uv, 0) * w;
        weight += w;
    }
    sum /= weight;
    const float d = T0.SampleLevel(Point, i.uv, 0).r;
    if (A.w > 0.0 && d > 0.0) {
        // what lies beyond the lit part: kilometres of air, as one piece. It takes the colour of the sky low over the horizon, more of it towards the sun
        const float3 ray = worldAt(i.uv, d) - CamPos.xyz;
        const float all = length(ray), rest = all - A.w;
        if (rest > 0.0) {
            const float3 dir = ray / all;
            const float y = max(CamPos.y + dir.y * A.w - Fog2.w, 0.0), x = Fog2.z * dir.y * rest;
            const float keep = exp(-min(Fog2.y * exp(-y * Fog2.z) * rest * (abs(x) < 1e-3 ? 1.0 : (1.0 - exp(-max(x, -40.0))) / x), 60.0));
            const float3 low = Air.x > 0.5 && Air.x < 1.5 ? Fog.rgb : SkyBottom.rgb;                // at the horizon the sky is paler than a little above it
            const float3 air = lerp(low, luma(low) * float3(1.03, 1.0, 0.96), 0.5) * 1.15 * (1.0 + 0.7 * pow(saturate(dot(dir, -SunDir.xyz)), 8.0));
            sum.rgb += air * sum.a * (1.0 - keep);
            sum.a *= keep;
        }
    }
    return float4(sum.rgb, 1.0 - sum.a);                            // drawn over the picture: light + picture × what gets through
}

// ---- temporal anti-aliasing and upscaling: every frame shows other points of the scene, together they are a finer picture.
// T0 this frame (alpha: how much of it is see-through), T1 the picture so far (alpha: how sure it is), T2 motion, T3 depth, T7 what was seen in the last frame
float3 yco(float3 c) { return float3(dot(c, float3(0.25, 0.5, 0.25)), dot(c, float3(0.5, 0.0, -0.5)), dot(c, float3(-0.25, 0.5, -0.25))); }
float3 rgb(float3 c) { return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
float3 squeeze(float3 c) { return c / (1.0 + luma(c)); }
float3 unsqueeze(float3 c) { return c / max(1.0 - luma(c), 1e-3); }
float3 history(float2 uv) {
    // Catmull-Rom in five samples: keeps the picture sharp
    const float2 p = uv * B.xy, c = floor(p - 0.5) + 0.5, f = p - c;
    const float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    const float2 w12 = w1 + w2, t0 = (c - 1.0) * B.zw, t3 = (c + 2.0) * B.zw, t12 = (c + w2 / w12) * B.zw;
    float4 r = float4(T1.SampleLevel(Clamp, float2(t12.x, t0.y), 0).rgb, 1.0) * (w12.x * w0.y);
    r += float4(T1.SampleLevel(Clamp, float2(t0.x, t12.y), 0).rgb, 1.0) * (w0.x * w12.y);
    r += float4(T1.SampleLevel(Clamp, float2(t12.x, t12.y), 0).rgb, 1.0) * (w12.x * w12.y);
    r += float4(T1.SampleLevel(Clamp, float2(t3.x, t12.y), 0).rgb, 1.0) * (w3.x * w12.y);
    r += float4(T1.SampleLevel(Clamp, float2(t12.x, t3.y), 0).rgb, 1.0) * (w12.x * w3.y);
    return max(r.rgb / r.a, 0.0);
}
struct Smooth { float4 color : SV_Target0; float4 seen : SV_Target1; };           // seen: distance, how fast it moved on the screen, how long a thin line is still believed in, how bright it is around
static const float SURE = 32.0;             // frames that a pixel can remember
static const float SKY = 50000.0;
// Grade, Glass: how much sunlight arrives now and in the last frame, if C.y. C.x: the scene is drawn without shaking it
// A.x there is a last picture; A.y pixels of the result for one of the scene, along a side; A.zw how far the scene was moved in this frame, in its pixels; B size of the result
Smooth taaPs(Full i) {
    Smooth o;
    const float2 spot = i.uv * Screen.xy + A.zw;                    // where this point lies in the picture of this frame
    const int2 px = int2(floor(spot));
    float3 m1 = 0.0, m2 = 0.0, now = 0.0, fine = 0.0, lo = 1e9, hi = -1e9;
    float light[9];
    const float narrow = 2.9 * lerp(1.0, A.y * A.y, 0.75);          // the larger the picture, the smaller the spot that a point of the scene speaks for
    float total = 0.0, exact = 0.0, near = 0.0, glass = 0.0, best = -1.0;
    int2 at = px;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
        const int2 q = clamp(px + int2(x, y), 0, int2(Screen.xy) - 1);
        const float4 s = T0.Load(int3(q, 0));
        const float3 c = yco(squeeze(max(s.rgb, 0.0)));
        const float2 d = float2(px + int2(x, y)) + 0.5 - spot;
        const float w = exp(-2.9 * dot(d, d));                      // what lies nearer to this point says more about it
        const float e = exp(-narrow * dot(d, d));
        now += c * w; total += w; near = max(near, e);
        fine += c * e; exact += e;
        light[(y + 1) * 3 + x + 1] = c.x;
        glass += s.a * w;
        m1 += c; m2 += c * c;
        lo = min(lo, c); hi = max(hi, c);
        const float z = T3.Load(int3(q, 0)).r;
        if (z > best) { best = z; at = q; }                         // the nearest neighbour decides how the pixel moves: smooth edges
    }
    now /= total;
    fine /= max(exact, 1e-5);
    if (C.x > 0.5 && A.y > 0.99) { fine = now = yco(squeeze(max(T0.Load(int3(clamp(px, 0, int2(Screen.xy) - 1), 0)).rgb, 0.0))); near = 1.0; }          // the scene stood still: its points are those of the picture
    // how bright it is around, wide enough that a single glint does not count for much
    float round_ = m1.x / 9.0 * 0.36;
    [unroll] for (int r = 0; r < 8; r++) {
        const float2 to = float2(r == 0 || r == 3 || r == 5 ? -1.0 : r == 1 || r == 6 ? 0.0 : 1.0, r < 3 ? -1.0 : r < 5 ? 0.0 : 1.0) * 3.0;
        const float y = luma(max(T0.SampleLevel(Clamp, (float2(px) + 0.5 + to + sign(to) * 0.5) * Screen.zw, 0).rgb, 0.0));
        round_ += y / (1.0 + y) * 0.08;
    }
    glass = saturate(glass / total);
    // how the point moved, and how far from the camera it was
    const float2 atUv = (float2(at) + 0.5) * Screen.zw;
    // the sky only turns: a direction, no place
    const float4 was = mul(PrevViewProj, best > 0.0 ? float4(worldAt(atUv, best), 1.0) : float4(worldAt(spot * Screen.zw, 0.5) - CamPos.xyz, 0.0));
    float2 motion = T2.Load(int3(best > 0.0 ? at : clamp(px, 0, int2(Screen.xy) - 1), 0)).xy;
    const bool flies = best <= 0.0 && any(motion != 0.0);
    if (best <= 0.0 && !flies) motion = i.uv - toUv(was.xy / was.w);          // unless something flies there that has no depth
    if (dot(motion * B.xy, motion * B.xy) < 0.0009) motion = 0.0;               // what rounding makes of standing still
    const float2 uv = i.uv - motion;
    const float moved = length(motion * B.xy);
    o.seen = float4(best > 0.0 ? min(distanceOf(best), SKY) : SKY, flies ? moved + 1.5 : moved, 0.0, round_);       // it leaves nothing behind
    // a pixel of the scene that lies far from this one says little: early on it still has to do
    const float weight = max(near, 0.02);
    if (A.x < 0.5 || any(uv < 0.0) || any(uv > 1.0)) { o.color = float4(unsqueeze(max(rgb(now), 0.0)), weight / SURE); return o; }
    // did it lie behind something? then the picture so far shows that thing and is worth nothing here
    // it may also have come along with the camera, as the cockpit of an aircraft does: then it was as far away as it is now
    const float expected = best > 0.0 ? min(was.w, SKY) : SKY, along = min(o.seen.x, SKY);
    float differs = 1e9, speed = moved, wire = 0.0, dark = 1e9, bright = -1e9;
    [unroll] for (int k = 0; k < 5; k++) {
        const float2 beside = float2(k == 1 ? 1 : k == 2 ? -1 : 0, k == 3 ? 1 : k == 4 ? -1 : 0) * Screen.zw;
        const float4 d = T7.SampleLevel(Point, uv + beside, 0);
        differs = min(differs, min(abs(d.x - expected) / max(min(d.x, expected), 0.05), abs(d.x - along) / max(min(d.x, along), 0.05)));
        speed = max(speed, d.y);                                    // something that moved away counts as well
        dark = min(dark, d.w); bright = max(bright, d.w);
        if (k == 0) wire = d.z;
    }
    // thin things are hit in one frame and missed in the next: while nothing moves that means nothing
    const float hidden = smoothstep(0.08, 0.25, differs) * saturate(speed * 2.0 - 0.1);
    float sure = T1.SampleLevel(Clamp, uv, 0).a * SURE * (1.0 - hidden);
    wire *= 1.0 - hidden;
    // something beside this place moved on and this place did not go with it: what its edge has left here is not believed in
    sure = min(sure, lerp(SURE, 2.0, saturate(speed - moved - 0.5)));
    // colours that cannot be here are pulled to those around
    m1 /= 9.0; m2 /= 9.0;
    // a shadow or a light went over this place: all around it is brighter or darker than in the last frame, what was gathered is over
    // (among letters, switches and other small things of great contrast the mean itself goes up and down with the place that is looked at: that is no light)
    const float busy = sqrt(max(m2.x - m1.x * m1.x, 0.0)) / (m1.x + 0.04);
    const float other = max(max(round_ - bright, dark - round_), 0.0) / max(max(round_, bright), 0.08) / (1.0 + 4.0 * busy);
    const float changed = smoothstep(0.07, 0.20, other) * (1.0 - glass);
    sure *= 1.0 - 0.92 * changed;
    // a shadow that wanders over the ground: the rays know where the sun has come or gone since the last frame, and there nothing that was gathered is true any more
    float gone = 0.0;
    if (C.y > 0.5) {
        float turned = 0.0;
        [unroll] for (int g = 0; g < 5; g++) {
            const float2 on = i.uv + float2(g == 1 ? 1 : g == 2 ? -1 : 0, g == 3 ? 1 : g == 4 ? -1 : 0) * Screen.zw;
            turned += Grade.SampleLevel(Point, on, 0).x - Glass.SampleLevel(Point, on - motion, 0).x;
        }
        gone = smoothstep(0.10, 0.28, abs(turned) * 0.2);
        sure *= 1.0 - gone;
    }
    // letters printed on a clear sheet and panes are see-through as well, but nothing about them changes while the camera rests and the light stays: then they may be remembered like anything else
    glass *= 1.0 - 0.92 * (1.0 - saturate(speed * 0.5)) * (1.0 - smoothstep(0.02, 0.07, other));
    wire *= (1.0 - changed) * (1.0 - gone);
    const float still = 1.0 - saturate(speed * 0.5), slow = 1.0 - saturate(speed / 12.0), room = lerp(lerp(1.0 + 0.3 * slow, A.y > 1.01 ? 2.6 : 1.7, still), 0.7, glass);
    const float3 dev = sqrt(max(m2 - m1 * m1, 0.0)) * room, a = lerp(max(lo, m1 - dev), m1 - dev, still), b = lerp(min(hi, m1 + dev), m1 + dev, still), mid = (a + b) * 0.5, wide = max((b - a) * 0.5, 1e-4);
    const float3 old = yco(squeeze(history(uv))), off = old - mid, unit = abs(off / wide);
    const float far = max(unit.x, max(unit.y, unit.z));
    // the same without rays to ask: all nine points agree with each other, but not with what was gathered. The scene is not shaken here, so that is no thin thing that was missed: the light has changed
    if (C.x > 0.5) {
        const float apart = abs(old.x - m1.x), alike = (hi.x - lo.x) * 0.5 + 0.012;
        gone = max(gone, smoothstep(1.5, 3.0, apart / alike) * smoothstep(0.05, 0.14, apart / max(max(old.x, m1.x), 0.08)));
        sure *= 1.0 - gone;
    }
    // a line thinner than a pixel of the scene is hit in one frame and missed in the next. One that was seen is believed in until every place was looked at again
    float ridge = 0.0;
    [unroll] for (int j = 0; j < 4; j++) {
        const float p = light[j] - light[4], q = light[8 - j] - light[4];           // both sides of the middle, in four directions
        if (p * q > 0.0) ridge = max(ridge, min(abs(p), abs(q)) - abs(p - q) * 0.5);
    }
    wire = max(wire - 1.0 / 40.0, smoothstep(0.02, 0.06, ridge) * (1.0 - max(max(changed, hidden), gone))) * still * (1.0 - glass);
    o.seen.z = wire;
    // a glint on an edge, a step, a wet stone: gone in this frame, back in the next, while all around it stays as bright as it was. That is no change of the light
    const float calm = still * (1.0 - glass) * (1.0 - smoothstep(0.05, 0.15, other)) * smoothstep(3.0, 8.0, sure) * (1.0 - gone);
    const float trust = max(saturate(wire * 6.0), calm) * 0.98;
    const float3 kept = far > 1.0 ? lerp(mid + off / far, old, trust) : old;
    sure /= 1.0 + min(max(far - 1.0, 0.0), 4.0) * 0.35 * (1.0 - trust);             // the more it was pulled, the less it knows
    sure = min(sure, lerp(SURE, 9.0, saturate(moved * 0.06)) * (1.0 - glass * 0.85));
    sure = min(sure, C.z);                                                          // no more pictures than were asked for
    // nobody asked for smooth edges: what moves is shown as it is drawn now, without the soft trail of the frames before. Only what stands still may settle
    if (C.x > 0.5) sure = min(sure, lerp(SURE, 0.3, saturate(moved * 0.7 - 0.2)));
    // single points that light up and go out again count less while nothing moves
    now = lerp(now, fine, saturate(sure * 0.25));                                   // while little is known the wide spot, later the exact one
    const float change = abs(now.x - kept.x) / max(max(now.x, kept.x), 0.15);
    const float part = weight / (sure + weight) * lerp(1.0 - 0.6 * change * (1.0 - trust), 1.0, saturate(speed + glass));
    o.color = float4(unsqueeze(max(rgb(lerp(kept, now, part)), 0.0)), min(sure + weight, SURE) / SURE);
    return o;
}

// ---- smooth edges out of one picture, for those who want the scene drawn without shaking it. T0 picture; B: size of the result, one through it
float3 shown(int2 q) { return squeeze(max(T0.Load(int3(clamp(q, 0, int2(B.xy) - 1), 0)).rgb, 0.0) * Look.x); }
/** How bright the eye finds it. */
float bright(int2 q) { return sqrt(luma(shown(q))); }
float brightAt(float2 uv) { return sqrt(luma(squeeze(max(T0.SampleLevel(Clamp, uv, 0).rgb, 0.0) * Look.x))); }
float3 back(float3 c) { return unsqueeze(c) / max(Look.x, 1e-4); }

/** Fast: looks along the edge that goes through a pixel for its ends and takes the colour a bit further to the other side, the nearer an end the more. */
float4 edgeFastPs(Full i) : SV_Target {
    const int2 p = int2(i.pos.xy);
    const float4 own = T0.Load(int3(p, 0));
    const float m = bright(p), n = bright(p + int2(0, -1)), s = bright(p + int2(0, 1)), w = bright(p + int2(-1, 0)), e = bright(p + int2(1, 0));
    const float top = max(m, max(max(n, s), max(w, e))), low = min(m, min(min(n, s), min(w, e))), range = top - low;
    if (range < max(0.035, top * 0.11)) return own;
    const float nw = bright(p + int2(-1, -1)), ne = bright(p + int2(1, -1)), sw = bright(p + int2(-1, 1)), se = bright(p + int2(1, 1));
    const bool level = abs(nw + sw - 2.0 * w) + 2.0 * abs(n + s - 2.0 * m) + abs(ne + se - 2.0 * e) >= abs(nw + ne - 2.0 * n) + 2.0 * abs(w + e - 2.0 * m) + abs(sw + se - 2.0 * s);
    const float a = level ? n : w, b = level ? s : e, da = abs(a - m), db = abs(b - m), side = da >= db ? -1.0 : 1.0;
    const float2 across = (level ? float2(0, 1) : float2(1, 0)) * B.zw * side, along = (level ? float2(1, 0) : float2(0, 1)) * B.zw;
    const float middle = (m + (da >= db ? a : b)) * 0.5, enough = max(da, db) * 0.25;
    const float2 on = i.uv + across * 0.5;
    float2 far = 0.0, end = 0.0;                                    // how far the edge goes to both sides, and what is there
    [unroll] for (int g = 0; g < 2; g++) {
        float at = 0.0, d = 0.0;
        [loop] for (int k = 0; k < (int)A.z * 3 / 2; k++) {         // A.z: how far, 2 … 16
            at += k < 4 ? 1.0 : k < 8 ? 2.0 : 4.0;
            d = brightAt(on + along * at * (g ? 1.0 : -1.0)) - middle;
            if (abs(d) >= enough) break;
        }
        if (g) { far.y = at; end.y = d; } else { far.x = at; end.x = d; }
    }
    const bool left = far.x < far.y;
    const float near = left ? far.x : far.y, there = left ? end.x : end.y;
    const float shift = (there < 0.0) != (m - middle < 0.0) ? 0.5 - near / (far.x + far.y) : 0.0;
    // single points and corners have no long edge
    const float around = ((n + s + w + e) * 2.0 + nw + ne + sw + se) / 12.0, point_ = smoothstep(0.0, 1.0, saturate(abs(around - m) / range));
    return T0.SampleLevel(Clamp, i.uv + across * max(shift, point_ * point_ * 0.65), 0);
}

/** Good, first step: is there an edge to the left of a pixel (x), above it (y)? Weak ones beside a much stronger one are none. */
float2 edgeFindPs(Full i) : SV_Target {
    const int2 p = int2(i.pos.xy);
    const float m = bright(p), l = abs(m - bright(p + int2(-1, 0))), t = abs(m - bright(p + int2(0, -1)));
    const float2 has = step(0.045, float2(l, t));
    if (has.x + has.y == 0.0) return 0.0;
    const float a = bright(p + int2(-1, 0)), b = bright(p + int2(0, -1));
    const float strongest = max(max(max(l, t), max(abs(m - bright(p + int2(1, 0))), abs(m - bright(p + int2(0, 1))))), max(abs(a - bright(p + int2(-2, 0))), abs(b - bright(p + int2(0, -2)))));
    return has * step(strongest * 0.5, float2(l, t));
}

// T1 edges. The edge above (or left of) a run of pixels is a stair of the true line. Its ends tell where the line went: it is laid from the end over the middle of the run
float edgeOf(int2 q, bool level) { const float2 e = T1.Load(int3(q, 0)).xy; return level ? e.y : e.x; }
/** x: what the pixel takes from the one above (left), y: what that one takes from the pixel. */
float2 stair(int2 p, bool level) {
    const int2 on = level ? int2(1, 0) : int2(0, 1), over = level ? int2(0, -1) : int2(-1, 0);
    float2 far = 0.0;
    [loop] for (int a = 1; a <= (int)A.z * 3; a++) { if (edgeOf(p - on * a, level) < 0.5) break; if (edgeOf(p - on * (a - 1), !level) + edgeOf(p - on * (a - 1) + over, !level) > 0.5) break; far.x = (float)a; }
    [loop] for (int b = 1; b <= (int)A.z * 3; b++) { if (edgeOf(p + on * b, level) < 0.5) break; if (edgeOf(p + on * b, !level) + edgeOf(p + on * b + over, !level) > 0.5) break; far.y = (float)b; }
    const int2 first = p - on * (int)far.x, after = p + on * ((int)far.y + 1);
    const float from = edgeOf(first + over, !level) - edgeOf(first, !level), to = edgeOf(after + over, !level) - edgeOf(after, !level);      // 1: the line went up there, -1: down
    if (from == 0.0 && to == 0.0) return 0.0;
    const float half_ = (far.x + far.y + 1.0) * 0.5;
    float2 takes = 0.0;
    [unroll] for (int h = 0; h < 2; h++) {
        const float x = far.x + 0.25 + 0.5 * h;
        const float high = 0.5 * (x < half_ ? from * (1.0 - x / half_) : to * (1.0 - (2.0 * half_ - x) / half_));
        takes += 0.5 * float2(max(-high, 0.0), max(high, 0.0));
    }
    return takes;
}
/** Second step: how much of a pixel belongs to the other side of its edges. */
float4 edgeWeightPs(Full i) : SV_Target {
    const int2 p = int2(i.pos.xy);
    const float2 e = T1.Load(int3(p, 0)).xy;
    float4 w = 0.0;
    [branch] if (e.y > 0.5) w.xy = stair(p, true);
    [branch] if (e.x > 0.5) w.zw = stair(p, false);
    return w;
}
/** Third step: the colours of both sides are mixed. T1 the weights. */
float4 edgeMixPs(Full i) : SV_Target {
    const int2 p = int2(i.pos.xy);
    const float4 own = T0.Load(int3(p, 0)), w = T1.Load(int3(p, 0));
    float up = w.x, left = w.z, down = T1.Load(int3(p + int2(0, 1), 0)).y, right = T1.Load(int3(p + int2(1, 0), 0)).w;
    if (up + left + down + right < 0.004) return own;
    if (max(up, down) >= max(left, right)) left = right = 0.0; else up = down = 0.0;
    const float3 c = shown(p) * (1.0 - up - left - down - right) + shown(p + int2(0, -1)) * up + shown(p + int2(-1, 0)) * left + shown(p + int2(0, 1)) * down + shown(p + int2(1, 0)) * right;
    return float4(back(c), own.a);
}

// ---- lens and shutter of a game. T0 picture, T1 depth of the scene, T2 motion; B size of the picture
/** Smears a pixel along its way. A.x: how long the shutter is open, in frames. */
float4 motionBlurPs(Full i) : SV_Target {
    const float4 here = T0.SampleLevel(Point, i.uv, 0);
    const float z = distanceOf(T1.SampleLevel(Point, i.uv, 0).r);
    // the fastest of the surroundings: things smear over what stands still beside them
    float2 way = T2.SampleLevel(Point, i.uv, 0).xy;
    const float r = ign(i.pos.xy, Look.w);
    [unroll] for (int k = 0; k < 8; k++) {
        const float a = (k + r) * 0.7853982, q = (k & 1) ? 26.0 : 11.0;
        const float2 uv = i.uv + float2(cos(a), sin(a)) * q * B.zw, m = T2.SampleLevel(Point, uv, 0).xy;
        if (dot(m * B.xy, m * B.xy) > dot(way * B.xy, way * B.xy) * 1.2 && distanceOf(T1.SampleLevel(Point, uv, 0).r) < z + 0.1) way = m;
    }
    way *= A.x;
    const float len = length(way * B.xy);
    if (len < 0.7) return here;
    way *= min(1.0, 48.0 / len);
    float3 sum = here.rgb;
    float weight = 1.0;
    [unroll] for (int j = 0; j < 12; j++) {
        const float t = (j + r) / 12.0 - 0.5;
        const float2 uv = i.uv + way * t;
        if (any(uv < 0.0) || any(uv > 1.0)) continue;
        const float zz = distanceOf(T1.SampleLevel(Point, uv, 0).r);
        const float2 m = T2.SampleLevel(Point, uv, 0).xy * A.x;
        // what is nearer covers, if it moves this far itself; what is behind shows where this pixel moves away
        const float reaches = saturate(length(m * B.xy) - abs(t) * min(len, 48.0) + 1.0), mine = saturate(length(T2.SampleLevel(Point, i.uv, 0).xy * A.x * B.xy) - abs(t) * min(len, 48.0) + 1.0);
        const float w = zz < z - 0.02 * z ? reaches : max(reaches * saturate(1.0 - abs(zz - z) / (0.05 * z)), mine);
        sum += T0.SampleLevel(Clamp, uv, 0).rgb * w;
        weight += w;
    }
    return float4(sum / weight, here.a);
}
/** How wide a point at a distance becomes in pixels. A.x the distance that is sharp, A.y the widest. */
float wideAt(float2 uv) { const float z = min(distanceOf(T1.SampleLevel(Point, uv, 0).r), 1000.0); return clamp((z - A.x) / z * A.y * 2.0, -A.y, A.y); }
float4 lensPs(Full i) : SV_Target {
    const float4 here = T0.SampleLevel(Point, i.uv, 0);
    const float mine = wideAt(i.uv), turn = ign(i.pos.xy, Look.w) * 6.2831853;
    float3 sum = here.rgb;
    float weight = 1.0;
    [loop] for (int k = 0; k < 40; k++) {
        const float a = turn + k * 2.39996, r = sqrt((k + 0.5) / 40.0) * A.y;
        const float2 uv = i.uv + float2(cos(a), sin(a)) * r * B.zw;
        float c = wideAt(uv);
        if (c > mine) c = min(c, max(abs(mine), 0.0) + 0.5);           // the blurred background does not run over what is sharp before it
        const float w = saturate(abs(c) - r + 1.0) / max(c * c * 0.05, 1.0);
        const float3 p = min(T0.SampleLevel(Clamp, uv, 0).rgb, 40.0);
        sum += p * w;
        weight += w;
    }
    return float4(sum / weight, here.a);
}

// ---- glow: smaller and smaller copies, added up again; A.xy texel of the source, A.z first step, A.w threshold
float4 bloomDownPs(Full i) : SV_Target {
    const float2 t = A.xy;
    #define S(x, y) min(T0.SampleLevel(Clamp, i.uv + float2(x, y) * t, 0).rgb, 200.0)
    const float3 a = S(-1, -1), b = S(1, -1), c = S(-1, 1), d = S(1, 1), m = S(0, 0);
    const float3 e = S(-2, -2), f = S(0, -2), g = S(2, -2), h = S(-2, 0), j = S(2, 0), k = S(-2, 2), l = S(0, 2), n = S(2, 2);
    const float3 box[5] = {(a + b + c + d) * 0.25, (e + f + h + m) * 0.25, (f + g + m + j) * 0.25, (h + m + k + l) * 0.25, (m + j + l + n) * 0.25};
    float3 sum = 0.0;
    float w = 0.0;
    [unroll] for (int q = 0; q < 5; q++) {
        const float z = (q == 0 ? 0.5 : 0.125) * (A.z > 0.5 ? 1.0 / (1.0 + luma(box[q])) : 1.0);    // single bright pixels do not flicker
        sum += box[q] * z;
        w += z;
    }
    sum /= w;
    if (A.z > 0.5 && A.w > 0.0) { const float x = luma(sum); sum *= smoothstep(A.w * 0.6, A.w * 1.6, x); }
    return float4(sum, 1.0);
}
float4 bloomUpPs(Full i) : SV_Target {
    const float2 t = A.xy;
    float3 s = T0.SampleLevel(Clamp, i.uv, 0).rgb * 4.0;
    s += (S(-1, 0) + S(1, 0) + S(0, -1) + S(0, 1)) * 2.0;
    s += S(-1, -1) + S(1, -1) + S(-1, 1) + S(1, 1);
    return float4(s / 16.0 * A.z, 1.0);
}

/** The eye gets used to the light: how bright the middle of the picture is, slowly followed. T0 picture, T1 what it was; A.x how much of the new, A.y 1 when there is an old one, A.z strength. */
float4 adaptPs(Full i) : SV_Target {
    float sum = 0.0, weight = 0.0;
    [loop] for (int k = 0; k < 256; k++) {
        const float2 u = frac(float2((k & 15) + 0.5, (k >> 4) + 0.5) / 16.0 + float2(0.7548776662, 0.5698402910) * Look.w * 0.0625);
        const float2 m = u - 0.5;
        const float w = exp(-3.0 * dot(m, m));
        sum += log2(max(luma(T0.SampleLevel(Clamp, u, 0).rgb), 1e-4)) * w;
        weight += w;
    }
    const float bright = exp2(sum / weight), want = clamp(pow(0.31 / max(bright, 1e-4), A.z), 0.25, 16.0);
    const float old = T1.SampleLevel(Point, float2(0.5, 0.5), 0).r;
    return A.y > 0.5 ? exp2(lerp(log2(max(old, 1e-3)), log2(want), A.x)) : want;
}

/** A picture with more points than are shown: each takes those under it, the middle ones most, bright ones not more than their share. A.xy a pixel of the result, A.zw of the large one, B.x how much larger. */
float4 shrinkPs(Full i) : SV_Target {
    float3 s = 0.0;
    float w = 0.0;
    [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 4; x++) {
        const float2 o = (float2(x, y) - 1.5) / 2.0;                 // -0.75 … 0.75 of a pixel
        const float3 c = max(T0.SampleLevel(Clamp, i.uv + o * A.xy, 0).rgb, 0.0);
        const float k = exp(-2.2 * dot(o, o)) / (1.0 + luma(c));
        s += c * k; w += k;
    }
    return float4(s / w, 1.0);
}

/** The points of a pixel become one colour. Bright ones not more than their share: beside the sky an edge would be as rough as before. A.x the exposure. */
float4 pointsPs(Full i) : SV_Target {
    const int2 at = int2(i.pos.xy);
    float4 s = 0.0;
    float w = 0.0;
    uint wide, high, many;
    Points.GetDimensions(wide, high, many);
    [loop] for (uint n = 0; n < many; n++) {
        const float4 c = max(Points.Load(at, n), 0.0);
        const float k = 1.0 / (1.0 + luma(c.rgb) * A.x);
        s += c * k; w += k;
    }
    return s / w;
}

/** A finer picture of the scene becomes the one of the screen: every point under a pixel counts by how much of it lies there. A.xy a pixel of the result, A.zw of the large one, B.x the exposure. */
float4 fewerPs(Full i) : SV_Target {
    const float2 from = (i.uv - A.xy * 0.5) / A.zw, to = (i.uv + A.xy * 0.5) / A.zw;           // the pixel, in points of the large picture
    const int2 a = int2(floor(from + 0.001)), b = min(int2(ceil(to - 0.001)) - 1, a + 4);
    const int2 last = int2(round(1.0 / A.zw)) - 1;
    float4 s = 0.0;
    float w = 0.0;
    [loop] for (int y = a.y; y <= b.y; y++) [loop] for (int x = a.x; x <= b.x; x++) {
        const float2 part = saturate(min(float2(x, y) + 1.0, to) - max(float2(x, y), from));
        const float4 c = max(T0.Load(int3(clamp(int2(x, y), 0, last), 0)), 0.0);
        const float k = part.x * part.y / (1.0 + luma(c.rgb) * B.x);
        s += c * k; w += k;
    }
    return s / max(w, 1e-6);
}

/** For an upscaler of others when the scene has more points than the screen: everything it asks for in the size of the screen. T0 colour, T1 depth, T2 motion; A.xy a pixel of the result, A.zw of the large picture. */
struct Smaller { float4 color : SV_Target0; float depth : SV_Target1; float2 motion : SV_Target2; float mask : SV_Target3; };
Smaller smallerPs(Full i) {
    Smaller o;
    float3 s = 0.0;
    float w = 0.0, near = -1.0;
    float2 at = i.uv;
    [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 4; x++) {
        const float2 q = (float2(x, y) - 1.5) / 3.6, uv = i.uv + q * A.xy;
        const float3 c = max(T0.SampleLevel(Clamp, uv, 0).rgb, 0.0);
        const float k = 1.0 / (1.0 + luma(c));
        s += c * k; w += k;
        const float d = T1.SampleLevel(Point, uv, 0).r;
        if (d > near) { near = d; at = uv; }                      // what is nearest carries the edge
    }
    o.color = float4(s / w, 1.0);
    o.depth = near;
    o.motion = T2.SampleLevel(Point, at, 0).rg;
    o.mask = min(T0.SampleLevel(Point, at, 0).a, 0.9);
    return o;
}

/** Rain between the camera and the scene: four curtains, each farther away, thinner and slower to the eye. T0 depth; A.x how much. */
float4 rainPs(Full i) : SV_Target {
    const float far = distanceOf(T0.SampleLevel(Point, i.uv, 0).r);
    const float3 dir = normalize(worldAt(i.uv, 0.01) - CamPos.xyz);
    const float turn = atan2(dir.x, dir.z), lift = dir.y / max(length(dir.xz), 0.12);
    float sum = 0.0;
    [unroll] for (int k = 0; k < 4; k++) {
        const float dist = 1.6 * pow(2.1, k), wide = 26.0 * pow(1.9, k);
        if (far * 1.02 < dist) continue;
        float2 p = float2(turn * wide / 6.2831853 * 6.0 + CamPos.x * 0.0, (lift * dist + CamPos.y + SunDir.w * 9.5) * 0.55);
        p.x += p.y * 0.05;
        const float column = floor(p.x), r = hash13(float3(column, k * 7.0, 1.0));
        p.y += r * 31.0;
        const float cell = floor(p.y), q = hash13(float3(column, cell, 3.0 + k));
        if (q > A.x * 0.55) continue;
        const float x = abs(frac(p.x) - 0.3 - 0.4 * r), y = frac(p.y);
        sum += smoothstep(0.10, 0.0, x) * smoothstep(0.0, 0.12, y) * smoothstep(0.42, 0.2, y) * (0.5 - 0.09 * k);
    }
    const float3 light = lerp(SkyBottom.rgb, SkyTop.rgb, 0.4) * SkyBottom.w * 0.85 + SunColor.rgb * 0.05;
    const float a = saturate(sum * 0.42) * saturate(1.5 - abs(dir.y) * 1.3);
    return float4(light * a, a);
}

// ---- parts of the picture are lit for themselves, as an eye does it that looks around: how bright it is around every point, without halos (guided filter, He et al.)
float2 localPs(Full i) : SV_Target {
    float2 s = 0.0;
    [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 4; x++) {
        const float l = log2(max(luma(T0.SampleLevel(Clamp, i.uv + (float2(x, y) - 1.5) * A.xy, 0).rgb), 1e-4));
        s += float2(l, l * l);
    }
    return s / 16.0;
}
/** A.xy direction. */
float2 localBlurPs(Full i) : SV_Target {
    float2 s = 0.0;
    float w = 0.0;
    [unroll] for (int k = -6; k <= 6; k++) { const float g = exp(-k * k * 0.055); s += T0.SampleLevel(Clamp, i.uv + A.xy * k, 0).xy * g; w += g; }
    return s / w;
}

// ---- light that wanders between the glasses of a lens. T0 picture, T3 how much the eye got used to; A.xy a pixel of the source, A.z what counts as bright
float4 lensBrightPs(Full i) : SV_Target {
    float3 s = 0.0;
    [unroll] for (int k = 0; k < 4; k++) s += min(T0.SampleLevel(Clamp, i.uv + (float2(k & 1, k >> 1) * 2.0 - 1.0) * A.xy, 0).rgb, 400.0);
    s *= 0.25 * Look.x * T3.SampleLevel(Point, float2(0.5, 0.5), 0).r;
    const float l = luma(s), edge = min(min(i.uv.x, 1.0 - i.uv.x), min(i.uv.y, 1.0 - i.uv.y));
    return float4(s * smoothstep(A.z, A.z * 3.0, l) * min(1.0, 12.0 / max(l, 1e-3)) * smoothstep(0.0, 0.02, edge), 1.0);       // nothing jumps in at the border
}
/** Long lines, as anamorphic lenses draw them: every pass four times as far as the last (Kawase). A.x a pixel sideways, A.y how far, A.z how much is left after one step. */
float4 streakPs(Full i) : SV_Target {
    float3 s = 0.0;
    float w = 0.0;
    [unroll] for (int k = -3; k <= 3; k++) { const float g = pow(A.z, A.y * abs(k)); s += T0.SampleLevel(Clamp, i.uv + float2(A.x * A.y * k, 0), 0).rgb * g; w += g; }
    return float4(s / lerp(w, 1.0, 0.38), 1.0);
}
/** Ghosts and the ring. T0 what is bright, blurred; T1 the lines; A.x ghosts, A.y lines, A.z the picture is this much wider than high. */
float4 lensGlassPs(Full i) : SV_Target {
    float3 o = 0.0;
    if (A.x > 0.0) {
        const float2 q = 1.0 - i.uv, to = 0.5 - q;                  // a light shows on the other side of the middle
        const float far[5] = {0.25, 0.62, 1.38, 1.75, 2.6}, power[5] = {0.5, 0.9, 0.35, 0.6, 0.25};
        const float3 tint[5] = {float3(0.5, 0.8, 1.0), float3(1.0, 0.62, 0.35), float3(0.4, 1.0, 0.6), float3(0.75, 0.5, 1.0), float3(1.0, 0.8, 0.5)};
        [unroll] for (int k = 0; k < 5; k++) {
            const float2 u = q + to * far[k];
            const float2 m = (u - 0.5) * 2.0;
            const float near = pow(saturate(1.0 - dot(m, m) * 0.5), 3.0);
            const float2 c = to * 0.012 * (k + 1);                  // glass bends every colour differently
            o += float3(T0.SampleLevel(Clamp, u - c, 0).r, T0.SampleLevel(Clamp, u, 0).g, T0.SampleLevel(Clamp, u + c, 0).b) * tint[k] * power[k] * near;
        }
        float2 d = to * float2(A.z, 1.0);
        d = d / max(length(d), 1e-4) * 0.46 / float2(A.z, 1.0);
        const float2 u = q + d;
        const float2 m = (u - 0.5) * 2.0;
        const float ring = pow(saturate(1.0 - dot(m, m) * 0.6), 6.0);
        o += float3(T0.SampleLevel(Clamp, q + d * 0.94, 0).r, T0.SampleLevel(Clamp, u, 0).g, T0.SampleLevel(Clamp, q + d * 1.06, 0).b) * ring * 0.22;
        o = lerp(luma(o), o, 0.6);
        o *= A.x * 0.10;
    }
    if (A.y > 0.0) { const float3 l = T1.SampleLevel(Clamp, i.uv, 0).rgb; o += lerp(l, luma(l) * float3(0.30, 0.62, 1.55), 0.7) * A.y * 0.34; }
    return float4(o, 1.0);
}

// ---- the final image: T0 picture, T1 glow, T2 mask of the selection; A: glow, vignette, tone curve, sharpness; B.rgb colour of the outline; C: contrast, saturation, grain; D.xy one pixel
// D.z red light around bright things, D.w coloured edges, E.x strength of the look
/** Silver in the film: soft grains a little larger than a pixel, most seen in the middle tones, others in every picture. */
float3 grainOf(float2 px, float seed, float3 c, float amount) {
    const float2 p = px / 1.6 + frac(seed * float2(0.7548776662, 0.5698402910)) * 512.0, f = frac(p), g = f * f * (3.0 - 2.0 * f);
    const float2 b = floor(p);
    #define GRAIN(o) (hash13(float3(b + o, 7.0)) + hash13(float3(b + o, 19.0)) - 1.0)
    const float n = lerp(lerp(GRAIN(float2(0, 0)), GRAIN(float2(1, 0)), g.x), lerp(GRAIN(float2(0, 1)), GRAIN(float2(1, 1)), g.x), g.y);
    const float l = saturate(luma(c));
    return c + n * amount * 0.9 * (0.25 + 3.0 * l * (1.0 - l)) ;
}
float3 graded(float3 c) {
    c = saturate(c) * 31.0;
    const float b = min(floor(c.b), 30.0);
    const float2 u = float2((c.r + 0.5) / 1024.0, (c.g + 0.5) / 32.0);
    return lerp(Grade.SampleLevel(Clamp, u + float2(b / 32.0, 0.0), 0).rgb, Grade.SampleLevel(Clamp, u + float2((b + 1.0) / 32.0, 0.0), 0).rgb, c.b - b);
}
float3 aces(float3 x) { return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)); }
/** AgX (Troy Sobotka), with the polynomial of Benjamin Wrensch. */
float3 agx(float3 c) {
    c = float3(dot(c, float3(0.842479062, 0.0784335999, 0.0792237451)), dot(c, float3(0.0423282422, 0.878468636, 0.0791661274)), dot(c, float3(0.0423756549, 0.0784336, 0.879142973)));
    c = saturate((clamp(log2(max(c, 1e-10)), -12.47393, 4.026069) + 12.47393) / 16.5);
    const float3 x2 = c * c, x4 = x2 * x2;
    c = 15.5 * x4 * x2 - 40.14 * x4 * c + 31.96 * x4 - 6.868 * x2 * c + 0.4298 * x2 + 0.1191 * c - 0.00232;
    const float l = luma(c);
    c = l + (pow(max(c, 0.0), C.x) - l) * C.y;
    return saturate(float3(dot(c, float3(1.19687900512, -0.0980208811, -0.0990297441)), dot(c, float3(-0.0528968518, 1.1519031299, -0.0989611768)), dot(c, float3(-0.0529716355, -0.0980434501, 1.1510736726))));
}
/** The signature of Vexa: how light itself behaves in the picture, worked out on the light before the curve of the screen, so that nothing is painted over. The air around what shines keeps its colour, deeper than the
    light itself; colours stay in bright light longer before they turn white; shadows take a breath of the colour that is missing in the light. A grey card stays grey. glow: the light around, as bright as the picture. */
float3 signature(float3 c, float3 glow, float k) {
    // 1. the afterglow: wide, and richer in colour than where it comes from
    const float g = luma(glow);
    const float3 hue = max(lerp(g.xxx, glow, 1.5), 0.0);
    c += hue * (smoothstep(0.25, 3.0, g) * 0.10 * k);
    // 2. bright colours do not burn out at once: what is too much of one goes into its neighbours, not into white
    const float l = luma(c), high = smoothstep(0.8, 6.0, l);
    c = max(lerp(l.xxx, c, 1.0 + 0.22 * k * high), 0.0);
    // 3. the colour of the light around decides that of the shadow: warm light, cool shadow, and the other way round
    const float3 tint = g > 1e-3 ? glow / g : 1.0;
    const float warm = clamp((tint.r - tint.b) * 0.8 + 0.35, -1.0, 1.0), low = (1.0 - smoothstep(0.0, 0.16, l)) * k;
    const float3 cold = lerp(1.0, float3(0.86, 1.0, 1.17), warm);
    c *= lerp(1.0, cold / luma(cold), low * 0.75);
    // 4. a little depth between light and shadow, about a middle grey
    return c * exp2(clamp(log2(max(l, 1e-4) / 0.18), -4.0, 3.0) * 0.055 * k);
}

float4 finalPs(Full i) : SV_Target {
    float3 c = T0.SampleLevel(Point, i.uv, 0).rgb;
    if (A.w > 0.0) {
        // brings back what anti-aliasing softened, without halos
        const float3 a = T0.SampleLevel(Point, i.uv + float2(D.x, 0), 0).rgb, b = T0.SampleLevel(Point, i.uv - float2(D.x, 0), 0).rgb, d = T0.SampleLevel(Point, i.uv + float2(0, D.y), 0).rgb, e = T0.SampleLevel(Point, i.uv - float2(0, D.y), 0).rgb;
        const float3 lo = min(c, min(min(a, b), min(d, e))), hi = max(c, max(max(a, b), max(d, e)));
        const float3 k = sqrt(saturate(min(lo, 1.0 - min(hi, 1.0)) / max(hi, 1e-4))) * -0.2 * A.w;
        c = clamp((c + (a + b + d + e) * k) / (1.0 + 4.0 * k), lo, hi);
    }
    if (D.w > 0.0) {                                                            // red and blue are drawn a little larger and smaller
        const float2 q = i.uv - 0.5, e = q * dot(q, q) * 0.022 * D.w;
        c.r = (T0.SampleLevel(Clamp, i.uv + e, 0).r + T0.SampleLevel(Clamp, i.uv + e * 0.5, 0).r) * 0.5;
        c.b = (T0.SampleLevel(Clamp, i.uv - e, 0).b + T0.SampleLevel(Clamp, i.uv - e * 0.5, 0).b) * 0.5;
    }
    const float3 glow = T1.SampleLevel(Clamp, i.uv, 0).rgb;
    c += glow * A.x;
    c *= Look.x * T3.SampleLevel(Point, float2(0.5, 0.5), 0).r;                // T3: how much the eye got used to
    if (D.z > 0.0) {                                                            // light that went through the film and came back from behind, through the red layer
        const float3 g = glow * Look.x * T3.SampleLevel(Point, float2(0.5, 0.5), 0).r;
        c += max(luma(g) - 0.35, 0.0) * float3(1.0, 0.20, 0.045) * D.z * 0.13;
    }
    if (C.w > 0.0) {
        const float2 m = Around2.SampleLevel(Clamp, i.uv, 0).xy;
        const float vary = max(m.y - m.x * m.x, 0.0), a = vary / (vary + 1.4), l = log2(max(luma(c), 1e-4)), seen = log2(max(Look.x * T3.SampleLevel(Point, float2(0.5, 0.5), 0).r, 1e-4));
        const float base = a * l + (1.0 - a) * (m.x + seen) - log2(0.24);       // against a middle grey
        c *= exp2(clamp(-base * (base > 0.0 ? 0.55 : 0.75) * C.w, -1.6, 1.6));
    }
    if (A.y > 0.0) { const float2 q = i.uv - 0.5; c *= 1.0 - A.y * smoothstep(0.25, 0.75, dot(q, q) * 2.0); }
    c += Glass.SampleLevel(Clamp, i.uv, 0).rgb * E.y;
    if (E.z > 0.0) c = signature(c, glow * Look.x * T3.SampleLevel(Point, float2(0.5, 0.5), 0).r, E.z);
    c = A.z > 0.5 ? agx(c) : pow(aces(c), 1.0 / 2.2);
    if (E.x > 0.0) c = lerp(c, graded(c), E.x);
    if (C.z > 0.0) c = grainOf(i.pos.xy, Look.w, c, C.z);
    c += (ign(i.pos.xy, Look.w) - 0.5) / 255.0;                     // no bands in smooth gradients
    if (B.w > 0.0) {
        const float2 t = D.xy * 1.5;
        const float m = T2.SampleLevel(Clamp, i.uv, 0).r;
        float o = 0.0;
        [unroll] for (int k = 0; k < 8; k++) { const float a = k * 0.7853982; o = max(o, T2.SampleLevel(Clamp, i.uv + float2(cos(a), sin(a)) * t, 0).r); }
        c = lerp(c, B.rgb, saturate(o - m) * B.w);
    }
    return float4(c, 1.0);
}
/** Alpha of the scene alone: what a foreign upscaler wants to know of things that are see-through. */
float maskOfPs(Full i) : SV_Target { return min(T0.Load(int3(i.pos.xy, 0)).a, 0.9); }
float copyDepthPs(Full i) : SV_Target { return T0.Load(int3(i.pos.xy, 0)).r; }
float4 copyPs(Full i) : SV_Target { return T0.SampleLevel(Clamp, i.uv, 0); }
/** Films: many pictures become one. They are added as light, because half of a white and a black picture is not the grey with half the number. */
float4 gatherFramePs(Full i) : SV_Target {
    const float3 c = T0.Load(int3(i.pos.xy, 0)).rgb;
    return float4(lerp(c / 12.92, pow((c + 0.055) / 1.055, 2.4), step(0.04045, c)) * A.x, A.x);
}
/** What is still uncertain in a square of 16 pixels: T0 all pictures, T1 every second one. As the eye sees it, after the curve of the screen. */
float4 doubtPs(Full i) : SV_Target {
    const int2 at = int2(i.pos.xy) * 16;
    float sum = 0.0, m1 = 0.0, m2 = 0.0;
    [loop] for (int k = 0; k < 64; k++) {
        const int2 p = min(at + int2(k % 8 * 2 + (k / 8) % 2, k / 8 * 2), int2(A.xy) - 1);
        const float4 a = T0.Load(int3(p, 0)), b = T1.Load(int3(p, 0));
        const float3 x = pow(saturate(a.rgb / max(a.a, 1e-6)), 1.0 / 2.2), y = pow(saturate(b.rgb / max(b.a, 1e-6)), 1.0 / 2.2), d = x - y;
        sum += dot(d * d, float3(0.3, 0.55, 0.15));
        const float g = dot(x, float3(0.3, 0.55, 0.15));
        m1 += g; m2 += g * g;
    }
    // between many edges the eye forgives more than on a plain wall
    const float busy = sqrt(max(m2 / 64.0 - m1 * m1 / 4096.0, 0.0)) * 255.0;
    return float4(saturate(sqrt(sum / 64.0) * 32.0 / (1.0 + 0.07 * busy)), 0.0, 0.0, 1.0);
}
float4 developPs(Full i) : SV_Target {
    const float4 s = T0.Load(int3(i.pos.xy, 0));                    // a: how many were gathered
    const float3 l = saturate(s.rgb / max(s.a, 1e-6));
    float3 c = lerp(l * 12.92, 1.055 * pow(max(l, 1e-8), 1.0 / 2.4) - 0.055, step(0.0031308, l));
    if (A.x > 0.0) c = grainOf(i.pos.xy, A.y, c, A.x);
    return float4(c + (ign(i.pos.xy, A.y) - 0.5) / 255.0, 1.0);
}
