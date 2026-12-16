#pragma once

#include "ZInfectionVisual.h"

namespace ZGame
{
// Only the presentation waits for contact. The new soldier already has its own
// serial, position, animation and AI, all of which continue while it materializes.
struct FZombieTurn
{
    static float Reveal(int32 AgeMs)
    {
        return FMath::SmoothStep(270.f, 600.f, float(AgeMs));
    }

    // Feather the leading edge through the live pose. Both strips share the same
    // texel boundary, so the rising light never leaves a straight cut across the face.
    static void Emerge(FSurface& Sprite, FSurface& Mask, const FAtlasRect& Rect, FVector Base,
                       FVector Across, FVector Height, bool Flip, FLinearColor Body, float Rise)
    {
        const double Front = Rise * 1.28;
        const double Solid = FMath::Max(0., Front - .28);
        const double Top = FMath::Min(1., Front);
        const auto Tint = FMath::Lerp(FLinearColor(.04f, .49f, .07f), Body, Rise);
        auto Band = [&](FSurface& Layer, double Low, double High, FLinearColor Upper, FLinearColor Lower)
        {
            if (High <= Low)
                return;
            const auto Part = Rect.Part(0, (1 - High) * (Rect.Size.Y - 1), Rect.Size.X,
                                        1 + (High - Low) * (Rect.Size.Y - 1));
            Layer.Plate(Base + Height * Low, Across, Height * (High - Low), Part, Upper, Flip, Lower);
        };
        const auto Edge = Tint.CopyWithNewOpacity(float((Front - Top) / .28));
        Band(Sprite, 0, Solid, Tint, (Tint * .85f).CopyWithNewOpacity(1));
        Band(Sprite, Solid, Top, Edge, Tint.CopyWithNewOpacity(float((Front - Solid) / .28)));
        const FLinearColor Light(.32f, 1, .028f, FMath::Sin(Rise * PI) * .8f);
        Band(Mask, 0, Solid, Light, FLinearColor::Transparent);
        Band(Mask, Solid, Top, FLinearColor::Transparent, Light);
    }

    // Consume the victim from the extremities toward the chest, using the actual
    // last pose. Each strip keeps its original pixel scale and atlas coordinates.
    static void Dissolve(FSurface& Ink, FSurface& Mask, const FUnitPicture& Old, FVector Center,
                         FVector X, FVector Y, double Scale, int32 AgeMs, bool Mobile)
    {
        if (AgeMs >= 245)
            return;
        const auto& Rect = Old.Frame;
        const double Pixel = Old.PixelScale * Scale;
        const float T = FMath::SmoothStep(60.f, 245.f, float(AgeMs));
        const float Flash = FMath::SmoothStep(0.f, 70.f, float(AgeMs));
        const float A = 1.f - FMath::SmoothStep(.42f, 1.f, T);
        const int32 Count = T == 0 ? 1 : Mobile ? 7 : 12;
        const auto Dark = FMath::Lerp(FLinearColor(.37f,.78f,.15f), FLinearColor(.012f,.15f,.035f), Flash);
        const auto UVSize = Rect.Size - FVector2D(1, 1);
        const auto Normal = Y.Cross(X).GetSafeNormal();
        auto Row = [&](int32 I)
        {
            const double V = double(I) / Count;
            const double Cut = T * (1 + FMath::Abs(V - .51) + .13 * FMath::Sin(2.4 * I));
            return FVector2D(.5 * FMath::Max(0., 1 - Cut), V);
        };
        auto Vertex = [&](FVector2D Edge, int32 Side)
        {
            const double U = Side * Edge.X;
            const auto UV = (Rect.Pixel + FVector2D(.5, .5) +
                UVSize * FVector2D(.5 + (Old.Mirrored ? -U : U), Edge.Y)) * Rect.Texel;
            const auto P = Center + X * (Rect.Size.X * U * Pixel) + Y * (Rect.Size.Y * (.5 - Edge.Y) * Pixel);
            Ink.Add(P, Dark.CopyWithNewOpacity(A), UV, Normal);
            Mask.Add(P, FLinearColor(.18f, .80f, .018f, A * Flash * (.24f + .30f * T)), UV, Normal);
        };
        FVector2D Top = Row(0);
        for (int32 I = 1; I <= Count; ++I)
        {
            const FVector2D Bottom = Row(I);
            if (Top.X + Bottom.X > 0)
            {
                Vertex(Top, -1);
                Vertex(Bottom, -1);
                Vertex(Bottom, 1);
                Vertex(Top, 1);
                for (auto* Layer : {&Ink, &Mask})
                {
                    const int32 K = Layer->P.Num() - 4;
                    Layer->Face(K, K + 2, K + 1);
                    Layer->Face(K, K + 3, K + 2);
                }
            }
            Top = Bottom;
        }
        if (T < .45f)
        {
            const FVector H = Y * (Rect.Size.Y * Pixel);
            const FInfectionVisual Crack{.38f, 1 - T / .45f, Flash};
            Crack.Wash(Mask, Rect, Center - H * .5, X * (Rect.Size.X * Pixel), H, Old.Mirrored, false);
        }
    }

    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;

    void Draw(FVector From, FVector Foot, int32 Serial, int32 AgeMs) const
    {
        if (AgeMs < 0 || AgeMs >= FUnitDeath::ConversionMs)
            return;
        const float Ms = float(AgeMs);
        const float Seed = FMath::Frac(Serial * .618034f);
        const FLinearColor Green(.034f, .77f, .065f), Lime(.59f, 1.f, .04f), Bone(.91f, 1.f, .43f);
        const FLinearColor Deep(.002f, .055f, .018f);
        const FVector Core = Foot + Y * 21;
        auto Light = [&](FVector P, float W, float H, float A)
        {
            Glow.Disc(P, X * W, Y * H, Green.CopyWithNewOpacity(A), FLinearColor::Transparent, 10);
        };
        // Curled streams carry the infection across the formation boundary. They
        // follow the actual new foot, including a redirect from an occupied building.
        if (Ms < 440)
        {
            Light(From, 30, 38, .32f * (1 - FMath::SmoothStep(38.f, 260.f, Ms)));
            const int32 Strands = Mobile ? 2 : 3;
            for (int32 S = 0; S < Strands; ++S)
            {
                const float Angle = (Seed + float(S) / Strands) * 2 * PI;
                const float T = FMath::Clamp((Ms - S * 21) / 380.f, 0.f, 1.f);
                FVector Prev, LastWidth;
                const int32 Steps = Mobile ? 8 : 13;
                for (int32 I = 0; I <= Steps; ++I)
                {
                    const float V = float(I) / Steps;
                    const float U = FMath::Clamp(1.5f * T - .5f * (1 - V), 0.f, 1.f);
                    const float Arc = FMath::Sin(U * PI);
                    const float Twist = Angle + 5.4f * U;
                    const FVector P = FMath::Lerp(From, Core, U) +
                        (X * (13 * FMath::Sin(Twist)) + Y * (18 + 20 * FMath::Cos(Twist))) * Arc;
                    const FVector W = (X * FMath::Cos(Twist) + Y) * (3.4f * FMath::Sin(PI * V) * Arc);
                    if (I)
                    {
                        Ink.Quad(Prev - LastWidth, P - W, P + W, Prev + LastWidth,
                                 Deep.CopyWithNewOpacity(.85f), Green.CopyWithNewOpacity(.9f));
                        Glow.Quad(Prev, P, P + W * .48, Prev + LastWidth * .48, Lime, Green);
                    }
                    Prev = P;
                    LastWidth = W;
                }
            }
            FRandomStream Spores(Serial ^ 0x3b17);
            for (int32 I = 0; I < (Mobile ? 14 : 26); ++I)
            {
                const float Lag = Spores.FRandRange(0, 128), Speed = Spores.FRandRange(245, 310);
                const float Angle = Spores.FRand() * 2 * PI + Ms * .008f;
                const float Scatter = Spores.FRandRange(.35f, 1.15f), Size = Spores.FRandRange(1.1f, 3.1f);
                const float T = (Ms - Lag) / Speed;
                if (T < 0 || T > 1)
                    continue;
                const FVector Drift = (X * (26 * FMath::Cos(Angle)) + Y * (36 * FMath::Sin(Angle))) * Scatter;
                const FVector P = FMath::Lerp(From, Core, T) + Drift * (1 - T) + Y * (18 * FMath::Sin(T * PI));
                const float R = Size * FMath::Sin(PI * T);
                Ink.Quad(P + Y * (1.5 * R), P + X * R, P - Y * R, P - X * R, I % 3 ? Lime : Bone, Green);
                if (I % 3 == 0)
                    Light(P, R * 3, R * 3, .45f);
            }
        }

        // The seal opens under the feet, then breaks outwards into hooked shards.
        const float Rise = Reveal(AgeMs);
        const float Open = FMath::SmoothStep(130.f, 360.f, Ms);
        const float Fade = 1 - FMath::SmoothStep(530.f, float(FUnitDeath::ConversionMs), Ms);
        if (Open <= 0)
            return;
        const float Radius = 8 + 22 * Open + 14 * (1 - Fade);
        const float Power = Fade * Open;
        const FVector Base = Foot + Y * 2;
        Light(Base, 40, 11, Power * .36f);
        Ink.Disc(Base, X * Radius, Y * (.24f * Radius), Deep.CopyWithNewOpacity(.82f * Power),
                 Green.CopyWithNewOpacity(.04f * Power), 18);
        for (int32 I = 0; I < 24; ++I)
        {
            const float Angle = I * (PI / 12) + Ms * .0032f;
            const FVector D = X * FMath::Cos(Angle) + Y * (.24f * FMath::Sin(Angle));
            const FVector N = Y * (.24f * FMath::Cos(Angle)) - X * FMath::Sin(Angle);
            const FVector P = Base + D * Radius;
            const auto Tip = P + D * (I % 4 ? 1 : 8) - N * 3;
            Ink.Quad(P - N * 4, Tip, P + N * 4, P - D * 4,
                     Lime.CopyWithNewOpacity(Power), Deep.CopyWithNewOpacity(Power));
        }

        // A single recognizable infection skull rises with the leading edge.
        const float Sigil = Open * (1 - FMath::SmoothStep(360.f, 555.f, Ms));
        if (Sigil > 0)
        {
            const auto Skull = Core + Y * (9 * Open + 32 * Rise);
            const float Size = 1.9f * FMath::Sqrt(Sigil);
            FInfectionVisual::Skull(Ink, Glow, Skull, X * Size, Y * Size, Sigil);
        }
        if (Ms < 295)
            return;
        const float Burst = FMath::Clamp((Ms - 295) / 555.f, 0.f, 1.f);
        const float Sweep = FMath::Sin(Rise * PI);
        Light(Base + Y * (65 * Rise), 34, 10, .56f * Sweep);
        FRandomStream Chips(Serial ^ 0x171d);
        for (int32 I = 0; I < (Mobile ? 10 : 18); ++I)
        {
            const float Start = Chips.FRandRange(0, .38f), Reach = Chips.FRandRange(50, 110);
            const float Spread = Chips.FRandRange(12, 28), Scale = Chips.FRandRange(.4f, 1.1f);
            const float T = FMath::Clamp((Burst - Start) * 1.5f, 0.f, 1.f);
            const float Side = I % 2 ? -1.f : 1.f;
            const FVector P = Base + X * (Side * (Spread + T * 14)) + Y * (T * Reach - 46 * T * T);
            const float R = FMath::Sin(PI * T) * Fade * Scale;
            const FVector W = X * (2.3 * R);
            const FVector H = (Y + X * (Side * (.35 + T))) * ((7 - T * 4) * R);
            Ink.Quad(P + H, P + W, P - H, P - W, Lime.CopyWithNewOpacity(Fade), Green.CopyWithNewOpacity(Fade));
            if (I % 3 == 0)
                Light(P, R * 7, R * 11, .62f * Fade);
        }
    }
};
}
