// Real-time dynamic atmosphere effects for the Clash title screen (valley / valley_wide / valley_tablet).
// Combines:
//   1. Rotating arcane rune wheels behind foreground corner occluders.
//   2. Sporadic discrete lightning strikes (snap in, double-flicker full-sky storm-cloud white flash, vanish cleanly for 6-9s).
//   3. Rising billowy black smoke particle plumes.
//   4. Two-way breathing furnace firelight tightly aligned inside 5 distant castle doorways/windows.
//   5. Seamless 16-frame cel-shaded 2D fire flipbook sequence animations (wind / arch / ground sheets)
//      matching the Kingdom Rush 4 hand-painted palette (including the 3 top-right undead castle ruin flames
//      framed cleanly behind stone-arch occluders).
//   6. Foreground drifting glowing fire-ember streak particles across the left, lower, and right edges.
// Pure deterministic math helpers live in namespace TitleFX so unit tests can verify envelopes, wraparound, and anchors.
namespace TitleFX
{
enum EVariant : int32
{
    Tablet = 0,
    Standard = 1,
    Ultrawide = 2,
    VariantCount = 3
};

struct FRuneWheel
{
    float U, V;
    float SizeH;       // Outer diameter as a fraction of CoverH
    float Speed;       // Radians/sec (outer ring; inner ring counter-rotates)
    float Phase;
    const TCHAR* Occluder;
    float OccU0, OccV0, OccU1, OccV1;
};

struct FSparkPt
{
    float U, V;
};

struct FLightningBolt
{
    const TCHAR* SpriteA;
    const TCHAR* SpriteB;
    float U0, V0, U1, V1;         // Exact extracted bolt sprite UV box on background
    const TCHAR* SkyFlashSprite;  // Real painted storm-cloud white-flash map spanning the upper sky band
    float SkyU0, SkyV0, SkyU1, SkyV1;
    float ImpactU, ImpactV;       // Ridge/battlement strike glow
    FSparkPt Path[6];             // Centerline for crackling electric spark particles
    float Period;
    float PhaseOffset;
};

struct FFireFlipbook
{
    int32 SheetIdx;               // 0 = fire_sheet_wind, 1 = fire_sheet_arch, 2 = fire_sheet_ground
    float BaseU, BaseV;           // Exact pixel-measured hearth base on background
    float WidthH, HeightH;        // Quad size in CoverH units matching original flame extent
    float PivotU, PivotV;         // Normalized hearth anchor inside each 256x256 flipbook cell
    float GlowU, GlowV, GlowSizeH;
    float FPS;                    // Playback rate (staggered per fire so flames never lock-step)
    float Phase;                  // Initial frame offset in [0, 16)
    float DriftU;                 // Horizontal wind drift for sparse rising sparks
    int32 EmberCount;
    float Seed;
    bool Ground;
};

struct FFlipbookFrame
{
    int32 Frame;
    float U0, V0, U1, V1;
    float Flicker;
};

struct FSmokeEmitter
{
    float U, V;
    float DriftU, DriftV;
    float BaseSizeH, EndSizeH;
    float Life;
    int32 Count;
    float Seed;
    float MaxAlpha;
};

struct FDoorBreath
{
    float U0, V0, U1, V1;         // Exact pixel-aligned background UV box (door interior + red fire-lit stone rim)
    float Period;
    float Phase;
};

struct FClashAnchors
{
    FRuneWheel Runes[2];
    FLightningBolt Bolts[2];
    const TCHAR* RuinFrameSprite;
    float RuinU0, RuinV0, RuinU1, RuinV1;
    const TCHAR* BattleFrameSprite;
    float BattleU0, BattleV0, BattleU1, BattleV1;
    const TCHAR* DoorsDimSprite;
    const TCHAR* DoorsLitSprite;
    FFireFlipbook Fires[8];       // [0..2] battlefield towers; [3..5] top-right undead castle ruin
    int32 FireCount;
    FSmokeEmitter Smokes[3];
    FDoorBreath Doors[5];
    int32 DoorCount;
};

struct FLightningState
{
    float BoltAlpha;
    float CloudWhiteFlash;
    float CloudVioletGlow;
    float ForkBlend;
    int32 Cycle;
};

struct FSmokePuff
{
    float U, V;
    float Scale;
    float SizeH;
    float Alpha;
    float Angle;
    float Warmth;
    bool AltSprite;
};

struct FEmberParticle
{
    float U, V;
    float WidthH, HeightH;
    float Angle;
    float Alpha;
    int32 TintKind;   // 0 = bright white-gold, 1 = fiery orange, 2 = deep ember red-orange
};

inline float Hash01(int32 Seed)
{
    uint32 X = uint32(Seed) * 747796405u + 2891336453u;
    X = ((X >> ((X >> 28u) + 4u)) ^ X) * 277803737u;
    X = (X >> 22u) ^ X;
    return float(X & 0x00FFFFFFu) / float(0x01000000u);
}

inline float SmoothStep01(float T)
{
    T = FMath::Clamp(T, 0.f, 1.f);
    return T * T * (3.f - 2.f * T);
}

inline float RuneAngle(float Clock, float Speed, float Phase)
{
    return Phase + Clock * Speed;
}

inline float PulseGaussian(float X, float Center, float Width)
{
    const float D = (X - Center) / FMath::Max(Width, 0.001f);
    return FMath::Exp(-D * D);
}

// Discrete one-shot-feeling thunder-and-lightning strike:
//   Each strike lasts <= 0.56s (double-flicker flash peaking at ~0.06s and ~0.19s with a crisp dark trough ~0.125s),
//   then vanishes COMPLETELY (all 0.0f) for the remaining ~6.8s-9.1s of its period.
inline FLightningState EvaluateLightning(float Clock, float Period, float PhaseOffset)
{
    const float SafePeriod = FMath::Max(Period, 1.0f);
    const float Shifted = Clock + PhaseOffset;
    FLightningState S{};
    S.Cycle = FMath::FloorToInt(Shifted / SafePeriod);
    const float Elapsed = (Shifted / SafePeriod - float(S.Cycle)) * SafePeriod;

    if (Elapsed < 0.f || Elapsed >= 0.56f)
        return S;

    const float SnapIn = SmoothStep01(Elapsed / 0.025f);
    const float Flash1 = PulseGaussian(Elapsed, 0.060f, 0.032f);
    const float Flash2 = PulseGaussian(Elapsed, 0.190f, 0.042f) * 0.90f;
    const float Surge = FMath::Clamp(FMath::Max(Flash1, Flash2), 0.f, 1.f);
    const float Crackle = 0.05f * FMath::Sin(Clock * 47.f + PhaseOffset * 13.f);

    if (Elapsed < 0.34f)
    {
        const float WhiteTail = 1.f - SmoothStep01((Elapsed - 0.22f) / 0.12f);
        S.CloudWhiteFlash = FMath::Clamp(SnapIn * (0.08f + 0.92f * Surge) * WhiteTail, 0.f, 1.f);
    }
    if (Elapsed < 0.38f)
    {
        const float BoltTail = 1.f - SmoothStep01((Elapsed - 0.24f) / 0.14f);
        S.BoltAlpha = FMath::Clamp(SnapIn * (0.14f + 0.86f * Surge + Crackle * 0.5f) * BoltTail, 0.f, 1.f);
    }
    const float VioletTail = 1.f - SmoothStep01((Elapsed - 0.22f) / 0.34f);
    S.CloudVioletGlow = FMath::Clamp(SnapIn * (0.34f + 0.66f * Surge) * VioletTail, 0.f, 1.f);
    S.ForkBlend = 0.5f + 0.5f * FMath::Sin(Clock * 19.f + float(S.Cycle) * 2.1f + PhaseOffset * 3.f);
    return S;
}

// Smooth two-way furnace breathing inside distant castle doorways and portcullis gates.
inline float EvaluateDoorBreath(float Clock, float Period, float Phase)
{
    const float SafeP = FMath::Max(Period, 0.5f);
    const float V = 0.5f + 0.36f * FMath::Sin(Clock * UE_TWO_PI / SafeP + Phase)
                         + 0.14f * FMath::Sin(Clock * 5.7f + Phase * 2.1f);
    return FMath::Clamp(V, 0.f, 1.f);
}

// Seamless 4x4 (16-frame) flipbook frame & UV lookup with half-texel inset to prevent mipmap cell bleed.
inline FFlipbookFrame EvaluateFireFlipbook(float Clock, float FPS, float Phase, int32 Cols = 4, int32 Rows = 4)
{
    const int32 Total = FMath::Max(1, Cols * Rows);
    const float Raw = FMath::Fmod(FMath::Fmod(Clock * FPS + Phase, float(Total)) + float(Total), float(Total));
    const int32 Frame = FMath::Clamp(FMath::FloorToInt(Raw), 0, Total - 1);
    const int32 Col = Frame % Cols;
    const int32 Row = Frame / Cols;
    constexpr float HalfTexel = 0.5f / 1024.f;
    const float CW = 1.f / float(Cols);
    const float CH = 1.f / float(Rows);

    FFlipbookFrame F;
    F.Frame = Frame;
    F.U0 = float(Col) * CW + HalfTexel;
    F.V0 = float(Row) * CH + HalfTexel;
    F.U1 = float(Col + 1) * CW - HalfTexel;
    F.V1 = float(Row + 1) * CH - HalfTexel;
    F.Flicker = 0.96f + 0.04f * FMath::Sin(Clock * 9.3f + Phase * 1.7f);
    return F;
}

// Deterministic wrapped particle evaluation for rising billowy black smoke plumes.
inline FSmokePuff SmokeParticle(float Clock, int32 Index, const FSmokeEmitter& E)
{
    const float Jitter = Hash01(Index * 31 + int32(E.Seed * 17.f));
    const float Jitter2 = Hash01(Index * 73 + int32(E.Seed * 29.f));
    const float Offset = float(Index) / float(FMath::Max(1, E.Count)) + (Jitter - 0.5f) * 0.04f;
    const float T = FMath::Fmod(FMath::Fmod(Clock / FMath::Max(0.5f, E.Life) + Offset, 1.f) + 1.f, 1.f);

    const float Rise = FMath::Pow(T, 0.90f);
    const float Wind = FMath::Pow(T, 1.25f);
    const float Curl = FMath::Sin(T * UE_TWO_PI * 1.4f + E.Seed + Index * 1.7f) * 0.0085f * T;

    FSmokePuff Puff;
    Puff.U = E.U + E.DriftU * Wind + Curl + (Jitter - 0.5f) * 0.010f;
    Puff.V = E.V + E.DriftV * Rise + (Jitter2 - 0.5f) * 0.008f;
    Puff.Scale = FMath::Lerp(0.42f, 1.65f, T) * (0.86f + 0.28f * Jitter2);
    Puff.SizeH = FMath::Lerp(E.BaseSizeH, E.EndSizeH, T) * (0.86f + 0.28f * Jitter2);
    const float FadeIn = SmoothStep01(T / 0.16f);
    const float FadeOut = 1.f - SmoothStep01((T - 0.52f) / 0.48f);
    Puff.Alpha = E.MaxAlpha * FadeIn * FadeOut;
    Puff.Angle = (Jitter - 0.5f) * 1.2f + T * (Index % 2 ? 0.85f : -0.85f);
    Puff.Warmth = FMath::Clamp(1.f - T * 3.8f, 0.f, 1.f);
    Puff.AltSprite = (Index & 1) != 0;
    return Puff;
}

// Foreground drifting diagonal fire-ember streaks across left, lower, and right edges.
inline FEmberParticle EvaluateForegroundEmber(float Clock, int32 Index, int32 TotalCount)
{
    const float H1 = Hash01(Index * 41 + 701);
    const float H2 = Hash01(Index * 67 + 919);
    const float H3 = Hash01(Index * 103 + 1231);

    const float Life = 2.6f + 2.4f * H2;
    const float T = FMath::Fmod(FMath::Fmod(Clock / Life + float(Index) / float(FMath::Max(1, TotalCount)) + H1 * 0.15f, 1.f) + 1.f, 1.f);

    float StartU, StartV;
    if (Index < 10)
    {
        StartU = -0.02f + H1 * 0.24f;
        StartV = 0.08f + H3 * 0.84f;
    }
    else if (Index < 20)
    {
        StartU = 0.10f + H1 * 0.72f;
        StartV = 0.78f + H3 * 0.22f;
    }
    else
    {
        StartU = 0.76f + H1 * 0.24f;
        StartV = 0.42f + H3 * 0.56f;
    }

    const float SpeedU = 0.065f + 0.065f * H2;
    const float SpeedV = -(0.12f + 0.11f * H3);
    const float WaveFreq = 2.8f + 1.8f * H1;
    const float WaveAmp = 0.009f + 0.008f * H2;
    const float Curl = FMath::Sin(T * UE_TWO_PI * WaveFreq * 0.35f + float(Index) * 1.9f) * WaveAmp;
    const float DCurlDu = FMath::Cos(T * UE_TWO_PI * WaveFreq * 0.35f + float(Index) * 1.9f) * WaveAmp * UE_TWO_PI * WaveFreq * 0.35f;

    FEmberParticle E;
    E.U = StartU + SpeedU * T + Curl;
    E.V = StartV + SpeedV * T;
    const float DepthScale = 0.75f + 0.65f * H2;
    E.WidthH = 0.028f * DepthScale * (0.85f + 0.30f * FMath::Sin(Clock * 7.f + Index));
    E.HeightH = E.WidthH * 0.46f;
    E.Angle = FMath::Atan2(SpeedV, SpeedU + DCurlDu);
    const float Twinkle = 0.68f + 0.32f * FMath::Sin(Clock * (5.5f + 5.f * H1) + float(Index) * 2.3f);
    E.Alpha = SmoothStep01(T / 0.16f) * (1.f - SmoothStep01((T - 0.65f) / 0.35f)) * Twinkle;
    E.TintKind = Index % 3;
    return E;
}

inline const FClashAnchors& Anchors(int32 Variant)
{
    static const FClashAnchors Tables[VariantCount] = {
        // Tablet (4:3, valley_tablet.png 1448x1086)
        {
            {
                { 0.088f, 0.258f, 0.30f,  0.14f, 0.2f, TEXT("common/title/clash/fx/occluder_tl_tab"), 0.00f, 0.13f, 0.20f, 0.36f },
                { 0.946f, 0.285f, 0.34f, -0.11f, 1.1f, TEXT("common/title/clash/fx/occluder_tr_tab"), 0.84f, 0.15f, 1.00f, 0.42f },
            },
            {
                {
                    TEXT("common/title/clash/fx/bolt_l_tab"), TEXT("common/title/clash/fx/bolt_l_tab_b"),
                    0.1934f, 0.3020f, 0.3301f, 0.4825f,
                    TEXT("common/title/clash/fx/sky_flash_l_tab"), 0.0994f, 0.0000f, 0.9406f, 0.5203f,
                    0.301f, 0.464f,
                    { {0.215f,0.317f}, {0.228f,0.346f}, {0.247f,0.376f}, {0.263f,0.405f}, {0.261f,0.435f}, {0.301f,0.464f} },
                    7.4f, 6.0f
                },
                {
                    TEXT("common/title/clash/fx/bolt_r_tab"), TEXT("common/title/clash/fx/bolt_r_tab_b"),
                    0.7099f, 0.2799f, 0.8626f, 0.4853f,
                    TEXT("common/title/clash/fx/sky_flash_r_tab"), 0.0994f, 0.0000f, 0.9406f, 0.5203f,
                    0.742f, 0.465f,
                    { {0.786f,0.297f}, {0.816f,0.330f}, {0.808f,0.364f}, {0.793f,0.398f}, {0.789f,0.431f}, {0.742f,0.465f} },
                    9.7f, 4.1f
                },
            },
            TEXT("common/title/clash/fx/ruin_frame_tab"), 0.8550f, 0.2247f, 1.0000f, 0.4622f,
            TEXT("common/title/clash/fx/battle_frame_tab"), 0.4116f, 0.5249f, 0.6761f, 0.6547f,
            TEXT("common/title/clash/fx/doors_dim_tab"), TEXT("common/title/clash/fx/doors_lit_tab"),
            {
                { 0, 0.431f, 0.594f, 0.136f, 0.148f, 0.34f, 0.86f, 0.435f, 0.606f, 0.145f, 14.0f,  0.0f, 0.014f, 5, 1.1f, false },
                { 1, 0.582f, 0.619f, 0.070f, 0.070f, 0.48f, 0.88f, 0.581f, 0.615f, 0.098f, 15.0f,  4.5f, 0.008f, 3, 2.7f, false },
                { 0, 0.651f, 0.566f, 0.134f, 0.142f, 0.34f, 0.86f, 0.650f, 0.578f, 0.138f, 13.2f,  8.3f, 0.013f, 5, 4.3f, false },
                // Top-right undead castle ruin flames (framed cleanly behind ruin_frame_tab)
                { 0, 0.949f, 0.315f, 0.134f, 0.138f, 0.34f, 0.86f, 0.955f, 0.285f, 0.124f, 13.6f,  6.2f, 0.010f, 4, 8.3f, false },
                { 1, 0.892f, 0.415f, 0.114f, 0.118f, 0.48f, 0.88f, 0.893f, 0.382f, 0.124f, 14.4f, 10.4f, 0.007f, 3, 9.5f, false },
                { 1, 0.961f, 0.412f, 0.094f, 0.144f, 0.48f, 0.88f, 0.961f, 0.360f, 0.132f, 13.8f, 13.7f, 0.006f, 3, 11.1f, false },
            },
            6,
            {
                { 0.452f, 0.528f, 0.100f, -0.105f, 0.048f, 0.130f, 4.6f, 16, 1.3f, 0.80f },
                { 0.670f, 0.506f, 0.110f, -0.140f, 0.052f, 0.142f, 5.2f, 16, 3.7f, 0.82f },
                { 0.580f, 0.578f, 0.048f, -0.068f, 0.032f, 0.082f, 3.8f,  7, 6.1f, 0.54f },
            },
            {
                { 0.2134f, 0.4254f, 0.2424f, 0.4641f, 2.7f, 0.2f },
                { 0.2535f, 0.4558f, 0.2921f, 0.5147f, 3.2f, 1.4f },
                { 0.4137f, 0.5838f, 0.4544f, 0.6344f, 2.3f, 2.6f },
                { 0.4876f, 0.6096f, 0.5387f, 0.6584f, 3.5f, 0.9f },
                { 0.6340f, 0.5552f, 0.6706f, 0.5967f, 2.9f, 3.8f },
            },
            5
        },
        // Standard (16:9, valley.png 1672x941)
        {
            {
                { 0.094f, 0.106f, 0.36f,  0.14f, 0.4f, TEXT("common/title/clash/fx/occluder_tl_std"), 0.00f, 0.00f, 0.20f, 0.24f },
                { 0.946f, 0.126f, 0.38f, -0.11f, 1.5f, TEXT("common/title/clash/fx/occluder_tr_std"), 0.83f, 0.00f, 1.00f, 0.28f },
            },
            {
                {
                    TEXT("common/title/clash/fx/bolt_l_std"), TEXT("common/title/clash/fx/bolt_l_std_b"),
                    0.1950f, 0.1732f, 0.3128f, 0.4049f,
                    TEXT("common/title/clash/fx/sky_flash_l_std"), 0.1196f, 0.0000f, 0.9402f, 0.4601f,
                    0.254f, 0.382f,
                    { {0.224f,0.191f}, {0.238f,0.230f}, {0.261f,0.268f}, {0.264f,0.306f}, {0.269f,0.344f}, {0.254f,0.382f} },
                    7.4f, 6.0f
                },
                {
                    TEXT("common/title/clash/fx/bolt_r_std"), TEXT("common/title/clash/fx/bolt_r_std_b"),
                    0.7452f, 0.1296f, 0.8654f, 0.3953f,
                    TEXT("common/title/clash/fx/sky_flash_r_std"), 0.1196f, 0.0000f, 0.9402f, 0.4601f,
                    0.778f, 0.369f,
                    { {0.851f,0.151f}, {0.816f,0.194f}, {0.805f,0.238f}, {0.796f,0.282f}, {0.776f,0.325f}, {0.778f,0.369f} },
                    9.7f, 4.1f
                },
            },
            TEXT("common/title/clash/fx/ruin_frame_std"), 0.8547f, 0.0840f, 1.0000f, 0.3645f,
            TEXT("common/title/clash/fx/battle_frame_std"), 0.4097f, 0.4793f, 0.6722f, 0.6249f,
            TEXT("common/title/clash/fx/doors_dim_std"), TEXT("common/title/clash/fx/doors_lit_std"),
            {
                { 0, 0.431f, 0.556f, 0.166f, 0.184f, 0.34f, 0.86f, 0.436f, 0.595f, 0.156f, 14.0f,  0.0f, 0.015f, 5, 1.1f, false },
                { 1, 0.579f, 0.590f, 0.090f, 0.090f, 0.48f, 0.88f, 0.579f, 0.602f, 0.110f, 15.0f,  4.5f, 0.008f, 3, 2.7f, false },
                { 0, 0.651f, 0.526f, 0.160f, 0.178f, 0.34f, 0.86f, 0.648f, 0.556f, 0.150f, 13.2f,  8.3f, 0.014f, 5, 4.3f, false },
                // Top-right undead castle ruin flames (framed cleanly behind ruin_frame_std)
                { 0, 0.949f, 0.175f, 0.164f, 0.156f, 0.34f, 0.86f, 0.956f, 0.142f, 0.142f, 13.6f,  6.2f, 0.012f, 4, 8.3f, false },
                { 1, 0.892f, 0.321f, 0.158f, 0.144f, 0.48f, 0.88f, 0.892f, 0.285f, 0.144f, 14.4f, 10.4f, 0.008f, 3, 9.5f, false },
                { 1, 0.959f, 0.312f, 0.100f, 0.166f, 0.48f, 0.88f, 0.961f, 0.256f, 0.148f, 13.8f, 13.7f, 0.007f, 3, 11.1f, false },
            },
            6,
            {
                { 0.452f, 0.496f, 0.112f, -0.128f, 0.056f, 0.150f, 4.6f, 16, 1.3f, 0.80f },
                { 0.670f, 0.468f, 0.122f, -0.172f, 0.060f, 0.165f, 5.2f, 16, 3.7f, 0.82f },
                { 0.578f, 0.548f, 0.054f, -0.080f, 0.036f, 0.092f, 3.8f,  7, 6.1f, 0.54f },
            },
            {
                { 0.2177f, 0.3337f, 0.2440f, 0.3762f, 2.7f, 0.2f },
                { 0.2638f, 0.3698f, 0.2925f, 0.4166f, 3.2f, 1.4f },
                { 0.4097f, 0.5558f, 0.4522f, 0.6142f, 2.3f, 2.6f },
                { 0.4856f, 0.5898f, 0.5323f, 0.6482f, 3.5f, 0.9f },
                { 0.6316f, 0.5133f, 0.6681f, 0.5622f, 2.9f, 3.8f },
            },
            5
        },
        // Ultrawide (21:9, valley_wide.png 1875x839)
        {
            {
                { 0.108f, 0.108f, 0.38f,  0.14f, 0.6f, TEXT("common/title/clash/fx/occluder_tl_wide"), 0.04f, 0.00f, 0.22f, 0.24f },
                { 0.946f, 0.122f, 0.40f, -0.11f, 1.9f, TEXT("common/title/clash/fx/occluder_tr_wide"), 0.85f, 0.00f, 1.00f, 0.28f },
            },
            {
                {
                    TEXT("common/title/clash/fx/bolt_l_wide"), TEXT("common/title/clash/fx/bolt_l_wide_b"),
                    0.1792f, 0.1716f, 0.2859f, 0.4279f,
                    TEXT("common/title/clash/fx/sky_flash_l_wide"), 0.1397f, 0.0000f, 0.9200f, 0.4601f,
                    0.260f, 0.403f,
                    { {0.233f,0.192f}, {0.213f,0.234f}, {0.223f,0.277f}, {0.235f,0.318f}, {0.238f,0.360f}, {0.260f,0.403f} },
                    7.4f, 6.0f
                },
                {
                    TEXT("common/title/clash/fx/bolt_r_wide"), TEXT("common/title/clash/fx/bolt_r_wide_b"),
                    0.7472f, 0.1728f, 0.8576f, 0.4279f,
                    TEXT("common/title/clash/fx/sky_flash_r_wide"), 0.1397f, 0.0000f, 0.9200f, 0.4601f,
                    0.772f, 0.403f,
                    { {0.849f,0.193f}, {0.824f,0.235f}, {0.818f,0.277f}, {0.808f,0.318f}, {0.792f,0.361f}, {0.772f,0.403f} },
                    9.7f, 4.1f
                },
            },
            TEXT("common/title/clash/fx/ruin_frame_wide"), 0.8448f, 0.0977f, 0.9749f, 0.3802f,
            TEXT("common/title/clash/fx/battle_frame_wide"), 0.4160f, 0.4946f, 0.6651f, 0.6377f,
            TEXT("common/title/clash/fx/doors_dim_wide"), TEXT("common/title/clash/fx/doors_lit_wide"),
            {
                { 0, 0.436f, 0.568f, 0.176f, 0.178f, 0.34f, 0.86f, 0.438f, 0.592f, 0.160f, 14.0f,  0.0f, 0.014f, 5, 1.1f, false },
                { 1, 0.563f, 0.601f, 0.096f, 0.088f, 0.48f, 0.88f, 0.563f, 0.606f, 0.112f, 15.0f,  4.5f, 0.007f, 3, 2.7f, false },
                { 0, 0.645f, 0.538f, 0.180f, 0.156f, 0.34f, 0.86f, 0.641f, 0.556f, 0.154f, 13.2f,  8.3f, 0.014f, 5, 4.3f, false },
                // Top-right undead castle ruin flames (framed cleanly behind ruin_frame_wide)
                { 0, 0.922f, 0.197f, 0.218f, 0.186f, 0.34f, 0.86f, 0.928f, 0.168f, 0.150f, 13.6f,  6.2f, 0.011f, 4, 8.3f, false },
                { 1, 0.876f, 0.338f, 0.172f, 0.140f, 0.48f, 0.88f, 0.876f, 0.298f, 0.148f, 14.4f, 10.4f, 0.007f, 3, 9.5f, false },
                { 1, 0.931f, 0.336f, 0.118f, 0.164f, 0.48f, 0.88f, 0.930f, 0.270f, 0.150f, 13.8f, 13.7f, 0.007f, 3, 11.1f, false },
            },
            6,
            {
                { 0.453f, 0.486f, 0.088f, -0.145f, 0.060f, 0.160f, 4.6f, 16, 1.3f, 0.80f },
                { 0.660f, 0.462f, 0.095f, -0.195f, 0.064f, 0.176f, 5.2f, 16, 3.7f, 0.82f },
                { 0.564f, 0.556f, 0.042f, -0.090f, 0.038f, 0.098f, 3.8f,  7, 6.1f, 0.54f },
            },
            {
                { 0.1936f, 0.3611f, 0.2181f, 0.4005f, 2.7f, 0.2f },
                { 0.2939f, 0.4017f, 0.3200f, 0.4470f, 3.2f, 1.4f },
                { 0.4176f, 0.5650f, 0.4560f, 0.6257f, 2.3f, 2.6f },
                { 0.4837f, 0.5995f, 0.5243f, 0.6544f, 3.5f, 0.9f },
                { 0.6240f, 0.5352f, 0.6603f, 0.5888f, 2.9f, 3.8f },
            },
            5
        }
    };
    return Tables[FMath::Clamp(Variant, 0, VariantCount - 1)];
}
} // namespace TitleFX

void FPaint::ClashAtmosphere(float SceneX, float SceneY, float CoverW, float CoverH, int32 Variant)
{
    const TitleFX::FClashAnchors& A = TitleFX::Anchors(Variant);
    const float Time = H.Clock;
    auto Pos = [&](float U, float V) -> FVector2f
    {
        return FVector2f(SceneX + U * CoverW, SceneY + V * CoverH);
    };

    auto DrawRotatedPivot = [&](const FString& Path, float X, float Y, float Width, float Height,
                                float Angle, FVector2f PivotUV, L Tint)
    {
        auto* Tex = H.Image(Path);
        if (!Tex || Width <= 0 || Height <= 0 || Tint.A <= 0.004f)
            return;
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(Tex);
        const FVector2f Pivot(Width * S * PivotUV.X, Height * S * PivotUV.Y);
        Draw::MakeRotatedBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::NoPixelSnapping,
                             Angle, Pivot, FSlateDrawElement::RelativeToElement, Tint);
    };

    auto DrawFlipbookFrame = [&](const TCHAR* Path, float X, float Y, float Width, float Height,
                                 float U0, float V0, float U1, float V1, L Tint)
    {
        auto* Tex = H.Image(Path);
        if (!Tex || Width <= 0 || Height <= 0 || Tint.A <= 0.004f)
            return;
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(Tex);
        Brush.SetUVRegion(FBox2f(FVector2f(U0, V0), FVector2f(U1, V1)));
        Draw::MakeBox(List, ++Z, Rect(X, Y, Width, Height), &Brush, ESlateDrawEffect::NoPixelSnapping, Tint);
    };

    auto DrawGlow = [&](float U, float V, float SizeH, L Tint)
    {
        if (Tint.A <= 0.004f)
            return;
        const float D = SizeH * CoverH;
        const FVector2f P = Pos(U, V);
        Art(TEXT("common/title/clash/fx/glow_soft"), P.X - D * .5f, P.Y - D * .5f, D, D, false, Tint);
    };

    static const TCHAR* FireSheets[3] = {
        TEXT("common/title/clash/fx/fire_sheet_wind"),
        TEXT("common/title/clash/fx/fire_sheet_arch"),
        TEXT("common/title/clash/fx/fire_sheet_ground"),
    };

    auto DrawFireFlipbook = [&](const TitleFX::FFireFlipbook& Em, int32 FIdx)
    {
        const TitleFX::FFlipbookFrame F = TitleFX::EvaluateFireFlipbook(Time, Em.FPS, Em.Phase);
        const float Pulse = FMath::Clamp(0.86f + 0.09f * FMath::Sin(Time * 7.3f + Em.Seed * 2.9f)
                                               + 0.05f * FMath::Sin(Time * 13.7f + Em.Seed * 5.1f), 0.72f, 1.f);

        // Ambient warm bounce glow behind the hearth and on adjacent stone battlements.
        DrawGlow(Em.BaseU + (Em.SheetIdx == 0 ? 0.006f : 0.f), Em.BaseV - Em.HeightH * 0.30f,
                 Em.GlowSizeH * (0.94f + 0.10f * Pulse), RGB(0xff5a0c, 0.28f * Pulse));
        if (!Em.Ground)
            DrawGlow(Em.GlowU, Em.GlowV, Em.GlowSizeH * 0.92f, RGB(0xff4e14, 0.30f * Pulse));

        // Crisp 16-frame cel-shaded sequence-frame flame anchored tightly at its hearth base.
        const FVector2f Base = Pos(Em.BaseU, Em.BaseV);
        const float FW = Em.WidthH * CoverH;
        const float FH = Em.HeightH * CoverH;
        const TCHAR* SheetPath = FireSheets[FMath::Clamp(Em.SheetIdx, 0, 2)];
        DrawFlipbookFrame(SheetPath, Base.X - FW * Em.PivotU, Base.Y - FH * Em.PivotV, FW, FH,
                          F.U0, F.V0, F.U1, F.V1, L(1.f, 1.f, 1.f, F.Flicker));

        // Sparse rising glowing ember pinpoints drifting up-right into the smoke.
        for (int32 EIdx = 0; EIdx < Em.EmberCount; ++EIdx)
        {
            const int32 ID = FIdx * 31 + EIdx * 47 + int32(Em.Seed * 19.f);
            const float Life = (Em.Ground ? 1.4f : 2.1f) + 1.3f * TitleFX::Hash01(ID);
            const float Phase = TitleFX::Hash01(ID + 11);
            const float T = FMath::Fmod(Time / Life + Phase, 1.f);
            const float DriftX = (Em.DriftU * 1.4f + 0.014f * TitleFX::Hash01(ID + 23)) * T
                               + FMath::Sin(T * UE_TWO_PI * 1.7f + ID) * 0.0045f * T;
            const float DriftY = Em.HeightH * (Em.Ground ? 1.25f : 1.35f) * T * (0.75f + 0.5f * TitleFX::Hash01(ID + 31));
            const float Alpha = TitleFX::SmoothStep01(T / 0.14f) * (1.f - TitleFX::SmoothStep01((T - 0.42f) / 0.58f));
            if (Alpha <= 0.02f)
                continue;
            const float GlowSizeH = (0.009f + 0.007f * TitleFX::Hash01(ID + 39)) * (1.f - 0.5f * T);
            const L Col = (EIdx % 3 == 0) ? RGB(0xfff099, 0.90f * Alpha)
                        : (EIdx % 3 == 1) ? RGB(0xffa430, 0.85f * Alpha)
                                          : RGB(0xff5a18, 0.80f * Alpha);
            DrawGlow(Em.BaseU + DriftX + (TitleFX::Hash01(ID + 5) - 0.5f) * Em.WidthH * 0.35f,
                     Em.BaseV - Em.HeightH * 0.25f - DriftY,
                     GlowSizeH, Col);
        }
    };

    // Clip all dynamic atmosphere effects tightly to the physical screen view.
    const FVector2D View = H.Screen / H.Ratio;
    const FVector2D Center = (H.Screen * .5 - H.Origin) / H.Ratio;
    List.PushClip(FSlateClippingZone(Rect(Center.X - View.X * .5f, Center.Y - View.Y * .5f, View.X, View.Y)));

    // 1. Rotating arcane rune wheels (clipped above the occluder floor so lower arcs stay hidden behind towers).
    for (int32 I = 0; I < 2; ++I)
    {
        const auto& RW = A.Runes[I];
        const FVector2f C = Pos(RW.U, RW.V);
        const float OuterD = RW.SizeH * CoverH;
        const float InnerD = OuterD * 0.68f;
        const float Pulse = 0.80f + 0.20f * FMath::Sin(Time * 1.6f + RW.Phase);

        const float ClipTop = SceneY;
        const float ClipBottom = SceneY + RW.OccV1 * CoverH;
        List.PushClip(FSlateClippingZone(Rect(Center.X - View.X * .5f, ClipTop, View.X, ClipBottom - ClipTop)));

        DrawGlow(RW.U, RW.V, RW.SizeH * 1.25f, RGB(0x8c24ff, 0.26f * Pulse));
        DrawRotatedPivot(TEXT("common/title/clash/fx/rune_wheel"),
                         C.X - OuterD * .5f, C.Y - OuterD * .5f, OuterD, OuterD,
                         TitleFX::RuneAngle(Time, RW.Speed, RW.Phase),
                         FVector2f(.5f, .5f), RGB(0xf0b8ff, 0.88f * Pulse));
        DrawRotatedPivot(TEXT("common/title/clash/fx/rune_wheel"),
                         C.X - InnerD * .5f, C.Y - InnerD * .5f, InnerD, InnerD,
                         TitleFX::RuneAngle(Time, -RW.Speed * 1.45f, -RW.Phase),
                         FVector2f(.5f, .5f), RGB(0xc874ff, 0.42f * Pulse));

        List.PopClip();

        if (RW.Occluder)
        {
            const float OX = SceneX + RW.OccU0 * CoverW;
            const float OY = SceneY + RW.OccV0 * CoverH;
            const float OW = (RW.OccU1 - RW.OccU0) * CoverW;
            const float OH = (RW.OccV1 - RW.OccV0) * CoverH;
            Art(RW.Occluder, OX, OY, OW, OH, false);
        }
    }

    // 1b. Top-right undead castle ruin dynamic flipbook flames [3..5], cleanly framed behind stone arches & spearhead.
    for (int32 FIdx = 3; FIdx < A.FireCount; ++FIdx)
        DrawFireFlipbook(A.Fires[FIdx], FIdx);
    if (A.RuinFrameSprite)
    {
        const float RX = SceneX + A.RuinU0 * CoverW;
        const float RY = SceneY + A.RuinV0 * CoverH;
        const float RWd = (A.RuinU1 - A.RuinU0) * CoverW;
        const float RHt = (A.RuinV1 - A.RuinV0) * CoverH;
        Art(A.RuinFrameSprite, RX, RY, RWd, RHt, false);
    }

    // 2. Sporadic discrete lightning strikes + full-sky real-cloud thunder white flash + electric spark glints.
    for (int32 BIdx = 0; BIdx < 2; ++BIdx)
    {
        const auto& Bolt = A.Bolts[BIdx];
        const auto& OtherBolt = A.Bolts[1 - BIdx];
        const TitleFX::FLightningState LS = TitleFX::EvaluateLightning(Time, Bolt.Period, Bolt.PhaseOffset);
        if (LS.BoltAlpha <= 0.004f && LS.CloudVioletGlow <= 0.004f && LS.CloudWhiteFlash <= 0.004f)
            continue;

        const float SX = SceneX + Bolt.SkyU0 * CoverW;
        const float SY = SceneY + Bolt.SkyV0 * CoverH;
        const float SW = (Bolt.SkyU1 - Bolt.SkyU0) * CoverW;
        const float SH = (Bolt.SkyV1 - Bolt.SkyV0) * CoverH;

        if (Bolt.SkyFlashSprite)
        {
            Art(Bolt.SkyFlashSprite, SX, SY, SW, SH, false, RGB(0x9e6bff, 0.36f * LS.CloudVioletGlow));
            Art(Bolt.SkyFlashSprite, SX, SY, SW, SH, false, L(1.f, 1.f, 1.f, 0.84f * LS.CloudWhiteFlash));
        }
        if (OtherBolt.SkyFlashSprite && LS.CloudWhiteFlash > 0.02f)
        {
            const float OSX = SceneX + OtherBolt.SkyU0 * CoverW;
            const float OSY = SceneY + OtherBolt.SkyV0 * CoverH;
            const float OSW = (OtherBolt.SkyU1 - OtherBolt.SkyU0) * CoverW;
            const float OSH = (OtherBolt.SkyV1 - OtherBolt.SkyV0) * CoverH;
            Art(OtherBolt.SkyFlashSprite, OSX, OSY, OSW, OSH, false, RGB(0xe8e4ff, 0.28f * LS.CloudWhiteFlash));
        }

        DrawGlow(Bolt.ImpactU, Bolt.ImpactV, 0.16f, RGB(0xecd2ff, 0.26f * LS.BoltAlpha));

        if (LS.BoltAlpha > 0.004f)
        {
            const float BX = SceneX + Bolt.U0 * CoverW;
            const float BY = SceneY + Bolt.V0 * CoverH;
            const float BW = (Bolt.U1 - Bolt.U0) * CoverW;
            const float BH = (Bolt.V1 - Bolt.V0) * CoverH;

            Art(Bolt.SpriteA, BX, BY, BW, BH, false, L(1.f, 1.f, 1.f, LS.BoltAlpha * (1.f - LS.ForkBlend * 0.45f)));
            Art(Bolt.SpriteB, BX, BY, BW, BH, false, L(1.f, 1.f, 1.f, LS.BoltAlpha * LS.ForkBlend * 0.58f));
            if (LS.CloudWhiteFlash > 0.45f)
            {
                const float PeakBoost = (LS.CloudWhiteFlash - 0.45f) / 0.55f;
                Art(Bolt.SpriteA, BX, BY, BW, BH, false, RGB(0xfffaff, 0.42f * PeakBoost));
            }

            constexpr int32 SparkCount = 16;
            for (int32 K = 0; K < SparkCount; ++K)
            {
                const int32 Seed = BIdx * 97 + K * 23 + LS.Cycle * 13;
                const float Twinkle = FMath::Max(0.f, FMath::Sin(Time * (16.f + 12.f * TitleFX::Hash01(Seed)) + K * 1.7f));
                const float Alpha = LS.BoltAlpha * Twinkle * (0.45f + 0.55f * LS.CloudWhiteFlash);
                if (Alpha <= 0.04f)
                    continue;
                const float PathT = TitleFX::Hash01(Seed + 5) * 4.99f;
                const int32 Seg = FMath::Clamp(int32(PathT), 0, 4);
                const float Frac = PathT - float(Seg);
                const float Jx = (TitleFX::Hash01(Seed + 11) - 0.5f) * 0.022f;
                const float Jy = (TitleFX::Hash01(Seed + 19) - 0.5f) * 0.018f;
                const float SU = FMath::Lerp(Bolt.Path[Seg].U, Bolt.Path[Seg + 1].U, Frac) + Jx;
                const float SV = FMath::Lerp(Bolt.Path[Seg].V, Bolt.Path[Seg + 1].V, Frac) + Jy;
                const float SD = CoverH * (0.014f + 0.016f * TitleFX::Hash01(Seed + 29));
                const L Col = (K & 1) ? RGB(0xfff4ff, Alpha) : RGB(0xd67aff, Alpha * 0.85f);
                if (K % 3 == 0)
                {
                    const FVector2f SP = Pos(SU, SV);
                    DrawRotatedPivot(TEXT("common/title/clash/fx/ember_streak"),
                                     SP.X - SD * .75f, SP.Y - SD * .22f, SD * 1.5f, SD * .44f,
                                     (TitleFX::Hash01(Seed + 37) - 0.5f) * 2.8f,
                                     FVector2f(.5f, .5f), Col);
                }
                else
                {
                    DrawGlow(SU, SV, SD / CoverH * 1.35f, Col);
                }
            }
        }
    }

    // 3. Rising billowy black smoke particles (behind flames so fire glows vividly in front).
    for (int32 SIdx = 0; SIdx < 3; ++SIdx)
    {
        const auto& Em = A.Smokes[SIdx];
        for (int32 I = 0; I < Em.Count; ++I)
        {
            const TitleFX::FSmokePuff Puff = TitleFX::SmokeParticle(Time, I, Em);
            if (Puff.Alpha <= 0.01f)
                continue;
            const FVector2f P = Pos(Puff.U, Puff.V);
            const float D = Puff.SizeH * CoverH;
            const L Tint = FMath::Lerp(L(1.f, 0.96f, 1.f, Puff.Alpha), RGB(0x885258, Puff.Alpha), Puff.Warmth * 0.55f);
            Art(Puff.AltSprite ? TEXT("common/title/clash/fx/smoke_puff_2") : TEXT("common/title/clash/fx/smoke_puff_1"),
                P.X - D * .5f, P.Y - D * .5f, D, D, false, Tint, Puff.Angle);
        }
    }

    // 4. Battlefield distant tower flames [0..2] framed cleanly behind razor-sharp stone battlements.
    for (int32 FIdx = 0; FIdx < FMath::Min(3, A.FireCount); ++FIdx)
        DrawFireFlipbook(A.Fires[FIdx], FIdx);
    if (A.BattleFrameSprite)
    {
        const float FX = SceneX + A.BattleU0 * CoverW;
        const float FY = SceneY + A.BattleV0 * CoverH;
        const float FWd = (A.BattleU1 - A.BattleU0) * CoverW;
        const float FHt = (A.BattleV1 - A.BattleV0) * CoverH;
        Art(A.BattleFrameSprite, FX, FY, FWd, FHt, false);
    }

    // 4b. Two-way breathing furnace firelight tightly mapped pixel-for-pixel onto all 5 castle doorways
    //     AND their surrounding red fire-lit stone arch rings, jambs, pillars, and thresholds.
    for (int32 DIdx = 0; DIdx < A.DoorCount; ++DIdx)
    {
        const auto& Dr = A.Doors[DIdx];
        const float Breath = TitleFX::EvaluateDoorBreath(Time, Dr.Period, Dr.Phase);
        const float DX = SceneX + Dr.U0 * CoverW;
        const float DY = SceneY + Dr.V0 * CoverH;
        const float DW = (Dr.U1 - Dr.U0) * CoverW;
        const float DH = (Dr.V1 - Dr.V0) * CoverH;

        constexpr float SlotW = 1.f / 5.f;
        constexpr float HalfTexelU = 0.5f / 640.f;
        constexpr float HalfTexelV = 0.5f / 128.f;
        const float SU0 = float(DIdx) * SlotW + HalfTexelU;
        const float SU1 = float(DIdx + 1) * SlotW - HalfTexelU;
        const float SV0 = HalfTexelV;
        const float SV1 = 1.f - HalfTexelV;

        if (A.DoorsDimSprite)
            DrawFlipbookFrame(A.DoorsDimSprite, DX, DY, DW, DH, SU0, SV0, SU1, SV1,
                              L(1.f, 1.f, 1.f, (1.f - Breath) * 0.74f));
        if (A.DoorsLitSprite)
            DrawFlipbookFrame(A.DoorsLitSprite, DX, DY, DW, DH, SU0, SV0, SU1, SV1,
                              L(1.f, 1.f, 1.f, Breath * 0.78f));

        const float CenterU = (Dr.U0 + Dr.U1) * 0.5f;
        const float CenterV = (Dr.V0 + Dr.V1) * 0.5f;
        const float GlowD = FMath::Max((Dr.U1 - Dr.U0) * (CoverW / FMath::Max(1.f, CoverH)), Dr.V1 - Dr.V0) * 1.35f;
        DrawGlow(CenterU, CenterV, GlowD, RGB(0xff4a0a, Breath * 0.24f));
    }

    // 5. Foreground drifting diagonal glowing fire-ember streak particles.
    constexpr int32 ForegroundEmberCount = 32;
    for (int32 EIdx = 0; EIdx < ForegroundEmberCount; ++EIdx)
    {
        const TitleFX::FEmberParticle Em = TitleFX::EvaluateForegroundEmber(Time, EIdx, ForegroundEmberCount);
        if (Em.Alpha <= 0.02f)
            continue;
        const FVector2f P = Pos(Em.U, Em.V);
        const float EW = Em.WidthH * CoverH;
        const float EH = Em.HeightH * CoverH;
        const L Tint = (Em.TintKind == 0) ? RGB(0xfff6d0, Em.Alpha)
                     : (Em.TintKind == 1) ? RGB(0xffae3a, Em.Alpha * 0.92f)
                                          : RGB(0xff6a1c, Em.Alpha * 0.86f);
        if (Em.TintKind == 0)
            DrawGlow(Em.U, Em.V, Em.WidthH * 1.15f, RGB(0xff7818, Em.Alpha * 0.24f));
        DrawRotatedPivot(TEXT("common/title/clash/fx/ember_streak"),
                         P.X - EW * .5f, P.Y - EH * .5f, EW, EH,
                         Em.Angle, FVector2f(.5f, .5f), Tint);
    }

    List.PopClip();
}

namespace TitleFX
{
static constexpr int32 LogoCharCount = 4;

struct FLogoCharDef
{
    const TCHAR* OutlineSprite;
    const TCHAR* FillSprite;
    float U0, V0, U1, V1;         // Tight crop box normalized to original clash/logo.png (2172x724)
    float PivotU, PivotV;         // Visual center-X and lower-baseline Y relative to crop box
    bool GoldPalette;             // false = cream/silver (肉, 鸽), true = gold/orange (兵, 团)
    float StartDelay;
    float StartAngle;
    float StartOffsetX;
};

struct FLogoIntroClock
{
    const void* Owner = nullptr;
    int32 VariantKey = INDEX_NONE;
    float LastHudClock = -1.f;
    float IntroTime = 0.f;

    float Advance(const void* HudPtr, int32 ArtKey, float HudClock)
    {
        const bool bReset = HudPtr != Owner || ArtKey != VariantKey ||
                            LastHudClock < 0.f || HudClock < LastHudClock - 0.01f ||
                            (HudClock - LastHudClock) > 1.5f;
        if (bReset)
        {
            Owner = HudPtr;
            VariantKey = ArtKey;
            LastHudClock = HudClock;
            IntroTime = 0.f;
            return IntroTime;
        }
        const float Dt = FMath::Min(FMath::Max(0.f, HudClock - LastHudClock), 1.f / 30.f);
        LastHudClock = HudClock;
        IntroTime += Dt;
        return IntroTime;
    }
};

struct FLogoCharState
{
    float OffsetX = 0.f;          // Normalized to LogoW
    float OffsetY = 0.f;          // Normalized to LogoH
    float ScaleX = 1.f;
    float ScaleY = 1.f;
    float Angle = 0.f;            // Radians
    float Alpha = 0.f;
    float ImpactFlash = 0.f;      // [0, 1] crisp landing flash
    float SheenBoost = 0.f;       // [0, 1] periodic idle golden sheen wave
    float ImpactAge = -1.f;       // Seconds since landing impact (< 0 before landing)
    bool bImpacted = false;
};

struct FLogoSpark
{
    float OffsetX = 0.f;          // Normalized to LogoH from char pivot
    float OffsetY = 0.f;
    float WidthH = 0.f;           // Normalized to LogoH
    float HeightH = 0.f;
    float Angle = 0.f;
    float Alpha = 0.f;
    int32 TintKind = 0;           // 0 = bright flash, 1 = palette primary, 2 = warm accent
};

inline const FLogoCharDef* LogoChars()
{
    static const FLogoCharDef Defs[LogoCharCount] = {
        { TEXT("common/title/clash/fx/logo_out_0"), TEXT("common/title/clash/fx/logo_fill_0"),
          0.006906f, 0.022099f, 0.283610f, 0.988950f, 0.503981f, 0.605743f, false, 0.08f, -0.22f, -0.055f },
        { TEXT("common/title/clash/fx/logo_out_1"), TEXT("common/title/clash/fx/logo_fill_1"),
          0.243094f, 0.011050f, 0.530847f, 0.988950f, 0.521892f, 0.605028f, false, 0.21f,  0.18f, -0.020f },
        { TEXT("common/title/clash/fx/logo_out_2"), TEXT("common/title/clash/fx/logo_fill_2"),
          0.497698f, 0.016575f, 0.756906f, 0.988950f, 0.509546f, 0.607585f, true,  0.34f, -0.18f,  0.020f },
        { TEXT("common/title/clash/fx/logo_out_3"), TEXT("common/title/clash/fx/logo_fill_3"),
          0.729282f, 0.029006f, 0.993554f, 0.988950f, 0.508185f, 0.608115f, true,  0.48f,  0.24f,  0.055f },
    };
    return Defs;
}

// Staggered Kingdom-Rush-4-style stamp entrance for "肉 → 鸽 → 兵 → 团":
//   - Drops/zooms in heavily over 0.20s with alternating tilt
//   - Squash-and-stretch spring settle over 0.38s + impact flash burst
//   - Collective sympathetic punch when the 4th character (团) slams home at t = 0.68s
//   - Subtle staggered floating idle + periodic golden sheen sweep after settling
inline FLogoCharState EvaluateLogoChar(float IntroTime, int32 CharIdx)
{
    const FLogoCharDef* Defs = LogoChars();
    const int32 Idx = FMath::Clamp(CharIdx, 0, LogoCharCount - 1);
    const FLogoCharDef& Def = Defs[Idx];

    constexpr float ImpactDur = 0.20f;
    constexpr float SettleDur = 0.38f;
    constexpr float IdleStart = 1.08f;
    const float FinaleImpactTime = Defs[LogoCharCount - 1].StartDelay + ImpactDur; // 0.68s

    FLogoCharState S;
    const float LocalT = IntroTime - Def.StartDelay;
    if (LocalT < 0.f)
        return S;

    if (LocalT < ImpactDur)
    {
        const float P = LocalT / ImpactDur;
        const float E = FMath::Pow(P, 2.2f);
        S.Alpha = SmoothStep01(P / 0.32f);
        S.ScaleX = S.ScaleY = FMath::Lerp(1.90f, 1.00f, E);
        S.OffsetY = FMath::Lerp(-0.34f, 0.f, E);
        S.OffsetX = FMath::Lerp(Def.StartOffsetX, 0.f, E);
        S.Angle = FMath::Lerp(Def.StartAngle, 0.f, E);
        return S;
    }

    S.Alpha = 1.f;
    S.bImpacted = true;
    S.ImpactAge = LocalT - ImpactDur;

    if (S.ImpactAge < SettleDur)
    {
        const float T = S.ImpactAge / SettleDur;
        const float Env = FMath::Exp(-5.2f * T) * (1.f - T);
        const float Squash = FMath::Sin(T * UE_TWO_PI * 1.15f) * Env;
        S.ScaleX = 1.f + 0.20f * Squash;
        S.ScaleY = 1.f - 0.19f * Squash;
        S.OffsetY = 0.048f * FMath::Max(0.f, Squash) - 0.020f * FMath::Max(0.f, -Squash);
        S.Angle = -Def.StartAngle * 0.28f * Squash;
    }

    S.ImpactFlash = FMath::Pow(FMath::Clamp(1.f - S.ImpactAge / 0.18f, 0.f, 1.f), 2.0f);

    // Sympathetic ripple bounce on already-landed characters when "团" slams home.
    if (Idx < LogoCharCount - 1)
    {
        const float FinalAge = IntroTime - FinaleImpactTime;
        if (FinalAge >= 0.f && FinalAge < 0.28f)
        {
            const float FT = FinalAge / 0.28f;
            const float Pulse = FMath::Sin(FT * UE_PI) * (1.f - FT);
            S.OffsetY += 0.022f * Pulse;
            S.ScaleX += 0.030f * Pulse;
            S.ScaleY += 0.030f * Pulse;
        }
    }

    // Living heroic idle float + periodic left-to-right golden sheen wave.
    if (IntroTime >= IdleStart)
    {
        const float IdleBlend = SmoothStep01((IntroTime - IdleStart) / 0.37f);
        S.OffsetY += IdleBlend * 0.0075f * FMath::Sin((IntroTime - IdleStart) * 2.1f - float(Idx) * 0.62f);

        if (IntroTime >= 2.0f)
        {
            const float WavePhase = FMath::Fmod(IntroTime - 2.0f, 5.5f);
            const float CharCenter = 0.25f + float(Idx) * 0.14f;
            S.SheenBoost = PulseGaussian(WavePhase, CharCenter, 0.16f) * IdleBlend;
            S.ScaleX += 0.026f * S.SheenBoost;
            S.ScaleY += 0.026f * S.SheenBoost;
        }
    }
    return S;
}

inline FLogoSpark EvaluateLogoSpark(float ImpactAge, int32 CharIdx, int32 SparkIdx, int32 TotalSparks)
{
    FLogoSpark Sp;
    constexpr float SparkLife = 0.42f;
    if (ImpactAge < 0.f || ImpactAge >= SparkLife)
        return Sp;

    const float T = ImpactAge / SparkLife;
    const int32 Seed = CharIdx * 113 + SparkIdx * 37 + 19;
    const float H1 = Hash01(Seed);
    const float H2 = Hash01(Seed + 7);
    const float BaseAngle = (float(SparkIdx) / float(FMath::Max(1, TotalSparks))) * UE_TWO_PI
                          + (H1 - 0.5f) * 0.48f - 0.35f;
    const float Speed = (CharIdx == LogoCharCount - 1 ? 0.56f : 0.44f) * (0.72f + 0.55f * H2);
    const float EaseOut = 1.f - FMath::Pow(1.f - T, 2.6f);
    const float Gravity = 0.16f * T * T;

    const float Vx = FMath::Cos(BaseAngle) * Speed;
    const float Vy = FMath::Sin(BaseAngle) * Speed;
    Sp.OffsetX = Vx * EaseOut;
    Sp.OffsetY = Vy * EaseOut + Gravity;
    Sp.WidthH = FMath::Lerp(0.16f, 0.05f, T) * (0.75f + 0.50f * H1);
    Sp.HeightH = Sp.WidthH * 0.32f;
    const float InstVy = Vy * (1.f - T) + 0.32f * T;
    const float InstVx = Vx * (1.f - T);
    Sp.Angle = FMath::Atan2(InstVy, InstVx);
    Sp.Alpha = (1.f - SmoothStep01((T - 0.25f) / 0.75f)) * (0.72f + 0.28f * H2);
    Sp.TintKind = SparkIdx % 3;
    return Sp;
}
} // namespace TitleFX

void FPaint::ClashLogo(float X, float Y, float LogoW, float LogoH)
{
    static TitleFX::FLogoIntroClock IntroClock;
    const float IntroTime = IntroClock.Advance(&H, int32(H.TitleArt), H.Clock);

    const TitleFX::FLogoCharDef* Defs = TitleFX::LogoChars();
    UTexture2D* OutTex[TitleFX::LogoCharCount];
    UTexture2D* FillTex[TitleFX::LogoCharCount];
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        OutTex[C] = H.Image(Defs[C].OutlineSprite);
        FillTex[C] = H.Image(Defs[C].FillSprite);
        if (!OutTex[C] || !FillTex[C])
        {
            Art(TEXT("common/title/clash/logo"), X, Y, LogoW, LogoH, false);
            return;
        }
    }

    auto DrawCharTex = [&](UTexture2D* Tex, float CX, float CY, float W, float H,
                           float Angle, FVector2f PivotUV, L Tint)
    {
        if (!Tex || W <= 0.f || H <= 0.f || Tint.A <= 0.004f)
            return;
        FSlateBrush Brush;
        Brush.DrawAs = ESlateBrushDrawType::Image;
        Brush.SetResourceObject(Tex);
        const FVector2f Pivot(W * S * PivotUV.X, H * S * PivotUV.Y);
        Draw::MakeRotatedBox(List, ++Z, Rect(CX, CY, W, H), &Brush, ESlateDrawEffect::NoPixelSnapping,
                             Angle, Pivot, FSlateDrawElement::RelativeToElement, Tint);
    };

    TitleFX::FLogoCharState States[TitleFX::LogoCharCount];
    float AnchorX[TitleFX::LogoCharCount];
    float AnchorY[TitleFX::LogoCharCount];
    float DrawW[TitleFX::LogoCharCount];
    float DrawH[TitleFX::LogoCharCount];
    float DrawX[TitleFX::LogoCharCount];
    float DrawY[TitleFX::LogoCharCount];

    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        const auto& D = Defs[C];
        States[C] = TitleFX::EvaluateLogoChar(IntroTime, C);
        const float RW = (D.U1 - D.U0) * LogoW;
        const float RH = (D.V1 - D.V0) * LogoH;
        const float RX = X + D.U0 * LogoW;
        const float RY = Y + D.V0 * LogoH;
        AnchorX[C] = RX + D.PivotU * RW + States[C].OffsetX * LogoW;
        AnchorY[C] = RY + D.PivotV * RH + States[C].OffsetY * LogoH;
        DrawW[C] = RW * States[C].ScaleX;
        DrawH[C] = RH * States[C].ScaleY;
        DrawX[C] = AnchorX[C] - DrawW[C] * D.PivotU;
        DrawY[C] = AnchorY[C] - DrawH[C] * D.PivotV;
    }

    // Pass 0 (Behind): Impact landing glow burst & subtle idle sheen halo.
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        const auto& D = Defs[C];
        const auto& St = States[C];
        if (St.bImpacted && St.ImpactAge < 0.36f)
        {
            const float GT = St.ImpactAge / 0.36f;
            const float GAlpha = (1.f - TitleFX::SmoothStep01(GT)) * (C == TitleFX::LogoCharCount - 1 ? 0.72f : 0.56f);
            const float GD = LogoH * FMath::Lerp(0.75f, 1.85f, TitleFX::SmoothStep01(GT));
            const L OuterCol = D.GoldPalette ? RGB(0xff6a14, GAlpha * 0.65f) : RGB(0xb8d8ff, GAlpha * 0.55f);
            const L CoreCol = D.GoldPalette ? RGB(0xffd048, GAlpha) : RGB(0xfff0c8, GAlpha);
            Art(TEXT("common/title/clash/fx/glow_soft"), AnchorX[C] - GD * 0.5f, AnchorY[C] - GD * 0.5f, GD, GD, false, OuterCol);
            Art(TEXT("common/title/clash/fx/glow_soft"), AnchorX[C] - GD * 0.30f, AnchorY[C] - GD * 0.30f, GD * 0.60f, GD * 0.60f, false, CoreCol);
        }
        if (St.SheenBoost > 0.02f)
        {
            const float SD = LogoH * 1.18f;
            const L SheenCol = D.GoldPalette ? RGB(0xffd868, St.SheenBoost * 0.24f) : RGB(0xfff4dc, St.SheenBoost * 0.18f);
            Art(TEXT("common/title/clash/fx/glow_soft"), AnchorX[C] - SD * 0.5f, AnchorY[C] - SD * 0.5f, SD, SD, false, SheenCol);
        }
    }

    // Pass 1 (Unified Outlines for Landed Chars): Draw all landed dark outlines before any landed face fills so seams fuse seamlessly.
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        if (!States[C].bImpacted || States[C].Alpha <= 0.004f)
            continue;
        DrawCharTex(OutTex[C], DrawX[C], DrawY[C], DrawW[C], DrawH[C],
                    States[C].Angle, FVector2f(Defs[C].PivotU, Defs[C].PivotV),
                    L(1.f, 1.f, 1.f, States[C].Alpha));
    }

    // Pass 2 (Crisp Faces & 3D Bevels for Landed Chars): Draw all landed faces with subtle impact/sheen flash boost.
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        const auto& St = States[C];
        if (!St.bImpacted || St.Alpha <= 0.004f)
            continue;
        const float Boost = 0.45f * St.ImpactFlash + 0.16f * St.SheenBoost;
        DrawCharTex(FillTex[C], DrawX[C], DrawY[C], DrawW[C], DrawH[C],
                    St.Angle, FVector2f(Defs[C].PivotU, Defs[C].PivotV),
                    L(1.f + Boost, 1.f + Boost * 0.92f, 1.f + Boost * 0.72f, St.Alpha));
    }

    // Pass 2b (In-Flight Chars On Top): Keep each flying character's outline and face paired so it cleanly stamps over landed neighbors.
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        const auto& St = States[C];
        if (St.bImpacted || St.Alpha <= 0.004f)
            continue;
        DrawCharTex(OutTex[C], DrawX[C], DrawY[C], DrawW[C], DrawH[C],
                    St.Angle, FVector2f(Defs[C].PivotU, Defs[C].PivotV),
                    L(1.f, 1.f, 1.f, St.Alpha));
        DrawCharTex(FillTex[C], DrawX[C], DrawY[C], DrawW[C], DrawH[C],
                    St.Angle, FVector2f(Defs[C].PivotU, Defs[C].PivotV),
                    L(1.f, 1.f, 1.f, St.Alpha));
    }

    // Pass 3 (In Front): Brief impact flash glint & radiating ember_streak sparks.
    for (int32 C = 0; C < TitleFX::LogoCharCount; ++C)
    {
        const auto& D = Defs[C];
        const auto& St = States[C];
        if (!St.bImpacted)
            continue;

        if (St.ImpactFlash > 0.05f)
        {
            const float FD = LogoH * (0.58f + 0.45f * (1.f - St.ImpactFlash));
            const L FlashCol = D.GoldPalette ? RGB(0xfff0a8, St.ImpactFlash * 0.42f) : RGB(0xffffff, St.ImpactFlash * 0.36f);
            Art(TEXT("common/title/clash/fx/glow_soft"), AnchorX[C] - FD * 0.5f, AnchorY[C] - FD * 0.5f, FD, FD, false, FlashCol);
        }

        const int32 SparkCount = (C == TitleFX::LogoCharCount - 1) ? 10 : 6;
        if (St.ImpactAge < 0.42f)
        {
            if (auto* SparkTex = H.Image(TEXT("common/title/clash/fx/ember_streak")))
            {
                for (int32 K = 0; K < SparkCount; ++K)
                {
                    const TitleFX::FLogoSpark Sp = TitleFX::EvaluateLogoSpark(St.ImpactAge, C, K, SparkCount);
                    if (Sp.Alpha <= 0.02f)
                        continue;
                    const float SX = AnchorX[C] + Sp.OffsetX * LogoH;
                    const float SY = AnchorY[C] + Sp.OffsetY * LogoH;
                    const float SW = Sp.WidthH * LogoH;
                    const float SH = Sp.HeightH * LogoH;
                    const L Col = (Sp.TintKind == 0) ? RGB(0xfffbe0, Sp.Alpha)
                                : D.GoldPalette
                                    ? ((Sp.TintKind == 1) ? RGB(0xffca3a, Sp.Alpha * 0.95f) : RGB(0xff6b1a, Sp.Alpha * 0.90f))
                                    : ((Sp.TintKind == 1) ? RGB(0xfff0cc, Sp.Alpha * 0.92f) : RGB(0xb8dcff, Sp.Alpha * 0.88f));
                    DrawCharTex(SparkTex, SX - SW * 0.5f, SY - SH * 0.5f, SW, SH,
                                Sp.Angle, FVector2f(0.5f, 0.5f), Col);
                }
            }
        }
    }
}
