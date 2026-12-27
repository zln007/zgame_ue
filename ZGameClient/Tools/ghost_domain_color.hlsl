// Pure-circular obsidian red-black ghost domain with a slowly rotating ornate gothic rune ring
// and flowing domain-warped crimson ghost-qi for 半神御鬼者 (2013) 多重鬼域 (3079).
// No screen refraction distortion.
// Coords: normalized 2D offset from caster foot in units of MaxWorldR (disc mesh extends to 1.12).
// State: r = ExpandFrac [0..1], g = Alpha [0..1], b = CoreFrac.
struct DomainNoise
{
    float hash(float2 p)
    {
        float3 v = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
        v += dot(v, v.yzx + 33.33);
        return frac((v.x + v.y) * v.z);
    }
    float noise(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(hash(i), hash(i + float2(1.0, 0.0)), f.x),
                    lerp(hash(i + float2(0.0, 1.0)), hash(i + 1.0), f.x), f.y);
    }
    float fbm(float2 p)
    {
        float2x2 rot = float2x2(1.62, -1.18, 1.18, 1.62);
        float a = noise(p);
        p = mul(rot, p) + 13.7;
        a += 0.52 * noise(p);
        p = mul(rot, p) + 5.1;
        return a + 0.26 * noise(p);
    }
    float runeSeg(float2 uv, float2 a, float2 b, float w)
    {
        float2 pa = uv - a;
        float2 ba = b - a;
        float h = saturate(dot(pa, ba) / max(1e-5, dot(ba, ba)));
        float d = length(pa - ba * h);
        return 1.0 - smoothstep(w * 0.48, w, d);
    }
    float runeGlyph(float2 uv, float id)
    {
        float h1 = hash(float2(id, 1.7));
        float h2 = hash(float2(id, 5.3));
        float h3 = hash(float2(id, 9.1));
        float h4 = hash(float2(id, 13.4));
        float h5 = hash(float2(id, 17.8));
        float g = 0.0;
        // Central stem or slanted spine
        float sx = lerp(0.32, 0.68, h1);
        float ex = (h2 > 0.5) ? sx : lerp(0.28, 0.72, h3);
        g = max(g, runeSeg(uv, float2(sx, 0.20), float2(ex, 0.80), 0.072));
        // Upper crossbar / chevron
        g = max(g, runeSeg(uv, float2(0.22, lerp(0.22, 0.40, h2)), float2(0.78, lerp(0.22, 0.44, h4)), 0.068));
        // Lower hook or diagonal slash
        if (h3 > 0.28)
            g = max(g, runeSeg(uv, float2(lerp(0.22, 0.42, h4), lerp(0.56, 0.76, h1)),
                                   float2(lerp(0.58, 0.80, h5), lerp(0.46, 0.78, h2)), 0.066));
        // Optional accent tick or side bar
        if (h5 > 0.45)
            g = max(g, runeSeg(uv, float2(lerp(0.24, 0.44, h1), lerp(0.34, 0.62, h3)),
                                   float2(lerp(0.54, 0.76, h2), lerp(0.58, 0.80, h4)), 0.060));
        return g;
    }
};

DomainNoise dn;
float expand = saturate(State.r);
float alpha = saturate(State.g);
float coreR = clamp(State.b, 0.06, 0.42);
float t = DomainClock;
float mobile = saturate(MobileFlag);

float2 p = Coords;
float r = length(p);
// Keep derivative calculation outside branches for cross-platform HLSL safety (no fwidth(ang) seam).
float pixel = clamp(fwidth(r), 0.005, 0.065);
float ang = atan2(p.y, p.x);

// 1. Expanding circular abyssal boundary (0..740 ms).
float frontR = lerp(coreR * 0.58, 1.00, expand);
float insideMask = 1.0 - smoothstep(frontR - 0.028, frontR + 0.010, r);
// Gentle in-place breathing of the dark core (zero rotation).
float holeR = coreR * (0.86 + 0.03 * sin(t * 2.4));

float expandActive = 1.0 - smoothstep(0.70, 0.98, expand);
float frontDist = r - frontR;
float frontSwallow = exp2(-max(0.0, -frontDist) * 3.8) * step(frontDist, 0.018) * expandActive;
float frontRing = exp2(-abs(frontDist) / max(0.008, pixel * 1.45)) * expandActive;
float frontHalo = exp2(-20.0 * abs(frontDist)) * expandActive;

// 2. Slowly rotating ornate gothic circular rune ring revealed as the domain reaches its boundary.
float rimSettled = smoothstep(0.60, 0.98, expand);
float ringAng = ang + t * 0.28;
float cardinal4 = pow(abs(cos(ringAng * 2.0)), 14.0);
float minor8 = pow(abs(cos(ringAng * 4.0)), 8.0);
float outerR = 0.985 + 0.016 * minor8 + 0.078 * cardinal4;

float ringOuterMask = (1.0 - smoothstep(outerR - pixel * 1.1, outerR + pixel * 0.9, r)) * rimSettled;
float ringInnerEdge = smoothstep(0.862 - pixel, 0.862 + pixel, r);
float ringBandMask = ringOuterMask * ringInnerEdge;

// Crisp metallic inner & outer ring bevels + subtle cardinal diamond tips.
float innerBevel = exp2(-abs(r - 0.876) / max(0.006, pixel * 1.1)) * rimSettled;
float outerBevel = exp2(-abs(r - (outerR - 0.012)) / max(0.006, pixel * 1.1)) * rimSettled;
float midFrame = exp2(-abs(r - 0.978) / max(0.005, pixel * 0.9)) * rimSettled;
float diamondTip = smoothstep(0.008, 0.0, abs(r - 1.028) * 0.72 + (1.0 - cardinal4) * 0.14) * rimSettled;

// 32 carved occult runes rotating smoothly with the outer gothic ring in r in [0.892, 0.968].
float ang01 = frac(ringAng * 0.15915494);
float cell = floor(ang01 * 32.0);
float cellU = frac(ang01 * 32.0);
float cellV = saturate((r - 0.892) / 0.076);
float runeBand = smoothstep(0.888, 0.896, r) * (1.0 - smoothstep(0.964, 0.972, r));
float runeShimmer = 0.82 + 0.18 * sin(t * 2.2 + cell * 1.73);
float runeMask = dn.runeGlyph(float2(cellU, cellV), cell) * runeBand * rimSettled;
// Faint divider diamonds between adjacent runes.
float divU = min(cellU, 1.0 - cellU);
float divMask = (1.0 - smoothstep(0.03, 0.07, divU + abs(cellV - 0.5) * 0.85)) * runeBand * rimSettled;

// 3. Flowing ghostly teal-cyan ground mist & undulating ghost-qi currents (Cartesian domain-warped FBM).
float2 q = float2(dn.fbm(p * 3.1 + float2(t * 0.28, t * 0.62)),
                  dn.fbm(p * 3.1 + float2(5.2 - t * 0.24, -t * 0.54)));
float2 w = q;
if (mobile < 0.5)
{
    w = float2(dn.fbm(p * 4.4 + 1.55 * q + float2(1.7 + t * 0.36, -t * 0.68)),
               dn.fbm(p * 4.4 + 1.55 * q + float2(8.3 - t * 0.30, t * 0.58)));
}
float mist = dn.fbm(p * 3.6 + 1.3 * w);
float mistInnerMask = smoothstep(holeR * 0.72, 0.34, r) * (1.0 - smoothstep(0.835, 0.895, r));
float mistCurl = smoothstep(0.62, 1.42, mist) * mistInnerMask;
float mistFine = smoothstep(0.92, 1.58, mist) * mistInnerMask;
float qiWave = sin(r * 10.5 - t * 2.1 + w.x * 4.2 + q.y * 3.0);
float qiFlow = pow(saturate(0.5 + 0.5 * qiWave), 4.2) * smoothstep(0.45, 1.25, mist) * mistInnerMask;
// Soft inner mist bank hugging right inside the rune ring.
float rimMistBank = exp2(-18.0 * abs(r - 0.848)) * (0.62 + 0.38 * smoothstep(0.42, 1.25, mist)) * rimSettled;
// Gentle non-rotating core breathing rim (soft, no harsh bullseye).
float coreMask = 1.0 - smoothstep(holeR - pixel * 2.0, holeR + 0.11, r);
float coreBreath = exp2(-14.0 * abs(r - holeR)) * (0.45 + 0.15 * sin(t * 2.4));

// Linear RGB palette switched by ColorMode: 0 = ghostly jade-cyan, 1 = obsidian red-black
// (minimal G/B in red mode so bright daylight stone never washes crimson into salmon-pink).
float redMode = saturate(ColorMode);
float3 voidCol = lerp(float3(0.0008, 0.0040, 0.0050), float3(0.0012, 0.0002, 0.0008), redMode);
float3 abyssCol = lerp(float3(0.004, 0.030, 0.032), float3(0.022, 0.0008, 0.0020), redMode);
float3 ringDarkCol = lerp(float3(0.008, 0.036, 0.036), float3(0.014, 0.0020, 0.0035), redMode);
float3 ringEdgeCol = lerp(float3(0.11, 0.36, 0.31), float3(0.32, 0.018, 0.022), redMode);
float3 crimsonCol = lerp(float3(0.022, 0.58, 0.46), float3(0.76, 0.005, 0.008), redMode);
float3 scarletCol = lerp(float3(0.065, 0.86, 0.78), float3(1.00, 0.024, 0.012), redMode);
float3 emberCol = lerp(float3(0.58, 1.00, 0.94), float3(1.00, 0.56, 0.34), redMode);

// Deep obsidian pool base inside r < 0.88 for crisp red-black contrast on daylight stone.
float edgePoolDark = smoothstep(0.60, 0.88, r);
float baseShroud = lerp(0.88 + 0.05 * edgePoolDark + 0.04 * mistCurl, 0.94, expandActive * 0.45);
float innerDarkAlpha = lerp(0.97, saturate(baseShroud + 0.14 * frontSwallow), 1.0 - coreMask * 0.65);

float3 glowRGB = lerp(voidCol, abyssCol, (0.28 + 0.72 * mistCurl) * (1.0 - coreMask * 0.72));
glowRGB += lerp(abyssCol, crimsonCol, 0.68) * mistCurl * lerp(0.32, 0.24, expandActive);
glowRGB += lerp(crimsonCol, scarletCol, 0.58) * mistFine * 0.42 * (1.0 - expandActive * 0.35);
glowRGB += lerp(crimsonCol, scarletCol, 0.65) * qiFlow * 0.44 * (1.0 - expandActive * 0.40);
glowRGB += lerp(crimsonCol, scarletCol, 0.42) * rimMistBank * 0.52;
glowRGB += crimsonCol * coreBreath * 0.32;

// Expanding circular shockfront glow in blood-crimson/ember.
glowRGB += crimsonCol * frontHalo * 0.68;
glowRGB += lerp(scarletCol, emberCol, saturate(frontRing * 0.62)) * frontRing * 1.35;

// Composite the slowly rotating ornate gothic rune ring cleanly over the pool edge.
float3 ringCol = ringDarkCol;
ringCol = lerp(ringCol, ringEdgeCol, saturate(innerBevel * 0.82 + outerBevel * 0.92 + midFrame * 0.42 + diamondTip * 0.65));
ringCol += lerp(crimsonCol, scarletCol, 0.55) * (innerBevel * 0.24 + outerBevel * 0.18 + divMask * 0.32 + diamondTip * 0.55);
ringCol += lerp(scarletCol, emberCol, 0.48) * runeMask * runeShimmer * 1.40;
glowRGB = lerp(glowRGB, ringCol, ringBandMask);

float shapeMask = max(insideMask, ringOuterMask);
float poolAlpha = innerDarkAlpha * insideMask;
float ringAlpha = ringBandMask * 0.96;
float totalAlpha = saturate(max(max(poolAlpha, ringAlpha), 0.40 * max(max(glowRGB.r, glowRGB.g), glowRGB.b)));
float finalAlpha = totalAlpha * shapeMask * alpha;
float3 outRGB = glowRGB / max(0.04, totalAlpha);
return float4(outRGB, finalAlpha);
