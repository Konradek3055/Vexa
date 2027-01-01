// What the sun brings along from glass and liquids: their colour, and the pattern that their bends draw. A picture from where the sun stands (sunTintPs), with smaller ones of it for what is blurred.
// Layer 0: rgb how much of the light is left, a how high the first of them lies, in metres towards the sun (1000: none). Layer 1: rgb glass alone, a how much it throws the light about.
#ifndef TINT_HLSL
#define TINT_HLSL
bool tintAt(float3 w, out float2 uv, out float high, out float part) {
    uv = float2(dot(w, Tint[0].xyz) + Tint[0].w, dot(w, Tint[1].xyz) + Tint[1].w);
    high = Tint[2].z - dot(w, SunDir.xyz);
    const float2 rim = min(uv, 1.0 - uv);
    part = Tint[2].x * smoothstep(0.0, 0.06, min(rim.x, rim.y));
    return part > 0.0;
}
/** glass: that of glass alone. */
float3 sunTint(Texture2DArray tint, float3 w, float2 px, out float3 glass) {
    glass = 1.0;
    float2 uv;
    float high, part;
    if (!tintAt(w, uv, high, part)) return 1.0;
    // the sun is a disc, and glass made by hand is never even: the farther behind it, the softer. How far, says what lies over this place or close by
    const float turn = ign(px, Look.w) * 6.2831853;
    float gap = 0.0, rough = 0.0, over = 0.0;
    [unroll] for (int j = 0; j < 5; j++) {
        const float a = turn + j * 1.5707963;
        const float2 q = uv + (j < 4 ? float2(cos(a), sin(a)) * (0.09 * Tint[2].y) : 0.0);
        const float h = tint.SampleLevel(Point, float3(q, 0.0), 0).a;
        if (h > 500.0 || h < high + 0.012) continue;
        gap += h - high; rough += tint.SampleLevel(Point, float3(q, 1.0), 0).a; over += 1.0;
    }
    if (over <= 0.0) return 1.0;
    gap /= over; rough /= over;
    float2 size; float layers;
    tint.GetDimensions(size.x, size.y, layers);
    const float wide = min(gap * (0.0047 + 0.11 * rough), 0.8) * Tint[2].y, lod = max(log2(max(wide * size.x, 1.0)) - 1.2, 0.0);
    float3 sum = 0.0, alone = 0.0;
    [unroll] for (int k = 0; k < 6; k++) {
        const float a = turn + k * 2.39996;
        const float2 q = uv + float2(cos(a), sin(a)) * (sqrt((k + 0.5) / 6.0) * wide);
        const bool below = high < tint.SampleLevel(Point, float3(q, 0.0), 0).a - 0.012;
        sum += below ? tint.SampleLevel(Clamp, float3(q, 0.0), lod).rgb : 1.0;
        alone += below ? tint.SampleLevel(Clamp, float3(q, 1.0), lod).rgb : 1.0;
    }
    glass = lerp(1.0, alone / 6.0, part);
    return lerp(1.0, sum / 6.0, part);
}
/** The same for a point in the air: one look, for many of them lie behind each other. */
float3 sunTintAir(Texture2DArray tint, float3 w) {
    float2 uv;
    float high, part;
    if (!tintAt(w, uv, high, part)) return 1.0;
    const float h = tint.SampleLevel(Point, float3(uv, 0.0), 0).a;
    if (high >= h - 0.012) return 1.0;
    return lerp(1.0, tint.SampleLevel(Clamp, float3(uv, 0.0), h > 500.0 ? 0.0 : 2.0).rgb, part);
}
#endif
