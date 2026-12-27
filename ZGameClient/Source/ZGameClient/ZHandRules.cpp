#include "ZBattle.h"

namespace ZGame
{
FBattle::FTerrainCells FBattle::TerrainTargets(int32 Center, int32 Ground) const
{
    FTerrainCells Result;
    if (!Tiles.IsValidIndex(Center) || !Terrain.Contains(Ground)) return Result;
    const auto Add = [&](int32 Cell)
    {
        const auto& T = Tiles[Cell];
        if (T.Site == ESite::Empty && T.Terrain != Ground) Result.Add(Cell);
    };
    Add(Center);
    for (int32 N : Tiles[Center].Adjacent) Add(N);
    return Result;
}

bool FBattle::CanRuleCell(int32 Side, const FSpecialCard& Rule, int32 Cell, int32 Other) const
{
    using E = ESpecialEffect;
    if (Rule.Effect == E::ChangeTerrain)
        return Other == INDEX_NONE && !TerrainTargets(Cell, Rule.Params[0]).IsEmpty();
    if (Rule.Effect == E::LifeLink) return Other == INDEX_NONE && LinkCandidates(Cell).Valid();
    // The cast locks two map cells. Only the release frame decides who can land.
    if (Rule.Effect == E::FormationSwap && !LegacyRuleTargets())
        return Tiles.IsValidIndex(Cell) && (Other == INDEX_NONE || (Other != Cell && Tiles.IsValidIndex(Other)));
    if (!Tiles.IsValidIndex(Cell) || Tiles[Cell].Terrain) return false;
    const auto& T = Tiles[Cell];
    switch (Rule.Effect)
    {
    case E::Underdog:
        return true;
    case E::Lockdown:
        return !LegacyRuleTargets() || (Distance(Cell, Castle[0]) > 2 && Distance(Cell, Castle[1]) > 2);
    case E::BountyFlag:
        return T.Site == ESite::Empty && T.Side == 1 - Side &&
            T.Adjacent.ContainsByPredicate([&](int32 N) { return !Tiles[N].Terrain && Tiles[N].Side == Side; }) &&
            !RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
                { return R.Effect == E::BountyFlag && R.First == Cell; });
    case E::FormationSwap: // Through hand 109 only.
    {
        const auto Allowed = [&](int32 I)
        {
            return Tiles.IsValidIndex(I) && !Tiles[I].Terrain && Tiles[I].Site == ESite::Empty &&
                Distance(I, Castle[0]) > Rule.Params[2] && Distance(I, Castle[1]) > Rule.Params[2];
        };
        const auto Occupied = [&](int32 I)
        {
            return Tiles[I].Occupants.ContainsByPredicate([&](int32 Id)
                { return Army[Id].HP > 0 && Army[Id].Side != NeutralSide && !Army[Id].OnTower(); });
        };
        if (!Allowed(Cell)) return false;
        if (Other == INDEX_NONE) return true;
        return Other != Cell && Allowed(Other) && Distance(Cell, Other) <= Rule.Params[1] &&
            (T.Side == Side || Tiles[Other].Side == Side) && (Occupied(Cell) || Occupied(Other));
    }
    default:
        return false;
    }
}

bool FBattle::LinkEligible(const FSoldier& U) const
{
    return U.HP > 0 && U.Side != NeutralSide && !U.Invincible(Tick) && U.ExpiresAt < 0 &&
        !U.Raised() && !U.Oni.Clone() && !RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
            { return R.HasLink(U.Serial) && R.End > Tick; });
}

FBattle::FLinkCandidates FBattle::LinkCandidates(int32 Cell) const
{
    FLinkCandidates Result;
    if (!Tiles.IsValidIndex(Cell)) return Result;
    // Occupants excludes reservations. Special terrain is valid if both armies actually stand there.
    for (int32 I : InTarget(Cell))
    {
        const auto& U = Army[I];
        if (LinkEligible(U)) Result.Indices[U.Side].Add(I);
    }
    return Result;
}

bool FBattle::CanLinkLegacy(const FSoldier& U, int32 Other) const
{
    if (!LinkEligible(U)) return false;
    return Tiles[U.Cell].Occupants.ContainsByPredicate([&](int32 I)
    {
        const auto& T = Army[I];
        return (Other == INDEX_NONE || T.Serial == Other) && T.Side != U.Side && LinkEligible(T);
    });
}

bool FBattle::DropLocked(int32 Cell, int32 At) const
{
    return RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
        { return R.Effect == ESpecialEffect::Lockdown && At < R.End && Distance(Cell, R.First) <= 1; });
}

bool FBattle::RankProtected(const FSoldier& U, const FSoldier& Target) const
{
    if (RuleEffects.IsEmpty() || U.OnTower() || Target.OnTower() || U.Side == NeutralSide ||
        Target.Side == NeutralSide || FieldLevel(U) <= FieldLevel(Target)) return false;
    // Both endpoints must be in the very same field.
    return RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
        { return R.Effect == ESpecialEffect::Underdog && Tick < R.End &&
                 InArea(U,R.First,1) && InArea(Target,R.First,1); });
}

void FBattle::UpdateFlags(int32 Cell, int32 Side)
{
    for (auto& R : RuleEffects)
        if (R.Effect == ESpecialEffect::BountyFlag && R.First == Cell && R.Side == Side)
            R.Claimed = true;
}

void FBattle::ResolveFlags()
{
    RuleEffects.RemoveAll([&](const FHandRuleEffect& R)
    {
        if (R.Effect != ESpecialEffect::BountyFlag || R.End > Tick) return false;
        if (RTS())
        {
            bool Present[2] = {};
            for (const auto& V : Army)
                if (V.Side != NeutralSide && V.HP > 0 && !V.OnTower() && InArea(V,R.First)) Present[V.Side] = true;
            if (Present[0] != Present[1]) CreditGold(Present[1] ? 1 : 0,R.Value);
        }
        else if (R.Claimed) CreditGold(Tiles[R.First].Side, R.Value);
        return true;
    });
}

void FBattle::CollectPact(int32 Side, int32 Index, int32 At)
{
    if (RuleEffects.IsEmpty() || HandConfig.Specials[Index].Effect == ESpecialEffect::SpellPact) return;
    // Only committed plays call this hook. A prize is a new card, not another cast.
    RuleEffects.RemoveAll([&](const FHandRuleEffect& R)
    {
        if (R.Effect != ESpecialEffect::SpellPact || R.Side == Side || At >= R.End) return false;
        GrantReward(R.Side, {INDEX_NONE, INDEX_NONE, 0, 0, false, Index}, INDEX_NONE, true);
        return true;
    });
}

void FBattle::BreakLink(const FSoldier& Unit, int32 DeathMs)
{
    const int32 Index = RuleEffects.IndexOfByPredicate([&](const FHandRuleEffect& R) { return R.HasLink(Unit.Serial); });
    if (Index == INDEX_NONE) return;
    // Each soldier has at most one partner. Unlink before invoking any further death triggers.
    const auto Link = RuleEffects[Index];
    RuleEffects.RemoveAt(Index);
    if (DeathMs == INDEX_NONE || Tick >= Link.End) return;
    const int32 Id = Unit.Serial == Link.First ? Link.Second : Link.First;
    auto* Partner = Army.FindByPredicate([Id](const FSoldier& U) { return U.Serial == Id; });
    if (!Partner || Partner->HP <= 0 || Partner->Side == Unit.Side ||
        (RTS() ? Reach(Unit,*Partner) : FFixed(Distance(Unit.Cell, Partner->Cell))) > Link.Value) return;
    if (Link.Effect == ESpecialEffect::LegacyLifeLink)
    {
        if (Partner->HP > 1 && !Partner->Invincible(Tick))
        {
            Partner->HP = 1;
            Partner->RevealHealth(Tick);
        }
        return;
    }
    // Like Death Note this is a rule death, with no additional damage or friendly kill credit.
    Partner->HP = 0;
    if (Partner->Side != Link.Side) ++Kills[Link.Side];
    RecordDeath(*Partner, DeathMs);
}

void FBattle::CheckLinks()
{
    RuleEffects.RemoveAll([&](const FHandRuleEffect& R)
    {
        if (!R.IsLink()) return false;
        const auto* A = Soldier(R.First);
        const auto* B = Soldier(R.Second);
        return Tick >= R.End || !A || !B || A->Side == B->Side || (RTS() ? Reach(*A,*B) : FFixed(Distance(A->Cell,B->Cell))) > R.Value;
    });
}

void FBattle::TransferFormation(int32 A, int32 B)
{
    TArray<int32, TInlineAllocator<20>> Movers;
    if (RTS())
    {
        // Resolve each arrival against the preceding bodies. A full destination
        // leaves the remaining troops in place rather than spilling out of B.
        for (int32 I : InTarget(A))
        {
            auto& U=Army[I];
            if (U.Side==NeutralSide || U.OnTower() || U.Cell==B) continue;
            const auto& Spec=Cards[U.Card].Spec(U.Form);
            FIntPoint P;
            if (!Tiles[B].CanStand(U.Side, Spec.Flying && !U.Petrified(Tick)) || !FindFoot(B,Spec,P,I)) continue;
            auto& Warp=Teleports.Add_GetRef({U.Serial,U.Cell,U.Next,B,Tick,U.Progress});
            Warp.Formation=true;
            Relocate(U,B);
            U.AimCell=INDEX_NONE;
            U.AI.Plan={};
            U.AI.NextDecision=INDEX_NONE;
        }
        CheckLinks();
        return;
    }
    if (!LegacyRuleTargets())
    {
        // IndexArmy has just rebuilt the occupants in army order. A soldier already
        // marching into B owns a slot there and needs no further reservation.
        int32 Added[2] = {};
        for (int32 I : InTarget(A))
        {
            const auto& U = Army[I];
            if (U.HP <= 0 || U.Side == NeutralSide || U.OnTower()) continue;
            const bool Flying = Cards[U.Card].Spec(U.Form).Flying && !U.Petrified(Tick);
            const bool Reserved = U.Next == B;
            if (!Tiles[B].CanStand(U.Side, Flying, Added[U.Side] - int32(Reserved))) continue;
            if (!Reserved) ++Added[U.Side];
            Movers.Add(I);
        }
    }
    else
    {
        // Old recordings exchanged both stacks atomically, including their reservations.
        if (Tiles[A].Site != ESite::Empty || Tiles[B].Site != ESite::Empty) return;
        int32 Load[2][2] = {{Tiles[A].Count[0], Tiles[A].Count[1]}, {Tiles[B].Count[0], Tiles[B].Count[1]}};
        for (int32 I = 0; I < Army.Num(); ++I)
        {
            const auto& U = Army[I];
            if (U.HP <= 0 || U.Side == NeutralSide || U.OnTower() || (U.Cell != A && U.Cell != B)) continue;
            Movers.Add(I);
            const int32 From = U.Cell == A ? 0 : 1;
            --Load[From][U.Side];
            ++Load[1 - From][U.Side];
            if (U.Next == A || U.Next == B) --Load[U.Next == A ? 0 : 1][U.Side];
        }
        for (const auto& Counts : Load)
            if (Counts[0] > FTile::CapacityPerTeam || Counts[1] > FTile::CapacityPerTeam) return;
    }
    if (Movers.IsEmpty()) return;

    // Relocate() captures immediately. Commit both groups first so a mixed arrival never
    // flashes ownership or activates a bounty based on soldier iteration order.
    for (int32 I : Movers)
    {
        auto& U = Army[I];
        if (!LegacyRuleTargets())
        {
            auto& Warp = Teleports.Add_GetRef({U.Serial, U.Cell, U.Next, B, Tick, U.Progress});
            Warp.Formation = true;
        }
        U.Cell = U.Cell == A ? B : A;
        U.Next = U.AimCell = INDEX_NONE;
        U.Progress = 0;
        U.LeavingCamp = U.HoldEdge = false;
        U.InterruptCharge();
        U.TeleportedAt = Tick;
        U.AI.Plan = {};
        U.AI.NextDecision = INDEX_NONE;
        SyncTerrain(U);
    }
    IndexArmy();
    for (int32 I : Movers)
        Capture(Army[I].Cell, Army[I].Side);
    CheckLinks();
}

void FBattle::TickRuleCards()
{
    using E = ESpecialEffect;
    if (RuleEffects.IsEmpty()) return;
    CheckLinks();
    // Death triggers and displacement can sever links. Remove the due entries before running callbacks.
    TArray<FHandRuleEffect, TInlineAllocator<4>> Due;
    RuleEffects.RemoveAll([&](const FHandRuleEffect& R)
    {
        if (R.PendingNote() || R.Effect == E::BountyFlag || Tick < R.End) return false;
        Due.Add(R);
        return true;
    });
    for (const auto& R : Due)
    {
        if (R.Effect == E::FormationSwap)
            TransferFormation(R.First, R.Second);
        else if (R.Effect == E::SpellPact)
        {
            const int32 Card = RollTroop(R.Side);
            const int32 Level = HandConfig.DrawLevel(Cards[Card].DrawTier(R.Side),
                BattleRandom::Range(Hands[R.Side].Random, 1, HandRules::Scale));
            GrantReward(R.Side, {INDEX_NONE, Card, Level}, INDEX_NONE, true);
        }
        else if (R.Effect == E::DeathNote)
        {
            // A rule death, not a damage tick. Snapshot the entire cohort before triggering red lines.
            TArray<int32> Victims;
            for (int32 I = 0; I < Army.Num(); ++I)
            {
                auto& U = Army[I];
                if (U.HP <= 0 || U.OnTower() || U.Side == NeutralSide || FieldLevel(U) != R.First) continue;
                Victims.Add(I);
                U.HP = 0;
            }
            for (int32 I : Victims)
            {
                auto& U = Army[I];
                if (U.Side != R.Side) ++Kills[R.Side];
                RecordDeath(U, Tick * BattleTime::Ms);
            }
            IndexArmy();
        }
    }
}

bool FBattle::AutoRuleCard(int32 Side, const FHandCard& Card, bool Full)
{
    using E = ESpecialEffect;
    const auto& Rule = HandConfig.Specials[Card.Special];
    const auto Effect = Rule.Effect;
    const int32 Token = Card.Token;
    if (Effect == E::ChangeTerrain)
    {
        const int32 Ground = Rule.Params[0];
        const auto* TerrainRule = Terrain.Find(Ground);
        if (!TerrainRule) return false;
        const bool AffectsFlying = (*TerrainRule)->GetBoolField(TEXT("flyingAffected"));
        int32 Best = INDEX_NONE, Score = 0;
        for (int32 I = 0; I < Tiles.Num(); ++I)
        {
            int32 Gain = 0;
            for (int32 Cell : TerrainTargets(I, Ground))
                for (int32 Id : Tiles[Cell].Occupants)
                {
                    const auto& U = Army[Id];
                    if (U.HP <= 0 || U.Side == NeutralSide || U.OnTower()) continue;
                    if (!AffectsFlying && !U.Petrified(Tick) && Cards[U.Card].Spec(U.Form).Flying) continue;
                    Gain += U.Side == Side ? -1 : 1;
                }
            if (Gain > Score) { Best = I; Score = Gain; }
        }
        return Best != INDEX_NONE && AimSpecial(Side, Token, Best).IsEmpty();
    }
    if (Effect == E::InvertStars)
    {
        int32 Gain = 0;
        for (const auto& C : Hands[Side].Slots)
            if (C.IsTroop() && !C.Advanced()) Gain += 4 - 2 * C.Level;
        return (Gain > 0 || Full) && UseSpecial(Side, Token).IsEmpty();
    }
    if (Effect == E::DeathNote || Effect == E::SpellPact)
        return UseSpecial(Side, Token).IsEmpty();
    if (Effect == E::LifeLink)
    {
        // Compare expected HP trades by cell without sampling either side until the play commits.
        int32 Cell = INDEX_NONE;
        FFixed BestGain = 0;
        for (int32 I = 0; I < Tiles.Num(); ++I)
        {
            if (!RTS() && Tiles[I].Occupants.Num() < 2) continue;
            const auto Pool = LinkCandidates(I);
            if (!Pool.Valid()) continue;
            const auto AverageHP = [&](int32 Team)
            {
                FFixed Sum = 0;
                for (int32 Id : Pool.Indices[Team]) Sum += Army[Id].HP;
                return Sum / Pool.Indices[Team].Num();
            };
            const FFixed Gain = AverageHP(1 - Side) - AverageHP(Side);
            if (Gain > BestGain || (Full && Cell == INDEX_NONE)) { Cell = I; BestGain = Gain; }
        }
        return Cell != INDEX_NONE && AimSpecial(Side, Token, Cell).IsEmpty();
    }
    if (Effect == E::LegacyLifeLink)
    {
        const FSoldier *Friend = nullptr, *Foe = nullptr;
        FFixed Best = 0;
        for (const auto& U : Army)
        {
            if (U.Side != Side || !CanLinkLegacy(U)) continue;
            for (int32 I : Tiles[U.Cell].Occupants)
            {
                const auto& V = Army[I];
                if (V.Side == Side || !CanLinkLegacy(U, V.Serial)) continue;
                const FFixed Gain = V.HP - U.HP;
                if (Gain > Best || (Full && !Foe)) { Friend = &U; Foe = &V; Best = Gain; }
            }
        }
        return Foe && AimSpecial(Side, Token, Friend->Serial, Foe->Serial).IsEmpty();
    }
    int32 Best = INDEX_NONE, Other = INDEX_NONE, Score = 0;
    if (Effect == E::FormationSwap)
    {
        // Aim for a landable cell on the approach to the enemy castle.
        for (const auto& U : Army)
        {
            if (U.Side != Side || U.OnTower() || U.HP <= 0) continue;
            const int32 Before = Distance(U.Cell, Castle[1 - Side]);
            const bool Flying = Cards[U.Card].Spec(U.Form).Flying && !U.Petrified(Tick);
            for (int32 I = 0; I < Tiles.Num(); ++I)
            {
                const int32 Gain = Before - Distance(I, Castle[1 - Side]);
                if (Gain <= Score || Tiles[I].Occupied() || !CanRuleCell(Side, Rule, U.Cell, I)) continue;
                if (!LegacyRuleTargets() && !Tiles[I].CanStand(Side, Flying)) continue;
                Best = U.Cell;
                Other = I;
                Score = Gain;
            }
        }
    }
    else for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        if (!CanRuleCell(Side, Rule, I)) continue;
        int32 Value = 0;
        if (Effect == E::BountyFlag)
        {
            Value = Tiles[I].InitialSide == Side ? 3 : 0;
            for (int32 N : Tiles[I].Adjacent) Value += Tiles[N].Count[Side];
            Value -= Tiles[I].Count[1 - Side];
        }
        else if (Effect == E::Lockdown)
        {
            if (Tiles[I].InitialSide != 1 - Side) continue;
            Value = Tiles[I].Count[Side];
            for (int32 N : Tiles[I].Adjacent) Value += Tiles[N].Count[Side];
        }
        else if (Effect == E::Underdog)
        {
            for (const auto& U : Army)
            {
                if (U.Side != Side || U.HP <= 0 || U.OnTower() || Distance(U.Cell, I) > 1) continue;
                for (const auto& V : Army)
                    if (V.Side != Side && V.Side != NeutralSide && V.HP > 0 && !V.OnTower() && Distance(V.Cell, I) <= 1)
                        Value += FMath::Sign(FieldLevel(V) - FieldLevel(U));
            }
        }
        if (Value > Score) { Best = I; Score = Value; }
    }
    return Best >= 0 && AimSpecial(Side, Token, Best, Other).IsEmpty();
}
}
