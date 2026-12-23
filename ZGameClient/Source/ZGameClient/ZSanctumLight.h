#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// The two 256px scriptoria share a book, left bell, gate and two lanterns.
// Use the building plate's axes so the light follows its mirror, bounce and hit shake.
inline void DrawSanctumLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             bool Advanced, int32 Cell, float Time, float Alpha, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const double Pixel = Size / 256.;
    const FVector X = FVector::RightVector * (Mirror ? -Pixel : Pixel), Y = Up * Pixel;
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const FLinearColor Leaf(.18f, .96f, .26f), Amber(1.f, .40f, .045f), Gold(1.f, .81f, .30f);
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
    // Keep the book pages pale. Confine the green pulse to the healing mark.
    const FVector Mark = At(126, 156);
    Glow(Mark, 10, 10, Leaf, .11f + .26f * Breath);
    const auto Cross = Leaf.CopyWithNewOpacity(Alpha * (.08f + .32f * Breath));
    Light.Quad(Mark - X * 9 + Y * 2, Mark + X * 9 + Y * 2,
               Mark + X * 9 - Y * 2, Mark - X * 9 - Y * 2, Cross, Cross);
    for (int32 Sign : {-1, 1})
    {
        const auto End = Mark + Y * (9 * Sign);
        const auto Base = Mark + Y * (2 * Sign);
        Light.Quad(Base - X * 2, Base + X * 2, End + X * 2, End - X * 2, Cross, Cross);
    }

    const float Flicker = .78f + .14f * FMath::Sin(5.3f * Time + Cell) + .08f * FMath::Sin(9.1f * Time);
    Glow(At(109, 220), 22, 23, Amber, .08f + .045f * Breath);
    for (int32 Side : {-1, 1})
        Glow(At(108 + Side * 43, 199), 15, 17, Amber, .32f * Flicker);

    // A short reflection follows the bell's curved lip. Only the upgraded
    // stone belfry has an inset emerald and a matching ridge finial.
    const float Sweep = FMath::SmoothStep(.12f, .48f, Phase);
    const float Glint = 4 * Sweep * (1 - Sweep);
    const float Offset = (2 * Sweep - 1) * (Advanced ? 13 : 11);
    Star(At(46 + Offset, 123 + .012f * Offset * Offset), 5, Gold, .73f * Glint);
    if (Advanced)
    {
        const auto Emerald = At(128, 99);
        Glow(Emerald, 13, 16, Leaf, .12f + .34f * Breath);
        Star(Emerald, 8, FLinearColor(.80f, 1, .64f), .87f * Breath * Breath);
        if (!Mobile)
            Glow(At(45, 116), 7, 8, Leaf, .12f + .38f * Glint);
    }
}
}
