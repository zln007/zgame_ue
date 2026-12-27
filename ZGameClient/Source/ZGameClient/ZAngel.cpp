#include "ZBattle.h"

namespace ZGame
{
bool FAngelRules::Load(const FRow& Row, bool Advanced)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("angel"), Config))
        return false;
    const auto& Passive = (*Config)->GetObjectField(TEXT("passives"));
    HPMul = Passive->GetNumberField(TEXT("hpMul"));
    DefenseMul = Passive->GetNumberField(TEXT("defenseMul"));
    ReleaseTicks = BattleTime::FromTenths((*Config)->GetIntegerField(TEXT("releaseTicks")));
    CastTicks = BattleTime::FromTenths((*Config)->GetIntegerField(TEXT("castTicks")));
    if (ReleaseTicks <= 0 || CastTicks <= ReleaseTicks || HPMul < 1 || DefenseMul < 1)
        return false;

    Spells.Reset();
    for (const auto& Value : (*Config)->GetArrayField(TEXT("slots")))
    {
        const auto& Entry = Value->AsObject();
        const auto& Data = Entry->GetObjectField(TEXT("angel"));
        const auto Effect = Data->GetStringField(TEXT("effect"));
        FAngelSpell S;
        S.Slot = Entry->GetIntegerField(TEXT("slot"));
        if (!Entry->TryGetBoolField(TEXT("active"), S.Active))
            return false;
        S.Range = Entry->GetNumberField(TEXT("range"));
        S.Cooldown = BattleTime::FromSeconds(Entry->GetNumberField(TEXT("cooldown")));
        if (S.Resurrection())
        {
            if (Effect != TEXT("resurrect") || Data->GetIntegerField(TEXT("count")) != (S.Slot == FAngelSpell::Revive ? 1 : 0))
                return false;
        }
        else
        {
            S.Duration = BattleTime::FromSeconds(Data->GetNumberField(TEXT("seconds")));
            if (S.Duration <= 0)
                return false;
            if (S.Slot == FAngelSpell::Sword && Advanced && Effect == TEXT("holySword"))
            {
                Lifesteal = Data->GetNumberField(TEXT("lifesteal"));
                UndeadMul = Data->GetNumberField(TEXT("undeadMul"));
                if (Data->GetIntegerField(TEXT("damageType")) != 102 || Lifesteal < 0 || UndeadMul < 1)
                    return false;
            }
            else if (S.Slot == FAngelSpell::Light && Effect == TEXT("holyLight"))
            {
                Heal = Data->GetNumberField(TEXT("heal"));
                Damage = Data->GetNumberField(TEXT("damage"));
                if (Heal <= 0 || Damage <= 0)
                    return false;
            }
            else if (S.Slot != FAngelSpell::Shield || Effect != TEXT("holyShield"))
                return false;
        }
        if (S.Range < 0 || S.Cooldown < 0 ||
            Spells.ContainsByPredicate([&](const FAngelSpell& Other) { return Other.Slot == S.Slot; }))
            return false;
        Spells.Add(S);
    }
    return Spells.Num() == (Advanced ? 5 : 4);
}

int32 FBattle::AngelCooldown(const FSoldier& U, const FAngelSpell& Spell) const
{
    if (!Spell.Resurrection()) return Spell.Cooldown;
    const int32 Discount = BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::RevivalCrown));
    return Discount > 0 ? FMath::Max(BattleTime::Hz, Spell.Cooldown - Discount) : Spell.Cooldown;
}

void FBattle::AngelTargets(const FSoldier& U, const FAngelSpell& Spell, FAIAbility& Out) const
{
    if (Spell.Resurrection())
    {
        const bool Grace = HasSet(U.Side, Equipment::AngelGrace);
        for (const auto& F : Fallen)
            if (F.Side == U.Side && F.ReservedBy < 0 &&
                (Distance(U.Cell, F.Cell) <= Spell.Range || (Grace && Cards[F.Card].Id == 1004)))
                Out.Cells.AddUnique(F.Cell);
        if (HasSet(U.Side, Equipment::SoulFerry))
            for (const auto& T : Army)
                if (T.Side == U.Side && T.HP > 0 && T.Gear.CarryingSoul(Tick) &&
                    T.Gear.Soul.ReservedBy < 0 && Distance(U.Cell, T.Cell) <= Spell.Range)
                    Out.Cells.AddUnique(T.Cell);
        // An explicit unit selector may refer to a living soldier on the target cell.
        for (int32 Cell : Out.Cells)
            for (int32 I : Tiles[Cell].Occupants)
                if (Army[I].HP > 0 && (Army[I].Side == U.Side || !Army[I].Invincible(Tick)))
                    Out.Eligible.Add(I);
        return;
    }
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        const auto& T = Army[I];
        if (T.HP <= 0 || Distance(U.Cell, T.Cell) > Spell.Range)
            continue;
        if (Spell.Slot == FAngelSpell::Sword)
        {
            if (T.Serial == U.Serial && !U.Angel.Sword(Tick))
                Out.Eligible.Add(I);
        }
        else if (!T.Invincible(Tick) && (T.Side == U.Side) == (Spell.Slot == FAngelSpell::Shield))
        {
            Out.Eligible.Add(I);
            if (Spell.Slot == FAngelSpell::Light)
                Out.Cells.AddUnique(T.Cell);
        }
    }
    if (Spell.Slot == FAngelSpell::Light)
    {
        SkillBuildings(U, Out);
        for (int32 Cell : Out.Buildings)
            Out.Cells.AddUnique(Cell);
    }
}

bool FBattle::TryAngelCast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Angel;
    const int32 Stars = U.Stars(Card);
    const bool Directed = Order.Kind == EAIIntent::Cast;
    auto& Cast = U.Angel;
    if (U.Sealed(Tick) || U.Next >= 0 || MovementLocked(U))
        return false;
    for (const auto& S : Rules.Spells)
    {
        if (!Spec.AllowsCast(S.Slot, Stars, Order) || Tick < Cast.ReadyAt[S.Slot])
            continue;
        const int32 Cooldown = AngelCooldown(U, S);
        FAIAbility Options{S.Slot, 0, Cooldown, S.Range, S.Resurrection() || S.Slot == FAngelSpell::Light};
        AngelTargets(U, S, Options);
        const auto& Want = Order.Target;
        int32 Cell = INDEX_NONE, Target = INDEX_NONE;
        if (Options.Cell)
        {
            for (int32 Candidate : Options.Cells)
            {
                if (Directed && Want.Kind != EAITarget::None && Candidate != Want.Cell)
                    continue;
                const int32 D = Distance(U.Cell, Candidate);
                if (Cell < 0 || D < Distance(U.Cell, Cell) || (D == Distance(U.Cell, Cell) && Candidate < Cell))
                    Cell = Candidate;
            }
            if (Cell < 0)
                continue;
        }
        else
        {
            FFixed Lowest = FFixed::FromRaw(FFixed::Limit);
            for (int32 I : Options.Eligible)
            {
                const auto& T = Army[I];
                if (Directed && ((Want.Kind == EAITarget::Unit && T.Serial != Want.Id) ||
                    (Want.Kind == EAITarget::Cell && T.Cell != Want.Cell)))
                    continue;
                const FFixed Ratio = T.HP / MaxHP(T);
                const int32 D = Distance(U.Cell, T.Cell);
                if (Cell < 0 || Ratio < Lowest || (Ratio == Lowest &&
                    (D < Distance(U.Cell, Cell) || (D == Distance(U.Cell, Cell) && T.Serial < Target))))
                {
                    Cell = T.Cell;
                    Target = T.Serial;
                    Lowest = Ratio;
                }
            }
            if (Target < 0)
                continue;
        }
        if (BlockedByContract(U, S.Slot, Cooldown, Cast.ReadyAt[S.Slot])) return false;
        if (S.Resurrection())
        {
            // Reserve the extra priests separately: they never consume the ordinary single-target revival.
            if (HasSet(U.Side, Equipment::AngelGrace))
                for (auto& F : Fallen)
                    if (F.Side == U.Side && F.ReservedBy < 0 && Cards[F.Card].Id == 1004)
                        F.ReservedBy = U.Serial;
            bool Reserved = false;
            const bool Mass = RevisedSkillAreas() && S.Slot == FAngelSpell::Mass && Distance(U.Cell, Cell) <= S.Range;
            const FFixed Radius = Mass ? SkillRadius(TEXT("1036")) : FFixed(0);
            if (HasSet(U.Side, Equipment::SoulFerry))
                for (auto& T : Army)
                    if (T.Side == U.Side && (Mass ? InArea(T, Cell, Radius) : T.Cell == Cell) && T.HP > 0 && T.Gear.CarryingSoul(Tick) &&
                        T.Gear.Soul.ReservedBy < 0)
                    {
                        T.Gear.Soul.ReservedBy = U.Serial;
                        Reserved = true;
                        if (S.Slot == FAngelSpell::Revive) break;
                    }
            if ((!Reserved || S.Slot == FAngelSpell::Mass) && Distance(U.Cell, Cell) <= S.Range)
                for (auto& F : Fallen)
                    if (F.Side == U.Side && (Mass ? CellInCircle(F.Cell, Cell, Radius) : F.Cell == Cell) && F.ReservedBy < 0)
                    {
                        F.ReservedBy = U.Serial;
                        if (S.Slot == FAngelSpell::Revive) break;
                    }
        }
        Cast.Slot = S.Slot;
        Cast.Start = Tick;
        Cast.Cell = U.AimCell = Cell;
        Cast.Target = Target;
        Cast.ReadyAt[S.Slot] = StartCooldown(U, S.Slot, Cooldown);
        U.PlaySkill(S.Slot, Tick);
        return true;
    }
    return false;
}

void FBattle::ReleaseAngelCast(FSoldier& U)
{
    const auto& Cast = U.Angel;
    const auto& Rules = Cards[U.Card].Spec(U.Form).Angel;
    const auto* S = Rules.Spells.FindByPredicate([&](const FAngelSpell& V) { return V.Slot == Cast.Slot; });
    if (!S)
        return;
    if (S->Slot == FAngelSpell::Sword)
        U.Angel.SwordUntil = Tick + S->Duration;
    else if (S->Slot == FAngelSpell::Shield)
    {
        for (auto& T : Army)
            if (T.Serial == Cast.Target && T.Side == U.Side && T.HP > 0 && !T.Invincible(Tick))
            {
                T.ShieldUntil = Tick + S->Duration;
                Heal(T, Passive(U.Side, Equipment::EEffect::WingAegis));
                break;
            }
    }
    else if (S->Slot == FAngelSpell::Light)
    {
        HolyFields.RemoveAll([&](const FHaloField& F) { return F.Cell == Cast.Cell; });
        HolyFields.Add({{U.Serial, U.Side, U.Card, U.Cell, U.Form, AttackKind(U)}, Cast.Cell, Tick, Tick + S->Duration});
    }
    else
        PendingRevives.Add(U.Serial);
}

void FBattle::ReleaseSoulReservations(int32 Serial)
{
    for (auto& T : Army)
        if (T.Gear.Soul.ReservedBy == Serial)
            T.Gear.Soul.ReservedBy = INDEX_NONE;
}

void FBattle::ResolveAngels()
{
    Revivals.RemoveAll([&](const FReviveLight& L) { return Tick >= L.Tick + BattleTime::FromTenths(7); });
    for (auto& U : Army)
    {
        auto& Cast = U.Angel;
        if (!Cast.Slot)
            continue;
        const auto& Rules = Cards[U.Card].Spec(U.Form).Angel;
        const int32 Age = Tick - Cast.Start;
        if (U.HP <= 0 || (Age == Rules.ReleaseTicks && U.Frost.Disabled(Tick)))
        {
            ReleaseSoulReservations(U.Serial);
            for (auto& F : Fallen)
                if (F.ReservedBy == U.Serial)
                    F.ReservedBy = INDEX_NONE;
        }
        else if (Age == Rules.ReleaseTicks)
            ReleaseAngelCast(U);
        if (Age >= Rules.CastTicks)
            Cast.Slot = U.SkillSlot = 0;
    }
}

void FBattle::OnRevived(FSoldier& U)
{
    U.AI.Revived = true;
    if (LegacyEquipment()) return;
    const int32 Duration = BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::FeatherRobe));
    if (Duration > 0)
        U.ShieldUntil = FMath::Max(U.ShieldUntil, Tick + Duration);
}

void FBattle::ReviveAllies(int32 Serial)
{
    // Place may reallocate Army. Only stable IDs and value copies cross this point.
    auto Restore = [&](const FFallenUnit& F, int32 At)
    {
        Place(F.Side, At, F.Card, F.Home, F.Form, F.HandStars);
        auto& Soldier = Army.Last();
        Soldier.PossessedAt = F.PossessedAt;
        Soldier.HP = MaxHP(Soldier);
        OnRevived(Soldier);
        const bool Granted = LegacyEquipment()
            ? FUnitGear::Grant(Soldier.Gear.Feather, Passive(F.Side, Equipment::EEffect::FeatherRobe), Tick, Tick + 3 * BattleTime::Hz)
            : FUnitGear::Grant(Soldier.Gear.Feather, Passive(F.Side, Equipment::EEffect::DawnBell), Tick,
                               Tick + BattleTime::FromSeconds(Passive(F.Side, Equipment::EEffect::DawnBell, 1)));
        if (Granted)
            Soldier.WardEffectAt = Tick;
        if (!Revivals.ContainsByPredicate([&](const FReviveLight& L) { return L.Cell == At && L.Tick == Tick && L.Side == F.Side; }))
            Revivals.Add({At, Tick, F.Side});
        Soldier.RevealHealth(Tick);
    };
    // Exchange in the carrier's current cell, even if it is full. No death, new corpse or extra unit.
    TArray<FFallenUnit, TInlineAllocator<5>> Souls;
    for (auto& T : Army)
        if (T.Gear.Soul.ReservedBy == Serial)
        {
            auto& Body = T.Gear.Soul;
            Body.ReservedBy = INDEX_NONE;
            if (!T.Gear.CarryingSoul(Tick) || T.Side != Body.Side || T.HP <= 0 ||
                !Tiles[T.Cell].CanStand(T.Side, Cards[Body.Card].Flying, -1)) continue;
            BreakLink(T);
            Body.Cell = T.Cell;
            Souls.Add(Body);
            T.HP = 0;
        }
    if (!Souls.IsEmpty())
    {
        Army.RemoveAll([](const FSoldier& T) { return T.HP <= 0; });
        IndexArmy();
        for (const auto& Body : Souls) Restore(Body, Body.Cell);
    }
    auto Landing = [&](const FFallenUnit& F) -> int32
    {
        if (F.Home >= 0)
        {
            int32 Alive = 0;
            for (const auto& T : Army)
                Alive += T.Home == F.Home && T.HP > 0;
            if (Alive >= Cards[F.Card].Cap)
                return INDEX_NONE;
        }
        return RaiseCell(F.Side, F);
    };
    int32 Side = INDEX_NONE, Origin = INDEX_NONE;
    Fallen.RemoveAll([&](FFallenUnit& F)
    {
        if (F.ReservedBy != Serial) return false;
        F.ReservedBy = INDEX_NONE;
        const int32 At = Landing(F);
        if (At < 0)
            return false;
        Restore(F, At);
        Side = F.Side;
        Origin = F.Cell;
        return true;
    });
    if (!HasSet(Side, Equipment::DawnHymn)) return;
    // Only a successful ordinary release opens two other cells. Recheck camp capacity after each arrival.
    int32 Previous = INDEX_NONE;
    for (int32 Extra = 0; Extra < 2; ++Extra)
    {
        int32 Best = INDEX_NONE, BestDistance = MAX_int32, At = INDEX_NONE;
        for (int32 I = 0; I < Fallen.Num(); ++I)
        {
            const auto& F = Fallen[I];
            if (F.Side != Side || F.ReservedBy >= 0 || F.Cell == Origin || F.Cell == Previous) continue;
            const int32 D = Distance(F.Cell, Castle[Side]);
            if (Best >= 0)
            {
                const auto& Other = Fallen[Best];
                if (D > BestDistance || (D == BestDistance && F.Cell > Other.Cell)) continue;
                if (F.Cell == Other.Cell && (F.FallenAt < Other.FallenAt ||
                    (F.FallenAt == Other.FallenAt && F.Serial >= Other.Serial))) continue;
            }
            const int32 Cell = Landing(F);
            if (Cell < 0) continue;
            Best = I;
            BestDistance = D;
            At = Cell;
        }
        if (Best < 0) break;
        Previous = Fallen[Best].Cell;
        Restore(Fallen[Best], At);
        Fallen.RemoveAt(Best, 1, EAllowShrinking::No);
    }
}

void FBattle::TickHolyFields()
{
    // One pulse per full second, including the final second. A new cast replaces the old field.
    for (const auto& Field : HolyFields)
    {
        if (Tick <= Field.Start || (Tick - Field.Start) % BattleTime::Hz != 0)
            continue;
        const auto& Owner = Field.Owner;
        const auto& Rules = Cards[Owner.Card].Spec(Owner.Form).Angel;
        const EDamageKind Resolved = Owner.Kind != EDamageKind::Untyped ? Owner.Kind : Cards[Owner.Card].Spec(Owner.Form).AttackType;
        const EDamageKind Kind = TypedSkillDamage() ? Resolved : EDamageKind::NonPhysical;
        const FFixed DefenseScale = TypedSkillDamage() ? DefenseScaleFor(Kind) : FFixed(0);
        StrikeSkillBuilding(Owner, FAngelSpell::Light, Field.Cell, Rules.Damage, Kind, EMageHit::HolyLight);
        for (int32 I : SkillTargets(Field.Cell, TEXT("3043")))
        {
            auto& T = Army[I];
            if (T.HP <= 0)
                continue;
            if (T.Side == Owner.Side)
                Heal(T, Rules.Heal + Passive(Owner.Side, Equipment::EEffect::GraceHarp));
            else if (Race(T) == 2)
                Strike(I, Rules.Damage, DefenseScale, nullptr, false, Owner.Cell, false, &Owner, EMageHit::HolyLight, Kind);
        }
    }
    HolyFields.RemoveAll([&](const FHaloField& F) { return Tick >= F.End; });
}
}
