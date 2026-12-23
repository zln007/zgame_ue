#pragma once

#include "ZBoardSurface.h"
#include "ZCampGate.h"

namespace ZGame
{
// Coordinates are on the registered 256px plates. Use the same axes as the facade, including hit shake.
inline void DrawRoostLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                           int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Jade(.025f, 1.f, .78f), Ice(.62f, 1.f, 1.f), Amber(1.f, .46f, .055f);
    const auto Glow = [&](FVector Center, float W, float H, FLinearColor Hue, float Power)
    {
        Light.Disc(Center, X * W, Y * H, Hue.CopyWithNewOpacity(Alpha * Power),
                   Hue.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const auto Glint = [&](FVector P, float Radius, float Power)
    {
        const FVector A = X * Radius, B = Y * (Radius * 1.8f);
        Light.Quad(P + B, P + A, P - B, P - A, Ice.CopyWithNewOpacity(Alpha * Power),
                   Jade.CopyWithNewOpacity(Alpha * Power * .38f));
        if (!Mobile)
            Glow(P, Radius * 4, Radius * 4, Jade, .28f * Power);
    };

    // Stagger neighboring statues, using simulation time so pauses and replays agree.
    const float Cycle = Time / 3.2f + .381966f * Cell;
    const float Breath = .5f - .5f * FMath::Cos(2 * PI * Cycle);
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Wake = FMath::SmoothStep(0.f, .12f, T) * (1.f - FMath::SmoothStep(.20f, .74f, T));
    const auto Gate = FCampGate::Arch(2004, Advanced);
    // On both plates the lanterns are one pixel to the left of the door seam.
    for (int32 Side : {-1, 1})
    {
        const FVector Eye = Advanced ? At(127.5f + Side * 9.5f, 67) : At(125.5f + Side * 10.5f, 71);
        Glow(Eye, 10, 7, Jade, .045f + .39f * Breath + .23f * Wake);
        Glow(Eye, 5 + 2 * Wake, 2.5f, Ice, .10f + .35f * Breath + .25f * Wake);
        Glow(At(Gate.X - 1 + Side * 54, Advanced ? 193 : 190), 15, 18, Amber,
             .16f + .09f * FMath::Sin(6 * PI * Cycle + Side) + .08f * Breath);
        if (Advanced)
        {
            // Follow the curved turquoise inlay from the wing tip to the shoulder.
            const float L = FMath::Frac(Cycle);
            const float Strength = FMath::Square(FMath::Sin(PI * L));
            const FVector P = At(126 + L + Side * (81.5f + 1.5f * L - 20.5f * L * L), 100 - 56 * L);
            Glow(P, 9, 16, Jade, .42f * Strength);
            Glint(P, 3.6f, Strength);
        }
    }
    if (Advanced)
    {
        Glow(At(127, 32), 18, 26, Jade, .10f + .40f * Breath + .22f * Wake);
        Glow(At(127, 98), 12, 14, Jade, .10f + .32f * Breath + .25f * Wake);
        Glow(At(121, 142), 17, 19, Jade, .11f + .32f * (1 - Breath) + .25f * Wake);
    }

    // Only a live camp arrival opens the seal. Light runs down to the lintel, then unfurls
    // into two scalloped wings above the existing team ring, leaving the soldier visible.
    if (T <= 0 || T >= 1)
        return;
    const float Drop = FMath::SmoothStep(0.f, .36f, T);
    Glow(At(FMath::Lerp(Advanced ? 127.f : 125.f, Gate.X, Drop), FMath::Lerp(98.f, Gate.Crown, Drop)),
         9, 26, Ice, .58f * Wake);
    const float Open = 1.f - FMath::Cube(1.f - T);
    const float Pulse = FMath::SmoothStep(.05f, .32f, T) * (1 - FMath::SmoothStep(.40f, 1.f, T));
    const FVector Root = At(Gate.X, Gate.Floor - 37 - 10 * Open);
    Glow(Root, 38, 44, Jade, .36f * Pulse);
    Glow(Root, 5, 41, Ice, .68f * Pulse);
    for (int32 Side : {-1, 1})
    {
        const FVector Across = X * (Side * Open * (Advanced ? 1.f : .82f));
        const auto Wing = [&](float U, float V) { return Root + Across * U + Y * (V * Open + U * (T - .38f) * .62f); };
        const FVector Knuckle = Wing(43, 41);
        const FLinearColor Edge = Jade.CopyWithNewOpacity(Alpha * Pulse * .47f);
        const FLinearColor Veil = Jade.CopyWithNewOpacity(Alpha * Pulse * .055f);
        Light.Quad(Root, Knuckle, Wing(37, 1), Wing(20, 12), Edge, Veil);
        Light.Quad(Knuckle, Wing(85, 27), Wing(60, 21), Wing(37, 1), Edge, Veil);
        Light.Quad(Root, Knuckle, Knuckle - Y * 6, Root - Y * 2, Ice.CopyWithNewOpacity(Alpha * Pulse), Veil);
        Light.Quad(Knuckle, Wing(85, 27), Wing(85, 26), Knuckle - Y * 6, Ice.CopyWithNewOpacity(Alpha * Pulse), Veil);
        for (int32 J = 0; J < (Mobile ? 2 : 4); ++J)
        {
            const float Life = FMath::Clamp((T - .065f * J) / .8f, 0.f, 1.f);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const FVector P = Wing(24 + 19 * J, 21 + 53 * Life + 11 * FMath::Sin(4.f * J + Side));
            Glint(P, (Advanced ? 4.f : 3.f) * Fade, Fade);
        }
    }
}
}
