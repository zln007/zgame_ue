#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Shared 256px horse crest and lantern anchors. The gate and floor ring are drawn by DrawCampSpawn.
inline void DrawCavalryLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             float Alpha, int32 AgeMs, bool Mobile, bool Royal)
{
    if (Alpha <= 0 || AgeMs < 0 || AgeMs >= FMarchPose::SpawnDurationMs)
        return;

    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const auto Pulse = [AgeMs](float Begin, float Peak, float End)
    {
        return FMath::SmoothStep(Begin, Peak, float(AgeMs)) * (1.f - FMath::SmoothStep(Peak, End, float(AgeMs)));
    };
    const FLinearColor Silver(.62f, .85f, 1.f), Gold(1.f, .68f, .16f), Amber(1.f, .36f, .04f);
    const auto Glow = [&](FVector P, float R, FLinearColor Tint, float Power)
    {
        if (Power > .001f)
            Light.Disc(P, X * R, Y * R, Tint.CopyWithNewOpacity(Alpha * Power), Tint.CopyWithNewOpacity(0),
                       Mobile ? 8 : 12);
    };
    const auto Glint = [&](FVector P, float R, FLinearColor Tint, float Power)
    {
        if (Power <= .001f)
            return;
        const FVector A = X * (R * Power), B = Y * (R * Power);
        const FLinearColor C = Tint.CopyWithNewOpacity(Alpha * Power);
        Light.Quad(P + A, P + B * .14, P - A, P - B * .14, C, C);
        Light.Quad(P + B * 1.22, P + A * .14, P - B * 1.22, P - A * .14, C, C);
        Glow(P, R * 1.4f, Tint, .32f * Power);
    };

    // A short silver glint travels from the muzzle to the mane. Keep the purple field legible.
    const float Sweep = Pulse(0, 115, 262);
    const float T = FMath::SmoothStep(0.f, 235.f, float(AgeMs));
    Glow(At(134, 130), 27, Silver, .39f * Sweep);
    Glint(At(119 + T * 28, 136 - 13 * T - 5 * FMath::Sin(PI * T)), 12, Silver, Sweep);
    const float Lamps = Pulse(72, 221, 460);
    for (int32 Side : {-1, 1})
    {
        const FVector Lamp = At(134 + Side * 51, 185);
        Glow(Lamp, 26, Amber, .54f * Lamps);
        Glint(Lamp, 10, Gold, Lamps);
    }
    if (!Royal)
        return;

    // Light the laurel tips, then sweep the gold band and catch the amethyst above the horse.
    for (int32 Side : {-1, 1})
    {
        const float Rise = FMath::SmoothStep(90.f, 290.f, float(AgeMs));
        Glint(At(134 + Side * (14 + 17 * Rise), 156 - 22 * Rise), 9, Gold, Pulse(90, 216, 334));
        for (int32 J = 0; J < (Mobile ? 1 : 2); ++J)
        {
            const float Life = (AgeMs - 207 - J * 52) / 268.f;
            if (Life <= 0.f || Life >= 1.f)
                continue;
            const float Height = (27 + 9 * J) * Life * (2 - Life);
            Glint(At(134 + Side * (30 + (21 - J * 11) * Life), 134 - Height),
                  5.f - J, Gold, FMath::Sin(PI * Life));
        }
    }
    const float Crown = Pulse(166, 312, 496);
    const float Band = FMath::SmoothStep(166.f, 432.f, float(AgeMs));
    Glow(At(134, 105), 21, Gold, .42f * Crown);
    Glint(At(121 + 26 * Band, 108 - 7 * FMath::Sin(PI * Band)), 14, Gold, Crown);
}
}
