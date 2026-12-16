#include "ZBattle.h"

namespace ZGame
{
bool FFireballRules::Load(const FRow& Stats, const FRow& Art)
{
    const FRow* Mage = nullptr;
    if (!Art || !Stats->TryGetObjectField(TEXT("mage"), Mage))
        return false;
    ReleaseTicks = (*Mage)->GetIntegerField(TEXT("releaseTicks"));
    CastTicks = (*Mage)->GetIntegerField(TEXT("castTicks"));
    FlightTicks = (*Mage)->GetIntegerField(TEXT("fireballTravelTicks"));
    for (const auto& Value : (*Mage)->GetArrayField(TEXT("slots")))
    {
        const auto& Entry = Value->AsObject();
        if (Entry->GetIntegerField(TEXT("id")) != 1017)
            continue;
        const auto& Spell = Entry->GetObjectField(TEXT("mage"));
        if (!Entry->TryGetBoolField(TEXT("active"), Active) ||
            Entry->GetIntegerField(TEXT("slot")) != Slot || Spell->GetStringField(TEXT("effect")) != TEXT("fireball"))
            return false;
        Range = Entry->GetNumberField(TEXT("range"));
        Cooldown = FMath::CeilToInt(Entry->GetNumberField(TEXT("cooldown")) * 10 - 1.e-6);
        Damage = Spell->GetNumberField(TEXT("damage"));
        Burn = Spell->GetNumberField(TEXT("burn"));
        BurnTicks = FMath::CeilToInt(Spell->GetNumberField(TEXT("seconds")) * 10 - 1.e-6);
        break;
    }
    Staff.Reset();
    for (const auto& Value : Art->GetArrayField(TEXT("skillClips")))
    {
        const auto& Clip = Value->AsObject();
        if (!Clip->TryGetNumberField(TEXT("fireballRelease"), ReleaseFrame))
            continue;
        for (const auto& Point : Clip->GetArrayField(TEXT("staff")))
        {
            const auto& XY = Point->AsArray();
            if (XY.Num() != 2)
                return false;
            Staff.Emplace(XY[0]->AsNumber(), XY[1]->AsNumber());
        }
        if (Staff.Num() != Clip->GetArrayField(TEXT("durationMs")).Num())
            return false;
        break;
    }
    return ReleaseTicks > 0 && CastTicks > ReleaseTicks && FlightTicks > 0 && Cooldown >= 0 &&
           Range >= 0 && Damage > 0 && Burn >= 0 && BurnTicks > 0 && ReleaseFrame > 0 && Staff.IsValidIndex(ReleaseFrame);
}

bool FBattle::TryFireball(FSoldier& U, int32 TargetCell)
{
    auto& Cast = U.Fireball;
    const auto& Rules = Cards[U.Card].Spec(U.Form).Fireball;
    if (Tick < Cast.ReadyAt || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U))
        return false;
    const FSoldier* Best = nullptr;
    int32 Closest = MAX_int32;
    for (const auto& T : Army)
    {
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(Tick) || (TargetCell >= 0 && TargetCell != T.Cell))
            continue;
        const int32 D = Distance(U.Cell, T.Cell);
        if (D <= Rules.Range && (!Best || D < Closest || (D == Closest && T.Serial < Best->Serial)))
        {
            Closest = D;
            Best = &T;
        }
    }
    if (!Best)
        return false;
    Cast = {Best->Cell, Tick, Tick + MageCooldown(U, Rules.Cooldown)};
    U.AimCell = Cast.Cell;
    U.PlaySkill(FFireballRules::Slot, Tick);
    return true;
}

void FBattle::ResolveFireballs()
{
    Fireballs.RemoveAll([this](const FFireballShot& Shot) { return (Tick - Shot.Contact) * 100 >= Shot.BurstMs; });
    for (auto& U : Army)
    {
        if (U.Fireball.Cell == INDEX_NONE || U.HP <= 0 || U.Frost.Frozen(Tick))
            continue;
        const auto& Rules = Cards[U.Card].Spec(U.Form).Fireball;
        if (Tick == U.Fireball.Start + Rules.ReleaseTicks)
        {
            AddMageMark(U);
            Fireballs.Add({{U.Serial, U.Side, U.Card, U.Cell, U.Form}, U.Fireball.Cell, Tick, Tick + Rules.FlightTicks});
        }
    }

    // One visual per landing, including misses. Sample occupants here, never at cast time.
    for (const auto& Shot : Fireballs)
    {
        if (Tick != Shot.Contact)
            continue;
        const auto& Owner = Shot.Owner;
        const auto& Rules = Cards[Owner.Card].Spec(Owner.Form).Fireball;
        for (int32 I : Tiles[Shot.TargetCell].Occupants)
        {
            auto& T = Army[I];
            if (T.Side == Owner.Side || T.HP <= 0 || T.Invincible(Tick))
                continue;
            Strike(I, Rules.Damage, .8f, nullptr, false, Owner.Cell, false, &Owner, EMageHit::Fireball);
            if (T.HP > 0 && Rules.Burn > 0)
                T.SpellBurns.Add({Owner, Tick + 10, Tick + Rules.BurnTicks});
        }
    }
}

void FBattle::TickSpellBurns(FSoldier& U)
{
    for (auto& Dot : U.SpellBurns)
    {
        if (U.HP <= 0 || Tick < Dot.NextHit || Tick > Dot.Until)
            continue;
        const auto& Owner = Dot.Owner;
        const float Power = Cards[Owner.Card].Spec(Owner.Form).Fireball.Burn;
        Strike(int32(&U - Army.GetData()), Power, .7f, nullptr, false, INDEX_NONE, false, &Owner, EMageHit::Burn);
        Dot.NextHit += 10;
    }
    U.SpellBurns.RemoveAll([this](const FSpellBurn& Dot) { return Tick >= Dot.Until; });
}
}
