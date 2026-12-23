#pragma once

#include "ZBoardSurface.h"
#include "ZGraveExit.h"

namespace ZGame
{
// The two graves share a 256px plate. Keep the haze in front of the soil, below the hand and stitches.
inline void DrawOssuaryMist(FSurface& Light, FSurface& Mist, const FAtlasRect& Smoke,
                            FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                            int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const float Seed = Cell * .381966f;
    const float Cycle = Time / 4.8f + Seed;
    const float Breath = .5f + .5f * FMath::Sin(2 * PI * Cycle);
    const auto Lip = FGraveExit::OssuaryLip(Advanced);
    const FLinearColor Sickly(.44f, 1.f, .045f), Pale(.78f, 1.f, .38f);
    const auto Glow = [&](FVector P, float W, float H, float Power)
    {
        Light.Disc(P, X * W, Y * H, Sickly.CopyWithNewOpacity(Alpha * Power),
                   Sickly.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const auto Cloud = [&](float U, float V, float W, float H, float Opacity, bool Flip)
    {
        Mist.Plate(At(U, V + H * .5f), X * W, Y * H, Smoke,
                   FLinearColor(.62f, .80f, .43f, Alpha * Opacity), Flip,
                   FLinearColor(.15f, .38f, .095f, Alpha * Opacity * .75f));
    };

    // Low banks roll outwards in staggered waves. Each fades out before wrapping back to the centre.
    const int32 Banks = Mobile ? 2 : 3;
    for (int32 Side : {-1, 1})
    {
        for (int32 J = 0; J < Banks; ++J)
        {
            const float T = FMath::Frac(Cycle + float(J) / Banks + (Side > 0 ? .21f : 0.f));
            const float Curl = FMath::Sin(T * 2 * PI);
            const float Height = (Advanced ? 43 : 35) + 6 * Curl;
            const float Lift = 6 * FMath::Sin(4 * PI * T + Side);
            Cloud(128 + Side * (19 + 52 * T), 219 - 9 * T + Lift, 74 + 26 * T, Height,
                  (Advanced ? .32f : .27f) * FMath::Square(FMath::Sin(PI * T)), Side < 0);
        }
    }
    Glow(At(Lip.X, Lip.Y - 7), Advanced ? 39 : 31, 25, .06f + .09f * Breath);
    Glow(Advanced ? At(102, 236) : At(114, 233), 16, 8, .12f + .20f * Breath);
    if (Advanced)
        Glow(At(163, 238), 16, 8, .12f + .18f * (1.f - Breath));

    // The shared arrival clock only runs for a soldier actually born at this camp.
    const float Age = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    if (Age > 0.f && Age < 1.f)
    {
        const float Release = 1.f - FMath::Square(1.f - Age);
        const float Pulse = FMath::SmoothStep(0.f, .16f, Age) * (1.f - FMath::SmoothStep(.22f, 1.f, Age));
        Glow(At(Lip.X, Lip.Y - 7 - 20 * Release), 32 + 25 * Release, 26 + 15 * Release, Pulse * .24f);
        for (int32 Side : {-1, 1})
        {
            // Spread along the rim first, then peel away from the bandaged hand as the fog rises.
            const float U = Lip.X + Side * (20 + 46 * Release);
            const float Lift = (Advanced ? 68.f : 56.f) + Side * 9;
            Cloud(U, Lip.Y - 7 - Lift * Age, 42 + 34 * Release, 26 + 44 * Release, .46f * Pulse, Side < 0);
            Cloud(128 + Side * (22 + 56 * Release), 225 - 8 * Release, 58 + 22 * Release, 32,
                  .40f * Pulse, Side > 0);
        }
    }

    // A few spores lift from the haze. During a spawn a second fan rises directly out of the coffin.
    const int32 IdleCount = (Advanced ? 5 : 3) - (Mobile ? 1 : 0);
    const int32 BurstCount = Age > 0.f && Age < 1.f ? (Mobile ? 5 : 8) : 0;
    for (int32 J = 0; J < IdleCount + BurstCount; ++J)
    {
        const bool Burst = J >= IdleCount;
        const float Phase = Cell * 2.39996f + J * 2.4f;
        const float T = Burst ? Age : FMath::Frac(2 * Cycle + float(J) / IdleCount);
        const float Fade = FMath::Square(FMath::Sin(PI * T));
        const float Spread = FMath::Sin(Phase) * (Burst ? 88 * T : 64);
        const float Rise = Burst ? (85 + 36 * FMath::Cos(Phase)) * (1 - FMath::Square(1 - T)) : 60 * T;
        const FVector P = At(Lip.X + Spread + 7 * FMath::Sin(Phase + 6 * T), (Burst ? Lip.Y - 6 : 225) - Rise);
        const float R = (Burst ? 3.6f : 2.6f) * Fade;
        Light.Disc(P, X * R, Y * (R * (Burst ? 1.65 : 1.1)), Pale.CopyWithNewOpacity(.95f * Alpha * Fade),
                   Sickly.CopyWithNewOpacity(0), 5);
        if (!Mobile)
            Glow(P, 8, 8, .19f * Fade);
    }
}
}
