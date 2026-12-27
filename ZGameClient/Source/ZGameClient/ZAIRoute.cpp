#include "ZBattle.h"

namespace ZGame
{
const FAIProgram& FBattle::ProgramFor(int32 Side, int32 Card) const
{
    static const FAIProgram Neutral;
    if (Side == NeutralSide) return Neutral;
    const auto& C = Cards[Card];
    if (const auto* Override = Programs[Side].Find(C.Id))
        return *Override;
    return AI.Default(C.JobId);
}

FBattlePosition FBattle::UnitPosition(const FSoldier& U) const
{
    if (RTS())
    {
        const auto P = FeetXY(U);
        return {FFixed::FromRaw(P.X), FFixed::FromRaw(P.Y), 0};
    }
    const FBattlePosition A(Tiles[U.Cell].Cube);
    if (U.Next < 0) return A;
    const auto D = Tiles[U.Next].Cube - Tiles[U.Cell].Cube;
    return {A.X + D.X * U.Progress, A.Y + D.Y * U.Progress, A.Z + D.Z * U.Progress};
}

FFixed FBattle::Reach(const FSoldier& U, const FSoldier& Target) const
{
    const auto Delta = UnitPosition(U) - UnitPosition(Target);
    return RTS() ? Delta.Length() : Delta.GetAbsMax();
}

int32 FBattle::EngageCell(const FSoldier& U) const
{
    return U.HoldEdge && U.Next >= 0 && (U.Progress >= FFixed::Percent(50) || Tiles[U.Cell].Site != ESite::Empty) &&
           Tiles[U.Next].Site == ESite::Empty ? U.Next : U.Cell;
}

// One breadth-first traversal for both targeted attacks and movement orders.
// All parents of a node are visited before the node itself, so the best first step
// can be propagated without a second traversal or retaining a full path.
int32 FBattle::Route(const FSoldier& U, int32 Dest, FFixed Range, bool AllowPartial)
{
    if (RTS()) return Tiles.IsValidIndex(Dest) ? Dest : INDEX_NONE; // WalkTo resolves sub-cell waypoints.
    const bool Air = Cards[U.Card].Spec(U.Form).Flying;
    auto Screen2 = [&](int32 A, int32 B)
    {
        const int32 RA = A / Cols, RB = B / Cols;
        const int32 X = (A % Cols - B % Cols) * 112 + ((RA & 1) - (RB & 1)) * 56;
        return X * X + FMath::Square((RA - RB) * 66);
    };
    auto Straighter = [&](int32 A, int32 B)
    {
        const int32 D = Screen2(A, Dest) - Screen2(B, Dest);
        return D ? D < 0 : (U.Side ? A > B : A < B);
    };
    auto Better = [&](int32 A, int32 B)
    {
        if (B < 0 || Depth[A] != Depth[B])
            return B < 0 || Depth[A] < Depth[B];
        if (LoadCost[A] != LoadCost[B])
            return LoadCost[A] < LoadCost[B];
        const int32 D = Screen2(A, Dest) - Screen2(B, Dest);
        return D ? D < 0 : Screen2(A, U.Cell) < Screen2(B, U.Cell);
    };
    Queue.Reset();
    Queue.Add(U.Cell);
    Depth.Init(-1, Tiles.Num());
    LoadCost.SetNumUninitialized(Tiles.Num());
    FirstStep.SetNumUninitialized(Tiles.Num());
    Depth[U.Cell] = LoadCost[U.Cell] = 0;
    int32 End = -1, Partial = -1, Near = Distance(U.Cell, Dest);
    for (int32 K = 0; K < Queue.Num(); ++K)
    {
        const int32 At = Queue[K], D = Depth[At];
        if (End >= 0 && D > Depth[End])
            break;
        const auto& T = Tiles[At];
        if (D > 0 && T.Site == ESite::Empty)
        {
            const int32 Gap = Distance(At, Dest);
            if (Gap <= Range && Better(At, End))
                End = At;
            else if (AllowPartial && (Gap < Near || (Gap == Near && Partial >= 0 && Better(At, Partial))))
            {
                Partial = At;
                Near = Gap;
            }
        }
        if (End >= 0)
            continue;
        for (int32 I = 0; I < T.Adjacent.Num(); ++I)
        {
            const int32 N = T.Adjacent[U.Side ? T.Adjacent.Num() - 1 - I : I];
            const auto& Tile = Tiles[N];
            if ((Depth[N] >= 0 && Depth[N] != D + 1) || Tile.Count[U.Side] >= 5 ||
                (!Air && Tile.Terrain == 102) || (Tile.Site != ESite::Empty && (Tile.Side != U.Side || Tile.HP <= 0)))
                continue;
            const int32 Cost = LoadCost[At] + Tile.Count[U.Side], Step = D ? FirstStep[At] : N;
            if (Depth[N] < 0)
            {
                Depth[N] = D + 1;
                Queue.Add(N);
            }
            else if (Cost > LoadCost[N] || (Cost == LoadCost[N] && !Straighter(Step, FirstStep[N])))
                continue;
            FirstStep[N] = Step;
            LoadCost[N] = Cost;
        }
    }
    return End >= 0 ? FirstStep[End] : Partial >= 0 ? FirstStep[Partial] : INDEX_NONE;
}
}
