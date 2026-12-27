#include "ZBattle.h"

namespace ZGame
{
bool FBattle::CanAimUnit(int32 Side, ESpecialEffect Effect, const FSoldier& U) const
{
    if (U.OnTower() || U.HP <= 0 || !IsPlayerCard(U.Card)) return false;
    if (Effect == ESpecialEffect::LegacyLifeLink) return CanLinkLegacy(U);
    if (Effect == ESpecialEffect::Learn) return U.Side != Side;
    return Effect == ESpecialEffect::Recall && U.Side == Side;
}

bool FBattle::CanSummonNeutral(int32 Side, const FSpecialCard& Rule, int32 Cell) const
{
    if (!Tiles.IsValidIndex(Cell) || !NeutralUnits.IsValidIndex(Rule.NeutralIndex)) return false;
    const auto& Tile = Tiles[Cell];
    const auto& Spec = NeutralUnits[Rule.NeutralIndex].AdvancedSpec;
    FIntPoint Foot;
    return !Tile.Terrain && (Tile.InitialSide == Side || (!RTS() && Tile.Side == Side)) &&
           Tile.CanStand(NeutralSide, NeutralUnits[Rule.NeutralIndex].Flying) && (!RTS() || FindFoot(Cell,Spec,Foot));
}

bool FBattle::CanMoveSite(int32 Side, int32 From, int32 To) const
{
    if (!Tiles.IsValidIndex(From)) return false;
    const auto& Site = Tiles[From];
    if (Site.Side != Side || Site.Garrisoned() || Site.Ship() || Site.CastleCamp() ||
        Site.Site == ESite::Castle || Site.Site == ESite::Empty || Site.HP <= 0) return false;
    if (To == INDEX_NONE) return true;
    if (!Tiles.IsValidIndex(To)) return false;
    const auto& Dest = Tiles[To];
    if (Dest.Site != ESite::Empty || Dest.Terrain || !SiteClear(To) || (RTS() && Dest.InitialSide != Side)) return false;
    if (Site.Site != ESite::Tower) return Dest.Side == Side;
    const int32 Kind = Towers[Site.Tower]->GetIntegerField(TEXT("kind"));
    return Dest.InitialSide == Side || (Dest.Side == Side && Dest.InitialSide == 1 - Side &&
                                      HandConfig.CapturedTowerKinds.Contains(Kind));
}

void FBattle::MoveSite(int32 From, int32 To)
{
    auto& A = Tiles[From];
    auto& B = Tiles[To];
    // Move only the building. Terrain, standing troops and edge reservations belong to their cells.
    B.Side = A.Side;
    UpdateFlags(To, B.Side);
    B.Ruin = false;
    B.CampExpired = false;
    B.Marker = INDEX_NONE;
    B.Site = A.Site;
    B.Card = A.Card;
    B.Tower = A.Tower;
    B.Level = A.Level;
    B.HP = A.HP;
    B.MaxHP = A.MaxHP;
    B.Income = A.Income;
    B.Timer = A.Timer;
    B.Cooldown = A.Cooldown;
    B.BuiltTick = A.BuiltTick;
    B.CampRule = A.CampRule;
    B.CampStars = A.CampStars;
    B.CampRefreshedUntil = A.CampRefreshedUntil;
    B.TowerFocus = {};
    B.TowerState = A.TowerState;
    B.PaidTick = INDEX_NONE;
    B.PaidGold = 0;
    if (A.Site == ESite::Camp)
    {
        for (auto& U : Army)
            if (U.Home == From) U.Home = To;
        for (auto& F : Fallen)
            if (F.Home == From) F.Home = To;
    }
    A.ClearSite();
    if (RTS()) A.Side = A.InitialSide;
}

void FBattle::PushEnemies(int32 Side, int32 Center)
{
    // Sort front to back in the direction of travel so moving one group can free a full hex.
    TArray<int32> Targets;
    const int32 Home = Castle[1 - Side];
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        const auto& U = Army[I];
        if (U.Side != Side && U.HP > 0 && !U.Invincible(Tick) && InArea(U, Center, 1))
            Targets.Add(I);
    }
    Targets.StableSort([&](int32 A, int32 B) { return Distance(Army[A].Cell, Home) < Distance(Army[B].Cell, Home); });
    for (int32 Index : Targets)
    {
        auto& U = Army[Index];
        const bool Flying = Cards[U.Card].Spec(U.Form).Flying && !U.Petrified(Tick);
        const int32 D = Distance(U.Cell, Home);
        const int32* Next = Tiles[U.Cell].Adjacent.FindByPredicate([&](int32 Cell)
        {
            FIntPoint P;
            return Distance(Cell, Home) < D && Tiles[Cell].CanStand(U.Side, Flying, Cell == U.Next ? -1 : 0) &&
                   (!RTS() || FindFoot(Cell,Cards[U.Card].Spec(U.Form),P,Index));
        });
        if (!Next) continue;
        Relocate(U, *Next);
        U.AI.NextDecision = INDEX_NONE;
    }
    CheckLinks();
}

bool FBattle::TeleportHome(int32 Side, int32 Center, bool White, int32 Start)
{
    const int32 Team = White ? Side : 1 - Side;
    const int32 Home = Castle[Team];
    bool Moved = false;
    // Each soldier is visited once, even when a landing overlaps the targeted area.
    for (auto& U : Army)
    {
        if (U.OnTower() || U.Side != Team || U.HP <= 0 || !InArea(U, Center, 1)) continue;
        const bool Flying = Cards[U.Card].Spec(U.Form).Flying && !U.Petrified(Tick);
        const int32 Current = Distance(Home, U.Cell);
        if (Current <= 1) continue;
        int32 Best = INDEX_NONE, BestDistance = Current, Load = MAX_int32, Lane = MAX_int32;
        // Spread arrivals out. With equal distance and load prefer the castle's
        // own lane so the building doesn't hide the first arrivals behind it.
        for (int32 N = 0; N < Tiles.Num(); ++N)
        {
            const int32 I = Team ? Tiles.Num() - 1 - N : N;
            const int32 Reserved = I == U.Next ? -1 : 0;
            if (!Tiles[I].CanStand(Team, Flying, Reserved)) continue;
            const int32 D = Distance(Home, I), Count = Tiles[I].Count[Team] + Reserved;
            if (D >= Current || D > BestDistance) continue;
            const int32 Offset = Horizontal ? FMath::Abs(I / Cols - Home / Cols) : FMath::Abs(I % Cols - Home % Cols);
            if (D == BestDistance && (Count > Load || (Count == Load && Offset >= Lane))) continue;
            Best = I;
            BestDistance = D;
            Load = Count;
            Lane = Offset;
            if (D == 1 && !Load && !Lane) break;
        }
        if (Best == INDEX_NONE) continue;
        Teleports.Add({U.Serial, U.Cell, U.Next, Best, Start, U.Progress, INDEX_NONE, Center, U.Slot, White, Home});
        Relocate(U, Best);
        U.TeleportedAt = Start;
        U.AI.NextDecision = INDEX_NONE;
        Moved = true;
    }
    if (Moved) CheckLinks();
    return Moved;
}

int32 FBattle::PickBombardCell(int32 Side)
{
    // One chance per cell, regardless of stack size. Incoming reservations don't count.
    TArray<int32> Candidates;
    Candidates.Reserve(Tiles.Num());
    int32 Best = 0;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const auto& T = Tiles[I];
        if (T.Site == ESite::Castle) continue;
        const bool HasTroops = T.Occupants.ContainsByPredicate([this](int32 Id) { return Army[Id].HP > 0 && !Army[Id].OnTower(); });
        const int32 Priority = HasTroops ? 2 : (T.Site == ESite::Tower && T.HP > 0 ? 1 : 0);
        if (Priority > Best)
        {
            Candidates.Reset();
            Best = Priority;
        }
        if (Priority == Best) Candidates.Add(I);
    }
    return Candidates[BattleRandom::Index(Hands[Side].Random, Candidates.Num())];
}

void FBattle::TickHandEffects()
{
    for (int32 Side : {0, 1})
    {
        auto& Hand = Hands[Side];
        if (!Hand.WheelSpins.IsEmpty() && Tick >= Hand.WheelSpins[0].Start + FWheelSpin::Duration)
            Hand.WheelSpins.RemoveAt(0, 1, EAllowShrinking::No);
        // Preserve order within each pool without blocking the other pool's pending prizes.
        for (int32 I = 0; I < Hand.Gifts.Num();)
        {
            if (GrantReward(Side, Hand.Gifts[I]) >= 0)
                Hand.Gifts.RemoveAt(I, 1, EAllowShrinking::No);
            else
                ++I;
        }
    }
    HandZones.RemoveAll([&](const FHandZone& Zone)
    {
        const int32 Age = Tick - Zone.Start;
        // The last pulse belongs to the expiry tick. Heal checks missing HP and anti-healing at each pulse.
        if (Zone.Effect == ESpecialEffect::Totem && Age > 0 && Tick <= Zone.End && Age % BattleTime::Hz == 0)
            for (auto& U : Army)
                if (U.Side == Zone.Side && U.HP > 0 && InArea(U, Zone.Cell, 1))
                    Heal(U, MaxHP(U) * Zone.Power / 100);
        return Tick >= Zone.End;
    });
}

bool FBattle::AttackDecoy(FSoldier& U)
{
    // Taunt overrides the brain directly, bypassing the normal immunity check for hostile skills.
    if (U.OnTower()) return false;
    const FHandZone* Best = nullptr;
    FFixed Range = MAX_int32;
    for (const auto& Zone : HandZones)
    {
        if (Zone.Effect != ESpecialEffect::Decoy || Zone.Side == U.Side || Tick < Zone.Start || Tick >= Zone.End) continue;
        const FFixed D = RTS() ? ToCell(U,Zone.Cell) : FFixed(Distance(U.Cell, Zone.Cell));
        if (D <= Zone.Power && D < Range) { Best = &Zone; Range = D; }
    }
    if (!Best) return false;
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    U.AI.NextDecision = INDEX_NONE;
    U.AimCell = Best->Cell;
    if (U.Next >= 0)
    {
        AdvanceLeg(U, {});
        return true;
    }
    // Like a building, the puppet can be struck from an adjacent tile. It never captures or blocks a cell.
    if (Range > FMath::Max(FFixed(1), Spec.Range))
    {
        if (RTS()) { WalkTo(U, {EAIIntent::Move}, Best->Cell); return true; }
        const int32 Step = Route(U, Best->Cell, 1, true);
        if (Step >= 0 && !MovementLocked(U) && Spec.Speed > 0)
        {
            U.Next = Step;
            ++Tiles[Step].Count[U.Side];
        }
        return true;
    }
    if (U.Cooldown <= 0 && !U.Recovery)
    {
        U.InterruptCharge();
        U.Cooldown = Spec.Interval;
        U.AttackAge = 0;
        U.Recovery = Spec.RecoveryTicks(U.Form, false);
        Impact({Tick, U.Cell, Best->Cell, 0, false}, &U);
    }
    return true;
}

void FBattle::RememberLoss(const FSoldier& U)
{
    // Undead don't leave bodies for necromancy, but they are eligible for this card.
    auto& History = RecentLosses[U.Side];
    History.Add({U.Side, U.Card, U.Cell, INDEX_NONE, U.Form, INDEX_NONE, U.PossessedAt,
                 U.Stars(Cards[U.Card]), U.Serial});
    if (History.Num() > 3) History.RemoveAt(0, 1, EAllowShrinking::No);
}

int32 FBattle::ReturnFallen(int32 Side, const FSpecialCard& Rule, int32 Start, bool Preview)
{
    auto& History = RecentLosses[Side];
    int32 Count = 0;
    for (int32 I = History.Num() - 1; I >= 0 && Count < Rule.Params[0]; --I)
    {
        const auto& F = History[I];
        const int32 Body = Fallen.IndexOfByPredicate([&](const FFallenUnit& Item) { return Item.Serial == F.Serial; });
        if (Cards[F.Card].LeavesCorpse && (Body < 0 || Fallen[Body].ReservedBy >= 0)) continue;
        const int32 At = RaiseCell(Side, F);
        if (At < 0) continue;
        if (Preview) return 1;
        Place(Side, At, F.Card, INDEX_NONE, F.Form, F.HandStars);
        auto& U = Army.Last();
        U.RaisedAt = Start;
        U.ExpiresAt = Start + Rule.Params[2] * BattleTime::Hz;
        U.HP = MaxHP(U) * Rule.Params[1] / 100;
        OnRevived(U);
        U.RevealHealth(Tick);
        Revivals.Add({At, Tick, Side});
        if (Body >= 0) Fallen.RemoveAt(Body, 1, EAllowShrinking::No);
        History.RemoveAt(I, 1, EAllowShrinking::No);
        ++Count;
    }
    return Count;
}
}
