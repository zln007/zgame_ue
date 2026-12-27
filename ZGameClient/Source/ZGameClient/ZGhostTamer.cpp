#include "ZBattle.h"

namespace ZGame
{
bool FGhostTamerRules::Load(const FRow& Row, bool Advanced, bool Archive)
{
    const FRow* Data = nullptr;
    if (!Row->TryGetObjectField(TEXT("ghostTamer"), Data))
        return false;
    const auto& R = **Data;
    // Embedded tables through hand 130 / building 67 only supported corpses.
    const bool CorpseOnly = Archive && !R.HasField(TEXT("executePercent"));
    if (!CorpseOnly && (!TryReadFixed(R, TEXT("executePercent"), ExecutePercent) ||
                       ExecutePercent <= 0 || ExecutePercent > 100))
        return false;
    if (!R.TryGetNumberField(TEXT("absorbRadius"), AbsorbRadius) ||
        !R.TryGetNumberField(TEXT("blinkSlot"), BlinkSlot) ||
        !R.TryGetNumberField(TEXT("lifeSlot"), LifeSlot) ||
        !R.TryGetNumberField(TEXT("killSlot"), KillSlot) ||
        !R.TryGetNumberField(TEXT("enhanceSlot"), EnhanceSlot) ||
        !R.TryGetNumberField(TEXT("blinkRange"), BlinkRange) ||
        !R.TryGetBoolField(TEXT("blinkActive"), BlinkActive))
        return false;
    int32 Used = 0;
    for (int32 Slot : {BlinkSlot, LifeSlot, KillSlot, EnhanceSlot})
    {
        if (Slot < 1 || Slot > 4 || (Used & (1 << Slot)))
            return false;
        Used |= 1 << Slot;
    }
    double BlinkSeconds = 0;
    if (!R.TryGetNumberField(TEXT("blinkCooldown"), BlinkSeconds) || BlinkSeconds < 0 ||
        !TryReadFixed(R, TEXT("hpPercent"), HPPercent) ||
        !TryReadFixed(R, TEXT("drainPercent"), DrainPercent) ||
        !TryReadFixed(R, TEXT("blinkAttackMul"), BlinkPower) ||
        !TryReadFixed(R, TEXT("regenPercent"), RegenPercent) ||
        !TryReadFixed(R, TEXT("cdReducePercent"), CDReducePercent) ||
        !TryReadFixed(R, TEXT("attackPercent"), AttackPercent) ||
        !TryReadFixed(R, TEXT("critPercent"), CritPercent) ||
        !TryReadFixed(R, TEXT("attackSpeedPercent"), AttackSpeedPercent) ||
        !TryReadFixed(R, TEXT("starEnhance"), StarEnhance))
        return false;
    BlinkCD = BattleTime::FromSeconds(BlinkSeconds);
    const TArray<TSharedPtr<FJsonValue>>* Ranks = nullptr;
    if (!R.TryGetArrayField(TEXT("rankEnhance"), Ranks) || Ranks->Num() != 4)
        return false;
    for (int32 I = 0; I < 4; ++I)
    {
        const double Val = (*Ranks)[I]->AsNumber();
        if (!FMath::IsFinite(Val) || Val < 0)
            return false;
        RankEnhance[I] = Val;
    }
    const bool BaseOk = AbsorbRadius >= 0 && BlinkRange > 0 && BlinkCD >= 0 &&
                        HPPercent > 0 && DrainPercent > 0 && DrainPercent <= 100 &&
                        BlinkPower > 0 && RegenPercent > 0 && RegenPercent <= 100 &&
                        CDReducePercent > 0 && CDReducePercent <= 100 &&
                        AttackPercent > 0 && CritPercent > 0 && AttackSpeedPercent > 0 &&
                        StarEnhance >= 0;
    if (!BaseOk)
        return false;
    if (Advanced)
    {
        double DomainSeconds = 0, DurationSeconds = 0;
        if (!R.TryGetBoolField(TEXT("domainActive"), DomainActive) ||
            !R.TryGetNumberField(TEXT("domainBaseRadius"), DomainBaseRadius) ||
            !R.TryGetNumberField(CorpseOnly ? TEXT("domainRangePerCorpse") : TEXT("domainRangePerSoul"), DomainRangePerSoul) ||
            !R.TryGetNumberField(TEXT("domainCooldown"), DomainSeconds) ||
            !R.TryGetNumberField(TEXT("domainDuration"), DurationSeconds) ||
            !TryReadFixed(R, TEXT("domainSlowPercent"), DomainSlowPercent) ||
            !TryReadFixed(R, TEXT("domainHealReducePercent"), DomainHealReducePercent))
            return false;
        DomainCD = BattleTime::FromSeconds(DomainSeconds);
        DomainDuration = BattleTime::FromSeconds(DurationSeconds);
        return DomainBaseRadius >= 0 && DomainRangePerSoul >= 0 &&
               DomainCD >= 0 && DomainDuration > 0 &&
               DomainSlowPercent > 0 && DomainSlowPercent <= 100 &&
               DomainHealReducePercent > 0 && DomainHealReducePercent <= 100;
    }
    return true;
}

FFixed FBattle::GhostTamerHealthMul(const FSoldier& U) const
{
    const auto& Card = Cards[U.Card];
    const auto& R = Card.Spec(U.Form).GhostTamer;
    if (!R.Enabled() || U.GhostTamer.Souls <= 0)
        return 1;
    const FFixed Mul = U.GhostTamer.EnhanceMul(U.Stars(Card), R);
    return 1 + (R.HPPercent / 100) * U.GhostTamer.Souls * Mul;
}

FFixed FBattle::GhostTamerAttackMul(const FSoldier& U) const
{
    const auto& Card = Cards[U.Card];
    const auto& R = Card.Spec(U.Form).GhostTamer;
    const int32 Stars = U.Stars(Card);
    if (!R.Enabled() || Stars < R.KillSlot || U.GhostTamer.JobCounts[1] <= 0)
        return 1;
    const FFixed Mul = U.GhostTamer.EnhanceMul(Stars, R);
    return 1 + (R.AttackPercent / 100) * U.GhostTamer.JobCounts[1] * Mul;
}

FFixed FBattle::GhostTamerAttackSpeedMul(const FSoldier& U) const
{
    const auto& Card = Cards[U.Card];
    const auto& R = Card.Spec(U.Form).GhostTamer;
    const int32 Stars = U.Stars(Card);
    if (!R.Enabled() || Stars < R.KillSlot || U.GhostTamer.JobCounts[3] <= 0)
        return 1;
    const FFixed Mul = U.GhostTamer.EnhanceMul(Stars, R);
    return 1 + (R.AttackSpeedPercent / 100) * U.GhostTamer.JobCounts[3] * Mul;
}

FFixed FBattle::CritChance(const FSoldier& U) const
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const int32 Stars = U.Stars(Card);
    FFixed Bonus = 0;
    const auto& R = Spec.GhostTamer;
    if (R.Enabled() && Stars >= R.KillSlot && U.GhostTamer.JobCounts[2] > 0)
        Bonus = (R.CritPercent / 100) * U.GhostTamer.JobCounts[2] * U.GhostTamer.EnhanceMul(Stars, R);
    return FMath::Clamp(Spec.Crit + Spec.Multipliers(Stars).CritBonus + Bonus, FFixed(0), FFixed(1));
}

int32 FBattle::GhostDomainRadius(const FSoldier& U) const
{
    const auto& R = Cards[U.Card].Spec(U.Form).GhostTamer;
    if (!R.HasDomain())
        return 0;
    return R.DomainBaseRadius + (U.GhostTamer.JobCounts[2] + U.GhostTamer.JobCounts[4]) * R.DomainRangePerSoul;
}

bool FBattle::InGhostDomainOf(int32 CasterSerial, int32 Cell) const
{
    if (!Tiles.IsValidIndex(Cell))
        return false;
    for (const auto& D : GhostDomains)
        if (D.Caster == CasterSerial && D.Active(Tick) && Distance(D.Cell, Cell) <= D.Radius)
            return true;
    return false;
}

FGhostDomainEffect FBattle::GhostDomainDebuff(const FSoldier& U) const
{
    FGhostDomainEffect Out;
    if (GhostDomains.IsEmpty() || U.HP <= 0 || U.OnTower() || !Tiles.IsValidIndex(U.Cell))
        return Out;
    for (const auto& D : GhostDomains)
    {
        if (!D.Active(Tick) || D.Side == U.Side || Distance(D.Cell, U.Cell) > D.Radius)
            continue;
        Out.SlowFraction = FMath::Max(Out.SlowFraction, D.SlowFraction);
        Out.HealReduceFraction = FMath::Max(Out.HealReduceFraction, D.HealReduceFraction);
    }
    return Out;
}

FGhostTamerSummary FBattle::GhostTamerSummary(const FSoldier& U) const
{
    FGhostTamerSummary Out;
    if (!Cards.IsValidIndex(U.Card))
        return Out;
    const auto& Card = Cards[U.Card];
    const auto& R = Card.Spec(U.Form).GhostTamer;
    if (!R.Enabled())
        return Out;
    const auto& GT = U.GhostTamer;
    const int32 Stars = U.Stars(Card);
    const FFixed Mul = GT.EnhanceMul(Stars, R);
    Out.Souls = GT.Souls;
    Out.Empowered = R.EnhanceSlot > 0 && Stars >= R.EnhanceSlot;
    Out.HasDomain = R.HasDomain();
    if (Out.Empowered && GT.EnhanceBonus > 0)
        Out.EnhanceBonusPercent = GT.EnhanceBonus * 100;
    if (GT.Souls > 0)
    {
        Out.HPBonusPercent = R.HPPercent * GT.Souls * Mul;
        Out.DrainPercent = R.DrainPercent * GT.Souls;
        if (Stars >= R.LifeSlot)
        {
            Out.RegenPercent = R.RegenPercent * GT.JobCounts[5] * Mul;
            Out.CDReducePercent = FMath::Min(FFixed(80), R.CDReducePercent * GT.JobCounts[4] * Mul);
        }
        if (Stars >= R.KillSlot)
        {
            Out.AttackBonusPercent = R.AttackPercent * GT.JobCounts[1] * Mul;
            Out.CritBonusPercent = R.CritPercent * GT.JobCounts[2] * Mul;
            Out.AttackSpeedPercent = R.AttackSpeedPercent * GT.JobCounts[3] * Mul;
        }
    }
    if (R.HasDomain())
    {
        Out.DomainRadius = GhostDomainRadius(U);
        Out.DomainSlowPercent = FMath::Min(FFixed(90), R.DomainSlowPercent * (GT.JobCounts[1] + GT.JobCounts[3]));
        Out.DomainHealReducePercent = FMath::Min(FFixed(100), R.DomainHealReducePercent * GT.JobCounts[5]);
    }
    return Out;
}

void FBattle::GrantGhostSoul(FSoldier& U, const FFallenUnit& Dead)
{
    const auto& R = Cards[U.Card].Spec(U.Form).GhostTamer;
    const FFixed OldMax = MaxHP(U);
    const auto& DeadCard = Cards[Dead.Card];
    const int32 OriginalSide = Dead.PossessedAt >= 0 ? 1 - Dead.Side : Dead.Side;
    const int32 Stars = Dead.HandStars >= 0 ? Dead.HandStars : DeadCard.BattleStars(OriginalSide, Dead.Form);
    const int32 Rank = FMath::Clamp(DeadCard.Rank, 1, 5);
    const int32 Job = DeadCard.JobId;
    auto& GT = U.GhostTamer;
    ++GT.Souls;
    ++GT.RankCounts[Rank];
    if (Job >= 1 && Job <= 5)
        ++GT.JobCounts[Job];
    GT.EnhanceBonus += (R.StarEnhance * Stars + R.RankEnhance[FMath::Min(Rank, 4) - 1]) / 100;
    if (GT.PulseAt == INDEX_NONE)
        GT.PulseAt = FMath::Max(0, Tick) + BattleTime::Hz;

    if (!U.OnTower())
    {
        const FFixed NewMax = MaxHP(U);
        U.HP = U.HP >= OldMax ? NewMax : FMath::Clamp(U.HP * NewMax / OldMax, FFixed::FromRaw(1), NewMax);
        U.RevealHealth(Tick);
    }
    const int32 StartMs = FMath::Max(Tick * BattleTime::Ms, Dead.ContactMs);
    GhostAbsorbs.Add({StartMs, Dead.Cell, Dead.Side, Dead.Slot, U.Serial, Job});
}

void FBattle::GatherUndeadSouls(const FFallenUnit& Dead)
{
    // Death is a range trigger for each living tamer. It never creates a resurrection target.
    for (auto& U : Army)
    {
        const auto& R = Cards[U.Card].Spec(U.Form).GhostTamer;
        if (U.HP > 0 && R.Enabled() && Distance(U.Cell, Dead.Cell) <= R.AbsorbRadius)
            GrantGhostSoul(U, Dead);
    }
}

void FBattle::ResolveGhostExecutions()
{
    for (const auto& U : Army)
    {
        const auto& R = Cards[U.Card].Spec(U.Form).GhostTamer;
        if (U.HP <= 0 || !R.Enabled())
            continue;
        // A linked death may kill this tamer before the next target.
        for (int32 I = 0; I < Army.Num() && U.HP > 0; ++I)
        {
            const auto& T = Army[I];
            if (T.Side == U.Side || T.HP <= 0 || T.Invincible(Tick) || Race(T) != 2 ||
                !FMath::IsWithinInclusive(Cards[T.Card].Rank, 1, 2) || Distance(U.Cell, T.Cell) > R.AbsorbRadius)
                continue;
            // Strictly below the threshold. Count the soul only after actual death, like any other kill.
            if (T.HP * 100 < MaxHP(T) * R.ExecutePercent)
                Strike(I, T.HP, 0, &U, false, INDEX_NONE, false, nullptr, EMageHit::GhostExecution);
        }
    }
}

void FBattle::AbsorbGhostCorpses()
{
    if (Fallen.IsEmpty())
        return;
    bool AnyTamer = false;
    for (const auto& U : Army)
        if (U.HP > 0 && Cards[U.Card].Spec(U.Form).GhostTamer.Enabled())
        {
            AnyTamer = true;
            break;
        }
    if (!AnyTamer)
        return;

    Fallen.RemoveAll([&](const FFallenUnit& F)
    {
        if (F.ReservedBy != INDEX_NONE || !Tiles.IsValidIndex(F.Cell))
            return false;
        int32 Best = INDEX_NONE, BestDist = MAX_int32;
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            const auto& U = Army[I];
            if (U.HP <= 0 || !Tiles.IsValidIndex(U.Cell))
                continue;
            const auto& R = Cards[U.Card].Spec(U.Form).GhostTamer;
            if (!R.Enabled())
                continue;
            const int32 D = Distance(U.Cell, F.Cell);
            if (D > R.AbsorbRadius)
                continue;
            if (Best < 0 || D < BestDist || (D == BestDist && U.Serial < Army[Best].Serial))
            {
                Best = I;
                BestDist = D;
            }
        }
        if (Best < 0)
            return false;

        GrantGhostSoul(Army[Best], F);
        return true;
    });
}

void FBattle::TickGhostTamer(FSoldier& U)
{
    auto& GT = U.GhostTamer;
    if (GT.Souls <= 0 || GT.PulseAt == INDEX_NONE || Tick < GT.PulseAt)
        return;
    GT.PulseAt += BattleTime::Hz;

    const auto& Card = Cards[U.Card];
    const auto& R = Card.Spec(U.Form).GhostTamer;
    const FFixed CurMax = MaxHP(U);

    // 3074 self-drain ignores wards/invincibility and leaves at least 1 HP. Never scaled by 3078.
    if (!U.OnTower() && U.HP > 1)
    {
        const FFixed RawDrain = CurMax * GT.Souls * (R.DrainPercent / 100);
        const FFixed Loss = FMath::Min(U.HP - FFixed(1), RawDrain);
        if (Loss > 0)
        {
            U.HP -= Loss;
            U.RevealHealth(Tick);
            Reports[U.Side][U.Card].Taken += Loss;
            FImpact Event{Tick, INDEX_NONE, U.Cell, Loss, false, U.Serial};
            Event.Decay = true;
            Impact(Event, nullptr);
        }
    }

    // 3076 healer-soul regeneration runs after self-drain and goes through Heal (subject to 110 & enemy domain).
    const int32 Stars = U.Stars(Card);
    if (Stars >= R.LifeSlot && GT.JobCounts[5] > 0)
    {
        const FFixed Gain = CurMax * GT.JobCounts[5] * (R.RegenPercent / 100) * GT.EnhanceMul(Stars, R);
        Heal(U, Gain, true, false);
    }
}

bool FBattle::GhostTamerBlinkTarget(const FSoldier& U, const FSoldier& T) const
{
    if (U.OnTower() || T.Cell == U.Cell || !CanAttack(U, T))
        return false;
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    const auto& R = Spec.GhostTamer;
    const bool InRange = Distance(U.Cell, T.Cell) <= R.BlinkRange || InGhostDomainOf(U.Serial, T.Cell);
    return InRange && Tiles[T.Cell].CanStand(U.Side, Spec.Flying, T.Cell == U.Next ? -1 : 0);
}

bool FBattle::TryGhostTamerCast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const auto& R = C.GhostTamer;
    const int32 Stars = U.Stars(Card);
    if (U.Sealed(Tick) || MovementLocked(U) || !C.AllowsCast(Order.Slot, Stars, Order))
        return false;

    if (Order.Slot == R.BlinkSlot && Tick >= U.GhostTamer.BlinkReady)
    {
        int32 Best = INDEX_NONE, Nearest = MAX_int32;
        const auto& Aim = Order.Target;
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            const auto& T = Army[I];
            if (!GhostTamerBlinkTarget(U, T) || Aim.Kind == EAITarget::Building ||
                (Aim.Kind == EAITarget::Unit && T.Serial != Aim.Id) ||
                (Aim.Kind == EAITarget::Cell && T.Cell != Aim.Cell))
                continue;
            const int32 D = Distance(U.Cell, T.Cell);
            if (D < Nearest || (D == Nearest && T.Serial < Army[Best].Serial))
            {
                Best = I;
                Nearest = D;
            }
        }
        if (Best < 0)
            return false;
        if (BlockedByContract(U, R.BlinkSlot, R.BlinkCD, U.GhostTamer.BlinkReady))
            return false;
        Teleports.Add({U.Serial, U.Cell, U.Next, Army[Best].Cell, Tick, U.Progress, U.Slot});
        U.GhostTamer.BlinkReady = StartCooldown(U, R.BlinkSlot, R.BlinkCD);
        Relocate(U, Army[Best].Cell);
        U.AimCell = U.Cell;
        U.AttackAge = 0;
        U.Recovery = C.RecoveryTicks(U.Form);
        const auto Kind = AttackKind(U);
        const FFixed Attack = EffectiveAttack(U, Auras(U), false, &Army[Best]);
        Strike(Best, Attack * R.BlinkPower, DefenseScaleFor(Kind), &U, false,
               INDEX_NONE, false, nullptr, EMageHit::GhostBlink, Kind);
        return true;
    }

    if (Order.Slot == FGhostTamerRules::Domain && R.HasDomain() &&
        (U.Next < 0 || U.HoldEdge) && Tick >= U.GhostTamer.DomainReady)
    {
        if (BlockedByContract(U, FGhostTamerRules::Domain, R.DomainCD, U.GhostTamer.DomainReady))
            return false;
        U.GhostTamer.DomainReady = StartCooldown(U, FGhostTamerRules::Domain, R.DomainCD);
        GhostDomains.RemoveAll([&](const FGhostDomain& D) { return D.Caster == U.Serial; });
        const auto& GT = U.GhostTamer;
        const FFixed DomainSlow = FMath::Min(FFixed::Percent(90), (R.DomainSlowPercent / 100) * (GT.JobCounts[1] + GT.JobCounts[3]));
        const FFixed DomainHealReduce = FMath::Min(FFixed(1), (R.DomainHealReducePercent / 100) * GT.JobCounts[5]);
        GhostDomains.Add({U.Serial, U.Side, U.Cell, GhostDomainRadius(U), Tick, Tick + R.DomainDuration,
                          DomainSlow, DomainHealReduce, U.Slot});
        U.PlaySkill(FGhostTamerRules::Domain, Tick);
        return true;
    }
    return false;
}
}
