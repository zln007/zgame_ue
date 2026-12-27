// Volumetric cosmic Void Rift (虚空裂缝) shader for 御鬼者 / 半神御鬼者 (2013) 瞬杀 (3075).
// Tuned in UE LINEAR color space for bright stone backgrounds: deep pitch-black swirling singularity,
// rich dark-indigo/violet/magenta nebula, slender organic jagged vertical tear silhouette,
// razor-sharp electric-cyan branching lightning tendrils, subtle concentric ripple rings,
// and moody swirling dark-violet/teal void smoke.
// Coords: local 2D UV in roughly [-1.35..1.35, -1.45..1.45], +Y up.
// State:  r = Phase [0..1], g = Advanced [0/1], b = SeedFrac [0..1].
// FlowDir: float scalar from VertexColor.A (0.25=depart suction, 0.75=arrive burst).
struct VoidRiftNoise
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
        a += 0.26 * noise(p);
        p = mul(rot, p) + 9.3;
        return a + 0.13 * noise(p);
    }
    // Delicate, sharp organic branching lightning tendril radiating outward from tear cusps.
    float bolt(float2 p, float2 dir, float len, float seed, float width, float t, float jag)
    {
        float2 perp = float2(-dir.y, dir.x);
        float along = dot(p, dir);
        float across = dot(p, perp);
        float u = along / max(0.01, len);
        float mask = smoothstep(-0.02, 0.05, u) * (1.0 - smoothstep(0.62, 1.0, u));
        float env = sin(saturate(u) * 3.14159);
        float bend = (fbm(float2(u * 5.2 + seed * 11.3, t * 1.8 + seed * 5.7)) - 0.90) * jag * (0.25 + 0.75 * env);
        float fine = (noise(float2(u * 15.0 - t * 3.2, seed * 19.1)) - 0.5) * jag * 0.30 * env;
        float dist = abs(across - bend - fine);
        float core = exp2(-dist / max(0.0038, width * (0.42 + 0.58 * (1.0 - u))));
        float halo = exp2(-dist / max(0.011, width * 2.7));
        return mask * (core + 0.28 * halo);
    }
    // Crisp pinpoint cosmic starlight motes.
    float stars(float2 uv, float density, float seed)
    {
        float2 id = floor(uv);
        float2 f = frac(uv) - 0.5;
        float h = hash(id + seed * 37.1);
        float2 off = (float2(hash(id + 12.4), hash(id + 49.7)) - 0.5) * 0.62;
        float d = length(f - off);
        float spark = exp2(-d * d * 260.0) * smoothstep(density, 1.0, h);
        float cross = exp2(-(abs(f.x - off.x) * 44.0 + abs(f.y - off.y) * 8.0)) * smoothstep(density + 0.14, 1.0, h);
        float cross2 = exp2(-(abs(f.y - off.y) * 44.0 + abs(f.x - off.x) * 8.0)) * smoothstep(density + 0.14, 1.0, h);
        return spark + 0.45 * (cross + cross2);
    }
};

VoidRiftNoise vn;
float phase = saturate(State.r);
float adv = saturate(State.g);
float seed = State.b;
float flowDir = FlowDir > 0.5 ? 1.0 : -1.0; // +1 arrive burst, -1 depart suction
float isArrive = step(0.5, FlowDir);
float mouthWide = lerp(1.0, 1.42, isArrive);
float spindleExp = lerp(1.95, 1.58, isArrive);
float t = phase * 3.8 * flowDir + seed * 6.28318;

float2 p = Coords;
float r = length(p);
float rSafe = max(0.001, r);
float2 n = p / rSafe;
float ang = atan2(p.y, p.x + 1e-5);
// Keep derivative outside branches for cross-platform HLSL safety.
float px = clamp(fwidth(r), 0.004, 0.05);

// Smooth radial quad-edge mask so the rectangular quad border is 100% invisible.
float edgeDist = length(p * float2(0.78, 0.74));
float edgeMask = 1.0 - smoothstep(0.76, 1.08, edgeDist);

// 4-stage lifecycle matching reference: hairline crack web -> opening tear -> hero vortex -> dark smoke tail.
float crackGrow = smoothstep(0.0, 0.18, phase) * (1.0 - smoothstep(0.66, 0.92, phase));
float riftOpen = smoothstep(0.08, 0.34, phase) * (1.0 - smoothstep(0.62, 0.88, phase));
float smokeTail = smoothstep(0.18, 0.42, phase) * (1.0 - smoothstep(0.76, 1.00, phase));
float fadeOut = 1.0 - smoothstep(0.82, 1.00, phase);
float masterFade = smoothstep(0.0, 0.04, phase) * fadeOut;

// Slender tall organic serrated vertical tear silhouette (matches reference proportions closely).
float yNorm = clamp(p.y / (0.98 + 0.34 * riftOpen), -1.0, 1.0);
float yAbs = abs(yNorm);
float spindleBase = pow(max(0.0, 1.0 - yAbs * yAbs), spindleExp) * (0.045 + 0.255 * riftOpen) * mouthWide;
// Sharp asymmetric jagged lateral spikes radiating off the vertical tear.
float sideCusp = 0.0;
sideCusp += exp2(-pow((p.y - 0.14) / 0.068, 2.0)) * 0.13;
sideCusp += exp2(-pow((p.y + 0.20) / 0.072, 2.0)) * 0.14;
sideCusp += exp2(-pow((p.y - 0.48) / 0.055, 2.0)) * 0.075;
sideCusp += exp2(-pow((p.y + 0.52) / 0.055, 2.0)) * 0.075;
sideCusp *= lerp(1.0, 1.22, isArrive);
float edgeWarp = (vn.fbm(float2(p.y * 5.2 + seed * 17.0, t * 0.30)) - 0.88) * 0.09;
float edgeJagged = (vn.noise(float2(p.y * 16.0 - seed * 9.0, sign(p.x) * 3.1 + t * 0.5)) - 0.5) * 0.075;
float halfW = max(0.006, (spindleBase + sideCusp * riftOpen + (edgeWarp + edgeJagged) * (0.35 + 0.65 * riftOpen)) * (1.0 - smoothstep(0.76, 1.0, yAbs)));
float verticalTipMask = 1.0 - smoothstep(0.84 + 0.32 * riftOpen, 1.02 + 0.34 * riftOpen, abs(p.y));
float tearSDF = (abs(p.x) - halfW) / 0.65;
float insideTear = (1.0 - smoothstep(-0.030 - px, 0.025 + px, tearSDF)) * verticalTipMask;
float lipDist = abs(tearSDF);
float tearLip = exp2(-lipDist / max(0.012, 0.026 + 0.014 * riftOpen)) * verticalTipMask * smoothstep(0.02, 0.20, riftOpen + crackGrow * 0.45);
float tearBloom = exp2(-lipDist * 10.5) * verticalTipMask * (0.30 + 0.70 * riftOpen);

// Deep swirling black-hole singularity + cosmic spiral nebula inside the slender vertical tear.
float2 holeP = p * float2(1.05, 0.92);
float holeDist = length(holeP);
float holeR = (0.045 + 0.145 * riftOpen) * lerp(1.0, 1.32, isArrive) * (1.0 + 0.06 * sin(t * 2.6));
float outHole = max(0.0, holeDist - holeR);
float twist = 3.15 * log(1.0 + 7.5 * outHole) - t * 0.95;
float si, co;
sincos(twist, si, co);
float2 sp = float2(co * n.x - si * n.y, si * n.x + co * n.y);
float nebulaA = vn.fbm(sp * (2.9 + 2.4 * outHole) + float2(t * 0.30, -t * 0.22));
float nebulaB = vn.fbm(sp * (5.8 + 3.2 * outHole) + float2(nebulaA * 1.6, outHole * 3.0));
float spiralArm = pow(saturate(sin(ang * 2.0 + twist * 1.25) * 0.5 + 0.5), 2.8);
float eyeCore = 1.0 - smoothstep(holeR * 0.46, holeR * 1.12 + px, holeDist);
float eyeRing = exp2(-abs(holeDist - holeR) / 0.040) * riftOpen;

// Twinkling interior void stars (suppressed inside the pitch-black singularity eye).
float starField = vn.stars(p * 12.5 + float2(sin(t * 0.3) * 0.18, cos(t * 0.25) * 0.18), 0.87, seed);
float starField2 = vn.stars(p * 20.5 + float2(t * 0.10, -t * 0.10), 0.90, seed + 0.41);
float voidStars = (starField * 1.1 + starField2 * 0.75) * insideTear * (1.0 - eyeCore);

// Subtle translucent concentric dimensional ripple rings behind the rift.
float ringR1 = 0.46 + 0.22 * phase;
float ringR2 = 0.66 + 0.28 * phase;
float ring1 = exp2(-abs(length(p * float2(1.0, 0.88)) - ringR1) / 0.011) * riftOpen;
float ring2 = exp2(-abs(length(p * float2(1.0, 0.88)) - ringR2) / 0.009) * riftOpen * 0.65;
float ripples = (ring1 + ring2) * (1.0 - smoothstep(0.88, 1.18, r));

// Razor-sharp electric-cyan branching lightning tendrils radiating from tear cusps.
float bolts = 0.0;
bolts += vn.bolt(p - float2(-0.08,  0.14), normalize(float2(-0.97,  0.18)), 0.76 + 0.24 * riftOpen, seed + 0.11, 0.0085, t, 0.24);
bolts += vn.bolt(p - float2( 0.08,  0.10), normalize(float2( 0.96, -0.15)), 0.78 + 0.24 * riftOpen, seed + 0.27, 0.0085, t, 0.25);
bolts += vn.bolt(p - float2(-0.06, -0.18), normalize(float2(-0.92, -0.32)), 0.66 + 0.22 * riftOpen, seed + 0.43, 0.0080, t, 0.22);
bolts += vn.bolt(p - float2( 0.06, -0.20), normalize(float2( 0.90,  0.34)), 0.68 + 0.22 * riftOpen, seed + 0.61, 0.0080, t, 0.22);
bolts += vn.bolt(p - float2( 0.00,  0.38), normalize(float2( 0.10,  0.99)), 0.68 + 0.22 * riftOpen, seed + 0.73, 0.0080, t, 0.18);
bolts += vn.bolt(p - float2( 0.00, -0.38), normalize(float2(-0.12, -0.99)), 0.68 + 0.22 * riftOpen, seed + 0.89, 0.0080, t, 0.18);
float advBoost = lerp(0.45, 1.15, adv);
bolts += advBoost * vn.bolt(p - float2(-0.04,  0.46), normalize(float2(-0.74,  0.67)), 0.62, seed + 0.19, 0.0075, t, 0.22);
bolts += advBoost * vn.bolt(p - float2( 0.04,  0.44), normalize(float2( 0.76,  0.65)), 0.64, seed + 0.53, 0.0075, t, 0.22);
bolts *= (0.50 * crackGrow + 0.95 * riftOpen + 0.45 * smokeTail * (1.0 - smoothstep(0.68, 0.95, phase)));

// Delicate Stage-1 hairline fracture crack web before the main tear opens.
float hairWeb = 0.0;
if (crackGrow > 0.01)
{
    float wDist = abs(p.x - (vn.fbm(float2(p.y * 9.5 + seed * 7.0, 2.3)) - 0.88) * 0.14);
    hairWeb = exp2(-wDist / 0.010) * (1.0 - smoothstep(0.32, 0.98, abs(p.y))) * crackGrow * (1.0 - 0.65 * riftOpen);
}

// Moody swirling dark-violet & deep-teal outer void smoke (dominant in Stage 3 rim and Stage 4 dissolve).
float2 smokeUV = p * float2(2.8, 2.0) - float2(0.0, t * 0.36 * flowDir);
float smokeN = vn.fbm(smokeUV + float2(nebulaA * 0.90, -nebulaB * 0.55));
float smokeFall = exp2(-dot(p * float2(1.28, 0.86), p * float2(1.28, 0.86)) * 2.1);
float smokeMask = smoothstep(0.56, 1.48, smokeN) * smokeFall * (0.58 * riftOpen + 0.95 * smokeTail);

// Ambient drifting cyan/magenta void dust in Stage 4 smoke tail.
float dust = vn.stars(p * 14.5 + float2(-t * 0.20, t * 0.32), 0.91, seed + 0.77) * smokeFall * (0.35 + 0.85 * smokeTail);

// TRUE LINEAR RGB palette calibrated for UE tonemapper + BattleBloom 0.68 on bright stone!
// (0.0005 linear = pitch black; 0.08 linear = rich royal purple; avoids pastel white washout.)
float3 colVoidBlack  = float3(0.0005, 0.0002, 0.0014);
float3 colDeepIndigo = float3(0.0070, 0.0025, 0.0320);
float3 colViolet     = float3(0.0820, 0.0120, 0.2600);
float3 colNebMagenta = float3(0.3100, 0.0160, 0.2100);
float3 colTearLip    = lerp(float3(0.6200, 0.1300, 0.3200), float3(0.8400, 0.3600, 0.1100), adv);
float3 colCyanBolt   = float3(0.0280, 0.4200, 0.9200);
float3 colHotCyan    = float3(0.5200, 0.9200, 1.0000);
float3 colSmokeDark  = float3(0.0060, 0.0030, 0.0180);
float3 colSmokeTeal  = float3(0.0070, 0.0480, 0.0820);

// Opacity: solid rich void interior + moody semi-translucent dark smoke shroud.
float darkBackdrop = smokeMask * 0.76 + tearBloom * 0.52;
float interiorAlpha = insideTear * (0.94 + 0.055 * eyeCore);
float glowAlpha = saturate(tearLip * 0.80 + bolts * 0.76 + ripples * 0.28 + hairWeb * 0.70 + dust * 0.58);
float totalAlpha = saturate(max(max(interiorAlpha, darkBackdrop), glowAlpha * 0.82));

// Cosmic swirling nebula interior RGB (rich dark indigo/violet with magenta & teal spiral currents).
float nebMix = saturate(nebulaA * 0.48 + spiralArm * 0.52);
float3 interiorRGB = lerp(colDeepIndigo, colViolet, nebMix);
interiorRGB = lerp(interiorRGB, colNebMagenta, saturate(nebulaB - 0.84) * 1.15);
interiorRGB = lerp(interiorRGB, colCyanBolt * 0.52, saturate(spiralArm * (nebulaB - 0.52)) * 0.95);
// Guarantee deep pitch-black swirling eye at center (never washed out by glow!).
interiorRGB = lerp(interiorRGB, colVoidBlack, eyeCore);
interiorRGB += lerp(colViolet, colCyanBolt, 0.70) * eyeRing * 0.48;
interiorRGB += lerp(colCyanBolt, colHotCyan, 0.55) * voidStars * 1.15;

// Moody outer smoke RGB (near-black violet fading into dark misty teal).
float3 smokeRGB = lerp(colSmokeDark, colViolet * 0.36, saturate(nebulaA * 0.65));
smokeRGB = lerp(smokeRGB, colSmokeTeal, saturate(abs(p.x) * 1.35 + nebulaB * 0.25 - 0.32));

// Compose cleanly: keep glow overlays subtle inside the black-hole eye so singularity stays dark.
float outsideEye = 1.0 - eyeCore * insideTear * 0.92;
float3 rgb = lerp(smokeRGB * (0.35 + 0.65 * smokeMask), interiorRGB, insideTear);
rgb += lerp(colDeepIndigo * 2.2, colViolet, 0.55) * tearBloom * 0.42 * outsideEye;
rgb += lerp(colNebMagenta, colTearLip, saturate(tearLip * 0.78)) * tearLip * (0.85 + 0.22 * adv) * outsideEye;
rgb += lerp(colViolet, colCyanBolt, 0.60) * ripples * 0.36 * outsideEye;
rgb += lerp(colCyanBolt, colHotCyan, saturate(bolts * 0.62)) * bolts * (0.95 + 0.18 * adv) * outsideEye;
rgb += lerp(colViolet, colCyanBolt, 0.68) * hairWeb * 0.85;
rgb += lerp(colNebMagenta, colCyanBolt, 0.72) * dust * 0.95;

// Unpremultiplied output: pitch-black center stays pure black, cyan lightning stays crisp & vivid.
float finalAlpha = totalAlpha * edgeMask * masterFade;
float3 outRGB = rgb / max(0.18, totalAlpha);
return float4(outRGB, finalAlpha);
