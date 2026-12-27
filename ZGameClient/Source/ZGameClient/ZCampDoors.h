#pragma once

#include "ZBoardSurface.h"
#include "ZCampGate.h"
#include "ZGraveyardLight.h"
#include "ZManorLight.h"
#include "ZGrimoireLight.h"

namespace ZGame
{
inline FLinearColor CampGateColor(int32 Id, bool Advanced)
{
    switch (Id)
    {
    case 1003: return FLinearColor(1.f, .68f, .18f);
    case 1004: return FLinearColor(.43f, 1.f, .36f);
    case 1005: return FLinearColor(1.f, .22f, .025f);
    case 1007: return FLinearColor(.23f, .65f, 1.f);
    case 1008: return FLinearColor(1.f, .81f, .32f);
    case 2003: return GraveyardTint(Advanced);
    case 2004: return FLinearColor(.085f, 1.f, .79f);
    case 2005: return ManorTint(Advanced);
    case 2006: return GrimoireTint(Advanced);
    case 2014: return Advanced ? FLinearColor(.12f, 1.f, .38f) : FLinearColor(.06f, .91f, 1.f);
    default: return FLinearColor(1.f, .54f, .12f);
    }
}

// Fold the original door leaves towards their hinges. The stone arch, windows
// and emblems stay on the facade. Open portals only catch the light.
inline void DrawCampDoors(FSurface& Art, FSurface& Ink, FSurface& Light, const FAtlasRect& Plate,
                          const FCampGate& Gate, FVector Up, FVector Look, bool Red, bool Advanced,
                          int32 Age, FLinearColor Hue, bool Mobile)
{
    const float Open = Gate.Open(Age);
    if (Open <= 0 || Hue.A <= 0) return;
    const auto& D = Gate.Opening;
    const FVector X = FVector::RightVector * (Gate.Pixel * (Red ? -1 : 1));
    const FVector Y = Up * Gate.Pixel;
    const FVector Base = Gate.Sill - Look * .85;
    const auto Tint = CampGateColor(Gate.Card, Advanced);
    const float Half = D.HalfWidth;
    const float Gap = Half * .86f * Open;
    if (!D.Portal)
    {
        const auto Crown = [&](float U)
        {
            return Base + X * U + Y * (D.Floor - D.Crown - (D.Jamb - D.Crown) * FMath::Square(U / Half));
        };
        const FLinearColor Dark(.009f, .006f, .014f, Hue.A);
        const auto Floor = (Tint * .31f).CopyWithNewOpacity(Hue.A);
        const int32 Steps = Mobile ? 6 : 10;
        for (int32 J = 0; J < Steps; ++J)
        {
            const float A = Gap * (2.f * J / Steps - 1.f), B = Gap * (2.f * (J + 1) / Steps - 1.f);
            Ink.Quad(Crown(A), Crown(B), Base + X * B, Base + X * A, Dark, Floor);
        }
        // Sample each half in local plate coordinates, so even off-centre red doors pivot correctly.
        const float Height = D.Floor - D.Jamb;
        for (int32 Side : {-1, 1})
        {
            const FVector Foot = Base + X * ((Gap + Half) * .5f * Side);
            const auto Leaf = Plate.Part(D.X + (Side < 0 ? -Half : 0), D.Jamb, Half, Height);
            Art.Plate(Foot, X * (Half - Gap), Y * Height, Leaf, (Hue * (1 - .38f * Open)).CopyWithNewOpacity(Hue.A));
        }
    }
    const float Pulse = Hue.A * Open * (1 - FMath::SmoothStep(160.f, 465.f, float(Age)));
    if (Pulse <= 0) return;
    const FVector Source = Base - Look * .85;
    Light.Disc(Source + Y * 20, X * (Half * 1.5f), Y * 34, Tint.CopyWithNewOpacity(.44f * Pulse),
               Tint.CopyWithNewOpacity(0), Mobile ? 8 : 14);
    Light.Disc(Source + Y * 2, X * (Half + 7), Y * 6, Tint.CopyWithNewOpacity(.67f * Pulse),
               Tint.CopyWithNewOpacity(0), 10);
}
}
