// Snapdragon Game Super Resolution 2, the variant of two passes with pixel shaders, written over in HLSL for this engine: depth 1 is near here,
// the motion of every pixel is known, and colours without an upper limit are squeezed before they are compared.
// From https://github.com/SnapdragonStudios/snapdragon-gsr
//     Copyright (c) 2024, Qualcomm Innovation Center, Inc. All rights reserved.
//     SPDX-License-Identifier: BSD-3-Clause          (the whole text: third_party/LICENCES.txt)
#include "screen.hlsl"

float largest(float4 v) { return max(max(v.x, v.y), max(v.z, v.w)); }

/** How a pixel of the scene moved (as the nearest one around it did), and how much it was hidden a moment ago. T0 depth, T1 motion. A.x how wide the camera looks, in radians. */
float4 gsrMovePs(Full i) : SV_Target {
    const float2 texel = Screen.zw, at = i.uv - 0.5 * texel;
    const float4 a = T0.GatherRed(Clamp, at), b = T0.GatherRed(Clamp, at + float2(2.0 * texel.x, 0.0)), c = T0.GatherRed(Clamp, at + float2(0.0, 2.0 * texel.y)), d = T0.GatherRed(Clamp, at + 2.0 * texel);
    const float near = max(max(a.y, b.x), max(c.z, d.w)), e = largest(a);         // the four pixels in the middle: right below of a, left below of b …
    float hidden = 0.0;
    if (near > 1e-5) {
        const float gap = 1.37e-5 * A.x * length(Screen.xy) * near;
        const float4 far = float4(e, largest(b), largest(c), largest(d));
        hidden = saturate(1.0 - dot(saturate(gap / (abs(near - far) + 1.19e-7)), 0.25));
    }
    // the nearest of nine says how it moved
    const int2 px = int2(i.pos.xy);
    int2 from = px;
    float best = -1.0;
    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
        const int2 q = clamp(px + int2(x, y), 0, int2(Screen.xy) - 1);
        const float z = T0.Load(int3(q, 0)).r;
        if (z > best) { best = z; from = q; }
    }
    float2 motion = T1.Load(int3(from, 0)).xy;
    if (best <= 0.0) {                                                            // the sky only turns
        const float4 was = mul(PrevViewProj, float4(worldAt(i.uv, 0.5) - CamPos.xyz, 0.0));
        motion = i.uv - toUv(was.xy / was.w);
    }
    return float4(motion, hidden, 0.0);
}

float lanczos(float x) { const float y = x - 1.0, y2 = y * y; return (0.75 * y + y2) * y2; }

/** T0 this frame, T1 the picture so far, T2 what gsrMovePs wrote. A.x there is a last picture, A.y pixels of the result for one of the scene, A.zw how far the scene was moved in this frame, in its pixels; B.xy size of the result, B.z how much of a still picture stays although it does not fit. */
float4 gsrPs(Full i) : SV_Target {
    const float2 moved = saturate(i.uv + A.zw * Screen.zw);
    const int2 px = int2(moved * Screen.xy);
    const float3 m = T2.SampleLevel(Clamp, moved, 0).xyz;
    const float2 uv = saturate(i.uv - m.xy);
    const float hidden = m.z, fast = length(m.xy * B.xy) * 2.0;
    const float3 old = squeeze(max(T1.SampleLevel(Clamp, uv, 0).rgb, 0.0));
    const float bias = 0.5 * lerp(A.y, max(1.0, 0.3 + 0.3 * A.y), 0.25 * hidden), curve = lerp(-2.0, -3.0, saturate(fast * 0.02));
    const float2 off = float2(px) + 0.5 - A.zw - i.uv * Screen.xy;
    static const int2 STAR[5] = {int2(0, 1), int2(1, 0), int2(-1, 0), int2(0, 0), int2(0, -1)};
    float4 sum = 0.0;
    float3 lo = 1e9, hi = -1e9, mid = 0.0, dev = 0.0;
    float total = 0.0;
    [unroll] for (int k = 0; k < 5; k++) {
        const float3 c = squeeze(max(T0.Load(int3(clamp(px + STAR[k], 0, int2(Screen.xy) - 1), 0)).rgb, 0.0));
        const float2 o = off + float2(STAR[k]);
        const float r = dot(o, o), w = lanczos(saturate(r * bias * bias)), box = exp(r * curve);
        sum += float4(c * w, w);
        lo = min(lo, c); hi = max(hi, c);
        mid += c * box; dev += c * c * box; total += box;
    }
    mid /= total;
    dev = sqrt(abs(dev / total - mid * mid));
    float3 now = clamp(sum.rgb / (abs(sum.w) < 1e-5 ? 1e-5 : sum.w), lo - 0.075, hi + 0.075);
    const float weight = sum.w / 3.0;
    float base = 1.0 - hidden;
    base = min(base, lerp(base, weight * 10.0, saturate(10.0 * fast)));
    base = min(base, lerp(base, weight, saturate(fast * 0.05)));
    const float room = lerp(min(20.0, pow(A.y * A.y, 3.0)), 1.0, max(hidden, saturate(fast * 0.05)));
    hi = min(hi, mid + dev * room);
    lo = max(lo, mid - dev * room);
    const float stays = any(lo > old) || any(old > hi) ? (fast > 1e-3 ? 0.0 : B.z) : 1.0;
    const float3 kept = lerp(clamp(old, lo, hi), old, stays);
    base = lerp(min(base, 0.1), base, stays);
    const float part = saturate(weight / max(base + weight, 1.19e-7) + (A.x < 0.5 ? 1.0 : 0.0));
    return float4(unsqueeze(max(lerp(kept, now, part), 0.0)), 0.0);
}
