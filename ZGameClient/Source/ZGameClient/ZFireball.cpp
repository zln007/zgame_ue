#include "ZBattle.h"

namespace ZGame
{
bool FFireballRules::Load(const FRow& Stats, const FRow& Art)
{
    const FRow* Mage = nullptr;
    if (!Stats->TryGetObjectField(TEXT("mage"), Mage))
        return false;
    ReleaseTicks = BattleTime::FromTenths((*Mage)->GetIntegerField(TEXT("releaseTicks")));
    CastTicks = BattleTime::FromTenths((*Mage)->GetIntegerField(TEXT("castTicks")));
    FlightTicks = BattleTime::FromTenths((*Mage)->GetIntegerField(TEXT("fireballTravelTicks")));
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
        Cooldown = BattleTime::FromSeconds(Entry->GetNumberField(TEXT("cooldown")));
        Damage = Spell->GetNumberField(TEXT("damage"));
        Burn = Spell->GetNumberField(TEXT("burn"));
        BurnTicks = BattleTime::FromSeconds(Spell->GetNumberField(TEXT("seconds")));
        break;
    }
    if (ReleaseTicks <= 0 || CastTicks <= ReleaseTicks || FlightTicks <= 0 || Cooldown < 0 ||
        Range < 0 || Damage <= 0 || Burn < 0 || BurnTicks <= 0)
        return false;
    Staff.Reset();
    ReleaseFrame = 0;
    if (!Art)
        return true;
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
    return ReleaseFrame > 0 && Staff.IsValidIndex(ReleaseFrame);
}

bool FBattle::TryFireball(FSoldier& U, int32 TargetCell)
{
    auto& Cast = U.Fireball;
    const auto& Rules = Cards[U.Card].Spec(U.Form).Fireball;
    if (Tick < Cast.ReadyAt || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U))
        return false;
    if (BlockedByContract(U, FFireballRules::Slot, Rules.Cooldown, Cast.ReadyAt)) return false;
    Cast = {TargetCell, Tick, StartCooldown(U, FFireballRules::Slot, Rules.Cooldown)};
    U.AimCell = Cast.Cell;
    U.Recovery = Rules.CastTicks;
    U.PlaySkill(FFireballRules::Slot, Tick);
    return true;
}

void FBattle::ResolveFireballs()
{
    Fireballs.RemoveAll([this](const FFireballShot& Shot) { return (Tick - Shot.Contact) * BattleTime::Ms >= Shot.BurstMs; });
    for (auto& U : Army)
    {
        if (U.Fireball.Cell == INDEX_NONE || U.HP <= 0 || U.Frost.Disabled(Tick))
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
        StrikeSkillBuilding(Owner, FFireballRules::Slot, Shot.TargetCell, Rules.Damage, EDamageKind::Magic, EMageHit::Fireball);
        for (int32 I : InTarget(Shot.TargetCell, SkillRadius(TEXT("1017"), TargetRadius)))
        {
            auto& T = Army[I];
            if (T.Side == Owner.Side || T.HP <= 0 || T.Invincible(Tick))
                continue;
            Strike(I, Rules.Damage, FFixed::Percent(80), nullptr, false, Owner.Cell, false, &Owner, EMageHit::Fireball, EDamageKind::Magic);
            if (T.HP > 0 && Rules.Burn > 0)
                T.SpellBurns.Add({Owner, Tick + BattleTime::Hz, Tick + Rules.BurnTicks});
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
        Dot.NextHit += BattleTime::Hz;
        const bool Tower = Owner.Card == INDEX_NONE;
        const FFixed Power = Tower ? Dot.TowerPower : Cards[Owner.Card].Spec(Owner.Form).Fireball.Burn;
        Strike(int32(&U - Army.GetData()), Power, FFixed::Percent(70), nullptr, false, INDEX_NONE, false,
               Tower ? nullptr : &Owner, EMageHit::Burn, EDamageKind::NonPhysical, 0, Tower);
        if (U.SpellBurns.IsEmpty()) break; // Immortal can cleanse the whole array.
    }
    U.SpellBurns.RemoveAll([this](const FSpellBurn& Dot) { return Tick >= Dot.Until; });
}
}
