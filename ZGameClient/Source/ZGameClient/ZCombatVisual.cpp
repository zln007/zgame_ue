#include "ZCombatVisual.h"

namespace ZGame
{
FFrostVisual FFrostVisual::Sample(const FUnitFrost& S, int32 Tick, int32 SubMs)
{
    FFrostVisual V;
    const auto Elapsed = [=](int32 Start) { return (Tick - Start) * BattleTime::Ms + SubMs; };
    const auto Fade = [&](int32 End) { return End < 0 ? 0.f : FMath::Max(0.f, 1 - Elapsed(End) / 300.f); };
    if (S.Frozen(Tick))
    {
        // The crust spreads over the feet first. The taller facets grow out of it without bouncing.
        const float Age = Elapsed(S.FrozenAt);
        V.Ice = FMath::SmoothStep(0.f, 180.f, Age);
        V.Front = FMath::SmoothStep(0.f, 210.f, Age);
        V.Back = FMath::SmoothStep(55.f, 295.f, Age);
    }
    else
        V.Ice = Fade(S.Until);
    V.Chill = S.OnIce() ? FMath::Clamp(Elapsed(S.Entered) / 180.f, 0.f, 1.f) : Fade(S.Left);
    V.Chill = FMath::Max(V.Chill, S.Chilled(Tick) ? 1.f : Fade(S.ChillUntil));
    V.Chill = FMath::Max(V.Chill, V.Ice);
    return V;
}

FLinearColor FFrostVisual::BodyTint() const
{
    const auto Cold = FMath::Lerp(FLinearColor::White, FLinearColor(.47f, .78f, 1), Chill);
    return FMath::Lerp(Cold, FLinearColor(.31f, .59f, .78f), Ice);
}

FPierceVisual FPierceVisual::Sample(const FImpact& Shot, int32 NowMs)
{
    FPierceVisual V;
    if (!Shot.PierceShot || Shot.Projectile != EAttackProjectile::IronArrow || NowMs < Shot.Tick * BattleTime::Ms)
        return V;
    const int32 Age = NowMs - Shot.ContactMs(), Launch = NowMs - Shot.LaunchMs();
    V.Bow = Launch < 0 ? FMath::SmoothStep(-150.f, 0.f, float(Launch)) : FMath::Max(0.f, 1 - Launch / 110.f);
    if (Launch >= 0)
        V.Trail = 1.f - FMath::SmoothStep(0.f, 120.f, float(Age));
    if (Age >= 0)
        V.Burst = FMath::Max(0.f, 1.f - Age / 360.f);
    return V;
}

float HolyBoltBurst(const FImpact& Shot, int32 NowMs)
{
    if (Shot.Projectile != EAttackProjectile::HolyBolt || Shot.Target == INDEX_NONE || Shot.Amount <= 0)
        return 0;
    const int32 Age = NowMs - Shot.ContactMs();
    return Age >= 0 ? FMath::Max(0.f, 1.f - Age / 160.f) : 0.f;
}

void FHitVisual::Observe(const FImpact& E, int32 NowMs)
{
    if (E.Terrain || E.Decay || E.MageHit == EMageHit::Burn || E.MageHit == EMageHit::Infection || E.MageHit == EMageHit::BatSwarm ||
        E.MageHit == EMageHit::Yomi || E.MageHit == EMageHit::Poison || E.Amount <= 0)
        return;
    const int32 Age = NowMs - E.ContactMs();
    if (Age < 0)
    {
        Pending += float(E.Amount);
        return;
    }
    // An arrow released on the same tick can arrive after a melee reaction has finished.
    const bool SameVolley = Event && Event->Tick == E.Tick && FMath::Abs(AgeMs - Age) < DurationMs;
    if (SameVolley)
        Critical |= E.Critical;
    if (!Event || (SameVolley ? Age > AgeMs : Age < AgeMs))
    {
        if (!SameVolley)
            Critical = E.Critical;
        Event = &E;
        AgeMs = Age;
    }
}

FGraveVisual FGraveVisual::Sample(const FFallenUnit& Fallen, int32 NowMs)
{
    const int32 Age = NowMs - Fallen.ContactMs;
    if (Fallen.ContactMs == INDEX_NONE || Age >= DurationMs)
        return {};
    // A projectile in flight still needs the original foot, even if its shatter was culled.
    const int32 Left = DurationMs - FMath::Max(0, Age);
    return {float(Left) / DurationMs, FMath::SmoothStep(85.f, 320.f, float(Age)) * FMath::Min(1.f, Left / 1000.f)};
}

float FHitVisual::Flash() const
{
    if (AgeMs >= 95)
        return 0;
    // Leave some local colour under the bright pass, especially in a crowded melee.
    return (Critical ? .36f : .24f) * FMath::Min(1.f, (95 - AgeMs) / 60.f);
}

float FHitVisual::Recoil() const
{
    if (AgeMs >= 140)
        return 0;
    return (Critical ? 5.f : 3.f) * FMath::Min(1.f, (140 - AgeMs) / 105.f);
}

float FHitVisual::BuildingShake() const
{
    return AgeMs >= 180 ? 0.f : FMath::Sin(AgeMs * .105f) * 5 * FMath::Square(1 - AgeMs / 180.f);
}

bool FDeathShard::Sample(int32 Serial, int32 Index, FIntPoint Pixels, bool Mirrored, int32 AgeMs)
{
    // Cocos BattleView.playUnitDeath: six non-overlapping pieces, staggered seams and takeoff.
    const int32 Row = Index / 3, Col = Index % 3;
    const int32 TimeMs = AgeMs - 85 - Col * 14;
    const int32 LifeMs = 450 + (Index % 2) * 45;
    if (TimeMs < 0 || TimeMs >= LifeMs)
        return false;
    static constexpr double Cuts[2][4] = {{0, .30, .67, 1}, {0, .36, .69, 1}};
    const int32 X0 = FMath::RoundToInt(Cuts[Row][Col] * Pixels.X);
    const int32 X1 = FMath::RoundToInt(Cuts[Row][Col + 1] * Pixels.X);
    const int32 Seam = FMath::RoundToInt(Pixels.Y * .46);
    Crop = FIntRect(Mirrored ? Pixels.X - X1 : X0, Row ? Seam : 0,
                    Mirrored ? Pixels.X - X0 : X1, Row ? Pixels.Y : Seam);
    uint32 Hash = uint32(Serial) * 23u + Index * 17u;
    for (int32 I = 0; I < 2; ++I)
        Hash = (Hash ^ (Hash >> 16)) * 0x45d9f3bu;
    const double Side = Col == 1 ? (Row ? -.55 : .55) : Col - 1;
    const double Speed = 130 + 30 * ((Hash ^ (Hash >> 16)) / 4294967296.);
    const float T = float(TimeMs) / LifeMs, Seconds = TimeMs * .001f;
    const float Distance = Seconds * (1 - .27f * T);
    Travel = {Side * Speed * Distance, (65 + (1 - Row) * 28 + Index * 4) * Distance - 105 * Seconds * Seconds};
    Radians = FMath::DegreesToRadians((Index % 2 ? 1 : -1) * (160 + Index * 33) * Seconds);
    Brightness = 1 - (115.f / 255.f) * T;
    Opacity = FMath::Min(1.f, (1 - T) / .44f);
    return true;
}
}
