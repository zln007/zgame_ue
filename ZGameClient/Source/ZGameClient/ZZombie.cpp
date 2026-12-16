#include "ZBattle.h"

namespace ZGame
{
bool FZombieRules::Load(const FRow& Row, bool Advanced)
{
    const FRow* Config = nullptr;
    if (!Row->TryGetObjectField(TEXT("zombie"), Config))
        return false;
    const auto& Z = *Config;
    const auto Ticks = [&](const TCHAR* Key)
    {
        return BattleTime::FromSeconds(Z->GetNumberField(Key));
    };
    InfectTicks = Ticks(TEXT("infectSeconds"));
    DiseaseTicks = Ticks(TEXT("diseaseSeconds"));
    AuraTicks = Advanced ? Ticks(TEXT("plagueLingerSeconds")) : 0;
    DiseaseSlot = Z->GetIntegerField(TEXT("diseaseSlot"));
    RegenSlot = Z->GetIntegerField(TEXT("regenSlot"));
    InfectFlat = Z->GetNumberField(TEXT("infectFlat"));
    InfectFraction = Z->GetNumberField(TEXT("infectMaxHpPercent")) / 100.;
    AttackMul = 1. - Z->GetNumberField(TEXT("attackDownPercent")) / 100.;
    const FRow* Regen = nullptr;
    if (!Z->TryGetObjectField(TEXT("regen"), Regen))
        return false;
    RegenFlat = (*Regen)->GetNumberField(TEXT("flat"));
    RegenFraction = (*Regen)->GetNumberField(TEXT("maxHpPercent")) / 100.;
    return InfectTicks > 0 && DiseaseTicks > 0 && (!Advanced || AuraTicks > 0) &&
           DiseaseSlot >= 1 && DiseaseSlot <= 4 && RegenSlot >= 1 && RegenSlot <= 4 &&
           InfectFlat >= 0 && InfectFraction >= 0 && InfectFraction <= 1 && AttackMul >= 0 && AttackMul <= 1 &&
           RegenFlat >= 0 && RegenFraction >= 0 && RegenFraction <= 1;
}

namespace
{
void Infect(const FSoldier& Source, FSoldier& Target, int32 Tick, int32 Duration)
{
    auto& Dot = Target.Infection;
    if (!Dot.Active(Tick))
    {
        Dot.Start = Tick;
        Dot.NextHit = Tick + BattleTime::Hz;
    }
    // Both 1021 and 1039 refresh the same 105. Keep the damage clock and the visual phase.
    Dot.Until = FMath::Max(Dot.Until, Tick + Duration);
    Dot.Owner = {Source.Serial, Source.Side, Source.Card, Source.Cell, Source.Form};
}
}

void FBattle::ZombieHit(const FSoldier& Source, FSoldier& Target)
{
    const auto& Card = Cards[Source.Card];
    const auto& Rules = Card.Spec(Source.Form).Zombie;
    Infect(Source, Target, Tick, Rules.InfectTicks);
    if (Card.BattleStars(Source.RosterSide(), Source.Form) >= Rules.DiseaseSlot)
    {
        Target.DiseaseUntil = Tick + Rules.DiseaseTicks;
        Target.DiseaseMul = Rules.AttackMul;
    }
}

void FBattle::ApplyPlagueAuras()
{
    for (const auto& Source : Army)
    {
        const int32 Linger = Cards[Source.Card].Spec(Source.Form).Zombie.AuraTicks;
        if (!Linger || Source.HP <= 0)
            continue;
        auto Visit = [&](int32 Cell)
        {
            for (int32 I : Tiles[Cell].Occupants)
            {
                auto& Target = Army[I];
                if (Target.Side == Source.Side || Target.HP <= 0 || Target.Invincible(Tick))
                    continue;
                Infect(Source, Target, Tick, Linger);
                Target.Infection.AuraAt = Tick;
            }
        };
        Visit(Source.Cell);
        for (int32 N : Tiles[Source.Cell].Adjacent)
            Visit(N);
    }
}

void FBattle::TickZombieEffects(FSoldier& U)
{
    auto& Dot = U.Infection;
    if (Dot.Active(Tick) && Tick >= Dot.NextHit)
    {
        Dot.NextHit += BattleTime::Hz;
        const auto& Owner = Dot.Owner;
        const float Damage = Cards[Owner.Card].Spec(Owner.Form).Zombie.Damage(MaxHP(U));
        // A detached source credits its original side even after death. The pulse cannot proc another hit.
        Strike(int32(&U - Army.GetData()), Damage, 0, nullptr, false, INDEX_NONE, false, &Owner, EMageHit::Infection,
               EDamageKind::Untyped);
        if (U.HP <= 0)
            return;
    }
    if (Dot.Start >= 0 && Tick >= Dot.Until)
        Dot = {};

    const int32 Age = Tick - U.AI.Born;
    if (Age > 0 && Age % BattleTime::Hz == 0)
    {
        const auto& Card = Cards[U.Card];
        const auto& Rules = Card.Spec(U.Form).Zombie;
        const float Gain = Rules.Regeneration(Card.BattleStars(U.RosterSide(), U.Form), MaxHP(U));
        if (Gain > 0)
            Heal(U, Gain, false);
    }
}

int32 FBattle::ConversionCell(const FSoldier& U) const
{
    const int32 Race = Cards[U.Card].RaceId;
    if (!U.Infection.Active(Tick) || Race == 2 || Race == 4)
        return INDEX_NONE;
    // Transformation consumes the body in place even at capacity. Water and buildings need a neighbor.
    auto Standable = [&](int32 I) { return Tiles[I].Site == ESite::Empty && Tiles[I].Terrain != 102; };
    if (Standable(U.Cell))
        return U.Cell;
    const int32* Landing = Tiles[U.Cell].Adjacent.FindByPredicate(Standable);
    return Landing ? *Landing : INDEX_NONE;
}
}
