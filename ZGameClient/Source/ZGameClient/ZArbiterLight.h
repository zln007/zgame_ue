#pragma once

#include "ZBoardSurface.h"
#include "ZCourtyard.h"
#include "ZMarch.h"

namespace ZGame
{
inline FLinearColor ArbiterTint() { return FLinearColor(.015f, 1.f, .64f); }

// The beam, pans and bowl share the mirrored 256 px facade, including its hit offset.
inline void DrawArbiterLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Reduced)
{
    if (Alpha <= 0 || Size <= 0) return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128) - Y * V; };
    const FLinearColor Mint = ArbiterTint(), Pearl(.66f, 1.f, .88f), Gold(1.f, .63f, .12f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Color, float Power)
    {
        if (Power < .002f) return;
        Light.Disc(P, X * W, Y * H, Color.CopyWithNewOpacity(Alpha * Power),
                   Color.CopyWithNewOpacity(0), Reduced ? 6 : 10);
    };
    const auto Star = [&](FVector P, float R, float Power)
    {
        Glow(P, R, R * .16f, FLinearColor::White, Power);
        Glow(P, R * .15f, R * 1.24f, FLinearColor::White, Power);
    };
    const float Cycle = FMath::Frac(Time * .25f + Cell * .381966f);
    const float Angle = Cycle * 2.f * PI;
    const float Breath = .50f - .32f * FMath::Cos(2 * Angle) + .12f * FMath::Sin(5 * Angle)
                         + .06f * FMath::Sin(9 * Angle);
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Flash = FMath::SmoothStep(.38f, .62f, T) * (1 - FMath::SmoothStep(.62f, 1.f, T));
    const FVector Fire = At(128, 157);
    Glow(Fire, 37, 39, Mint, .10f + .39f * Breath + .40f * Flash);
    Glow(At(128, 173), 52, 6, Pearl, .10f + .35f * Breath + .45f * Flash);
    Glow(At(128, 189), 16, 19, Mint, .07f + .48f * Breath + .42f * Flash);

    // Small curling wisps stay inside the open space between the gloves.
    for (int32 I = 0; I < (Reduced ? 3 : 6); ++I)
    {
        const float Life = FMath::Frac(Cycle * 3 + I * .381966f);
        const float Fade = FMath::Square(FMath::Sin(PI * Life));
        const float Drift = (I % 2 ? 1 : -1) * (14 + 5 * FMath::Sin(9 * Life + I) - 6 * Life);
        const FVector P = At(128 + Drift, 173 - (47 + I * 2) * Life);
        Glow(P, 2.6f, 6 - 3 * Life, Pearl, .92f * Fade);
        if (!Reduced) Glow(P, 6, 9, Mint, .42f * Fade);
    }

    for (bool Ruby : {true, false})
    {
        const auto Gem = ArbiterHearts[Ruby ? 0 : 1];
        const FVector Heart = At(Gem.X, Gem.Y);
        const FLinearColor Hue = Ruby ? FLinearColor(1, .018f, .055f) : FLinearColor(.01f, .51f, 1);
        const float Phase = FMath::Frac(Cycle + (Ruby ? 0.f : .5f));
        const float Pulse = FMath::Pow(.5f - .5f * FMath::Cos(2.f * PI * Phase), 4.f);
        Glow(Heart, 23, 21, Hue, .11f + .56f * Pulse + .30f * Flash);
        // A reflection travels outwards along the exposed gold, then catches the gem.
        const float U = FMath::Clamp((Phase - .12f) / .27f, 0.f, 1.f);
        const float Shine = FMath::Square(FMath::Sin(PI * U));
        const FVector Beam = Ruby ? At(78 - 43 * U, 72 + 11 * U - 14 * U * U)
                                  : At(179 + 37 * U, 54 - 6 * U - 9 * U * U);
        Glow(Beam, 10, 6, Gold, .82f * Shine);
        Star(Beam, 8, .93f * Shine);
        Star(Heart - X * 6 + Y * 6, 10, .98f * Pulse);

        // Only a successful summon draws the two streams into the soul fire.
        if (T <= 0 || T >= 1) continue;
        const FVector Bend = Ruby ? At(54, 177) : At(207, 174);
        const int32 Count = Reduced ? 5 : 10;
        for (int32 J = 0; J < Count; ++J)
        {
            const float Tail = float(J) / Count;
            const float V = FMath::Clamp((T - Tail * .30f) / .62f, 0.f, 1.f);
            if (V <= 0 || V >= 1) continue;
            const FVector P = Heart * FMath::Square(1 - V) + Bend * (2 * V * (1 - V)) + Fire * (V * V);
            const float Power = (1 - Tail) * FMath::Sin(PI * V);
            Glow(P, 11, 10, Hue, .86f * Power);
            if (!J) Star(P, 8, Power);
        }
    }
    if (Flash > 0) Star(At(128, 189), 15, Flash);
}
}
