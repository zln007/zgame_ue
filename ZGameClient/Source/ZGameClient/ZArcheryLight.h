#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// 256px roundel archery hall, with the same pivot and facing as its building plate.
// This is driven by the camp's actual arrival, never by estimating its production timer.
inline void DrawArcheryLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             float Time, int32 Cell, float Alpha, int32 AgeMs, bool Mobile, bool Advanced)
{
    if (Alpha <= 0.f)
        return;
    const double Px = Size / 256.;
    const FVector X = FVector::RightVector * (Mirror ? -Px : Px), Y = Up * Px;
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const auto Amber = [Alpha](float A) { return FLinearColor(1.f, .39f, .038f, A * Alpha); };
    const auto Gold = [Alpha](float A) { return FLinearColor(1.f, .81f, .31f, A * Alpha); };
    const auto Glow = [&](FVector P, double W, double H, float Power)
    {
        if (Power > .001f)
            Light.Disc(P, X * W, Y * H, Amber(Power), Amber(0), Mobile ? 8 : 14);
    };
    const auto Star = [&](FVector P, float R, float Intensity)
    {
        if (Intensity <= .01f)
            return;
        const FVector A = X * (R * Intensity), B = Y * (R * Intensity);
        const FLinearColor Core = Gold(.96f * Intensity);
        Light.Quad(P + A, P + B * .12, P - A, P - B * .12, Core, Core);
        Light.Quad(P + B * 1.3, P + A * .13, P - B * 1.3, P - A * .13, Core, Core);
        Glow(P, R, R, .27f * Intensity);
    };

    // Seconds are relative to the first frame of the unit appearing outside the gate.
    const float S = AgeMs * .001f;
    const auto Pulse = [S](float Begin, float Peak, float End)
    {
        return FMath::SmoothStep(Begin, Peak, S) * (1.f - FMath::SmoothStep(Peak, End, S));
    };
    const float Warm = .80f + .12f * FMath::Sin(Time * 4.7f + Cell) + .08f * FMath::Sin(Time * 11.3f);
    const float Flare = Pulse(.165f, .28f, .52f);
    Glow(At(136, 209), 34, 53, .11f * Warm + .15f * Flare);
    for (int32 Sign : {-1, 1})
    {
        const FVector Lamp = At(136 + Sign * 48, 183);
        Glow(Lamp, 27, 30, .19f * Warm + .42f * Flare);
        Light.Disc(Lamp, X * 7, Y * 10, Gold(.44f * Warm + .5f * Flare), Amber(0), 8);
        Star(Lamp, 12, Flare);
    }
    // The lookout's shutter light belongs to the upper storey only.
    if (Advanced)
    {
        const FVector Lantern = At(52.5, 129);
        const float Beacon = Pulse(.16f, .306f, .537f);
        Glow(Lantern, 24, 23, .15f * Warm + .46f * Beacon);
        Light.Disc(Lantern, X * 5, Y * 7, Gold(.31f * Warm + .55f * Beacon), Amber(0), 8);
        Star(Lantern, 8, Beacon);
        Star(At(52.5, 73), 9, Pulse(.28f, .39f, .537f));
    }
    if (AgeMs < 0 || AgeMs >= FMarchPose::SpawnDurationMs)
        return;

    // A pinpoint at the bullseye opens along the brass rim. The red rings stay visible.
    const FVector Badge = At(136, 129);
    const float Core = Pulse(0, .062f, .204f);
    const float Rim = Pulse(.026f, .122f, .336f);
    Glow(Badge, 37, 40, .27f * Core + .12f * Rim);
    Star(Badge, 21, Core);
    if (Rim > .001f)
    {
        const int32 N = Mobile ? 20 : 32;
        const double Radius = 8. + 17. * FMath::SmoothStep(.016f, .136f, S)
                                  + 6. * FMath::SmoothStep(.166f, .335f, S);
        const FLinearColor Edge = Gold(.95f * Rim);
        FVector Prev = X;
        for (int32 J = 1; J <= N; ++J)
        {
            const double Angle = 2. * UE_DOUBLE_PI * J / N;
            const FVector Dir = X * FMath::Cos(Angle) + Y * (1.06 * FMath::Sin(Angle));
            Light.Quad(Badge + Prev * (Radius - 1.45), Badge + Dir * (Radius - 1.45),
                       Badge + Dir * (Radius + 1.45), Badge + Prev * (Radius + 1.45), Edge, Edge);
            Prev = Dir;
        }
    }
    if (Advanced && S > .055f && S < .54f)
    {
        // Local coordinates from the roundel's centre. Gold travels from the roots
        // to the tips of three overlapping feather ridges on each side.
        struct FFeather { float Root, Y0, Tip, Y1, Bend; };
        static constexpr FFeather Feathers[] = {
            {26, 128, 52, 115, 0}, {30, 133, 50, 127, 2.5f}, {25, 137, 43, 138, 1.8f}};
        for (int32 Side : {-1, 1})
        {
            for (int32 J = 0; J < (Mobile ? 2 : 3); ++J)
            {
                const auto& Wing = Feathers[J];
                const float Front = (S - .06f - .038f * J) / .183f;
                if (Front <= 0 || Front >= 1.85f)
                    continue;
                const auto Along = [&](float U)
                {
                    const float V = FMath::Lerp(Wing.Y0, Wing.Y1, U) + Wing.Bend * 4 * U * (1 - U)
                                    - (J == 0 ? 1.55f * FMath::Sin(2 * PI * U) : 0.f);
                    return At(136 + Side * FMath::Lerp(Wing.Root, Wing.Tip, U), V);
                };
                const float L = FMath::Max(0.f, Front - .85f), H = FMath::Min(Front, 1.f);
                const int32 Steps = Mobile ? 4 : 7;
                const float Intensity = FMath::SmoothStep(0.f, .36f, Front) *
                                        (1.f - FMath::SmoothStep(1.f, 1.85f, Front));
                FVector Prev = Along(L);
                for (int32 K = 1; K <= Steps; ++K)
                {
                    const float V = float(K) / Steps;
                    const FVector Next = Along(FMath::Lerp(L, H, V));
                    const FVector W = Y * ((J == 0 ? 2.6f : 1.85f) * (.3f + .7f * V));
                    Light.Quad(Prev + W, Prev - W, Next - W, Next + W,
                               Gold(Intensity * (V - 1.f / Steps)), Gold(Intensity * V));
                    Prev = Next;
                }
                Glow(Prev, 13, 11, .44f * Intensity);
            }
            const FVector Tip = At(136 + Side * 52, 115);
            Star(Tip, 14, Pulse(.18f, .252f, .382f));
            // A pair of sparks continues the sweep within the width of the roof.
            for (int32 K = 0; K < (Mobile ? 1 : 2); ++K)
            {
                const float U = (S - .232f - .04f * K) / .255f;
                if (U <= 0 || U >= 1)
                    continue;
                const FVector P = Tip + X * (Side * U * (21 + 11 * K)) + Y * (U * (44 - 15 * K) - 9 * U * U);
                Star(P, 4.8f - K, FMath::Sin(PI * U));
            }
        }
    }
    // Two tips trace the arch from the tab beneath the roundel to the lamps.
    for (int32 Sign : {-1, 1})
    {
        const float Sweep = Pulse(.08f, .136f, .325f);
        if (Sweep > .001f)
        {
            const int32 Steps = Mobile ? 5 : 9;
            const auto Path = [&](float T)
            {
                return At(136 + Sign * 48.f * T, 153 + 5.f * T + 25.f * T * T);
            };
            const float T = (S - .08f) / .18f;
            FVector Prev = Path(FMath::Clamp(T, 0.f, 1.f));
            for (int32 J = 1; J <= Steps; ++J)
            {
                const float Tail = float(J) / Steps;
                const FVector P = Path(FMath::Clamp(T - .66f * Tail, 0.f, 1.f));
                if (!P.Equals(Prev, .001))
                {
                    const FVector W = Y * (2.2 * (1.1 - Tail));
                    Light.Quad(Prev + W, Prev - W, P - W, P + W,
                               Gold(Sweep * (1.f - Tail + 1.f / Steps)), Amber(Sweep * (1.f - Tail)));
                }
                Prev = P;
            }
            Star(Path(FMath::Clamp(T, 0.f, 1.f)), 9, Sweep);
        }
        for (int32 J = 0; J < (Mobile ? 2 : 3); ++J)
        {
            const float T = (S - .206f - .038f * J) / .25f;
            if (T <= 0 || T >= 1)
                continue;
            const float Heat = FMath::Sin(PI * T);
            const FVector P = At(136 + Sign * (48 + (8 + 12 * J) * T),
                                 183 - (46 - J * 10) * T * (2 - T) + 10 * T * T);
            const FVector A = X * (2.1 * Heat), B = Y * (5.0 * Heat);
            Light.Quad(P + B, P + A, P - B, P - A, Gold(Heat), Amber(Heat * .75f));
            if (!Mobile)
                Glow(P, 7, 9, Heat * .22f);
        }
    }
}
}
