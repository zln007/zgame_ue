#include "ZMarch.h"
#include "ZCampGate.h"

namespace ZGame
{
namespace
{
// Lateral distance from the center line and depth relative to the lead soldier.
// Each side owns its half from the start, even before the other side reserves this cell.
// A conversion can add up to five bodies to a full tile without displacing existing soldiers.
const FVector2D Formation[] = {{27, 0}, {45, 30}, {10, -30}, {45, -20}, {10, 42},
                               {26, -46}, {10, 13}, {48, 5}, {27, 49}, {29, 24}};

// Approximate ground travel of a complete run loop, in the artwork's 1x design pixels.
// The short boot cycles, gallop and two long steps of the zombie king have different reaches.
float StrideLength(const FCard& Card, const FSoldier& U)
{
    switch (Card.Id)
    {
    case 1001: // Infantry
    case 1002: // Pikeman
        return 34.f;
    case 1006: // Cavalry
        return 80.f;
    case 2007:
        // Planted fore / hind sweeps in the two registered 700 ms gallops.
        // Base: 15.1 units over 205 ms. Advanced: 12.1 units over 150 ms.
        return U.Form == EUnitForm::Advanced ? 56.f : 52.f;
    case 2002:
        return Card.Motion(U.Side, U.Form) ? 78.f : 36.f;
    case 1005:
    case 2005:
    case 2006:
        return 48.f;
    default:
        return 40.f;
    }
}

int32 Claim(uint16& Mask, int32 Preferred)
{
    if (Preferred < 0 || (Mask & (1 << Preferred)))
    {
        Preferred = 0;
        while (Preferred < UE_ARRAY_COUNT(Formation) && (Mask & (1 << Preferred)))
            ++Preferred;
    }
    if (Preferred == UE_ARRAY_COUNT(Formation))
        return 0; // Synthetic stress-test armies may exceed the normal cell capacity.
    Mask |= 1 << Preferred;
    return Preferred;
}
}

void FRunHeights::Measure(const TArray<FVector2D>& BodyAndFoot)
{
    Lift.Reset();
    if (BodyAndFoot.Num() < 2)
        return;
    FVector2D Low = BodyAndFoot[0];
    for (const auto& P : BodyAndFoot)
        Low = Low.ComponentMin(P);
    // A low-hanging prop can be below the foot anchor. It is not a reliable contact point.
    if (Low.Y < 0)
        return;
    for (const auto& P : BodyAndFoot)
    {
        // Only remove the rise shared by the body and the lowest boot. Keep leg articulation.
        Lift.Add(FMath::Min(6., (P - Low).GetMin()));
    }
    float Before = 0, After = 0;
    for (int32 I = 0; I < Lift.Num(); ++I)
    {
        const int32 J = (I + 1) % Lift.Num();
        const float Jump = BodyAndFoot[I].X - BodyAndFoot[J].X;
        Before = FMath::Max(Before, FMath::Abs(Jump));
        After = FMath::Max(After, FMath::Abs(Jump - Lift[I] + Lift[J]));
    }
    if (Before < 2.f || After >= Before)
        Lift.Reset();
}

float FRunHeights::Offset(float Phase, int32 Index, const TArray<int32>& Ends) const
{
    if (!Lift.IsValidIndex(Index) || Lift.Num() != Ends.Num())
        return 0;
    const int32 Start = Index ? Ends[Index - 1] : 0;
    const float T = (Phase * Ends.Last() - Start) / (Ends[Index] - Start) - .5f;
    const int32 Neighbor = (Index + (T < 0 ? Lift.Num() - 1 : 1)) % Lift.Num();
    // Interpolate between the pose centers. Both sides of a frame cut meet at the same height.
    const float Rise = FMath::Lerp(Lift[Index], Lift[Neighbor], FMath::SmoothStep(0.f, 1.f, FMath::Abs(T)));
    return .4f * Rise - Lift[Index];
}

void FMarch::Reset()
{
    Tick = INDEX_NONE;
    BySerial.Reset();
    CannonFeet.Reset();
    Poses.Reset();
    Previous.Reset();
}

void FAngelStance::Advance(int32 ClockMs, int32 AttackMs, int32 DurationMs, bool Interrupted)
{
    constexpr int32 ReadyMs = 2000;
    if (Interrupted)
    {
        if (Ready(ClockMs))
            RiseMs = ClockMs;
        return;
    }
    if (AttackMs < 0 || AttackMs >= DurationMs)
        return;
    const int32 Start = ClockMs - AttackMs;
    // A follow-up swing extends the grounded interval without replaying the descent.
    if (RiseMs == INDEX_NONE || Start > RiseMs)
        LandMs = Start - FMath::RoundToInt(LandDurationMs * Drop(Start));
    RiseMs = Start + DurationMs + ReadyMs;
}

float FAngelStance::Drop(int32 ClockMs) const
{
    if (RiseMs == INDEX_NONE)
        return 0.f;
    const float Down = FMath::Clamp(float(FMath::Min(ClockMs, RiseMs) - LandMs) / LandDurationMs, 0.f, 1.f);
    const float Up = float(FMath::Max(0, ClockMs - RiseMs)) / RiseDurationMs;
    return FMath::Max(0.f, Down - Up);
}

void FMarch::Advance(const FBattle& G, const TArray<FVector>& Centers, FMeleeView View)
{
    const bool SameTick = Tick == G.Tick;
    const bool NewStep = Tick >= 0 && Tick + 1 == G.Tick;
    if (SameTick && Poses.Num() == G.Army.Num())
        return;
    Swap(Previous, Poses);
    // Engage indexed the last completed poses by serial. A replay seek drops that history.
    if (!SameTick && Tick + 1 != G.Tick) // Countdown poses also advance on negative ticks.
    {
        BySerial.Reset();
        CannonFeet.Reset();
    }
    Tick = G.Tick;
    Poses.Reset(G.Army.Num());
    Slots.Reset();
    Slots.AddZeroed(G.Tiles.Num() * CombatSides);

    // Keep all existing reservations first, including a moving unit's destination.
    // Deaths and array compaction cannot reorder the other soldiers in a cell.
    for (const auto& U : G.Army)
    {
        auto& P = Poses.AddDefaulted_GetRef();
        P.Serial = U.Serial;
        P.From = U.Cell;
        P.To = U.Next;
        P.Holding = U.HoldEdge && P.OnEdge();
        P.CampEdge = U.LeavingCamp && P.OnEdge();
        const auto* Index = BySerial.Find(U.Serial);
        const auto* Old = Index && U.TeleportedAt != G.Tick && U.PossessedAt != G.Tick ? &Previous[*Index] : nullptr;
        // Preserve the rendered takeoff point even for a blink in the middle of a stride.
        // A replay can start between release and landing, with no previous pose to sample.
        if (U.TeleportedAt >= 0 && G.Cards[U.Card].Oni.Enabled())
        {
            const auto* Warp = G.Teleports.FindByPredicate([&](const FTeleport& W)
                { return W.BlinkSlot >= 0 && W.Target == U.Serial && W.Tick == U.TeleportedAt && W.To == U.Cell; });
            if (Warp)
            {
                P.BlinkTick = Warp->Tick;
                if (Old && Old->BlinkTick == P.BlinkTick)
                    P.BlinkFrom = Old->BlinkFrom;
                else if (Index && NewStep && Warp->Tick == G.Tick)
                    P.BlinkFrom = Previous[*Index].Foot(Centers, U, 1.f, false);
                else
                {
                    FMarchPose Start;
                    Start.From = Warp->From;
                    Start.To = Warp->Next;
                    Start.Slot = Start.Destination = Warp->BlinkSlot;
                    Start.Begin = Start.End = float(Warp->Progress);
                    P.BlinkFrom = Start.Foot(Centers, U, 0.f, false);
                }
            }
        }
        // An arrival pose spans exactly one tick. Reusing a completed leg would mask idle and attack forever.
        const bool Arrived = Old && Old->To == U.Cell && Old->End < 1 && U.Next < 0;
        P.Mirrored = Old ? Old->Mirrored : U.Side == 1;
        P.AttackMirrored = Old ? Old->AttackMirrored : P.Mirrored;
        // Stagger identical units without consuming simulation randomness.
        P.Phase = Old ? Old->RunPhase(1) : FMath::Frac(FMath::Max(0, U.Serial) * .618034f);
        // Show real recruits and card deployments only, never GM, resurrection or possession.
        const bool FromCard = U.HandStars >= 0 && U.ConvertedAt < 0 && U.SummonedAt < 0 && U.PossessedAt < 0 && U.TeleportedAt < 0;
        // A teleport invalidates the walking leg (Old), but the serial is already on the board.
        // Never send that unit back through the doorway when starting a new leg.
        if (!Index && NewStep && U.Serial != INDEX_NONE && (U.Home != INDEX_NONE || FromCard) && !U.AI.Revived)
            P.SpawnTick = G.Tick;
        if (Old)
        {
            if (Old->From == U.Cell || Arrived)
                P.Melee = Old->Melee;
            if (Old->SpawnTick != INDEX_NONE)
            {
                const int32 Id = U.Home != INDEX_NONE || U.SpawnCamp != INDEX_NONE ? G.Cards[U.Card].Id : INDEX_NONE;
                if (Old->SpawnAgeMs(G.Tick * BattleTime::Ms) < CampArrivalDuration(Id))
                {
                    P.SpawnTick = Old->SpawnTick;
                    P.SpawnPoint = Old->SpawnPoint;
                }
            }
            if (Old->To == U.Cell)
                P.Slot = Old->Destination;
            else if (Old->From == U.Cell)
                P.Slot = Old->Slot;
            if (P.Slot >= 0)
                Slots[CombatSides * U.Cell + U.Side] |= 1 << P.Slot;
            if (U.Next >= 0 && Old->To == U.Next)
            {
                P.Destination = Old->Destination;
                Slots[CombatSides * U.Next + U.Side] |= 1 << P.Destination;
            }
            // GM can add soldiers between two renders, even while paused.
            if (SameTick)
            {
                P = *Old;
                continue;
            }
        }
        if (Arrived)
        {
            // Finish the step during the route decision interval. No idle pose between two legs.
            P.From = Old->From;
            P.CampEdge = Old->CampEdge;
            P.To = U.Cell;
            P.Destination = P.Slot;
            P.Slot = Old->Slot;
            P.Begin = Old->End;
            P.End = 1;
        }
        else if (P.CampEdge)
        {
            // The simulation owns the first edge, including pauses and speed changes.
            P.Begin = Old && Old->To == U.Next ? Old->End : float(U.Progress);
            P.End = float(U.Progress);
            P.Holding = P.Begin == P.End;
        }
        else if (P.OnEdge())
        {
            P.Begin = Old && Old->To == U.Next ? Old->End : float(U.Progress);
            const float Delta = float(G.Cards[U.Card].Spec(U.Form).Speed * G.MoveRate(U) * BattleTime::FixedStep);
            // Redistribute only the remaining distance if the rate changes.
            // Include the arrival interval, and never extrapolate past the next center.
            const int32 Steps = Delta > 0 ? FMath::Max(1, FMath::CeilToInt((1 - float(U.Progress)) / Delta - .00001f)) : 0;
            P.End = Steps > 0 ? P.Begin + (1 - P.Begin) / (Steps + 1) : P.Begin;
        }
        const auto& Card = G.Cards[U.Card];
        P.FormScale = Card.BattleScale(U.Side, U.Form);
        if (Card.Id == 1008)
        {
            const auto& Attack = Card.Spec(Card.BattleForm(U.Side, U.Form)).Frames[2];
            if (Old)
                P.Angel = Old->Angel;
            const int32 Age = FMath::RoundToInt(U.AttackAge * 1000) + (U.Frost.Frozen(G.Tick) ? BattleTime::Ms : 0);
            if (!Attack.IsEmpty())
                P.Angel.Advance(U.MotionMs(G.Tick), Age, Attack.Last(), P.Moving() || U.Angel.Slot != 0);
        }
        if (!P.Moving() && Centers.IsValidIndex(U.AimCell))
        {
            const double Y = P.Holding ? FMath::Lerp(Centers[P.From].Y, Centers[P.To].Y, P.Begin) : Centers[U.Cell].Y;
            const double Across = Centers[U.AimCell].Y - Y;
            if (U.AimCell == U.Cell && !P.Holding)
                P.Mirrored = U.Side == 1; // Same-cell formations stand on opposite sides.
            else if (!FMath::IsNearlyZero(Across))
                P.Mirrored = Across < 0;
            // A new target in cooldown must not flip an unfinished strike or its contact effect.
            if (!Old || U.AttackAge == 0)
                P.AttackMirrored = P.Mirrored;
        }
    }
    for (int32 I = 0; I < Poses.Num(); ++I)
    {
        auto& P = Poses[I];
        const auto& U = G.Army[I];
        const int32 Side = U.Side;
        if (P.Slot < 0)
            P.Slot = Claim(Slots[P.From * CombatSides + Side], 0);
        if (P.OnEdge() && P.Destination < 0)
            P.Destination = Claim(Slots[P.To * CombatSides + Side], P.Slot < 5 ? P.Slot : 0);
        if (P.SpawnTick != INDEX_NONE && P.SpawnTick == G.Tick && !SameTick)
            P.SpawnPoint = P.Foot(Centers, U, 0, G.Cards[U.Card].Flying);
    }
    Engage(G, Centers, View);
    // Sample the same moving foot as the sprite at contact, even if no render occurs
    // on that tick. Leave the blast on the paving as the soldier walks away.
    const int32 NowMs = Tick * BattleTime::Ms;
    for (auto It = CannonFeet.CreateIterator(); It; ++It)
        if (NowMs >= It.Key().Y + CannonFadeMs) It.RemoveCurrent();
    for (const auto& Cue : G.TowerCues)
    {
        if (Cue.TowerId / 100 != 2 || Cue.Skill || Cue.Target < 0) continue;
        const int32 Contact = Cue.StartMs + Cue.FlightMs();
        const FIntPoint Key(Cue.Target, Contact);
        if (Contact >= NowMs + BattleTime::Ms || Contact + CannonFadeMs <= NowMs || CannonFeet.Contains(Key)) continue;
        if (const auto* I = BySerial.Find(Cue.Target))
        {
            const float Alpha = FMath::Max(0, Contact - NowMs) / float(BattleTime::Ms);
            CannonFeet.Add(Key, Poses[*I].Foot(Centers, G.Army[*I], Alpha, false));
        }
    }
    for (int32 I = 0; I < Poses.Num(); ++I)
    {
        auto& P = Poses[I];
        const auto& U = G.Army[I];
        if (P.Moving())
        {
            // Measure the same foot path as the renderer, including both formation slots.
            // Both board layouts use world Y for screen right. Ignore height and camera movement.
            const FVector Delta = P.Foot(Centers, U, 1, true) - P.Foot(Centers, U, 0, true);
            const double Distance = Delta.Size2D();
            if (FMath::Abs(Delta.Y) > .08 * Distance)
                P.Mirrored = Delta.Y < 0;
            const auto& Card = G.Cards[U.Card];
            if (Card.Id == 2007 && Distance > UE_SMALL_NUMBER)
            {
                // The cels are side-on. Follow horizontal travel on diagonals,
                // retaining a cadence for movement straight into the screen.
                const double Across = FMath::Max(FMath::Abs(Delta.Y), Distance * .6);
                const float Scale = P.Size() * FMath::Max(View.UnitScale, .01f);
                P.Cycles = Across / (Scale * StrideLength(Card, U));
                P.HoofStride = Delta.Y / (P.Cycles * Scale);
            }
            else if (!Card.Flying)
                P.Cycles = Distance / (P.Size() * StrideLength(Card, U));
        }
    }
}

float FMarchPose::HoofOffset(float AtPhase, int32 Index, const TArray<int32>& Ends) const
{
    if (!HoofStride || Index == GatheredPose || !Ends.IsValidIndex(Index) || Ends.Last() <= 0)
        return 0.f;
    // Register each drawing at its exposure centre. Counter the motion within
    // this exposure only, never accumulating offsets across cuts or turns.
    const int32 Start = Index ? Ends[Index - 1] : 0;
    const float Center = (Start + Ends[Index]) * .5f / Ends.Last();
    return FMath::Clamp((Center - AtPhase) * HoofStride, -3.25f, 3.25f);
}

FVector FMarchPose::StandingOffset(int32 Side, int32 Slot)
{
    const auto& Offset = Formation[Slot >= 0 && Slot < UE_ARRAY_COUNT(Formation) ? Slot : 0];
    if (Side == NeutralSide) return FVector(Offset.Y + 6, Offset.X - Formation[0].X, 2);
    return FVector(Offset.Y - 6, Side ? Offset.X : -Offset.X, 2);
}

FVector FMarchPose::Foot(const TArray<FVector>& Centers, const FSoldier& Unit, float Alpha, bool Flying) const
{
    const double Progress = FMath::Lerp(Begin, End, Alpha);
    const auto& Start = Centers[From];
    const auto& Goal = OnEdge() ? Centers[To] : Start;
    const FVector Offset = StandingOffset(Unit.Side, Slot);
    const FVector Shift = OnEdge() ? FMath::Lerp(Offset, StandingOffset(Unit.Side, Destination), Progress) : Offset;
    auto P = FMath::Lerp(Start, Goal, Progress);
    if (OnEdge() && !Flying)
    {
        const FVector Path(Goal.X - Start.X, Goal.Y - Start.Y, 0);
        // Fade the formation offset at the endpoints so a wide formation always lands on its own terrace.
        const double Bias = FMath::Clamp(Shift.Dot(Path) / FMath::Max(1., Path.SizeSquared()), -.24, .24);
        const double Step = Progress + Bias * (4 * Progress * (1 - Progress));
        const double Rise = Goal.Z > Start.Z ? FMath::SmoothStep(.10, .50, Step) : FMath::SmoothStep(.50, .90, Step);
        P.Z = FMath::Lerp(Start.Z, Goal.Z, Rise);
    }
    const int32 Ms = Melee.ClockMs + (Melee.Frozen ? 0 : FMath::RoundToInt(Alpha * BattleTime::Ms));
    return P + Shift + Melee.Offset(Ms) * (1. - Progress);
}
}
