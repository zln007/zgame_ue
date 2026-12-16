#include "ZBattle.h"

namespace ZGame
{
bool FBomberRules::Load(const FRow& Row)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("bomber"), Config) || !Row->TryGetNumberField(TEXT("blastDamage"), Damage))
        return false;
    const auto& Rules = **Config;
    Row->TryGetNumberField(TEXT("blastDamage4"), Damage4);
    ImpactTicks = BattleTime::FromTenths(Rules.GetIntegerField(TEXT("impactTicks")));
    HPMul = Rules.GetNumberField(TEXT("hpMul"));
    MoveMul = Rules.GetNumberField(TEXT("moveMul"));
    ChargeTicks = BattleTime::FromSeconds(Rules.GetNumberField(TEXT("chargeSeconds")));
    ChargeBonus = Rules.GetNumberField(TEXT("chargeBonus"));
    SplashFraction = Rules.GetNumberField(TEXT("splashFraction"));
    DeathBlast = Rules.GetBoolField(TEXT("deathBlast"));
    DecayFraction = Rules.GetNumberField(TEXT("decayFraction"));
    return Rules.TryGetBoolField(TEXT("blastActive"), BlastActive) &&
           Rules.TryGetBoolField(TEXT("blast4Active"), UpgradeActive) &&
           Rules.TryGetBoolField(TEXT("deathBlastActive"), DeathBlastActive) &&
           ImpactTicks > 0 && Damage > 0 && Damage4 >= 0 && HPMul >= 1 && MoveMul >= 1 &&
           ChargeTicks >= 0 && ChargeBonus >= 0 && FMath::IsWithinInclusive(SplashFraction, 0.f, 1.f) &&
           FMath::IsWithinInclusive(DecayFraction, 0.f, 1.f);
}

void FBattle::TickBomberDecay(FSoldier& U)
{
    // 3052 spends life directly, even when frozen. It cannot consume a ward or grant a kill.
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    U.Bomber.DecayAt += BattleTime::Hz;
    const float Loss = FMath::Min(U.HP, MaxHP(U) * Spec.Bomber.DecayFraction);
    U.HP -= Loss;
    U.RevealHealth(Tick);
    Reports[U.Side][U.Card].Taken += Loss;
    FImpact Event{Tick, INDEX_NONE, U.Cell, Loss, false, U.Serial};
    Event.Decay = true;
    Impact(Event, nullptr);
    if (U.HP <= 0)
        RecordDeath(U, Tick * BattleTime::Ms);
}

int32 FBattle::BlastTarget(const FSoldier& U) const
{
    const auto& Here = Tiles[U.Cell];
    const bool Contact = Here.Occupants.ContainsByPredicate([&](int32 I)
        { return Army[I].Side != U.Side && Army[I].HP > 0 && !Army[I].Invincible(Tick); });
    const int32* Site = Here.Adjacent.FindByPredicate([&](int32 N)
        { return Tiles[N].Site != ESite::Empty && Tiles[N].Side != U.Side && Tiles[N].HP > 0; });
    return Contact ? U.Cell : Site ? *Site : INDEX_NONE;
}

bool FBattle::StartBlast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const int32 Stars = Card.BattleStars(U.RosterSide(), U.Form);
    if (!Spec.AllowsCast(Spec.Bomber.LiveSlot(Stars), Stars, Order))
        return false;
    const int32 Target = BlastTarget(U);
    if (Target == INDEX_NONE)
        return false;
    U.AimCell = Target;
    U.AttackAge = 0;
    U.Bomber.RunTicks = 0;
    U.Bomber.BlastAt = Tick + Spec.Bomber.ImpactTicks;
    return true;
}

void FBattle::ResolveBlasts()
{
    // Remove every due source from combat before applying hits. Death blasts from those hits
    // join the next batch in this same tick. Army indices are stable until Step compacts it.
    TArray<int32, TInlineAllocator<8>> Due;
    do
    {
        Due.Reset();
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            auto& U = Army[I];
            if (U.Bomber.BlastAt == INDEX_NONE || U.Bomber.BlastAt > Tick)
                continue;
            U.Bomber.BlastAt = INDEX_NONE;
            U.HP = 0; // Voluntary detonation never invokes RecordDeath a second time.
            Due.Add(I);
        }
        for (int32 I : Due)
            Detonate(Army[I]);
    } while (!Due.IsEmpty());
}

void FBattle::Detonate(const FSoldier& U)
{
    const auto& Card = Cards[U.Card];
    const auto& Rules = Card.Spec(U.Form).Bomber;
    const auto& Adjacent = Tiles[U.Cell].Adjacent;
    const bool Upgraded = Rules.LiveSlot(Card.BattleStars(U.RosterSide(), U.Form)) == FBomberRules::Upgrade;
    const float Damage = Upgraded ? Rules.Damage4 : Rules.Damage;
    // Sample all valid neighbors, including empty cells. Rendering must use this same roll.
    const int32 Splash = Upgraded && Rules.SplashFraction > 0 && !Adjacent.IsEmpty()
        ? Adjacent[Random.RandRange(0, Adjacent.Num() - 1)] : INDEX_NONE;
    TerminalAttacks.Add({Tick, U, Splash});

    auto HitUnits = [&](int32 Cell, float Power)
    {
        for (int32 I : Tiles[Cell].Occupants)
            if (Army[I].Side != U.Side && Army[I].HP > 0)
                Strike(I, Power, .8f, &U, false, INDEX_NONE, false, nullptr, EMageHit::None, EDamageKind::Magic);
    };
    auto HitBuilding = [&](int32 Cell, float Power)
    {
        auto& T = Tiles[Cell];
        if (T.Site == ESite::Empty || T.Side == U.Side || T.HP <= 0)
            return;
        const float Amount = FMath::Min(Power, T.HP);
        T.HP -= Amount;
        Reports[U.Side][U.Card].Record(Tick, Amount);
        Impact({Tick, U.Cell, Cell, Amount, false}, &U);
    };
    HitUnits(U.Cell, Damage);
    for (int32 N : Adjacent)
        HitBuilding(N, Damage);
    if (Splash != INDEX_NONE)
    {
        HitUnits(Splash, Damage * Rules.SplashFraction);
        HitBuilding(Splash, Damage * Rules.SplashFraction);
    }
}
} // namespace ZGame
