#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Pixel coordinates on grim_reaper.png (256 square, front stair at y=248).
// Everything follows the building transform, including mirroring and hit shake.
inline void DrawReaperLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                            int32 Cell, float Time, float Alpha, bool Mobile)
{
    if (Alpha <= 0.f || Size <= 0.f)
        return;
    const FVector X = FVector::RightVector * ((Mirror ? -Size : Size) / 256.);
    const FVector Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Coal(1.f, .005f, .018f), Flame(1.f, .068f, .036f), Hot(1.f, .48f, .22f);
    const FLinearColor Cyan(.02f, .69f, 1.f), Ice(.65f, .98f, 1.f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Hue, float Strength)
    {
        Light.Disc(P, X * W, Y * H, Hue.CopyWithNewOpacity(Strength * Alpha),
                   Hue.CopyWithNewOpacity(0), Mobile ? 6 : 10);
    };
    const float Cycle = FMath::Frac(FMath::Frac(Time * .25f) + FMath::Frac(Cell * .381966f));
    const float Angle = 2.f * PI * Cycle;
    const float Breath = .5f - .5f * FMath::Cos(2.f * Angle);
    const float Flicker = .56f + .23f * FMath::Sin(5 * Angle) + .14f * FMath::Cos(9 * Angle)
                         + .07f * FMath::Sin(13 * Angle);
    const float Heat = .65f * Breath + .35f * Flicker;
    constexpr float BowlY = 171.f;
    Glow(At(128, BowlY - 6), 52, 37, Coal, .12f + .48f * Heat);
    Glow(At(128, BowlY), 47, 6, Hot, .11f + .48f * Heat);
    Glow(At(128, BowlY - 23), 26, 32, Flame, .03f + .17f * Flicker);

    // Pair of tapered, curling tongues. Keep the trapped face between them clear.
    for (int32 Side : {-1, 1})
    {
        const float Wave = 3 * Angle + (Side < 0 ? 0.f : 2.3f);
        const float Height = 34 + 10 * Breath + 5 * FMath::Sin(Wave);
        const int32 Rows = Mobile ? 8 : 15;
        for (int32 J = 0; J <= Rows; ++J)
        {
            const float T = float(J) / Rows;
            const float Drift = FMath::Sin(9 * T - Wave) * (2 + 4 * T);
            const float Spread = 9 + 11 * FMath::Sin(PI * T) + Drift + 4 * T;
            const FVector P = At(128 + Side * Spread, BowlY - Height * T);
            const FVector Half = X * ((1 - T) * (5 + 3 * Heat + 2 * FMath::Cos(14 * T - Wave)));
            const float Power = Alpha * (.5f + .37f * Heat) * (1 - T * T);
            const int32 K = Light.Add(P - Half, Coal.CopyWithNewOpacity(0));
            Light.Add(P, FMath::Lerp(Hot, Flame, T).CopyWithNewOpacity(Power));
            Light.Add(P + Half, Coal.CopyWithNewOpacity(0));
            if (J)
                for (int32 I = K; I < K + 2; ++I)
                {
                    Light.Face(I - 3, I - 2, I);
                    Light.Face(I, I - 2, I + 1);
                }
        }

        // Two embers travel on the foreshortened lip of the offering bowl.
        const FVector Rim = At(128 + Side * 42 * FMath::Cos(2 * Angle), BowlY + Side * 3.6f * FMath::Sin(2 * Angle));
        Glow(Rim, 11, 3, Flame, .58f);
        Glow(Rim, 4, 1.25f, Hot, .91f);
        const FVector Eye = At(Side < 0 ? 120.5f : 140.5f, 98.5f);
        const float Gaze = FMath::Square(.5f - .5f * FMath::Cos(Angle));
        Glow(Eye, 8, 5, Cyan, .07f + .36f * Gaze);
        Glow(Eye, 3.4f, 1.6f, Ice, .32f + .60f * Gaze);
    }

    // The sparks drift up between the fingers and die before reaching the eyes.
    for (int32 I = 0; I < (Mobile ? 5 : 10); ++I)
    {
        const float Seed = FMath::Frac((I + 1) * .618034f);
        const float Life = FMath::Frac(Seed + Cycle * (I % 3 == 0 ? 3 : 4));
        const float Fade = FMath::Square(FMath::Sin(PI * Life));
        const float Spread = 11 + 24 * Seed + 8 * FMath::Sin(6 * Life + 13 * Seed);
        const FVector P = At(128 + (I % 2 ? Spread : -Spread), BowlY - (45 + 21 * Seed) * Life);
        if (!Mobile)
            Glow(P, 5, 6, Coal, .49f * Fade);
        Glow(P, 1.65f, 3 + 2 * Life, Hot, .98f * Fade);
    }

    // Follow the reflected light down the four stair edges; no full-sprite tint.
    constexpr float Steps[] = {210.f, 221.f, 232.f, 241.f};
    for (int32 J = 0; J < 4; ++J)
    {
        const float Pulse = FMath::Pow(.5f - .5f * FMath::Cos(2 * Angle - .85f - J * .62f), 4.f);
        Glow(At(128, Steps[J]), 29 - 2 * J, 5, Coal, .55f * Pulse);
        Glow(At(128, Steps[J]), 18 - J, 1.25f, Flame, .62f * Pulse);
    }

    // Sweep the curved steel edge once per four seconds, fading at both ends.
    const float Travel = (Cycle - .45f) / .39f;
    if (Travel <= 0 || Travel >= 1)
        return;
    // The hood covers the cyan edge between x=118 and x=137. Mask each
    // trail point independently so the reflected light passes behind it.
    const auto Exposed = [](float T)
    {
        return 1.f - FMath::SmoothStep(.25f, .30f, T) + FMath::SmoothStep(.42f, .46f, T);
    };
    const float Shine = FMath::Square(FMath::Sin(PI * Travel));
    const auto Edge = [&](float T)
    {
        // Cubic Bezier from the socket to the tip, fitted to the cyan inlay.
        const float S = 1 - T;
        return At(169*S*S*S + 3*151*S*S*T + 3*61*S*T*T + 36*T*T*T,
                  61*S*S*S + 3*45*S*S*T + 3*63*S*T*T + 100*T*T*T);
    };
    const int32 Trail = Mobile ? 4 : 8;
    for (int32 J = 0; J < Trail; ++J)
    {
        const float T = float(J) / Trail;
        const float Position = FMath::Max(0.f, Travel - T * .21f);
        Glow(Edge(Position), 9, 5, Cyan, Exposed(Position) * Shine * (1 - T) * (Mobile ? .5f : .29f));
    }
    const FVector Glint = Edge(Travel);
    const float GlintPower = Shine * Exposed(Travel);
    Glow(Glint, 12, 10, Cyan, .56f * GlintPower);
    Glow(Glint, 11, 1.45f, Ice, .87f * GlintPower);
    Glow(Glint, 1.5f, 8, Ice, .93f * GlintPower);
}
}
