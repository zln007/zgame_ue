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
    InfectFraction = FFixed(Z->GetNumberField(TEXT("infectMaxHpPercent"))) / 100;
    AttackMul = 1 - FFixed(Z->GetNumberField(TEXT("attackDownPercent"))) / 100;
    const FRow* Regen = nullptr;
    if (!Z->TryGetObjectField(TEXT("regen"), Regen))
        return false;
    RegenFlat = (*Regen)->GetNumberField(TEXT("flat"));
    RegenFraction = FFixed((*Regen)->GetNumberField(TEXT("maxHpPercent"))) / 100;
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

int32 FBattle::ZombieStars(int32 Side, int32 Card) const
{
    int32 Best = 0;
    for (const auto& Item : Hands[Side].Slots)
        if (Item.Token > 0 && Item.IsTroop() && Item.Card == Card)
            Best = FMath::Max(Best, FMath::Min(4, Item.Level));
    return Best;
}

FString FBattle::CastDeathBook(int32 Side, int32 Cell)
{
    if (!Tiles.IsValidIndex(Cell)) return TEXT("请选择目标格");
    // Use the same 105, cleanse, immunity, death and conversion path as a zombie attack.
    FSoldier Source;
    Source.Card = Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (Source.Card == INDEX_NONE) return TEXT("未找到丧尸配置");
    Source.Serial = INDEX_NONE;
    Source.Form = EUnitForm::Base;
    Source.Cell = Cell;
    Source.Side = Side;
    const int32 Duration = BattleTime::FromSeconds(ActiveParam(Side, Equipment::EEffect::DeathBook, 1));
    const FFixed Damage = ActiveParam(Side, Equipment::EEffect::DeathBook, 0);
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& Target = Army[I];
        if (Target.Side == Side || Target.HP <= 0 || Target.Invincible(Tick) || Distance(Cell, Target.Cell) > 1)
            continue;
        Infect(Source, Target, Tick, Duration);
        Strike(I, Damage, 0, nullptr, false, INDEX_NONE, false, nullptr, EMageHit::None, EDamageKind::Untyped);
    }
    ResolveBlasts();
    return {};
}

void FBattle::ZombieHit(const FSoldier& Source, FSoldier& Target)
{
    const auto& Card = Cards[Source.Card];
    const auto& Rules = Card.Spec(Source.Form).Zombie;
    Infect(Source, Target, Tick, Rules.InfectTicks);
    if (Source.Stars(Card) >= Rules.DiseaseSlot)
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
            for (int32 I : SkillTargets(Cell, TEXT("1039")))
            {
                auto& Target = Army[I];
                if (Target.Side == Source.Side || Target.HP <= 0 || Target.Invincible(Tick))
                    continue;
                Infect(Source, Target, Tick, Linger);
                Target.Infection.AuraAt = Tick;
            }
        };
        if (RevisedSkillAreas()) Visit(Source.Cell);
        else VisitSkillCells(Source.Cell, int32(SkillRadius(TEXT("1039"))), Visit);
    }
}

void FBattle::TickZombieEffects(FSoldier& U)
{
    auto& Dot = U.Infection;
    if (Dot.Active(Tick) && Tick >= Dot.NextHit)
    {
        Dot.NextHit += BattleTime::Hz;
        const auto& Owner = Dot.Owner;
        const FFixed Damage = Cards[Owner.Card].Spec(Owner.Form).Zombie.Damage(MaxHP(U));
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
        const FFixed Gain = Rules.Regeneration(U.Stars(Card), MaxHP(U));
        if (Gain > 0)
            Heal(U, Gain, false);
    }
}

int32 FBattle::ConversionCell(const FSoldier& U) const
{
    // Zombie Party follows the infection owner even if another source dealt the killing blow.
    const int32 Side = U.Infection.Owner.Side;
    if (!HandMode || !U.Infection.Active(Tick) || Side != 1 - U.Side) return INDEX_NONE;
    if (!HasSet(Side, Equipment::ZombieParty)) return INDEX_NONE;
    // Transformation consumes the body in place even at capacity. Water and buildings need a neighbor.
    auto Standable = [&](int32 I) { return Tiles[I].Site == ESite::Empty && Tiles[I].Terrain != 102; };
    if (Standable(U.Cell))
        return U.Cell;
    const int32* Landing = Tiles[U.Cell].Adjacent.FindByPredicate(Standable);
    return Landing ? *Landing : INDEX_NONE;
}
}
