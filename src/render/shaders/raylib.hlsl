// The scene of the rays: what they hit and how it looks.
RaytracingAccelerationStructure Rays : register(t0, space3);

struct RayThing {
    float4 color;                       // linear, alpha
    float4 emissive;                    // ready light; w: alpha below which there is nothing
    float4 uv;                          // texture scale; how much metal; -
    uint4 at;                           // first triangle, picture of the colour, picture of the light (~0 = none), -
};
struct RayTri { uint n[3]; uint t[3]; };        // normals (two bytes each, folded to a square), texture coordinates (two half floats)
Texture2DArray RayColors : PASS(7);
StructuredBuffer<RayThing> RayThings : register(t1, space3);
StructuredBuffer<RayTri> RayTris : register(t2, space3);
#ifndef HAS_LIGHTS
struct Light { float4 pos; float4 color; float4 dir; float4 cone; };
StructuredBuffer<Light> Lights : PASS(11);
#endif

struct RayHit { float t; float3 n; float3 base; float3 emissive; };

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
    return RayColors.SampleLevel(Repeat, float3(rayUv(RayTris[g.at.x + tri], b) * g.uv.xy, g.at.y), 0).a * g.color.a < g.emissive.w;
}

/** Is there anything on the way? */
bool blocked(float3 from, float3 dir, float len) {
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = max(len, 0.0);
    q.TraceRayInline(Rays, 0, 2, r);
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

/** The nearest surface; t < 0: none. */
RayHit trace(float3 from, float3 dir, float len) {
    RayQuery<RAY_FLAG_NONE> q;
    RayDesc r;
    r.Origin = from; r.Direction = dir; r.TMin = 0.0; r.TMax = len;
    q.TraceRayInline(Rays, 0, 1, r);
    while (q.Proceed())
        if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE && !rayGoesThrough(q.CandidateInstanceID(), q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics())) q.CommitNonOpaqueTriangleHit();
    RayHit h;
    h.t = -1.0; h.n = float3(0, 1, 0); h.base = 0.0; h.emissive = 0.0;
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return h;
    const RayThing g = RayThings[q.CommittedInstanceID()];
    const RayTri t = RayTris[g.at.x + q.CommittedPrimitiveIndex()];
    const float2 b = q.CommittedTriangleBarycentrics(), uv = rayUv(t, b) * g.uv.xy;
    const float3 n = rayNormal(t.n[0]) * (1.0 - b.x - b.y) + rayNormal(t.n[1]) * b.x + rayNormal(t.n[2]) * b.y;
    const float3x4 inv = q.CommittedWorldToObject3x4();
    h.n = normalize(mul(n, (float3x3)inv));                         // times the inverse transpose
    if (dot(h.n, dir) > 0.0) h.n = -h.n;
    h.t = q.CommittedRayT();
    float3 c = g.color.rgb;
    if (g.at.y != ~0u) c *= RayColors.SampleLevel(Repeat, float3(uv, g.at.y), 0).rgb;
    h.emissive = g.emissive.rgb;
    if (g.at.z != ~0u) h.emissive *= RayColors.SampleLevel(Repeat, float3(uv, g.at.z), 0).rgb;
    h.base = c * (1.0 - 0.6 * g.uv.z);                              // metal has no light of its own colour, but it mirrors its surroundings
    return h;
}

float lampAt(Light l, float3 d, float r) {
    const float x = r / l.pos.w;
    float a = saturate(1.0 - x * x * x * x);
    a = a * a / (r * r * 0.25 + 0.6);
    if (l.dir.w > 0.5) a *= smoothstep(l.cone.y, l.cone.x, dot(-d / max(r, 1e-4), l.dir.xyz));
    return a;
}

/** Two numbers for a pixel and a frame, well spread over both (R2 sequence on a noise that has no clumps). */
float2 spread(float2 px, float frame) {
    const float f = fmod(frame, 256.0);
    return frac(float2(ign(px, 0.0), ign(px.yx + 47.0, 0.0)) + f * float2(0.7548776662, 0.5698402910));
}
