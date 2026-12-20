#include "ZBattle.h"

namespace ZGame
{
bool FBomberRules::Load(const FRow& Row)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("bomber"), Config))
        return false;
    const auto& Rules = **Config;
    int32 Tag = 0;
    if (!Rules.TryGetNumberField(TEXT("damageType"), Tag) ||
        !Rules.TryGetNumberField(TEXT("attackMul"), AttackMul) ||
        !Rules.TryGetNumberField(TEXT("flatDamage"), FlatDamage) ||
        !Rules.TryGetNumberField(TEXT("upgradeMul"), UpgradeMul))
        return false;
    Kind = DamageKindFromTag(Tag);
    if (Kind == EDamageKind::NonPhysical)
        return false;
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
           ImpactTicks > 0 && AttackMul > 0 && FlatDamage >= 0 && (UpgradeMul == 0 || UpgradeMul >= 1) &&
           HPMul >= 1 && MoveMul >= 1 &&
           ChargeTicks >= 0 && ChargeBonus >= 0 && FMath::IsWithinInclusive(SplashFraction, 0.f, 1.f) &&
           FMath::IsWithinInclusive(DecayFraction, 0.f, 1.f);
}

void FBattle::TickBomberDecay(FSoldier& U)
{
    // 3052 spends life directly, even when frozen. It cannot consume a ward or grant a kill.
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    U.Bomber.DecayAt += BattleTime::Hz;
    const float Loss = FMath::Min(U.HP, MaxHP(U) * Spec.Bomber.DecayFraction);
    if (U.OnTower())
    {
        // The tower pays the skill's life cost. A lethal decay can still trigger the advanced blast.
        auto& Site = Tiles[U.Cell];
        Site.HP = FMath::Max(0.f, Site.HP - Loss);
        U.HP = FMath::Max(1.f, Site.HP);
        if (Site.HP <= 0 && Spec.Bomber.DeathBlast) U.Bomber.BlastAt = Tick;
        return;
    }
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
        { return CanAttack(U, Army[I]); });
    if (Contact)
        return U.Cell;
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    if (Spec.CanDamageBuildings(Spec.Bomber.LiveSlot(U.Stars(Card))))
        for (int32 N : Here.Adjacent)
            if (Tiles[N].IsEnemySkillBuilding(U.Side))
                return N;
    return INDEX_NONE;
}

bool FBattle::StartBlast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const int32 Stars = U.Stars(Card);
    if (!Spec.AllowsCast(Spec.Bomber.LiveSlot(Stars), Stars, Order))
        return false;
    // A passing unit or a different adjacent building must not trigger
    // detonation before a focused bomber reaches its selected target.
    int32 Target = Order.Target.Cell;
    if (!Order.Focused)
        Target = BlastTarget(U);
    else if (Order.Target.Kind == EAITarget::Building)
    {
        if (!Spec.CanDamageBuildings(Spec.Bomber.LiveSlot(Stars)) ||
            !Tiles[U.Cell].Adjacent.Contains(Target) || !Tiles[Target].IsEnemySkillBuilding(U.Side))
            return false;
    }
    else if (Order.Target.Kind != EAITarget::Unit || Target != U.Cell)
        return false;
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
    struct FPendingBlast { int32 Index; float Attack; };
    TArray<FPendingBlast, TInlineAllocator<8>> Due;
    do
    {
        Due.Reset();
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            auto& U = Army[I];
            if (U.Bomber.BlastAt == INDEX_NONE || U.Bomber.BlastAt > Tick)
                continue;
            // 3052 already has zero HP. Sample the cell's auras before any hit in this batch.
            Due.Add({I, EffectiveAttack(U, AurasAt(U), false, 0)});
            U.Bomber.BlastAt = INDEX_NONE;
            if (U.OnTower()) Tiles[U.Cell].HP = 0;
            else U.HP = 0; // Voluntary detonation never invokes RecordDeath a second time.
        }
        for (const auto& Blast : Due)
            Detonate(Army[Blast.Index], Blast.Attack);
    } while (!Due.IsEmpty());
}

void FBattle::Detonate(const FSoldier& U, float Attack)
{
    const auto& Card = Cards[U.Card];
    const auto& Rules = Card.Spec(U.Form).Bomber;
    const auto& Adjacent = Tiles[U.Cell].Adjacent;
    // 3052 triggers the same explosion. Its damage comes from the current 1015/1053 slot.
    const int32 Slot = Rules.LiveSlot(U.Stars(Card));
    const bool Upgraded = Slot == FBomberRules::Upgrade;
    const float Damage = (Attack * Rules.AttackMul + Rules.FlatDamage) * (Upgraded ? Rules.UpgradeMul : 1.f);
    // Sample all valid neighbors, including empty cells. Rendering must use this same roll.
    const int32 Splash = Upgraded && Rules.SplashFraction > 0 && !Adjacent.IsEmpty()
        ? Adjacent[Random.RandRange(0, Adjacent.Num() - 1)] : INDEX_NONE;
    TerminalAttacks.Add({Tick, U, Splash});

    auto HitUnits = [&](int32 Cell, float Power)
    {
        for (int32 I : Tiles[Cell].Occupants)
            if (Army[I].Side != U.Side && Army[I].HP > 0)
                Strike(I, Power, Rules.Kind == EDamageKind::Magic ? .8f : 1.f, &U, false,
                       INDEX_NONE, false, nullptr, EMageHit::None, Rules.Kind);
    };
    const FMageSource Owner{U.Serial, U.Side, U.Card, U.Cell, U.Form};
    HitUnits(U.Cell, Damage);
    for (int32 N : Adjacent)
        StrikeSkillBuilding(Owner, Slot, N, Damage, Rules.Kind);
    if (Splash != INDEX_NONE)
    {
        HitUnits(Splash, Damage * Rules.SplashFraction);
        StrikeSkillBuilding(Owner, Slot, Splash, Damage * Rules.SplashFraction, Rules.Kind);
    }
}
} // namespace ZGame
