// Where a line meets what is on the screen. TRACE(uv): the depth there, set by whoever includes this.
#ifndef TRACE_HLSL
#define TRACE_HLSL
/** Equal steps on the screen, so that nothing near is stepped over and nothing far is given up. uv: where; sure: less than 1 near the edge of the screen, where the next picture may not show it. */
bool meets(float3 from, float3 dir, float2 px, int steps, out float2 uv, out float sure) {
    uv = 0.0; sure = 0.0;
    const float4 c0 = mul(ViewProj, float4(from, 1.0)), dc = mul(ViewProj, float4(dir, 0.0));
    float len = 300.0;
    if (dc.w < 0.0) len = min(len, (c0.w - CamPos.w * 1.5) / -dc.w);
    if (c0.w <= CamPos.w || len <= 0.0) return false;
    const float4 c1 = c0 + dc * len;
    const float3 s0 = float3(toUv(c0.xy / c0.w), 1.0 / c0.w), s1 = float3(toUv(c1.xy / c1.w), 1.0 / c1.w);
    const float2 span = s1.xy - s0.xy;
    float cut = 1.0;
    if (span.x > 0.0) cut = min(cut, (1.0 - s0.x) / span.x); else if (span.x < 0.0) cut = min(cut, -s0.x / span.x);
    if (span.y > 0.0) cut = min(cut, (1.0 - s0.y) / span.y); else if (span.y < 0.0) cut = min(cut, -s0.y / span.y);
    const float3 e = lerp(s0, s1, saturate(cut));
    const float jitter = ign(px, Look.w);
    float before = 0.0;
    [loop] for (int k = 1; k <= steps; k++) {
        const float f = (k - 1.0 + jitter) / steps, t = f * f * 0.6 + f * 0.4;
        const float3 q = lerp(s0, e, t);
        const float ray = 1.0 / q.z;
        if (ray > distanceOf(TRACE(q.xy)) * 1.0005) {
            float lo = before, hi = t;
            [unroll] for (int j = 0; j < 5; j++) {
                const float mid = (lo + hi) * 0.5;
                const float3 m = lerp(s0, e, mid);
                if (1.0 / m.z > distanceOf(TRACE(m.xy))) hi = mid; else lo = mid;
            }
            const float3 m = lerp(s0, e, hi);
            const float hit = distanceOf(TRACE(m.xy)), gap = 1.0 / m.z - hit, went = abs(1.0 / m.z - 1.0 / lerp(s0, e, lo).z);
            if (gap < 0.12 + hit * 0.03 + went) {
                const float2 edge = smoothstep(0.0, 0.07, m.xy) * smoothstep(0.0, 0.07, 1.0 - m.xy);
                uv = m.xy; sure = edge.x * edge.y;
                return true;
            }
        }
        before = t;
    }
    return false;
}
#endif
