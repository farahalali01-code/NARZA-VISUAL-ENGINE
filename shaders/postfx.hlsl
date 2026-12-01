// NARZA Visual Engine - post-processing shaders (original work, MIT).
// Passes: PSDown (threshold + downsample), PSBlurH / PSBlurV (9-tap gaussian via 5 bilinear taps), PSComposite.
// Root constants (b0): A,B,C,D (see Renderer::FillConstants).
cbuffer CB : register(b0) {
    float4 A;  // x = exposure multiplier (2^EV), y = contrast, z = saturation, w = tonemap strength
    float4 B;  // x = temperature, y = tint, z = vignette, w = sharpen
    float4 C;  // x = bloom intensity, y = bloom threshold, z = tonemap mode, w = bloom enabled (composite) / divisor (PSDown)
    float4 D;  // xy = texel size of T0, z = 1 if backbuffer view is *_SRGB (data already linear), w = aspect ratio
};
Texture2D<float4> T0 : register(t0);
Texture2D<float4> T1 : register(t1);
SamplerState Lin : register(s0);

struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
    o.uv = uv;
    return o;
}

float3 SrgbToLinear(float3 c) {
    return (c <= 0.04045) ? (c / 12.92) : pow((max(c, 0) + 0.055) / 1.055, 2.4);
}
float3 LinearToSrgb(float3 c) {
    c = saturate(c);
    return (c <= 0.0031308) ? (c * 12.92) : (1.055 * pow(c, 1.0 / 2.4) - 0.055);
}
float3 Decode(float3 c) { return D.z > 0.5 ? c : SrgbToLinear(c); }
float3 Encode(float3 c) { return D.z > 0.5 ? saturate(c) : LinearToSrgb(c); }
float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

float3 SampleLin(float2 uv) { return Decode(T0.SampleLevel(Lin, uv, 0).rgb); }

// ---- bloom chain (operates in linear light) ----
float4 PSDown(VSOut i) : SV_Target {
    float2 o = D.xy * (C.w * 0.25);  // source texels; C.w = divisor
    float3 s = SampleLin(i.uv + float2(-o.x, -o.y)) + SampleLin(i.uv + float2(o.x, -o.y)) +
               SampleLin(i.uv + float2(-o.x, o.y)) + SampleLin(i.uv + float2(o.x, o.y));
    s *= 0.25;
    float w = saturate((Luma(s) - C.y) / max(1.0 - C.y, 1e-3));
    return float4(min(s * w, 4.0), 1);
}

float3 Blur(float2 uv, float2 dir) {
    static const float off[3] = {0.0, 1.3846153846, 3.2307692308};
    static const float wt[3] = {0.2270270270, 0.3162162162, 0.0702702703};
    float3 r = T0.SampleLevel(Lin, uv, 0).rgb * wt[0];
    [unroll] for (int k = 1; k < 3; ++k) {
        r += T0.SampleLevel(Lin, uv + dir * off[k], 0).rgb * wt[k];
        r += T0.SampleLevel(Lin, uv - dir * off[k], 0).rgb * wt[k];
    }
    return r;
}
float4 PSBlurH(VSOut i) : SV_Target { return float4(Blur(i.uv, float2(D.x, 0)), 1); }
float4 PSBlurV(VSOut i) : SV_Target { return float4(Blur(i.uv, float2(0, D.y)), 1); }

// ---- tone curves (input linear, expected ~[0,1+]) ----
float3 Aces(float3 x) { return (x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14); }

float4 PSComposite(VSOut i) : SV_Target {
    float3 L = SampleLin(i.uv);

    // sharpen: unsharp mask against 4 neighbours, clamped to local range to avoid ringing
    if (B.w > 0.001) {
        float3 n0 = SampleLin(i.uv + float2(D.x, 0)), n1 = SampleLin(i.uv - float2(D.x, 0));
        float3 n2 = SampleLin(i.uv + float2(0, D.y)), n3 = SampleLin(i.uv - float2(0, D.y));
        float3 mn = min(min(n0, n1), min(n2, n3)), mx = max(max(n0, n1), max(n2, n3));
        float3 blur = (n0 + n1 + n2 + n3) * 0.25;
        float3 sh = L + (L - blur) * (B.w * 2.0);
        L = clamp(sh, min(mn, L), max(mx, L));
    }

    if (C.w > 0.5) L += T1.SampleLevel(Lin, i.uv, 0).rgb * C.x;  // bloom (T1 = blurred chain, already linear)

    L *= A.x;  // exposure

    // white balance
    L *= float3(1.0 + 0.20 * B.x + 0.05 * B.y, 1.0 - 0.15 * B.y, 1.0 - 0.20 * B.x + 0.05 * B.y);

    // contrast about mid-grey (0.18)
    L = pow(max(L, 1e-5) / 0.18, A.y) * 0.18;

    // tone curve, blended by strength; filmic is renormalised so 1.0 maps to 1.0
    if (C.z > 0.5 && A.w > 0.001) {
        float3 T;
        if (C.z < 1.5) {
            T = Aces(L) / Aces(float3(1, 1, 1)).x;
        } else {
            float3 g = saturate(pow(max(L, 0), 1.0 / 2.2));
            g = g * g * (3.0 - 2.0 * g);  // smoothstep S-curve in perceptual space
            T = pow(g, 2.2);
        }
        L = lerp(L, T, A.w);
    }

    // saturation
    L = lerp(Luma(L).xxx, L, A.z);

    // vignette (aspect-corrected)
    if (B.z > 0.001) {
        float2 p = (i.uv - 0.5) * float2(D.w, 1.0) * 1.4142;
        float v = smoothstep(0.35, 1.25, length(p));
        L *= 1.0 - B.z * v * v;
    }
    return float4(Encode(L), 1);
}
