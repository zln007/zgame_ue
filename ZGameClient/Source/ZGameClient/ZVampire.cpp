#include "ZBattle.h"

namespace ZGame
{
bool FVampireRules::Load(const FRow& Row, bool Advanced)
{
    const FRow* Data = nullptr;
    if (!Row->TryGetObjectField(TEXT("vampire"), Data))
        return false;
    const auto& R = **Data;
    Drain = R.GetNumberField(TEXT("lifesteal"));
    Aura = R.GetNumberField(TEXT("lifestealAura"));
    AuraSlot = R.GetIntegerField(TEXT("auraSlot"));
    Slot = R.GetIntegerField(TEXT("slot"));
    Range = R.GetIntegerField(TEXT("range"));
    DamageMul = R.GetNumberField(TEXT("knowledgeMul"));
    SwarmHeal = R.GetNumberField(TEXT("healPercent")) / 100;
    Duration = BattleTime::FromSeconds(R.GetNumberField(TEXT("duration")));
    Cooldown = BattleTime::FromSeconds(R.GetNumberField(TEXT("cooldown")));
    CastTicks = BattleTime::FromTenths(R.GetIntegerField(TEXT("castTenths")));
    const FRow* Immortal = nullptr;
    if (R.TryGetObjectField(TEXT("immortal"), Immortal) != Advanced)
        return false;
    if (Advanced)
    {
        Revive = (*Immortal)->GetNumberField(TEXT("healMaxHpPercent")) / 100;
        ReviveCooldown = BattleTime::FromSeconds((*Immortal)->GetNumberField(TEXT("cooldown")));
        if (Revive <= 0 || Revive > 1 || ReviveCooldown <= 0)
            return false;
    }
    return Drain > 0 && Aura > 0 && AuraSlot == 3 && Slot == 4 && Range > 0 &&
           Duration > 0 && Cooldown > 0 && DamageMul > 0 && SwarmHeal > 0 && CastTicks > 0;
}

float FBattle::BloodAura(const FSoldier& U) const
{
    float Rate = 0;
    for (int32 Index : Tiles[U.Cell].Occupants)
    {
        const auto& Source = Army[Index];
        if (Source.Side != U.Side || Source.HP <= 0)
            continue;
        const auto& Card = Cards[Source.Card];
        const auto& Rules = Card.Spec(Source.Form).Vampire;
        if (Rules.AuraSlot && Card.BattleStars(Source.RosterSide(), Source.Form) >= Rules.AuraSlot)
            Rate = FMath::Max(Rate, Rules.Aura);
    }
    return Rate;
}

bool FBattle::TrySwarm(FSoldier& U)
{
    const auto& Card = Cards[U.Card];
    const auto& Body = Card.Spec(U.Form);
    const auto& Rules = Body.Vampire;
    if (U.SwarmReady > Tick || U.Sealed(Tick) || MovementLocked(U) || (U.Next >= 0 && !U.HoldEdge) ||
        Card.BattleStars(U.RosterSide(), U.Form) < Rules.Slot)
        return false;
    int32 Cell = INDEX_NONE, Best = Rules.Range + 1;
    for (const auto& T : Army)
    {
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(Tick))
            continue;
        const int32 D = Distance(U.Cell, T.Cell);
        if (D < Best || (D == Best && T.Cell < Cell))
        {
            Best = D;
            Cell = T.Cell;
        }
    }
    if (Cell < 0)
        return false;
    U.AimCell = Cell;
    U.PlaySkill(Rules.Slot, Tick);
    U.CastingUntil = Tick + Rules.CastTicks;
    U.SwarmReady = Tick + Rules.Cooldown;
    for (int32 I : Tiles[Cell].Occupants)
    {
        auto& T = Army[I];
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(Tick))
            continue;
        auto& B = T.Bats;
        if (!B.Active(Tick))
            B.Start = B.Next = Tick;
        B.Until = Tick + Rules.Duration;
        B.Owner = {U.Serial, U.Side, U.Card, U.Cell, U.Form};
        B.Damage = Body.Knowledge * Rules.DamageMul;
    }
    return true;
}

void FBattle::ResolveSwarms()
{
    // One bite on application, then once per second before expiry. A refresh keeps the beat.
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& B = Army[I].Bats;
        if (B.Start < 0)
            continue;
        if (!B.Active(Tick))
        {
            B = {};
            continue;
        }
        if (Tick < B.Next || Army[I].HP <= 0)
            continue;
        B.Next += BattleTime::Hz;
        const auto Owner = B.Owner; // A lethal bite can clear the target's status during Strike.
        const float Amount = Strike(I, B.Damage, 0, nullptr, false, INDEX_NONE, false, &Owner,
                                    EMageHit::BatSwarm, EDamageKind::Untyped);
        if (auto* Source = Army.FindByPredicate([&](const FSoldier& S) { return S.Serial == Owner.Serial; }))
            Heal(*Source, Amount * Cards[Owner.Card].Spec(Owner.Form).Vampire.SwarmHeal, false);
    }
}

bool FBattle::TryImmortal(FSoldier& U, int32 ContactMs)
{
    const auto& Rules = Cards[U.Card].Spec(U.Form).Vampire;
    if (Rules.Revive <= 0 || Tick < U.ReviveReady)
        return false;
    U.ReviveReady = Tick + Rules.ReviveCooldown;
    U.RevivedMs = ContactMs;
    U.HP = FMath::Max(1.f, MaxHP(U) * Rules.Revive);
    U.Bats = {};
    U.Ward = {};
    U.Infection = {};
    U.Frost = {};
    U.Poison = U.Burn = {};
    U.SpellBurns.Reset();
    U.DiseaseUntil = INDEX_NONE;
    U.DiseaseMul = 1;
    U.ShieldUntil = U.SealUntil = U.CastingUntil = U.SkillSlot = U.Recovery = 0;
    U.AttackAge = 10;
    U.AI = {};
    U.AI.Revived = true;
    U.RevealHealth(Tick);
    SyncTerrain(U);
    return true;
}
}
