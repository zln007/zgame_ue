// Animated 2D hand-drawn cartoon brazier fire for Courtyard (Abbey).
// Composited strictly between lantern_body (Art) and lantern_front (Front)
// using the exact UV registration of masters/lantern.png.
// FlamePhase wraps seamlessly over 12 s; all frequencies are integer multiples.
const float PI2 = 6.28318530718;
float4 body = Texture2DSample(Art, ArtSampler, Coords);
float4 front = Texture2DSample(Front, FrontSampler, Coords);

// Fast exit for the tripod legs, moss, stone base and empty margins.
if (Coords.y > 0.46 || Coords.x < 0.27 || Coords.x > 0.73)
{
    return body;
}

float basePhase = frac(FlamePhase + PhaseSeed);
float T = basePhase * PI2;
float pulse = 0.5 + 0.30 * sin(14.0 * T) + 0.20 * sin(23.0 * T + 0.9);
float breath = 0.5 + 0.5 * sin(7.0 * T + 0.4);

// Flame coordinate space anchored at the charcoal rim inside the iron cage.
float u = Coords.x - 0.500;
float h = 0.382 - Coords.y;

// Smooth-min accumulator for organic cartoon flame tongues.
float k = 0.026;
float d = 10.0;
float dMid = 10.0;
float dCore = 10.0;

// 0: Main center tongue, 1: Left side tongue, 2: Right side tongue.
[unroll] for (int i = 0; i < 3; ++i)
{
    bool isMain = (i == 0);
    bool isLeft = (i == 1);
    float rootX = isMain ? 0.002 * sin(8.0 * T) : (isLeft ? -0.058 : 0.058);
    float H = isMain
        ? (0.312 + 0.020 * sin(9.0 * T) + 0.011 * sin(17.0 * T + 0.8))
        : (isLeft
            ? (0.210 + 0.022 * sin(11.0 * T + 1.7) + 0.010 * sin(19.0 * T + 0.3))
            : (0.202 + 0.022 * sin(13.0 * T + 3.6) + 0.010 * sin(21.0 * T + 1.4)));
    float baseW = isMain ? 0.100 : 0.062;
    float t = saturate(h / H);
    float over = max(0.0, h - H) + max(0.0, -h);

    // Gentle travelling S-wave matching the original Kingdom Rush curl.
    float bend;
    if (isMain)
    {
        bend = 0.028 * sin(10.0 * T - 6.8 * t)
             + 0.012 * sin(17.0 * T - 11.5 * t + 1.2)
             - 0.010 * t * t;
        bend *= pow(max(t, 1e-4), 1.20);
    }
    else if (isLeft)
    {
        bend = -0.020 * sin(t * 2.4)
             + 0.018 * t * sin(12.0 * T - 6.5 * t + 2.1)
             + 0.012 * t * t * cos(10.0 * T + 0.5);
    }
    else
    {
        bend = 0.020 * sin(t * 2.4)
             + 0.018 * t * sin(14.0 * T - 6.8 * t + 4.0)
             - 0.012 * t * t * cos(12.0 * T + 1.1);
    }

    // Classic Kingdom Rush teardrop width: plump belly above the band, smooth pointed tip.
    float env = sin(3.14159265 * pow(max(t, 1e-4), 0.58));
    float w = baseW * env * (1.0 - 0.14 * t) + (1.0 - t) * (1.0 - t) * 0.024 * baseW / 0.100;
    float dx = abs(u - (rootX + bend));
    float ti;
    if (h >= 0.0 && h <= H)
    {
        ti = dx - w;
    }
    else
    {
        float endW = (h > H) ? 0.001 : (baseW * 0.56);
        float ex = max(0.0, dx - endW);
        ti = sqrt(ex * ex + over * over);
    }

    // Smooth union across the three tongues.
    float m = saturate(0.5 + 0.5 * (d - ti) / k);
    d = lerp(d, ti, m) - k * m * (1.0 - m);

    // Mid amber tongue (full, lively, closely echoing the outer silhouette).
    float Hm = H * (isMain ? 0.80 : 0.74);
    float tm = saturate(h / Hm);
    float envm = sin(3.14159265 * pow(max(tm, 1e-4), 0.58));
    float wm = baseW * (isMain ? 0.68 : 0.54) * envm + (1.0 - tm) * (1.0 - tm) * 0.014;
    float overm = max(0.0, h - Hm) + max(0.0, -h);
    float tim = (h >= 0.0 && h <= Hm) ? (dx - wm) : sqrt(dx * dx + overm * overm);
    float mm = saturate(0.5 + 0.5 * (dMid - tim) / 0.018);
    dMid = lerp(dMid, tim, mm) - 0.018 * mm * (1.0 - mm);

    // Hot pale-yellow core tucked snugly inside the main flame and side roots.
    float Hc = H * (isMain ? 0.58 : 0.46);
    float tc = saturate(h / Hc);
    float envc = sin(3.14159265 * pow(max(tc, 1e-4), 0.60));
    float wc = baseW * (isMain ? 0.46 : 0.28) * envc + (1.0 - tc) * (1.0 - tc) * 0.009;
    float overc = max(0.0, h - Hc) + max(0.0, -h);
    float tic = (h >= 0.0 && h <= Hc) ? (dx - wc) : sqrt(dx * dx + overc * overc);
    float mc = saturate(0.5 + 0.5 * (dCore - tic) / 0.015);
    dCore = lerp(dCore, tic, mc) - 0.015 * mc * (1.0 - mc);
}

// 2 staggered rising flame licks / droplets (integer turn counts for exact 12 s loop).
// Never line up horizontally; gently swell as they detach and vanish well below v=0.
[unroll] for (int j = 0; j < 2; ++j)
{
    float turns = (j == 0) ? 9.0 : 11.0;
    float life = frac(basePhase * turns + j * 0.53);
    float side = (j == 0) ? -1.0 : 1.0;
    float dropH = (j == 0 ? 0.250 : 0.225) + life * 0.105;
    float drift = side * (0.018 + 0.044 * life)
                + 0.020 * sin(life * PI2 + T * (j == 0 ? 4.0 : 5.0) + j * 2.4);
    float rad = (j == 0 ? 0.021 : 0.018) * sin(3.14159265 * pow(max(life, 1e-4), 0.72));
    if (rad > 0.002)
    {
        float2 p = float2((u - drift) * 1.12, (h - dropH) * 0.76);
        float td = length(p) - rad;
        float md = saturate(0.5 + 0.5 * (d - td) / 0.014);
        d = lerp(d, td, md) - 0.014 * md * (1.0 - md);
        float tdm = length(p) - rad * 0.52;
        float mdm = saturate(0.5 + 0.5 * (dMid - tdm) / 0.008);
        dMid = lerp(dMid, tdm, mdm) - 0.008 * mdm * (1.0 - mdm);
    }
}

// Keep flame strictly above the lower charcoal edge and clear of outer bars.
float clipBottom = (Coords.y - 0.382);
float clipSide = abs(u) - 0.136;
d = max(d, clipBottom);
d = max(d, clipSide);
dMid = max(dMid, clipBottom);
dCore = max(dCore, clipBottom);

// Exact Kingdom Rush cel-shaded palette sampled from lantern.png (linear space).
float3 colOutline = float3(0.0931, 0.0080, 0.0012); // sRGB (86, 22, 4)
float3 colOuter   = float3(0.9734, 0.1221, 0.0000); // sRGB (252, 98, 0)
float3 colMid     = float3(0.9734, 0.4678, 0.0000); // sRGB (252, 182, 0)
float3 colCore    = float3(0.9734, 0.8469, 0.1779); // sRGB (252, 237, 117)

// Crisp ~1-texel anti-aliased cartoon edges (on 256x256, 1 texel ~= 0.0039 UV).
float aa = 0.0034;
float outLineW = 0.0082;
float flameA = 1.0 - smoothstep(-aa, aa * 0.5, d);
float outerFill = 1.0 - smoothstep(-outLineW - aa, -outLineW + aa, d);
float midFill   = 1.0 - smoothstep(-0.004 - aa, -0.004 + aa, dMid);
float coreFill  = 1.0 - smoothstep(-0.002 - aa, -0.002 + aa, dCore);

float3 flameRGB = colOutline;
flameRGB = lerp(flameRGB, colOuter, outerFill);
flameRGB = lerp(flameRGB, colMid, midFill);
flameRGB = lerp(flameRGB, colCore, coreFill);

// Layer 1: body (with subtle warm fire bounce on the inner back ring & bowl).
float3 outRGB = body.rgb;
float outA = body.a;
float innerMask = (1.0 - smoothstep(0.08, 0.17, abs(u))) * (1.0 - smoothstep(0.05, 0.24, abs(Coords.y - 0.30)));
float bodyLum = dot(body.rgb, float3(0.299, 0.587, 0.114));
// Gently warm the lit faces of the rear ring and charcoal without bleaching dark outlines.
float warmBody = smoothstep(0.03, 0.16, bodyLum) * innerMask * (0.12 + 0.14 * pulse) * body.a;
outRGB += float3(1.0, 0.38, 0.06) * warmBody * (0.65 + 0.35 * breath);

// Layer 2: animated cartoon flame (behind front spears/gold band, in front of rear ring).
float combA = flameA + outA * (1.0 - flameA);
outRGB = (flameRGB * flameA + outRGB * outA * (1.0 - flameA)) / max(combA, 1e-4);
outA = combA;

// Layer 3: front cage (spears, riveted gold band, charcoal bed) with subtle warm rim shimmer.
float3 frontRGB = front.rgb;
float frontLum = dot(frontRGB, float3(0.299, 0.587, 0.114));
float frontWarm = smoothstep(0.04, 0.18, frontLum)
                * (1.0 - smoothstep(0.11, 0.18, abs(u)))
                * smoothstep(0.22, 0.31, Coords.y) * (1.0 - smoothstep(0.39, 0.42, Coords.y));
frontRGB += float3(1.0, 0.42, 0.06) * frontWarm * (0.05 + 0.08 * pulse);

float finalA = front.a + outA * (1.0 - front.a);
outRGB = (frontRGB * front.a + outRGB * outA * (1.0 - front.a)) / max(finalA, 1e-4);

return float4(outRGB, finalA);
