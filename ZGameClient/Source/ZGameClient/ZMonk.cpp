#include "ZBattle.h"

namespace ZGame
{
namespace
{
using Spell = FMonkSpell;

bool CanPurify(const FSoldier& T, int32 Tick)
{
    return T.Frost.Disabled(Tick) || T.Frost.Chilled(Tick) || T.Poison.Active(Tick) || T.Burn.Active(Tick) ||
           !T.SpellBurns.IsEmpty() || T.Infection.Active(Tick) || T.Sealed(Tick) || T.Gear.Contract(Tick) || T.Fear.Active(Tick) || T.Bats.Active(Tick);
}

// Built-in AI rule 1012 considers active skills first. Automatic traits run when it finds no cast.
int32 Priority(const FMonkSpell& S)
{
    return (S.Active ? 0 : 10) + (S.Slot == Spell::Heal ? 0 : S.Slot == Spell::Smite ? 1 : 2);
}
}

bool FMonkRules::Load(const FRow& Row, bool Advanced)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("monk"), Config))
        return false;
    const auto& Passives = (*Config)->GetObjectField(TEXT("passives"));
    HPMul = Passives->GetNumberField(TEXT("hpMul"));
    DefenseMul = Passives->GetNumberField(TEXT("defenseMul"));
    ReleaseTicks = BattleTime::FromTenths((*Config)->GetIntegerField(TEXT("releaseTicks")));
    CastTicks = BattleTime::FromTenths((*Config)->GetIntegerField(TEXT("castTicks")));
    if (ReleaseTicks <= 0 || ReleaseTicks >= CastTicks || HPMul < 1 || DefenseMul < 1)
        return false;
    Spells.Reset();
    for (const auto& Value : (*Config)->GetArrayField(TEXT("slots")))
    {
        const auto& Entry = Value->AsObject();
        const auto& Data = Entry->GetObjectField(TEXT("monk"));
        const auto Effect = Data->GetStringField(TEXT("effect"));
        FMonkSpell S;
        S.Slot = Entry->GetIntegerField(TEXT("slot"));
        if (!Entry->TryGetBoolField(TEXT("active"), S.Active))
            return false;
        S.Range = Entry->GetNumberField(TEXT("range"));
        S.Cooldown = BattleTime::FromSeconds(Entry->GetNumberField(TEXT("cooldown")));
        if (S.Slot == Spell::Heal && Effect == TEXT("heal"))
        {
            S.Amount = Data->GetNumberField(TEXT("amount"));
            S.Count = Data->GetIntegerField(TEXT("count"));
            S.Self = Data->GetBoolField(TEXT("self"));
            S.Cleanse = Data->GetBoolField(TEXT("cleanse"));
        }
        else if (S.Slot == Spell::Ward && Effect == TEXT("ward"))
        {
            S.Amount = Data->GetNumberField(TEXT("amount"));
            S.Duration = BattleTime::FromSeconds(Data->GetNumberField(TEXT("seconds")));
            if (S.Duration <= 0)
                return false;
        }
        else if (!Advanced || S.Slot != Spell::Smite || Effect != TEXT("smite"))
            return false;
        if (S.Cooldown < 0 || S.Range < 0 || S.Count < 1 || (S.Slot != Spell::Smite && S.Amount <= 0) ||
            Spells.ContainsByPredicate([&](const FMonkSpell& Other) { return Other.Slot == S.Slot; }))
            return false;
        Spells.Add(S);
    }
    Spells.Sort([](const FMonkSpell& A, const FMonkSpell& B) { return Priority(A) < Priority(B); });
    // The shared compiler omits heal/ward when the table turns those AI-only slots off.
    return !Advanced || Spells.ContainsByPredicate([](const FMonkSpell& S) { return S.Slot == Spell::Smite; });
}

bool FBattle::MonkTarget(const FSoldier& U, const FSoldier& T, const FMonkSpell& S, bool CheckRange) const
{
    if (T.HP <= 0 || T.OnTower() || (CheckRange && (RTS() ? Reach(U,T) : FFixed(Distance(U.Cell, T.Cell))) > S.Range))
        return false;
    const auto& Card = Cards[T.Card];
    if (S.Slot == Spell::Smite)
        return T.Side != U.Side && !T.Invincible(Tick) && Race(T) == 2 && (Card.Rank == 1 || Card.Rank == 2);
    if (T.Side != U.Side)
        return false;
    if (S.Slot == Spell::Ward)
        return !T.Ward.Active(Tick);
    const bool Purify = S.Cleanse && U.Stars(Cards[U.Card]) >= 3;
    return (S.Self || U.Serial != T.Serial) &&
           ((T.HP < MaxHP(T) && !T.BlocksHeal(Tick)) || (Purify && CanPurify(T, Tick)));
}

bool FBattle::TryMonkCast(FSoldier& U, const FAIOrder& Order)
{
    auto& Cast = U.Monk;
    const auto& Card = Cards[U.Card];
    const auto& Spec = Card.Spec(U.Form);
    const auto& Rules = Spec.Monk;
    if (Cast.Slot)
    {
        if (Tick < Cast.Start + Rules.CastTicks)
            return true;
        if (U.SkillSlot == Cast.Slot)
            U.SkillSlot = 0;
        Cast.Slot = 0;
        U.Recovery = 0;
        Cast.Targets.Reset();
    }
    if (U.Sealed(Tick) || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U))
        return false;
    const int32 Stars = U.Stars(Card);
    for (const auto& S : Rules.Spells)
    {
        const bool Directed = Order.Kind == EAIIntent::Cast;
        if (!Spec.AllowsCast(S.Slot, Stars, Order) || Tick < Cast.Ready(S.Slot))
            continue;

        // Track only the best N targets. Most spells have a single target even in a crowded fight.
        TArray<const FSoldier*, TInlineAllocator<2>> Chosen;
        auto Better = [&](const FSoldier& A, const FSoldier& B)
        {
            if (Directed && Order.Target.Kind != EAITarget::None)
            {
                auto ChosenByRule = [&](const FSoldier& V)
                {
                    return Order.Target.Kind == EAITarget::Cell ? InArea(V,Order.Target.Cell) : V.Serial == Order.Target.Id;
                };
                if (ChosenByRule(A) != ChosenByRule(B))
                    return ChosenByRule(A);
            }
            if (S.Slot == Spell::Ward && (&A == &U || &B == &U))
                return &B == &U;
            if (S.Slot != Spell::Smite)
            {
                const FFixed HA = A.HP / MaxHP(A);
                const FFixed HB = B.HP / MaxHP(B);
                if (HA != HB)
                    return HA < HB;
            }
            const int32 DA = Distance(U.Cell, A.Cell), DB = Distance(U.Cell, B.Cell);
            return DA != DB ? DA < DB : A.Serial < B.Serial;
        };
        for (const auto& T : Army)
        {
            if (!MonkTarget(U, T, S))
                continue;
            int32 I = 0;
            while (I < Chosen.Num() && !Better(T, *Chosen[I]))
                ++I;
            if (I < S.Count)
            {
                if (Chosen.Num() == S.Count)
                    Chosen.Pop(EAllowShrinking::No);
                Chosen.Insert(&T, I);
            }
        }
        if (Chosen.IsEmpty())
            continue;
        if (BlockedByContract(U, S.Slot, S.Cooldown, Cast.Ready(S.Slot))) return false;
        // A freeze can defer AI readiness on the release boundary. Clearing the
        // committed cast above releases any remaining lock before the next move.
        U.Recovery = Rules.CastTicks;
        Cast.Start = Tick;
        Cast.Slot = S.Slot;
        Cast.Ready(S.Slot) = StartCooldown(U, S.Slot, S.Cooldown);
        for (const auto* T : Chosen)
            Cast.Targets.Add(S.Slot == Spell::Smite ? T->Cell : T->Serial);
        U.AimCell = Chosen[0]->Cell;
        U.PlaySkill(S.Slot, Tick);
        return true;
    }
    return false;
}

void FBattle::Heal(FSoldier& T, FFixed Amount, bool ShowEffect, bool PlaySound)
{
    // A guard mirrors the platform's HP. Soldier healing cannot repair a building.
    if (T.OnTower()) return;
    const FFixed HealMul = 1 - GhostDomainDebuff(T).HealReduceFraction;
    if (HealMul <= 0)
        return;
    Amount *= HealMul;
    const FFixed Gain = FMath::Min(MaxHP(T) - T.HP, Amount);
    if (T.HP <= 0 || Gain <= 0 || T.BlocksHeal(Tick))
        return;
    T.HP += Gain;
    if (T.HealedAt != Tick)
        T.Healed = 0;
    T.Healed += Gain;
    T.HealedAt = Tick;
    if (ShowEffect)
    {
        T.HealEffectAt = Tick;
        if (PlaySound)
            T.HealAudioAt = Tick;
    }
    T.RevealHealth(Tick);
}

void FBattle::ReleaseMonkCast(FSoldier& U)
{
    const auto& Cast = U.Monk;
    const auto& Card = Cards[U.Card];
    const auto* S = Card.Spec(U.Form).Monk.Spells.FindByPredicate(
        [&](const FMonkSpell& Def) { return Def.Slot == Cast.Slot; });
    if (!S)
        return;
    const FFixed Treatment = S->Amount + Passive(U.Side, Equipment::EEffect::PrayerCup);
    bool Treated = false;
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& T = Army[I];
        // Cast range limits the chosen centre, not secondary victims beyond it.
        const bool Area = RevisedSkillAreas() && Cast.Slot == Spell::Smite;
        const bool Selected = Area ? Cast.Targets.ContainsByPredicate([&](int32 Cell)
            { return InArea(T, Cell, SkillRadius(TEXT("1048"))); }) :
            Cast.Targets.Contains(Cast.Slot == Spell::Smite ? T.Cell : T.Serial);
        if (!Selected || !MonkTarget(U, T, *S, !Area))
            continue;
        if (Cast.Slot == Spell::Smite)
        {
            // Re-scan the selected area at release. Execution bypasses the ward and defense.
            Strike(I, T.HP, 0, &U, false, INDEX_NONE, true);
        }
        else if (Cast.Slot == Spell::Ward)
        {
            T.Ward = {S->Amount, S->Amount, Tick + S->Duration};
            T.WardEffectAt = Tick;
        }
        else
        {
            Heal(T, Treatment);
            Treated = true;
            if (S->Cleanse && U.Stars(Card) >= 3 && CanPurify(T, Tick))
            {
                T.SpellBurns.Reset();
                T.Poison = T.Burn = {};
                T.Infection = {}; // Buff 105 is removable. Disease (107) is not.
                T.Bats = {};
                T.ClearSeal();
                T.Fear = {};
                T.Frost.ChillUntil = INDEX_NONE;
                T.Frost.StunUntil = 0;
                // Preserve paused motion time. Staying on hazardous terrain starts a fresh stay next step.
                if (T.Frost.Frozen(Tick))
                {
                    T.Frost.Until = Tick;
                    T.Frost.Entered = T.Frost.NextFreeze = INDEX_NONE;
                }
            }
        }
    }
    // Echo the spell amount once, not the effective HP gained (the primary target may only lack 1 HP).
    // Holy cleansing stays on the original patient. Heal also enforces curse and garrison restrictions.
    if (Treated && HasSet(U.Side, Equipment::AngelGrace))
        for (auto& T : Army)
            if (T.Side == U.Side && Cards[T.Card].Id == 1008 && !Cast.Targets.Contains(T.Serial))
                Heal(T, Treatment);
}
}
