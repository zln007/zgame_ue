#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Visual only. Sample the same local attack clock as the decay skin, including
// hit stops and recovery compression. No emitters, timers or simulation RNG.
struct FZombieSlam
{
    static constexpr int32 DurationMs = 260;

    static void Draw(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y, int32 Ms)
    {
        if (Ms < 0 || Ms >= DurationMs)
            return;
        const float T = float(Ms) / DurationMs;
        const float Fade = 1 - T;
        const float Flash = FMath::Max(0.f, 1 - Ms / 95.f);
        const float Travel = 1 - Fade * Fade;
        // Knuckles (690,693) and (897,682), measured from (600,697) at 9.25 px/unit.
        // X already carries the locked attack facing. Y points up the sprite.
        const FVector Near = Foot + X * 9.73 + Y * .43;
        const FVector Far = Foot + X * 32.11 + Y * 1.62;
        const FVector Center = (Near + Far) * .5;
        const FLinearColor Ochre(.83f, .34f, .065f), Cream(1.f, .88f, .54f), Umber(.085f, .035f, .023f);

        // One low, broken pressure front. Keep the back edge behind the hands.
        const float Radius = 17 + 22 * Travel;
        const FVector Depth = FVector::ForwardVector * (.29 * X.Size() / FMath::Max(.22, Y.GetSafeNormal().X));
        // Short forked fissures spread from underneath the knuckles. Let the
        // dark cuts outlast the flash briefly so the hit also reads on sand.
        const float Reach = .55f + .45f * FMath::Min(1.f, Ms / 75.f);
        const FLinearColor Cut = Umber.CopyWithNewOpacity(.88f * (1 - T * T));
        for (int32 J = 0; J < 5; ++J)
        {
            const FVector Origin = J < 2 ? Near : Far;
            const float A = (J + .24f) * PI / 5;
            const FVector D = (X * -FMath::Cos(A) - Depth * FMath::Sin(A)) * Reach;
            const FVector V = X * FMath::Sin(A) - Depth * FMath::Cos(A);
            const FVector Bend = Origin + D * (8 + J % 3) + V * 2;
            const FVector Split = Bend + D * 3 - V * 3;
            const FVector Tip = Split + D * (7 + J) + V * 2;
            Ink.Quad(Origin - V, Origin + V, Bend + V, Bend - V, Cut, Cut);
            Ink.Quad(Bend - V, Bend + V, Split + V * .7, Split - V * .7, Cut, Cut);
            Ink.Quad(Split - V * .7, Split + V * .7, Tip, Tip, Cut, Umber.CopyWithNewOpacity(0));
        }
        constexpr int32 Segments = 36;
        FVector Prev = X;
        for (int32 I = 1; I <= Segments; ++I)
        {
            float S, C;
            FMath::SinCos(&S, &C, (2 * PI / Segments) * I);
            const FVector D = X * C + Depth * S;
            if (I % 9 && (T < .42f || I % 3))
            {
                const float A = (1 - T * T) * (S > 0 ? .52f : .95f);
                const float W = (I % 3 == 0 ? 1.4f : 3.2f) * (1 - T * T);
                const FVector P = Center + Prev * Radius, Q = Center + D * Radius;
                Ink.Quad(P, Q, Q - D * (W + 3), P - Prev * (W + 3),
                         Umber.CopyWithNewOpacity(A), Umber.CopyWithNewOpacity(0));
                Ink.Quad(P + Prev * W, Q + D * W, Q, P, Cream.CopyWithNewOpacity(A), Ochre.CopyWithNewOpacity(A));
            }
            Prev = D;
        }

        for (int32 Side : {-1, 1})
        {
            const FVector Fist = Side < 0 ? Near : Far;
            const FVector Out = X * Side;
            if (Flash > 0)
            {
                Glow.Disc(Fist, X * 17, Y * 7, Ochre.CopyWithNewOpacity(.95f * Flash), FLinearColor::Transparent, 12);
                Glow.Disc(Fist, X * 10, Y * 2.4, Cream.CopyWithNewOpacity(Flash), FLinearColor::Transparent, 10);
                for (int32 J = 0; J < 3; ++J)
                {
                    const FVector Base = Fist + Out * (2 + 3 * J + 3 * (1 - Flash));
                    const FVector Tip = Base + (Out * (6 + 4 * J) + Y * (16 - 7 * J + Side * (1 - J))) * (.6 + .4 * Flash);
                    const FVector W = (Out - Y) * (1.65 * Flash);
                    Glow.Quad(Base - W, Base + W, Tip, Tip, Cream.CopyWithNewOpacity(Flash),
                              Ochre.CopyWithNewOpacity(.28f * Flash));
                }
            }

            // Low sand plumes and faceted chips with staggered ballistic arcs.
            for (int32 J = 0; J < 4; ++J)
            {
                const float Seed = FMath::Frac(.37f * J + (Side > 0 ? .23f : 0.f));
                const FVector Dust = Fist + Out * (4 + J * 3 + Travel * (9 + 10 * Seed)) + Y * (1 + T * (3 + J));
                const float Width = (2 + Travel * 8) * (1 - .35f * Seed);
                Ink.Disc(Dust, Out * Width, Y * (Width * .72), FLinearColor(.75f, .48f, .24f, .83f * Fade),
                         FLinearColor(.45f, .22f, .09f, 0), 8);
                const float Life = FMath::Min(1.f, T * (1 + .55f * Seed));
                const float A = FMath::Min(1.f, (1 - Life) * 4);
                if (A <= 0)
                    continue;
                const FVector Stone = Fist + Out * (3 + Seed * 6 + Life * (10 + J * 7))
                                      + Y * (2 + 4 * Life * (1 - Life) * (7 + Seed * 13));
                float S, C;
                FMath::SinCos(&S, &C, Seed * PI + Life * 5);
                const float Size = (.82f + Seed) * A;
                const FVector U = (Out * C + Y * S) * Size, V = (Y * C - Out * S) * (Size * 1.35);
                const auto Top = Stone + V, Corner = Stone + U + V * .5;
                Ink.Quad(Top, Corner, Stone - V - U * .2, Stone - U * 1.3,
                         FLinearColor(.32f, .17f, .09f, A), Umber.CopyWithNewOpacity(A));
                Ink.Quad(Top, Corner, Stone, Stone - U * 1.3,
                         FLinearColor(.94f, .62f, .31f, A), Ochre.CopyWithNewOpacity(.6f * A));
            }
        }
    }
};
} // namespace ZGame
