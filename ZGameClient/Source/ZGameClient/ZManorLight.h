#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
inline FLinearColor ManorTint(bool Advanced)
{
    return Advanced ? FLinearColor(1.f, .010f, .075f) : FLinearColor(1.f, .038f, .018f);
}

// X and Y are the local wing axes. The wrist leads the stroke and the outer wing folds behind it.
inline void DrawManorBat(FSurface& Ink, FVector P, FVector X, FVector Y, float Phase, float Alpha)
{
    const FLinearColor Body(.009f, .003f, .025f, Alpha), Edge(.30f, .012f, .046f, Alpha);
    const float Lift = FMath::Sin(Phase);
    const float Tip = FMath::Sin(Phase - .9f);
    Ink.Quad(P + Y * .21, P + X * .14, P - Y * .37, P - X * .14, Body, Body);
    for (int32 Side : {-1, 1})
    {
        const FVector A = X * Side;
        const FVector Joint = P + A * .45 + Y * (.34 + .33 * Lift);
        const FVector End = P + A * (.99 - .22 * Tip * Tip) + Y * (.18 + .58 * Tip);
        const FVector Spur = P + A * .54 + Y * (-.24 + .30 * Lift);
        Ink.Quad(P, Joint, Spur, P + A * .23 + Y * (-.05 + .14 * Lift), Body, Body);
        Ink.Quad(Joint, End, (End + Spur) * .5 + Y * .14, Spur, Body, Body);
        Ink.Quad(Joint, End, End - Y * .025, Joint - Y * .105, Edge, Body);
    }
}

// Positions are measured on the two 256px facades, including the offset of the front door.
inline void DrawManorLight(FSurface& Light, FSurface& Ink, FVector Head, FVector Up, float Size,
                           bool Mirror, bool Advanced, int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const float Center = Advanced ? 124.f : 119.f;
    const auto At = [&](float U, float V) { return Head + X * (Center - 128.f + U) - Y * V; };
    const FLinearColor Ruby = ManorTint(Advanced), Gold(1.f, .44f, .09f), Hot(1.f, .78f, .48f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Color, float Power)
    {
        Light.Disc(P, X * W, Y * H, Color.CopyWithNewOpacity(Alpha * Power),
                   Color.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const auto Star = [&](FVector P, float R, float Power)
    {
        const FVector A = X * R, B = Y * R;
        const auto Spark = Hot.CopyWithNewOpacity(Alpha * Power);
        const auto Tail = Gold.CopyWithNewOpacity(Alpha * Power * .3f);
        Light.Quad(P + B, P + A * .21, P - B, P - A * .21, Spark, Tail);
        Light.Quad(P + B * .17, P + A * .74, P - B * .17, P - A * .74, Spark, Tail);
    };

    // Four seconds on the battle clock. A smaller second beat follows the first.
    const float Cycle = FMath::Frac(Time * .25f + Cell * .381966f);
    const float Beat = FMath::Frac(Cycle * 2);
    const float Heart = 1.f - FMath::SmoothStep(0.f, .13f, FMath::Abs(Beat - .16f))
                      + .62f * (1.f - FMath::SmoothStep(0.f, .16f, FMath::Abs(Beat - .37f)));
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Flash = FMath::SmoothStep(0.f, .12f, T) * (1.f - FMath::SmoothStep(.16f, .62f, T));
    const FVector Jewel = At(0, Advanced ? 142 : 133);
    Glow(Jewel, 27, 29, Ruby, .16f + .58f * Heart + .43f * Flash);
    Glow(Jewel, 7, 11, Gold, .10f + .42f * Heart + .40f * Flash);
    Star(Jewel + Y * 2, 7 + 6 * Heart, .74f * Heart + .64f * Flash);
    Glow(At(0, 93), Advanced ? 38 : 22, Advanced ? 38 : 25, Ruby, .09f + .28f * Heart + .42f * Flash);
    for (int32 Side : {-1, 1})
    {
        const float A = Cycle * 2 * PI + Side * .8f;
        const float Wave = .5f + .5f * FMath::Sin(2 * A);
        Glow(At(Side * (Advanced ? 40 : 38), 181), 18, 21, Gold, .21f + .09f * FMath::Sin(5 * A) + .10f * Wave);
        Glow(At(Advanced ? Side * 81 : 4 + Side * 76, 193), 18, 34, Ruby, .06f + .23f * Wave);
        // Embers drift up the velvet panels and vanish before reaching the crest.
        for (int32 J = 0; J < (Mobile ? 1 : 2); ++J)
        {
            const float Life = FMath::Frac(Cycle * 2 + .5f * J + .16f * Side + 1.f);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const FVector P = At(Side * (51 + 7 * FMath::Sin(A + Life * 6)), 224 - 78 * Life);
            Glow(P, 8, 11, Ruby, .46f * Fade);
            Glow(P, 2.3f, 4, Hot, .9f * Fade);
        }
        if (Advanced)
        {
            // Trace the inner rim of the blood moon, following the tracery rather than covering it.
            const float Angle = Cycle * 2 * PI + Side * .5f * PI;
            const FVector Rim = At(26 * FMath::Cos(Angle), 93 + 26 * FMath::Sin(Angle));
            Glow(Rim, 14, 14, Ruby, .48f);
            Star(Rim, 5, .76f);
        }
    }
    if (Advanced)
    {
        // Light one crown stone at a time.
        for (int32 I = -2; I <= 2; ++I)
        {
            const float V = 1.f - FMath::SmoothStep(0.f, .083f, FMath::Abs(Cycle - .5f - I * .083f));
            if (V > 0.f)
            {
                const FVector P = At(I * (FMath::Abs(I) == 1 ? 31 : 25), 14 + 8 * FMath::Abs(I));
                Glow(P, 13, 13, Gold, .62f * V);
                Star(P, 11, V);
            }
        }
    }

    if (T <= 0.f || T >= 1.f)
        return;

    // A live arrival lights the seam, then releases a staggered flock on either side of the soldier.
    const float Open = FMath::SmoothStep(0.f, .24f, T) * (1.f - FMath::SmoothStep(.32f, 1.f, T));
    Glow(At(0, 202), 35, 44, Ruby, .66f * Open);
    Glow(At(0, 201), 2 + 4 * Open, 37, Hot, .64f * Open);
    Glow(At(0, 233), 47, 13, Ruby, .72f * Open);
    // Split into a low outer pair, a high inner pair and two late stragglers for the count.
    static constexpr struct { float Across, Rise, Delay, Radius; } Flight[] = {
        {-78, 56, 0, 19}, {80, 72, .035f, 18}, {48, 138, .073f, 15},
        {-53, 148, .11f, 16}, {-38, 76, .18f, 13}, {39, 58, .22f, 13}};
    const int32 Count = (Advanced ? UE_ARRAY_COUNT(Flight) : 4) - (Mobile ? 2 : 0);
    for (int32 I = 0; I < Count; ++I)
    {
        const auto& Path = Flight[I];
        const float Life = (T - Path.Delay) / .77f;
        if (Life <= 0.f || Life >= 1.f)
            continue;
        const float Fade = FMath::SmoothStep(0.f, .14f, Life) * (1.f - FMath::SmoothStep(.68f, 1.f, Life));
        const float Out = 1.f - FMath::Square(1.f - Life);
        const float Bank = FMath::Sign(Path.Across) * (.48f - .34f * Life);
        const float Radius = Path.Radius * (.6f + .4f * Out);
        const FVector P = At(Path.Across * (.1f + .9f * Out), 210 - Path.Rise * Life - 17 * Out);
        Glow(P, Radius * 1.42f, Radius, Ruby, .35f * Fade);
        DrawManorBat(Ink, P, (X + Y * Bank) * Radius, (Y - X * Bank) * Radius,
                     Life * 4 * PI + I * 1.7f, Alpha * Fade);
    }
}
}
