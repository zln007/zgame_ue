#include "ZBattle.h"

namespace ZGame
{
bool FOniRules::Load(const FRow& Row)
{
    const FRow* Passive = nullptr;
    double Seconds = 0;
    if (!Row->TryGetObjectField(TEXT("ghostCleave"), Passive) || !Row->TryGetNumberField(TEXT("curseSeconds"), Seconds) ||
        Seconds <= 0)
        return false;
    CurseTicks = BattleTime::FromSeconds(Seconds);
    Chance = (*Passive)->GetNumberField(TEXT("chance"));
    for (const auto& V : Row->GetArrayField(TEXT("skills")))
    {
        const auto& Skill = V->AsObject();
        if (!Skill->GetBoolField(TEXT("active")))
            continue;
        const int32 Id = Skill->GetIntegerField(TEXT("id")), Slot = Skill->GetIntegerField(TEXT("slot"));
        if (Id == 3045 && Slot == Blade)
        {
            const auto& Fire = Skill->GetObjectField(TEXT("yomiBlade"));
            if (Fire->GetIntegerField(TEXT("damageType")) != 102)
                return false;
            double Lifetime = 0, Cooldown = 0;
            if (!Skill->TryGetNumberField(TEXT("duration"), Lifetime) || Lifetime <= 0 ||
                !Skill->TryGetNumberField(TEXT("cooldown"), Cooldown) || Cooldown < 0)
                return false;
            BladeDuration = BattleTime::FromSeconds(Lifetime);
            BladeCD = BattleTime::FromSeconds(Cooldown);
            YomiDuration = BattleTime::FromSeconds(Fire->GetNumberField(TEXT("yomiSeconds")));
            MaxStacks = Fire->GetIntegerField(TEXT("maxStacks"));
            if (!TryReadFixed(*Fire, TEXT("attackPerStack"), AttackPerStack) ||
                !TryReadFixed(*Fire, TEXT("blastAttackMul"), BlastAttackMul))
                return false;
        }
        if (Id == 3047 && Slot == Blink)
        {
            BlinkRange = Skill->GetIntegerField(TEXT("range"));
            BlinkPower = Skill->GetNumberField(TEXT("attackMul"));
            BlinkCD = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("cooldown")));
        }
        if (Id == 3049 && Slot == Split)
        {
            CloneAttack = FFixed(Skill->GetObjectField(TEXT("oniClone"))->GetNumberField(TEXT("attackPercent"))) / 100;
            CloneDuration = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("duration")));
            SplitCD = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("cooldown")));
        }
    }
    return Enabled() && YomiDuration > 0 && MaxStacks > 0 && AttackPerStack > 0 && BlastAttackMul > 0 &&
           BlinkRange > 0 && BlinkPower > 0 && BlinkCD >= 0 &&
           Chance >= 0 && Chance <= 1 && CloneAttack > 0 && CloneAttack <= 1 && CloneDuration > 0 && SplitCD >= 0;
}

bool FOniRules::LoadMask(const FRow& Stats)
{
    const FRow* Skill = nullptr;
    if (!Stats->TryGetObjectField(TEXT("awakening"), Skill) || (*Skill)->GetIntegerField(TEXT("id")) != 3050 ||
        (*Skill)->GetIntegerField(TEXT("slot")) != Mask || !(*Skill)->GetBoolField(TEXT("active")))
        return false;
    MaskDuration = BattleTime::FromSeconds((*Skill)->GetNumberField(TEXT("duration")));
    MaskCD = BattleTime::FromSeconds((*Skill)->GetNumberField(TEXT("cooldown")));
    const auto& Buff = (*Skill)->GetObjectField(TEXT("awaken"));
    if (!Buff->TryGetNumberField(TEXT("radius"), MaskRadius) || MaskRadius < 0 || MaskRadius > 1)
        return false;
    MaskDamage = FFixed(Buff->GetNumberField(TEXT("damagePercent"))) / 100;
    Drain = FFixed(Buff->GetNumberField(TEXT("lifestealPerTarget"))) / 100;
    if (!TryReadFixed(*Buff, TEXT("attackPerTarget"), AttackBonus))
        return false;
    AttackBonus /= 100;
    Move = FFixed(Buff->GetNumberField(TEXT("moveSpeedPerTarget"))) / 100;
    Bonus = FFixed(Buff->GetNumberField(TEXT("cleavePerTarget"))) / 100;
    ExtraTicks = BattleTime::FromSeconds(Buff->GetNumberField(TEXT("yomiSecondsPerTarget")));
    return MaskDuration > 0 && MaskCD >= 0 && MaskDamage > 0 && MaskDamage <= 1 &&
           Drain >= 0 && AttackBonus >= 0 && Move >= 0 && Bonus >= 0 && ExtraTicks >= 0;
}

bool FBattle::BlinkTarget(const FSoldier& U, const FSoldier& T) const
{
    if (U.OnTower() || T.Cell == U.Cell || !CanAttack(U, T))
        return false;
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    const auto& Landing = Tiles[T.Cell];
    return Landing.Side == T.Side && Distance(U.Cell, T.Cell) <= Spec.Oni.BlinkRange &&
           Landing.CanStand(U.Side, Spec.Flying, T.Cell == U.Next ? -1 : 0);
}

FIntPoint FBattle::CloneCells(const FSoldier& U) const
{
    FIntPoint Cells(INDEX_NONE, INDEX_NONE);
    if (U.Oni.Clone() || U.Serial < 0 || Army.ContainsByPredicate([&](const FSoldier& V)
        { return V.HP > 0 && V.Oni.Owner == U.Serial; }))
        return Cells;

    // Reserve two places or none, preferring the caster's tile. Count includes incoming units.
    auto Offer = [&](int32 Cell)
    {
        const auto& T = Tiles[Cell];
        if (!T.CanStand(U.Side, false))
            return;
        if (Cells.X < 0)
            Cells.X = Cell;
        if (T.CanStand(U.Side, false, int32(Cells.X == Cell)))
            Cells.Y = Cell;
    };
    Offer(U.Cell);
    for (int32 N : Tiles[U.Cell].Adjacent)
    {
        if (Cells.Y >= 0)
            break;
        Offer(N);
    }
    return Cells;
}

void FBattle::SpawnClones(int32 Parent)
{
    const auto& Rules = Cards[Army[Parent].Card].Spec(Army[Parent].Form).Oni;
    Army[Parent].Oni.SplitReady = StartCooldown(Army[Parent], Rules.Split, Rules.SplitCD);
    Army[Parent].Oni.SplitAt = Tick;
    for (int32 Cell : {PendingClones.X, PendingClones.Y})
    {
        Place(Army[Parent].Side, Cell, Army[Parent].Card, INDEX_NONE, Army[Parent].Form, Army[Parent].HandStars);
        const auto& U = Army[Parent]; // Place may have moved the array.
        auto& V = Army.Last();
        V.HP = U.OnTower() ? MaxHP(V) * U.HP / MaxHP(U) : U.HP;
        V.Cooldown = U.Cooldown;
        V.Oni.Owner = U.Serial;
        V.Oni.SplitAt = Tick;
        V.Oni.Attack = Rules.CloneAttack;
        V.Oni.CloneUntil = Tick + Rules.CloneDuration;
        V.Oni.BlinkReady = U.Oni.BlinkReady;
        V.CastDuration[Rules.Blink] = U.CastDuration[Rules.Blink];
        V.Oni.BladeUntil = U.Oni.BladeUntil;
        V.Oni.BladeReady = U.Oni.BladeReady;
        V.CastDuration[Rules.Blade] = U.CastDuration[Rules.Blade];
        if (V.Oni.BladeActive(Tick))
            V.Oni.BladeStartMs = V.MotionMs(Tick);
    }
    PendingClones = {INDEX_NONE, INDEX_NONE};
}

FBattle::FOniTargets FBattle::MaskTargets(const FSoldier& U) const
{
    FOniTargets Targets;
    const bool Physical = TypedSkillDamage() && AttackKind(U) == EDamageKind::Physical;
    auto Visit = [&](int32 Cell)
    {
        for (int32 I : Tiles[Cell].Occupants)
            if (&Army[I] != &U && Army[I].HP > 0 && !Army[I].Invincible(Tick) &&
                !(Physical && Cards[Army[I].Card].Spec(Army[I].Form).Ghost.ImmunePhysical))
                Targets.Add(I);
    };
    Visit(U.Cell);
    if (Cards[U.Card].Spec(U.Form).Oni.MaskRadius)
        for (int32 Cell : Tiles[U.Cell].Adjacent)
            Visit(Cell);
    return Targets;
}

bool FBattle::TryOniCast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const auto& R = C.Oni;
    const int32 Stars = U.Stars(Card);
    if (U.Sealed(Tick) || MovementLocked(U) || !C.AllowsCast(Order.Slot, Stars, Order) ||
        (Order.Slot != FOniRules::Blink && U.Next >= 0 && !U.HoldEdge))
        return false;
    if (Order.Slot == FOniRules::Blade && !U.Oni.BladeActive(Tick) && Tick >= U.Oni.BladeReady)
    {
        if (BlockedByContract(U, R.Blade, R.BladeCD, U.Oni.BladeReady)) return false;
        U.Oni.BladeUntil = Tick + R.BladeDuration;
        // The embedded rank-one parameter in hand 102 was seconds of blade duration.
        if (ReplayRules == EReplayRules::Hand102)
            U.Oni.BladeUntil += BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::YomiMask));
        U.Oni.BladeReady = StartCooldown(U, R.Blade, R.BladeCD);
        U.Oni.BladeStartMs = U.MotionMs(Tick);
        U.PlaySkill(R.Blade, Tick);
        return true;
    }
    if (Order.Slot == FOniRules::Split && U.Oni.SplitReady <= Tick)
    {
        const auto Cells = CloneCells(U);
        if (Cells.Y < 0 || BlockedByContract(U, R.Split, R.SplitCD, U.Oni.SplitReady)) return false;
        PendingClones = Cells;
        return true;
    }
    if (Order.Slot == FOniRules::Blink && Tick >= U.Oni.BlinkReady)
    {
        int32 Best = INDEX_NONE, Nearest = MAX_int32;
        const auto& Aim = Order.Target;
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            const auto& T = Army[I];
            if (!BlinkTarget(U, T) || Aim.Kind == EAITarget::Building ||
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
        if (BlockedByContract(U, R.Blink, R.BlinkCD, U.Oni.BlinkReady)) return false;
        // Presentation only. Relocate releases both the cell and any in-flight reservation.
        Teleports.Add({U.Serial, U.Cell, U.Next, Army[Best].Cell, Tick, U.Progress, U.Slot});
        U.Oni.BlinkReady = StartCooldown(U, R.Blink, R.BlinkCD);
        Relocate(U, Army[Best].Cell);
        U.Oni.EnchantedSwing = U.Oni.BladeActive(Tick);
        U.Oni.Cleaved = false;
        U.AimCell = U.Cell;
        U.AttackAge = 0;
        U.Recovery = C.RecoveryTicks(U.Form);
        const auto Kind = AttackKind(U);
        const FFixed Attack = EffectiveAttack(U);
        FFixed BlinkDamage = Attack * R.BlinkPower;
        if (LegacyBracers())
            BlinkDamage *= 1 + Passive(U.Side, Equipment::EEffect::YomiBracers) / 100;
        const FStrikeResult Result = Strike(Best, BlinkDamage, Kind == EDamageKind::Magic ? FFixed::Percent(80) : 1, &U, false,
                                    INDEX_NONE, false, nullptr, EMageHit::BlinkSlash, Kind);
        OniHit(U, Best, Result, Attack);
        return true;
    }
    if (Order.Slot != FOniRules::Mask || U.Oni.Clone() || U.Oni.MaskReady > Tick)
        return false;

    // Count contacts first so the duration of an applied flame never depends on iteration order.
    const auto Targets = MaskTargets(U);
    if (Targets.IsEmpty())
        return false;
    if (BlockedByContract(U, R.Mask, R.MaskCD, U.Oni.MaskReady)) return false;
    // The set changes only the mask buff. Empty cells count, off-board cells and neutrals do not add capacity.
    const int32 Cells = 1 + (R.MaskRadius ? Tiles[U.Cell].Adjacent.Num() : 0);
    U.Oni.Hits = HasSet(U.Side, Equipment::DemonCourt) ? Cells * 2 * FTile::CapacityPerTeam : Targets.Num();
    U.Oni.MaskReady = StartCooldown(U, R.Mask, R.MaskCD);
    U.Oni.MaskUntil = Tick + R.MaskDuration;
    const FFixed Attack = EffectiveAttack(U);
    const EDamageKind Kind = TypedSkillDamage() ? AttackKind(U) : EDamageKind::Untyped;
    const FFixed DefenseScale = TypedSkillDamage() ? DefenseScaleFor(Kind) : FFixed(0);
    const FMageSource Owner{U.Serial, U.Side, U.Card, U.Cell, U.Form, Kind};
    for (int32 I : Targets)
    {
        const FStrikeResult Result = Strike(I, MaxHP(Army[I]) * R.MaskDamage, DefenseScale, nullptr, false,
                                    U.Cell, false, &Owner, EMageHit::Awakening, Kind);
        OniHit(U, I, Result, Attack, true);
    }
    return true;
}

void FBattle::OniHit(FSoldier& U, int32 Target, FStrikeResult Hit, FFixed Attack, bool Awakening)
{
    const FFixed Amount = Hit.Amount;
    auto& T = Army[Target];
    if (Amount <= 0)
        return;
    const auto& Card = Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const auto& R = C.Oni;
    const int32 Hits = U.Oni.Stacks(Tick);
    if (!Awakening && Hits && U.Side != T.Side)
        Heal(U, Amount * Hits * R.Drain, false);
    if (T.HP <= 0 || Hit.Revived)
        return;
    const int32 Stars = U.Stars(Card);
    const int32 CurseTicks = Stars >= FOniRules::Curse ? R.CurseTicks : 0;
    if (CurseTicks || U.Oni.BladeActive(Tick))
    {
        T.BeforeOniHit = T.VisibleMarks(Tick, Tick * BattleTime::Ms);
        T.BeforeOniHit.ContactMs = Impacts.Last().ContactMs();
    }
    if (CurseTicks)
        T.NoHealUntil = FMath::Max(T.NoHealUntil, Tick + CurseTicks);
    if (!U.Oni.BladeActive(Tick) || T.Side == U.Side)
        return;
    auto& Fire = T.Yomi;
    const int32 Stacks = Fire.Active(Tick) ? Fire.Stacks + 1 : 1;
    const FMageSource Owner{U.Serial, U.Side, U.Card, U.Cell, U.Form, AttackKind(U)};
    if (Stacks >= R.MaxStacks)
    {
        // Keep the animation phase until the pending fifth strike reaches the victim.
        const int32 Ignited = Fire.FirstContactMs;
        Fire = {};
        Fire.FirstContactMs = Ignited;
        Strike(Target, Attack * Stacks * R.BlastAttackMul, FFixed::Percent(80), nullptr, false, U.Cell, false, &Owner,
               EMageHit::YomiBlast, EDamageKind::Magic, Impacts.Last().DelayMs);
        return;
    }
    // Refresh expiration without postponing the next pulse. The snapshot survives the caster's death.
    Fire = {Owner, Stacks, Stacks == 1 ? Tick + BattleTime::Hz : Fire.Next,
            Tick + R.YomiDuration + Hits * R.ExtraTicks, Attack * R.AttackPerStack, CurseTicks,
            Stacks == 1 ? Impacts.Last().ContactMs() : Fire.FirstContactMs};
}

void FBattle::TickYomi(FSoldier& U)
{
    auto& Fire = U.Yomi;
    if (Fire.Next <= Tick && Tick <= Fire.Until)
    {
        const auto Owner = Fire.Owner;
        Fire.Next += BattleTime::Hz;
        const EDamageKind Resolved = Owner.Kind != EDamageKind::Untyped ? Owner.Kind : EDamageKind::Magic;
        const EDamageKind Kind = TypedSkillDamage() ? Resolved : EDamageKind::Untyped;
        const FFixed DefenseScale = TypedSkillDamage() ? DefenseScaleFor(Kind) : FFixed(0);
        const FStrikeResult Result = Strike(int32(&U - Army.GetData()), Fire.Stacks * Fire.Damage, DefenseScale, nullptr, false,
                                    Owner.Cell, false, &Owner, EMageHit::Yomi, Kind);
        if (Result.Amount > 0 && U.HP > 0 && Fire.CurseTicks)
            U.NoHealUntil = FMath::Max(U.NoHealUntil, Tick + Fire.CurseTicks);
    }
    if (Tick >= Fire.Until)
        Fire = {};
}
}
