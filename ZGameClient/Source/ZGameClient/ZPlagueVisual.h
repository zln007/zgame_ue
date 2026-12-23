#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Trait 1039 marks the carrier. The occupied hex and its neighbors, not this
// compact footprint, determine which soldiers get Buff 105.
struct FPlagueVisual
{
    static constexpr int32 PeriodMs = 2250;

    static void Draw(FSurface& Ground, FSurface& Glow, FVector Foot, FVector Eye, FVector Right, FVector Up,
                     float Scale, int32 NowMs, int32 Serial, bool Mobile)
    {
        if (Up.X <= UE_SMALL_NUMBER || Eye.Z <= Foot.Z)
            return;
        constexpr float Tau = 2 * PI;
        const int32 Clock = (NowMs % PeriodMs + PeriodMs) % PeriodMs; // Includes the negative countdown.
        const float Phase = FMath::Frac(Clock / float(PeriodMs) + FMath::Frac(Serial * .618034f));
        const float Wave = Phase * Tau;
        const float Pulse = .5f - .5f * FMath::Cos(Wave * 2);
        const FVector X = Right * Scale, Y = Up * Scale;
        // Keep the seal on the ground. Compensate for foreshortening at the low HD camera.
        const FVector Depth = FVector::ForwardVector * (Scale * .41 / Up.X);
        const FVector Center = Foot + Depth * 3;
        const FLinearColor Ink(.004f, .024f, .018f, .96f), Jade(.012f, .42f, .076f, .92f);
        const FLinearColor Lime(.49f, 1, .035f), Bone(.9f, 1, .33f);
        const float Radius = 45.f + Pulse * 1.4f;

        // Six hooked teeth chase one another. Share each radial profile between
        // adjacent slices, including the seam, so the soft wash and sharp rim meet.
        const int32 Steps = Mobile ? 6 : 10;
        const int32 Count = Steps * 6;
        const int32 First = Ground.P.Num();
        for (int32 I = 0; I < Count; ++I)
        {
            const float A = I * Tau / Count - Wave / 6;
            float S, C;
            FMath::SinCos(&S, &C, A);
            const FVector D = X * C + Depth * S;
            const float T = (I % Steps) / float(Steps);
            const float Fang = FMath::Cube(1 - T) * 9;
            const float Glint = .5f + .5f * FMath::Cos(A * 3 - Wave);
            const float Inner = Radius - 10 + 1.7f * FMath::Sin(6 * A - Wave);
            const float Outer = Radius + Fang;
            const auto Light = FMath::Lerp(Jade, Lime, Glint);
            const int32 Start = Ground.Add(Center + D * 14, Jade.CopyWithNewOpacity(0));
            Ground.Add(Center + D * Inner, Jade.CopyWithNewOpacity(.31f + .16f * Pulse));
            Ground.Add(Center + D * (Inner + 1.4f), Light);
            Ground.Add(Center + D * (Inner + 2.6f), Ink);
            Ground.Add(Center + D * (Radius - 3), Ink);
            Ground.Add(Center + D * (Radius - 1), FMath::Lerp(Lime, Bone, Glint));
            Ground.Add(Center + D * (Radius + Fang * .32f), Light);
            Ground.Add(Center + D * Outer, Jade);
            Ground.Add(Center + D * (Outer + 1.6f), Ink);
            Ground.Add(Center + D * (Outer + 3), Jade.CopyWithNewOpacity(.42f));
            Ground.Add(Center + D * (Outer + 9), Jade.CopyWithNewOpacity(0));
            const int32 Stride = Ground.P.Num() - Start;
            const int32 Prev = I ? Start - Stride : First + (Count - 1) * Stride;
            for (int32 J = 1; J < Stride; ++J)
            {
                Ground.Face(Prev + J - 1, Prev + J, Start + J);
                Ground.Face(Prev + J - 1, Start + J, Start + J - 1);
            }
        }
        for (int32 I = 0; I < 12; ++I)
        {
            const float A = I * Tau / 12 - Wave / 6 + .17f;
            float S, C;
            FMath::SinCos(&S, &C, A);
            const FVector D = X * C + Depth * S;
            const FVector V = Depth * C - X * S;
            const FVector P = Center + D * (Radius - 5);
            Ground.Quad(P + V * 5, P + D * 2.5, P - V * 5, P - D * 2.5, Lime, Jade);
            if (I % 2 == 0)
                Ground.Quad(P + V * 2, P + D * 1.2, P - V * 2, P - D * 1.2, Ink, Ink);
        }

        // A single front-facing skull stays upright as the teeth rotate under it.
        // Lift along the view ray so the lower jaw clears the tile at both camera pitches.
        const FVector Front = Center - Depth * (Radius - 5);
        const FVector Seal = Front + (Eye - Front) * (9 * Scale / (Eye.Z - Front.Z));
        Ground.Disc(Seal, X * 8.6, Y * 8, Ink, Ink, 12);
        Ground.Disc(Seal + Y * 1.4, X * 6.5, Y * 5.5, Bone, Lime, 12);
        for (int32 Side : {-1, 1})
        {
            const FVector R = X * Side;
            Ground.Quad(Seal + R * 4, Seal + R * 1.6, Seal + R * 1.6 - Y * 6, Seal + R * 3.7 - Y * 5.4, Bone, Lime);
            Ground.Quad(Seal + R * 5 + Y * 1.6, Seal + R * .7 - Y * .1,
                        Seal + R * 1.8 - Y * 2.7, Seal + R * 4.5 - Y * 2, Ink, Ink);
        }
        Ground.Quad(Seal - X - Y * 3, Seal + X - Y * 3, Seal + X - Y * 6.5, Seal - X - Y * 6.5, Bone, Lime);

        // Short, curling wisps peel off the sides. Leave the face and feet clear.
        for (int32 I = 0; I < (Mobile ? 4 : 8); ++I)
        {
            const float Seed = FMath::Frac(I * .381966f);
            const float Life = FMath::Frac(Phase * 2 + I * .237f);
            const float Fade = FMath::Sin(PI * Life);
            const FVector R = I % 2 ? X : -X;
            const FVector Root = Center + R * (34 + 10 * Seed) + Depth * (21 * FMath::Cos(Seed * Tau));
            const FVector Base = Root + Y * (Life * 9);
            const int32 Sections = Mobile ? 4 : 6;
            FVector Tip = Base;
            // Lift along the eye ray to keep the entire glow above the tile without moving its projected center.
            const double Lift = FMath::Max(0., Foot.Z + 11 * Y.Z - Base.Z);
            const double GlowScale = FMath::Max(0., 1. - Lift / FMath::Max(1.e-6, Eye.Z - Base.Z));
            Glow.Disc(Eye + (Base - Eye) * GlowScale, R * (14 * GlowScale), Y * (11 * GlowScale),
                      Jade.CopyWithNewOpacity(.48f * Fade), FLinearColor::Transparent, 8);
            for (int32 J = 0; J <= Sections; ++J)
            {
                const float T = J / float(Sections);
                const float Drift = FMath::Sin(Seed * Tau + T * 6 - Life * 5);
                Tip = Base + R * (T * 4 + Drift * (2 + T * 3)) + Y * (T * (13 + 9 * Seed + 5 * Life));
                const FVector W = R * (Fade * (1 - T) * (5 + 3 * Seed));
                const float Alpha = Fade * FMath::Max(0.f, FMath::Sin(PI * T));
                const int32 K = Ground.Add(Tip - W, Ink.CopyWithNewOpacity(.63f * Alpha));
                Ground.Add(Tip + W, Lime.CopyWithNewOpacity(.86f * Alpha));
                if (J)
                {
                    Ground.Face(K - 2, K - 1, K);
                    Ground.Face(K - 1, K + 1, K);
                }
            }
            const FVector Drop = Tip + R * 2;
            const float Size = (1.6f + Seed * 1.4f) * Fade;
            Ground.Disc(Drop, R * Size, Y * Size, Lime, Ink, 8);
            Ground.Disc(Drop + (Y - R) * (.24 * Size), R * (.53 * Size), Y * (.53 * Size), Bone, Lime, 6);
        }
    }
};
}
