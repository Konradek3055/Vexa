// Afterglow without rays: what has been seen of the world is remembered in two boxes of cells around the camera, usually half a metre and two metres wide: how bright the surface in
// a cell is, and where it looks. Light that bounces asks the screen first and then this memory, so that it also comes from behind the camera and from round the corner.
// The cells lie in a picture, 8 x 8 layers of 64 x 64 for each box, and stay at their place while the camera moves: one that is left behind becomes the one that comes into view.
#ifndef MEMORY_HLSL
#define MEMORY_HLSL
static float2 Gap = float2(0.5, 2.0);        // how wide a cell is; every pass that looks here sets it first

struct Box { float3 low; int3 first; float gap; int off; };
/** c: the lowest corner in the scene; w: the number of its cell, each axis within 256. */
Box boxOf(float4 c, int which) {
    Box b;
    b.low = c.xyz; b.gap = which ? Gap.y : Gap.x; b.off = which * 512;
    const int n = (int)c.w;
    b.first = int3(n & 255, n >> 8 & 255, n >> 16 & 255);
    return b;
}
int2 placeOf(Box b, int3 local) { const int3 t = (b.first + local) & 63; return int2(b.off + (t.z & 7) * 64 + t.x, (t.z >> 3) * 64 + t.y); }
/** So that a cell which is another one than it was is known. */
float markOf(Box b, int3 local) { const int3 n = (b.first + local) & 255; return (float)((n.x * 7 + n.y * 13 + n.z * 29) & 2047); }
bool within(int3 local) { return all(local >= 0) && all(local < 64); }

float2 foldWay(float3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); return n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); }
float3 unfoldWay(float2 e) { float3 n = float3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y); if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * float2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0); return normalize(n); }
/** Three numbers by chance, that have nothing to do with those of the neighbours: what is alike in cells side by side would be seen as stripes. */
float3 dice(int2 px, float frame, int k) {
    uint3 v = uint3((uint)px.x, (uint)px.y, (uint)frame * 64u + (uint)k) * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return float3(v >> 8u) / 16777216.0;
}
/** Beside the light that falls on a cell, in one number: out of how many rays (0-31), which cell it is, where its surface looks. */
float packFall(float many, float mark, float3 n) { const int2 e = int2(saturate(foldWay(n) * 0.5 + 0.5) * 15.0 + 0.5); return (float)((int)many | (int)mark << 5 | e.x << 16 | e.y << 20); }
float manyOf(float a) { return (float)((int)abs(a) & 31); }
/** The same for a cell with nothing but air in it: the light that comes through it from all sides. Less than 0, so that no surface takes it for its own. */
float packAir(float many, float mark) { return -(float)((int)many | (int)mark << 5); }
/** The light in the air at a place: what haze, smoke and drops show of it. r: three numbers from -0.5 to 0.5, so that many looks together show no cells. a 0 when it is not known. */
float4 airAt(Texture2D falls, float4 one, float4 two, float3 world, float3 r) {
    [loop] for (int m = 0; m < 2; m++) {
        const Box box = boxOf(m ? two : one, m);
        const int3 cell = int3(floor((world - box.low) / box.gap + r));
        if (!within(cell)) continue;
        const float4 f = falls.Load(int3(placeOf(box, cell), 0));
        const int a = (int)abs(f.a);
        if ((a & 31) == 0 || (a >> 5 & 2047) != (int)markOf(box, cell)) continue;
        return float4(f.rgb * (f.a > 0.0 ? 0.5 : 1.0), 1.0);             // a surface knows only one half of it
    }
    return 0.0;
}

/** The same, smooth from cell to cell: for what moves through them one by one. */
float4 airBetween(Texture2D falls, float4 one, float4 two, float3 world) {
    [loop] for (int m = 0; m < 2; m++) {
        const Box box = boxOf(m ? two : one, m);
        const float3 at = (world - box.low) / box.gap - 0.5, f = frac(at);
        float4 sum = 0.0;
        [loop] for (int k = 0; k < 8; k++) {
            const int3 e = int3(k & 1, k >> 1 & 1, k >> 2), cell = int3(floor(at)) + e;
            if (!within(cell)) continue;
            const float4 v = falls.Load(int3(placeOf(box, cell), 0));
            const int a = (int)abs(v.a);
            if ((a & 31) == 0 || (a >> 5 & 2047) != (int)markOf(box, cell)) continue;
            const float3 w = lerp(1.0 - f, f, float3(e));
            sum += float4(v.rgb * (v.a > 0.0 ? 0.5 : 1.0), 1.0) * (w.x * w.y * w.z + 1e-4);
        }
        if (sum.a > 0.0) return float4(sum.rgb / sum.a, 1.0);
    }
    return 0.0;
}

/** Small things that shine, sparks and fireflies as well as a crystal: behind the lamps in the same buffer. From the number that the renderer gives (E.w): how many and where the first one is. */
int emberCount(float w) { return (int)w >> 2 & 63; }
int emberFirst(float w) { return (int)w >> 8; }


/** The light of everything around on a surface; a 0 when it is not known. */
float4 fallsOn(Texture2D falls, float4 one, float4 two, float3 world, float3 n, float2 px, float frame) {
    float4 sum = 0.0;
    [loop] for (int m = 0; m < 2; m++) {
        const Box box = boxOf(m ? two : one, m);
        [loop] for (int k = 0; k < 5; k++) {                        // a little beside, so that no cells are seen; at last exactly here
            const float2 q = px + k * 17.3;
            float3 by = k < 4 ? float3(ign(q, frame), ign(q.yx + 19.0, frame), ign(q + 47.0, frame)) - 0.5 : 0.0;
            by = (by - n * dot(by, n)) * 1.6;
            const int3 cell = int3(floor((world - box.low) / box.gap + by - n * 0.02));
            if (!within(cell)) continue;
            const float4 f = falls.Load(int3(placeOf(box, cell), 0));
            const int a = (int)f.a, many = a & 31;
            if (many == 0 || (a >> 5 & 2047) != (int)markOf(box, cell) || f.a < 0.0 || dot(unfoldWay(float2(a >> 16 & 15, a >> 20 & 15) / 7.5 - 1.0), n) < 0.4) continue;
            sum += float4(f.rgb, 1.0) * min((float)many, 8.0);
        }
        if (sum.a > 0.0) return float4(sum.rgb / sum.a, 1.0);
    }
    return 0.0;
}
#endif
