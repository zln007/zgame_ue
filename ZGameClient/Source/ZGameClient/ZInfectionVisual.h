#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
struct FInfectionVisual
{
    float Age = 0, Strength = 0, Pulse = 0;

    static FInfectionVisual Sample(const FInfection& Dot, int32 NowMs)
    {
        if (Dot.Start < 0 || NowMs < Dot.Start * BattleTime::Ms || NowMs >= Dot.Until * BattleTime::Ms)
            return {};
        const int32 Ms = NowMs - Dot.Start * BattleTime::Ms;
        const float Age = Ms * .001f;
        const float Left = (Dot.Until * BattleTime::Ms - NowMs) * .001f;
        const float Fade = FMath::SmoothStep(0.f, .18f, Age) * FMath::SmoothStep(0.f, .24f, Left);
        return {Age, Fade, 1.f - FMath::SmoothStep(0.f, .38f, (Ms % 1000) * .001f)};
    }

    FLinearColor Tint(FLinearColor Body, bool Frozen) const
    {
        // Leave dark values for the chartreuse veins, including on white armor.
        return FMath::Lerp(Body, FLinearColor(.31f, .62f, .105f), Strength * (Frozen ? .38f : .92f));
    }

    // Sample the current sprite's alpha in the rim pass. Work in unmirrored sprite
    // coordinates so each vein stays inside the pose and switches sides with the fighter.
    void Wash(FSurface& Mask, const FAtlasRect& Rect, FVector Base, FVector Across, FVector Height,
              bool Flip, bool Frozen) const
    {
        if (Strength <= 0)
            return;
        const float Alpha = Strength * (Frozen ? .38f : 1.f);
        Mask.Plate(Base, Across, Height, Rect, FLinearColor(.09f, .24f, .004f, .24f * Alpha), Flip,
                   FLinearColor(.155f, .005f, .28f, .42f * Alpha));

        // Forked fissures stay faintly visible between pulses. A bright front climbs
        // from the boots to the helmet once per damage tick, with no reset on refresh.
        const float Front = FMath::Frac(Age) * 1.55f - .14f;
        const FVector Axis = Flip ? -Across : Across;
        const FVector Normal = Height.Cross(Across).GetSafeNormal();
        auto Vertex = [&](FVector2D P, float Opacity)
        {
            const double X = P.X, Y = P.Y;
            // Match Plate's half-texel inset exactly, even for a cropped or mirrored frame.
            const FVector2D Pixel(.5 + X * (Rect.Size.X - 1), .5 + (1 - Y) * (Rect.Size.Y - 1));
            const FVector2D UV = (Rect.Pixel + Pixel) * Rect.Texel;
            const float Flash = FMath::Max(0.f, 1.f - 4.f * FMath::Abs(float(Y) - Front));
            const auto Color = FLinearColor(.46f, 1.f, .008f, Opacity * Alpha * (.52f + .42f * Flash + .06f * Pulse));
            return Mask.Add(Base + Axis * (X - .5) + Height * Y, Color, UV, Normal);
        };
        // Fade both edges to transparent so a thin vein doesn't flicker at normal zoom.
        auto Vein = [&](FVector2D A, FVector2D B, float Start, float End)
        {
            const auto D = (B - A).GetSafeNormal();
            const FVector2D N(D.Y, -D.X);
            for (int32 Sign : {-1, 1})
            {
                const int32 I = Vertex(B, 1);
                Vertex(A, 1);
                Vertex(A + N * (Sign * (.004f + Start * 1.8f)), 0);
                Vertex(B + N * (Sign * (.004f + End * 1.8f)), 0);
                Mask.Face(I, I + 2, I + 1);
                Mask.Face(I, I + 3, I + 2);
            }
        };
        Vein({.30,.03}, {.38,.24}, .003f, .020f);
        Vein({.38,.24}, {.29,.37}, .020f, .014f);
        Vein({.29,.37}, {.46,.53}, .014f, .003f);
        Vein({.29,.37}, {.14,.46}, .012f, .001f);
        Vein({.38,.24}, {.56,.32}, .013f, .001f);
        Vein({.79,.24}, {.63,.47}, .003f, .014f);
        Vein({.63,.47}, {.73,.62}, .014f, .003f);
        Vein({.63,.47}, {.56,.54}, .011f, .001f);
        Vein({.58,.54}, {.43,.71}, .002f, .018f);
        Vein({.43,.71}, {.51,.79}, .018f, .014f);
        Vein({.51,.79}, {.38,.98}, .014f, .003f);
        Vein({.43,.71}, {.25,.75}, .012f, .002f);
        Vein({.51,.79}, {.64,.87}, .011f, .001f);
    }

    void Draw(FSurface& Ink, FSurface& Glow, FVector Foot, FVector X, FVector Y, int32 Serial, bool Mobile) const
    {
        if (Strength <= 0)
            return;
        const float Phase = FMath::Frac(FMath::Max(0, Serial) * .618034f);
        const FLinearColor Forest(.003f, .064f, .017f), Emerald(.026f, .72f, .082f), Lime(.53f, 1.f, .072f);
        // Stagger two rising wisps. Only one fully formed skull is visible at a time.
        for (int32 Side : {-1, 1})
        {
            const float Life = FMath::Frac(Age * .5f + Phase + (Side > 0 ? .5f : 0.f));
            const float Fade = Strength * FMath::Min3(1.f, 5 * Life, (1 - Life) * 4);
            const FVector R = X * Side;
            const float Wave = 2 * PI * (Life + Phase);
            auto Path = [&](float T)
            {
                const float Bend = FMath::Sin(Wave + 5 * T);
                return Foot + R * (16 + 16 * T + 4 * Bend) + Y * (4 + (15 + 45 * Life) * T);
            };
            const int32 Steps = Mobile ? 5 : 8;
            FVector Prev = Path(0), Width = FVector::ZeroVector;
            for (int32 I = 1; I <= Steps; ++I)
            {
                const float T = float(I) / Steps;
                const FVector P = Path(T), W = R * ((4.4f + Pulse) * FMath::Sin(PI * T));
                Ink.Quad(Prev - Width, P - W, P + W, Prev + Width,
                         Forest.CopyWithNewOpacity(Fade * .82f), Emerald.CopyWithNewOpacity(Fade * .74f));
                Glow.Quad(Prev - Width * .35, P - W * .35, P + W * .35, Prev + Width * .35,
                          Emerald.CopyWithNewOpacity(Fade * .32f), Lime.CopyWithNewOpacity(Fade * .18f));
                Prev = P;
                Width = W;
            }
            // Angular fragments peel off the trail to distinguish infection from poison bubbles.
            for (int32 I = 0; I < (Mobile ? 2 : 4); ++I)
            {
                const float T = FMath::Frac(Life * 2 + I * .317f);
                const float K = Fade * FMath::Sin(PI * T);
                const auto P = Path(.18f + .82f * T) + R * ((I % 2 ? -1 : 1) * (6 + 6 * T));
                const auto W = R * (2.3f * K), H = (Y - R * .4) * (4 * K);
                Ink.Quad(P + H, P + W, P - H, P - W * .67, Lime, Emerald);
            }
            const float A = Fade * FMath::SmoothStep(.12f, .33f, Life) * (1 - FMath::SmoothStep(.73f, .97f, Life));
            if (A <= 0)
                continue;
            const auto P = Path(1);
            const float Size = (.84f + .16f * Pulse) * (.78f + .22f * A);
            const auto W = X * Size, H = Y * Size;
            Skull(Ink, Glow, P, W, H, A);
        }
    }

    static void Skull(FSurface& Ink, FSurface& Glow, FVector P, FVector W, FVector H, float A)
    {
        const FLinearColor Edge(.002f, .026f, .008f, A), Bone(.53f, 1.f, .072f, A);
        const FLinearColor Jaw(.02f, .64f, .094f, A), Eye(.92f, 1.f, .26f, A);
        Glow.Disc(P, W * 17, H * 16, FLinearColor(.12f, 1.f, .04f, .60f * A), FLinearColor::Transparent, 10);
        Ink.Disc(P, W * 10, H * 8.9, Edge, Edge, 12);
        Ink.Disc(P + H, W * 8.5, H * 7.1, Bone, Jaw, 12);
        Ink.Quad(P - W * 6 - H * 3, P + W * 6 - H * 3, P + W * 5 - H * 11, P - W * 5 - H * 11, Edge, Edge);
        for (int32 I : {-1, 0, 1})
        {
            const auto Tooth = P + W * (I * 3) - H * 3;
            Ink.Quad(Tooth - W * 1.55, Tooth + W * 1.55, Tooth + W - H * 6.5, Tooth - W - H * 6.5, Jaw, Bone);
        }
        for (int32 Sign : {-1, 1})
        {
            const auto D = W * Sign;
            Ink.Quad(P + D * .5, P + D * 7 + H * 2.3, P + D * 6 - H * 3.4, P + D * 1.8 - H * 4.7, Edge, Edge);
            Ink.Quad(P + D * 2 - H, P + D * 6 + H * .5, P + D * 5 - H * 2.4, P + D * 2.8 - H * 3, Eye, Eye);
        }
    }
};
}
