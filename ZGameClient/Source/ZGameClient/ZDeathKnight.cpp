#include "ZBattle.h"

namespace ZGame
{
namespace
{
bool CanSacrifice(const FBattle& G, const FSoldier& Caster, const FSoldier& Target, int32 Range)
{
    return Target.Serial != Caster.Serial && Target.Side == Caster.Side &&
           Target.HP > 0 && !Target.Invincible(G.Tick) && Target.Bomber.BlastAt < 0 &&
           (G.RevisedSkillAreas() ? !Target.OnTower() && G.Reach(Caster, Target) <= Range : Target.Cell == Caster.Cell);
}
}

bool FDeathKnightRules::Load(const FRow& Row)
{
    const FRow* Data = nullptr;
    if (!Row->TryGetObjectField(TEXT("deathKnight"), Data))
        return false;
    const auto& R = **Data;
    if (!R.TryGetNumberField(TEXT("soulSlot"), Souls) || !R.TryGetNumberField(TEXT("fearSlot"), Fear) ||
        !R.TryGetNumberField(TEXT("auraSlot"), Aura) || !R.TryGetNumberField(TEXT("pactSlot"), Pact))
        return false;
    int32 Used = 0;
    for (int32 Slot : {Souls, Fear, Aura, Pact})
    {
        if (Slot < 1 || Slot > 4 || (Used & (1 << Slot)))
            return false;
        Used |= 1 << Slot;
    }
    auto Seconds = [&](const TCHAR* Key) { return BattleTime::FromSeconds(R.GetNumberField(Key)); };
    Lifetime = Seconds(TEXT("lifetime"));
    ArmyCD = Seconds(TEXT("armyCooldown"));
    Invulnerable = Seconds(TEXT("invulnerable"));
    Refund = Seconds(TEXT("refund"));
    FearTicks = Seconds(TEXT("fearDuration"));
    FearCD = Seconds(TEXT("fearCooldown"));
    FearChance = FFixed(R.GetNumberField(TEXT("fearChance"))) / 100;
    DarkAura = FFixed(R.GetNumberField(TEXT("aura"))) / 100;
    Heal = FFixed(R.GetNumberField(TEXT("heal"))) / 100;
    Attack = FFixed(R.GetNumberField(TEXT("attack"))) / 100;
    PactTicks = Seconds(TEXT("pactDuration"));
    PactCD = Seconds(TEXT("pactCooldown"));
    R.TryGetNumberField(TEXT("pactRange"), PactRange);
    ReleaseTicks = FMath::DivideAndRoundUp(R.GetIntegerField(TEXT("releaseMs")), BattleTime::Ms);
    CastTicks = FMath::DivideAndRoundUp(R.GetIntegerField(TEXT("castMs")), BattleTime::Ms);
    return Lifetime > 0 && ArmyCD > 0 && Invulnerable > 0 && Refund > 0 && FearTicks > 0 &&
        FearCD > 0 && FearChance > 0 && FearChance <= 1 && DarkAura > 0 && Heal > 0 && Attack > 0 &&
        PactTicks > 0 && PactCD > 0 && ReleaseTicks > 0 && CastTicks > ReleaseTicks;
}

FFixed FBattle::EffectiveAttack(const FSoldier& U, const FAuras& Bonuses, bool Charged, const FSoldier* Target) const
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const FCard* Victim = Target ? &Cards[Target->Card] : nullptr;
    // Use the form's movement type even during a temporary landing. Older tapes checked only job.
    const bool Flying = Victim && Victim->Spec(Target->Form).Flying &&
                        (ReplayRules != EReplayRules::Hand99Building56 && !LegacyReplay());
    const bool Fortified = Victim && Victim->Spec(Target->Form).Fortified;
    const FFixed Base = Spec.AttackPower(U.Stars(Card), Charged && !Fortified, Victim ? Victim->JobId : 0, Flying, Fortified) *
                        (1 + U.Oni.Stacks(Tick) * Spec.Oni.AttackBonus) * GhostTamerAttackMul(U);
    // Garrisoned attacks belong to the soldier. The platform supplies health and armor.
    const FFixed EquipmentScale = PowerScale(U.Side, Race(U), Spec.Oni.Enabled()) +
        (U.Gear.HelmUntil > Tick && U.Raised() ? Passive(U.Side, Equipment::EEffect::SoulHelm) / 100 : 0);
    // The sacrifice already contributed its effective attack. Do not scale that bonus by the aura twice.
    return (Base * EquipmentScale * Bonuses.AttackMultiplier() + U.Knight.Bonus(Tick)) * U.AttackMul(Tick);
}

void FBattle::KnightTargets(const FSoldier& U, FAIAbility& Options) const
{
    const auto& R = Cards[U.Card].Spec(U.Form).Knight;
    // Pact targets one allied soldier, never a hostile unit or an entire hex.
    if (Options.Slot == R.Pact)
    {
        if (U.HP >= MaxHP(U) || U.BlocksHeal(Tick))
            return;
        for (int32 I = 0; I < Army.Num(); ++I)
            if (CanSacrifice(*this, U, Army[I], R.PactRange))
                Options.Eligible.Add(I);
        return;
    }
    const bool Raise = Options.Slot == R.Army;
    const int32 Radius = int32(SkillRadius(TEXT("1026")));
    if (!Raise && Options.Slot != R.Fear)
        return;
    auto Visit = [&](int32 Cell)
    {
        if (Raise && !Fallen.ContainsByPredicate([&](const FFallenUnit& F)
            { return F.ReservedBy < 0 && Distance(Cell, F.Cell) <= Radius && RaiseCell(U.Side, F) >= 0; }))
            return;
        bool Valid = Raise;
        const auto Candidates = Raise ? Tiles[Cell].Occupants : SkillTargets(Cell, TEXT("3056"));
        for (int32 I : Candidates)
        {
            const auto& T = Army[I];
            if (T.HP <= 0 || (T.Side == U.Side ? !Raise : T.Invincible(Tick)))
                continue;
            Options.Eligible.Add(I);
            Valid = true;
        }
        if (Valid)
            Options.Cells.Add(Cell);
    };
    // The current rider is melee. Range governs the centre, independently of the six-hex splash.
    Visit(U.Cell);
    if (Options.Range > 0)
        for (int32 I = 0; I < Tiles.Num(); ++I)
            if (I != U.Cell && Distance(U.Cell, I) <= Options.Range)
                Visit(I);
}

bool FBattle::TryKnightCast(FSoldier& U, const FAIOrder& Order)
{
    if (U.Sealed(Tick) || MovementLocked(U) || (U.Next >= 0 && !U.HoldEdge))
        return false;
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& R = Spec.Knight;
    auto& S = U.Knight;
    const int32 Slot = Order.Kind == EAIIntent::Cast ? Order.Slot : R.Pact;
    if (!Spec.AllowsCast(Slot, U.Stars(Card), Order) || Tick < S.ReadyAt(R, Slot))
        return false;

    if (Slot == R.Pact)
    {
        FAIAbility Options{Slot, 0, 0, 0, false};
        KnightTargets(U, Options);
        const FSoldier* Best = nullptr;
        for (int32 I : Options.Eligible)
        {
            const auto& T = Army[I];
            // Prefer temporary troops, then lowest health, with a stable tie break.
            if (!Best || (T.ExpiresAt >= 0) > (Best->ExpiresAt >= 0) ||
                ((T.ExpiresAt >= 0) == (Best->ExpiresAt >= 0) &&
                 (T.HP < Best->HP || (T.HP == Best->HP && T.Serial < Best->Serial))))
                Best = &T;
        }
        if (!Best)
            return false;
        S.Victim = Best->Serial;
        S.Cell = RevisedSkillAreas() ? Best->Cell : U.Cell;
        S.PactReady = StartCooldown(U, Slot, R.PactCD);
    }
    else
    {
        FAIAbility Options{Slot, 0, 0, Spec.Range, true};
        KnightTargets(U, Options);
        if (Options.Cells.IsEmpty())
            return false;
        const int32 Cell = Order.Target.Kind == EAITarget::None ? Options.Cells[0] : Order.Target.Cell;
        if (!Options.Cells.Contains(Cell))
            return false;
        const int32 Cooldown = Slot == R.Army ? FMath::Max(1, R.ArmyCD -
            BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::NightBanner))) : R.FearCD;
        if (BlockedByContract(U, Slot, Cooldown,
                              Slot == R.Army ? S.ArmyReady : S.FearReady)) return false;
        S.Cell = Cell;
        if (Slot == R.Army)
        {
            const int32 Radius = int32(SkillRadius(TEXT("1026")));
            for (auto& F : Fallen)
                if (F.ReservedBy < 0 && Distance(Cell, F.Cell) <= Radius)
                    F.ReservedBy = U.Serial;
            S.ArmyReady = StartCooldown(U, Slot, Cooldown);
        }
        else
            S.FearReady = StartCooldown(U, Slot, R.FearCD);
    }
    U.AimCell = S.Cell;
    U.PlaySkill(Slot, Tick);
    if (U.HP <= 0)
        ReleaseKnightCast(U); // Explicit AI death trigger has no living windup.
    else
        U.CastingUntil = Tick + R.CastTicks;
    return true;
}

void FBattle::ReleaseKnightCast(FSoldier& U)
{
    const auto& R = Cards[U.Card].Spec(U.Form).Knight;
    auto& S = U.Knight;
    if (U.SkillSlot == R.Army)
        PendingArmies.Add({U.Serial, U.Side, U.Card, U.Form, S.Cell});
    else if (U.SkillSlot == R.Fear)
    {
        // Store the locked hex at release. A moving target does not drag the field with it.
        if (auto* Burst = FearBursts.FindByPredicate([&](const FFearBurst& B) { return B.Cell == S.Cell; }))
            Burst->StartMs = Tick * BattleTime::Ms;
        else
            FearBursts.Add({S.Cell, Tick * BattleTime::Ms});
        for (int32 I : SkillTargets(S.Cell, TEXT("3056")))
        {
            auto& T = Army[I];
            if (T.HP > 0 && T.Side != U.Side && !T.Invincible(Tick))
                T.Fear = {Tick + R.FearTicks, R.FearChance, U.Side, Tick * BattleTime::Ms};
        }
    }
    else if (U.SkillSlot == R.Pact && U.HP < MaxHP(U) && !U.BlocksHeal(Tick))
    {
        for (auto& T : Army)
        {
            if (T.Serial != S.Victim || !CanSacrifice(*this, U, T, R.PactRange))
                continue;
            const FFixed Attack = EffectiveAttack(T) * R.Attack;
            Heal(U, T.HP * R.Heal, false); // The pact draws its own transfer and healing pulse.
            S.Pacts.Add({Tick + R.PactTicks, Attack});
            T.Consumed = true;
            T.HP = 0; // A sacrifice has no corpse, enemy kill credit or damage report.
            SoulTrails.Add({Tick * BattleTime::Ms, T.Cell, T.Side, T.Slot, U.Serial, true, T.Serial});
            break;
        }
    }
}

void FBattle::ResolveKnights()
{
    for (auto& U : Army)
    {
        auto& S = U.Knight;
        if (S.Cell < 0)
            continue;
        const auto& R = Cards[U.Card].Spec(U.Form).Knight;
        if (U.HP > 0 && Tick < U.CastingUntil - R.CastTicks + R.ReleaseTicks)
            continue;
        if (U.HP > 0 && !U.Frost.Disabled(Tick))
            ReleaseKnightCast(U);
        else if (U.SkillSlot == R.Army)
            for (auto& F : Fallen)
                if (F.ReservedBy == U.Serial)
                    F.ReservedBy = INDEX_NONE;
        S.Cell = S.Victim = INDEX_NONE;
    }
}

void FBattle::GatherSouls(const FSoldier& Dead)
{
    // 3054 only refunds cooldown. It leaves the corpse available to revival and summoning.
    auto Visit = [&](int32 Cell)
    {
        for (int32 I : Tiles[Cell].Occupants)
        {
            auto& U = Army[I];
            const auto& Card = Cards[U.Card];
            const auto& R = Card.Spec(U.Form).Knight;
            if (!R.Enabled() || U.HP <= 0 || U.Stars(Card) < R.Souls)
                continue;
            if (U.Knight.ArmyReady > Tick && !U.CooldownWait(R.Army, U.Knight.ArmyReady - Tick))
                U.Knight.ArmyReady = FMath::Max(Tick, U.Knight.ArmyReady - R.Refund);
            if (!Dead.Consumed || !SoulTrails.ContainsByPredicate([&](const FSoulTrail& L)
                { return L.Pact && L.Receiver == U.Serial && L.StartMs == Tick * BattleTime::Ms; }))
                SoulTrails.Add({FMath::Max(Tick * BattleTime::Ms, Dead.DeathContactMs),
                                Dead.Cell, Dead.Side, Dead.Slot, U.Serial, false});
        }
    };
    VisitSkillCells(Dead.Cell, int32(SkillRadius(TEXT("3054"))), Visit);
}

bool FBattle::RaiseSoldier(const FRaisedArmy& Cast, const FFallenUnit& F, FFixed Life)
{
    const int32 At = RaiseCell(Cast.Side, F);
    if (At < 0) return false;
    const auto& R = Cards[Cast.Card].Spec(Cast.Form).Knight;
    const int32 Original = F.PossessedAt >= 0 ? 1 - F.Side : F.Side;
    const int32 Stars = F.HandStars >= 0 ? F.HandStars : Cards[F.Card].BattleStars(Original, F.Form);
    Place(Cast.Side, At, F.Card, INDEX_NONE, F.Form, Stars);
    auto& T = Army.Last();
    T.RaisedAt = Tick;
    T.HP = MaxHP(T) * Life;
    if (Cast.Form == EUnitForm::Advanced)
        T.ShieldUntil = T.DeathWardUntil = Tick + R.Invulnerable;
    else
        T.ExpiresAt = Tick + R.Lifetime;
    const int32 Duration = BattleTime::FromSeconds(Passive(Cast.Side, Equipment::EEffect::SoulHelm, 1));
    if (Duration > 0) T.Gear.HelmUntil = Tick + Duration;
    OnRevived(T);
    T.RevealHealth(Tick);
    return true;
}

void FBattle::SpawnArmies()
{
    // Army can reallocate here. Each body is consumed only after a legal landing is found.
    for (const auto& Cast : PendingArmies)
    {
        const int32 Raised = Fallen.RemoveAll([&](FFallenUnit& F)
        {
            if (F.ReservedBy != Cast.Caster)
                return false;
            F.ReservedBy = INDEX_NONE;
            return RaiseSoldier(Cast, F, 1);
        });
        if (Raised && Tiles.IsValidIndex(Cast.Cell) && HasSet(Cast.Side, Equipment::UndeadCourt))
            ArmyBanners.Add({Cast, Tick + ArmyBannerRules().Seconds * BattleTime::Hz});
    }
    PendingArmies.Reset();
}

void FBattle::ExpireSummons()
{
    SoulTrails.RemoveAll([&](const FSoulTrail& L) { return Tick * BattleTime::Ms - L.StartMs >= L.LifetimeMs(); });
    FearBursts.RemoveAll([&](const FFearBurst& B) { return Tick * BattleTime::Ms - B.StartMs >= B.LifetimeMs; });
    Army.RemoveAll([&](const FSoldier& U)
    {
        if (U.HP <= 0)
            return false;
        if (U.ExpiresAt >= 0 && Tick >= U.ExpiresAt)
        {
            // A raised angel can disappear in the middle of reserving a corpse.
            ReleaseSoulReservations(U.Serial);
            for (auto& F : Fallen)
                if (F.ReservedBy == U.Serial)
                    F.ReservedBy = INDEX_NONE;
            return true;
        }
        return U.Oni.Clone() && Tick >= U.Oni.CloneUntil;
    });
}
}
