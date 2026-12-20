#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
inline FLinearColor NighthallTint(bool Advanced)
{
    return Advanced ? FLinearColor(.58f, .025f, 1.f) : FLinearColor(.01f, .88f, 1.f);
}

// A second wave runs out from the first hoof contact, leaving the existing spawn ring inside it.
inline void DrawNighthallImpact(FSurface& Light, FVector Ground, FVector Up, float Size,
                                FLinearColor Soul, int32 ArrivalMs, bool Mobile)
{
    if (ArrivalMs <= 0 || ArrivalMs >= FMarchPose::SpawnDurationMs)
        return;
    const float T = float(ArrivalMs) / FMarchPose::SpawnDurationMs;
    const float Travel = 1.f - FMath::Cube(1.f - T);
    const float Power = FMath::SmoothStep(0.f, .09f, T) * (1.f - FMath::SmoothStep(.32f, 1.f, T));
    const FLinearColor Ice = FMath::Lerp(Soul, FLinearColor::White, .56f);
    const auto Rim = Ice.CopyWithNewOpacity(.68f * Power), Clear = Soul.CopyWithNewOpacity(0);
    const float Radius = (13 + 40 * Travel) * FMath::Min(Size, 1.f);
    const FVector Center = Ground + FVector::UpVector * .65f;
    const int32 Segments = Mobile ? 16 : 32;
    FVector Prev = FVector::RightVector;
    for (int32 I = 1; I <= Segments; ++I)
    {
        const float Angle = 2 * PI * I / Segments;
        const FVector Axis(FMath::Sin(Angle), FMath::Cos(Angle), 0);
        const FVector A = Center + Prev * Radius, B = Center + Axis * Radius;
        const float Width = (12 - 9 * T) * Size;
        Light.Quad(A, B, B - Axis * Width, A - Prev * Width, Rim, Clear);
        Light.Quad(A, B, B + Axis * (2 * Size), A + Prev * (2 * Size), Rim, Clear);
        Prev = Axis;
    }
    // Keep the upward spray below the rider. Stagger the chips of light around the rim.
    const int32 Count = Mobile ? 6 : 10;
    for (int32 I = 0; I < Count; ++I)
    {
        const float Angle = 2 * PI * (I + .25f) / Count;
        const FVector Axis(FMath::Sin(Angle), FMath::Cos(Angle), 0);
        const float Life = FMath::Clamp((T - .045f * (I % 3)) / .85f, 0.f, 1.f);
        const float Lift = FMath::Sin(PI * Life);
        if (Lift <= 0.f)
            continue;
        const FVector Root = Center + Axis * (.81f * Radius);
        const FVector Tip = Root + (Up * (12 + (I * 7) % 17) + Axis * 9) * (Lift * Size);
        const FVector W = FVector::RightVector * (2.5f * Lift * Size);
        Light.Quad(Root - W, Root + W, Tip, Tip, Soul.CopyWithNewOpacity(.6f * Lift * Power), Clear);
        Light.Disc(Tip, W * .86, Up * (3 * Lift * Size), Ice.CopyWithNewOpacity(Power * Lift), Clear, 5);
    }
}

// Measured on the two registered 256px facades. Mirror the sockets with the artwork.
inline void DrawNighthallLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror, bool Advanced,
                               int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](float U, float V) { return Head + X * (U - 128.f) - Y * V; };
    const FLinearColor Soul = NighthallTint(Advanced), Core = FMath::Lerp(Soul, FLinearColor::White, .62f);
    const FLinearColor Ruby(1.f, .012f, .018f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Hue, float Power)
    {
        Light.Disc(P, X * W, Y * H, Hue.CopyWithNewOpacity(Alpha * Power),
                   Hue.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };

    // A four-second cycle on the simulation clock, with neighbouring camps out of phase.
    const float Cycle = FMath::Frac(Time * .25f + FMath::Frac(Cell * .381966f));
    const float Phase = 2 * PI * Cycle;
    const float Breath = .5f - .5f * FMath::Cos(Phase);
    const float T = FMath::Clamp(float(ArrivalMs) / FMarchPose::SpawnDurationMs, 0.f, 1.f);
    const float Wake = FMath::SmoothStep(0.f, .11f, T) * (1.f - FMath::SmoothStep(.16f, .58f, T));
    const float Open = FMath::SmoothStep(.14f, .31f, T) * (1.f - FMath::SmoothStep(.45f, 1.f, T));
    const float Gate = Advanced ? 128.f : 125.f;
    const FVector Eye = Advanced ? At(137, 115) : At(135, 118);
    Glow(Eye, 9 + 12 * Wake, 5, Ruby, .08f + .27f * Breath + .38f * Wake);
    Glow(At(Gate, 142), 13 + 12 * Wake, 14 + 8 * Wake, Soul, .06f + .17f * Breath + .48f * Wake);
    Glow(At(128, 217), 19 + 7 * Open, 24, Soul, .07f + .13f * Breath + .18f * Open);
    Glow(At(128, 237), 30 + 14 * Open, 8, Soul, .05f + .08f * Breath + .18f * Open);
    if (Advanced)
    {
        // A brief, narrow glint across the ruby between the horns.
        const float Shine = FMath::Max(Wake, FMath::SmoothStep(.78f, 1.f, Breath));
        const FVector Jewel = At(128, 43);
        Glow(Jewel, 17, 16, Ruby, .06f + .25f * Shine);
        Glow(Jewel, 4 + 16 * Shine, 1.5f, FLinearColor(1.f, .55f, .20f), .48f * Shine);
    }
    for (int32 Side : {-1, 1})
    {
        const float A = 4 * Phase + Side * 1.2f;
        const float Flicker = .5f + .32f * FMath::Sin(A) + .18f * FMath::Sin(3 * A);
        const FVector Bowl = At((Advanced ? 127 : 124) + Side * (Advanced ? 47 : 44), 196);
        Glow(Bowl + Y * 7, 18 + 9 * Wake, 22 + 12 * Wake, Soul, .06f + .15f * Flicker + .32f * Wake);
        // Wind travels up the flame. Keep the base fixed and soften both edges into the painted fire.
        const float Height = 18 + 7 * Flicker + 21 * Wake;
        const int32 Steps = Mobile ? 3 : 6;
        const auto Clear = Soul.CopyWithNewOpacity(0);
        for (int32 J = 0; J <= Steps; ++J)
        {
            const float F = float(J) / Steps;
            const FVector P = Bowl + Y * (Height * F) + X * (4 * F * FMath::Sin(A - 7 * F));
            const FVector W = X * (5 * FMath::Sin(PI * FMath::Sqrt(F)));
            const int32 Index = Light.Add(P - W, Clear);
            Light.Add(P, FMath::Lerp(Core, Soul, F).CopyWithNewOpacity(Alpha * (.48f - .34f * F)));
            Light.Add(P + W, Clear);
            if (J)
                for (int32 K : {Index, Index + 1})
                {
                    Light.Face(K - 3, K - 2, K + 1);
                    Light.Face(K - 3, K + 1, K);
                }
        }
        for (int32 J = 0; J < (Mobile ? 1 : 2); ++J)
        {
            const float Life = FMath::Frac(3 * Cycle + J * .5f + Side * .18f + 1.f);
            const float Fade = FMath::Square(FMath::Sin(PI * Life));
            const FVector Ember = Bowl + Y * (14 + 34 * Life) + X * (Side * 7 * Life + 4 * FMath::Sin(A + J * PI));
            Glow(Ember, 1.6f, 2.8f, Core, .51f * Fade);
        }

        // Pull the fire into the arch before the two crescents break away.
        if (T <= 0.f || T >= .50f)
            continue;
        const int32 Segments = Mobile ? 4 : 8;
        const float Travel = T / .50f;
        const float Power = FMath::Square(FMath::Sin(PI * Travel));
        const auto Path = [&](float P)
        {
            return FMath::Lerp(Bowl, At(128, 211), P) + Y * (32 * FMath::Sin(PI * P));
        };
        const float Front = FMath::Min(1.f, Travel * 1.6f);
        const float Back = FMath::Max(0.f, Travel * 1.6f - .6f);
        FVector Prev = Path(Back), Width = FVector::ZeroVector;
        for (int32 J = 1; J <= Segments; ++J)
        {
            const float F = float(J) / Segments;
            const FVector Point = Path(FMath::Lerp(Back, Front, F));
            const FVector NextWidth = Y * (8.f * FMath::Sin(PI * F));
            Light.Quad(Prev + Width, Point + NextWidth, Point - NextWidth, Prev - Width,
                       FMath::Lerp(Soul, Core, F).CopyWithNewOpacity(Alpha * Power * .66f), Clear);
            Prev = Point;
            Width = NextWidth;
        }
        Glow(Prev, 10, 14, Core, .54f * Power);
    }
    if (Open <= 0.f)
        return;

    const FVector Origin = At(128, 211);
    const float Flash = Open * (1.f - FMath::SmoothStep(.34f, .62f, T));
    Glow(Origin, 38, 36, Soul, .28f * Open);
    Glow(Origin, 5 + 5 * Open, 35, Core, .55f * Open);
    Glow(Origin, 84, 4, Core, .77f * Flash);
    Glow(At(128, 185), 5, 43, Soul, .53f * Flash);

    // Sweep a pair of spectral horns up the towers. A sharp leading edge trails a translucent veil.
    const float Life = FMath::Clamp((T - .23f) / .77f, 0.f, 1.f);
    if (Life <= 0.f)
        return;
    const float Spread = 1.f - FMath::Cube(1.f - Life);
    const float Fade = Alpha * FMath::SmoothStep(0.f, .14f, Life) * (1 - FMath::SmoothStep(.45f, 1.f, Life));
    const auto Clear = Soul.CopyWithNewOpacity(0);
    for (int32 Side : {-1, 1})
    {
        const FVector Out = X * Side;
        const int32 Steps = Mobile ? 7 : 12;
        FVector Prev = Origin, Width = FVector::ZeroVector;
        for (int32 J = 1; J <= Steps; ++J)
        {
            const float F = float(J) / Steps;
            const float Angle = F * 1.94f;
            const FVector Normal = Out * FMath::Sin(Angle) - Y * FMath::Cos(Angle);
            const FVector P = Origin + Out * ((Advanced ? 100 : 92) * Spread * FMath::Sin(Angle))
                            + Y * (Spread * (72 * (1 - FMath::Cos(Angle)) - 24 * FMath::Sin(Angle)));
            const FVector W = Normal * (Spread * FMath::Sin(PI * F) * (Advanced ? 23 : 18));
            const auto Edge = FMath::Lerp(Core, Soul, F * F).CopyWithNewOpacity(.70f * Fade);
            Light.Quad(Prev, P, P - W, Prev - Width, Edge, Clear);
            Light.Quad(Prev, P, P + W * .23, Prev + Width * .23, Edge, Clear);
            Prev = P;
            Width = W;
        }
        // Short splinters peel off the outer sweep and disappear before the next idle pose.
        for (int32 J = 0; J < (Mobile ? 3 : 5); ++J)
        {
            const float F = FMath::Clamp((Life - .05f * J) / .78f, 0.f, 1.f);
            const float Spark = FMath::Square(FMath::Sin(PI * F));
            const FVector Ray = Out * (96 - J * 11) + Y * (12 + J * 24);
            const FVector P = Origin + Ray * (.28f + .86f * F) - Y * (32 * F * F);
            const FVector W = (Out * (J - 1) - Y * 3) * Spark;
            Light.Quad(P + W, P - W, P - Ray * .28, P - Ray * .28, Core.CopyWithNewOpacity(Fade * Spark), Clear);
            Glow(P, 6, 8, Soul, .56f * Spark * Open);
        }
    }
}
}
