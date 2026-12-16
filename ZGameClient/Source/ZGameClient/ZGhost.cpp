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
    return ImmunePhysical && NonPhysical > 0 && Duration > 0 && Cooldown >= 0 && Drain > 0 &&
        FMath::IsWithinInclusive(SealSlot, 1, 4) && FMath::IsWithinInclusive(DrainSlot, 1, 4) && SealSlot != DrainSlot &&
        (Advanced ? FMath::IsWithinInclusive(PossessRank, 1, 5) : PossessRank == 0);
}

EDamageKind FBattle::AttackKind(const FSoldier& U) const
{
    const auto& C = Cards[U.Card];
    const auto& Spec = C.Spec(U.Form);
    // Projectile art alone does not override a career's configured basic damage.
    if (C.JobId == 4 || C.JobId == 5 || C.JobId == 9 || C.Id == 2008 || Spec.Bomber.Enabled() ||
        Spec.Sonic(C.BattleStars(U.RosterSide(), U.Form)))
        return EDamageKind::Magic;
    return EDamageKind::Physical;
}

bool FBattle::CanAttack(const FSoldier& U, const FSoldier& Target) const
{
    return U.Side != Target.Side && Target.HP > 0 && !Target.Invincible(Tick) &&
        (!Cards[Target.Card].Spec(Target.Form).Ghost.ImmunePhysical || AttackKind(U) != EDamageKind::Physical);
}

bool FBattle::SealTarget(const FSoldier& U, const FSoldier& Target) const
{
    return U.Side != Target.Side && Target.HP > 0 && !Target.Invincible(Tick) &&
        Distance(U.Cell, Target.Cell) <= Cards[U.Card].Spec(U.Form).Range;
}

bool FBattle::TrySeal(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Ghost;
    if (U.Sealed(Tick) || U.SealReady > Tick || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U) ||
        !Spec.AllowsCast(Rules.SealSlot, Card.BattleStars(U.RosterSide(), U.Form), Order))
        return false;
    FSoldier* Best = nullptr;
    for (auto& T : Army)
    {
        const auto& Request = Order.Target;
        if (!SealTarget(U, T) || Request.Kind == EAITarget::Building ||
            (Request.Kind == EAITarget::Cell && Request.Cell != T.Cell) ||
            (Request.Kind == EAITarget::Unit && Request.Id != T.Serial))
            continue;
        if (!Best || Distance(U.Cell, T.Cell) < Distance(U.Cell, Best->Cell) ||
            (Distance(U.Cell, T.Cell) == Distance(U.Cell, Best->Cell) && T.Serial < Best->Serial))
            Best = &T;
    }
    if (!Best)
        return false;
    Best->SealUntil = FMath::Max(Best->SealUntil, Tick + Rules.Duration);
    U.SealReady = Tick + Rules.Cooldown;
    U.AimCell = Best->Cell;
    SpiritLinks.Add({Tick * BattleTime::Ms, U.Serial, Best->Serial, U.Cell, Best->Cell, false});
    return true;
}

void FBattle::Possess(const FSoldier& Ghost)
{
    const int32 MaxRank = Cards[Ghost.Card].Spec(Ghost.Form).Ghost.PossessRank;
    FSoldier* Best = nullptr;
    int32 Nearest = MAX_int32;
    for (auto& T : Army)
    {
        if (T.HP <= 0 || T.Side == Ghost.Side || T.PossessedAt >= 0 || Cards[T.Card].Rank > MaxRank)
            continue;
        const int32 D = Distance(Ghost.Cell, T.Cell);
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
    T.Side = Ghost.Side;
    T.PossessedAt = Tick;
    T.Next = T.Home = T.AimCell = INDEX_NONE;
    T.HoldEdge = false;
    T.Progress = 0;
    T.AI = {};
    T.AI.Born = Tick;
    T.InterruptCharge();
    T.Bomber.BlastAt = T.Fireball.Cell = T.BlizzardCell = INDEX_NONE;
    T.Mage.Cell = T.Mage.Target = T.Angel.Cell = T.Angel.Target = INDEX_NONE;
    T.CastingUntil = 0;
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
    T.RevealHealth(Tick);
}
}
