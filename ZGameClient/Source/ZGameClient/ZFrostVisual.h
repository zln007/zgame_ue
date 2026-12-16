#pragma once

#include "ZBoardSurface.h"
#include "ZCombatVisual.h"

namespace ZGame
{
// The same translucent faces form the standing ice and the fragments on release.
// X and Y are one design pixel along the unit's billboard axes.
struct FFrostPaint
{
    FSurface& Ink;
    FVector X, Y;

    void Crystal(FVector Root, FVector Axis, FVector HalfWidth, float Alpha) const
    {
        const auto Tip = Root + Axis;
        const auto L = Root + Axis * .62 - HalfWidth * .92;
        const auto R = Root + Axis * .74 + HalfWidth * .79;
        const auto Ridge = Root + Axis * .52 - HalfWidth * .19;
        const auto Foot = Root - HalfWidth * .16;
        const FLinearColor Snow(.84, 1, 1, Alpha), Sky(.19, .79, .98, Alpha), Blue(.035, .33, .77, Alpha);
        const FLinearColor Deep(.012, .155, .43, Alpha * .72f);
        Ink.Quad(L, Ridge, Foot, Root - HalfWidth + Axis * .09, Sky, Blue);
        Ink.Quad(Ridge, R, Root + HalfWidth + Axis * .15, Foot, Blue, Deep);
        Ink.Quad(Tip, L, Ridge, R, Snow, Sky);
        Ink.Quad(Tip, L, L + HalfWidth * .23, Tip - Axis * .14, Snow, Snow);
        Ink.Quad(Ridge, Ridge + HalfWidth * .18, Foot + Axis * .07, Foot, Snow, Sky);
    }

    void Freeze(FVector Front, FVector Rear, const FFrostVisual& V, int32 Serial, float Time) const
    {
        if (V.Front <= 0)
            return;
        // A low, curved footprint grows outwards before the upper edge closes over the shins.
        const float Width = FMath::Sqrt(V.Front), A = FMath::Min(1.f, V.Front * 4);
        const FVector Side = X * (Serial & 1 ? Width : -Width);
        Ink.Disc(Front, Side * 31, Y * (7 * Width), FLinearColor(.008, .105, .23, A * .95f),
                 FLinearColor::Transparent, 12);
        if (V.Back > 0)
        {
            const float Height = 33 + (Serial % 5) * 1.6f;
            Crystal(Rear - Side * 15 + Y * 2, (Y * Height - Side * 9) * V.Back, Side * 6, A);
            Crystal(Rear + Side * 15 + Y, (Y * 26 + Side * 12) * V.Back, Side * 5, A);
        }

        // Adjacent panels share their sloping top and bottom edges. Keep the centre clear
        // enough to see the pose, with darker refraction at the contact and bright broken rims.
        struct FEdge { float BaseX, BaseY, TopX, TopY; };
        constexpr FEdge Edges[] = {
            {-22, 2, -20, 11}, {-15, -1, -16, 15}, {-4, -3.8f, -8, 19},
            {3, -3, -1, 11}, {12, -2, 9, 13}, {20, 1, 16, 9}
        };
        const FLinearColor Faces[] = {
            {.08, .5, .79, .8f * A}, {.37, .87, .98, .68f * A}, {.12, .65, .94, .43f * A},
            {.38, .86, 1, .58f * A}, {.04, .41, .77, .78f * A}
        };
        static_assert(UE_ARRAY_COUNT(Edges) == UE_ARRAY_COUNT(Faces) + 1);
        const FLinearColor Deep(.014, .23, .59, A * .68f), White(.75, 1, 1, A * .94f);
        auto Base = [&](const FEdge& E) { return Front + Side * E.BaseX + Y * (Width * E.BaseY); };
        auto Top = [&](const FEdge& E) { return Front + Side * E.TopX + Y * (V.Front * E.TopY); };
        for (int32 I = 0; I < UE_ARRAY_COUNT(Faces); ++I)
        {
            const auto L = Top(Edges[I]), R = Top(Edges[I + 1]);
            const auto B = Base(Edges[I]), C = Base(Edges[I + 1]);
            Ink.Quad(L, R, C, B, Faces[I], Deep);
            Ink.Quad(L, R, FMath::Lerp(R, C, .06), FMath::Lerp(L, B, I % 2 ? .18 : .09), White, Faces[I]);
        }
        const auto Chip = [&](float U, float H, float Lean, float Radius, float Rise)
        {
            const auto Root = Front + Side * U - Y * ((3.6 - FMath::Abs(U) * .14) * Width);
            Crystal(Root, (Y * H + Side * Lean) * Rise, Side * Radius, A);
        };
        Chip(-16, 26, -5, 5.8f, V.Front);
        Chip(15, 17, 7, 5.2f, V.Front);
        Chip(7, 10, 2, 4.7f, V.Back);
        Chip(-12, 7, -5, 3.7f, V.Back);

        // Scattered slivers break up the contact line, fading into the ground on either side.
        if (V.Back > 0)
        {
            const FVector H = Y * V.Back;
            const FLinearColor Frost(.38, .86, 1, .86f * V.Back);
            const auto Sliver = [&](float U, float VOffset, float Radius)
            {
                const auto P = Front + Side * U + H * VOffset;
                Ink.Quad(P - Side * Radius, P + H * (.73 * Radius), P + Side * (.84 * Radius),
                         P - H * (.32 * Radius), White, Frost);
            };
            Sliver(-23, .6f, 3.2f);
            Sliver(-18, -2, 1.7f);
            Sliver(-5, -3.2f, 2.8f);
            Sliver(12, -2.5f, 2.1f);
            Sliver(19, -.3f, 3.5f);
            Sliver(25, -1, 1.6f);
        }

        const float Glint = V.Back * FMath::SmoothStep(.9f, 1.f, FMath::Sin(Time * 4.3f + Serial * 2.4f));
        if (Glint > 0)
        {
            const auto P = Top(Edges[2]);
            const auto W = White.CopyWithNewOpacity(Glint);
            Ink.Quad(P - X * 4, P + Y * .72, P + X * 4, P - Y * .72, W, W);
            Ink.Quad(P - Y * 5, P + X * .72, P + Y * 5, P - X * .72, W, W);
        }
    }

    void Shatter(FVector Foot, int32 AgeMs, int32 Seed) const
    {
        const float T = FMath::Clamp(float(AgeMs) / FIceShatter::DurationMs, 0.f, 1.f);
        const float A = 1 - FMath::SmoothStep(.26f, 1.f, T);
        for (int32 I = 0; I < 8; ++I)
        {
            const float Side = I % 2 ? 1.f : -1.f;
            const float Phase = Seed * .17f + I * 2.4f;
            const float Span = 18 + 11 * FMath::Sin(Phase);
            const float Rise = 14 + 6 * FMath::Cos(Phase);
            const float Lift = (1 - T) * (5 + (I * 7 % 13) + 4 * Rise * T);
            const FVector P = Foot + X * (Side * (3 + (I / 2) * 5 + Span * T)) + Y * Lift;
            const float Angle = Side * (T * (4 + I * .55f) + .35f);
            const auto Axis = Y * FMath::Cos(Angle) + X * FMath::Sin(Angle);
            const auto Cross = X * FMath::Cos(Angle) - Y * FMath::Sin(Angle);
            const float Length = (6 + I % 3 * 3) * (1 - .6f * T);
            Crystal(P - Axis * (Length * .5), Axis * Length, Cross * (Length * .32), A);
        }
    }
};
}
