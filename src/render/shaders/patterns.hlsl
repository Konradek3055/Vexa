// Surfaces that are made of numbers: checkers, bricks, wood, stone. For what the camera sees (mesh.hlsl) and for what rays see (raylib.hlsl).
// p: metres in the object, n: its normal there.

float2 patternUv(float3 p, float3 n) { const float3 an = abs(n); return an.y > an.x && an.y > an.z ? p.xz : (an.x > an.z ? p.zy : p.xy); }
/** w: how much of the pattern lies in a pixel. Far away it melts into its average instead of flickering. */
float patternMask(int kind, float scale, float3 p, float3 n, float2 w) {
    const float2 uv = patternUv(p, n) * scale;
    const float far = saturate(max(w.x, w.y) * 1.5 - 0.2);
    float m = 0.0, mean = 0.5;
    if (kind == 1) { const float2 c = floor(uv); m = fmod(abs(c.x + c.y), 2.0); }
    else if (kind == 2) { const float2 g = abs(frac(uv) - 0.5); m = smoothstep(0.46 - max(w.x, w.y) * 0.5, 0.48 + max(w.x, w.y) * 0.5, max(g.x, g.y)); mean = 0.08; }
    else if (kind == 3) { m = fbm(p * scale * 2.0); }
    else if (kind == 4) { m = step(0.5, frac(uv.x)); }
    else if (kind == 5) { float2 b = uv * float2(1.0, 2.0); b.x += step(1.0, fmod(abs(floor(b.y)), 2.0)) * 0.5; const float2 g = frac(b); m = step(0.92, max(g.x, g.y)); mean = 0.15; }
    else if (kind == 6) { const float r = length(p.xz * scale * 3.0) + fbm(p * 4.0) * 2.0; m = smoothstep(0.3, 0.7, frac(r)) * 0.8 + fbm(p * float3(1.0, 12.0, 1.0)) * 0.2; }
    else if (kind == 8) { m = smoothstep(0.35, 0.75, fbm(p * scale * 1.7)); mean = 0.4; }
    else if (kind == 9) { m = smoothstep(0.4, 0.8, fbm(p * scale * 0.9)); mean = 0.35; }
    else if (kind == 10) { m = smoothstep(0.55, 0.85, fbm(p * scale * 2.4)); mean = 0.25; }
    else if (kind == 7) { const float2 g = abs(frac(uv) - 0.5); m = smoothstep(0.40, 0.46, max(g.x, g.y)) * 0.8 + hash13(floor(float3(uv, 0.0))) * 0.2; mean = 0.35; }
    return lerp(m, mean, kind == 3 ? 0.0 : far);
}

/** The body of a pattern: x height 0 … 1, y brightness, z how much rougher, w darkness in the gaps. */
float4 patternRelief(int kind, float scale, float3 p, float3 n) {
    const float3 an = abs(n);
    float2 uv = an.y > an.x && an.y > an.z ? p.xz : (an.x > an.z ? p.zy : p.xy);
    const float side = an.y > an.x && an.y > an.z ? 1.0 : an.x > an.z ? 2.0 : 3.0;
    uv *= scale;
    if (kind == 5) {
        float2 b = uv * float2(1.0, 2.0);
        b.x += step(1.0, fmod(abs(floor(b.y)), 2.0)) * 0.5;
        const float2 cell = floor(b), g = frac(b);
        const float edge = min(min(g.x, 0.92 - g.x) * 1.0, min(g.y, 0.92 - g.y) * 0.5);
        const float r = hash13(float3(cell, side)), grain = noise3(float3(uv * 26.0, side)) * 0.5 + noise3(float3(uv * 61.0, side)) * 0.3;
        const float body = smoothstep(0.0, 0.045, edge - 0.012 * noise3(float3(uv * 14.0, side)));
        return float4(body * (0.72 + 0.2 * r) + grain * 0.2, lerp(1.0, 0.72 + 0.46 * r, body) * (0.86 + 0.28 * grain), (1.0 - body) * 0.2 + grain * 0.12, (1.0 - body) * 0.55);
    }
    if (kind == 6) {
        // planks along x, the grain of the wood in them
        const float row = floor(uv.y * 1.6), across = frac(uv.y * 1.6), r = hash13(float3(row, side, 3.0));
        const float along = uv.x * 0.45 + r * 7.0, joint = abs(frac(along) - 0.5) * 2.0;
        const float edge = min(min(across, 1.0 - across) * 0.6, (1.0 - joint) * 1.1);
        const float body = smoothstep(0.0, 0.02, edge), r2 = hash13(float3(row, floor(along), side));
        const float fibre = noise3(float3(uv.x * 3.0 + r2 * 40.0, uv.y * 46.0, side)) * 0.6 + noise3(float3(uv.x * 9.0, uv.y * 130.0, side)) * 0.4;
        return float4(body * 0.8 + fibre * 0.14, lerp(0.35, (0.74 + 0.4 * r2) * (0.8 + 0.38 * fibre), body), (fibre - 0.5) * 0.25 + (1.0 - body) * 0.3, (1.0 - body) * 0.7);
    }
    if (kind == 7) {
        const float2 cell = floor(uv), g = abs(frac(uv) - 0.5);
        const float edge = 0.5 - max(g.x, g.y), r = hash13(float3(cell, side)), body = smoothstep(0.035, 0.075, edge);
        const float cloud = fbm(float3(uv * 2.6 + r * 19.0, side));
        return float4(body * (0.9 + 0.06 * r), lerp(0.75, (0.84 + 0.24 * r) * (0.86 + 0.28 * cloud), body), lerp(0.35, (cloud - 0.55) * 0.3 - 0.08, body), (1.0 - body) * 0.5);
    }
    if (kind == 8) {
        // natural stone: cells of a crooked grid
        const float2 q = uv + 0.22 * float2(noise3(float3(uv * 1.7, 1.0)), noise3(float3(uv * 1.7, 5.0)));
        const float2 id = floor(q), f = frac(q);
        float a = 9.0, b = 9.0, r = 0.0;
        [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
            const float2 o = float2(x, y), c = id + o;
            const float2 at = o + 0.5 + 0.36 * (float2(hash13(float3(c, 1.7)), hash13(float3(c, 6.1))) * 2.0 - 1.0);
            const float d = length(at - f);
            if (d < a) { b = a; a = d; r = hash13(float3(c, 9.4)); } else b = min(b, d);
        }
        const float body = smoothstep(0.03, 0.16, b - a), grain = fbm(float3(uv * 7.0, side + r * 9.0));
        return float4(body * (0.62 + 0.3 * r) + grain * 0.3, lerp(0.42, (0.7 + 0.5 * r) * (0.7 + 0.6 * grain), body), 0.1 * grain, (1.0 - body) * 0.7);
    }
    if (kind == 9) {
        // concrete: clouds, pores, seams of the boards
        const float cloud = fbm(float3(uv * 1.3, side)), fine = noise3(float3(uv * 38.0, side)), pore = smoothstep(0.8, 0.9, noise3(float3(uv * 21.0, side + 4.0)));
        const float2 g = abs(frac(uv * 0.5) - 0.5);
        const float seam = smoothstep(0.492, 0.498, max(g.x, g.y));
        return float4(0.8 - pore * 0.35 - seam * 0.5 + fine * 0.05, (0.78 + 0.42 * cloud) * (1.0 - 0.25 * pore) * (1.0 - 0.35 * seam), fine * 0.06, pore * 0.4 + seam * 0.4);
    }
    if (kind == 10) {
        // brushed metal plates with rivets
        const float2 cell = floor(uv), f = frac(uv), g = abs(f - 0.5);
        const float edge = 0.5 - max(g.x, g.y), r = hash13(float3(cell, side)), body = smoothstep(0.006, 0.022, edge);
        const float rivet = smoothstep(0.034, 0.02, length(g - 0.43)), brushed = noise3(float3(r > 0.5 ? uv.x * 4.0 : uv.x * 190.0, r > 0.5 ? uv.y * 190.0 : uv.y * 4.0, side));
        const float dirt = fbm(float3(uv * 3.1, side));
        return float4(body * 0.7 + rivet * 0.3 + brushed * 0.02, lerp(0.35, (0.9 + 0.12 * r) * (0.75 + 0.45 * dirt), body), (brushed - 0.5) * 0.16 + (1.0 - dirt) * 0.18, (1.0 - body) * 0.6);
    }
    const float a = fbm(p * scale * 5.0), b = noise3(p * scale * 34.0);           // noise: uneven ground
    return float4(a * 0.7 + b * 0.18, 0.84 + 0.3 * a, (b - 0.5) * 0.1, saturate(0.45 - a) * 0.6);
}
