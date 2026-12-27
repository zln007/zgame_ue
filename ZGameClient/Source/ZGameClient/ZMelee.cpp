#include "ZTable.h"
#include "ZCourtyard.h"

namespace ZGame
{
FVector FMeleeStance::Offset(int32 NowMs) const
{
    if (DurationMs <= 0 || NowMs >= StartMs + DurationMs)
        return Goal;
    return FMath::Lerp(Start, Goal, FMath::SmoothStep(0., double(DurationMs), double(NowMs - StartMs)));
}

void FMeleeStance::MoveTo(FVector Shift, int32 AtMs, int32 TimeMs, float Speed)
{
    if (Goal.Equals(Shift, .1))
        return;
    Start = Offset(AtMs);
    StartMs = AtMs;
    // A rear slot can be most of a tile away from the wall. Never compress
    // that distance into a short swing. SmoothStep peaks at 1.5x the mean.
    const double Distance = (Shift - Start).Size2D();
    DurationMs = Speed > 0 ? FMath::Max(TimeMs, FMath::CeilToInt(1000. * Distance / Speed)) : TimeMs;
    Goal = Shift;
}

namespace
{
// The attack crop is registered to the feet. Sample the leading opaque column at
// contact, once per swing, so a long spear and a short blade land at the same wall.
FVector2D WeaponTip(const FCard& Card, const FSoldier& U, const FImpact& Hit, float Scale, FMeleeView View)
{
    const auto& Body = Card.Spec(U.Form);
    const FVector2D Default(30 * Scale, 16 * Scale);
    if (!View.Art || Body.Frames[2].IsEmpty())
        return Default;
    const auto* Motion = Card.Motion(U.Side, U.Form);
    const int32 Ms = Hit.DelayMs;
    const int32 Start = U.MotionMs(Hit.Tick);
    const FUnitFrame Frame = Body.Sample(U, false, 0, Start + Ms, Ms);
    const FString Key = Motion ? Motion->Sample(false, Ms, 0).Key : Body.FrameKey(Frame.Track, Frame.Index);
    const auto* R = View.Art->Find(Key);
    if (!R || R->Opaque.IsEmpty())
        return Default;
    const int32 Width = R->Size.X, Height = R->Size.Y;
    const auto Center = R->Offset.Get(Body.Origin(Frame.Track));
    const double Pivot = Body.Id == 2007 ? 52. : 38.;
    for (int32 X = Width - 1; X >= 0; --X)
        for (int32 Y = Height - 1; Y >= 0; --Y)
            if (R->Opaque[Y * Width + X])
            {
                const double Reach = Center.X + (X + 1 - Width * .5) / R->Density;
                const double Rise = Pivot + Center.Y + (Height * .5 - Y - .5) / R->Density;
                if (Rise < 0 || Rise > 54)
                    continue; // Ignore floor trails and high wing tips.
                return FVector2D(FMath::Clamp(Reach, 20., 58.), Rise) * Scale;
            }
    return Default;
}

// Limit the foot to the soldier's hex, even when attacking a narrow tower from a rear slot.
FVector InsideCell(FVector P)
{
    P.Y = FMath::Clamp(P.Y, -53., 53.);
    const double Depth = 62. - FMath::Abs(P.Y) * (98. / 168.);
    P.X = FMath::Clamp(P.X, -Depth, Depth);
    return P;
}

FVector AtWall(const FBattle& G, const FTile& Tile, FVector Delta, FVector Base, FVector2D Tip,
               FMeleeView View, FVector2D& Wall)
{
    const auto* Facade = View.Art ? View.Art->Find(AbbeySite(G, Tile)) : nullptr;
    const bool Portal = Tile.Site == ESite::Tower && G.TowerStats.IsValidIndex(Tile.Tower) && G.TowerStats[Tile.Tower].Portal();
    const auto Layout = AbbeyLayout(Tile, View.Column, Facade ? Facade->BuildingBodyFraction : 1.f, 1.f, Portal);
    const double Sign = Delta.Y < Base.Y ? -1. : 1.;
    const bool Diagonal = FMath::Abs(Delta.X) > 50;
    // Preserve the slot's depth along a straight wall. Fan out on the near half
    // of a diagonal edge rather than stacking everyone's feet at its midpoint.
    FVector Foot = Base;
    if (Diagonal)
        Foot.X = Delta.X * .43 + Base.X * .38;
    const double Rise = Tip.Y + (Foot.X - Delta.X + 32) * View.DepthScale + Base.Z - Delta.Z - 1;
    Wall.Y = FMath::Clamp(Rise, 6., Layout.Canvas * .7);
    double Radius = Layout.Width * .43;
    if (Facade && !Facade->WallEdges.IsEmpty())
    {
        const int32 Row = FMath::FloorToInt((248. / 256. - Wall.Y / Layout.Canvas) * Facade->WallEdges.Num());
        if (Facade->WallEdges.IsValidIndex(Row))
        {
            const auto Edge = Facade->WallEdges[Row];
            const double Width = Facade->Size.X;
            if (Edge.X <= Edge.Y)
            {
                const bool Left = (Sign > 0) != (Tile.Side != 0);
                Radius = Layout.Canvas * (Left ? .5 - Edge.X / Width : (Edge.Y + 1) / Width - .5);
            }
        }
    }
    Wall.X = -Sign * Radius;
    // Retain a stagger between front and rear files even if all five have
    // identical weapons. No sorting by occupants, which would move survivors.
    const double Stagger = FMath::Clamp((FMath::Abs(Base.Y) - 27.) * .5, -9., 6.);
    const double Gap = Radius + Tip.X - 3. + Stagger;
    Foot.Y = Delta.Y - Sign * Gap;
    if (Diagonal && !FMath::IsNearlyZero(Delta.Y))
        Foot.Y = FMath::Lerp(Foot.Y, Base.Y, .28);
    return InsideCell(Foot) - Base;
}
}

void FMarch::Engage(const FBattle& G, const TArray<FVector>& Centers, FMeleeView View)
{
    // The decision can change during cooldown. Use the actual impact, including
    // its serial, even if the target was killed and Army was compacted this tick.
    TArray<const FImpact*, TInlineAllocator<128>> Swings;
    Swings.AddZeroed(Poses.Num());
    for (const auto& E : G.Impacts)
    {
        if ((!E.Melee && !G.RTS()) || E.MageHit != EMageHit::None || E.Blast || !Centers.IsValidIndex(E.To))
            continue;
        const auto* I = BySerial.Find(E.Source);
        if (!I || E.Tick <= Poses[*I].Melee.StrikeTick || E.From != G.Army[*I].Cell)
            continue;
        const auto& U = G.Army[*I];
        if (FMath::RoundToInt(U.AttackAge * BattleTime::Hz) != G.Tick - E.Tick ||
            E.Tick < U.PossessedAt || E.Tick < U.TeleportedAt)
            continue;
        // Cleave produces several impacts. Prefer the primary victim.
        auto& Swing = Swings[*I];
        if (!Swing || E.Tick > Swing->Tick || E.Target == U.AI.Plan.Target.Id)
            Swing = &E;
    }
    for (int32 I = 0; I < Poses.Num(); ++I)
    {
        auto& P = Poses[I];
        auto& M = P.Melee;
        const auto& U = G.Army[I];
        M.ClockMs = U.MotionMs(G.Tick);
        M.Frozen = U.Frost.Disabled(G.Tick);
        if (M.Frozen)
            continue;
        if (P.Free)
        {
            // Keep the simulation foot planted. Two enemies can be in the same
            // square or have passed each other, so team and cell cannot give facing.
            const auto* Hit = Swings[I];
            if (P.Moving() || (!Hit && U.Recovery == 0))
                M.Cell = INDEX_NONE;
            if (P.Moving()) continue;
            const int32 Aim = Hit ? Hit->To : U.AimCell;
            if (!Centers.IsValidIndex(Aim)) continue;
            const auto& Plan = U.AI.Plan.Target;
            const int32 Victim = Hit ? Hit->Target :
                (Plan.Kind == EAITarget::Unit ? Plan.Id : INDEX_NONE);
            const FSoldier* Target = nullptr;
            if (Victim != INDEX_NONE)
            {
                if (const auto* J = BySerial.Find(Victim))
                    Target = &G.Army[*J];
                else if (Hit)
                    if (const auto* Death = G.Deaths.FindByPredicate(
                        [&](const FUnitDeath& D) { return D.Unit.Serial == Victim; }))
                        Target = &Death->Unit;
            }
            const auto Delta = (Target ? G.FeetXY(*Target) : G.CenterXY(Aim)) - G.FeetXY(U);
            const int32 Across = G.Horizontal ? Delta.X : -Delta.Y;
            if (Across != 0)
                P.Mirrored = Across < 0;
            // A change of target during recovery cannot reverse the swing.
            if (Hit || U.AttackAge == 0)
                P.AttackMirrored = P.Mirrored;
            if (!Hit) continue;
            M.StrikeTick = Hit->Tick;
            if (Hit->Melee)
            {
                M.Cell = Aim;
                M.Target = Victim;
                if (Victim == INDEX_NONE && G.Tiles[Aim].Site != ESite::Empty)
                {
                    const auto Tip = WeaponTip(G.Cards[U.Card], U, *Hit, P.Size() * View.UnitScale, View);
                    AtWall(G, G.Tiles[Aim], Centers[Aim] - Centers[U.Cell], P.EndFoot - Centers[U.Cell], Tip, View, M.Wall);
                }
            }
            continue;
        }
        if (P.OnEdge())
        {
            // Travel starts at the planted foot and converges on the reserved
            // destination along the whole edge. Never snap back before running.
            M.Goal = M.Offset(M.ClockMs);
            M.DurationMs = 0;
            M.Cell = INDEX_NONE;
            continue;
        }
        const auto* Hit = Swings[I];
        const auto& Body = G.Cards[U.Card].Spec(U.Form);
        const float Speed = float(Body.Speed) * View.Column;
        if (!Hit)
        {
            if (M.Cell == INDEX_NONE)
                continue;
            const bool Active = M.Target >= 0 ? BySerial.Contains(M.Target) :
                G.Tiles[M.Cell].Site != ESite::Empty && G.Tiles[M.Cell].BuiltTick <= M.StrikeTick;
            if (!U.Recovery && (!Active || U.AimCell != M.Cell || U.Petrified(G.Tick)))
            {
                M.MoveTo(FVector::ZeroVector, M.ClockMs, 160, Speed);
                M.Cell = INDEX_NONE;
            }
            continue;
        }
        M.StrikeTick = Hit->Tick;
        M.Cell = Hit->To;
        M.Target = Hit->Target;
        const FVector Base = FMarchPose::StandingOffset(U.Side, P.Slot);
        const FVector Delta = Centers[M.Cell] - Centers[U.Cell];
        auto Tip = WeaponTip(G.Cards[U.Card], U, *Hit, P.Size() * View.UnitScale, View);
        if (Body.Flying && !Body.Angel.Enabled())
            Tip.Y += 18;
        FVector Shift = FVector::ZeroVector;
        int32 ApproachMs = FMath::Min(170, Hit->DelayMs);
        if (M.Target < 0)
        {
            const auto& Tile = G.Tiles[M.Cell];
            if (Tile.Site != ESite::Empty && Tile.BuiltTick <= M.StrikeTick)
            {
                Shift = AtWall(G, Tile, Delta, Base, Tip, View, M.Wall);
                P.AttackMirrored = P.Mirrored = Delta.Y < Base.Y + Shift.Y;
            }
        }
        else
        {
            const auto* J = BySerial.Find(M.Target);
            // A lethal blow must finish in its current stance. An already
            // removed unit's simulation slot may belong to another soldier.
            if (!J)
                continue;
            const auto& V = G.Army[*J];
            const int32 Slot = Poses[*J].Moving() && Poses[*J].To == V.Cell ?
                Poses[*J].Destination : Poses[*J].Slot;
            FVector Opponent = Centers[V.Cell] + FMarchPose::StandingOffset(V.Side, Slot);
            if (V.HoldEdge && Poses[*J].OnEdge())
                Opponent = Poses[*J].Foot(Centers, V, 1.f, true);
            // Both participants close half the gap in a duel. Only the attacker
            // steps up to a stationary ranged target. Never push the victim.
            const auto* Counter = Swings[*J];
            const bool Trading = V.Cell == U.Cell && V.Next < 0 && G.AttackRange(V) <= 0 &&
                (Counter ? Counter->Target >= 0 : V.AimCell == U.Cell);
            if (Trading && Counter && Counter->Target == U.Serial)
                ApproachMs = FMath::Min(ApproachMs, Counter->DelayMs);
            // A later counterattack must account for the first attacker's full
            // approach. Splitting the original gap again makes the two overlap.
            const auto& Other = Poses[*J].Melee;
            const bool Committed = !Counter && Other.Cell == U.Cell && Other.Target == U.Serial;
            const bool Split = Trading && !Committed;
            if (!Split && V.Next < 0 && !Counter)
                Opponent += Other.Goal;
            const FVector Gap = Opponent - Centers[U.Cell] - Base;
            const double Share = Split ? .5 : 1.;
            const double Reach = FMath::Clamp(Tip.X + 9., 37., 57.);
            Shift.Y = FMath::Sign(Gap.Y) * FMath::Max(0., FMath::Abs(Gap.Y) - Reach) * Share;
            Shift.X = FMath::Sign(Gap.X) * FMath::Max(0., FMath::Abs(Gap.X) - 22.) * Share * .78;
            Shift = InsideCell(Base + Shift) - Base;
            if (!FMath::IsNearlyZero(Gap.Y))
                P.AttackMirrored = P.Mirrored = Gap.Y < 0;
        }
        // Both death knight swings are planted. Keep the facing and wall hit
        // point calculated above, without translating the horse under the blade.
        if (Body.Id != 2007)
            M.MoveTo(Shift, M.ClockMs - (G.Tick - Hit->Tick) * BattleTime::Ms, ApproachMs, Speed);
    }
}
} // namespace ZGame
