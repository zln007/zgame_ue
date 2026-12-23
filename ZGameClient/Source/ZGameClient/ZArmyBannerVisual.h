#pragma once

#include "ZGroundStamp.h"

namespace ZGame
{
// Reconstruct the whole placement from the recorded end tick, including on a replay seek.
struct FArmyBannerVisual
{
    static constexpr auto StandardPath = TEXT("battleunits/death_knight/effect/undead_banner");
    static constexpr auto SealPath = TEXT("battleunits/death_knight/effect/undead_seal");
    static constexpr int32 ImpactMs = 220;
    int32 Age;
    float Fade, Spread, Pulse;

    FArmyBannerVisual(int32 AgeMs, int32 LeftMs)
        : Age(AgeMs), Fade(FMath::SmoothStep(0.f, 85.f, float(AgeMs)) * FMath::SmoothStep(0.f, 440.f, float(LeftMs))),
          Spread(FMath::SmoothStep(float(ImpactMs), 740.f, float(AgeMs))),
          Pulse(.5f + .5f * FMath::Cos((AgeMs - ImpactMs) * (UE_TWO_PI / 2100.f))) {}

    FGroundStamp Circle(const FAtlasRect& Seal, FVector Foot, double Diameter) const
    {
        const float Angle = (Age - ImpactMs) * (UE_TWO_PI / 26000.f);
        const double D = Diameter * (.12 + .88 * Spread);
        const FVector X(FMath::Sin(Angle), FMath::Cos(Angle), 0);
        const float Light = .72f + .12f * Pulse + .14f * (1 - Spread);
        return {Seal, Foot, X * D, FVector(-X.Y, X.X, 0) * D, Age >= ImpactMs ? Fade * Light : 0.f};
    }

    void Standard(FSurface& Ink, FSurface& Glow, const FAtlasRect& Sheet, FVector Foot, FVector Up,
                  bool Mirror, bool Reduced) const
    {
        if (Fade <= 0) return;
        const float Drop = FMath::Clamp(Age / float(ImpactMs), 0.f, 1.f);
        const float Since = FMath::Max(0, Age - ImpactMs) * .001f;
        const float Damping = FMath::Exp(-Since * 8);
        const float Tilt = (1 - Drop) * .16f - .105f * Damping * FMath::Sin(Since * 29);
        const FVector Right = FVector::RightVector * (Mirror ? -1 : 1);
        const FVector Y = (Up * FMath::Cos(Tilt) + Right * FMath::Sin(Tilt)) * .58;
        const FVector X = (Right * FMath::Cos(Tilt) - Up * FMath::Sin(Tilt)) * .58;
        const FVector Root = Foot + Up * ((1 - Drop * Drop) * 126 - Damping * FMath::Sin(Since * 33) * 7);
        const FLinearColor White(1, 1, 1, Fade);
        const FLinearColor Red(1, .008f, .027f, Fade);
        const FVector Gem = Root + Y * 217;
        Glow.Disc(Gem, X * 24, Y * 27, Red.CopyWithNewOpacity((.35f + Pulse * .45f) * Fade),
                  FLinearColor::Transparent, 10);

        // A gust travels from the fixed hoist to the torn edge. Integrate the strip
        // tangents so folds shorten the projected cloth without stretching the crest.
        const int32 N = Reduced ? 10 : 18;
        const FVector Normal = Up.Cross(FVector::RightVector);
        const float Open = FMath::SmoothStep(30.f, 410.f, float(Age));
        const float Wind = Age * .0072f;
        // One indexed mesh, with a single shared edge beyond the pole and both metal clasps.
        // The foot of the spear is at (32,249) in the 256px artwork.
        FVector Point = Root + Y * 249 + X * 32;
        Ink.Add(Point - X * 64, White, Sheet.UV({0, 0}), Normal);
        Ink.Add(Point - X * 64 - Y * 256, White, Sheet.UV({0, 1}), Normal);
        for (int32 I = 0; I <= N; ++I)
        {
            const float T = float(I) / N;
            const float Wave = Wind - T * 6.7f;
            const float Bend = (.25f + .53f*T) * FMath::Sin(Wave) + .15f * FMath::Sin(Wave * 2.1f);
            if (I)
                Point += (X * (FMath::Cos(Bend) * (.28f + .72f * Open)) + Normal * (.58f * FMath::Sin(Bend))) * (192. / N);
            const double Lift = T * (10 * FMath::Sin(Wave) + 5 * FMath::Cos(1.7f * Wave)
                                   + 58 * (1 - Open) - 32 * Damping * FMath::Sin(Since * 18));
            const FVector Top = Point + Y * Lift;
            const FVector Hem = Top - Y * (256 + 5 * T * FMath::Sin(Wave + 1)) + X * (T * 6 * FMath::Cos(Wave));
            const float Light = 1.f + T * (.19f * FMath::Cos(Wave) - .08f);
            const FLinearColor Tint(Light, Light, Light, Fade);
            const double U = .25 + .75 * T;
            const int32 K = Ink.Add(Top, Tint, Sheet.UV({U, 0}), Normal);
            Ink.Add(Hem, Tint, Sheet.UV({U, 1}), Normal);
            Ink.Face(K - 2, Mirror ? K - 1 : K + 1, Mirror ? K + 1 : K - 1);
            Ink.Face(K - 2, Mirror ? K + 1 : K, Mirror ? K : K + 1);
        }

        if (Age < ImpactMs)
        {
            Glow.Disc(Root, X * 18, Y * 45, Red, FLinearColor::Transparent, 10);
            return;
        }
        // Impact, then a few slow embers. All trajectories are independent of gameplay RNG.
        const float Flash = 1 - FMath::SmoothStep(0.f, .32f, Since);
        if (Flash > 0)
        {
            Glow.Disc(Foot, Right * 101, FVector::ForwardVector * 101, Red.CopyWithNewOpacity(.88f * Flash),
                      FLinearColor::Transparent, 20);
            Glow.Disc(Foot + Up * 9, Right * 30, Up * 37, FLinearColor(1, .47f, .15f, Flash), Red.CopyWithNewOpacity(0));
        }
        for (int32 I = 0; I < (Reduced ? 6 : 12); ++I)
        {
            const float Seed = I * 2.4f;
            const bool Burst = Since < .6f;
            const float T = Burst ? Since / .6f : FMath::Frac((Since - .6f) * (.61f + .02f * I) + I * .38f);
            const float Heat = Fade * FMath::Sin(T * PI) * (Burst ? 1.f : .73f * Spread);
            const float R = Burst ? T * (64 + 13 * (I % 5)) : 26 + 26 * T;
            const float H = Burst ? (115 + 28 * (I % 4)) * T * (1 - T) : T * (49 + 7 * (I % 6));
            const FVector P = Foot + Right * (R * FMath::Cos(Seed + (Burst ? 0 : T))) +
                              FVector::ForwardVector * (R * .62f * FMath::Sin(Seed)) + Up * H;
            const FVector W = Right * (2.2f * Heat);
            const FVector V = (Up * (Burst ? 7 : 5) + Right * (Burst ? 7 * FMath::Cos(Seed) : 1)) * Heat;
            Glow.Quad(P + V, P + W, P - V, P - W, FLinearColor(1, .25f, .08f, Heat), Red.CopyWithNewOpacity(Heat));
        }
    }
};
}
