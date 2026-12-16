#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
// Local pixels on cathedral_lv2. A live upgrade and a successful arrival share
// one sweep at their own playback rates. An idle camp only lights the halo and ruby.
inline void DrawSeraphLight(FSurface& Light, FVector Head, FVector Up, float Size, bool Mirror, int32 Cell,
                            float Time, float Alpha, float UpgradeAge, int32 ArrivalMs, bool Mobile)
{
    if (Alpha <= 0)
        return;
    const FVector X = FVector::RightVector * (Size / 256. * (Mirror ? -1 : 1)), Y = Up * (Size / 256.);
    const auto At = [&](double U, double V) { return Head + X * (U - 128.) - Y * V; };
    const FLinearColor Gold(1.f, .51f, .065f), Ivory(1.f, .91f, .52f), Ruby(1.f, .044f, .012f);
    const auto Glow = [&](FVector P, double Radius, FLinearColor Color, float Power)
    {
        Light.Disc(P, X * Radius, Y * Radius, Color.CopyWithNewOpacity(Alpha * Power),
                   Color.CopyWithNewOpacity(0), Mobile ? 8 : 14);
    };
    const auto Star = [&](FVector P, double Radius, float Power)
    {
        if (Power < .01f)
            return;
        const auto Color = Ivory.CopyWithNewOpacity(Alpha * Power);
        const FVector A = X * Radius, B = Y * Radius;
        Light.Quad(P + A, P + B * .14, P - A, P - B * .14, Color, Color);
        Light.Quad(P + B * 1.2, P + A * .13, P - B * 1.2, P - A * .13, Color, Color);
        Glow(P, Radius * 1.6, Gold, .45f * Power);
    };

    // Twin reflections climb the upper rim and meet on the central ray.
    const float Phase = FMath::Frac(Time / 3.6f + Cell * .381966f);
    const float Breath = FMath::Square(FMath::Sin(PI * Phase));
    const FVector Jewel = At(119, 117);
    Glow(Jewel, 20, Ruby, .06f + .32f * Breath);
    Star(At(116, 113), 4 + Breath * 4, .62f * Breath * Breath);
    Glow(At(122, 44), 36, Gold, .08f + .22f * Breath);
    const float Angle = 1.92f * FMath::SmoothStep(.04f, .69f, Phase);
    const float Shine = FMath::SmoothStep(.04f, .32f, Phase) * (1 - FMath::SmoothStep(.55f, .69f, Phase));
    for (int32 Side : {-1, 1})
        Star(At(122 + Side * 23 * FMath::Cos(Angle - .35f), 49 - 23 * FMath::Sin(Angle - .35f)), 8, Shine);
    Star(At(122, 27), 12, FMath::SmoothStep(.53f, .69f, Phase) * (1 - FMath::SmoothStep(.69f, .91f, Phase)));

    const float T = UpgradeAge >= 0 ? UpgradeAge / FBuildingImpact::Duration
                                   : float(ArrivalMs) / FMarchPose::SpawnDurationMs;
    if (T <= 0 || T >= 1)
        return;
    const float Flash = FMath::SmoothStep(0.f, .12f, T) * (1 - FMath::SmoothStep(.12f, .45f, T));
    Star(Jewel, 23 * Flash, Flash);

    // Each pair follows the curved gold shoulder and the feather edge. The
    // right transept is longer in the three-quarter view, before team mirroring.
    struct FWing { FVector2D Root, Bend, Tip; };
    static const FWing Wings[][2] = {
        {{{91, 117}, {60, 102}, {78, 69}}, {{148, 117}, {179, 102}, {161, 69}}},
        {{{92, 144}, {61, 157}, {28, 134}}, {{147, 144}, {186, 157}, {220, 133}}},
        {{{91, 157}, {61, 173}, {79, 218}}, {{147, 157}, {177, 173}, {157, 218}}}
    };
    for (int32 Pair = 0; Pair < 3; ++Pair)
    {
        const float Progress = (T - .08f - Pair * .115f) / .69f;
        if (Progress <= 0 || Progress >= 1)
            continue;
        const float Power = FMath::SmoothStep(0.f, .20f, Progress) * (1 - FMath::SmoothStep(.65f, 1.f, Progress));
        const float Front = Progress / .68f;
        for (const auto& Wing : Wings[Pair])
        {
            const auto Along = [&](double U)
            {
                const FVector2D P = Wing.Root * FMath::Square(1 - U) + Wing.Bend * (2 * U * (1 - U)) + Wing.Tip * (U * U);
                return At(P.X, P.Y);
            };
            const double Tail = FMath::Max(0.f, Front - .53f), Tip = FMath::Min(1.f, Front);
            const int32 Steps = Mobile ? 4 : 8;
            FVector Prev = Along(Tail);
            const FVector Width = (Pair == 1 ? Y : X) * 2.3;
            for (int32 K = 1; K <= Steps; ++K)
            {
                const float V = float(K) / Steps;
                const FVector Next = Along(FMath::Lerp(Tail, Tip, double(V)));
                Light.Quad(Prev + Width, Prev - Width, Next - Width, Next + Width,
                           Gold.CopyWithNewOpacity(Alpha * Power * (V - 1.f / Steps)),
                           Gold.CopyWithNewOpacity(Alpha * Power * V));
                Prev = Next;
            }
            Star(Prev, 12 * Power, Power);
        }
    }
}
}
