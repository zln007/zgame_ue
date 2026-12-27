#include "ZBattle.h"

namespace ZGame
{
bool FGhostRules::Load(const FRow& Row, bool Advanced)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("ghost"), Config))
        return false;
    const auto& Rules = **Config;
    auto Ticks = [&](const TCHAR* Key) { return BattleTime::FromSeconds(Rules.GetNumberField(Key)); };
    ImmunePhysical = Rules.GetBoolField(TEXT("immunePhysical"));
    NonPhysical = Rules.GetNumberField(TEXT("nonPhysical"));
    SealSlot = Rules.GetIntegerField(TEXT("sealSlot"));
    DrainSlot = Rules.GetIntegerField(TEXT("drainSlot"));
    Duration = Ticks(TEXT("duration"));
    Cooldown = Ticks(TEXT("cooldown"));
    Drain = Ticks(TEXT("drain"));
    PossessRank = Rules.GetIntegerField(TEXT("possessRank"));
    Rules.TryGetNumberField(TEXT("sealRange"), SealRange);
    Rules.TryGetNumberField(TEXT("possessRange"), PossessRange);
    return ImmunePhysical && NonPhysical > 0 && Duration > 0 && Cooldown >= 0 && Drain > 0 &&
        FMath::IsWithinInclusive(SealSlot, 1, 4) && FMath::IsWithinInclusive(DrainSlot, 1, 4) && SealSlot != DrainSlot &&
        (Advanced ? FMath::IsWithinInclusive(PossessRank, 1, 5) : PossessRank == 0);
}

EDamageKind FBattle::AttackKind(const FSoldier& U) const
{
    // Active weapon effects override the passive / career type only while applied.
    if (U.Angel.Sword(Tick) || U.Oni.BladeActive(Tick))
        return EDamageKind::Magic;
    const auto& C = Cards[U.Card];
    return C.Spec(U.Form).BasicAttackKind(U.Stars(C));
}

bool FBattle::CanAttack(const FSoldier& U, const FSoldier& Target) const
{
    if (U.Side == Target.Side || Target.HP <= 0 || Target.Invincible(Tick))
        return false;
    // Both initial selection and the next step of a cached pursuit use occupied cells.
    const auto& Card = Cards[U.Card];
    if (Card.ReapSoul && (RTS() ? Reach(U,Target) : FFixed(Distance(U.Cell, Target.Cell))) > Card.ReapRadius)
        return false;
    if (!Cards[Target.Card].Spec(Target.Form).Ghost.ImmunePhysical)
        return true;
    // Bombers approach to detonate the skill instead of swinging.
    const auto& Bomber = Card.Spec(U.Form).Bomber;
    return (Bomber.Enabled() ? Bomber.Kind : AttackKind(U)) != EDamageKind::Physical;
}

bool FBattle::SealTarget(const FSoldier& U, const FSoldier& Target) const
{
    return U.Side != Target.Side && Target.HP > 0 && !Target.Invincible(Tick) &&
        (!HasSet(U.Side, Equipment::SilenceWager) ||
         (Target.Side != NeutralSide &&
          (!LegacyContract() || Target.Gear.LegacyContractImmunityUntil() <= Tick))) &&
        (RTS() ? Reach(U,Target) : FFixed(Distance(U.Cell, Target.Cell))) <=
            (RevisedSkillAreas() ? FFixed(Cards[U.Card].Spec(U.Form).Ghost.SealRange) : AttackRange(U));
}

int32 FBattle::ApplySpellDrop(FSoldier& U) const
{
    if (!HandMode || LegacySpellDrop() || U.Side == NeutralSide || U.OnTower() || U.HP <= 0)
        return 0;
    // Only a ghost can arm the earring. Its own seal cannot rearm it.
    if (!LegacyContract() && !U.Gear.SpellDropPending)
        return 0;
    U.Gear.SpellDropPending = false;
    const int32 Wait = BattleTime::FromSeconds(Passive(1 - U.Side, Equipment::EEffect::SpellDrop));
    if (Wait > 0)
        U.SealUntil = FMath::Max(U.SealUntil, Tick + Wait);
    return Wait;
}

// Called after validating the actual target, before any movement, reservation, buff or cast animation.
// The cast counts for equipment triggers even though its skill effect never starts.
bool FBattle::BlockedByContract(FSoldier& U, int32 Slot, int32 Cooldown, int32& ReadyTick)
{
    if (!HandMode || U.Side == NeutralSide || U.OnTower()) return false;
    const auto& Card = Cards[U.Card];
    if (Card.Spec(U.Form).CastMode(Slot, U.Stars(Card)) != ECastMode::AI) return false;
    if (U.Gear.Contract(Tick))
    {
        U.Gear.ContractUntil = 0;
        U.Gear.BrokenSlot = Slot;
        U.Gear.ContractBrokenAt = Tick;
        if (!LegacyContract())
        {
            ReadyTick = StartCooldown(U, Slot, Cooldown);
            AddMageMark(U);
        }
        else
            ReadyTick = SpendCooldown(U, Slot, Cooldown);
        return true;
    }
    // Older recordings proc the original same-tile shield here, only on active skills.
    if (!LegacySpellDrop()) return false;
    const int32 Side = 1 - U.Side;
    const FFixed Amount = Passive(Side, Equipment::EEffect::SpellDrop);
    if (Amount <= 0) return false;
    auto& Tile = Tiles[U.Cell];
    if (Tick < Tile.SpellDropReady[Side]) return false;
    FSoldier* Best = nullptr;
    for (int32 I : Tile.Occupants)
    {
        auto& T = Army[I];
        if (T.HP <= 0 || T.Side != Side || T.OnTower()) continue;
        if (!Best || T.HP / MaxHP(T) < Best->HP / MaxHP(*Best) ||
            (T.HP / MaxHP(T) == Best->HP / MaxHP(*Best) && T.Serial < Best->Serial))
            Best = &T;
    }
    if (Best)
    {
        const int32 Duration = LegacyEquipment() ? 3 * BattleTime::Hz :
            BattleTime::FromSeconds(Passive(Side, Equipment::EEffect::SpellDrop, 1));
        if (FUnitGear::Grant(Best->Gear.Earring, Amount, Tick, Tick + Duration))
            Best->WardEffectAt = Tick;
        Tile.SpellDropReady[Side] = Tick + 6 * BattleTime::Hz;
    }
    return false;
}

bool FBattle::TrySeal(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Ghost;
    if (U.Sealed(Tick) || U.SealReady > Tick || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U) ||
        !Spec.AllowsCast(Rules.SealSlot, U.Stars(Card), Order))
        return false;
    FSoldier* Best = nullptr;
    for (auto& T : Army)
    {
        const auto& Request = Order.Target;
        if (!SealTarget(U, T) || Request.Kind == EAITarget::Building ||
            (Request.Kind == EAITarget::Cell && Request.Cell != T.Cell) ||
            (Request.Kind == EAITarget::Unit && Request.Id != T.Serial))
            continue;
        auto RangeTo = [&](const FSoldier& V) { return RTS() ? Reach(U,V) : FFixed(Distance(U.Cell,V.Cell)); };
        if (!Best || RangeTo(T) < RangeTo(*Best) ||
            (RangeTo(T) == RangeTo(*Best) && T.Serial < Best->Serial))
            Best = &T;
    }
    if (!Best)
        return false;
    if (BlockedByContract(U, Rules.SealSlot, Rules.Cooldown, U.SealReady)) return false;
    if (HasSet(U.Side, Equipment::SilenceWager))
        Best->Gear.ContractUntil = Tick + Rules.Duration;
    else
        Best->SealUntil = FMath::Max(Best->SealUntil, Tick + Rules.Duration);
    if (!LegacyContract() && Best->Side != NeutralSide &&
        Passive(U.Side, Equipment::EEffect::SpellDrop) > 0)
        Best->Gear.SpellDropPending = true;
    if (const FFixed SlowPercent = Passive(U.Side, Equipment::EEffect::WaxSeal); SlowPercent > 0)
    {
        Best->Gear.WaxSlow = SlowPercent / 100;
        const int32 Duration = !LegacySpellDrop()
            ? BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::WaxSeal, 1)) : 2 * BattleTime::Hz;
        Best->Gear.WaxUntil = Tick + Duration;
    }
    U.SealReady = StartCooldown(U, Rules.SealSlot, Rules.Cooldown);
    U.AimCell = Best->Cell;
    SpiritLinks.Add({Tick * BattleTime::Ms, U.Serial, Best->Serial, U.Cell, Best->Cell, false});
    return true;
}

bool FBattle::PossessionTarget(const FSoldier& Ghost, const FSoldier& Target) const
{
    const auto& Rules = Cards[Ghost.Card].Spec(Ghost.Form).Ghost;
    return !Target.OnTower() && Target.HP > 0 && Target.Side != Ghost.Side && Target.PossessedAt < 0 &&
        Cards[Target.Card].Rank <= Rules.PossessRank &&
        (!RevisedSkillAreas() || Reach(Ghost, Target) <= Rules.PossessRange);
}

void FBattle::Possess(const FSoldier& Ghost, const FAITarget& Request)
{
    FSoldier* Best = nullptr;
    FFixed Nearest = 0;
    for (auto& T : Army)
    {
        if (!PossessionTarget(Ghost,T) || Request.Kind == EAITarget::Building ||
            (Request.Kind == EAITarget::Unit && T.Serial != Request.Id) ||
            (Request.Kind == EAITarget::Cell && T.Cell != Request.Cell))
            continue;
        const FFixed D = RevisedSkillAreas() ? Reach(Ghost,T) : FFixed(Distance(Ghost.Cell,T.Cell));
        if (!Best || D < Nearest || (D == Nearest && T.Serial < Best->Serial))
        {
            Best = &T;
            Nearest = D;
        }
    }
    if (!Best)
        return;
    auto& T = *Best;
    const auto* Death = Deaths.FindByPredicate([&](const FUnitDeath& D) { return D.Unit.Serial == Ghost.Serial; });
    SpiritLinks.Add({Death ? Death->ContactMs : Tick * BattleTime::Ms, Ghost.Serial, T.Serial, Ghost.Cell, T.Cell, true});

    // Preserve the living unit, effects and cooldowns. Release only uncommitted orders and reservations.
    BreakLink(T);
    ReleaseSoulReservations(T.Serial);
    T.Gear = {};
    T.Side = Ghost.Side;
    T.HP = FMath::Min(T.HP, MaxHP(T)); // Losing the previous side's equipment may lower the cap.
    T.PossessedAt = Tick;
    T.LeavingCamp = false;
    T.Next = T.Home = T.AimCell = INDEX_NONE;
    T.HoldEdge = false;
    T.Progress = 0;
    T.AI = {};
    T.AI.Born = Tick;
    T.InterruptCharge();
    T.Bomber.BlastAt = T.Fireball.Cell = T.BlizzardCell = INDEX_NONE;
    T.Mage.Cell = T.Mage.Target = T.Angel.Cell = T.Angel.Target = INDEX_NONE;
    T.CastingUntil = 0;
    T.Necromancer.Cell = INDEX_NONE;
    T.Knight.Cell = T.Knight.Victim = INDEX_NONE;
    PendingArmies.RemoveAll([&](const FRaisedArmy& S) { return S.Caster == T.Serial; });
    T.Angel.Slot = T.Mage.Slot = T.Monk.Slot = T.SkillSlot = T.Recovery = 0;
    T.Monk.Targets.Reset();
    T.AttackAge = 10;
    for (auto& B : Blizzards)
        if (B.Source == T.Serial && B.Stopped == INDEX_NONE)
            B.Stopped = Tick;
    for (auto& F : Fallen)
        if (F.ReservedBy == T.Serial)
            F.ReservedBy = INDEX_NONE;
    PendingRevives.Remove(T.Serial);
    PendingSummons.RemoveAll([&](const FSummon& S) { return S.Caster == T.Serial; });
    T.RevealHealth(Tick);
}
}
