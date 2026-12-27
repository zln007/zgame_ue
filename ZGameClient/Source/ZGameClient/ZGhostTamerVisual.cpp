#include "ZGhostTamerVisual.h"
#include "ZBattle.h"
#include "ZMarch.h"

namespace ZGame
{
namespace GhostTamerArt
{
using Color = FLinearColor;

// Gothic blood-crimson & obsidian ink palette matching ghost_tamer_v2.png.
const Color Obsidian(.006f, .002f, .005f);
const Color VoidBlack(.002f, .001f, .004f);
const Color AbyssBruise(.028f, .008f, .042f);
const Color RiftRimBase(.56f, .14f, .28f);
const Color RiftHairBase(.88f, .76f, .88f);
const Color DarkWine(.16f, .004f, .012f);
const Color BloodCrimson(.76f, .014f, .025f);
const Color Vermilion(1.f, .09f, .03f);
const Color HotCore(1.f, .72f, .34f);
const Color GoldRim(.80f, .46f, .07f);
const Color GoldCore(1.f, .84f, .38f);

struct FFlameTone
{
    Color Ink, Shadow, Mid, Tip, Core;
};

const FFlameTone CursedFlame{Obsidian, Color(.12f, .003f, .010f), Color(.74f, .018f, .032f), Color(.96f, .10f, .06f), Color(1.f, .68f, .48f)};
const FFlameTone SovereignFlame{Obsidian, Color(.12f, .003f, .010f), Color(.74f, .018f, .032f), Color(.96f, .14f, .06f), GoldCore};

// Rank tones aligned with property.xlsx (career_rule) and ZLandscapeUI.cpp Grade[] in linear RGB:
// 1=普通绿, 2=稀有蓝, 3=史诗紫, 4=传说金黄, 5=远古红.
const FFlameTone& FlameToneForRank(int32 Rank)
{
    static const FFlameTone RankTones[5] = {
        // 1 普通 - Cold Corpse-Jade / Will-o'-the-Wisp Green
        {Color(.004f, .006f, .005f), Color(.006f, .090f, .028f), Color(.05f, .64f, .22f), Color(.20f, .92f, .36f), Color(.72f, 1.f, .82f)},
        // 2 稀有 - Chilling Abyssal Sapphire Blue
        {Color(.004f, .005f, .010f), Color(.006f, .040f, .18f), Color(.04f, .34f, .92f), Color(.14f, .68f, 1.f), Color(.68f, .94f, 1.f)},
        // 3 史诗 - Sinister Underworld Amethyst Purple
        {Color(.006f, .002f, .010f), Color(.070f, .008f, .20f), Color(.44f, .08f, .92f), Color(.72f, .26f, 1.f), Color(.92f, .72f, 1.f)},
        // 4 传说 - Haunted Sovereign Soul-Gold
        {Color(.007f, .005f, .002f), Color(.16f, .060f, .006f), Color(.92f, .50f, .05f), Color(1.f, .76f, .18f), Color(1.f, .95f, .72f)},
        // 5 远古 - Cursed Blood-Crimson
        {Obsidian, Color(.14f, .004f, .012f), Color(.84f, .035f, .04f), Color(1.f, .18f, .08f), Color(1.f, .76f, .58f)},
    };
    return RankTones[FMath::Clamp(Rank, 1, 5) - 1];
}

// Tapered calligraphic strip with needle-sharp ends, mirroring FOniPaint's Ribbon.
template<typename CurveFn>
void Ribbon(FSurface& S, CurveFn At, FVector Axis, float Width, Color Start, Color End, int32 Steps)
{
    if (Steps <= 0 || Width <= .01f)
        return;
    FVector P = At(0.f), W = FVector::ZeroVector;
    Color C = Start;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const FVector Q = At(T);
        const FVector Delta = Q - P;
        const FVector N = Delta.SizeSquared() > 1e-6
            ? Axis.Cross(Delta).GetSafeNormal() * (Width * FMath::Sqrt(FMath::Max(0.f, 4.f * T * (1.f - T))))
            : W;
        const Color Shade = FMath::Lerp(Start, End, T);
        S.Quad(P - W, P + W, Q + N, Q - N, C, Shade);
        P = Q;
        W = N;
        C = Shade;
    }
}

// Asymmetric taper: stays fuller toward the leading tip (T->1) and feathers cleanly at the tail (T->0).
template<typename CurveFn>
void SlashRibbon(FSurface& S, CurveFn At, FVector Axis, float Width, Color Tail, Color Tip, int32 Steps)
{
    if (Steps <= 0 || Width <= .01f)
        return;
    FVector P = At(0.f), W = FVector::ZeroVector;
    Color C = Tail;
    for (int32 I = 1; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const FVector Q = At(T);
        const FVector Delta = Q - P;
        const float Profile = FMath::Sqrt(FMath::Max(0.f, 1.f - T)) * (.35f + .65f * FMath::Sin(PI * FMath::Pow(T, .65f)));
        const FVector N = Delta.SizeSquared() > 1e-6
            ? Axis.Cross(Delta).GetSafeNormal() * (Width * FMath::Min(1.f, Profile * 1.35f))
            : W;
        const Color Shade = FMath::Lerp(Tail, Tip, T);
        S.Quad(P - W, P + W, Q + N, Q - N, C, Shade);
        P = Q;
        W = N;
        C = Shade;
    }
}

// Broken calligraphic arc with razor-tapered ends, layered obsidian ink -> rim -> hot hairline.
void BrushArc(FSurface& Ink, FSurface& Glow, FVector Center, FVector X, FVector Y,
              float Rx, float Ry, float StartAng, float SweepAng, float Width,
              Color Rim, Color Hot, float Alpha, int32 Steps, Color Shadow = DarkWine)
{
    if (Alpha <= .005f || Steps < 2 || Width <= .05f)
        return;
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    auto At = [&](float T)
    {
        const float Ang = StartAng + SweepAng * T;
        float S, C;
        FMath::SinCos(&S, &C, Ang);
        return Center + X * (Rx * C) + Y * (Ry * S);
    };
    const float W = Width * Scale;
    Ribbon(Ink, At, Axis, W * 1.48f, Obsidian.CopyWithNewOpacity(Alpha * .90f), Shadow.CopyWithNewOpacity(Alpha * .78f), Steps);
    Ribbon(Ink, At, Axis, W * .88f, Rim.CopyWithNewOpacity(Alpha * .96f), Rim.CopyWithNewOpacity(Alpha * .72f), Steps);
    Ribbon(Glow, At, Axis, W * .40f, Hot.CopyWithNewOpacity(Alpha * .88f), Rim.CopyWithNewOpacity(Alpha * .18f), Steps);
}

// 3-column feathered strip (edge alpha = 0 -> translucent core -> edge alpha = 0) for ethereal mist trails.
template<typename CurveFn>
void FeatheredRibbon(FSurface& S, CurveFn At, FVector Axis, float Width, Color Start, Color End, int32 Steps)
{
    if (Steps <= 0 || Width <= .01f)
        return;
    int32 Last = INDEX_NONE;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const FVector P = At(T);
        const FVector P0 = At(FMath::Max(0.f, T - .02f));
        const FVector P1 = At(FMath::Min(1.f, T + .02f));
        const FVector Delta = P1 - P0;
        const float Prof = FMath::Sqrt(FMath::Max(0.f, 4.f * T * (1.f - T)));
        const FVector N = Delta.SizeSquared() > 1e-6
            ? Axis.Cross(Delta).GetSafeNormal() * (Width * Prof)
            : FVector::ZeroVector;
        const Color Mid = FMath::Lerp(Start, End, T);
        const Color Edge = Mid.CopyWithNewOpacity(0.f);
        const int32 J = S.Add(P - N, Edge);
        S.Add(P, Mid);
        S.Add(P + N, Edge);
        if (Last != INDEX_NONE)
        {
            for (int32 K = 0; K < 2; ++K)
            {
                S.Face(Last + K, J + K, J + K + 1);
                S.Face(Last + K, J + K + 1, Last + K + 1);
            }
        }
        Last = J;
    }
}

// 5-column feathered ghostly ground arc: outer mist fades to 0, dark sinister spine hugs translucent spectral rim.
void GhostArc(FSurface& Ink, FSurface& Glow, FVector Center, FVector X, FVector Y,
              float Rx, float Ry, float StartAng, float SweepAng, float Width,
              const FFlameTone& Tone, float Alpha, int32 Steps)
{
    if (Alpha <= .005f || Steps < 2 || Width <= .05f)
        return;
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    int32 LastInk = INDEX_NONE;
    int32 LastGlow = INDEX_NONE;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / Steps;
        const float Ang = StartAng + SweepAng * T;
        float S, C;
        FMath::SinCos(&S, &C, Ang);
        const float EndFade = FMath::Sin(PI * T);
        const float Prof = FMath::Pow(FMath::Max(0.f, EndFade), .68f);
        const FVector P = Center + X * (Rx * C) + Y * (Ry * S);
        const FVector Tang = -X * (Rx * S) + Y * (Ry * C);
        const FVector N = Tang.SizeSquared() > 1e-6
            ? Axis.Cross(Tang).GetSafeNormal() * (Width * Scale * Prof)
            : FVector::ZeroVector;
        const float A = Alpha * EndFade;

        const int32 JI = Ink.Add(P - N * 1.75f, Tone.Shadow.CopyWithNewOpacity(0.f));
        Ink.Add(P - N * .68f, Tone.Shadow.CopyWithNewOpacity(A * .62f));
        Ink.Add(P, Tone.Ink.CopyWithNewOpacity(A * .58f));
        Ink.Add(P + N * .52f, Tone.Mid.CopyWithNewOpacity(A * .78f));
        Ink.Add(P + N * 1.65f, Tone.Mid.CopyWithNewOpacity(0.f));
        if (LastInk != INDEX_NONE)
        {
            for (int32 K = 0; K < 4; ++K)
            {
                Ink.Face(LastInk + K, JI + K, JI + K + 1);
                Ink.Face(LastInk + K, JI + K + 1, LastInk + K + 1);
            }
        }
        LastInk = JI;

        const Color Filament = FMath::Lerp(Tone.Mid, Tone.Core, .45f + .55f * EndFade).CopyWithNewOpacity(A * .72f);
        const int32 JG = Glow.Add(P - N * .85f, Tone.Mid.CopyWithNewOpacity(0.f));
        Glow.Add(P + N * .38f, Filament);
        Glow.Add(P + N * 1.25f, Tone.Mid.CopyWithNewOpacity(0.f));
        if (LastGlow != INDEX_NONE)
        {
            for (int32 K = 0; K < 2; ++K)
            {
                Glow.Face(LastGlow + K, JG + K, JG + K + 1);
                Glow.Face(LastGlow + K, JG + K + 1, LastGlow + K + 1);
            }
        }
        LastGlow = JG;
    }
}

// 5-column feathered eerie ghost flame (inspired by YomiArt::Lick):
// outer edges fade smoothly to 0, lower tail tapers to 0 along TrailDir (never cut off), dark hollow core writhes inside.
void GhostWisp(FSurface& Ink, FSurface& Glow, FVector Center, FVector X, FVector Y, FVector TrailDir,
               float K, float Phase, const FFlameTone& Tone, float Alpha, bool Mobile, bool Empowered)
{
    if (Alpha <= .005f)
        return;
    const int32 Steps = Mobile ? 7 : 12;
    const float H = (Empowered ? 4.35f : 3.75f) * K;
    const float WBase = (Empowered ? 1.42f : 1.18f) * K;

    // Soft atmospheric aura halo & pale soul-heart nested in the floating teardrop belly.
    Glow.Disc(Center + Y * (K * .65f), X * (K * (Empowered ? 3.4f : 2.8f)), Y * (K * (Empowered ? 3.8f : 3.1f)),
              Tone.Mid.CopyWithNewOpacity((Empowered ? .28f : .22f) * Alpha), Color::Transparent, 10);

    int32 LastInk = INDEX_NONE;
    int32 LastGlow = INDEX_NONE;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float V = float(I) / Steps;
        const float Teardrop = FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * FMath::Pow(V, .72f))), 1.05f)
                             * FMath::Pow(1.f - V, .28f);
        const float Flicker = .86f + .14f * FMath::Cos(Phase - V * 9.5f);
        const float WMag = WBase * Teardrop * Flicker;
        const float VFade = FMath::SmoothStep(0.f, .24f, V) * FMath::Pow(1.f - V, .82f);
        const float Wave = FMath::Sin(Phase - 7.6f * V);
        const float Curl = V * (.72f * Wave + .30f * FMath::Sin(1.65f * Phase - 12.2f * V) + .40f * FMath::Sin(Phase * .53f));
        const float TailPull = FMath::Square(1.f - FMath::Min(1.f, V * 2.1f));
        const FVector P = Center + Y * (H * (V - .28f)) + TrailDir * (K * 1.10f * TailPull) + X * (WBase * .85f * Curl);
        const FVector W = X * WMag;

        const float EdgeA = Alpha * VFade;
        const float HollowA = Alpha * FMath::SmoothStep(.06f, .24f, V) * FMath::Pow(1.f - V, 1.15f) * .78f;
        const Color RimL = FMath::Lerp(Tone.Shadow, Tone.Mid, .65f + .35f * (1.f - V)).CopyWithNewOpacity(EdgeA * .62f);
        const Color Hollow = Tone.Ink.CopyWithNewOpacity(HollowA);
        const Color RimR = FMath::Lerp(Tone.Mid, Tone.Tip, .35f + .45f * (1.f - V)).CopyWithNewOpacity(EdgeA * .68f);

        const int32 JI = Ink.Add(P - W * 1.65f, Tone.Shadow.CopyWithNewOpacity(0.f));
        Ink.Add(P - W * .62f, RimL);
        Ink.Add(P + W * (.10f * Wave), Hollow);
        Ink.Add(P + W * .58f, RimR);
        Ink.Add(P + W * 1.65f, Tone.Mid.CopyWithNewOpacity(0.f));
        if (LastInk != INDEX_NONE)
        {
            for (int32 J = 0; J < 4; ++J)
            {
                Ink.Face(LastInk + J, JI + J, JI + J + 1);
                Ink.Face(LastInk + J, JI + J + 1, LastInk + J + 1);
            }
        }
        LastInk = JI;

        const Color GlowMid = FMath::Lerp(Tone.Mid, Tone.Tip, .45f * (1.f - V))
                                  .CopyWithNewOpacity(EdgeA * (Empowered ? .58f : .46f));
        const int32 JG = Glow.Add(P - W * 1.35f, Tone.Mid.CopyWithNewOpacity(0.f));
        Glow.Add(P + W * (.16f * Wave), GlowMid);
        Glow.Add(P + W * 1.35f, Tone.Mid.CopyWithNewOpacity(0.f));
        if (LastGlow != INDEX_NONE)
        {
            for (int32 J = 0; J < 2; ++J)
            {
                Glow.Face(LastGlow + J, JG + J, JG + J + 1);
                Glow.Face(LastGlow + J, JG + J + 1, LastGlow + J + 1);
            }
        }
        LastGlow = JG;
    }

    // Eerie glowing will-o'-the-wisp soul heart nestled smoothly inside the belly.
    Glow.Disc(Center + Y * (K * .15f), X * (K * .78f), Y * (K * 1.05f),
              Tone.Core.CopyWithNewOpacity(.62f * Alpha), Tone.Mid.CopyWithNewOpacity(0.f), 8);

    // Desktop-only forked translucent dark-smoke curl peeling off the flame shoulder.
    if (!Mobile)
    {
        const FVector SmokeBase = Center + X * (K * .55f) + Y * (K * .7f);
        const FVector Axis = X.Cross(Y).GetSafeNormal();
        auto SmokePath = [&](float T)
        {
            const float Sway = FMath::Sin(T * 5.f - Phase * .8f) * .45f * K * T;
            return SmokeBase + Y * (K * 2.2f * T) + X * (K * (.85f * T + .25f * T * T) + Sway) + TrailDir * (K * .6f * T);
        };
        FeatheredRibbon(Ink, SmokePath, Axis, X.Size() * (K * .52f),
                        Tone.Shadow.CopyWithNewOpacity(.38f * Alpha), Tone.Shadow.CopyWithNewOpacity(0.f), 6);
    }

    // Desktop-only 4-star detaching floating spirit ember speck.
    if (Empowered && !Mobile)
    {
        const float Lift = FMath::Frac(Phase * .18f);
        const float EA = FMath::Sin(PI * Lift) * Alpha * .88f;
        const FVector EP = Center + Y * (K * (1.8f + Lift * 2.4f)) + X * (K * FMath::Sin(Lift * 7.f + Phase) * .55f)
                         + TrailDir * (K * Lift * .7f);
        const float R = K * (.65f * (1.f - .35f * Lift));
        Glow.Disc(EP, X * R, Y * (R * 1.25f), Tone.Core.CopyWithNewOpacity(EA), Color::Transparent, 6);
    }
}

// Razor-thin speed spark / ash fleck aligned along Dir.
void Streak(FSurface& S, FVector P, FVector Dir, FVector Perp, float Len, float Wid, Color Tip, Color Tail)
{
    const FVector Back = P - Dir * (Len * 1.35f);
    const FVector Front = P + Dir * (Len * .65f);
    S.Quad(Back, P + Perp * Wid, Front, P - Perp * Wid, Tail, Tip);
}

// Slender S-curved 3-layer cursed flame tongue with softly tapered lower root (no cut-off base).
void FlameTongue(FSurface& Ink, FSurface& Glow, FVector Root, FVector Across, FVector Rise,
                 float Phase, const FFlameTone& Tone, float Alpha, bool Mobile)
{
    if (Alpha <= .005f)
        return;
    const int32 Steps = Mobile ? 5 : 8;
    const float Sway = FMath::Sin(Phase);
    const float Curl = .42f + .22f * FMath::Cos(Phase * .83f);
    auto DrawStrand = [&](FSurface& Layer, FVector Base, FVector WVec, FVector HVec,
                          float WidthMul, float LengthMul, Color RootC, Color TipC, float Opacity)
    {
        FVector Prev = Base, PW = WVec * (WidthMul * .15f);
        Color PC = RootC.CopyWithNewOpacity(Opacity * .15f);
        for (int32 I = 1; I <= Steps; ++I)
        {
            const float T = float(I) / Steps;
            const float Bend = FMath::Sin(T * 4.4f - Phase * .9f) * .48f * T + Curl * T * T * Sway;
            const FVector Q = Base + HVec * (LengthMul * T) + WVec * Bend;
            const float Taper = FMath::SmoothStep(0.f, .22f, T) * FMath::Pow(1.f - T, .88f) * (1.f + .28f * FMath::Sin(PI * T));
            const float EnvA = FMath::SmoothStep(0.f, .20f, T) * (1.f - .38f * T);
            const FVector NW = WVec * (WidthMul * FMath::Max(.04f, Taper));
            const Color Shade = FMath::Lerp(RootC, TipC, T).CopyWithNewOpacity(Opacity * EnvA);
            Layer.Quad(Prev - PW, Prev + PW, Q + NW, Q - NW, PC, Shade);
            Prev = Q;
            PW = NW;
            PC = Shade;
        }
    };

    Glow.Disc(Root + Rise * .75, Across * 2.2, Rise * 2.0,
              Tone.Mid.CopyWithNewOpacity(.34f * Alpha), Color::Transparent, 8);
    // Main sweeping obsidian envelope
    DrawStrand(Ink, Root, Across, Rise, 1.0f, 3.0f, Tone.Ink, Tone.Shadow, Alpha * .96f);
    // Smaller forked secondary curl
    DrawStrand(Ink, Root + Across * .38f, Across * .58f, Rise * .76f - Across * .32f,
               .68f, 2.35f, Tone.Ink, Tone.Mid, Alpha * .84f);
    // Saturated crimson / job-colored mid flame
    DrawStrand(Ink, Root + Rise * .12f, Across, Rise, .68f, 2.48f, Tone.Mid, Tone.Tip, Alpha * .98f);
    // Thin incandescent ember core
    DrawStrand(Glow, Root + Rise * .16f, Across, Rise, .36f, 1.82f, Tone.Core, Tone.Mid, Alpha * .96f);
}

Color AccentForJob(int32 JobId)
{
    return JobId == 5 ? Color(.18f, .88f, .44f)
         : JobId == 4 ? Color(.48f, .28f, .98f)
         : JobId == 3 ? Color(.94f, .58f, .12f)
         : JobId == 2 ? Color(.92f, .12f, .34f)
         : BloodCrimson;
}

void GroundGlow(FSurface& Glow, FVector Center, FVector X, FVector Y, float Rx, float Ry, Color Tint, float Alpha)
{
    Glow.Disc(Center, X * Rx, Y * Ry, Tint.CopyWithNewOpacity(Alpha), Color::Transparent, 12);
}

// Deterministic signed pseudo-random value in [-1, 1] for crisp jagged spatial fractures.
float RiftNoise(int32 Seed, int32 Index)
{
    uint32 H = uint32(Seed) * 747796405u + uint32(Index) * 2891336453u + 1013904223u;
    H = ((H >> ((H >> 28u) + 4u)) ^ H) * 277803737u;
    H = (H >> 22u) ^ H;
    return float(H & 0xFFFFu) / 32767.5f - 1.f;
}

// Multi-segment jagged angular fracture crack, needle-tapered at both ends.
// Dominant pitch-black void core (~85%) with thin rim and crisp hairline so it reads sharply on any tile.
void SpatialCrack(FSurface& Ink, FSurface& Glow, FVector Start, FVector End, FVector Axis,
                  float Width, float Jagged, int32 Seed, Color Rim, Color Hair, float Alpha, int32 Segs = 5)
{
    if (Alpha <= .005f || Segs < 2 || Width <= .01f)
        return;
    const FVector Delta = End - Start;
    const double LenSq = Delta.SizeSquared();
    if (LenSq <= 1e-6)
        return;
    const FVector Normal = Axis.Cross(Delta / FMath::Sqrt(LenSq)).GetSafeNormal();
    const float Scale = FMath::Max(0.01f, float(FMath::Sqrt(FMath::Max(1e-6, Axis.SizeSquared()))));
    (void)Scale;

    TArray<FVector, TInlineAllocator<12>> Pts;
    Pts.Reserve(Segs + 1);
    for (int32 I = 0; I <= Segs; ++I)
    {
        const float T = float(I) / float(Segs);
        const float Envelope = (I == 0 || I == Segs) ? 0.f : (0.55f + 0.45f * FMath::Sin(PI * T));
        const float Jitter = RiftNoise(Seed, I * 3 + 1) * Jagged * Envelope;
        Pts.Add(FMath::Lerp(Start, End, T) + Normal * Jitter);
    }

    auto DrawPass = [&](FSurface& S, float WScale, Color CoreCol, Color TipCol)
    {
        for (int32 I = 0; I < Segs; ++I)
        {
            const float T0 = float(I) / float(Segs);
            const float T1 = float(I + 1) / float(Segs);
            const float P0 = FMath::Sqrt(FMath::Max(0.f, 4.f * T0 * (1.f - T0)));
            const float P1 = FMath::Sqrt(FMath::Max(0.f, 4.f * T1 * (1.f - T1)));
            const FVector SegDir = Pts[I + 1] - Pts[I];
            const FVector SegN = SegDir.SizeSquared() > 1e-6
                ? Axis.Cross(SegDir).GetSafeNormal()
                : Normal;
            const FVector W0 = SegN * (Width * WScale * FMath::Max(0.06f, P0));
            const FVector W1 = SegN * (Width * WScale * FMath::Max(0.06f, P1));
            const Color C0 = FMath::Lerp(TipCol, CoreCol, P0);
            const Color C1 = FMath::Lerp(TipCol, CoreCol, P1);
            S.Quad(Pts[I] - W0, Pts[I] + W0, Pts[I + 1] + W1, Pts[I + 1] - W1, C0, C1);
        }
    };

    // Thin outer bruise/rim backing, dominant pitch-black void fracture, razor-thin inner hairline.
    DrawPass(Ink, 1.48f, Rim.CopyWithNewOpacity(Alpha * .68f), AbyssBruise.CopyWithNewOpacity(0.f));
    DrawPass(Ink, 1.00f, VoidBlack.CopyWithNewOpacity(Alpha * .95f), VoidBlack.CopyWithNewOpacity(Alpha * .42f));
    DrawPass(Glow, 0.34f, Hair.CopyWithNewOpacity(Alpha * .65f), Rim.CopyWithNewOpacity(Alpha * .15f));
}

// Crisp angular obsidian diamond shard with a thin glowing fracture bevel along its leading edge.
void SpatialShard(FSurface& Ink, FSurface& Glow, FVector Center, FVector Dir, FVector Perp,
                  float Len, float Wid, Color Rim, Color Hair, float Alpha)
{
    if (Alpha <= .005f || Len <= .05f || Wid <= .02f)
        return;
    const FVector Tip = Center + Dir * (Len * .62f);
    const FVector Tail = Center - Dir * (Len * .78f);
    const FVector Left = Center + Perp * Wid + Dir * (Len * .06f);
    const FVector Right = Center - Perp * Wid - Dir * (Len * .08f);

    Ink.Quad(Tail, Left, Tip, Right, VoidBlack.CopyWithNewOpacity(Alpha * .94f), VoidBlack.CopyWithNewOpacity(Alpha * .88f));
    // Thin leading-edge bevel for Kingdom Rush 4 crisp silhouette readability.
    const FVector RimL = Center + Perp * (Wid * .62f) + Dir * (Len * .10f);
    Glow.Quad(Left, Tip, Tip - Dir * (Len * .16f), RimL, Hair.CopyWithNewOpacity(Alpha * .78f), Rim.CopyWithNewOpacity(Alpha * .22f));
}

// Surrounding jagged black spatial crack layout anchored around a unit silhouette.
// Draws 3 cracks on Mobile, 4 on Base desktop, 6 on Advanced (半神御鬼者) desktop (adding upper crown-arc pair).
void DrawSurroundingCracks(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y,
                           float Scale, float Extent, float Alpha, bool Advanced, bool Mobile, int32 Seed)
{
    if (Alpha <= .005f || Extent <= .02f)
        return;
    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const Color Rim = Advanced ? GoldRim : RiftRimBase;
    const Color Hair = Advanced ? GoldCore : RiftHairBase;
    const Color SecRim = Advanced ? BloodCrimson : Rim;

    struct FCrackSpec
    {
        float X0, Y0, X1, Y1, Width;
    };
    static const FCrackSpec Specs[6] = {
        {-25.f, 12.f, -15.f, 34.f, 2.5f}, // left flanking
        { 26.f, 10.f,  17.f, 32.f, 2.4f}, // right flanking
        {-19.f, 41.f,  -7.f, 54.f, 2.1f}, // upper-left
        { 21.f, 40.f,   9.f, 56.f, 2.2f}, // upper-right
        {-12.f, 60.f,  -2.f, 69.f, 1.9f}, // advanced crown left
        { 14.f, 59.f,   3.f, 70.f, 1.9f}, // advanced crown right
    };
    const int32 Count = Mobile ? 3 : (Advanced ? 6 : 4);
    for (int32 I = 0; I < Count; ++I)
    {
        const auto& C = Specs[I];
        const FVector A = Foot + X * C.X0 + Y * C.Y0;
        const FVector B = Foot + X * C.X1 + Y * C.Y1;
        const FVector Mid = (A + B) * .5f;
        const FVector Half = (B - A) * (.5f * Extent);
        const bool GoldAccent = Advanced && (I == 0 || I >= 4);
        SpatialCrack(Ink, Glow, Mid - Half, Mid + Half, Axis,
                     C.Width * Scale * (.55f + .45f * Extent),
                     3.6f * Scale, Seed * 31 + I * 17,
                     GoldAccent ? GoldRim : SecRim, Hair, Alpha, Mobile ? 4 : 5);
    }
}

// Main vertical, slightly tilted jagged pitch-black spatial tear starting at Y = 4.5f
// so it stays safely above hex tiles even when drawn on the back pass (+ Look * 1.5).
void SpatialFissure(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y,
                    float Open, float HeightScale, float Alpha, bool Advanced, bool Mobile, int32 Seed)
{
    if (Alpha <= .005f || Open <= .01f || HeightScale <= .01f)
        return;

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const int32 Steps = Mobile ? 10 : 16;
    const float BaseY = 4.5f;
    const float TotalH = (Advanced ? 61.5f : 53.5f) * HeightScale;
    const float HalfW = (Advanced ? 15.5f : 12.5f) * Open;
    const float Tilt = 0.11f;
    const Color OuterRim = Advanced ? GoldRim : RiftRimBase;
    const Color InnerRim = Advanced ? BloodCrimson : RiftRimBase;
    const Color Hair = Advanced ? GoldCore : RiftHairBase;

    // Narrow dark ground-slit shadow disc at Foot + Y * 4.5f scaling with Open.
    Ink.Disc(Foot + Y * BaseY, X * (FMath::Max(4.f, HalfW * 1.45f)), Y * (2.6f * (.45f + .55f * Open)),
             VoidBlack.CopyWithNewOpacity(Alpha * .88f), AbyssBruise.CopyWithNewOpacity(0.f), Mobile ? 8 : 12);

    TArray<FVector, TInlineAllocator<20>> LeftLip;
    TArray<FVector, TInlineAllocator<20>> RightLip;
    TArray<FVector, TInlineAllocator<20>> Vein;
    LeftLip.Reserve(Steps + 1);
    RightLip.Reserve(Steps + 1);
    Vein.Reserve(Steps + 1);

    int32 LastInk = INDEX_NONE;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float V = float(I) / float(Steps);
        const float Taper = FMath::Pow(FMath::Max(0.f, FMath::Sin(PI * V)), .62f);
        const float SpineKink = (I == 0 || I == Steps) ? 0.f : RiftNoise(Seed * 13 + 7, I) * 3.2f;
        const float SerrL = (I == 0 || I == Steps) ? 1.f : (0.76f + 0.44f * FMath::Abs(RiftNoise(Seed * 19 + 3, I * 2)));
        const float SerrR = (I == 0 || I == Steps) ? 1.f : (0.74f + 0.46f * FMath::Abs(RiftNoise(Seed * 23 + 5, I * 2 + 1)));

        const FVector Center = Foot + Y * (BaseY + TotalH * V) + X * ((V - .5f) * TotalH * Tilt + SpineKink);
        const float WL = HalfW * Taper * SerrL;
        const float WR = HalfW * Taper * SerrR;
        const float Bruise = (3.4f + 2.2f * Open) * FMath::Max(.25f, Taper);

        const FVector LEdge = Center - X * WL;
        const FVector REdge = Center + X * WR;
        LeftLip.Add(LEdge);
        RightLip.Add(REdge);
        Vein.Add(Center + X * (RiftNoise(Seed * 29 + 11, I) * WL * .32f));

        // 6-column layered mesh: wide solid pitch-black inner void band between crisp dark bruise edges.
        const int32 J = Ink.Add(LEdge - X * Bruise, AbyssBruise.CopyWithNewOpacity(0.f));
        Ink.Add(LEdge, AbyssBruise.CopyWithNewOpacity(Alpha * .78f));
        Ink.Add(Center - X * (WL * .78f), VoidBlack.CopyWithNewOpacity(Alpha * .99f));
        Ink.Add(Center + X * (WR * .78f), VoidBlack.CopyWithNewOpacity(Alpha * .99f));
        Ink.Add(REdge, AbyssBruise.CopyWithNewOpacity(Alpha * .78f));
        Ink.Add(REdge + X * Bruise, AbyssBruise.CopyWithNewOpacity(0.f));

        if (LastInk != INDEX_NONE)
        {
            for (int32 K = 0; K < 5; ++K)
            {
                Ink.Face(LastInk + K, J + K, J + K + 1);
                Ink.Face(LastInk + K, J + K + 1, LastInk + K + 1);
            }
        }
        LastInk = J;
    }

    // Crisp jagged lip ribbons along both left and right edges (Ink: Obsidian/Rim, Glow: ultra-thin Hair hairline).
    auto DrawLip = [&](const TArray<FVector, TInlineAllocator<20>>& Lip, Color LipRim, Color LipHair)
    {
        for (int32 I = 0; I < Steps; ++I)
        {
            const float T0 = float(I) / float(Steps);
            const float T1 = float(I + 1) / float(Steps);
            const float P0 = FMath::Sqrt(FMath::Max(0.f, 4.f * T0 * (1.f - T0)));
            const float P1 = FMath::Sqrt(FMath::Max(0.f, 4.f * T1 * (1.f - T1)));
            const FVector D = Lip[I + 1] - Lip[I];
            const FVector N = D.SizeSquared() > 1e-6 ? Axis.Cross(D).GetSafeNormal() : X.GetSafeNormal();
            const float BaseW = (Advanced ? 1.85f : 1.55f) * Scale;
            const FVector O0 = N * (BaseW * FMath::Max(.18f, P0));
            const FVector O1 = N * (BaseW * FMath::Max(.18f, P1));
            Ink.Quad(Lip[I] - O0 * 1.35f, Lip[I] + O0 * 1.35f, Lip[I + 1] + O1 * 1.35f, Lip[I + 1] - O1 * 1.35f,
                     Obsidian.CopyWithNewOpacity(Alpha * .92f), Obsidian.CopyWithNewOpacity(Alpha * .92f));
            Ink.Quad(Lip[I] - O0 * .85f, Lip[I] + O0 * .85f, Lip[I + 1] + O1 * .85f, Lip[I + 1] - O1 * .85f,
                     LipRim.CopyWithNewOpacity(Alpha * .90f), LipRim.CopyWithNewOpacity(Alpha * .85f));
            Glow.Quad(Lip[I] - O0 * .34f, Lip[I] + O0 * .34f, Lip[I + 1] + O1 * .34f, Lip[I + 1] - O1 * .34f,
                      LipHair.CopyWithNewOpacity(Alpha * .82f), LipHair.CopyWithNewOpacity(Alpha * .78f));
        }
    };
    DrawLip(LeftLip, OuterRim, Hair);
    DrawLip(RightLip, InnerRim, Hair);

    // Subtle internal dark fracture vein down the pitch-black void.
    if (!Mobile)
    {
        for (int32 I = 1; I < Steps - 1; ++I)
        {
            const FVector D = Vein[I + 1] - Vein[I];
            const FVector N = D.SizeSquared() > 1e-6 ? Axis.Cross(D).GetSafeNormal() : X.GetSafeNormal();
            const FVector W = N * (0.48f * Scale * Open);
            Ink.Quad(Vein[I] - W, Vein[I] + W, Vein[I + 1] + W, Vein[I + 1] - W,
                     AbyssBruise.CopyWithNewOpacity(Alpha * .55f), AbyssBruise.CopyWithNewOpacity(Alpha * .42f));
        }
    }
}

// Ethereal delicate void lightning filament for BlinkSlash integration.
void VoidLightningArc(FSurface& Glow, FVector Start, FVector End, FVector Axis,
                      float Width, float Jagged, int32 Seed, Color Core, Color Bloom, float Alpha, int32 Segs = 5)
{
    if (Alpha <= .005f || Segs < 2 || Width <= .01f)
        return;
    const FVector Delta = End - Start;
    const double LenSq = Delta.SizeSquared();
    if (LenSq <= 1e-6)
        return;
    const FVector Normal = Axis.Cross(Delta / FMath::Sqrt(LenSq)).GetSafeNormal();
    TArray<FVector, TInlineAllocator<10>> Pts;
    Pts.Reserve(Segs + 1);
    for (int32 I = 0; I <= Segs; ++I)
    {
        const float T = float(I) / float(Segs);
        const float Env = (I == 0 || I == Segs) ? 0.f : (0.5f + 0.5f * FMath::Sin(PI * T));
        Pts.Add(FMath::Lerp(Start, End, T) + Normal * (RiftNoise(Seed, I * 5 + 3) * Jagged * Env));
    }
    for (int32 I = 0; I < Segs; ++I)
    {
        const float T0 = float(I) / float(Segs);
        const float T1 = float(I + 1) / float(Segs);
        const float P0 = FMath::Sqrt(FMath::Max(0.f, 4.f * T0 * (1.f - T0)));
        const float P1 = FMath::Sqrt(FMath::Max(0.f, 4.f * T1 * (1.f - T1)));
        const FVector SegDir = Pts[I + 1] - Pts[I];
        const FVector SegN = SegDir.SizeSquared() > 1e-6 ? Axis.Cross(SegDir).GetSafeNormal() : Normal;
        const FVector B0 = SegN * (Width * 2.1f * FMath::Max(.08f, P0));
        const FVector B1 = SegN * (Width * 2.1f * FMath::Max(.08f, P1));
        Glow.Quad(Pts[I] - B0, Pts[I] + B0, Pts[I + 1] + B1, Pts[I + 1] - B1,
                  Bloom.CopyWithNewOpacity(Alpha * .38f * P0), Bloom.CopyWithNewOpacity(Alpha * .38f * P1));
        const FVector C0 = SegN * (Width * 0.62f * FMath::Max(.08f, P0));
        const FVector C1 = SegN * (Width * 0.62f * FMath::Max(.08f, P1));
        Glow.Quad(Pts[I] - C0, Pts[I] + C0, Pts[I + 1] + C1, Pts[I + 1] - C1,
                  Core.CopyWithNewOpacity(Alpha * .92f * P0), Core.CopyWithNewOpacity(Alpha * .92f * P1));
    }
}
}

namespace GhostDomainArt
{
using namespace GhostTamerArt;

constexpr double FloorZ = 2.4 + 0.65; // Matches IceHeight + 0.65 across all terrain types.
constexpr float CoreWorldR = 52.f;

struct FDomainEdge
{
    FVector P, Q;
    FVector U, V; // Corner-inset directions keeping concave joints seamless.
    float Dist = 0.f;
    float Reach = 0.f;
};

struct FDomainLayout
{
    FVector Origin = FVector::ZeroVector;
    float MaxWorldR = 300.f;
    float CoreFrac = 0.16f;
    float ExpandLinear = 0.f;
    float ExpandFrac = 0.f;
    float FrontWorldR = 0.f;
    float Alpha = 0.f;
    int32 AgeMs = 0;
    int32 LeftMs = 0;
    float Time = 0.f;
    int32 CasterSeed = 0;
    TArray<FDomainEdge> Edges;
};

// Obsidian pitch-black & saturated blood-crimson palette tuned for bright daylight stone tiles
// (minimal G/B so additive Sparks never turns crimson into salmon-pink).
const Color DomainVoid(0.0015f, 0.0003f, 0.0010f);
const Color DomainAbyss(0.026f, 0.0010f, 0.0025f);
const Color DomainCrimson(0.78f, 0.005f, 0.008f);
const Color DomainScarlet(1.00f, 0.024f, 0.010f);
const Color DomainWispRed(0.92f, 0.012f, 0.020f);
const Color DomainHotEmber(1.00f, 0.58f, 0.34f);
const FFlameTone RimCrimsonFlame{DomainVoid, DomainAbyss, DomainCrimson, DomainScarlet, DomainHotEmber};
const FFlameTone WispCrimsonFlame{DomainVoid, Color(0.045f, 0.0015f, 0.004f), DomainWispRed, DomainScarlet, DomainHotEmber};

// 3-column feathered vertical strip: left/right edges fade to alpha = 0 so vertical light streaks
// and spectral curtains never show harsh rectangular borders.
void FeatheredVerticalStreak(FSurface& S, FVector PBot, FVector PTop, FVector WBot, FVector WTop,
                             Color BotMid, Color TopMid)
{
    const Color BotEdge = BotMid.CopyWithNewOpacity(0.f);
    const Color TopEdge = TopMid.CopyWithNewOpacity(0.f);
    const int32 B0 = S.Add(PBot - WBot, BotEdge);
    S.Add(PBot, BotMid);
    S.Add(PBot + WBot, BotEdge);
    const int32 T0 = S.Add(PTop - WTop, TopEdge);
    S.Add(PTop, TopMid);
    S.Add(PTop + WTop, TopEdge);
    for (int32 K = 0; K < 2; ++K)
    {
        S.Face(B0 + K, T0 + K, T0 + K + 1);
        S.Face(B0 + K, T0 + K + 1, B0 + K + 1);
    }
}

bool BuildLayout(FDomainLayout& L, const TArray<FVector>& Centers, const FVector Corners[6],
                 const FBattle& G, const FGhostDomain& Domain, int32 NowMs, bool Mobile)
{
    L.AgeMs = NowMs - Domain.Start * BattleTime::Ms;
    L.LeftMs = Domain.End * BattleTime::Ms - NowMs;
    if (L.AgeMs < 0 || L.LeftMs <= 0 || !Centers.IsValidIndex(Domain.Cell))
        return false;

    const float FadeIn = FMath::SmoothStep(0.f, 110.f, float(L.AgeMs));
    const float FadeOut = FMath::SmoothStep(0.f, float(FGhostTamerPaint::DomainFadeOutMs), float(L.LeftMs));
    L.Alpha = FadeIn * FadeOut;
    if (L.Alpha <= .005f)
        return false;

    L.Time = NowMs * 0.001f;
    L.CasterSeed = Domain.Caster;
    L.Origin = Centers[Domain.Cell];
    if (Domain.OriginSlot >= 0)
    {
        const FVector Shift = FMarchPose::StandingOffset(Domain.Side, Domain.OriginSlot);
        L.Origin.X += Shift.X;
        L.Origin.Y += Shift.Y;
    }
    L.Origin.Z = FloorZ;

    // Visual boundary is always a smooth circle centered at the caster's foot (combat still checks hex distance).
    L.MaxWorldR = 112.f * float(Domain.Radius) + 56.f;
    L.CoreFrac = FMath::Clamp(CoreWorldR / L.MaxWorldR, 0.08f, 0.36f);
    L.ExpandLinear = FMath::Clamp(float(L.AgeMs) / float(FGhostTamerPaint::DomainExpandMs), 0.f, 1.f);
    L.ExpandFrac = 1.f - FMath::Pow(1.f - L.ExpandLinear, 2.6f);
    L.FrontWorldR = FMath::Lerp(CoreWorldR * 0.45f, L.MaxWorldR, L.ExpandFrac);

    // Smooth circular perimeter segments with unit outward radial vectors U/V for clean inward offsets.
    const int32 CircleSegs = Mobile ? 28 : 48;
    L.Edges.Reserve(CircleSegs);
    for (int32 K = 0; K < CircleSegs; ++K)
    {
        const float A0 = (2.f * PI * float(K)) / float(CircleSegs);
        const float A1 = (2.f * PI * float(K + 1)) / float(CircleSegs);
        const FVector U(FMath::Cos(A0), FMath::Sin(A0), 0.f);
        const FVector V(FMath::Cos(A1), FMath::Sin(A1), 0.f);
        const FVector P = L.Origin + U * L.MaxWorldR;
        const FVector Q = L.Origin + V * L.MaxWorldR;
        const float Reach = FMath::Clamp((L.FrontWorldR - L.MaxWorldR + 36.f) / 72.f, 0.f, 1.f);
        L.Edges.Add({P, Q, U, V, L.MaxWorldR, Reach});
    }
    return true;
}

// Fine, soft, translucent vertical falling jade-cyan light streaks & particle motes around the circular rim.
void DrawFallingPerimeterRain(const FGhostDomainSurfaces& Out, const FDomainLayout& L,
                              FVector Right, bool Mobile)
{
    const float RimReach = FMath::Clamp((L.FrontWorldR - L.MaxWorldR + 40.f) / 76.f, 0.f, 1.f);
    if (RimReach <= 0.01f)
        return;

    const FVector UpAxis = FVector::UpVector;
    const FVector WDir = Right.GetSafeNormal();
    const float BaseAlpha = L.Alpha * FMath::SmoothStep(0.f, 0.85f, RimReach);

    // 1. Ultra-fine feathered jade-cyan light streaks falling smoothly around MaxWorldR +/- 12.
    const int32 StreakCount = Mobile ? 30 : 64;
    for (int32 I = 0; I < StreakCount; ++I)
    {
        const int32 Seed = L.CasterSeed * 97 + I * 37 + 11;
        const float Ang = (2.f * PI * float(I)) / float(StreakCount) + RiftNoise(Seed, 1) * (0.45f * PI / float(StreakCount));
        const float RadOff = RiftNoise(Seed, 2) * 12.f;
        const FVector Base = L.Origin + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (L.MaxWorldR + RadOff);

        // Look points toward +X (camera at -X): smaller Base.X is closer to camera (front row).
        const float FrontFactor = FMath::Clamp(float((L.Origin.X - Base.X) / L.MaxWorldR * 0.5 + 0.5), 0.f, 1.f);
        const float TopH = FMath::Lerp(180.f + 58.f * FMath::Abs(RiftNoise(Seed, 3)),
                                       95.f + 42.f * FMath::Abs(RiftNoise(Seed, 3)),
                                       FrontFactor);
        const float Period = 0.65f + 0.72f * FMath::Abs(RiftNoise(Seed, 4));
        const float Phase = FMath::Frac(L.Time / Period + float(I) * 0.38197f + FMath::Abs(RiftNoise(Seed, 5)));
        const float HeadRaw = FMath::Lerp(TopH, -12.f, Phase);
        const float Len = 50.f + 85.f * FMath::Abs(RiftNoise(Seed, 6));
        const float BottomZ = FMath::Max(0.f, HeadRaw);
        const float TopZ = FMath::Min(TopH + 18.f, HeadRaw + Len);
        if (TopZ - BottomZ < 6.f)
            continue;

        const float LifeFade = FMath::SmoothStep(0.f, 0.16f, Phase) * (1.f - FMath::SmoothStep(0.82f, 1.f, Phase));
        const float A = BaseAlpha * FMath::Lerp(0.56f, 0.28f, FrontFactor) * LifeFade;
        if (A <= 0.015f)
            continue;

        const float HalfW = 0.55f + 0.85f * FMath::Abs(RiftNoise(Seed, 7));
        const FVector PBot = Base + UpAxis * BottomZ;
        const FVector PTop = Base + UpAxis * TopZ;
        const FVector W = WDir * HalfW;

        // Pure 3-column feathered blood-crimson glow filament (zero hard edges).
        FeatheredVerticalStreak(Out.Glow, PBot, PTop, W * 1.45f, W * 0.65f,
                                FMath::Lerp(DomainCrimson, DomainScarlet, 0.55f).CopyWithNewOpacity(A * 0.82f),
                                Color::Transparent);

        // Every 3rd streak adds a feathered pitch-black core filament for crisp red-black contrast.
        if (Out.AirInk && (I % 3 == 0))
        {
            FeatheredVerticalStreak(*Out.AirInk, PBot, PTop, W * 0.80f, W * 0.35f,
                                    DomainVoid.CopyWithNewOpacity(A * 0.54f),
                                    Color::Transparent);
        }

        // Tiny soft feathered head glint.
        if (HeadRaw >= 0.f)
        {
            Out.Glow.Disc(PBot, WDir * (HalfW * 1.45f), UpAxis * (HalfW * 1.85f),
                          DomainHotEmber.CopyWithNewOpacity(A * 0.48f), Color::Transparent, 6);
        }

        // Gentle rim contact ripple when a streak touches down.
        if (HeadRaw >= 0.f && HeadRaw <= 14.f)
        {
            const float HitA = (1.f - HeadRaw / 14.f) * A * 0.34f;
            Out.Glow.Disc(Base + UpAxis * 0.8f, WDir * (HalfW * 3.4f), FVector::ForwardVector * (HalfW * 2.2f),
                          DomainScarlet.CopyWithNewOpacity(HitA), Color::Transparent, 6);
        }
    }

    // 2. Tiny soft radial jade-cyan particle motes drifting gently downward.
    const int32 MoteCount = Mobile ? 26 : 60;
    for (int32 I = 0; I < MoteCount; ++I)
    {
        const int32 Seed = L.CasterSeed * 151 + I * 43 + 7;
        const float Ang = RiftNoise(Seed, 1) * PI;
        const float RadOff = RiftNoise(Seed, 2) * 16.f;
        const FVector Base = L.Origin + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (L.MaxWorldR + RadOff);
        const float FrontFactor = FMath::Clamp(float((L.Origin.X - Base.X) / L.MaxWorldR * 0.5 + 0.5), 0.f, 1.f);
        const float TopH = FMath::Lerp(190.f + 50.f * FMath::Abs(RiftNoise(Seed, 3)),
                                       105.f + 35.f * FMath::Abs(RiftNoise(Seed, 3)),
                                       FrontFactor);
        const float Period = 0.85f + 0.95f * FMath::Abs(RiftNoise(Seed, 4));
        const float Phase = FMath::Frac(L.Time / Period + float(I) * 0.618034f + FMath::Abs(RiftNoise(Seed, 5)));
        const float Z = FMath::Lerp(TopH, 3.f, Phase);
        const float LifeFade = FMath::Sin(PI * Phase);
        const float A = BaseAlpha * FMath::Lerp(0.58f, 0.30f, FrontFactor) * LifeFade;
        if (A <= 0.02f)
            continue;

        const float Size = 0.85f + 1.05f * FMath::Abs(RiftNoise(Seed, 6));
        const FVector Pos = Base + UpAxis * Z;
        if (Out.AirInk && (I % 3 == 0))
        {
            Out.AirInk->Disc(Pos, WDir * (Size * 1.45f), UpAxis * (Size * 1.65f),
                             DomainVoid.CopyWithNewOpacity(A * 0.44f), Color::Transparent, 6);
        }
        const Color MoteCol = (I % 2 == 0) ? DomainHotEmber : DomainScarlet;
        Out.Glow.Disc(Pos, WDir * (Size * 1.35f), UpAxis * (Size * 1.55f),
                      MoteCol.CopyWithNewOpacity(A * 0.66f), Color::Transparent, 6);
    }
}

// Soft translucent vertical jade light & smoke curtains with faint rising occult rune strokes
// echoing the perimeter glyph columns in the reference image.
void DrawVerticalRuneCurtains(const FGhostDomainSurfaces& Out, const FDomainLayout& L,
                              FVector Right, bool Mobile)
{
    const float RimReach = FMath::Clamp((L.FrontWorldR - L.MaxWorldR + 40.f) / 76.f, 0.f, 1.f);
    if (RimReach <= 0.01f)
        return;

    const FVector UpAxis = FVector::UpVector;
    const FVector WDir = Right.GetSafeNormal();
    const FVector Axis = WDir.Cross(UpAxis).GetSafeNormal();
    const float BaseAlpha = L.Alpha * FMath::SmoothStep(0.f, 0.9f, RimReach);
    const int32 ColCount = Mobile ? 5 : 10;

    for (int32 I = 0; I < ColCount; ++I)
    {
        // Offset off the 4 cardinal flames so rune curtains frame them evenly.
        const float Ang = (2.f * PI * (float(I) + 0.5f)) / float(ColCount);
        const int32 Seed = L.CasterSeed * 71 + I * 29 + 5;
        const FVector Base = L.Origin + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (L.MaxWorldR * 0.985f);
        const float FrontFactor = FMath::Clamp(float((L.Origin.X - Base.X) / L.MaxWorldR * 0.5 + 0.5), 0.f, 1.f);
        const float Height = FMath::Lerp(145.f + 70.f * FMath::Abs(RiftNoise(Seed, 1)),
                                         65.f + 40.f * FMath::Abs(RiftNoise(Seed, 1)),
                                         FrontFactor) * RimReach;
        const float WA = BaseAlpha * FMath::Lerp(0.46f, 0.18f, FrontFactor);
        if (WA <= 0.015f || Height < 24.f)
            continue;

        const float Width = 22.f + 12.f * FMath::Abs(RiftNoise(Seed, 2));
        const FVector PTop = Base + UpAxis * Height;

        // 1. Wide feathered vertical obsidian-wine grounding mist + translucent crimson light curtain.
        FeatheredVerticalStreak(Out.Ground, Base, PTop, WDir * (Width * 0.95f), WDir * (Width * 0.78f),
                                DomainVoid.CopyWithNewOpacity(WA * 0.58f), Color::Transparent);
        FeatheredVerticalStreak(Out.Glow, Base, PTop, WDir * Width, WDir * (Width * 0.80f),
                                DomainCrimson.CopyWithNewOpacity(WA * 0.65f), Color::Transparent);

        // 2. Soft curving dark-crimson smoke tongue rising gently along the veil.
        const float SwayPhase = L.Time * 1.15f + float(I) * 1.9f;
        auto SmokePath = [&](float T)
        {
            const float Sway = FMath::Sin(T * 4.5f - SwayPhase) * (Width * 0.42f) * T;
            return Base + UpAxis * (Height * 0.82f * T) + WDir * Sway;
        };
        FeatheredRibbon(Out.Ground, SmokePath, Axis, Width * 0.50f,
                        DomainVoid.CopyWithNewOpacity(WA * 0.44f), Color::Transparent, 5);
        FeatheredRibbon(Out.Glow, SmokePath, Axis, Width * 0.40f,
                        DomainCrimson.CopyWithNewOpacity(WA * 0.52f), Color::Transparent, 5);

        // 3. Faint vertical glowing occult rune strokes drifting slowly upward inside the column.
        const int32 Sigils = Mobile ? 2 : 3;
        for (int32 SIdx = 0; SIdx < Sigils; ++SIdx)
        {
            const float SPhase = FMath::Frac(L.Time * 0.14f + float(SIdx) / float(Sigils) + FMath::Abs(RiftNoise(Seed, 11 + SIdx)));
            const float SZ = FMath::Lerp(14.f, Height * 0.86f, SPhase);
            const float SFade = FMath::Sin(PI * SPhase);
            const float GA = WA * 0.95f * SFade;
            if (GA <= 0.02f)
                continue;
            const FVector SC = Base + UpAxis * SZ + WDir * (RiftNoise(Seed, 20 + SIdx) * 3.f);
            const float RSize = 7.2f;
            const Color SigCol = (SIdx % 2 == 0) ? DomainHotEmber : DomainScarlet;
            const Color SigC = SigCol.CopyWithNewOpacity(GA);
            const Color SigZero = SigCol.CopyWithNewOpacity(0.f);
            // Stylized 3-stroke occult sigil (vertical spine + crossbar + diagonal hook).
            FeatheredVerticalStreak(Out.Glow, SC - UpAxis * RSize, SC + UpAxis * RSize,
                                    WDir * 1.55f, WDir * 1.55f, SigC, SigC);
            Out.Glow.Quad(SC - WDir * RSize + UpAxis * (RSize * 0.35f - 1.05f),
                          SC + WDir * RSize + UpAxis * (RSize * 0.35f - 1.05f),
                          SC + WDir * RSize + UpAxis * (RSize * 0.35f + 1.05f),
                          SC - WDir * RSize + UpAxis * (RSize * 0.35f + 1.05f),
                          SigZero, SigC);
            const FVector H0 = SC - WDir * (RSize * 0.65f) - UpAxis * (RSize * 0.55f);
            const FVector H1 = SC + WDir * (RSize * 0.75f) + UpAxis * (RSize * 0.05f);
            const FVector HN = Axis.Cross((H1 - H0).GetSafeNormal()).GetSafeNormal() * 1.05f;
            Out.Glow.Quad(H0 - HN, H0 + HN, H1 + HN, H1 - HN, SigZero, SigC);
        }
    }
}
} // namespace GhostDomainArt

void FGhostTamerPaint::Thrust(FVector Foot, int32 AgeMs, int32 ImpactMs) const
{
    using namespace GhostTamerArt;
    const int32 Since = AgeMs - ImpactMs;
    if (Since <= -ThrustLeadMs || Since >= ThrustDurationMs)
        return;

    // The dagger stops at contact. Its red trail punches through, then clears tail first.
    const float Extend = FMath::SmoothStep(-float(ThrustLeadMs), 0.f, float(Since));
    const float Pierce = FMath::SmoothStep(0.f, 35.f, float(Since));
    const float Fade = 1.f - FMath::SmoothStep(35.f, float(ThrustDurationMs), float(Since));
    const FVector Root = Foot + X * (18.f + 5.f * Extend) + Y * (Advanced ? 24.f : 23.5f);
    const FVector Tail = Root + X * (20.f * (1.f - Fade));
    const FVector Tip = Root + X * (34.f * Extend + 20.f * Pierce);
    SlashRibbon(Ink, [&](float U) { return FMath::Lerp(Tail, Tip, U); }, X.Cross(Y).GetSafeNormal(),
                2.15f * X.Size() * Fade, DarkWine.CopyWithNewOpacity(.80f * Fade),
                BloodCrimson.CopyWithNewOpacity(.98f * Fade), 6);

    const FVector HalfLength = (Tip - Tail) * .5f;
    const FVector Midpoint = Tail + HalfLength;
    const int32 Segments = Mobile ? 8 : 12;
    const Color Red(1.f, .004f, .012f);
    const float Light = Extend * Fade;
    Glow.Disc(Midpoint, HalfLength, Y * (3.3f * Fade),
              Red.CopyWithNewOpacity(.55f * Light), Red.CopyWithNewOpacity(0.f), Segments);
    Glow.Disc(Midpoint, HalfLength, Y * (.85f * Fade),
              Color(1.f, .17f, .14f, .78f * Light), Color::Transparent, Segments);

    if (Since < 0 || Since >= 105)
        return;
    const FVector Contact = Root + X * 15.3f;
    const float Flash = 1.f - FMath::SmoothStep(20.f, 105.f, float(Since));
    const float Reach = (.88f + .12f * FMath::SmoothStep(0.f, 20.f, float(Since))) * (.5f + .5f * Flash);
    const FVector Diagonal = (X + Y) * .7071f;
    const FVector Across = (Y - X) * .7071f;
    const Color ClearRed = Red.CopyWithNewOpacity(0.f);

    // Four-sided discs taper to needles. The crimson backing keeps them visible over a white hit flash.
    auto Glint = [&](FVector Ray, FVector Width)
    {
        Ink.Disc(Contact, Ray * Reach, Width, Red.CopyWithNewOpacity(Flash), ClearRed, 4);
        Glow.Disc(Contact, Ray * Reach, Width * .35f, Color(1.f, .32f, .25f, Flash), ClearRed, 4);
    };
    Ink.Disc(Contact, X * 6.f, Y * 6.f, Red.CopyWithNewOpacity(.88f * Flash), ClearRed, Segments);
    Ink.Disc(Contact, Diagonal * (18.f * Reach), Across * 1.05f, BloodCrimson.CopyWithNewOpacity(Flash),
             BloodCrimson.CopyWithNewOpacity(.22f * Flash), 4);
    Glint(Diagonal * 18.f, Across * 2.f);
    Glint(Y * 7.5f, -X * 1.1f);
    Glint(X * 12.f, Y * .9f);
    Glint(Across * 3.5f, -Diagonal * .9f);

    const FVector Offset = X * 4.6f - Y * 3.1f;
    Ink.Disc(Contact + Offset, X * 1.35f, Y * 1.35f, Red.CopyWithNewOpacity(.78f * Flash),
             Red.CopyWithNewOpacity(.24f * Flash), 8);
    Ink.Disc(Contact + Offset * 2.f, X * .65f, Y * .65f, Red.CopyWithNewOpacity(.7f * Flash),
             Red.CopyWithNewOpacity(.2f * Flash), 8);
    Glow.Disc(Contact, X * 5.f, Y * 5.f, Red.CopyWithNewOpacity(.8f * Flash), Color::Transparent, Segments);
    Glow.Disc(Contact, X * 1.8f, Y * 1.8f, Color(1.f, .95f, .9f, Flash),
              Color::Transparent, Segments);
}

void FGhostTamerPaint::BlinkThrust(FVector Foot, int32 AgeMs, int32 ImpactMs, int32 Serial) const
{
    using namespace GhostTamerArt;
    if (AgeMs < BlinkWindupStartMs || AgeMs >= ImpactMs + BlinkThrustDurationMs)
        return;

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const float BaseY = Advanced ? 25.f : 24.f;
    const FVector Origin = Foot + X * 15.f + Y * BaseY;
    const float Phase = AgeMs * .026f + float(Serial % 13) * .47f;
    const FFlameTone& Flame = Advanced ? SovereignFlame : CursedFlame;
    const Color Trim = Advanced ? GoldRim : BloodCrimson;
    const Color Hot = Advanced ? GoldCore : HotCore;

    // Windup: crisp small crimson rune glint cross + tiny dark curl at the blade tip.
    if (AgeMs < ImpactMs)
    {
        const float U = FMath::Clamp(float(AgeMs - BlinkWindupStartMs) / FMath::Max(1, ImpactMs - BlinkWindupStartMs), 0.f, 1.f);
        const float E = U * U;
        const float A = .35f + .65f * U;
        const float Len = 5.f + 11.f * E;
        Glow.Disc(Origin, X * (Len * 1.15f), Y * (Len * .55f),
                  BloodCrimson.CopyWithNewOpacity(.38f * A), Color::Transparent, 8);
        Streak(Ink, Origin, X, Y, Len * .95f, 1.6f * A, BloodCrimson.CopyWithNewOpacity(A), Obsidian.CopyWithNewOpacity(A));
        Streak(Glow, Origin, X, Y, Len * .78f, .72f * A, Hot.CopyWithNewOpacity(A), Vermilion.CopyWithNewOpacity(A));
        Streak(Glow, Origin, Y, X, Len * .46f, .52f * A, Hot.CopyWithNewOpacity(A), BloodCrimson.CopyWithNewOpacity(.2f * A));
        if (!Mobile)
        {
            const float Curl = .45f + .55f * E;
            FlameTongue(Ink, Glow, Origin - X * 1.5f, X * (1.8f * Curl), (Y * 2.2f - X * 1.1f) * Curl,
                        Phase, Flame, A * .82f, true);
        }
    }

    // Pierce Flash: needle-tapered lance ribbon, asymmetric curved shock-fangs, broken guard arcs & speed sparks.
    const int32 Since = AgeMs - (ImpactMs - 20);
    const int32 Span = BlinkThrustDurationMs + 20;
    if (Since < 0 || Since >= Span)
        return;

    const float T = float(Since) / Span;
    const float Shoot = 1.f - FMath::Cube(1.f - FMath::Min(1.f, Since / 65.f));
    const float Fade = 1.f - FMath::SmoothStep(.26f, 1.f, T);
    if (Fade <= .005f)
        return;

    const float Reach = (Advanced ? 72.f : 62.f) * (.44f + .56f * Shoot);
    const float RootX = 16.f + 5.f * T;
    const FVector Root = Foot + X * RootX + Y * BaseY;
    const FVector Tip = Foot + X * (RootX + Reach) + Y * BaseY;
    const int32 Steps = Mobile ? 9 : 14;

    // Subtle linear pierce glow along the blade trajectory.
    Glow.Disc(FMath::Lerp(Root, Tip, .58f), X * (Reach * .56f), Y * (11.f * Fade),
              BloodCrimson.CopyWithNewOpacity(.42f * Fade), Color::Transparent, 10);

    // 1. Razor-tapered needle thrust beam (ink -> dark wine/blood crimson -> vermilion/gold hairline).
    auto Beam = [&](float U) { return FMath::Lerp(Root, Tip, U); };
    const float WBase = (Advanced ? 4.2f : 3.7f) * Scale * (1.f - .48f * T);
    SlashRibbon(Ink, Beam, Axis, WBase * 1.38f, Obsidian.CopyWithNewOpacity(Fade * .94f), DarkWine.CopyWithNewOpacity(Fade * .92f), Steps);
    SlashRibbon(Ink, Beam, Axis, WBase * .82f, BloodCrimson.CopyWithNewOpacity(Fade), Vermilion.CopyWithNewOpacity(Fade), Steps);
    SlashRibbon(Glow, Beam, Axis, WBase * .36f, Trim.CopyWithNewOpacity(Fade * .9f), Hot.CopyWithNewOpacity(Fade), Steps);

    // 2. Asymmetric curved shock-fang wind/blood ribbons peeling backward off the tip.
    for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
    {
        const float Side = SideIdx == 0 ? 1.f : -1.f;
        const float SpreadY = (SideIdx == 0 ? 15.f : 11.f) * (.55f + .65f * Shoot) + 4.f * T;
        const float BackX = (SideIdx == 0 ? 38.f : 30.f) * (.5f + .5f * Shoot);
        auto Fang = [&](float U)
        {
            const float Bow = FMath::Sin(PI * U);
            const FVector Start = Tip + X * (2.f * Shoot);
            const FVector End = Tip - X * BackX + Y * (Side * SpreadY);
            return FMath::Lerp(Start, End, U) + Y * (Side * 6.5f * Bow);
        };
        const float FW = (Advanced ? 2.8f : 2.3f) * Scale * (1.f - .55f * T);
        Ribbon(Ink, Fang, Axis, FW * 1.38f, Obsidian.CopyWithNewOpacity(Fade * .92f), DarkWine.CopyWithNewOpacity(0.f), Steps);
        Ribbon(Ink, Fang, Axis, FW * .82f, BloodCrimson.CopyWithNewOpacity(Fade * .95f), Vermilion.CopyWithNewOpacity(Fade * .25f), Steps);
        Ribbon(Glow, Fang, Axis, FW * .36f, Hot.CopyWithNewOpacity(Fade * .9f), Vermilion.CopyWithNewOpacity(0.f), Steps);

        if (Advanced)
        {
            // Burnished antique-gold secondary shock-fang pair hugging outside the crimson fangs.
            auto GoldFang = [&](float U)
            {
                const float Bow = FMath::Sin(PI * U);
                const FVector Start = Tip + X * (4.f * Shoot);
                const FVector End = Tip - X * (BackX * 1.18f) + Y * (Side * (SpreadY + 7.5f));
                return FMath::Lerp(Start, End, U) + Y * (Side * 8.f * Bow);
            };
            Ribbon(Ink, GoldFang, Axis, FW * .78f, GoldRim.CopyWithNewOpacity(Fade * .88f), Obsidian.CopyWithNewOpacity(0.f), Mobile ? 7 : 11);
            Ribbon(Glow, GoldFang, Axis, FW * .32f, GoldCore.CopyWithNewOpacity(Fade * .9f), GoldRim.CopyWithNewOpacity(0.f), Mobile ? 7 : 11);
        }
    }

    // 3. Two ultra-thin broken calligraphic guard slivers snapping open near the hilt.
    const FVector Guard = Foot + X * (20.f + 5.f * Shoot) + Y * BaseY;
    const float GRx = 6.5f + 5.5f * Shoot;
    const float GRy = (Advanced ? 18.f : 15.f) * (.5f + .55f * Shoot);
    BrushArc(Ink, Glow, Guard, X, Y, GRx, GRy, -1.25f, 1.85f, 1.35f * Fade, Trim, Hot, Fade * .95f, Mobile ? 7 : 11);
    BrushArc(Ink, Glow, Guard, X, Y, GRx * 1.1f, GRy * .92f, 1.65f, 1.75f, 1.15f * Fade, BloodCrimson, Hot, Fade * .84f, Mobile ? 6 : 10);

    // 4. Two compact trailing cursed flame curls whipping backward off the thrust wake.
    for (int32 I = 0; I < 2; ++I)
    {
        const float Side = I == 0 ? 1.f : -1.f;
        const FVector P = FMath::Lerp(Root, Tip, I == 0 ? .35f : .62f) + Y * (Side * (4.f + 6.f * T)) - X * (4.f * T);
        const float K = (Advanced ? 2.5f : 2.2f) * (1.f - .52f * T);
        FlameTongue(Ink, Glow, P, Y * (K * Side), (X * -1.1f + Y * (Side * .28f)) * K,
                    Phase + I * 2.1f, I == 1 && Advanced ? SovereignFlame : Flame, Fade * .9f, Mobile);
    }

    // 5. Needle-thin speed sparks shooting forward past the tip.
    const int32 Sparks = Mobile ? 4 : 8;
    for (int32 I = 0; I < Sparks; ++I)
    {
        const float Spread = -.55f + 1.10f * FMath::Frac(.618f * I + .19f);
        float S, C;
        FMath::SinCos(&S, &C, Spread);
        const FVector Dir = X * C + Y * S;
        const FVector Perp = Y * C - X * S;
        const float Dist = (12.f + (I % 3) * 10.f) * Shoot + 18.f * T;
        const FVector P = FMath::Lerp(Root, Tip, .55f) + Dir * Dist;
        const float Len = (Advanced ? 9.5f : 7.8f) * (1.f - .65f * T);
        const float Wid = (.75f + (I % 2) * .3f) * (1.f - .5f * T);
        Streak(Ink, P, Dir, Perp, Len * 1.15f, Wid * 1.35f, BloodCrimson.CopyWithNewOpacity(Fade), Obsidian.CopyWithNewOpacity(Fade));
        Streak(Glow, P, Dir, Perp, Len, Wid * .72f, (Advanced && I % 2 == 0 ? GoldCore : Hot).CopyWithNewOpacity(Fade), Vermilion.CopyWithNewOpacity(Fade * .4f));
    }
}

void FGhostTamerPaint::Burst(FVector At, int32 AgeMs, int32 Seed) const
{
    using namespace GhostTamerArt;
    if (AgeMs < 0 || AgeMs >= BurstDurationMs)
        return;

    const float T = float(AgeMs) / BurstDurationMs;
    const float Spread = 1.f - FMath::Cube(1.f - FMath::Min(1.f, T * 2.1f));
    const float Fade = 1.f - FMath::SmoothStep(.20f, 1.f, T);
    if (Fade <= .005f)
        return;

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const float Phase = AgeMs * .030f + float(Seed % 17) * .61f;
    const FFlameTone& Flame = Advanced ? SovereignFlame : CursedFlame;
    const Color Trim = Advanced ? GoldRim : BloodCrimson;
    const Color Hot = Advanced ? GoldCore : HotCore;

    // Compact hot crimson core flash.
    const float HaloR = (Advanced ? 24.f : 19.f) * (.5f + .55f * Spread);
    Glow.Disc(At, X * HaloR, Y * HaloR, BloodCrimson.CopyWithNewOpacity(.48f * Fade), Color::Transparent, 10);

    // 1. Staggered razor-sharp calligraphic slash cuts (FOniPaint::Cuts craft).
    static constexpr float Angles[] = { .58f, -.78f, .08f };
    const int32 CutCount = Advanced ? 3 : 2;
    const int32 CutSteps = Mobile ? 7 : 11;
    for (int32 I = 0; I < CutCount; ++I)
    {
        const float LocalAge = float(AgeMs - I * 26);
        if (LocalAge < 0.f || LocalAge >= 210.f)
            continue;
        const float CT = LocalAge / 210.f;
        const float CA = 1.f - FMath::SmoothStep(.22f, 1.f, CT);
        float S, C;
        FMath::SinCos(&S, &C, Angles[I] + float(Seed % 5) * .04f);
        const FVector D = X * C + Y * S;
        const FVector N = Y * C - X * S;
        const float Len = (I == 2 ? 30.f : 26.f) * (Advanced ? 1.12f : 1.f) * (.58f + .55f * FMath::Min(1.f, CT * 2.8f));
        const float Front = FMath::Min(1.f, .25f + CT * 4.2f);
        const float Back = -1.f + 1.35f * CT * CT;
        auto Trace = [&](float V)
        {
            const float U = FMath::Lerp(Back, Front, V);
            return At + D * (Len * U) + N * (FMath::Sin(PI * V) * (I == 0 ? 3.2f : -2.6f));
        };
        const float CW = (I == 2 ? 2.4f : 3.2f) * Scale * CA;
        Ribbon(Ink, Trace, Axis, CW * 1.25f, Obsidian.CopyWithNewOpacity(CA), DarkWine.CopyWithNewOpacity(CA), CutSteps);
        Ribbon(Ink, Trace, Axis, CW * .68f, (Advanced && I == 0 ? GoldRim : BloodCrimson).CopyWithNewOpacity(CA), Vermilion.CopyWithNewOpacity(CA), CutSteps);
        Ribbon(Glow, Trace, Axis, CW * .28f, (Advanced && I == 0 ? GoldCore : HotCore).CopyWithNewOpacity(CA), Color::White.CopyWithNewOpacity(CA * .55f), CutSteps);
    }

    // 2. Three thin broken calligraphic shockwave slivers expanding rapidly and fading by 180 ms.
    if (AgeMs < 185)
    {
        const float ST = float(AgeMs) / 185.f;
        const float SE = 1.f - FMath::Cube(1.f - ST);
        const float SA = 1.f - FMath::SmoothStep(.15f, 1.f, ST);
        const float SR = (Advanced ? 26.f : 21.f) * (.35f + .95f * SE);
        const int32 ArcSteps = Mobile ? 5 : 8;
        for (int32 I = 0; I < 3; ++I)
        {
            const float StartA = I * 2.094f + float(Seed % 7) * .31f + ST * .45f;
            BrushArc(Ink, Glow, At, X, Y, SR, SR * .86f, StartA, 1.05f, 1.35f * SA,
                     I == 0 ? Trim : BloodCrimson, Hot, SA * .9f, ArcSteps);
        }
    }

    // 3. Two compact asymmetric curling flame licks peeling off the wound.
    for (int32 I = 0; I < 2; ++I)
    {
        const float Side = I == 0 ? -1.f : 1.f;
        const FVector P = At + X * (Side * (6.f + 7.f * Spread)) + Y * (2.f + 10.f * T);
        const float K = (Advanced ? 2.6f : 2.2f) * (1.f - .60f * T);
        FlameTongue(Ink, Glow, P, X * (K * Side), (Y * 1.15f + X * (Side * .35f)) * K,
                    Phase + I * 2.4f, Flame, Fade * .92f, Mobile);
    }

    // 4. Crisp needle-thin flying sparks with subtle gravity drop.
    const int32 Count = Mobile ? 5 : 10;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Ang = I * 2.39996f + float(Seed % 7) * .35f;
        float S, C;
        FMath::SinCos(&S, &C, Ang);
        const FVector D = X * C + Y * S;
        const FVector N = Y * C - X * S;
        const float Dist = (6.f + (I % 3) * 6.f) + (16.f + (I % 4) * 5.f) * Spread;
        const FVector P = At + D * Dist - Y * (T * T * 7.f);
        const float Len = (Advanced ? 7.2f : 6.0f) * (1.f - .55f * T);
        const float Wid = (.78f + (I % 2) * .25f) * (1.f - .5f * T);
        Streak(Ink, P, D, N, Len * 1.2f, Wid * 1.35f, BloodCrimson.CopyWithNewOpacity(Fade), Obsidian.CopyWithNewOpacity(Fade));
        Streak(Glow, P, D, N, Len, Wid * .7f, (Advanced && I % 2 == 0 ? GoldCore : Hot).CopyWithNewOpacity(Fade), Vermilion.CopyWithNewOpacity(Fade * .4f));
    }
}

void FGhostTamerPaint::AbsorbSoul(FVector From, FVector To, int32 AgeMs, int32 JobId) const
{
    using namespace GhostTamerArt;
    if (AgeMs < 0 || AgeMs >= AbsorbDurationMs)
        return;

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const Color JobAccent = AccentForJob(JobId);
    const Color Rim = Advanced ? GoldRim : JobAccent;
    const Color CoreCol = Advanced ? GoldCore : FMath::Lerp(JobAccent, Color::White, .72f);
    const FFlameTone JobFlame{Obsidian, FMath::Lerp(Obsidian, JobAccent, .28f), JobAccent,
                              FMath::Lerp(JobAccent, CoreCol, .45f), CoreCol};

    // Phase 1: Grave exhalation (0..240 ms) — swirling broken ground arcs + 2 slender rising tendrils.
    if (AgeMs < 240)
    {
        const float P1 = float(AgeMs) / 240.f;
        const float Ease = 1.f - FMath::Cube(1.f - P1);
        const float Fade = 1.f - FMath::SmoothStep(.26f, 1.f, P1);
        const float GroundR = 9.f + 16.f * Ease;
        const FVector Base = From - Y * 6.f;
        GroundGlow(Glow, Base, X, Y, GroundR * 1.25f, GroundR * .48f, JobAccent, .38f * Fade);
        for (int32 I = 0; I < 2; ++I)
        {
            const float StartA = I * PI + P1 * 1.6f;
            BrushArc(Ink, Glow, Base, X, Y, GroundR, GroundR * .38f, StartA, 1.85f, 1.35f * Fade,
                     JobAccent, CoreCol, Fade * .95f, Mobile ? 6 : 10);
        }
        for (int32 I = 0; I < 2; ++I)
        {
            const float Side = I == 0 ? -1.f : 1.f;
            auto Tendril = [&](float U)
            {
                const float Swirl = FMath::Sin(U * 5.2f + P1 * 4.f) * 4.2f * Side;
                return Base + X * (Side * (4.f + 3.f * Ease) + Swirl) + Y * ((26.f * Ease) * U);
            };
            Ribbon(Ink, Tendril, Axis, 1.8f * Scale * Fade, Obsidian.CopyWithNewOpacity(Fade), DarkWine.CopyWithNewOpacity(0.f), Mobile ? 5 : 9);
            Ribbon(Glow, Tendril, Axis, .78f * Scale * Fade, JobAccent.CopyWithNewOpacity(Fade), CoreCol.CopyWithNewOpacity(0.f), Mobile ? 5 : 9);
        }
        const int32 Flecks = Mobile ? 2 : 4;
        for (int32 I = 0; I < Flecks; ++I)
        {
            const float Ox = (-1.f + 2.f * (float(I) / FMath::Max(1, Flecks - 1))) * (6.f + 8.f * Ease);
            const FVector P = Base + X * Ox + Y * (5.f + 24.f * P1 + (I % 2) * 5.f);
            Streak(Glow, P, Y, X, 3.8f * Fade, .55f * Fade, CoreCol.CopyWithNewOpacity(Fade), JobAccent.CopyWithNewOpacity(.15f * Fade));
        }
    }

    // Phase 2: Sinuous arched soul ribbon + sleek FlameTongue head (25..550 ms).
    if (AgeMs >= 25 && AgeMs < 550)
    {
        const float T = float(AgeMs - 25) / 525.f;
        const float HeadU = T * (.45f + .55f * T);
        const float TailU = FMath::Max(0.f, HeadU - .48f * FMath::Sin(PI * T));
        const float A = FMath::Min(1.f, 1.45f * FMath::Sin(PI * T));
        if (A > .005f)
        {
            const float Height = 26.f + float(JobId % 3) * 8.f;
            const float SCurve = (JobId % 2 ? 1.f : -1.f) * 11.f;
            auto Path = [&](float U)
            {
                return FMath::Lerp(From, To, U) + Y * (4.f * U * (1.f - U) * Height)
                    + X * (FMath::Sin(U * 2.f * PI) * SCurve);
            };
            auto Trail = [&](float V) { return Path(FMath::Lerp(TailU, HeadU, V)); };
            const int32 Steps = Mobile ? 9 : 16;

            // Main calligraphic soul ribbon (obsidian outer -> deep wine/job accent -> incandescent hairline).
            Ribbon(Ink, Trail, Axis, 2.85f * Scale * A, Obsidian.CopyWithNewOpacity(0.f), DarkWine.CopyWithNewOpacity(A * .94f), Steps);
            Ribbon(Ink, Trail, Axis, 1.55f * Scale * A, DarkWine.CopyWithNewOpacity(.08f * A), JobAccent.CopyWithNewOpacity(A * .98f), Steps);
            Ribbon(Glow, Trail, Axis, .58f * Scale * A, JobAccent.CopyWithNewOpacity(.15f * A), CoreCol.CopyWithNewOpacity(A), Steps);

            // Braiding secondary dark-ink thread (desktop only) for hand-drawn elegance.
            if (!Mobile)
            {
                auto Braid = [&](float V)
                {
                    const float U = FMath::Lerp(TailU, HeadU, V);
                    return Path(U) + Y * (FMath::Sin(V * 9.f - T * 6.f) * 3.8f * FMath::Sin(PI * V));
                };
                Ribbon(Ink, Braid, Axis, .78f * Scale * A, Obsidian.CopyWithNewOpacity(0.f), Obsidian.CopyWithNewOpacity(A * .82f), 11);
                Ribbon(Glow, Braid, Axis, .28f * Scale * A, JobAccent.CopyWithNewOpacity(0.f), CoreCol.CopyWithNewOpacity(A * .65f), 11);
            }

            // Compact fierce FlameTongue head trailing along the flight tangent -D.
            const FVector Head = Path(HeadU);
            const FVector Back = Path(FMath::Max(0.f, HeadU - .035f)) - Head;
            const FVector D = Back.SizeSquared() > 1e-6 ? Back.GetSafeNormal() : -X.GetSafeNormal();
            const FVector W = Axis.Cross(D).GetSafeNormal();
            const float K = (2.1f + .5f * A) * Scale;
            Glow.Disc(Head, X * (9.f * A), Y * (9.f * A), JobAccent.CopyWithNewOpacity(.56f * A), Color::Transparent, 10);
            FlameTongue(Ink, Glow, Head, W * K, D * (K * 1.45f), AgeMs * .028f + JobId, JobFlame, A, Mobile);
            Glow.Disc(Head, W * (1.7f * Scale * A), D * (2.6f * Scale * A), CoreCol.CopyWithNewOpacity(A), JobAccent.CopyWithNewOpacity(.24f * A), 8);
        }
    }

    // Phase 3: Arrival absorption merge at the GhostTamer (380..AbsorbDurationMs).
    if (AgeMs >= 380)
    {
        const float P3 = float(AgeMs - 380) / float(AbsorbDurationMs - 380);
        const float Ease = 1.f - FMath::Cube(1.f - FMath::Min(1.f, P3 * 1.9f));
        const float Fade = 1.f - FMath::SmoothStep(.20f, 1.f, P3);
        if (Fade > .005f)
        {
            const float R = (Advanced ? 20.f : 16.f) * (.45f + .85f * Ease);
            Glow.Disc(To, X * (R * 1.05f), Y * (R * .82f), JobAccent.CopyWithNewOpacity(.36f * Fade), Color::Transparent, 10);
            for (int32 I = 0; I < 2; ++I)
            {
                const float StartA = I * PI + P3 * 2.2f - .4f;
                BrushArc(Ink, Glow, To, X, Y, R * .68f, R * 1.05f, StartA, 1.95f,
                         (Advanced ? 1.55f : 1.3f) * Fade, Rim, CoreCol, Fade * .94f, Mobile ? 6 : 10);
            }
            for (int32 I = 0; I < 2; ++I)
            {
                const float Side = I == 0 ? -1.f : 1.f;
                const FVector P = To + X * (Side * (6.f + 5.f * Ease)) + Y * (3.f + 11.f * P3);
                FlameTongue(Ink, Glow, P, X * (1.85f * Fade), (Y * 1.2f + X * (Side * .22f)) * (2.0f * Fade),
                            AgeMs * .025f + I * 2.2f, JobFlame, Fade * .88f, true);
            }
        }
    }
}

void FGhostTamerPaint::SoulAura(FVector Foot, FVector Body, int32 Souls, int32 ClockMs, int32 Serial,
                                  bool Empowered, const int32* RankCounts) const
{
    using namespace GhostTamerArt;
    if (Souls <= 0)
        return;

    const int32 Tier = FMath::Clamp(Souls, 1, 6);
    const float Pulse = .90f + .10f * FMath::Sin(ClockMs * .0048f + float(Serial));
    const float Time = ClockMs * .001f + float(Serial) * .37f;
    const FFlameTone& Flame = Advanced ? SovereignFlame : CursedFlame;
    const Color Rim = Advanced ? GoldRim : BloodCrimson;
    const Color Hot = Advanced ? GoldCore : HotCore;

    // Collect distinct absorbed ranks (highest rarity first: 5 -> 1) only after 4★ unlock.
    int32 DistinctRanks[5] = {};
    int32 DistinctCount = 0;
    if (Empowered && RankCounts)
    {
        for (int32 R = 5; R >= 1; --R)
            if (RankCounts[R] > 0)
                DistinctRanks[DistinctCount++] = R;
    }

    // 1. Eerie dark shadow fog + rotating feathered ghostly ground arcs colored by absorbed soul ranks.
    const float GroundR = (Empowered ? 16.5f : 15.f) + (Empowered ? 1.9f : 1.8f) * float(Tier);
    const FVector GroundCenter = Foot + Y * 3.f;
    const float Spin = ClockMs * .0011f + float(Serial) * .5f;
    Ink.Disc(GroundCenter, X * (GroundR * 1.18f), Y * (GroundR * .44f),
             Obsidian.CopyWithNewOpacity((Empowered ? .44f : .36f) * Pulse), Color::Transparent, 14);
    if (DistinctCount == 0)
    {
        GroundGlow(Glow, GroundCenter, X, Y, GroundR * 1.22f, GroundR * .44f, BloodCrimson, .26f * Pulse);
        const int32 ArcCount = Mobile ? 2 : (Tier >= 3 ? 3 : 2);
        const float ArcWidth = (Advanced ? 2.0f : 1.75f) * Pulse;
        for (int32 I = 0; I < ArcCount; ++I)
        {
            const float StartA = Spin + (2.f * PI * float(I)) / float(ArcCount);
            const float Sweep = 1.15f + .25f * FMath::Sin(Time * 1.7f + I);
            GhostArc(Ink, Glow, GroundCenter, X, Y, GroundR, GroundR * .38f, StartA, Sweep,
                     ArcWidth, (I == 0 && Advanced) ? SovereignFlame : CursedFlame, .84f * Pulse, Mobile ? 6 : 10);
        }
    }
    else
    {
        const int32 ArcCount = DistinctCount == 1 ? (Mobile ? 2 : (Tier >= 3 ? 3 : 2))
                             : DistinctCount == 2 ? (Mobile ? 2 : (Souls >= 3 ? 4 : 2))
                             : (Mobile ? FMath::Min(DistinctCount, 4) : DistinctCount);
        const int32 ArcSteps = Mobile ? 5 : (ArcCount >= 4 ? 8 : 10);
        if (DistinctCount == 1)
        {
            const FFlameTone& T0 = FlameToneForRank(DistinctRanks[0]);
            GroundGlow(Glow, GroundCenter, X, Y, GroundR * 1.24f, GroundR * .46f, T0.Mid, (Empowered ? .32f : .26f) * Pulse);
        }
        else
        {
            GroundGlow(Glow, GroundCenter, X, Y, GroundR * 1.05f, GroundR * .40f,
                       FlameToneForRank(DistinctRanks[0]).Mid, (Empowered ? .18f : .14f) * Pulse);
        }
        for (int32 I = 0; I < ArcCount; ++I)
        {
            const FFlameTone& ArcTone = FlameToneForRank(DistinctRanks[I % DistinctCount]);
            const float StartA = Spin + (2.f * PI * float(I)) / float(ArcCount);
            const float Sweep = (2.f * PI / float(ArcCount)) * (.68f + .08f * FMath::Sin(Time * 1.7f + I));
            const float ArcWidth = (Empowered ? (Advanced ? 2.45f : 2.25f) : (Advanced ? 2.0f : 1.75f)) * Pulse;
            if (DistinctCount >= 2)
            {
                float MS, MC;
                FMath::SinCos(&MS, &MC, StartA + Sweep * .5f);
                const FVector ArcGlowCenter = GroundCenter + X * (GroundR * .78f * MC) + Y * (GroundR * .30f * MS);
                GroundGlow(Glow, ArcGlowCenter, X, Y, GroundR * .62f, GroundR * .28f,
                           ArcTone.Mid, (Empowered ? .30f : .22f) * Pulse);
            }
            GhostArc(Ink, Glow, GroundCenter, X, Y, GroundR, GroundR * .38f, StartA, Sweep,
                     ArcWidth, ArcTone, (Empowered ? .92f : .82f) * Pulse, ArcSteps);
        }
    }

    // 2. Flanking eerie spectral GhostWisps + feathered orbital mist wakes — enlarged & rank-colored at 4★.
    const int32 Count = FMath::Clamp(Souls, 1, Mobile ? 3 : 5);
    int32 SlotRanks[5] = {};
    int32 SlotCount = 0;
    if (Empowered && RankCounts)
    {
        int32 Remaining[6] = {};
        for (int32 R = 1; R <= 5; ++R)
            Remaining[R] = FMath::Max(0, RankCounts[R]);
        while (SlotCount < Count)
        {
            bool Added = false;
            for (int32 R = 5; R >= 1 && SlotCount < Count; --R)
            {
                if (Remaining[R] > 0)
                {
                    SlotRanks[SlotCount++] = R;
                    --Remaining[R];
                    Added = true;
                }
            }
            if (!Added)
                break;
        }
    }

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const FVector OrbitCenter = Foot + Y * (Empowered ? 16.5f : 17.f);
    const float OrbitX = (Empowered ? 24.f : 20.5f) + (Empowered ? 1.6f : 1.5f) * float(Tier);
    const float OrbitY = (Empowered ? 5.5f : 5.f) + (Empowered ? .65f : .6f) * float(Tier);
    const float BaseScale = Empowered ? (Advanced ? 3.55f : 3.25f) : (Advanced ? 2.40f : 2.15f);
    const float BaseAngle = ClockMs * .0022f + float(Serial) * .73f;
    const float WakeArc = Empowered ? .78f : .58f;
    const int32 WakeSteps = Mobile ? 5 : 9;
    const float Ratio = OrbitY / FMath::Max(1.f, OrbitX);
    for (int32 I = 0; I < Count; ++I)
    {
        const float Angle = BaseAngle + (2.f * PI * float(I)) / float(Count);
        const float YOff = I % 2 ? 2.f : -1.5f;
        float S, C;
        FMath::SinCos(&S, &C, Angle);
        const bool Behind = S > 0.f;
        const FFlameTone& WispTone = (Empowered && I < SlotCount) ? FlameToneForRank(SlotRanks[I]) : Flame;
        const float Alpha = Behind ? (Empowered ? .38f : .34f) : (.86f + .14f * (-S));
        const FVector P = OrbitCenter + X * (OrbitX * C) + Y * (OrbitY * S + YOff);
        const float K = BaseScale * (Behind ? .84f : 1.f) * Pulse;

        // Orbital backward tangent direction in scaled (X, Y) space so tail & wake drift behind rotation.
        const float Ty = -C * Ratio;
        const float TLen = FMath::Max(1e-4f, FMath::Sqrt(S * S + Ty * Ty));
        const FVector TrailDir = X * (S / TLen) + Y * (Ty / TLen);

        // Feathered orbital smoke & spectral mist wake trailing behind each wisp.
        auto WakePath = [&](float T)
        {
            const float WA = Angle - WakeArc * (1.f - T);
            float WS, WC;
            FMath::SinCos(&WS, &WC, WA);
            const float Droop = -FMath::Square(1.f - T) * K * .45f;
            return OrbitCenter + X * (OrbitX * WC) + Y * (OrbitY * WS + YOff + Droop);
        };
        FeatheredRibbon(Ink, WakePath, Axis, Scale * (K * .68f),
                        WispTone.Ink.CopyWithNewOpacity(0.f), WispTone.Shadow.CopyWithNewOpacity(.42f * Alpha), WakeSteps);
        FeatheredRibbon(Glow, WakePath, Axis, Scale * (K * .38f),
                        WispTone.Mid.CopyWithNewOpacity(0.f), WispTone.Mid.CopyWithNewOpacity((Empowered ? .46f : .34f) * Alpha), WakeSteps);

        GhostWisp(Ink, Glow, P, X, Y, TrailDir, K, Time * 5.6f + float(I * 2.1f), WispTone, Alpha, Mobile, Empowered);
    }

    // 3. Eerie drifting graveyard mist flecks & soft dark vapor tufts along left & right flanks.
    const int32 Motes = Mobile ? 2 : 6;
    for (int32 I = 0; I < Motes; ++I)
    {
        const float Phase = FMath::Frac(ClockMs * .00068f + float(I) * .618f + float(Serial % 7) * .11f);
        const float A = FMath::Sin(PI * Phase) * .80f;
        const float Side = I % 2 == 0 ? -1.f : 1.f;
        const float Ox = Side * (15.f + float((I * 3) % 10) + 2.8f * FMath::Sin(Phase * 5.f + I));
        const FVector P = Foot + X * Ox + Y * (5.f + Phase * 38.f);
        const FFlameTone& MoteTone = (Empowered && DistinctCount > 0)
            ? FlameToneForRank(DistinctRanks[I % DistinctCount]) : Flame;
        const float MScale = Empowered ? 1.25f : 1.f;
        Ink.Disc(P - Y * (1.2f * MScale), X * (2.6f * MScale), Y * (3.2f * MScale),
                 MoteTone.Shadow.CopyWithNewOpacity(.34f * A), Color::Transparent, 7);
        Glow.Disc(P, X * (1.15f * MScale), Y * (1.85f * MScale),
                  MoteTone.Core.CopyWithNewOpacity(.76f * A), MoteTone.Mid.CopyWithNewOpacity(0.f), 7);
    }
}

float FGhostTamerPaint::BlinkVisibility(int32 AgeMs)
{
    if (AgeMs < 0 || AgeMs >= BlinkVisibleMs)
        return 1.f;
    if (AgeMs < BlinkEmergeMs)
        return 0.f;
    return FMath::SmoothStep(float(BlinkEmergeMs), float(BlinkVisibleMs), float(AgeMs));
}

void FGhostTamerPaint::BlinkRift(FSurface& Ground, FVector Foot, FVector Root, int32 AgeMs, bool Arrival) const
{
    const int32 Start = Arrival ? BlinkArrivalMs : 0;
    const int32 End = Arrival ? BlinkEndMs : BlinkTakeoffMs;
    if (AgeMs < Start || AgeMs >= End)
        return;

    // Map the camp's 800 ms cue to the existing teleport clock. At the destination
    // the mouth is fully open before the first visible frame of the caster.
    const int32 Peak = Arrival ? BlinkEmergeMs : 75;
    const float Phase = AgeMs < Peak ? FMath::Lerp(.09f, .292f, float(AgeMs - Start) / (Peak - Start))
                                     : FMath::Lerp(.292f, .8f, float(AgeMs - Peak) / (End - Peak));
    // About one and a half standing heights, leaving the adjacent melee slot clear.
    const float Scale = Advanced ? .45f : .405f;
    FGhostTamerPaint{Ink, Glow, X * Scale, Y * Scale, Mobile, Advanced}.DrawRift(Ground, Foot, Root, Phase, 1.f, !Arrival);
}

void FGhostTamerPaint::DrawRift(FSurface& Floor, FVector Foot, FVector Root, float A, float Alpha, bool Inward) const
{
    if (A < .076f || A >= .8f || Alpha <= 0)
        return;
    FSurface& Light = Glow;
    const float Pix = X.Size();
    const FVector Z = FVector::ForwardVector * Pix;
    const FVector Look = X.Cross(Y).GetSafeNormal();
    const bool Reduced = Mobile;
    const auto S = [&](float Start, float End) { return FMath::SmoothStep(Start, End, A); };
    const auto Pulse = [&](float Start, float Peak, float Hold, float End) { return S(Start, Peak) * (1 - S(Hold, End)); };
    const FLinearColor Blood(1, .002f, .013f), Fire(1, .055f, .012f), Pearl(1, .42f, .24f);
    const FLinearColor Pit(.004f, 0, .008f), Wine(.095f, .002f, .017f);
    const auto Op = [&](FLinearColor Color, float Power) { return Color.CopyWithNewOpacity(Alpha * Power); };
    const auto Spark = [&](FVector Point, float W, float H, FLinearColor C, float Power) {
        if (Power > .001f)
            Light.Disc(Point, X * W, Y * H, Op(C, Power), Op(C, 0), Reduced ? 7 : 14);
    };
    const auto Stroke = [&](FSurface& Target, FVector P, FVector Q, float Radius, FLinearColor C, float Power) {
        const auto D = (Q - P).GetSafeNormal();
        const auto B = (D.Cross(Look)).GetSafeNormal() * (Pix * Radius);
        Target.Quad(P + B, P - B, Q - B, Q + B, Op(C, Power), Op(C, Power));
    };

    // A perspective-correct seal on the real ground. The outer arcs rotate in
    // opposite directions, while the inner pool follows its receding rim.
    const float Life = Pulse(.086f, .292f, .526f, .8f);
    const float Radius = 90 * Life;
    const FVector Center = Foot + FVector::UpVector * 1.8;
    if (Life > 0.f)
    {
        Floor.Disc(Center, X * Radius, Z * Radius, Op(Pit, .99f * Life), Op(Wine, .84f * Life), 40);
        const auto Ray = [&](float Angle) { return X * FMath::Cos(Angle) + Z * FMath::Sin(Angle); };
        for (int32 Layer = 0; Layer < 3; ++Layer)
        {
            const int32 N = Reduced ? 32 : 64;
            const float R = Radius * (Layer == 0 ? 1.f : Layer == 1 ? .82f : .52f);
            const float W = (Layer == 0 ? 2.f : 1.f) * Life;
            for (int32 I = 0; I < N; ++I)
            {
                if (Layer > 0 && I % (N / 4) == 0)
                    continue;
                const float B = (Layer == 1 ? -A * 3.8f : A * 2.3f) + 2 * PI * I / N;
                const auto D = Ray(B), E = Ray(B + 2 * PI / N);
                const auto C = Op(Layer == 0 ? Fire : Blood, Life * (Layer == 0 ? .95f : .73f));
                Light.Quad(Center + D * (R - W), Center + D * (R + W), Center + E * (R + W), Center + E * (R - W), C, C);
                if (!Layer && I % (N / 16) == 0)
                {
                    const int32 K = Light.Add(Center + D * (R - 12 * Life), C);
                    Light.Add(Center + Ray(B - .052f) * (R - 4 * Life), C);
                    Light.Add(Center + D * (R + (I % (N / 4) == 0 ? 12 : 5) * Life), Op(Pearl, Life));
                    Light.Add(Center + Ray(B + .052f) * (R - 4 * Life), C);
                    Light.Face(K, K + 1, K + 2);
                    Light.Face(K, K + 2, K + 3);
                }
            }
        }
        Light.Disc(Center + FVector::UpVector * .4, X * (Radius * 1.32f), Z * (Radius * 1.32f), Op(Blood, .12f * Life),
                   Op(Blood, 0), 32);
    }

    // The two jagged edges close around an opaque core. Fade only during the final pinch.
    const float Tear = Pulse(.124f, .284f, .441f, .675f);
    const float H = 141.f * Pulse(.076f, .216f, .476f, .697f);
    const float Fray = Pulse(.084f, .166f, .455f, .696f);
    const float Burst = Pulse(.117f, .189f, .214f, .363f);
    if (H > .02f && Fray > .001f)
    {
        const int32 N = Reduced ? 16 : 30;
        const auto Edge = [&](float F, float Side) {
            const float W = FMath::Sin(PI * F);
            const float Jag = FMath::Sin(27 * F + Side + A * 7) + .55f * FMath::Cos(65 * F - 4 * Side) +
                              .75f * FMath::Sin(53 * F + Side * 3.5f);
            const float RadiusX = (1.55f + Tear * (44 + 3.8f * Jag)) * FMath::Pow(FMath::Max(0.f, W), .69f);
            return Root + Y * (H * F) + X * (Side * RadiusX + Jag * W * 3.3f + 6 * F * F);
        };
        const auto Core = Op(Pit, 1 - S(.56f, .68f));
        FVector Prev[2] = {Edge(0, -1), Edge(0, 1)};
        for (int32 I = 0; I < N; ++I)
        {
            const float U = float(I) / N, V = float(I + 1) / N;
            const FVector Next[2] = {Edge(V, -1), Edge(V, 1)};
            Ink.Quad(Prev[0], Next[0], Next[1], Prev[1], Core, Core);
            for (int32 J = 0; J < 2; ++J)
            {
                const int32 Side = 2 * J - 1;
                const auto P = Prev[J], Q = Next[J];
                Prev[J] = Q;
                const auto W = X * (Side * 13 * Fray);
                Light.Quad(P - W, P + W, Q + W, Q - W, Op(Blood, .105f * Fray), Op(Blood, .105f * Fray));
                Stroke(Light, P, Q, 3.f, Blood, .60f * Fray);
                Stroke(Light, P, Q, 1.12f, Pearl, Fray * (.56f + .35f * FMath::Cos(13 * U - 23 * A)));
                if (I % 3 == 1)
                {
                    Spark(P, 13, 13, Blood, .35f * Fray);
                    const auto Bend = P + X * (Side * 9) + Y * (4 * Side);
                    Stroke(Light, P, Bend, .8f, Fire, Fray * .87f);
                    Stroke(Light, Bend, P + X * (Side * 16) + Y * (Side * 16), .47f, Blood, Fray * .74f);
                }
            }
        }
        Spark(Root + Y * (H * .48f), 10, H * .60f, Fire, Burst * .93f);
        Spark(Root + Y * 3, 63, 5, Fire, Tear * .81f);
        Spark(Root + Y * 2, 34, 1.7f, Pearl, Burst);
    }
    const int32 Count = Reduced ? (Advanced ? 10 : 7) : (Advanced ? 23 : 15);
    for (int32 J = 0; J < Count; ++J)
    {
        const float Seed = FMath::Frac(.6180339f * J + .237f);
        const float T = FMath::Clamp((A - .12f - .148f * Seed) / (.425f + .104f * Seed), 0.f, 1.f);
        if (T <= 0 || T >= 1)
            continue;
        const float Power = FMath::Sin(PI * T), Sign = J % 2 ? 1.f : -1.f;
        const float Drift = Inward ? 1 - T * T : 1 - FMath::Square(1 - T);
        const float U = Sign * (16 + Drift * (27 + 52 * Seed) + 9 * FMath::Sin(T * 5 + J));
        const float V = 12 + 12 * Seed + Drift * (25 + 97 * FMath::Frac(J * .323f)) - 28 * T * T * T;
        const auto P = Root + X * U + Y * V;
        if (J % 3 == 0)
        {
            const float Turn = J + T * 5;
            const auto D = (Y * FMath::Cos(Turn) + X * FMath::Sin(Turn)) * (Power * (6 + 6 * Seed));
            const auto W = (X * FMath::Cos(Turn) - Y * FMath::Sin(Turn)) * (Power * 3.3f);
            Ink.Quad(P - D, P + W, P + D, P - W, Op(Pit, Power), Op(Wine, Power));
            Stroke(Light, P + W, P + D, .7f, Fire, Power);
        }
        else
        {
            Spark(P, 6, 7, Blood, .52f * Power);
            Spark(P, 1.8f, 3.7f, Pearl, .92f * Power);
        }
    }
}

void FGhostTamerPaint::BlinkSlash(FVector At, int32 AgeMs, int32 Seed) const
{
    using namespace GhostTamerArt;
    if (AgeMs < 0 || AgeMs >= BlinkSlashDurationMs)
        return;

    const float T = float(AgeMs) / BlinkSlashDurationMs;
    const float Fade = 1.f - FMath::SmoothStep(.28f, 1.f, T);
    if (Fade <= .005f)
        return;

    const FVector Axis = X.Cross(Y).GetSafeNormal();
    const float Scale = X.Size();
    const int32 Steps = Mobile ? 7 : 12;

    // Subtle ethereal cyan-violet void lightning crackles linking the 瞬杀 strike to the Void Rift.
    const int32 ArcCount = Mobile ? 1 : (Advanced ? 3 : 2);
    static constexpr float ArcAng[] = { -.48f, .72f, .16f };
    for (int32 I = 0; I < ArcCount; ++I)
    {
        float S, C;
        FMath::SinCos(&S, &C, ArcAng[I] + float(Seed % 5) * .06f);
        const FVector D = X * C + Y * S;
        const float Reach = (Advanced ? 36.f : 30.f) * (0.6f + 0.48f * FMath::Min(1.f, T * 2.8f));
        const float AA = 1.f - FMath::SmoothStep(.16f, .88f, T);
        VoidLightningArc(Glow, At - D * Reach, At + D * Reach, Axis,
                         1.65f * Scale * AA, 4.2f * Scale, Seed * 47 + I * 19,
                         Color(.68f, .96f, 1.f), Advanced && I == 0 ? Color(.94f, .44f, .96f) : Color(.48f, .24f, .96f),
                         AA, Mobile ? 4 : 6);
    }

    static constexpr float Angles[] = { .62f, -.68f, .08f };
    for (int32 I = 0; I < (Mobile ? 2 : 3); ++I)
    {
        const float LocalAge = float(AgeMs - I * 32);
        if (LocalAge < 0.f || LocalAge >= 260.f)
            continue;
        const float CT = LocalAge / 260.f;
        const float CA = 1.f - FMath::SmoothStep(.24f, 1.f, CT);
        float S, C;
        FMath::SinCos(&S, &C, Angles[I] + float(Seed % 5) * .04f);
        const FVector D = X * C + Y * S;
        const FVector N = Y * C - X * S;
        const float Len = (Advanced ? 38.f : 32.f) * (.55f + .5f * FMath::Min(1.f, CT * 2.8f));
        auto Trace = [&](float V) { return At + D * (Len * FMath::Lerp(-1.f + 1.4f * CT * CT, FMath::Min(1.f, .25f + CT * 4.5f), V)) + N * (I * 2 - 2); };
        const float W = (I == 2 ? 2.6f : 3.6f) * Scale * CA;
        Ribbon(Ink, Trace, Axis, W * 1.25f, Obsidian.CopyWithNewOpacity(CA * .86f), AbyssBruise.CopyWithNewOpacity(CA * .68f), Steps);
        Ribbon(Ink, Trace, Axis, W * .72f, (Advanced && I == 0 ? GoldRim : BloodCrimson).CopyWithNewOpacity(CA), Vermilion.CopyWithNewOpacity(CA), Steps);
        Ribbon(Glow, Trace, Axis, W * .30f, (Advanced && I == 0 ? GoldCore : HotCore).CopyWithNewOpacity(CA), Color::White.CopyWithNewOpacity(CA * .6f), Steps);
    }
    Burst(At, AgeMs, Seed);
}

void FGhostTamerPaint::DrawDomainGround(const FGhostDomainSurfaces& Out, const TArray<FVector>& Centers,
                                        const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                                        int32 NowMs, bool Mobile)
{
    using namespace GhostDomainArt;
    FDomainLayout L;
    if (!BuildLayout(L, Centers, Corners, G, Domain, NowMs, Mobile))
        return;

    const float Pulse = 0.90f + 0.10f * FMath::Sin(L.Time * 3.0f);
    const float HoleR = CoreWorldR * (0.86f + 0.03f * FMath::Sin(L.Time * 2.4f));

    // 1. Flat stationary circular GPU M_GhostDomain disc (no rotation, no air refraction dome).
    // Extend geometry to 1.12 so the 4 cardinal gothic finials (outerR <= 1.08) never clip.
    const float DiscScale = 1.12f;
    if (Out.DomainMesh)
    {
        const int32 Segs = Mobile ? 36 : 56;
        const FLinearColor State(L.ExpandFrac, L.Alpha, L.CoreFrac, 1.f);
        const int32 CenterIdx = Out.DomainMesh->Add(L.Origin, State, FVector2D::ZeroVector);
        for (int32 K = 0; K < Segs; ++K)
        {
            const float A = (2.f * PI * float(K)) / float(Segs);
            const float CosA = FMath::Cos(A), SinA = FMath::Sin(A);
            const FVector Pos = L.Origin + FVector(CosA, SinA, 0.f) * (L.MaxWorldR * DiscScale);
            Out.DomainMesh->Add(Pos, State, FVector2D(SinA * DiscScale, CosA * DiscScale));
        }
        for (int32 K = 0; K < Segs; ++K)
            Out.DomainMesh->Face(CenterIdx, CenterIdx + 1 + K, CenterIdx + 1 + (K + 1) % Segs);
    }
    else
    {
        // Clean red-black circular fallback when M_GhostDomain is unavailable (NullRHI geometry tests).
        const float CurR = FMath::Min(L.FrontWorldR, L.MaxWorldR);
        Out.Ground.Disc(L.Origin, FVector(CurR, 0, 0), FVector(0, CurR, 0),
                        DomainVoid.CopyWithNewOpacity(0.92f * L.Alpha),
                        DomainAbyss.CopyWithNewOpacity(0.64f * L.Alpha * Pulse), Mobile ? 20 : 32);
        Out.Ground.Disc(L.Origin + FVector(0, 0, 0.2), FVector(HoleR, 0, 0), FVector(0, HoleR, 0),
                        DomainVoid.CopyWithNewOpacity(0.98f * L.Alpha), DomainCrimson.CopyWithNewOpacity(0.34f * L.Alpha), Mobile ? 10 : 14);
    }

    // 2. Stationary expanding circular red-black shockfront (zero angular rotation).
    const FVector Anchor = L.Origin + FVector(0, 0, 0.35);
    if (L.AgeMs < DomainExpandMs)
    {
        const float RingFade = 1.f - FMath::SmoothStep(float(DomainExpandMs - 200), float(DomainExpandMs), float(L.AgeMs));
        const float RingR = FMath::Min(L.FrontWorldR, L.MaxWorldR);
        const float RA = L.Alpha * RingFade;
        if (RA > 0.01f && RingR > 8.f)
        {
            const int32 Segs = Mobile ? 14 : 24;
            const FVector AxisX(1, 0, 0), AxisY(0, 1, 0);
            for (int32 I = 0; I < 3; ++I)
            {
                GhostArc(Out.Ground, Out.Glow, Anchor + FVector(0, 0, 0.15), AxisX, AxisY,
                         RingR, RingR, I * 2.094f, 2.094f,
                         Mobile ? 4.8f : 6.8f, RimCrimsonFlame, RA * 0.90f, Segs);
            }
        }
    }

    // 3. Soft outward crimson glow halo bathing the adjacent stone tiles outside the rotating rune ring.
    for (const auto& E : L.Edges)
    {
        if (E.Reach <= 0.01f)
            continue;
        const float EA = L.Alpha * E.Reach;
        const Color BorderGlow = DomainCrimson.CopyWithNewOpacity(0.24f * EA * Pulse);
        Out.Glow.Quad(E.P - E.U * 4.f, E.Q - E.V * 4.f, E.Q + E.V * 22.f, E.P + E.U * 22.f, BorderGlow, Color::Transparent);
    }
}

void FGhostTamerPaint::DrawDomainAir(const FGhostDomainSurfaces& Out, const TArray<FVector>& Centers,
                                     const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                                     int32 NowMs, bool Mobile, FVector Right)
{
    using namespace GhostDomainArt;
    FDomainLayout L;
    if (!BuildLayout(L, Centers, Corners, G, Domain, NowMs, Mobile))
        return;

    const FVector UpAxis = FVector::UpVector;
    const FVector WDir = Right.GetSafeNormal();
    const FVector Axis = WDir.Cross(UpAxis).GetSafeNormal();
    const float RimReach = FMath::Clamp((L.FrontWorldR - L.MaxWorldR + 40.f) / 76.f, 0.f, 1.f);
    FSurface& InkTarget = Out.AirInk ? *Out.AirInk : Out.Ground;

    // 1. Soft translucent ambient red-black rim veil hugging the circular rune ring.
    for (const auto& E : L.Edges)
    {
        if (E.Reach <= 0.01f)
            continue;
        const FVector Mid = (E.P + E.Q) * 0.5;
        const float FrontFactor = FMath::Clamp(float((L.Origin.X - Mid.X) / L.MaxWorldR * 0.5 + 0.5), 0.f, 1.f);
        const float WallH = FMath::Lerp(Mobile ? 110.f : 155.f, Mobile ? 55.f : 75.f, FrontFactor) * E.Reach;
        const float InkA = L.Alpha * FMath::Lerp(0.22f, 0.10f, FrontFactor) * E.Reach;
        const float GlowA = L.Alpha * FMath::Lerp(0.26f, 0.12f, FrontFactor) * E.Reach;
        const FVector TopP = E.P + UpAxis * WallH;
        const FVector TopQ = E.Q + UpAxis * WallH;
        Out.Ground.Quad(E.P, E.Q, TopQ, TopP, DomainVoid.CopyWithNewOpacity(InkA * 1.15f), Color::Transparent);
        const FVector GlowTopP = E.P + UpAxis * (WallH * 0.78f);
        const FVector GlowTopQ = E.Q + UpAxis * (WallH * 0.78f);
        Out.Glow.Quad(E.P, E.Q, GlowTopQ, GlowTopP, DomainCrimson.CopyWithNewOpacity(GlowA), Color::Transparent);
    }

    // 2. Soft vertical translucent crimson-black light & smoke curtains with faint occult rune strokes.
    DrawVerticalRuneCurtains(Out, L, WDir, Mobile);

    // 3. Fine soft translucent falling red-black light streaks & particle motes.
    DrawFallingPerimeterRain(Out, L, WDir, Mobile);

    // 4. Four cardinal crimson spirit flames locked onto the slowly rotating ornate ring finials.
    if (RimReach > 0.05f)
    {
        const float RingSpin = L.Time * 0.28f;
        for (int32 I = 0; I < 4; ++I)
        {
            const float Ang = RingSpin + float(I) * (0.5f * PI);
            const FVector Base = L.Origin + FVector(FMath::Cos(Ang), FMath::Sin(Ang), 0.f) * (L.MaxWorldR * 1.015f) + UpAxis * 3.f;
            const float FrontFactor = FMath::Clamp(float((L.Origin.X - Base.X) / L.MaxWorldR * 0.5 + 0.5), 0.f, 1.f);
            const float K = FMath::Lerp(Mobile ? 5.6f : 7.6f, Mobile ? 4.2f : 5.4f, FrontFactor);
            const float FA = L.Alpha * RimReach * FMath::Lerp(0.96f, 0.78f, FrontFactor);
            Out.Ground.Disc(Base, WDir * (K * 1.85f), FVector::ForwardVector * (K * 1.15f),
                            DomainVoid.CopyWithNewOpacity(FA * 0.86f), Color::Transparent, 8);
            Out.Glow.Disc(Base + UpAxis * (8.f + K * 0.45f), WDir * (K * 1.4f), UpAxis * (K * 1.8f),
                          DomainHotEmber.CopyWithNewOpacity(FA * 0.68f), Color::Transparent, 8);
            Out.Glow.Disc(Base + UpAxis * (K * 1.35f), WDir * (K * 3.8f), UpAxis * (K * 4.2f),
                          DomainCrimson.CopyWithNewOpacity(FA * 0.36f), Color::Transparent, 8);
            GhostWisp(InkTarget, Out.Glow, Base + UpAxis * 8.f, WDir, UpAxis, -UpAxis * 0.4f,
                      K, L.Time * 5.0f + float(I) * 1.7f, RimCrimsonFlame, FA, Mobile, false);
        }
    }

    // 5. Traveling sinuous silky 3D ghost-qi flow streams gliding across the domain interior (zero hard edges).
    const int32 MistRibbonCount = Mobile ? 5 : 11;
    const int32 MistSegs = Mobile ? 6 : 11;
    for (int32 I = 0; I < MistRibbonCount; ++I)
    {
        const float Period = 1.55f + 0.28f * float(I % 4);
        const float CyclePos = L.Time / Period + float(I) * 0.413f;
        const int32 CycleIdx = int32(FMath::FloorToFloat(CyclePos));
        const float Phase = FMath::Frac(CyclePos);
        const float MA = L.Alpha * FMath::Sin(PI * Phase) * 0.94f;
        if (MA <= 0.02f)
            continue;
        const int32 Seed = Domain.Caster * 131 + CycleIdx * 47 + I * 29;
        const float AngA = (2.f * PI * float(I)) / float(MistRibbonCount) + RiftNoise(Seed, 1) * 0.55f;
        const float AngB = AngA + (0.75f + 0.65f * FMath::Abs(RiftNoise(Seed, 2))) * (I % 2 ? 1.f : -1.f);
        const float RBound = FMath::Min(L.FrontWorldR * 0.84f, L.MaxWorldR * 0.84f);
        if (RBound < 28.f)
            continue;
        const float RA = RBound * (0.20f + 0.36f * FMath::Abs(RiftNoise(Seed, 3)));
        const float RB = RBound * (0.44f + 0.40f * FMath::Abs(RiftNoise(Seed, 4)));
        const float ZA = 8.f + 24.f * FMath::Abs(RiftNoise(Seed, 5));
        const float ZB = 14.f + 28.f * FMath::Abs(RiftNoise(Seed, 6));
        const FVector Start = L.Origin + FVector(FMath::Cos(AngA) * RA, FMath::Sin(AngA) * RA, ZA);
        const FVector End = L.Origin + FVector(FMath::Cos(AngB) * RB, FMath::Sin(AngB) * RB, ZB);
        const FVector Chord = (End - Start).GetSafeNormal2D();
        const FVector Perp(-Chord.Y, Chord.X, 0.f);
        const float Width = Mobile ? 10.f : 14.f;
        const float HeadU = FMath::Min(1.f, Phase * 1.35f);
        const float TailU = FMath::Max(0.f, HeadU - 0.58f);
        auto MistPath = [&](float T)
        {
            const float U = FMath::Lerp(TailU, HeadU, T);
            const float Sway = FMath::Sin(U * 6.283f - L.Time * 3.2f + float(I)) * 22.f * FMath::Sin(PI * U);
            const float Lift = 12.f * FMath::Sin(PI * U) + 8.f * U;
            return FMath::Lerp(Start, End, U) + Perp * Sway + UpAxis * Lift;
        };
        FeatheredRibbon(Out.Ground, MistPath, Axis, Width * 1.40f,
                        DomainVoid.CopyWithNewOpacity(0.f), DomainVoid.CopyWithNewOpacity(MA * 0.68f), MistSegs);
        if (!Mobile && (I % 2 == 0) && L.FrontWorldR > L.MaxWorldR * 0.45f)
        {
            FeatheredRibbon(InkTarget, MistPath, Axis, Width * 0.62f,
                            DomainVoid.CopyWithNewOpacity(0.f), DomainVoid.CopyWithNewOpacity(MA * 0.52f), MistSegs);
        }
        FeatheredRibbon(Out.Glow, MistPath, Axis, Width * 0.95f,
                        DomainCrimson.CopyWithNewOpacity(0.f),
                        FMath::Lerp(DomainCrimson, DomainScarlet, 0.52f).CopyWithNewOpacity(MA * 0.54f), MistSegs);
        FeatheredRibbon(Out.Glow, MistPath, Axis, Width * 0.30f,
                        DomainScarlet.CopyWithNewOpacity(0.f),
                        FMath::Lerp(DomainScarlet, DomainHotEmber, 0.52f).CopyWithNewOpacity(MA * 0.52f), MistSegs);
    }

    // Soft translucent drifting mist puffs biased to the back half so foreground units stay crisp.
    const int32 PuffCount = Mobile ? 2 : 3;
    for (int32 I = 0; I < PuffCount; ++I)
    {
        const float MPhase = L.Time * 0.42f + float(I) * 0.47f;
        const float Ang = -0.30f * PI + 1.60f * PI * (float(I + 0.5f) / float(PuffCount)) + 0.14f * FMath::Sin(MPhase);
        const float Dist = L.MaxWorldR * (0.46f + 0.24f * FMath::Abs(FMath::Sin(I * 2.1f + 0.7f)));
        const FVector Base = L.Origin + FVector(FMath::Max(-L.MaxWorldR * 0.12f, FMath::Cos(Ang) * Dist * 0.60f + L.MaxWorldR * 0.20f),
                                                FMath::Sin(Ang) * Dist,
                                                28.f + 12.f * FMath::Sin(MPhase * 1.3f + I) + (I % 2) * 14.f);
        const float RadX = (Mobile ? 34.f : 48.f) + 6.f * FMath::Sin(MPhase * 1.6f);
        const float RadY = RadX * 0.55f;
        const float MA = L.Alpha * FMath::Clamp(L.FrontWorldR / FMath::Max(1.f, Dist) - 0.15f, 0.f, 1.f);
        if (MA <= 0.02f)
            continue;
        InkTarget.Disc(Base, WDir * RadX, UpAxis * RadY, DomainVoid.CopyWithNewOpacity(MA * 0.46f), Color::Transparent, Mobile ? 7 : 10);
        Out.Glow.Disc(Base + UpAxis * 2.f, WDir * (RadX * 0.85f), UpAxis * (RadY * 0.85f),
                      DomainCrimson.CopyWithNewOpacity(MA * 0.24f), Color::Transparent, Mobile ? 6 : 8);
    }

    // 6. Floating cursed crimson ghost flames / wisps (鬼火) drifting inside the domain.
    struct FWispSpec
    {
        float Ang;
        float RadFrac;
        float BaseZ;
        float Scale;
    };
    static constexpr FWispSpec WispSpecs[8] = {
        { 0.32f, 0.56f, 28.f, 6.6f},
        { 1.18f, 0.66f, 42.f, 5.4f},
        { 2.04f, 0.48f, 24.f, 4.0f},
        { 2.72f, 0.72f, 34.f, 6.2f},
        {-2.48f, 0.58f, 26.f, 4.6f},
        {-1.62f, 0.68f, 48.f, 7.0f},
        {-0.88f, 0.40f, 58.f, 3.8f},
        {-0.22f, 0.75f, 36.f, 5.2f},
    };
    const int32 WispCount = Mobile ? 4 : 8;
    for (int32 I = 0; I < WispCount; ++I)
    {
        const auto& WS = WispSpecs[Mobile ? (I * 2) : I];
        const float Dist = L.MaxWorldR * WS.RadFrac;
        const float Reveal = FMath::Clamp((L.FrontWorldR - (Dist + 22.f)) / 52.f, 0.f, 1.f);
        if (Reveal <= 0.01f)
            continue;
        const float Bob = 6.f * FMath::Sin(L.Time * 2.2f + float(I) * 1.9f);
        const float Sway = 5.f * FMath::Sin(L.Time * 1.3f + float(I) * 2.7f);
        const FVector BaseXY = L.Origin + FVector(FMath::Cos(WS.Ang), FMath::Sin(WS.Ang), 0.f) * Dist;
        const FVector Pos = BaseXY + WDir * Sway + UpAxis * (WS.BaseZ + Bob);
        const float WA = L.Alpha * Reveal * (0.86f + 0.14f * FMath::Sin(L.Time * 3.1f + float(I)));

        // Soft crimson pool reflection on the ground right under each floating wisp.
        Out.Glow.Disc(BaseXY + WDir * Sway + UpAxis * 0.8f,
                      WDir * (WS.Scale * 4.5f), FVector::ForwardVector * (WS.Scale * 3.0f),
                      DomainCrimson.CopyWithNewOpacity(0.26f * WA), Color::Transparent, 8);
        // Soft warm ember lantern core glow behind the ghost wisp.
        Out.Glow.Disc(Pos + UpAxis * (WS.Scale * 0.2f),
                      WDir * (WS.Scale * 1.45f), UpAxis * (WS.Scale * 1.85f),
                      DomainHotEmber.CopyWithNewOpacity(0.68f * WA), DomainWispRed.CopyWithNewOpacity(0.f), 8);
        GhostWisp(InkTarget, Out.Glow, Pos, WDir, UpAxis, -UpAxis * 0.55f,
                  WS.Scale, L.Time * 4.8f + float(I) * 2.3f, WispCrimsonFlame, WA, Mobile, false);
    }
}

void FGhostTamerPaint::DrawDomain(FSurface& Ground, FSurface& Glow, const TArray<FVector>& Centers,
                                  const FVector Corners[6], const FBattle& G, const FGhostDomain& Domain,
                                  int32 NowMs, bool Mobile, FSurface* AirInk, FSurface* DomainMesh,
                                  FVector Right)
{
    FGhostDomainSurfaces Out{Ground, Glow, AirInk, DomainMesh};
    DrawDomainGround(Out, Centers, Corners, G, Domain, NowMs, Mobile);
    DrawDomainAir(Out, Centers, Corners, G, Domain, NowMs, Mobile, Right);
}
}
