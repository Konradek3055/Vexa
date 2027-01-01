// The scene of the rays: what they hit and how it looks.
#include "patterns.hlsl"
RaytracingAccelerationStructure Rays : register(t0, space3);

struct RayThing {
    float4 color;                       // linear, alpha
    float4 emissive;                    // ready light; w: alpha below which there is nothing
    float4 uv;                          // texture scale; how much metal; how rough
    float4 more;                        // strength of the bumps; varnish; how much light goes through; how strongly it is bent (1: not at all)
    float4 pattern;                     // its second colour, how strong
    uint4 at;                           // first triangle, picture of the colour, of the light, of the bumps (~0 = none)
    uint4 maps;                         // picture of roughness and metal, kind of the pattern, its scale (a float), 1: see-through
};
struct RayTri { uint n[3]; uint t[3]; uint u; };        // normals (two bytes each, folded to a square), texture coordinates (two half floats), where u goes
Texture2DArray RayColors : PASS(7);
StructuredBuffer<RayThing> RayThings : register(t1, space3);
StructuredBuffer<RayTri> RayTris : register(t2, space3);
#ifndef HAS_LIGHTS
struct Light { float4 pos; float4 color; float4 dir; float4 cone; };
StructuredBuffer<Light> Lights : PASS(11);
#endif

struct RayHit { float t; float3 n, face; float3 base; float3 emissive; float metal, rough, coat, clear, bend; bool back, lamp; };         // lamp: its light arrives as that of a lamp, rays by chance must not count it again; face: without bumps; clear: how much light goes through; back: it was hit from inside

float3 rayNormal(uint v) {
    const float2 e = float2((int)(v << 16) >> 16, (int)v >> 16) / 32767.0;
    float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y);
    if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);
    return n;
}
float2 rayUv(RayTri t, float2 b) {
    const float2 a0 = f16tof32(uint2(t.t[0], t.t[0] >> 16)), a1 = f16tof32(uint2(t.t[1], t.t[1] >> 16)), a2 = f16tof32(uint2(t.t[2], t.t[2] >> 16));
    return a0 * (1.0 - b.x - b.y) + a1 * b.x + a2 * b.y;
}
bool rayGoesThrough(uint thing, uint tri, float2 b) {
    const RayThing g = RayThings[thing];
    if (g.at.y == ~0u) return false;
    return RayColors.SampleLevel(Repeat, float3(rayUv(RayTris[g.at.x + tri], b) * (g.uv.y != 0.0 ? g.uv.xy : g.uv.xx), g.at.y), 0).a * g.color.a < g.emissive.w;
}

/** Is there anything on the way? mask 16: what glows does not stand in its own light. */
bool blocked(float3 from, float3 dir, float len, uint mask = 2) {
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = max(len, 0.0);
    q.TraceRayInline(Rays, 0, mask, r);
    while (q.Proceed())
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE && !rayGoesThrough(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics())) q.CommitNonOpaqueTriangleHit();
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT;
}

/** How far the first thing is that throws a shadow; < 0: none. */
float reaches(float3 from, float3 dir, float len) {
    RayQuery<RAY_FLAG_NONE> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = len;
    q.TraceRayInline(Rays, 0, 2, r);
    while (q.Proceed())
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE && !rayGoesThrough(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics())) q.CommitNonOpaqueTriangleHit();
    return q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? q.CommittedRayT() : -1.0;
}

/** The nearest surface; t < 0: none. mask 1: what is solid, 4: what is see-through. fine: with bumps, patterns and maps of roughness, for mirrors; light that is spread out needs none of it. */
RayHit trace(float3 from, float3 dir, float len, uint mask, bool fine) {
    RayQuery<RAY_FLAG_NONE> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = len;
    q.TraceRayInline(Rays, 0, mask, r);
    while (q.Proceed())
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE && !rayGoesThrough(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics())) q.CommitNonOpaqueTriangleHit();
    RayHit h = (RayHit)0;
    h.t = -1.0; h.n = h.face = float3(0, 1, 0); h.rough = 1.0; h.bend = 1.0;
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return h;
    const RayThing g = RayThings[q.CommittedInstanceID()];
    const RayTri t = RayTris[g.at.x + q.CommittedPrimitiveIndex()];
    const float2 b = q.CommittedTriangleBarycentrics(), uv0 = rayUv(t, b);
    const float3 n = rayNormal(t.n[0]) * (1.0 - b.x - b.y) + rayNormal(t.n[1]) * b.x + rayNormal(t.n[2]) * b.y;
    const float3x4 inv = q.CommittedWorldToObject3x4(), to = q.CommittedObjectToWorld3x4();
    const float2 uv = uvBy(uv0, g.uv.xy, n, float3(length(float3(to[0].x, to[1].x, to[2].x)), length(float3(to[0].y, to[1].y, to[2].y)), length(float3(to[0].z, to[1].z, to[2].z))));
    h.n = normalize(mul(n, (float3x3)inv));                         // times the inverse transpose
    h.back = dot(h.n, dir) > 0.0;
    if (h.back) h.n = -h.n;
    h.face = h.n;
    h.t = q.CommittedRayT();
    float4 c = g.color;
    if (g.at.y != ~0u) c *= RayColors.SampleLevel(Repeat, float3(uv, g.at.y), 0);
    h.emissive = g.emissive.rgb;
    if (g.at.z != ~0u) h.emissive *= RayColors.SampleLevel(Repeat, float3(uv, g.at.z), 0).rgb;
    h.metal = g.uv.z; h.rough = g.uv.w; h.coat = g.more.y;
    h.lamp = (g.maps.w & 2) != 0;
    if ((g.maps.w & 1) != 0) { h.bend = g.more.w; h.clear = g.color.a < 0.999 || g.more.z <= 0.0 ? 1.0 - c.a : g.more.z; }
    if (g.maps.x != ~0u) {
        if (fine) { const float3 mr = RayColors.SampleLevel(Repeat, float3(uv, g.maps.x), 0).rgb; h.rough *= mr.g; h.metal *= mr.b; }
        else { h.metal *= 0.5; }
    }
    if (g.maps.y != 0) {
        const int kind = (int)g.maps.y;
        if (!fine) c.rgb = lerp(c.rgb, g.pattern.rgb, g.pattern.a * (kind == 2 || kind == 5 ? 0.12 : 0.5));
        else {
            const float3 size = float3(length(float3(to[0].x, to[1].x, to[2].x)), length(float3(to[0].y, to[1].y, to[2].y)), length(float3(to[0].z, to[1].z, to[2].z)));
            const float3 p = mul(inv, float4(from + dir * h.t, 1.0)) * size, ln = normalize(n);
            const float scale = asfloat(g.maps.z), w = max(h.t * 0.0014 * scale, 1e-4);
            c.rgb = lerp(c.rgb, g.pattern.rgb, saturate(patternMask(kind, scale, p, ln, w)) * g.pattern.a);
            if (kind >= 5 || kind == 3) {
                const float4 r0 = patternRelief(kind, scale, p, ln);
                const float near = saturate(1.5 - w * 14.0);
                c.rgb *= lerp(1.0, r0.y, 0.4 + 0.6 * near);
                h.rough = saturate(h.rough + r0.z * near);
            }
        }
    }
    if (fine && g.at.w != ~0u) {
        const float3 tn = RayColors.SampleLevel(Repeat, float3(uv, g.at.w), 0).xyz * 2.0 - 1.0, along = rayNormal(t.u & ~1u);
        const float3 T = mul((float3x3)to, along), B = mul((float3x3)to, cross(normalize(n), along)) * ((t.u & 1) != 0 ? -1.0 : 1.0);
        const float3 bent = normalize(normalize(T) * tn.x * g.more.x - normalize(B) * tn.y * g.more.x + h.n * max(tn.z, 0.05));
        if (dot(bent, dir) < -0.02) h.n = bent;
    }
    h.base = c.rgb * (1.0 - 0.6 * h.metal);                         // metal has no light of its own colour, but it mirrors its surroundings
    return h;
}
RayHit trace(float3 from, float3 dir, float len) { return trace(from, dir, len, 1, false); }

/** How much of the light gets through what is see-through on its way: panes, bottles. */
float seeps(float3 from, float3 dir, float len) {
    RayQuery<RAY_FLAG_NONE> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = len;
    q.TraceRayInline(Rays, 0, 8, r);
    float keep = 1.0;
    int most = 12;
    while (q.Proceed() && most-- > 0) {
        if (q.CandidateType() != CANDIDATE_NON_OPAQUE_TRIANGLE) continue;
        const RayThing g = RayThings[q.CandidateInstanceID()];
        float4 c = g.color;
        if (g.at.y != ~0u) c *= RayColors.SampleLevel(Repeat, float3(rayUv(RayTris[g.at.x + q.CandidatePrimitiveIndex()], q.CandidateTriangleBarycentrics()) * g.uv.xy, g.at.y), 0);
        if (g.color.a < 0.999 || g.more.w < 1.001) { keep *= g.color.a < 0.999 ? 1.0 - c.a : 0.96 * sqrt(saturate(g.more.z * luma(c.rgb))); continue; }
        // a body, met twice: it gathers the light behind its middle and leaves its rim dark
        const RayTri t = RayTris[g.at.x + q.CandidatePrimitiveIndex()];
        if (all(t.n[0] == t.n[1]) && all(t.n[0] == t.n[2])) { keep *= 0.96 * sqrt(saturate(g.more.z * luma(c.rgb))); continue; }      // a flat side gathers nothing: a block or a thick pane lets the light straight through
        const float2 b = q.CandidateTriangleBarycentrics();
        const float3 n = normalize(mul(rayNormal(t.n[0]) * (1.0 - b.x - b.y) + rayNormal(t.n[1]) * b.x + rayNormal(t.n[2]) * b.y, (float3x3)q.CandidateWorldToObject3x4()));
        const float k = saturate((g.more.w - 1.0) * 2.0), f = abs(dot(n, dir));
        keep *= 0.95 * sqrt(saturate(g.more.z * luma(c.rgb))) * lerp(1.0, 0.16 + 1.32 * f * f, k);
    }
    return keep;
}

/** d: to the middle of the lamp, and then to where on it the light comes from. */
float lampAt(Light l, inout float3 d, inout float r) {
    float much = 0.0;
    if (l.dir.w < -0.5 && l.color.w > 0.0) { d = alongTube(d, l.dir.xyz, l.color.w, l.cone.x, much); r = length(d); }
    const float x = r / l.pos.w;
    float a = saturate(1.0 - x * x * x * x);
    a *= a;
    if (much > 0.0) return a * much;
    a /= r * r * 0.25 + (l.dir.w < -0.5 ? l.cone.x : 0.6);
    if (l.dir.w > 0.5) a *= smoothstep(l.cone.y, l.cone.x, dot(-d / max(r, 1e-4), l.dir.xyz));
    return a;
}

/** Two numbers for a pixel and a frame, well spread over both (R2 sequence on a noise that has no clumps). */
float2 spread(float2 px, float frame) {
    // a film adds up many pictures and shows no other: the even pattern that calms a moving picture would be left on the walls as a hatching, so every pixel begins anywhere
    if (frame >= 4096.0) return frac(float2(hash13(float3(px, 1.7)), hash13(float3(px.yx, 9.3))) + (frame - 4096.0) * float2(0.7548776662, 0.5698402910));
    const float f = fmod(frame, 256.0);
    return frac(float2(ign(px, 0.0), ign(px.yx + 47.0, 0.0)) + f * float2(0.7548776662, 0.5698402910));
}

/** Sunlight and the light of one lamp, chosen by how much it gives here, on a point that a ray has hit. */
float3 straightLight(RayHit h, float3 p, float seed) {
    float3 l = SunColor.rgb * 0.42 * saturate(dot(h.n, -SunDir.xyz));
    if (dot(l, 1.0) > 1e-4 && blocked(p + h.n * 0.01, -SunDir.xyz, 200.0)) l = 0.0;
    float sum = 0.0;
    float3 best = 0.0, to = 0.0;
    float stop = 0.12;
    uint mask = 2;
    const uint n = min((uint)Counts.x, 96);
    [loop] for (uint i = 0; i < n; i++) {
        const Light a = Lights[i];
        float3 d = a.pos.xyz - p;
        float r = length(d);
        if (r > a.pos.w + a.color.w) continue;
        const float at = lampAt(a, d, r);
        const float3 give = a.color.rgb * at * saturate(dot(h.n, d / max(r, 1e-4))) * 4.0 / PI;
        const float w = luma(give);
        if (w <= 0.0) continue;
        sum += w;
        seed = frac(seed * 7.31 + 0.6180340);
        if (seed * sum <= w) { best = give / w; to = d; const bool thing = a.dir.w < -0.5; stop = thing ? a.cone.w * 1.8 + 0.01 : 0.12; mask = thing ? 16 : 2; }
    }
    if (sum > 1e-4) { const float r = length(to); if (!blocked(p + h.n * 0.01, to / r, r - stop, mask)) l += best * sum; }
    return l;
}

/** Smoke and fire for rays: all puffs together as a few soft clouds behind the lamps in the same buffer (pos.w how wide, color what it scatters, color.w how thick, dir what it shines).
    What a ray meets of them on its way. */
float erfOf(float x) { return tanh(1.2 * x); }
void throughSmoke(float3 from, float3 dir, float len, inout float3 keep, inout float3 gain) {
    const uint n = (uint)Puffs2.x, first = (uint)Puffs2.y;
    if (n == 0) return;
    float thick = 0.0;
    float3 light = 0.0, shine = 0.0;
    [loop] for (uint i = 0; i < n; i++) {
        const Light c = Lights[first + i];
        const float3 o = c.pos.xyz - from;
        const float along = dot(o, dir), d2 = max(dot(o, o) - along * along, 0.0), s = c.pos.w;
        if (d2 > 9.0 * s * s || along < -2.0 * s) continue;
        const float part = max(exp(-0.5 * d2 / (s * s)) - 0.0111, 0.0) * 0.5 * (erfOf((len - along) / (1.414 * s)) + erfOf(along / (1.414 * s)));
        thick += c.color.w * part;
        light += c.color.rgb * c.color.w * part;
        shine += c.dir.rgb * part;
    }
    if (thick + shine.r <= 1e-4) return;
    const float left = exp(-thick);
    gain += keep * (light / max(thick, 1e-4) * (1.0 - left) + shine * (0.5 + 0.5 * left));
    keep *= left;
}

#ifdef SKY
/** The nearest solid surface for an eye that looks along a ray. It looks through panes and bodies of glass: keep is what is left of the light behind them, gain what they mirror and shine by themselves.
    from moves on to the last of them. */
RayHit look(inout float3 from, float3 dir, float len, float seed, inout float3 keep, inout float3 gain) {
    RayHit h = (RayHit)0;
    [loop] for (int k = 0; k < 6; k++) {
        h = trace(from, dir, len, 5, true);
        throughSmoke(from, dir, h.t < 0.0 ? 200.0 : h.t, keep, gain);
        if (h.t < 0.0 || h.clear <= 0.01 || k == 5) break;
        const float3 p = from + dir * h.t, r = reflect(dir, h.n);
        const float F = 0.04 + 0.96 * pow(1.0 - saturate(-dot(dir, h.n)), 5.0);
        if (!h.back) gain += keep * SKY(r, h.rough * 5.0) * F * 0.7;
        if (h.clear < 0.98) gain += keep * (h.emissive + h.base * (straightLight(h, p, seed) + SKY(h.n, 5.0) * 0.3)) * (1.0 - h.clear);
        keep *= h.clear * (1.0 - F) * (h.bend > 1.001 ? sqrt(saturate(h.base)) : 1.0);
        from = p + dir * 0.002;
    }
    return h;
}
#endif
