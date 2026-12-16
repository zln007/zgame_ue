#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Anchors on the 256px spire_lv2 plate. The plate axes include the camera tilt and upgrade bounce.
inline void DrawObservatoryLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                                 int32 Cell, float Time, float Alpha, int32 AgeMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const FLinearColor Azure(.035f, .43f, 1.f), Ice(.56f, .96f, 1.f), Gold(1.f, .66f, .12f);
    const auto Glow = [&](FVector P, double R, FLinearColor Tint, float Power)
    {
        if (Power <= 0.f)
            return;
        Light.Disc(P, X * R, Y * R, Tint.CopyWithNewOpacity(Alpha * Power),
                   Tint.CopyWithNewOpacity(0), Mobile ? 8 : 14);
    };
    const auto Star = [&](FVector P, double R, FLinearColor Tint, float Power)
    {
        if (Power <= 0.f)
            return;
        const FVector A = X * R, B = Y * R;
        const auto C = Tint.CopyWithNewOpacity(Alpha * Power);
        Light.Quad(P + A, P + B * .12, P - A, P - B * .12, C, C);
        Light.Quad(P + B * 1.15, P + A * .12, P - B * 1.15, P - A * .12, C, C);
    };

    // Follow the tilted brass ellipse, dimming the comet on the far side of the jewel.
    const float Angle = 2 * PI * FMath::Frac(Time / 3.6f + Cell * .381966f);
    const float Breath = .5f - .5f * FMath::Cos(Angle);
    const FVector Core = At(127.5, 41);
    Glow(Core, 21 + 7 * Breath, Azure, .12f + .39f * Breath);
    Star(Core, 8 + 12 * Breath, Ice, .18f + .61f * Breath);
    const int32 Trail = Mobile ? 3 : 7;
    for (int32 I = 0; I <= Trail; ++I)
    {
        const float T = float(I) / (Trail + 1), A = Angle - T * .82f;
        const float C = FMath::Cos(A), S = FMath::Sin(A);
        const FVector P = At(127 + 40 * C + 3 * S, 42.5 - 13 * C + 10 * S);
        const float Near = .25f + .75f * FMath::SmoothStep(-.65f, .35f, S);
        Glow(P, I ? 6 - 3 * T : 12, Gold, Near * (I ? .53f * (1 - T) : .88f));
        if (!I)
            Star(P, 6 + 5 * Near, FLinearColor(1, .96f, .65f), Near);
    }

    // Only a successful arrival sends a pulse from the crown down the window to the door crest.
    if (AgeMs < 0 || AgeMs >= FMarchPose::SpawnDurationMs)
        return;
    const auto Pulse = [AgeMs](float Start, float Peak, float End)
    {
        return FMath::SmoothStep(Start, Peak, float(AgeMs)) * (1 - FMath::SmoothStep(Peak, End, float(AgeMs)));
    };
    const float Flash = Pulse(0, 90, 248);
    Glow(Core, 25, Ice, .56f * Flash);
    Star(Core, 32 * Flash, Ice, Flash);
    const float Sweep = Pulse(75, 235, 390);
    const float T = FMath::SmoothStep(75.f, 388.f, float(AgeMs));
    const FVector Ray = At(127 - 13 * T, 62 + 104 * T);
    Glow(Ray, 18, Azure, .72f * Sweep);
    Star(Ray, 13, Ice, Sweep);
    for (int32 Side : {-1, 1})
    {
        const FVector Gem = At(127 + Side * 59, 90);
        Glow(Gem, 12, Azure, .64f * Sweep);
        Star(Gem, 8 * Sweep, Ice, .9f * Sweep);
    }
    const float Crest = Pulse(275, 387, FMarchPose::SpawnDurationMs);
    Glow(At(114, 166), 22, Gold, .66f * Crest);
    Star(At(114, 166), 22 * Crest, FLinearColor(1, .94f, .56f), Crest);
}
}
