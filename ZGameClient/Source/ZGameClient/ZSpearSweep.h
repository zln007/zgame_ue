#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
struct FSpearSweep
{
    static constexpr int32 DurationMs = 300;

    // X follows the attacking sprite's facing. The tip reaches the front rank at contact,
    // then sweeps towards the camera as the trailing edge catches up.
    static void Draw(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y, int32 Ms, bool Reduced)
    {
        if (Ms < 0 || Ms >= DurationMs)
            return;
        const float Travel = 1 - FMath::Square(1 - FMath::Min(1.f, Ms / 180.f));
        const float Head = 1 - .46f * FMath::Square(1 - FMath::Min(1.f, Ms / 110.f));
        const float Tail = FMath::SmoothStep(55.f, 270.f, float(Ms));
        const float Fade = 1 - FMath::SmoothStep(100.f, 270.f, float(Ms));
        const FLinearColor Red(.74f, .045f, .008f), Gold(1.f, .54f, .035f), Light(1.f, .96f, .64f);
        const FVector Center = Foot + X * (17 + 10 * Travel) + Y * 33;
        const float Reach = 65 + 8 * Travel;
        if (Fade > 0)
        {
            const int32 Steps = Reduced ? 16 : 28;
            const float Width = (1 - .58f * Tail) * (.84f + .26f * Travel);
            // A tapered red underside, gold bevel and white cutting edge share the same arc.
            for (int32 I = 0; I <= Steps; ++I)
            {
                const float T = float(I) / Steps;
                float S, C;
                FMath::SinCos(&S, &C, 3.44f * FMath::Lerp(Tail, Head, T) - .12f);
                const FVector P = Center + X * (Reach * S) + Y * (23 * C - 3 * S);
                const FVector N = (X * (.52f * S) + Y * C).GetSafeNormal();
                const FVector W = N * (X.Size() * Width * FMath::Sqrt(4 * T * (1 - T)));
                const float A = Fade * (.5f + .5f * T);
                const int32 V = Ink.Add(P - W * 13, Red.CopyWithNewOpacity(.12f * A));
                Ink.Add(P - W * 6, Red.CopyWithNewOpacity(.96f * A));
                Ink.Add(P, Gold.CopyWithNewOpacity(A));
                const int32 B = Glow.Add(P - W * 4, Gold.CopyWithNewOpacity(A));
                Glow.Add(P + W, Light.CopyWithNewOpacity(Fade));
                Glow.Add(P + W * 6, Gold.CopyWithNewOpacity(.72f * A));
                Glow.Add(P + W * 7.6, Light.CopyWithNewOpacity(A));
                if (I == 0) continue;
                for (int32 J : {V, V + 1})
                {
                    Ink.Face(J - 3, J - 2, J + 1);
                    Ink.Face(J - 3, J + 1, J);
                }
                for (int32 J : {B, B + 2})
                {
                    Glow.Face(J - 4, J - 3, J + 1);
                    Glow.Face(J - 4, J + 1, J);
                }
            }
        }

        // Sparking chips fly off the spear point. No simulation random draws or wall clock.
        for (int32 I = 0; I < (Reduced ? 5 : 9); ++I)
        {
            const float T = (Ms - 8 * (I % 4)) / float(DurationMs - 8 * (I % 4));
            if (T < 0) continue;
            float S, C;
            FMath::SinCos(&S, &C, -1.12f + 2.24f * FMath::Frac(.618f * I + .5f));
            const FVector D = X * C + Y * S;
            const FVector P = Foot + X * (68 + 4 * (I % 3)) + Y * (28 - 14 * S - 22 * T * T) +
                              D * ((28 + 7 * (I % 4)) * T);
            const FVector W = (Y * C - X * S) * (1.8f * (1 - T));
            Glow.Quad(P - D * (10 * (1 - T)), P - W, P + D * (3 * (1 - T)), P + W,
                      Gold.CopyWithNewOpacity(.6f * (1 - T)), Light.CopyWithNewOpacity(1 - T));
        }
    }
};
}
