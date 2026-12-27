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
        !TryReadFixed(Rules, TEXT("attackMul"), AttackMul) ||
        !TryReadFixed(Rules, TEXT("flatDamage"), FlatDamage) ||
        !TryReadFixed(Rules, TEXT("upgradeMul"), UpgradeMul))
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
           ChargeTicks >= 0 && ChargeBonus >= 0 && FMath::IsWithinInclusive(SplashFraction, FFixed(0), FFixed(1)) &&
           FMath::IsWithinInclusive(DecayFraction, FFixed(0), FFixed(1));
}

void FBattle::TickBomberDecay(FSoldier& U)
{
    // 3052 spends life directly, even when frozen. It cannot consume a ward or grant a kill.
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    U.Bomber.DecayAt += BattleTime::Hz;
    const FFixed Loss = FMath::Min(U.HP, MaxHP(U) * Spec.Bomber.DecayFraction);
    if (U.OnTower())
    {
        // The tower pays the skill's life cost. A lethal decay can still trigger the advanced blast.
        auto& Site = Tiles[U.Cell];
        Site.HP = FMath::Max(FFixed(0), Site.HP - Loss);
        U.HP = FMath::Max(FFixed(1), Site.HP);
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

static bool BlastContact(const FBattle& G, const FSoldier& U, const FSoldier& V)
{
    return G.Reach(U, V).Raw() <= G.BodyRadius(U) + G.BodyRadius(V) + 800;
}

bool FBattle::BlastBuilding(const FSoldier& U, int32 Cell) const
{
    return Tiles[Cell].IsEnemyBuilding(U.Side) && (!RequiresBuildingContact(U) || TouchesBuilding(U, Cell));
}

int32 FBattle::BlastTarget(const FSoldier& U) const
{
    const auto& Here = Tiles[U.Cell];
    if (RTS())
    {
        for (const auto& V : Army)
            if (CanAttack(U, V) && BlastContact(*this, U, V)) return V.Cell;
    }
    auto HasContact = [&](int32 Cell)
    {
        return InTarget(Cell).ContainsByPredicate([&](int32 I)
            { return EngageCell(Army[I]) == U.Cell && CanAttack(U, Army[I]); });
    };
    if (!RTS() && HasContact(U.Cell))
        return U.Cell;
    for (int32 N : Here.Adjacent)
        if (!RTS() && HasContact(N))
            return N;
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    if (Spec.CanDamageBuildings(Spec.Bomber.LiveSlot(U.Stars(Card))))
        for (int32 N : Here.Adjacent)
            if (BlastBuilding(U, N))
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
            !Tiles[U.Cell].Adjacent.Contains(Target) || !BlastBuilding(U, Target))
            return false;
    }
    else if (Order.Target.Kind != EAITarget::Unit || !Army.IsValidIndex(Order.Target.Index) ||
             Army[Order.Target.Index].Serial != Order.Target.Id ||
             !CanAttack(U, Army[Order.Target.Index]) ||
             (RTS() ? !BlastContact(*this, U, Army[Order.Target.Index])
                    : EngageCell(Army[Order.Target.Index]) != U.Cell))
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
    struct FPendingBlast { int32 Index; FFixed Attack; };
    TArray<FPendingBlast, TInlineAllocator<8>> Due;
    struct FDelivery { FUnitGear::FCharge Payload; int32 Cell, Slot; FIntPoint Foot; };
    TArray<FDelivery, TInlineAllocator<4>> Deliveries;
    do
    {
        Due.Reset();
        Deliveries.Reset();
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            auto& U = Army[I];
            if (U.Gear.Charge.Card >= 0 && (!U.Guarding(Tick) || U.HP <= 0))
            {
                if (U.Side == U.Gear.Charge.Side)
                    Deliveries.Add({U.Gear.Charge, U.Cell, U.Slot, FeetXY(U)});
                U.Gear.Charge = {};
            }
            if (U.Bomber.BlastAt == INDEX_NONE || U.Bomber.BlastAt > Tick)
                continue;
            // 3052 already has zero HP. Sample the cell's auras before any hit in this batch.
            const FFixed Power = EffectiveAttack(U, AurasAt(U), false);
            FSoldier* Carrier = nullptr;
            if (U.HP > 0 && !U.OnTower() && HasSet(U.Side, Equipment::ShieldCharge))
                for (int32 J : InTarget(U.Cell))
                {
                    auto& T = Army[J];
                    if (T.Side == U.Side && T.HP > 0 && !T.OnTower() && T.Guarding(Tick) &&
                        T.Gear.Charge.Card < 0 && (!Carrier || T.Serial < Carrier->Serial))
                        Carrier = &T;
                }
            if (Carrier)
                Carrier->Gear.Charge = {U.Serial, U.Card, U.Side, U.Stars(Cards[U.Card]), U.Form, Power};
            else
                Due.Add({I, Power});
            U.Bomber.BlastAt = INDEX_NONE;
            if (U.OnTower()) Tiles[U.Cell].HP = 0;
            else U.HP = 0; // Voluntary detonation never invokes RecordDeath a second time.
        }
        for (const auto& Blast : Due)
            Detonate(Army[Blast.Index], Blast.Attack);
        for (const auto& Item : Deliveries)
        {
            const auto& P = Item.Payload;
            FSoldier Source{P.Side, P.Card, Item.Cell, INDEX_NONE, 0};
            Source.HandStars = P.Stars;
            Source.Form = P.Form;
            Source.Serial = P.Serial;
            Source.Slot = Item.Slot;
            Source.FeetCell = Item.Cell;
            Source.Feet = Source.PreviousFeet = Item.Foot;
            Detonate(Source, P.Attack, true);
        }
    } while (!Due.IsEmpty() || !Deliveries.IsEmpty());
}

void FBattle::Detonate(const FSoldier& U, FFixed Attack, bool Delivered)
{
    const auto& Card = Cards[U.Card];
    const auto& Rules = Card.Spec(U.Form).Bomber;
    const auto& Adjacent = Tiles[U.Cell].Adjacent;
    // 3052 triggers the same explosion. Its damage comes from the current 1015/1053 slot.
    const int32 Slot = Rules.LiveSlot(U.Stars(Card));
    const bool Upgraded = Slot == FBomberRules::Upgrade;
    const FFixed Damage = (Attack * Rules.AttackMul + Rules.FlatDamage) * (Upgraded ? Rules.UpgradeMul : 1);
    // Archived battles must still consume the old random neighbour roll.
    const int32 Splash = !RevisedSkillAreas() && Upgraded && Rules.SplashFraction > 0 && !Adjacent.IsEmpty()
        ? Adjacent[BattleRandom::Range(Random, 0, Adjacent.Num() - 1)] : INDEX_NONE;
    const FFixed Radius = RevisedSkillAreas() && Upgraded ? SkillRadius(TEXT("1053")) : FFixed(0);
    TerminalAttacks.Add({Tick, U, Splash, Delivered});

    auto HitUnits = [&](int32 Cell, FFixed Power)
    {
        auto Hit = [&](int32 I, FFixed Fraction = 1)
        {
            Strike(I, Power * Fraction, Rules.Kind == EDamageKind::Magic ? FFixed::Percent(80) : 1, &U, false,
                   INDEX_NONE, false, nullptr, EMageHit::None, Rules.Kind);
        };
        if (BomberContact(ReplayRules))
        {
            // Square 0 uses the occupied tile, not overlapping target circles.
            // A body still in melee contact across a seam takes the direct hit
            // once, even inside the splash circle.
            for (int32 I = 0; I < Army.Num(); ++I)
            {
                const auto& V = Army[I];
                if (V.Side == U.Side || V.HP <= 0) continue;
                const bool Direct = V.Cell == U.Cell || BlastContact(*this, U, V);
                if (Cell == U.Cell ? Direct : !Direct && V.Cell == Cell)
                    Hit(I);
                else if (Radius > 0 && Rules.SplashFraction > 0 && !V.OnTower() && InArea(V, U.Cell, Radius))
                    Hit(I, Rules.SplashFraction);
            }
            return;
        }
        auto StrikeCell = [&](int32 From)
        {
            for (int32 I : InTarget(From))
                if (Army[I].Side != U.Side && Army[I].HP > 0 && EngageCell(Army[I]) == Cell)
                    Hit(I);
        };
        StrikeCell(Cell);
        for (int32 N : Tiles[Cell].Adjacent)
            StrikeCell(N);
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
