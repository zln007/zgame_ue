#pragma once

#include "ZBoardSurface.h"
#include "ZCampGate.h"

namespace ZGame
{
inline FLinearColor GraveyardTint(bool Advanced)
{
    return Advanced ? FLinearColor(.60f, .048f, 1.f) : FLinearColor(.008f, 1.f, .74f);
}

// Keep the soul trail on the same threshold as the ghost. The statue and braziers
// have independent anchors in each 256px plate.
inline void DrawGraveyardLight(FSurface& Light, FSurface& Mist, const FAtlasRect& Smoke,
                               FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                               int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Fire = GraveyardTint(Advanced), Core = FMath::Lerp(Fire, FLinearColor::White, .64f);
    const float Cycle = FMath::Frac(Time * .25f + Cell * .381966f);
    const float Phase = Cycle * 2 * PI;
    const float Breath = .5f + .5f * FMath::Sin(2 * Phase);
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Surge = FMath::SmoothStep(0.f, .16f, T) * (1.f - FMath::SmoothStep(.24f, 1.f, T));
    const auto Glow = [&](FVector P, float W, float H, float Power)
    {
        Light.Disc(P, X * W, Y * H, Fire.CopyWithNewOpacity(Alpha * Power),
                   Fire.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const auto Fog = [&](float U, float V, float W, float H, float Opacity, bool Flip)
    {
        Mist.Plate(At(U, V + H * .5f), X * W, Y * H, Smoke, Core.CopyWithNewOpacity(Alpha * Opacity),
                   Flip, Fire.CopyWithNewOpacity(Alpha * Opacity * .5f));
    };

    // A travelling bend runs up each flame. Roots stay fixed to the hands and braziers.
    const auto Flame = [&](FVector Root, float Radius, float Height, float A)
    {
        const float Pulse = .5f + .5f * FMath::Sin(A);
        Height *= .86f + .23f * Pulse + .14f * Surge;
        Glow(Root + Y * (Height * .34f), Radius * 2.3f, Radius * 2.2f, .09f + .2f * Pulse + .16f * Surge);
        const int32 Steps = Mobile ? 5 : 8;
        const auto Edge = Fire.CopyWithNewOpacity(0);
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float F = float(J) / Steps;
            const float Curl = F * FMath::Sin(2 * A - 7 * F) + .28f * FMath::Sin(A - 10 * F);
            const FVector P = Root + Y * (Height * F) + X * (Radius * Curl);
            const FVector W = X * (Radius * FMath::Sin(PI * FMath::Sqrt(F)));
            const int32 I = Light.Add(P - W, Edge);
            Light.Add(P, FMath::Lerp(Core, Fire, F).CopyWithNewOpacity(Alpha * (.72f - .35f * F)));
            Light.Add(P + W, Edge);
            if (J)
                for (int32 K : {I, I + 1})
                {
                    Light.Face(K - 3, K - 2, K + 1);
                    Light.Face(K - 3, K + 1, K);
                }
        }
    };
    const auto Arch = FCampGate::Arch(2003, Advanced);
    Flame(Advanced ? At(128, 121) : At(130, 107), 13, 40, Phase * 3);
    Glow(At(Arch.X, Arch.Floor - 13), 27, 34, .06f + .12f * Breath);
    for (int32 Side : {-1, 1})
    {
        Glow(Advanced ? At(128 + Side * 8, 67) : At(130.5f + Side * 8.5f, 51),
             8, 5, .07f + .22f * Breath + .33f * Surge);
        if (Advanced)
            Flame(At(129 + Side * 63, 51), 11, 31, Phase * 4 + Side * 1.2f);

        // The banks of mist part at the gate. Little souls drift upwards from behind the railings.
        const float A = Phase + Side * 1.7f;
        Fog(128 + Side * (51 + 14 * FMath::Sin(A)), 213 + 4 * FMath::Cos(2 * A), 91, 31,
            .19f + .08f * FMath::Cos(A), Side < 0);
        const int32 Count = Mobile ? 1 : 2;
        for (int32 J = 0; J < Count; ++J)
        {
            const float Life = FMath::Frac(2 * Cycle + .16f * Side + .5f * J + 1.f);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const FVector P = At(128 + Side * (47 + 24 * J + 9 * FMath::Sin(A + Life * 6)), 222 - 65 * Life);
            Glow(P, 10, 11, .38f * Fade);
            Light.Disc(P, X * 3, Y * 5, Core.CopyWithNewOpacity(Alpha * Fade), Fire.CopyWithNewOpacity(0), 6);
        }
        if (Surge > 0)
        {
            // Sweep two wisps from the arch to the open gate, leaving the new unit visible.
            const float Out = 1.f - FMath::Square(1.f - T);
            Glow(At(Arch.X + Side * 14, Arch.Floor - 26 + 24 * Out), 24, 36, .33f * Surge);
            Fog(Arch.X + Side * (12 + 61 * Out), 213 - 36 * T, 43 + 38 * Out, 49, .42f * Surge, Side > 0);
            Flame(At(Arch.X + Side * (15 + 48 * Out), 223 - 32 * T), 12 * Surge, 47 * Surge, A + 6 * T);
        }
    }
}
}
