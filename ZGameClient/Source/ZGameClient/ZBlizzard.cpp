#include "ZBattle.h"

namespace ZGame
{
bool FBlizzardRules::Load(const FRow& Row)
{
    const FRow* Mage = nullptr;
    if (!Row->TryGetObjectField(TEXT("mage"), Mage))
        return false;
    ReleaseTicks = BattleTime::FromTenths((*Mage)->GetIntegerField(TEXT("releaseTicks")));
    for (const auto& Value : (*Mage)->GetArrayField(TEXT("slots")))
    {
        const auto& S = Value->AsObject();
        if (S->GetIntegerField(TEXT("id")) != 3035)
            continue;
        const auto& Effect = S->GetObjectField(TEXT("mage"));
        Slot = S->GetIntegerField(TEXT("slot"));
        Range = S->GetNumberField(TEXT("range"));
        Cooldown = BattleTime::FromSeconds(S->GetNumberField(TEXT("cooldown")));
        Damage = Effect->GetNumberField(TEXT("damage"));
        Waves = Effect->GetIntegerField(TEXT("seconds"));
        ChillTicks = BattleTime::FromSeconds(Effect->GetNumberField(TEXT("chillSeconds")));
        FreezeAfter = FFixed(Effect->GetNumberField(TEXT("freezeAfter"))).Ceil();
        FreezeTicks = BattleTime::FromSeconds(Effect->GetNumberField(TEXT("freezeSeconds")));
        MoveMul = Effect->GetNumberField(TEXT("moveMul"));
        AttackMul = Effect->GetNumberField(TEXT("attackMul"));
        return S->TryGetBoolField(TEXT("active"), Active) &&
               Effect->GetStringField(TEXT("effect")) == TEXT("blizzard") && Slot >= 1 && Slot <= 4 && Range >= 0 &&
               ReleaseTicks > 0 && Cooldown >= 0 && Damage > 0 && Waves > 0 && ChillTicks > 0 && FreezeAfter > 0 &&
               FreezeTicks > 0 && MoveMul >= 0 && MoveMul <= 1 && AttackMul >= 0 && AttackMul <= 1;
    }
    return false;
}

bool FBattle::TryBlizzard(FSoldier& U, int32 TargetCell)
{
    if (U.BlizzardCell != INDEX_NONE)
    {
        U.AimCell = U.BlizzardCell;
        return true;
    }
    const auto& Card = Cards[U.Card];
    const auto& S = Card.Spec(U.Form).Blizzard;
    if (Tick < U.BlizzardReady || (U.Next >= 0 && !U.HoldEdge) || U.Stars(Card) < S.Slot ||
        U.Fireball.Cell != INDEX_NONE || MovementLocked(U))
        return false;
    const int32 Cooldown = FMath::Max(1, S.Cooldown - BattleTime::FromSeconds(Passive(U.Side, Equipment::EEffect::StarSand)));
    if (BlockedByContract(U, S.Slot, Cooldown, U.BlizzardReady)) return false;
    U.AimCell = U.BlizzardCell = TargetCell;
    U.BlizzardReady = StartCooldown(U, S.Slot, Cooldown);
    U.PlaySkill(S.Slot, Tick);
    const int32 Release = Tick + S.ReleaseTicks;
    Blizzards.Add(FBlizzard{U.Serial, TargetCell, Release, Release + BattleTime::Hz * S.Waves, INDEX_NONE, AttackKind(U)});
    return true;
}

void FBattle::TickBlizzards()
{
    // Keep only the visual tail after stopping. A dead caster need not remain in Army.
    Blizzards.RemoveAll([&](const FBlizzard& B) { return B.Stopped != INDEX_NONE && Tick >= B.Stopped + BattleTime::FromTenths(6); });
    for (auto& B : Blizzards)
    {
        if (B.Stopped != INDEX_NONE)
            continue;
        auto* U = Army.FindByPredicate([&](const FSoldier& C) { return C.Serial == B.Source; });
        if (U && U->HP > 0 && !U->Frost.Disabled(Tick))
        {
            const auto& S = Cards[U->Card].Spec(U->Form).Blizzard;
            const int32 Age = Tick - B.Release;
            if (!Age)
                AddMageMark(*U);
            if (Age > 0)
            {
                const EDamageKind Kind = TypedSkillDamage() ? B.Kind : EDamageKind::NonPhysical;
                const FFixed DefenseScale = TypedSkillDamage() ? DefenseScaleFor(Kind) : FFixed(0);
                const FFixed Radius = SkillRadius(TEXT("3035"));
                if (Age % BattleTime::Hz == 0 && Cards[U->Card].Spec(U->Form).CanDamageBuildings(S.Slot))
                {
                    const FMageSource Owner{U->Serial, U->Side, U->Card, U->Cell, U->Form, Kind};
                    VisitSkillCells(B.Cell, Radius.Ceil(), [&](int32 N)
                        { StrikeSkillBuilding(Owner, S.Slot, N, S.Damage, Kind); });
                }
                const int32 Earlier = BattleTime::FromSeconds(Passive(U->Side, Equipment::EEffect::FrostMoon));
                // Only Frost Moon measures continuous exposure in ticks. Preserve the ordinary wave counter.
                const int32 Threshold = Earlier ? FMath::Max(1, S.FreezeAfter * BattleTime::Hz - Earlier) : S.FreezeAfter;
                const bool Stars = HasSet(U->Side, Equipment::FrostJudgment);
                for (int32 I = 0; I < Army.Num(); ++I)
                {
                    auto& T = Army[I];
                    if (T.Side == U->Side || T.HP <= 0)
                        continue;
                    const bool Inside = RevisedSkillAreas() ? Distance(T.Cell, B.Cell) <= Radius : InArea(T, B.Cell, Radius);
                    if (T.Invincible(Tick) || !Inside ||
                        (TypedSkillDamage() && Kind == EDamageKind::Physical && Cards[T.Card].Spec(T.Form).Ghost.ImmunePhysical))
                    {
                        B.Hits.Remove(T.Serial);
                        continue;
                    }
                    auto& Ice = T.Frost;
                    if (Age % BattleTime::Hz == 0)
                    {
                        const FFixed Before = T.HP;
                        Strike(I, S.Damage, DefenseScale, U, false, -1, false, nullptr, EMageHit::None, Kind);
                        if (T.HP <= 0) continue;
                        Ice.ChillMove = Ice.Chilled(Tick) ? FMath::Min(Ice.ChillMove, S.MoveMul) : S.MoveMul;
                        Ice.ChillAttack = Ice.Chilled(Tick) ? FMath::Min(Ice.ChillAttack, S.AttackMul) : S.AttackMul;
                        Ice.ChillUntil = FMath::Max(Ice.ChillUntil, Tick + S.ChillTicks);
                        if (T.HP == Before)
                        {
                            B.Hits.Remove(T.Serial);
                            continue;
                        }
                    }
                    else if (!Earlier) continue;
                    if (++B.Hits.FindOrAdd(T.Serial) == Threshold)
                    {
                        if (!Ice.Frozen(Tick))
                        {
                            Ice.FrozenAt = Tick;
                            if (Stars)
                            {
                                const auto& Card = Cards[U->Card];
                                const FFixed Power = Card.Spec(U->Form).KnowledgeAt(U->Stars(Card)) * 2;
                                const FMageSource Owner{U->Serial, U->Side, U->Card, U->Cell, U->Form};
                                Meteors.Add({Owner, T.Cell, Tick, Tick + BattleTime::FromTenths(3), 0, Power, T.Serial});
                            }
                        }
                        Ice.Until = FMath::Max(Ice.Until, Tick + S.FreezeTicks);
                    }
                }
            }
            if (Tick < B.End)
                continue;
        }
        B.Stopped = Tick;
        B.Hits.Reset();
        if (U)
        {
            U->BlizzardCell = INDEX_NONE;
            U->SkillSlot = 0;
        }
    }
}
}
