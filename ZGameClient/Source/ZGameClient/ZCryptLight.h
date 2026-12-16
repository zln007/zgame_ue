#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Positions are in the two 256px cemetery plates. Head includes construction, hit and upgrade motion.
inline void DrawCryptLight(FSurface& Light, FSurface& Mist, const FAtlasRect& Smoke,
                           FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                           int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const float Seed = Cell * 2.39996f;
    const float Drift = Time * 1.37f + Seed;
    const float Flicker = .5f + .32f * FMath::Sin(7.1f * Time + Seed) + .18f * FMath::Sin(14.3f * Time - Seed);
    const float Age = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Surge = FMath::SmoothStep(0.f, .22f, Age) * (1.f - FMath::SmoothStep(.22f, 1.f, Age));
    const FLinearColor Mint(.035f, 1.f, .59f), Ice(.56f, 1.f, .89f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Tint, float Power)
    {
        Light.Disc(P, X * W, Y * H, Tint.CopyWithNewOpacity(Alpha * Power),
                   Tint.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };

    // Reuse the hit-smoke atlas. Two staggered banks leave the central path and the label clear.
    for (int32 Side : {-1, 1})
    {
        for (int32 J = 0; J < (Mobile ? 2 : 3); ++J)
        {
            const float Phase = Drift + J * 2.1f + Side * 1.1f;
            const float U = 128 + Side * (62 - J * 14) + 16 * FMath::Sin(Phase);
            const float V = 206 + 7 * J + 4 * FMath::Cos(Phase * 1.4f);
            const float W = 88 + 12 * J, H = 31 - J * 6 + 5 * FMath::Sin(Phase + 1.f);
            const float Fog = (.13f + .055f * FMath::Sin(Phase * 1.7f)) * (Advanced ? 1.15f : 1.f);
            Mist.Plate(At(U, V + H * .5f), X * W, Y * H, Smoke,
                       FLinearColor(.28f, .82f, .78f, Alpha * Fog), J == 1,
                       FLinearColor(.11f, .42f, .47f, Alpha * Fog * .65f));
        }
    }

    // A disturbance travels from the root to the tip. The translucent edges narrow around a hot core.
    const auto Flame = [&](FVector Root, float Height, float Radius, float Phase, float Power)
    {
        const int32 Steps = Mobile ? 5 : 8;
        const FLinearColor Edge = Mint.CopyWithNewOpacity(0);
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float T = float(J) / Steps;
            const float Bend = FMath::Sin(Phase - 6.3f * T) + .44f * FMath::Sin(Phase * 1.63f - 9.f * T);
            const FVector Center = Root + Y * (Height * T) + X * (Bend * Radius * .76f * T);
            const FVector Half = X * (Radius * FMath::Sin(PI * FMath::Sqrt(T)));
            const FLinearColor Hot = FMath::Lerp(Ice, Mint, T).CopyWithNewOpacity(Alpha * Power * (1 - T * .65f));
            const int32 I = Light.Add(Center - Half, Edge);
            Light.Add(Center, Hot);
            Light.Add(Center + Half, Edge);
            if (J > 0)
                for (int32 K : {I, I + 1})
                {
                    Light.Face(K - 3, K - 2, K + 1);
                    Light.Face(K - 3, K + 1, K);
                }
        }
    };
    const float Phase = 6.6f * Time + Seed;
    const float Height = (Advanced ? 51.f : 40.f) + 10 * (Flicker - .5f) + 10 * Surge;
    const FVector Mouth = At(115, Advanced ? 197 : 195);
    Glow(Mouth + Y * 10, Advanced ? 43 : 33, 31, Mint, .085f + .085f * Flicker + .14f * Surge);
    Flame(Mouth, Height, Advanced ? 14 : 10, Phase, .32f + .15f * Flicker + .24f * Surge);
    if (Advanced)
        Flame(Mouth + X * 9, Height * .68f, 7.f, Phase + 2.1f, .40f + .22f * Surge);

    // One wandering wisp over the left graves, joined by a second at level two.
    for (int32 J = 0; J < (Advanced ? 2 : 1); ++J)
    {
        const float A = Drift * 1.75f + J * 2.7f;
        const FVector P = At((J ? 199 : 51) + 9 * FMath::Sin(A), 191 + 7 * FMath::Sin(A * 1.53f) - 8 * Surge);
        const float Breath = .5f + .5f * FMath::Cos(Phase + J * 2.8f);
        Glow(P + Y * 5, 16, 18, Mint, .17f + .11f * Breath);
        Glow(P + Y * 4, 5, 6, Ice, .65f);
        Flame(P, 16 + 6 * Breath + 5 * Surge, 6, Phase + J * 2.5f, .75f);
    }
    for (int32 Side : {-1, 1})
    {
        const FVector Eye = Advanced ? At(112 + 8 * Side, 115) : At(113 + 5 * Side, 124);
        Glow(Eye, Advanced ? 8 : 6, 6, Advanced ? FLinearColor(1, .055, .012) : Mint,
             .12f + .11f * Flicker + .50f * Surge);
    }
    Glow(At(Advanced ? 181 : 180, 136), 15, 17, FLinearColor(1, .42, .06), .09f + .10f * (1 - Flicker));
}
}
