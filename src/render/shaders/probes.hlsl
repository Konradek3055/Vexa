// The light of rooms: points in the air around the camera that remember what light arrives from every side. Rays look at them wherever they hit something, so light goes on
// from surface to surface, also where the camera does not look. Two boxes of 16 × 8 × 16 points, a fine and a coarse one; the idea is that of "Dynamic Diffuse Global
// Illumination with Ray-Traced Irradiance Fields" (Majercik and others, 2019).
Texture2D ProbeLight : PASS(4);         // for every point a small map of all directions: the light, a: how many times it was measured
Texture2D ProbeFar : PASS(3);           // how far things are on average, the square of it
Texture2D ProbeAt : PASS(9);            // a pixel for every point: how far it moved out of its place, away from walls (parts of the distance between points); a: 1 when it is not inside of one

static const int3 PROBES = int3(16, 8, 16);
static const int LIGHT_SIZE = 8, FAR_SIZE = 12;         // with one pixel around for smooth reading

float2 foldDir(float3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); return n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); }
float3 unfoldDir(float2 e) {
    if (abs(e.x) > 1.0) e = float2(sign(e.x) * 2.0 - e.x, -e.y);                // the pixels around show the other side of the edge
    if (abs(e.y) > 1.0) e = float2(-e.x, sign(e.y) * 2.0 - e.y);
    float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y);
    if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}
int3 around3(int3 c) { return ((c % PROBES) + PROBES) % PROBES; }
/** Where a point has its map: places stay the same when the boxes move with the camera. */
int2 probeTile(int3 cell, int box) { const int3 c = around3(cell); return int2(c.x + c.y * PROBES.x, c.z + box * PROBES.z); }
float2 probeUv(int2 tile, float3 dir, int size) { return (tile * size + 1.0 + (foldDir(dir) * 0.5 + 0.5) * (size - 2)) / float2(PROBES.x * PROBES.y * size, PROBES.z * 2 * size); }

/** a: how sure it is. n: where the light is wanted from; face: the side of the surface, without bumps and round edges; v: towards the eye, `room`: how far nothing stands in that way. */
float4 probeBox(int box, float3 p, float3 n, float3 face, float3 v, float room) {
    const float gap = Probes[box].w;
    const float3 at = (p + face * (0.015 * gap) + v * min(0.3 * gap, room * 0.8)) / gap - 0.5, low = floor(at), f = at - low;
    const float3 from = p + (dot(face, face) > 0.0 ? face * (0.006 + room * 0.001) : 0.0) + v * min(0.12 * gap, room * 0.5);        // a little on the way to the eye, where nothing stands
    float3 sum = 0.0;
    float weight = 0.0, most = 0.0, doubt = 0.0;
    float3 least = 1e6;
    // where every point is doubted, as along the line where two walls meet, or where much of the light comes from doubted ones (the sun on the other side of a wall is a
    // hundred times brighter than the room), a ray to each of them tells which ones really see this place
    [loop] for (int look = 0; look < 2; look++) {
    [loop] for (int k = 0; k < 8; k++) {
        const int3 o = int3(k & 1, k >> 1 & 1, k >> 2);
        const int3 cell = (int3)low + o;
        if (any(cell < (int3)Probes[box].xyz) || any(cell >= (int3)Probes[box].xyz + PROBES)) continue;
        const int2 tile = probeTile(cell, box);
        const float4 moved = ProbeAt.Load(int3(tile, 0));
        if (moved.w < 0.5) continue;
        const float3 here = (cell + 0.5 + moved.xyz) * gap, t3 = lerp(1.0 - f, f, (float3)o);
        const float t = t3.x * t3.y * t3.z;
        const float3 toPoint = (at + 0.5) * gap - here;
        const float r = length(toPoint);
        const float3 m = ProbeFar.SampleLevel(Clamp, probeUv(tile, r > 1e-4 ? toPoint / r : n, FAR_SIZE), 0).xyz;
        const float side = dot(face, face) > 0.0 ? dot(normalize(here - p + face * 1e-4), face) * 0.5 + 0.5 : 1.0;
        float w = side * side + 0.05;
        // along a wall the average is a little short: that much more is no wall in between
        const float over = r - m.x * 1.04 - 0.05 * gap;
        most += w * t * (look == 0 ? 1.0 : 0.0);
        if (look == 1) { const float3 way = here - from; const float len = length(way); if (blocked(from, way / max(len, 1e-4), len - 0.01)) w *= 1e-8; }
        else if (over > 0.0) { const float vary = min(abs(m.x * m.x - m.y), 0.03 * gap * gap) + 0.0015 * gap * gap, c = vary / (vary + over * over); w *= max(c * c * c, 1e-8); }
        if (w < 0.2) w *= w * w * 25.0;                                          // hardly seen: not at all, or light would leak through walls
        const float behind = saturate(side * 2.0), b2 = behind * behind, b4 = b2 * b2;
        w = max(w, 1e-28) * t * max(b4 * b4, 1e-4);                              // points on the other side of the surface itself come last, also when every point is doubted
        const float4 l = ProbeLight.SampleLevel(Clamp, probeUv(tile, n, LIGHT_SIZE), 0);
        if (l.a <= 0.0) continue;
        sum += sqrt(max(l.rgb, 0.0)) * w;                                        // dark and bright points mix as the eye sees them
        weight += w;
        if (side > 0.45 && luma(l.rgb) < luma(least)) least = l.rgb;
        if (over > 0.0) doubt += luma(sqrt(max(l.rgb, 0.0))) * w;
    }
    if (look == 1 || (weight > 0.3 * most && doubt < 0.1 * luma(sum))) break;
    sum = 0.0; weight = 0.0;
    }
    if (weight < 1e-36) return 0.0;
    sum /= weight;
    if (weight < 1e-7 * most) sum = sqrt(min(least, sum * sum));                 // no point sees into this crack: as dark as the darkest of them, never the sun behind the wall
    // at the border softly over into the coarse box
    const float3 e = min(at - Probes[box].xyz, Probes[box].xyz + PROBES - 1.0 - at);
    return float4(sum * sum, saturate(min(e.x, min(e.y, e.z))));
}
/** The light that arrives at a surface from everything around it; `guess` where no point knows. */
float3 probeLight(float3 p, float3 n, float3 face, float3 v, float room, float3 guess) {
    if (Probes[0].w <= 0.0) return guess;
    const float4 a = probeBox(0, p, n, face, v, room);
    if (a.a >= 0.999) return a.rgb;
    const float4 b = probeBox(1, p, n, face, v, room);
    return lerp(lerp(guess, b.rgb, b.a), a.rgb, a.a);
}
