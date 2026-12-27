#include "ZBattle.h"

namespace ZGame
{
namespace
{
void ConsiderCell(const FBattle& G, int32 Origin, int32 Candidate, int32& Best)
{
    const int32 D = G.Distance(Origin, Candidate);
    if (Best < 0 || D < G.Distance(Origin, Best) || (D == G.Distance(Origin, Best) && Candidate < Best))
        Best = Candidate;
}
}

bool FNecromancerRules::Load(const FRow& Row)
{
    const FRow* Data = nullptr;
    if (!Row->TryGetObjectField(TEXT("necromancer"), Data))
        return false;
    const auto& R = **Data;
    Range = R.GetNumberField(TEXT("range"));
    RaiseCooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("raiseCooldown")));
    CurseCooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("curseCooldown")));
    Duration = BattleTime::FromSeconds(R.GetNumberField(TEXT("duration")));
    DefenseDown = FFixed(R.GetNumberField(TEXT("defenseDown"))) / 100;
    BlastMultiplier = R.GetNumberField(TEXT("blastMultiplier"));
    BlastCooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("blastCooldown")));
    PoisonTicks = BattleTime::FromSeconds(R.GetNumberField(TEXT("poisonSeconds")));
    PoisonFraction = FFixed(R.GetNumberField(TEXT("poisonMaxHpPercent"))) / 100;
    KingCooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("kingCooldown")));
    return Range > 0 && RaiseCooldown > 0 && CurseCooldown > 0 && Duration > 0 && DefenseDown > 0 &&
           BlastMultiplier > 0 && BlastCooldown > 0 && PoisonTicks > 0 && PoisonFraction > 0 && PoisonFraction <= 1 &&
           DefenseDown <= 1 && KingCooldown > 0;
}

int32 FBattle::SummonCell(int32 Side, int32 Cell) const
{
    // Both summons are ground troops. Respect movement reservations as well as occupants.
    auto Open = [&](int32 I) { return Tiles[I].CanStand(Side, false); };
    if (Open(Cell))
        return Cell;
    const int32* Near = Tiles[Cell].Adjacent.FindByPredicate(Open);
    return Near ? *Near : INDEX_NONE;
}

void FBattle::RaiseTargets(const FSoldier& U, FAIAbility& Options) const
{
    // 1025 accepts either side's remains. An empty hex is a valid target on its own.
    for (const auto& F : Fallen)
        if (F.ReservedBy < 0 && Distance(U.Cell, F.Cell) <= Options.Range && SummonCell(U.Side, F.Cell) >= 0)
            Options.Cells.AddUnique(F.Cell);
    for (int32 Cell : Options.Cells)
        for (int32 I : Tiles[Cell].Occupants)
            if (Army[I].HP > 0 && (Army[I].Side == U.Side || !Army[I].Invincible(Tick)))
                Options.Eligible.Add(I);
}

bool FBattle::HasLivingKing(int32 Caster) const
{
    return Caster >= 0 && Army.ContainsByPredicate([Caster](const FSoldier& T) { return T.KingSummoner == Caster && T.HP > 0; });
}

// Probe without reserving bodies or spending cooldowns. The AI and the cast must agree.
int32 FBattle::NecromancerAutoSlot(const FSoldier& U, const FAIOrder& Order, int32& Cell) const
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Necromancer;
    const int32 Stars = U.Stars(Card);
    const auto& Cast = U.Necromancer;
    Cell = INDEX_NONE;
    const auto CanSummon = [&]()
    {
        return Tick >= Cast.KingReady && Spec.AllowsCast(Rules.King, Stars, Order) &&
            !HasLivingKing(U.Serial) && SummonCell(U.Side, U.Cell) >= 0;
    };
    if (RankedSkills() && CanSummon())
    {
        Cell = U.Cell;
        return Rules.King;
    }
    const bool Curse = Tick >= Cast.CurseReady && Spec.AllowsCast(Rules.Curse, Stars, Order);
    const bool Blast = Tick >= Cast.BlastReady && Spec.AllowsCast(Rules.Blast, Stars, Order);
    if (Curse || Blast)
    {
        for (const auto& T : Army)
            if (T.Side != U.Side && T.HP > 0 && !T.Invincible(Tick) && Distance(U.Cell, T.Cell) <= Spec.Range)
                ConsiderCell(*this, U.Cell, T.Cell, Cell);
        if (Cell >= 0)
            return Blast && (RankedSkills() || !Curse) ? Rules.Blast : Rules.Curse;
        if (Blast && Spec.CanDamageBuildings(Rules.Blast))
            for (int32 I = 0; I < Tiles.Num(); ++I)
                if (Tiles[I].IsEnemySkillBuilding(U.Side) && Distance(U.Cell, I) <= Spec.Range)
                    ConsiderCell(*this, U.Cell, I, Cell);
        if (Cell >= 0)
            return Rules.Blast;
    }
    if (!RankedSkills() && CanSummon())
    {
        Cell = U.Cell;
        return Rules.King;
    }
    return 0;
}

bool FBattle::TryNecromancerCast(FSoldier& U, const FAIOrder& Order)
{
    if (U.Sealed(Tick) || MovementLocked(U) || (U.Next >= 0 && !U.HoldEdge))
        return false;
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Necromancer;
    const int32 Stars = U.Stars(Card);
    auto& Cast = U.Necromancer;
    int32 Slot = 0, Cell = INDEX_NONE;
    if (Spec.AllowsCast(Rules.Raise, Stars, Order) && Tick >= Cast.RaiseReady)
    {
        FAIAbility Options{Rules.Raise, 0, 0, Rules.Range, true};
        RaiseTargets(U, Options);
        for (int32 Candidate : Options.Cells)
            if (Order.Target.Kind == EAITarget::None || Candidate == Order.Target.Cell)
                ConsiderCell(*this, U.Cell, Candidate, Cell);
        if (Cell < 0)
            return false;
        if (BlockedByContract(U, Rules.Raise, Rules.RaiseCooldown, Cast.RaiseReady)) return false;
        // Reserve exactly one body, even on a hex with multiple casualties.
        for (auto& F : Fallen)
            if (F.Cell == Cell && F.ReservedBy < 0)
            {
                F.ReservedBy = U.Serial;
                break;
            }
        if (U.HP <= 0) // Explicit death-triggered AI release, with no living windup.
        {
            PendingSummons.Add({U.Serial, U.Side, Cell, Rules.Raise});
            return true;
        }
        Slot = Rules.Raise;
        Cast.RaiseReady = StartCooldown(U, Slot, Rules.RaiseCooldown);
    }
    else
    {
        Slot = NecromancerAutoSlot(U, Order, Cell);
        if (!Slot)
            return false;
        if (Slot == Rules.King)
            Cast.KingReady = StartCooldown(U, Slot, Rules.KingCooldown);
        else if (Slot == Rules.Blast)
            Cast.BlastReady = StartCooldown(U, Slot, Rules.BlastCooldown);
        else
            Cast.CurseReady = StartCooldown(U, Slot, Rules.CurseCooldown);
    }
    U.AimCell = Cast.Cell = Cell;
    U.PlaySkill(Slot, Tick);
    U.CastingUntil = Tick + Rules.CastTicks;
    return true;
}

void FBattle::ReleasePoisonBlast(const FSoldier& U, int32 Center)
{
    PoisonBursts.Add({Center, Tick * BattleTime::Ms});
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Necromancer;
    const FFixed Damage = Spec.KnowledgeAt(U.Stars(Card)) * Rules.BlastMultiplier;
    const EDamageKind Kind = TypedSkillDamage() ? AttackKind(U) : EDamageKind::Untyped;
    const FFixed DefenseScale = TypedSkillDamage() ? DefenseScaleFor(Kind) : FFixed(0);
    const FMageSource Owner{U.Serial, U.Side, U.Card, U.Cell, U.Form, Kind};
    auto HitCell = [&](int32 Cell)
    {
        StrikeSkillBuilding(Owner, Rules.Blast, Cell, Damage, Kind, EMageHit::PoisonBlast);
        for (int32 I : SkillTargets(Cell, TEXT("1043")))
        {
            auto& T = Army[I];
            if (T.HP <= 0 || T.Side == U.Side || T.Invincible(Tick) ||
                (TypedSkillDamage() && Kind == EDamageKind::Physical && Cards[T.Card].Spec(T.Form).Ghost.ImmunePhysical))
                continue;
            const auto Result = Strike(I, Damage, DefenseScale, nullptr, false, U.Cell, false, &Owner,
                                       EMageHit::PoisonBlast, Kind);
            if (T.HP <= 0 || Result.Revived)
                continue;
            auto& Dot = T.SpellPoison;
            // Buff 104 refreshes without stacking or postponing the next pulse.
            if (!Dot.Active(Tick))
                Dot.NextHit = T.Poison.Active(Tick) ? T.Poison.NextHit : Tick + BattleTime::Hz;
            Dot.Owner = Owner;
            Dot.Until = Tick + Rules.PoisonTicks;
        }
    };
    if (RevisedSkillAreas()) HitCell(Center);
    else VisitSkillCells(Center, int32(SkillRadius(TEXT("1043"))), HitCell);
}

void FBattle::TickSpellPoison(FSoldier& U)
{
    auto& Dot = U.SpellPoison;
    if (Tick >= Dot.NextHit)
    {
        const auto Owner = Dot.Owner;
        const FFixed Damage = MaxHP(U) * Cards[Owner.Card].Spec(Owner.Form).Necromancer.PoisonFraction;
        Dot.NextHit += BattleTime::Hz;
        if (U.Poison.Active(Tick))
            U.Poison.NextHit = Dot.NextHit;
        Strike(int32(&U - Army.GetData()), Damage, 0, nullptr, false, INDEX_NONE, false, &Owner,
               EMageHit::Poison, EDamageKind::Untyped);
    }
    if (Tick >= Dot.Until)
        Dot = {};
}

void FBattle::ResolveNecromancers()
{
    bool Blasted = false;
    for (auto& U : Army)
    {
        auto& Cast = U.Necromancer;
        if (Cast.Cell < 0)
            continue;
        const auto& Rules = Cards[U.Card].Spec(U.Form).Necromancer;
        if (U.HP > 0 && Tick < U.CastingUntil - Rules.CastTicks + Rules.ReleaseTicks)
            continue;
        if (U.HP <= 0 || U.Frost.Disabled(Tick))
        {
            if (U.SkillSlot == Rules.Raise)
                for (auto& F : Fallen)
                    if (F.ReservedBy == U.Serial)
                        F.ReservedBy = INDEX_NONE;
        }
        else if (U.SkillSlot == Rules.Curse)
        {
            // Lock the centre on cast and apply once to each enemy in the area at release.
            for (int32 I : SkillTargets(Cast.Cell, TEXT("1069")))
            {
                auto& Target = Army[I];
                if (Target.HP > 0 && Target.Side != U.Side && !Target.Invincible(Tick))
                    Target.Curse = {Tick, Tick + Rules.Duration, Rules.DefenseDown};
            }
        }
        else if (U.SkillSlot == Rules.Blast)
        {
            ReleasePoisonBlast(U, Cast.Cell);
            Blasted = true;
        }
        else if (U.SkillSlot == Rules.Raise || (U.SkillSlot == Rules.King && Rules.Promoted))
            PendingSummons.Add({U.Serial, U.Side, Cast.Cell, U.SkillSlot});
        Cast.Cell = INDEX_NONE;
    }
    if (Blasted)
        ResolveBlasts(); // A lethal hit can trigger a bomber's death skill before Army is compacted.
}

void FBattle::SpawnSummons()
{
    // After casualty removal and IndexArmy, Place can change the array and consume the last open slot.
    for (const auto& S : PendingSummons)
    {
        const bool Raise = S.Slot == FNecromancerRules::Raise;
        if (!Raise && (S.Slot != FNecromancerRules::King || HasLivingKing(S.Caster)))
            continue;
        const int32 Body = Raise ? Fallen.IndexOfByPredicate([&](const FFallenUnit& F)
            { return F.ReservedBy == S.Caster && F.Cell == S.Cell; }) : INDEX_NONE;
        if (Raise && Body < 0)
            continue;
        const int32 At = SummonCell(S.Side, S.Cell);
        const int32 Card = Cards.IndexOfByPredicate([&](const FCard& C) { return C.Id == (Raise ? 2001 : 2002); });
        if (At < 0 || Card < 0)
        {
            if (Raise)
                Fallen[Body].ReservedBy = INDEX_NONE;
            continue;
        }
        FFallenUnit Soul{};
        const bool Carry = Raise && Fallen[Body].Direct && Fallen[Body].Side == S.Side &&
                           HasSet(S.Side, Equipment::SoulFerry);
        if (Carry) Soul = Fallen[Body];
        int32 Tier = HandRules::Breakthrough;
        if (Raise)
        {
            Fallen.RemoveAt(Body, 1, EAllowShrinking::No);
            int32 Held = INDEX_NONE;
            if (HandMode)
                for (const auto& Item : Hands[S.Side].Slots)
                    if (Item.Token > 0 && Item.Card == Card && Item.IsTroop())
                        Held = FMath::Max(Held, Item.Level);
            Tier = Held >= 0 ? Held : Cards[Card].DrawTier(S.Side);
        }
        const auto Form = Tier == HandRules::Breakthrough ? EUnitForm::Advanced : EUnitForm::Base;
        Place(S.Side, At, Card, INDEX_NONE, Form, HandMode ? FMath::Min(4, Tier) : INDEX_NONE);
        auto& Unit = Army.Last();
        if (!Raise)
            Unit.KingSummoner = S.Caster;
        if (Carry)
        {
            Unit.Gear.Soul = Soul;
            Unit.Gear.Soul.ReservedBy = INDEX_NONE;
            Unit.Gear.SoulUntil = Tick + 8 * BattleTime::Hz;
        }
        Unit.SummonedAt = Tick;
        if (Raise) OnRevived(Unit);
        Unit.RevealHealth(Tick);
    }
    PendingSummons.Reset();
}
}
