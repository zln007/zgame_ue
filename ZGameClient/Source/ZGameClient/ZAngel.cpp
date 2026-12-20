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

void FBattle::AngelTargets(const FSoldier& U, const FAngelSpell& Spell, FAIAbility& Out) const
{
    if (Spell.Resurrection())
    {
        for (const auto& F : Fallen)
            if (F.Side == U.Side && F.ReservedBy < 0 && Distance(U.Cell, F.Cell) <= Spell.Range)
                Out.Cells.AddUnique(F.Cell);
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
        FAIAbility Options{S.Slot, 0, S.Cooldown, S.Range, S.Resurrection() || S.Slot == FAngelSpell::Light};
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
            if (S.Resurrection())
                for (auto& F : Fallen)
                    if (F.Side == U.Side && F.Cell == Cell && F.ReservedBy < 0)
                    {
                        F.ReservedBy = U.Serial;
                        if (S.Slot == FAngelSpell::Revive)
                            break;
                    }
        }
        else
        {
            float Lowest = MAX_flt;
            for (int32 I : Options.Eligible)
            {
                const auto& T = Army[I];
                if (Directed && ((Want.Kind == EAITarget::Unit && T.Serial != Want.Id) ||
                    (Want.Kind == EAITarget::Cell && T.Cell != Want.Cell)))
                    continue;
                const float Ratio = T.HP / MaxHP(T);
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
        Cast.Slot = S.Slot;
        Cast.Start = Tick;
        Cast.Cell = U.AimCell = Cell;
        Cast.Target = Target;
        Cast.ReadyAt[S.Slot] = StartCooldown(U, S.Slot, S.Cooldown);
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
                break;
            }
    }
    else if (S->Slot == FAngelSpell::Light)
    {
        HolyFields.RemoveAll([&](const FHaloField& F) { return F.Cell == Cast.Cell; });
        HolyFields.Add({{U.Serial, U.Side, U.Card, U.Cell, U.Form}, Cast.Cell, Tick, Tick + S->Duration});
    }
    else
        PendingRevives.Add(U.Serial);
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
        if (U.HP <= 0 || (Age == Rules.ReleaseTicks && U.Frost.Frozen(Tick)))
        {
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

void FBattle::ReviveAllies(int32 Serial)
{
    // Place may reallocate Army. Only stable IDs and value copies cross this point.
    Fallen.RemoveAll([&](FFallenUnit& F)
    {
        if (F.ReservedBy != Serial)
            return false;
        F.ReservedBy = INDEX_NONE;
        if (F.Home >= 0)
        {
            int32 Alive = 0;
            for (const auto& T : Army)
                Alive += T.Home == F.Home && T.HP > 0;
            if (Alive >= Cards[F.Card].Cap)
                return false;
        }
        const int32 At = RaiseCell(F.Side, F);
        if (At < 0)
            return false;
        Place(F.Side, At, F.Card, F.Home, F.Form, F.HandStars);
        auto& NewUnit = Army.Last();
        NewUnit.PossessedAt = F.PossessedAt;
        NewUnit.HP = MaxHP(NewUnit);
        NewUnit.AI.Revived = true;
        if (!Revivals.ContainsByPredicate([&](const FReviveLight& L) { return L.Cell == At && L.Tick == Tick && L.Side == F.Side; }))
            Revivals.Add({At, Tick, F.Side});
        NewUnit.RevealHealth(Tick);
        return true;
    });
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
        StrikeSkillBuilding(Owner, FAngelSpell::Light, Field.Cell, Rules.Damage, EDamageKind::NonPhysical, EMageHit::HolyLight);
        for (int32 I : Tiles[Field.Cell].Occupants)
        {
            auto& T = Army[I];
            if (T.HP <= 0)
                continue;
            if (T.Side == Owner.Side)
                Heal(T, Rules.Heal);
            else if (Race(T) == 2)
                Strike(I, Rules.Damage, 0, nullptr, false, Owner.Cell, false, &Owner, EMageHit::HolyLight);
        }
    }
    HolyFields.RemoveAll([&](const FHaloField& F) { return Tick >= F.End; });
}
}
