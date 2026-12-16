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
        FreezeAfter = FMath::CeilToInt(Effect->GetNumberField(TEXT("freezeAfter")));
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
    if (Tick < U.BlizzardReady || (U.Next >= 0 && !U.HoldEdge) || Card.BattleStars(U.RosterSide(), U.Form) < S.Slot ||
        U.Fireball.Cell != INDEX_NONE || MovementLocked(U))
        return false;
    const FSoldier* Target = nullptr;
    int32 Nearest = MAX_int32;
    for (const auto& T : Army)
    {
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(Tick) ||
            (TargetCell != INDEX_NONE && T.Cell != TargetCell))
            continue;
        const int32 D = Distance(U.Cell, T.Cell);
        if (D <= S.Range && (!Target || D < Nearest || (D == Nearest && T.Serial < Target->Serial)))
        {
            Target = &T;
            Nearest = D;
        }
    }
    if (!Target)
        return false;
    U.AimCell = U.BlizzardCell = Target->Cell;
    U.BlizzardReady = Tick + MageCooldown(U, S.Cooldown);
    U.PlaySkill(S.Slot, Tick);
    const int32 Release = Tick + S.ReleaseTicks;
    Blizzards.Add(FBlizzard{U.Serial, Target->Cell, Release, Release + BattleTime::Hz * S.Waves});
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
        if (U && U->HP > 0 && !U->Frost.Frozen(Tick))
        {
            const auto& S = Cards[U->Card].Spec(U->Form).Blizzard;
            const int32 Age = Tick - B.Release;
            if (!Age)
                AddMageMark(*U);
            if (Age > 0)
            {
                // Recheck even between waves so a brief exit breaks the freeze streak.
                for (int32 I = 0; I < Army.Num(); ++I)
                {
                    auto& T = Army[I];
                    if (T.Side == U->Side || T.HP <= 0)
                        continue;
                    if (T.Invincible(Tick) || Distance(B.Cell, T.Cell) > 1)
                    {
                        B.Hits.Remove(T.Serial);
                        continue;
                    }
                    if (Age % BattleTime::Hz)
                        continue;
                    const float Before = T.HP;
                    Strike(I, S.Damage, 0.f, U); // Type 105 is pure ice. Wards still absorb it.
                    if (T.HP <= 0)
                        continue;
                    auto& Ice = T.Frost;
                    if (T.HP == Before)
                        B.Hits.Remove(T.Serial);
                    else if (++B.Hits.FindOrAdd(T.Serial) == S.FreezeAfter)
                    {
                        if (!Ice.Frozen(Tick))
                            Ice.FrozenAt = Tick;
                        Ice.Until = FMath::Max(Ice.Until, Tick + S.FreezeTicks);
                    }
                    Ice.ChillMove = Ice.Chilled(Tick) ? FMath::Min(Ice.ChillMove, S.MoveMul) : S.MoveMul;
                    Ice.ChillAttack = Ice.Chilled(Tick) ? FMath::Min(Ice.ChillAttack, S.AttackMul) : S.AttackMul;
                    Ice.ChillUntil = FMath::Max(Ice.ChillUntil, Tick + S.ChillTicks);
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
