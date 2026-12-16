#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Both furnace halls use the same 256 px plate and gate. Keep the effects on
// the plate axes through mirroring, damage shake and construction bounce.
inline void DrawFoundryLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror,
                             bool Advanced, int32 Cell, float Time, float Alpha, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0.f)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const FLinearColor Fire(1.f, .21f, .018f), Honey(1.f, .49f, .06f), Gold(1.f, .83f, .31f);
    const auto Glow = [&](FVector P, float W, float H, FLinearColor Tint, float Power)
    {
        Light.Disc(P, X * W, Y * H, Tint.CopyWithNewOpacity(Alpha * Power),
                   Tint.CopyWithNewOpacity(0), Mobile ? 7 : 11);
    };
    const auto Spark = [&](FVector P, float Width, float Height, float Heat)
    {
        const FVector A = X * Width, B = Y * Height;
        Light.Quad(P + B, P + A, P - B, P - A, Gold.CopyWithNewOpacity(Heat * Alpha),
                   Honey.CopyWithNewOpacity(.55f * Heat * Alpha));
    };

    // A live arrival pose lasts 540 ms. Full or blocked camps only have the idle coals.
    const bool Arriving = ArrivalMs >= 0 && ArrivalMs < FMarchPose::SpawnDurationMs;
    const float T = Arriving ? float(ArrivalMs) / FMarchPose::SpawnDurationMs : 0.f;
    const auto Pulse = [T](float Start, float Peak, float End)
    {
        return FMath::SmoothStep(Start, Peak, T) * (1.f - FMath::SmoothStep(Peak, End, T));
    };
    const float Stoke = Pulse(0, .14f, .58f), Flash = Pulse(.09f, .32f, .75f);
    const float Seed = Cell * 2.39996f;
    const float Breath = .5f + .5f * FMath::Sin(3.2f * Time + Seed);
    const float Flicker = .55f + .25f * FMath::Sin(8.f * Time + Seed) + .20f * FMath::Sin(13.7f * Time - Seed);
    Glow(At(33, 227), 23, 20, Fire, .12f + .29f * Flicker + .29f * Stoke);
    Glow(At(33, 228), 11, 9, Honey, .12f + .33f * Breath + .42f * Stoke);
    Glow(At(115, 212), 29, 36, Honey, .06f + .07f * Breath);
    for (int32 Lamp : {61, 162})
        Glow(At(Lamp, 182), 17, 20, Honey, .12f + .11f * Flicker + .24f * Flash);

    const FVector Crest = At(112, 132);
    Glow(Crest, 14, 14, Fire, .08f + .28f * Breath + .45f * Flash);
    Glow(At(115, 109), 13, 16, Honey, .08f + .25f * Flicker + .32f * Flash);
    if (Advanced)
    {
        Glow(At(39, 133), 18, 21, Fire, .15f + .31f * Breath + .27f * Stoke);
        Glow(At(44, 74), 26, 29, Fire, .13f + .24f * Flicker + .37f * Stoke);
        // A tapered, bending hot core follows the painted fire above the brass lip.
        const int32 Steps = Mobile ? 4 : 7;
        const float Height = 21 + 12 * Flicker + 10 * Stoke;
        const FVector Lip = At(44, 83);
        const auto Color = [=](float V)
        {
            return FMath::Lerp(Gold, Fire, V).CopyWithNewOpacity(
                Alpha * (.33f + .23f * Flicker + .27f * Stoke) * (1 - .8f * V));
        };
        FVector Prev = Lip, Half = X * 6;
        for (int32 K = 1; K <= Steps; ++K)
        {
            const float U = float(K) / Steps;
            const FVector P = Lip + Y * (Height * U) + X * (U * 5 * FMath::Sin(9 * Time + Seed - 5 * U));
            const FVector Width = X * (7 * (1 - U * U) + .1f);
            Light.Quad(Prev - Half, Prev + Half, P + Width, P - Width, Color(U - 1.f / Steps), Color(U));
            Prev = P;
            Half = Width;
        }
    }
    else
        Glow(At(44, 96), 19, 8, Fire, .12f + .23f * Breath + .41f * Stoke);

    // Individual embers fade before they wrap. The short stack only sheds a pair.
    const int32 Count = (Advanced ? 2 : 1) * (Mobile ? 1 : 2);
    for (int32 J = 0; J < Count; ++J)
    {
        const float Life = FMath::Frac(Time * (.86f + .081f * J) + Cell * .381966f + J * .37f);
        const float Drift = (J % 2 ? -1 : 1) * (3 + 12 * Life) + 4 * FMath::Sin(6 * Life + Seed + J);
        const FVector P = At(44 + Drift, Advanced ? 69 - 58 * Life : 95 - 30 * Life);
        const float Heat = FMath::Sin(PI * Life);
        Spark(P, 1.6f * Heat, (Advanced ? 3.8f : 2.8f) * Heat, .90f * Heat);
        if (!Mobile)
            Glow(P, 6, 7, Fire, .19f * Heat);
    }
    if (!Arriving)
        return;
    // Light the four curved fissures without bleaching the charcoal around them.
    if (Flash > 0)
    {
        Glow(Crest, 32, 32, Honey, .27f * Flash);
        for (int32 SX : {-1, 1})
        for (int32 SY : {-1, 1})
        {
            const FVector Ray = X * SX + Y * SY;
            const FVector Width = (X * SX - Y * SY) * (2.6 * Flash);
            const FVector End = Crest + Ray * (15 * Flash);
            Light.Quad(Crest - Width, Crest + Width, End + Width * .1, End - Width * .1,
                       Gold.CopyWithNewOpacity(Alpha * Flash), Honey.CopyWithNewOpacity(Alpha * Flash * .45f));
            if (!Mobile)
                Glow(End, 6, 6, Gold, .53f * Flash);
        }
    }
    if (!Advanced)
        return;
    // Short, staggered sweeps follow the three gold ridges on either side of the orb.
    static constexpr struct { float RootY, TipX, TipY, Bend; } Wings[] = {
        {129, 39, 117, 2}, {135, 48, 127, 3}, {142, 39, 144, -2}};
    for (int32 J = 0; J < (Mobile ? 2 : 3); ++J)
    {
        const float U = (T - .23f - .09f * J) / .57f;
        if (U <= 0 || U >= 1)
            continue;
        const auto& Wing = Wings[J];
        const float Heat = FMath::Sin(PI * U);
        for (int32 Side : {-1, 1})
        {
            const auto Along = [&](float V)
            {
                return At(112 + Side * FMath::Lerp(21.f, Wing.TipX, V),
                          FMath::Lerp(Wing.RootY, Wing.TipY, V) + Wing.Bend * FMath::Sin(PI * V));
            };
            const FVector Tip = Along(U), Tail = Along(FMath::Max(0.f, U - .48f));
            const FVector Width = Y * (2.3f * Heat);
            Light.Quad(Tip - Width, Tip + Width, Tail + Width, Tail - Width,
                       Gold.CopyWithNewOpacity(.94f * Heat * Alpha), Honey.CopyWithNewOpacity(0));
            Spark(Tip, 2.1f, 5.f, Heat);
            Glow(Tip, 12, 10, Honey, .45f * Heat);
        }
    }
}
}
