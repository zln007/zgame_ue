#pragma once

#include "ZBoardSurface.h"
#include "ZCampGate.h"

namespace ZGame
{
inline FLinearColor GrimoireTint(bool Advanced)
{
    return Advanced ? FLinearColor(.64f, .065f, 1.f) : FLinearColor(.055f, 1.f, .24f);
}

// The doorway is left of the canvas centre. Use the same local axes as the moving facade.
inline void DrawGrimoireLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                              int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Hue, float Power)
    {
        Light.Disc(P, X * W, Y * H, Hue.CopyWithNewOpacity(Power * Alpha),
                   Hue.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const FLinearColor Fire = GrimoireTint(Advanced), Jade = GrimoireTint(false), Core(.71f, 1.f, .66f);
    const auto Spark = [&](FVector P, float Radius, float Power)
    {
        const FVector A = X * Radius, B = Y * (Radius * 2);
        Glow(P, Radius * 3, Radius * 4, Fire, .32f * Power);
        Light.Quad(P + B, P + A, P - B, P - A, Core.CopyWithNewOpacity(Alpha * Power),
                   Fire.CopyWithNewOpacity(Alpha * Power * .45f));
    };
    const auto Gate = FCampGate::Arch(2006, Advanced);
    // The skull, book fold and portal sit on three slightly different axes.
    const float SkullX = Advanced ? 120.f : 117.5f;
    const float BookX = Advanced ? 122.f : 121.f;
    const float Cycle = FMath::Frac(Time * .25f + FMath::Frac(Cell * .381966f));
    const float Phase = 2 * PI * Cycle;
    const float Breath = .5f - .5f * FMath::Cos(Phase);
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Wake = FMath::SmoothStep(0.f, .12f, T) * (1.f - FMath::SmoothStep(.16f, .52f, T));

    // A flickering heart in the fold of the book. Embers peel off the outer flame as they rise.
    const float Flicker = .5f + .32f * FMath::Sin(5 * Phase) + .18f * FMath::Sin(9 * Phase);
    Glow(At((Advanced ? 130 : 127) + 4 * FMath::Sin(3 * Phase), 49 - 7 * Flicker), 31, 33, Fire, .045f + .18f * Flicker);
    Glow(At(BookX, 80), 26 + 13 * Wake, 19, Jade, .12f + .19f * Breath + .28f * Wake);
    for (int32 Side : {-1, 1})
    {
        Glow(At(SkullX + Side * (Advanced ? 9.f : 8.5f), Advanced ? 127 : 128),
             8, 6, Jade, .10f + .38f * Breath + .36f * Wake);
        Glow(At(Advanced ? 118 + Side * 53 : 119 + Side * 55, 188), 11, 21, Jade, .055f + .15f * Breath);
        for (int32 J = 0; J < (Mobile ? 1 : 2); ++J)
        {
            const float Life = FMath::Frac(3 * Cycle + .5f * J + (Side > 0 ? .25f : 0.f));
            const float Heat = FMath::Square(FMath::Sin(PI * Life));
            const float Drift = 14 + 20 * Life + 5 * FMath::Sin(2 * Phase + Life * 7 + Side);
            const FVector P = At(BookX + Side * Drift, 78 - 64 * Life);
            Spark(P, 1.8f + .9f * Heat, .84f * Heat);
        }
        if (Advanced)
        {
            // Light climbs the two amethyst spires and disappears before their gold tips.
            const float L = FMath::Frac(2 * Cycle + (Side > 0 ? .18f : 0.f));
            const float Shine = FMath::Square(FMath::Sin(PI * L));
            const FVector P = At(125 + Side * (73 - 6 * L), 102 - 35 * L);
            Spark(P, 4, .88f * Shine);
        }
    }
    if (Advanced)
        Glow(At(SkullX, 109), 11, 12, Jade, .09f + .24f * Breath + .4f * Wake);
    Glow(At(Gate.X, Gate.Floor - 13), 29, 28, Fire, .055f + .13f * Breath);
    Glow(At(Gate.X, Gate.Floor), 32, 5, Jade, .11f + .16f * Breath);

    // A spark falls from the skull. Two opposing arcs spiral around the jewel inside the gate.
    if (T <= 0.f || T >= 1.f)
        return;
    const float Open = FMath::SmoothStep(.12f, .42f, T) * (1 - FMath::SmoothStep(.5f, 1.f, T));
    const float PortalY = Gate.Floor - 32;
    const FVector Portal = At(Gate.X, PortalY);
    const float Drop = FMath::SmoothStep(0.f, .32f, T);
    Spark(At(FMath::Lerp(SkullX, Gate.X, Drop), FMath::Lerp(144.f, PortalY, Drop)),
          3 + 3 * Drop, FMath::Max(Wake, Open));
    Glow(Portal, 34, 42, Fire, .22f * Open);
    const float Radius = FMath::SmoothStep(.1f, .4f, T);
    const int32 Steps = Mobile ? 7 : 12;
    for (int32 Side : {-1, 1})
    {
        const FVector Tip = Y * (Side * 20 * Radius);
        const FVector Edge = X * (Side * 12 * Radius);
        const auto Bright = Core.CopyWithNewOpacity(Alpha * Open * .86f);
        const auto Dim = Fire.CopyWithNewOpacity(Alpha * Open * .32f);
        Light.Quad(Portal + Tip, Portal + Edge, Portal + Edge * .76, Portal + Tip * .76, Bright, Dim);
        Light.Quad(Portal + Edge, Portal - Tip, Portal - Tip * .76, Portal + Edge * .76, Bright, Dim);
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float F = float(J) / Steps;
            const float Angle = PI * (1.8f * T - .86f * (1 - F));
            const FVector Radial = (X * FMath::Sin(Angle) + Y * (1.27f * FMath::Cos(Angle))) * Side;
            const FVector P = Portal + Radial * (22 * Radius);
            const FVector W = Radial * (2.4f * F);
            const float Power = F * Open;
            const int32 I = Light.Add(P - W, Core.CopyWithNewOpacity(Alpha * Power));
            Light.Add(P + W, Fire.CopyWithNewOpacity(Alpha * Power * .38f));
            if (J)
            {
                Light.Face(I - 2, I - 1, I);
                Light.Face(I, I - 1, I + 1);
            }
            if (J == Steps)
                Spark(P, 3, Power);
        }
    }
}
}
