#include "ZCombatVisual.h"
#include "ZBoardSurface.h"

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
    // A projectile in flight still needs the original foot, even if its death burst was culled.
    const int32 Left = DurationMs - FMath::Max(0, Age);
    return {float(Left) / DurationMs, FMath::SmoothStep(float(FDeathBurst::StartMs), 320.f, float(Age)) *
                                     FMath::Min(1.f, Left / 1000.f)};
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

FDeathMotion FDeathMotion::Sample(const FUnitDeath& Death, int32 NowMs, bool Mirrored)
{
    FDeathMotion Pose;
    const auto& U = Death.Unit;
    const int32 Tick = Death.RecordedTick;
    if (Tick == INDEX_NONE || Death.Absorbed || U.Oni.Clone() || U.Frost.Frozen(Tick) || U.Petrified(Tick))
        return Pose;
    if (Death.ContactMs > Tick * BattleTime::Ms)
        Pose.ActionMs = Death.PendingMs(NowMs);

    const int32 Age = NowMs - Death.ContactMs;
    if (Age <= 0 || Death.ConvertedSerial >= 0)
        return Pose;
    // Recoil first, then fall back into the burst even when the last frame was idle.
    // Clamp the whole arc so a late draw emits particles from the same chest position.
    const float T = FMath::Min(1.f, float(Age) / FDeathBurst::StartMs);
    const float Ease = T * (2.f - T);
    const float Back = Mirrored ? Ease : -Ease;
    Pose.Kick = FVector2D(15.f * Back, 20.f * T * (1.f - T) - 12.f * T * T);
    Pose.Tilt = -.92f * Back;
    return Pose;
}

FVector2D FDeathMotion::CropOffset(FVector2D Offset, float BodyHeight, float Size) const
{
    // Rotate around the torso, not the centre of a frame that might include a long spear.
    if (!Tilt)
        return Offset;
    const FVector2D Chest(0, BodyHeight);
    return Chest + Kick * Size + (Offset - Chest).GetRotated(FMath::RadiansToDegrees(Tilt));
}

FDeathBurst FDeathBurst::ForRace(int32 RaceId)
{
    if (RaceId == 2) // Undead, including raised soldiers.
        return {{.40f, .10f, .82f, .92f}, {.008f, .002f, .018f}, {.32f, .038f, .69f},
                {.062f, .008f, .12f}, {.76f, .48f, 1.f}};

    const FLinearColor Jade(.15f, .85f, .64f);
    return {{1.f, .96f, .85f, .92f}, {.014f, .115f, .146f}, Jade, Jade, {1.f, .95f, .76f}};
}

void FDeathBurst::Draw(FSurface& Ink, FSurface& Glow, FVector Center, FVector X, FVector Y,
                       int32 Serial, int32 AgeMs, bool Reduced) const
{
    if (AgeMs < StartMs || AgeMs >= FUnitDeath::DurationMs)
        return;

    const float Ms = float(AgeMs - StartMs);
    FRandomStream Stream(Serial ^ 0x4eb1);
    const float Phase = Stream.FRand() * 2 * PI;
    auto Spark = [&](FVector P, float R, float Alpha)
    {
        const FVector H = X * R, V = Y * (1.24f * R);
        const auto Light = Pearl.CopyWithNewOpacity(Alpha);
        Ink.Quad(P - H, P + V * .18, P + H, P - V * .18, Light, Light);
        Ink.Quad(P - H * .22, P + V, P + H * .22, P - V, Light, Light);
    };

    // A single bright pop opens into a hollow, scalloped puff. Clear the middle
    // early so the grave and any soldiers moving through it stay readable.
    if (Ms < 260)
    {
        const float Spread = 1 - FMath::Cube(1 - Ms / 260.f);
        const float Fade = 1 - FMath::SmoothStep(65.f, 260.f, Ms);
        const float Radius = 32 + 18 * Spread;
        Glow.Disc(Center, X * Radius, Y * Radius, Fill.CopyWithNewOpacity(.84f * Fade), FLinearColor::Transparent);
        struct FPuff { float U, V, Size; };
        static constexpr FPuff Puffs[] = {
            {-16, 6, 19}, {6, 23, 16}, {18, 0, 17}, {-4, -9, 20}, {-14, 26, 12}, {26, 15, 10}
        };
        const float Side = Serial % 2 ? 1.f : -1.f;
        for (int32 I = 0; I < (Reduced ? 4 : UE_ARRAY_COUNT(Puffs)); ++I)
        {
            const auto& Puff = Puffs[I];
            const FVector P = Center + (X * (Side * Puff.U) + Y * Puff.V) * (.28f + .72f * Spread);
            const float R = Puff.Size * (1 - .34f * Spread);
            Ink.Disc(P, X * R, Y * R, Mist.CopyWithNewOpacity(.98f * Fade),
                     Rim.CopyWithNewOpacity(.66f * Fade * (1 - Spread)), Reduced ? 8 : 12);
        }
    }

    // Sample from contact time alone. Consume the same draws even after a drop
    // expires so scrubbing a replay or skipping a frame cannot move its neighbours.
    for (int32 I = 0; I < (Reduced ? 9 : 18); ++I)
    {
        const bool Large = I % 2 == 0;
        const float Angle = Phase + I * 2.39996f + Stream.FRandRange(-.16f, .16f);
        const float Reach = Stream.FRandRange(29.f, 83.f);
        const float Life = Stream.FRandRange(405.f, 545.f) * (Large ? 1.f : .72f);
        const float Size = Stream.FRandRange(3.1f, 6.3f) * (Large ? 1.f : .52f);
        const float Age = Ms - (I % 3) * 10;
        if (Age < 0 || Age >= Life)
            continue;
        float S, C;
        FMath::SinCos(&S, &C, Angle);
        const float T = Age / Life, Seconds = Age * .001f;
        const float Distance = 9 + Reach * Age / (Age + 110);
        const FVector Direction = X * C + Y * (S < 0 ? S * .48f : S);
        const FVector P = Center + Direction * Distance + Y * (Seconds * (65 - 225 * Seconds));
        const float Alpha = 1 - FMath::SmoothStep(.64f, 1.f, T);
        const float R = Size * (1 - .78f * T * T);
        if (I % 4 == 1)
        {
            Spark(P, 2.3f * R * FMath::Sin(PI * T), Alpha);
            continue;
        }
        const auto Edge = (Large ? Rim : Fill).CopyWithNewOpacity(Alpha);
        if (Large && Age < 135)
        {
            const FVector Tail = Direction * (Distance * (1 - FMath::SmoothStep(28.f, 135.f, Age)));
            const FVector Width = (Y * C - X * S) * (.92f * R);
            Ink.Quad(P - Tail, P + Width, P, P - Width, Fill.CopyWithNewOpacity(.82f), Edge);
        }
        Ink.Disc(P, X * R, Y * R, (Large ? Fill : Pearl).CopyWithNewOpacity(Alpha), Edge, Large ? 11 : 6);
        if (Large)
        {
            const FVector Glint = P + (Y - X) * (.28f * R);
            const auto Light = Pearl.CopyWithNewOpacity(.92f * Alpha);
            Ink.Disc(Glint, X * (.35f * R), Y * (.24f * R), Light, Light, 6);
        }
    }

    // Cover the roots of the streaks until the drops separate.
    if (Ms < 135)
    {
        const float Flash = 1 - FMath::SmoothStep(20.f, 135.f, Ms);
        const float R = 18 * Flash;
        Ink.Disc(Center, X * R, Y * R, Pearl.CopyWithNewOpacity(Flash), Fill.CopyWithNewOpacity(.8f * Flash));
        Spark(Center, 1.65f * R, Flash);
    }
}
}
