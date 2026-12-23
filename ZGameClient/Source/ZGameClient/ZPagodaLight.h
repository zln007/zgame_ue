#pragma once

#include "ZBoardSurface.h"
#include "ZPagodaSummon.h"

namespace ZGame
{
inline FLinearColor PagodaTint(bool Advanced)
{
    return Advanced ? FLinearColor(.73f, .032f, 1.f) : FLinearColor(.43f, .075f, 1.f);
}

// Blade contact on the 256px plates, shared by the ripples, shaft and unit.
inline float PagodaWaterline(bool Advanced) { return Advanced ? 173.f : 171.f; }

inline FVector PagodaPool(FVector Head, FVector Up, float Size, bool Mirror, bool Advanced)
{
    return Head + (FVector::RightVector * ((Mirror ? 1 : -1) * (Advanced ? 6.f : 3.5f)) -
                   Up * PagodaWaterline(Advanced)) * (Size / 256.);
}

struct FPagodaExit
{
    FVector Surface, Threshold;
    float Pixel;

    static FPagodaExit At(FVector Head, FVector Up, float Size, bool Mirror, bool Advanced)
    {
        const float Unit = Size / 256.f;
        const auto Pool = PagodaPool(Head, Up, Size, Mirror, Advanced);
        return {Pool, Pool - Up * ((247 - PagodaWaterline(Advanced)) * Unit) -
                FVector::ForwardVector * (38 * Unit), Unit};
    }

    FVector Foot(FVector Up, FVector Destination, float Progress, float Descent) const
    {
        const FVector Step = FMath::Lerp(Surface, Threshold, Descent) +
            Up * (24 * Pixel * FMath::Sin(PI * Descent));
        return FMath::Lerp(Step, Destination, Progress);
    }
};

// The blade's inlay and cutting edge share one moving highlight. Both stop at the guard.
inline void DrawYomiBladeLight(FSurface& Light, FVector Pool, FVector Guard, FVector X, FVector Y,
                               float Cycle, float Alpha, bool Mobile)
{
    const FLinearColor Violet(.52f, .025f, 1.f), White(.93f, .58f, 1.f);
    const float Pulse = .5f - .5f * FMath::Cos(2 * PI * Cycle);
    const int32 Steps = Mobile ? 8 : 16;
    for (int32 J = 0; J <= Steps; ++J)
    {
        const float T = float(J) / Steps;
        const FVector Mid = FMath::Lerp(Pool, Guard, T);
        const FVector Edge = Mid + X * 3.6;
        const float Shine = FMath::Pow(.5f + .5f * FMath::Cos(2.f * PI * (T - Cycle * 2)), 6.f);
        const float Power = Alpha * (.55f + .22f * Pulse + .23f * Shine) * FMath::SmoothStep(0.f, .1f, T)
                            * (1.f - FMath::SmoothStep(.91f, 1.f, T));
        const int32 I = Light.Add(Mid - X * 13, Violet.CopyWithNewOpacity(0));
        Light.Add(Mid - X * 2, Violet.CopyWithNewOpacity(.42f * Power));
        Light.Add(Edge, White.CopyWithNewOpacity(.60f * Power));
        Light.Add(Edge + X * 2, Violet.CopyWithNewOpacity(.43f * Power));
        Light.Add(Edge + X * 12, Violet.CopyWithNewOpacity(0));
        if (J)
            for (int32 K = I; K < I + 4; ++K)
            {
                Light.Face(K - 5, K - 4, K);
                Light.Face(K, K - 4, K + 1);
            }
    }
    const float Travel = FMath::Frac(2 * Cycle);
    const FVector Spark = FMath::Lerp(Pool, Guard, Travel) + X * 3.6;
    const float Flash = Alpha * FMath::Square(FMath::Sin(PI * Travel));
    Light.Disc(Spark, X * 9, Y * 1.3, White.CopyWithNewOpacity(Flash * .75f), White.CopyWithNewOpacity(0), 6);
}

// A single shaft grows from the water. Its lower edge lifts away and the last motes drift upward.
inline void DrawPagodaColumn(FSurface& Light, FVector Pool, FVector X, FVector Y, bool Advanced,
                             float Alpha, int32 AgeMs, bool Mobile)
{
    if (AgeMs < 0 || AgeMs >= FPagodaSummon::DurationMs || Alpha <= 0.f)
        return;
    const auto Phase = FPagodaSummon::Sample(AgeMs);
    const float Ms = float(AgeMs);
    const float Height = (Advanced ? 165.f : 146.f) * FMath::SmoothStep(32.f, 202.f, Ms);
    const float Power = Alpha * Phase.Beam * (Advanced ? 1.f : .83f);
    const float Width = (Advanced ? 28.f : 24.f) * (1 - .50f * Phase.Dissolve);
    const FLinearColor Purple(.39f, .009f, 1), Lilac(.74f, .19f, 1), Pearl(1, .78f, 1);
    const auto Clear = Purple.CopyWithNewOpacity(0);
    const float Flash = FMath::SmoothStep(0.f, 108.f, Ms) * (1 - FMath::SmoothStep(144.f, 475.f, Ms));
    Light.Disc(Pool, X * (42 + 10 * Flash), Y * 15, Lilac.CopyWithNewOpacity(.73f * Flash * Alpha), Clear, 18);
    Light.Disc(Pool, X * 38, Y * 4, Pearl.CopyWithNewOpacity(.91f * Flash * Alpha), Clear, 16);
    if (Power > 0)
    {
        // Edge falloff is encoded across the shaft. Open its core as the helmet rises.
        const int32 Steps = Mobile ? 7 : 14;
        const float Open = FMath::SmoothStep(130.f, 268.f, Ms);
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float T = float(J) / Steps;
            const float Edge = FMath::Lerp(.7f * Phase.Dissolve, 1.f, T);
            const FVector P = Pool + Y * (Height * Edge);
            const float Fade = Power * (1 - FMath::SmoothStep(.59f, 1.f, T)) *
                               FMath::Lerp(1.f, FMath::SmoothStep(0.f, .27f, T), Phase.Dissolve);
            const FVector W = X * (Width * (1.02f - .27f * T + .045f * FMath::Sin(T * 11 - Ms * .013f)));
            const int32 I = Light.Add(P - W * 1.52, Clear);
            Light.Add(P - W * .79, Purple.CopyWithNewOpacity((.37f - .16f * Open) * Fade));
            Light.Add(P - W * .58, Lilac.CopyWithNewOpacity((.53f - .27f * Open) * Fade));
            Light.Add(P - W * .35, Purple.CopyWithNewOpacity((.53f - .46f * Open) * Fade));
            Light.Add(P, FMath::Lerp(Pearl, Purple, Open).CopyWithNewOpacity((.86f - .83f * Open) * Fade));
            Light.Add(P + W * .35, Purple.CopyWithNewOpacity((.53f - .46f * Open) * Fade));
            Light.Add(P + W * .58, Lilac.CopyWithNewOpacity((.53f - .27f * Open) * Fade));
            Light.Add(P + W * .79, Purple.CopyWithNewOpacity((.37f - .16f * Open) * Fade));
            Light.Add(P + W * 1.52, Clear);
            if (J)
                for (int32 K = I; K < I + 8; ++K)
                {
                    Light.Face(K - 9, K - 8, K);
                    Light.Face(K, K - 8, K + 1);
                }
        }
    }
    for (int32 I = 0; I < (Mobile ? 7 : 15); ++I)
    {
        const float Seed = FMath::Frac((I + 1) * .618034f);
        const float Life = FMath::Clamp((Ms - 56 - 292 * Seed) / (392 + 190 * Seed), 0.f, 1.f);
        if (Life <= 0 || Life >= 1)
            continue;
        const float Opacity = Alpha * FMath::Square(FMath::Sin(PI * Life));
        const float Lateral = (I % 2 ? -1 : 1) * (7 + 15 * Seed + Life * (10 + 9 * Seed));
        const FVector Point = Pool + X * Lateral + Y * ((90 + 56 * FMath::Frac(I * .381f)) * Life);
        const float Stretch = 2.f + 14.f * (1.f - Life) * Phase.Beam;
        Light.Disc(Point, X * 1.6, Y * Stretch, Pearl.CopyWithNewOpacity(.78f * Opacity), Clear, 6);
        if (!Mobile)
            Light.Disc(Point, X * 5, Y * (Stretch + 5), Purple.CopyWithNewOpacity(.26f * Opacity), Clear, 7);
    }
}

// Both shrine textures use the same 256px canvas but the new sword is wider and leans farther left.
inline void DrawPagodaLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                            int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Fire = PagodaTint(Advanced), Pearl(.90f, .59f, 1.f);
    const auto Glow = [&](FVector Point, float W, float H, FLinearColor Hue, float Power)
    {
        Light.Disc(Point, X * W, Y * H, Hue.CopyWithNewOpacity(Alpha * Power),
                   Hue.CopyWithNewOpacity(0), Mobile ? 7 : 10);
    };
    const float Cycle = FMath::Frac(FMath::Frac(Time * .25f) + FMath::Frac(Cell * .381966f));
    const float Phase = 2 * PI * Cycle;
    const float Breath = .5f - .5f * FMath::Cos(Phase);
    const float Spawn = FMath::Clamp(float(ArrivalMs) / FPagodaSummon::DurationMs, 0.f, 1.f);
    const float Burst = FMath::SmoothStep(0.f, .18f, Spawn) * (1.f - FMath::SmoothStep(.24f, 1.f, Spawn));
    const FVector Pool = PagodaPool(Head, Up, Size, Mirror, Advanced);
    const FVector Guard = Advanced ? At(135.5f, 120) : At(135, 119);
    Glow(Pool, 49, 14, Fire, .085f + .12f * Breath + .20f * Burst);
    Glow(At(Advanced ? 125 : 121, 202), 45, 28, Fire, .029f + .043f * Breath + .11f * Burst);

    // Ripples travel out to the inner lip. Fade both ends to keep the cycle seamless.
    const auto Ripple = [&](float Life, float Power)
    {
        const float Radius = 6 + 30 * Life;
        const float Fade = Alpha * Power * FMath::Square(FMath::Sin(PI * Life));
        const int32 Steps = Mobile ? 14 : 26;
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float A = J * (2.f * PI / Steps);
            const FVector R = X * FMath::Cos(A) + Y * (.17 * FMath::Sin(A));
            const auto Hue = FMath::Lerp(Fire, Pearl, .48f + .44f * FMath::Cos(2 * A + Phase));
            const int32 Index = Light.Add(Pool + R * (Radius - 3.5f), Fire.CopyWithNewOpacity(0));
            Light.Add(Pool + R * Radius, Hue.CopyWithNewOpacity(Fade));
            if (J)
            {
                Light.Face(Index - 2, Index - 1, Index);
                Light.Face(Index, Index - 1, Index + 1);
            }
        }
    };
    Ripple(FMath::Frac(Cycle * 3), .41f);
    if (Burst > 0)
    {
        // A quick inward pull before the light breaks the surface.
        const float Pull = FMath::Min(1.f, float(ArrivalMs) / 140.f);
        Ripple(1 - Pull, .82f);
        Ripple(Spawn, .72f);
    }
    DrawPagodaColumn(Light, Pool, X, Y, Advanced, Alpha, ArrivalMs, Mobile);
    if (Advanced)
        DrawYomiBladeLight(Light, Pool, Guard, X, Y, Cycle, Alpha, Mobile);

    // A tapered stream of soul fire spirals from the tip to the guard.
    const int32 Steps = Mobile ? 12 : 24;
    for (int32 J = 0; J <= Steps; ++J)
    {
        const float F = float(J) / Steps;
        const float A = 3.4f * PI * F - 2 * Phase;
        const float Falloff = FMath::Sin(PI * F);
        const FVector P = FMath::Lerp(Pool, Guard, F) + X * ((13 + 4 * Burst) * Falloff * FMath::Sin(A));
        const FVector W = X * ((4.4f + 2.f * Burst) * Falloff);
        const float Opacity = (.31f + .33f * Burst) * Falloff * (.73f + .27f * FMath::Cos(A));
        const int32 I = Light.Add(P - W, Fire.CopyWithNewOpacity(0));
        Light.Add(P, FMath::Lerp(Pearl, Fire, F).CopyWithNewOpacity(Alpha * Opacity));
        Light.Add(P + W, Fire.CopyWithNewOpacity(0));
        if (J)
            for (int32 K : {I, I + 1})
            {
                Light.Face(K - 3, K - 2, K + 1);
                Light.Face(K - 3, K + 1, K);
            }
    }
    const float Sweep = FMath::Frac(2 * Cycle);
    const FVector Edge = FMath::Lerp(Pool, Guard, Sweep);
    Glow(Edge, 8, 15, Pearl, .28f * FMath::Square(FMath::Sin(PI * Sweep)));
    if (Burst > 0)
        Glow(FMath::Lerp(Pool, Guard, Spawn), 9, 25, Pearl, .22f * Burst);

    for (const int32 Side : {-1, 1})
    {
        const float Wave = 5 * Phase + Side * 1.3f;
        const float Flicker = .5f + .32f * FMath::Sin(Wave) + .18f * FMath::Cos(2 * Wave);
        const FVector Lamp = Advanced ? At(125 + Side * 62, 197) : At(120.5f + Side * 58, 199);
        Glow(Lamp, 16, 17, Fire, .10f + .19f * Flicker + .20f * Burst);
        Glow(Lamp + Y * (4 * Flicker), 3.3f, 5 + 4 * Flicker, Pearl, .22f + .21f * Flicker);

        // A handful of motes detach from the pool; stay inside the open space between the posts.
        for (int32 J = 0; J < (Mobile ? 1 : 3); ++J)
        {
            const float Life = FMath::Frac(2 * Cycle + .333333f * J + Side * .11f + 1.f);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const FVector P = Pool + X * (7 + Side * (16 + 5 * J + 5 * FMath::Sin(Wave * .2f + J + 4 * Life)))
                                  + Y * (Life * (55 + J * 7));
            Glow(P, 1.7f, 3.3f, Pearl, .56f * Fade);
            if (!Mobile)
                Glow(P, 5, 7, Fire, .19f * Fade);
        }
        if (Advanced)
        {
            const FVector Eye = At(127.5f + Side * 8, 60.5f);
            Glow(Eye, 9, 4.5f, FLinearColor(1, .006f, .017f), .07f + .48f * Breath * Breath + .36f * Burst);
        }
    }
    if (Advanced)
    {
        const float F = FMath::Clamp((Cycle - .31f) / .31f, 0.f, 1.f);
        const float Shine = FMath::Square(FMath::Sin(PI * F));
        const float A = (F - .5f) * 3.2f;
        const FVector P = At(127.5f + 17.5f * FMath::Sin(A), 27 + 18 * FMath::Cos(A));
        const FLinearColor Gold(1, .61f, .14f);
        Glow(P, 10, 10, Gold, .44f * Shine);
        Glow(P, 14, 1.5f, FLinearColor::White, .69f * Shine);
        Glow(P, 1.5f, 8, Gold, .62f * Shine);
        Glow(At(127.5f, 45), 19, 7, Gold, .38f * Burst);
    }
}
}
