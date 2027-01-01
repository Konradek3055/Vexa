// The light of small things that shine on a surface or in the air, one of them for every look: EMBERS is the buffer, hidden() says whether something stands between.
/** n: where the surface looks, 0 in the air. seed: a number by chance. */
float3 emberLight(float3 p, float3 n, float seed, float e) {
    const int count = emberCount(e), first = emberFirst(e);
    const bool air = dot(n, n) < 0.5;
    float sum = 0.0, far = 0.0;
    float3 best = 0.0, to = 0.0;
    [loop] for (int i = 0; i < count; i++) {
        const float3 d = EMBERS[first + i].pos.xyz - p;
        const float r = length(d), x = r / EMBERS[first + i].pos.w;
        if (x >= 1.0) continue;
        const float edge = (1.0 - x * x) * (1.0 - x * x), cosine = air ? 0.25 : saturate(dot(n, d) / max(r, 1e-4));
        const float3 give = EMBERS[first + i].color.rgb * (edge * cosine * 4.0 / PI / (r * r * 0.25 + EMBERS[first + i].cone.x));
        const float y = luma(give);
        if (y <= 1e-7) continue;
        sum += y;
        seed = frac(seed * 7.31 + 0.6180340);
        if (seed * sum <= y) { best = give / y; to = d / max(r, 1e-4); far = r - EMBERS[first + i].cone.y; }
    }
    if (sum <= 1e-6) return 0.0;
    const bool dark = far > 0.05 && hidden(p, n, to, max(far, 0.05));
    return dark ? 0.0 : best * sum;
}
