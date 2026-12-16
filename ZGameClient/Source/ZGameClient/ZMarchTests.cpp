#include "ZMarch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampArrivalTest, "ZGame.Landscape.CampArrival",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampArrivalTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 2;
        const int32 Home = G.Tiles[G.Castle[Side]].Adjacent[0], Card = G.Deck[Side][0];
        if (!G.GMBuild(Side, Home, ESite::Camp, Card).IsEmpty())
            return false;
        TArray<FVector> Centers;
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
            Centers.Emplace(0., 112. * I, 0.);
        FMarch View;
        View.Advance(G, Centers);
        auto& Camp = G.Tiles[Home];
        Camp.Timer = G.Cards[Card].Spawn;
        G.Step();
        View.Advance(G, Centers);
        if (!TestEqual(TEXT("Camp produced one unit"), G.Army.Num(), 1))
            return false;
        const auto Foot = View[0].Foot(Centers, G.Army[0], 0, false);
        TestTrue(TEXT("First foot starts the cue"), View[0].SpawnPoint.Equals(Foot) && View[0].SpawnTick == G.Tick);
        if (!G.GMSpawn(Side, Home, Card, false).IsEmpty())
            return false;
        View.Advance(G, Centers);
        TestTrue(TEXT("Paused GM placement neither starts nor restarts a cue"),
                 View[1].SpawnTick == INDEX_NONE && View[0].SpawnAgeMs(G.Tick * BattleTime::Ms + 25) == 25);
        const int32 Start = G.Tick;
        G.Cards[Card].Cap = 1;
        Camp.Timer = G.Cards[Card].Spawn;
        const int32 Expiry = FMath::DivideAndRoundUp(FMarchPose::SpawnDurationMs, BattleTime::Ms);
        for (int32 I = 1; I <= Expiry; ++I)
        {
            G.Step();
            View.Advance(G, Centers);
            if (!TestEqual(TEXT("Full camp does not emit"), G.Army.Num(), 2))
                return false;
            TestTrue(TEXT("Ring stays at its origin until expiry"), I == Expiry ? View[0].SpawnTick == INDEX_NONE :
                     View[0].SpawnTick == Start && View[0].SpawnPoint.Equals(Foot));
        }
        View.Reset();
        View.Advance(G, Centers);
        TestEqual(TEXT("Joining midway does not replay an old arrival"), View[0].SpawnTick, INDEX_NONE);
        G.Army[0].HP = 0;
        G.Step();
        View.Advance(G, Centers);
        TestTrue(TEXT("A replacement keeps its own origin after compaction"),
                 G.Army.Num() == 2 && View[0].SpawnTick == INDEX_NONE && View[1].SpawnTick == G.Tick);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRunHeightTest, "ZGame.Landscape.RunHeight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRunHeightTest::RunTest(const FString&)
{
    ZGame::FRunHeights Curve;
    // A six-pose stride with unequal holds. The torso still moves relative to the planted boot.
    const TArray<FVector2D> Heights = {{40, 6}, {35, 2}, {38, 4}, {41, 7}, {35, 2}, {37, 3}};
    const TArray<int32> Ends = {125, 208, 333, 458, 541, 666};
    Curve.Measure(Heights);
    for (int32 I = 0; I < Ends.Num(); ++I)
    {
        const int32 J = (I + 1) % Ends.Num();
        const float Cut = float(Ends[I]) / Ends.Last();
        const float A = Curve.Offset(Cut, I, Ends);
        const float B = Curve.Offset(J == 0 ? 0.f : Cut, J, Ends);
        TestTrue(TEXT("No abrupt vertical step, including the wrap to frame one"),
                 FMath::IsNearlyEqual(Heights[I].Y + A, Heights[J].Y + B, .001));
        TestTrue(TEXT("Torso jump reduced without flattening the pose"),
                 FMath::Abs(Heights[I].X + A - Heights[J].X - B) <= 2.01);
    }
    Curve.Measure({{37, 2}, {41, 2}, {36, 2}});
    TestTrue(TEXT("Leg bends with a planted foot are left alone"), Curve.Lift.IsEmpty());
    Curve.Measure({{37, 2}, {38, 3}, {37, 2}});
    TestTrue(TEXT("Small existing rises are left alone"), Curve.Lift.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFormationTest, "ZGame.Landscape.Formation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFormationTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    G.Start(G.MapFor(false), 312);
    G.Tick = 1;
    const TArray<FVector> Cells = {{0, 0, 0}, {0, 112, 4}};
    FMarch View;
    auto Advance = [&]()
    {
        ++G.Tick;
        G.IndexArmy();
        View.Advance(G, Cells);
    };
    auto Foot = [&](int32 I, float Alpha) { return View[I].Foot(Cells, G.Army[I], Alpha, false); };
    for (int32 Side : {0, 1})
    {
        View.Reset();
        G.Army.Reset();
        G.Army.Add_GetRef(FSoldier{Side, 0, 0, -1, 100}).Serial = 1;
        Advance();
        const FVector Anchor = Foot(0, 1);
        const float SoloSize = View[0].Size();
        auto CheckGuard = [&]()
        {
            Advance();
            for (int32 I = 0; I < G.Army.Num(); ++I)
                TestEqual(TEXT("Reservations, arrival, combat and departures keep the same unit size"),
                          View[I].Size(), SoloSize);
            TestTrue(TEXT("A standing guard keeps both feet planted across occupancy changes"),
                     !View[0].Moving() && Foot(0, 0).Equals(Anchor) && Foot(0, 1).Equals(Anchor));
        };
        auto& Incoming = G.Army.Add_GetRef(FSoldier{1 - Side, 0, 1, -1, 100});
        Incoming.Serial = 2;
        Incoming.Next = 0;
        CheckGuard();
        TestTrue(TEXT("Only the approaching soldier strides"), View[1].Cycles > 0 && View[0].Cycles == 0);
        Incoming.Cell = 0;
        Incoming.Next = INDEX_NONE;
        CheckGuard();
        const FVector Landing = Foot(1, 1);
        CheckGuard();
        TestTrue(TEXT("No slide after the last run frame"),
                 !View[1].Moving() && Foot(1, 0).Equals(Landing) && Foot(1, 1).Equals(Landing));

        for (int32 I = 2; I < 10; ++I)
            G.Army.Add_GetRef(FSoldier{I % 2, 0, 0, -1, 100}).Serial = I + 1;
        CheckGuard();
        for (int32 I = 0; I < G.Army.Num(); ++I)
        {
            const double Direction = G.Army[I].Side ? 1. : -1.;
            TestTrue(TEXT("Even a full formation stays on its own side"), Direction * Foot(I, 1).Y > 0);
            for (int32 J = 0; J < I; ++J)
                TestFalse(TEXT("All ten soldiers have distinct feet"), Foot(I, 1).Equals(Foot(J, 1)));
        }
        G.Army.SetNum(1);
        for (int32 Step = 0; Step < 4; ++Step)
            CheckGuard();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMarchTest, "ZGame.Landscape.March",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZMarchTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!TestTrue(TEXT("Load battle roster"), Game.Load()))
        return false;
    Game.Start(Game.MapFor(false), 312);
    FMarch View;
    const TArray<FVector> Cells = {{0, 0, 0}, {0, 112, 11}, {0, 224, -3}, {112, 112, 2}, {98, 56, 7}};
    for (const int32 Side : {0, 1})
    {
        View.Reset();
        Game.Tick = 1;
        Game.Haste = Game.Slow = 7;
        Game.Army.Reset();
        auto& U = Game.Army.Add_GetRef(FSoldier{Side, 0, 0, 0, 100});
        U.Serial = 19;
        Game.Cards[0].Speed = .85f;
        Game.Tiles[0].Terrain = 101;
        Game.Tiles[1].Terrain = 0;
        Game.IndexArmy();
        View.Advance(Game, Cells);
        const double StartY = View[0].Foot(Cells, U, 1, false).Y;
        double Last = StartY;
        U.Next = 1;
        ++Game.Tick;
        float NextPhase = -1;
        double TravelPerCycle = 0;
        for (int32 Count = 0; Count < 180; ++Count)
        {
            Game.IndexArmy();
            View.Advance(Game, Cells);
            if (!View[0].Moving())
            {
                AddError(TEXT("Idle frame between consecutive cells"));
                return false;
            }
            const auto& Pose = View[0];
            TestFalse(TEXT("Both teams face right on a rightward path"), Pose.Mirrored);
            if (NextPhase >= 0)
                TestEqual(TEXT("Continuous stride through speed and tile changes"), Pose.RunPhase(0), NextPhase);
            NextPhase = Pose.RunPhase(1);
            const double Step = Pose.Foot(Cells, U, 1, false).Y - Pose.Foot(Cells, U, 0, false).Y;
            TestTrue(TEXT("Each step starts at the previous foot position"),
                     FMath::IsNearlyEqual(Pose.Foot(Cells, U, 0, false).Y, Last, .001));
            if (Count == 0)
                TravelPerCycle = Step / Pose.Cycles;
            TestTrue(TEXT("Stride follows travel even on slopes and under haste or slow"),
                     Pose.Cycles > 0 && FMath::IsNearlyEqual(Step, Pose.Cycles * TravelPerCycle, .001));
            for (int32 Frame = 1; Frame <= 3; ++Frame)
            {
                const auto P = View[0].Foot(Cells, U, Frame / 3.f, false);
                if (P.Y <= Last || P.Y > Last + 4)
                {
                    AddError(FString::Printf(TEXT("Discontinuous stride at tick %d: %.3f to %.3f"), Game.Tick, Last, P.Y));
                    return false;
                }
                Last = P.Y;
                View.Advance(Game, Cells);
                TestEqual(TEXT("Repeated render in a paused tick"), View[0].Foot(Cells, U, Frame / 3.f, false), P);
            }
            if (U.Cell == 2)
                break;
            ++Game.Tick;
            if (U.Next < 0)
                U.Next = U.Cell + 1;
            else if ((U.Progress += Game.Cards[0].Speed * Game.MoveRate(U) * BattleTime::Seconds) >= 1.f - .00001f)
            {
                U.Cell = U.Next;
                U.Next = INDEX_NONE;
                U.Progress = 0;
            }
        }
        TestTrue(TEXT("Second tile reached in the same slot"),
                 FMath::IsNearlyEqual(View[0].Foot(Cells, U, 1, false).Y - StartY, Cells[2].Y - Cells[0].Y, .001));

        auto Advance = [&]()
        {
            ++Game.Tick;
            Game.IndexArmy();
            View.Advance(Game, Cells);
        };
        U.Next = 1;
        Advance();
        TestTrue(TEXT("About-face on first tick of the return leg"), View[0].Mirrored);
        TestEqual(TEXT("Turning keeps the stride"), View[0].RunPhase(0), NextPhase);
        U.Cell = 1;
        U.Next = INDEX_NONE;
        Advance();
        TestTrue(TEXT("Finish the return leg facing left"), View[0].Moving() && View[0].Mirrored);
        Advance();
        TestFalse(TEXT("Arrival cannot replay over idle"), View[0].Moving());
        TestTrue(TEXT("Stay facing left when stopped"), View[0].Mirrored);
        TestEqual(TEXT("No foot travel while stopped"), View[0].Cycles, 0.f);
        U.Next = 3;
        Advance();
        TestTrue(TEXT("Vertical travel keeps last facing and advances stride"), View[0].Mirrored && View[0].Cycles > 0);
        U.Next = INDEX_NONE;
        U.Cell = 3;
        Advance();
        U.AimCell = 2;
        U.AttackAge = 0;
        Advance();
        TestTrue(TEXT("Can turn to attack immediately after arrival"),
                 !View[0].Moving() && !View[0].Mirrored && !View[0].AttackMirrored);
        U.AimCell = U.Cell;
        U.AttackAge = .1f;
        Advance();
        TestFalse(TEXT("Target changes do not flip a strike in progress"), View[0].AttackMirrored);
        U.AttackAge = 0;
        Advance();
        TestEqual(TEXT("Same-tile duel faces the opposing formation"), View[0].Mirrored, Side == 1);
        U.AimCell = INDEX_NONE;
        U.Recovery = Game.Cards[U.Card].RecoveryTicks(U.Form);
        U.Next = 4;
        Advance();
        TestTrue(TEXT("A reserved diagonal cannot move the feet mid-strike"),
                 View[0].Begin == View[0].End && View[0].Cycles == 0);
        U.AttackAge = Game.Cards[0].Frames[2].Last() * .001f;
        U.Recovery = 0;
        Advance();
        TestTrue(TEXT("Left diagonal faces left"), View[0].Mirrored);
        TestEqual(TEXT("An outgoing strike retains its original side"), View[0].AttackMirrored, Side == 1);
    }

    View.Reset();
    Game.Army.Reset();
    for (int32 I = 0; I < 3; ++I)
    {
        auto& U = Game.Army.Add_GetRef(FSoldier{0, 0, I == 2 ? 0 : 1, 0, 100});
        U.Serial = I;
        if (I == 2)
            U.Next = 1;
    }
    Game.IndexArmy();
    View.Advance(Game, Cells);
    const int32 Standing = View[1].Slot, Reserved = View[2].Destination;
    TestTrue(TEXT("Destination reserved separately"), Reserved != Standing && Reserved != View[0].Slot);
    const auto Moving = View[2];
    Game.Army.Add_GetRef(FSoldier{1, 0, 2, 0, 100}).Serial = 3;
    Game.IndexArmy();
    View.Advance(Game, Cells);
    TestEqual(TEXT("GM placement does not restart a step"), View[2].RunPhase(.4f), Moving.RunPhase(.4f));
    TestEqual(TEXT("GM placement preserves position"), View[2].Foot(Cells, Game.Army[2], .4f, false),
              Moving.Foot(Cells, Game.Army[2], .4f, false));
    Game.Army.RemoveAt(0);
    Game.IndexArmy();
    ++Game.Tick;
    View.Advance(Game, Cells);
    TestEqual(TEXT("Death does not move a neighbour"), View[0].Slot, Standing);
    TestEqual(TEXT("Death does not change the destination"), View[1].Destination, Reserved);
    TestEqual(TEXT("Stride belongs to the surviving serial"), View[1].RunPhase(0), Moving.RunPhase(1));

    // A late render must not advance planted feet. Conversely, a stationary wing beat still uses time.
    for (const auto& Card : Game.Cards)
    {
        const FSoldier Unit{0, 0, 0, 0, 100};
        for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            const auto& Spec = Card.Spec(Form);
            const auto& Ends = Spec.Frames[1];
            if (Ends.IsEmpty())
                continue;
            for (int32 I = 0; I < Ends.Num(); ++I)
            {
                const int32 Ms = Ends[I] - 1;
                const float Phase = Spec.Flying ? 0.f : (Ms + .5f) / Ends.Last();
                const auto Frame = Spec.Sample(Unit, true, Phase, Spec.Flying ? Ms : 0, 10000);
                TestEqual(TEXT("Travel samples run"), Frame.Track, 1);
                TestEqual(TEXT("Every authored run pose is reachable"), Frame.Index, I);
            }
        }
    }
    return true;
}
#endif
