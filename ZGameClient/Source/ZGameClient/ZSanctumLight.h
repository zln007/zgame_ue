#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// The two 256 px chapels share a rose window, gate and lantern sockets.
// Use the building plate's axes so the light follows its mirror, bounce and hit shake.
inline void DrawSanctumLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             bool Advanced, int32 Cell, float Time, float Alpha, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const double Pixel = Size / 256.;
    const FVector X = FVector::RightVector * (Mirror ? -Pixel : Pixel), Y = Up * Pixel;
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const FLinearColor Blue(.065f, .56f, 1.f), Amber(1.f, .40f, .045f), Gold(1.f, .81f, .30f);
    const auto Glow = [&](FVector P, double W, double H, FLinearColor Tint, float Power)
    {
        Light.Disc(P, X * W, Y * H, Tint.CopyWithNewOpacity(Alpha * Power),
                   Tint.CopyWithNewOpacity(0.f), Mobile ? 8 : 12);
    };
    const auto Star = [&](FVector P, double Radius, FLinearColor Tint, float Power)
    {
        if (Power < .01f)
            return;
        const FVector A = X * Radius, B = Y * Radius;
        const auto Core = Tint.CopyWithNewOpacity(Alpha * Power);
        Light.Quad(P + A, P + B * .13, P - A, P - B * .13, Core, Core);
        Light.Quad(P + B * 1.2, P + A * .12, P - B * 1.2, P - A * .12, Core, Core);
    };

    // A slow breath on the battle clock. Adjacent camps start at different phases.
    const float Phase = FMath::Frac(Time / 3.2f + Cell * .381966f);
    const float Breath = FMath::Square(FMath::Sin(PI * Phase));
    const FVector Rose = At(110, 136);
    Glow(Rose, 31, 30, Blue, .10f + .43f * Breath);
    if (!Mobile)
    {
        // The eight blue panes lie between the spokes of the stone tracery.
        for (int32 K = 0; K < 8; ++K)
        {
            const float Angle = (K + .5f) * PI / 4.f;
            const FVector Pane = Rose + X * (16 * FMath::Cos(Angle)) + Y * (15 * FMath::Sin(Angle));
            Glow(Pane, 6, 6, Blue, (.12f + .40f * Breath) * (K % 2 ? Breath : 1.f));
        }
    }
    const float Spark = Breath * Breath;
    if (Advanced)
    {
        Glow(Rose, 19, 19, Gold, .12f + .46f * Spark);
        Star(Rose, 12 + 11 * Spark, FLinearColor(1, .93f, .65f), .16f + .72f * Spark);
    }
    else
        Star(Rose, 5 + 7 * Spark, FLinearColor(.52f, .88f, 1), .76f * Spark);

    Glow(At(110, 216), 31, 32, Amber, .10f + .045f * Breath);
    for (int32 Side : {-1, 1})
    {
        const float Flame = .78f + .14f * FMath::Sin(5.3f * Time + Cell + Side)
                                  + .08f * FMath::Sin(9.1f * Time + Side);
        Glow(At(110 + Side * 36.5, 203), 20, 23, Amber, .32f * Flame);
        if (!Advanced)
            continue;
        // Follow the raised feather edges, fading out before the belfries.
        for (int32 K = 0; K < (Mobile ? 1 : 2); ++K)
        {
            const float T = FMath::Frac(Phase + .5f * K + (Side > 0 ? .10f : 0.f));
            const float Fade = FMath::Square(FMath::Sin(PI * T));
            const float U = 14 + 28 * FMath::Sin(T * PI * .5f);
            const FVector P = At(110 + Side * U, 164 - 12 * T - 42 * T * T);
            Glow(P, 11, 11, Amber, .39f * Fade);
            Star(P, 3 + 5 * Fade, Gold, .92f * Fade);
        }
    }
}
}
