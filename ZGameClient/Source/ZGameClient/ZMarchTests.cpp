#include "ZMarch.h"
#include "ZGraveExit.h"
#include "ZCampGate.h"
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
    for (int32 Id : {1001,1002,1003,1004,1005,1006,1007,1008,2001,2002,2003,2004,2005,2006,2007,2010})
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 2;
        const int32 Home = G.Tiles[G.Castle[Side]].Adjacent[0];
        const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
        if (!TestTrue(TEXT("Camp card exists"), Card >= 0)) return false;
        // Free recruits can act on the same tick as birth. Isolate the camp
        // cue from the Oni's two independent summons on both teams.
        if (Id == 2010)
            G.Programs[Side].Add(Id).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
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
        const int32 Duration = CampArrivalDuration(Id);
        const int32 Expiry = FMath::DivideAndRoundUp(Duration, BattleTime::Ms);
        for (int32 I = 1; I <= Expiry; ++I)
        {
            G.Step();
            View.Advance(G, Centers);
            if (!TestEqual(TEXT("Full camp does not emit"), G.Army.Num(), 2))
                return false;
            // A second mage can teleport the recruit before it has finished walking out.
            const bool Interrupted = G.Army[0].TeleportedAt >= Start || G.Army[0].PossessedAt >= Start;
            if ((Interrupted || I == Expiry) ? View[0].SpawnTick != INDEX_NONE :
                View[0].SpawnTick != Start || !View[0].SpawnPoint.Equals(Foot))
                AddError(FString::Printf(TEXT("Camp %d side %d step %d/%d: birth %d, initial %d, cell %d, distance %.1f"),
                    Id, Side, I, Expiry, View[0].SpawnTick, Start, G.Army[0].Home,
                    FVector::Dist(Foot, View[0].SpawnPoint)));
        }
        // Force a discontinuous move even for troops with no spells. The abandoned
        // marching leg must not trigger a second door, ring or production event.
        G.Step();
        G.Army[0].TeleportedAt = G.Tick;
        View.Advance(G, Centers);
        TestEqual(TEXT("Teleport cannot replay production"), View[0].SpawnTick, INDEX_NONE);
        View.Reset();
        View.Advance(G, Centers);
        TestEqual(TEXT("Joining midway does not replay an old arrival"), View[0].SpawnTick, INDEX_NONE);
        G.Army[0].HP = 0;
        G.Step();
        View.Advance(G, Centers);
        if (!TestEqual(TEXT("Full camp restarts production on vacancy"), G.Army.Num(), 1)) return false;
        TestEqual(TEXT("No early arrival"), View[0].SpawnTick, INDEX_NONE);
        Camp.Timer = G.Cards[Card].Spawn - BattleTime::Seconds;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFreeMotionTest, "ZGame.Landscape.RTS.Motion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFreeMotionTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load()) return false;
    G.Start(G.MapFor(false), 312, true);
    G.Tick = 1;
    G.RedAuto = G.Auto = false;
    const int32 A = G.Cols * 4 + 8;
    TArray<FVector> Centers;
    for (int32 I=0; I<G.Tiles.Num(); ++I)
        Centers.Emplace(-112. * (I/G.Cols),112. * (I%G.Cols),0.);
    for (int32 Id : {1001,2001})
    {
        const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
        if (Card < 0 || !G.GMSpawn(Id==1001 ? 0 : 1, A, Card, false).IsEmpty()) return false;
    }
    FMarch View;
    View.Advance(G,Centers);
    // Run the second soldier rightward across cells. The first dies mid-stride.
    TSet<int32> Frames;
    const int32 Serial = G.Army.Last().Serial;
    for (int32 N=0; N<25; ++N)
    {
        auto& U = G.Army.Last();
        const auto* Last = View.Find(Serial);
        if (!TestNotNull(TEXT("Continuous pose indexed by soldier serial"),Last)) return false;
        const float Next = Last->RunPhase(1);
        U.PreviousFeet = U.Feet;
        ++G.Tick;
        G.WalkTo(U,{EAIIntent::Move,{EAITarget::Cell,-1,A+5}},A+5);
        if (N==5) { G.Army.RemoveAt(0); G.IndexArmy(); }
        const auto Hash = G.StateHash();
        View.Advance(G,Centers);
        const auto& Pose = View[G.Army.Num()-1];
        TestTrue(TEXT("Facing follows travel"),Pose.Moving() && !Pose.Mirrored);
        TestEqual(TEXT("Stride continues through compaction and cell changes"),Pose.RunPhase(0),Next);
        const auto& Runner = G.Army.Last();
        const auto F = G.Cards[Runner.Card].Sample(Runner,true,Pose.RunPhase(0),Runner.MotionMs(G.Tick),10000);
        if (F.Track==1) Frames.Add(F.Index);
        View.Advance(G,Centers);
        TestEqual(TEXT("Repeated draws do not advance the stride twice"),Pose.RunPhase(0),Next);
        TestEqual(TEXT("Presentation cannot change battle state"),G.StateHash(),Hash);
    }
    TestTrue(TEXT("Run clip advances across distinct drawings"),Frames.Num()>=4);
    // Red has passed its opponent. Attack right within one cell, then turn left.
    const int32 At=G.Army[0].Cell;
    if (!G.GMSpawn(0,At,G.Army[0].Card,false).IsEmpty()) return false;
    auto& U=G.Army[0];
    auto& V=G.Army[1];
    const auto Origin=G.CenterXY(At);
    U.Feet=U.PreviousFeet=Origin;
    U.Walking=false;
    U.AimCell=At;
    auto Strike = [&](int32 X)
    {
        V.Feet=V.PreviousFeet=Origin+FIntPoint(X,0);
        ++G.Tick;
        U.AttackAge=0;
        U.Recovery=12;
        auto& Hit=G.Impacts.Add_GetRef({G.Tick,At,At,10,false,V.Serial});
        Hit.Source=U.Serial;
        Hit.Melee=true;
        Hit.DelayMs=G.Cards[U.Card].ImpactMs;
        View.Advance(G,Centers);
    };
    Strike(2600);
    TestTrue(TEXT("Face actual enemy on the right"),!View[0].AttackMirrored && View[0].Melee.Target==V.Serial);
    Frames.Reset();
    for (int32 K=0;K<10;++K)
    {
        ++G.Tick;
        U.AttackAge+=BattleTime::Seconds;
        V.Feet=Origin-FIntPoint(2600,0);
        View.Advance(G,Centers);
        const auto& P=View[0];
        TestFalse(TEXT("One swing retains its original direction"),P.AttackMirrored);
        TestTrue(TEXT("Melee stays within one fine step of the simulated foot"),
                 (P.Foot(Centers,U,1,false)-P.EndFoot).Size() <= 11.2 + UE_SMALL_NUMBER);
        const auto F=G.Cards[U.Card].Sample(U,P.Moving(),P.RunPhase(0),U.MotionMs(G.Tick),(K+1)*BattleTime::Ms);
        if (F.Strike) Frames.Add(F.Index);
    }
    TestTrue(TEXT("Attack plays through multiple drawings"),Frames.Num()>=3);
    Strike(-2600);
    TestTrue(TEXT("Next strike can face left"),View[0].AttackMirrored);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFreeSpacingTest, "ZGame.Landscape.RTS.MeleeSpacing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFreeSpacingTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load()) return false;
    G.Start(G.MapFor(false),312,true);
    G.Tick = 1;
    const int32 Cell = 4 * G.Cols + 8;
    TArray<FVector> Centers;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        Centers.Emplace(-112. * (I/G.Cols),112. * (I%G.Cols),0.);
    for (int32 Id : {1001,2001})
    {
        const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
        if (Card < 0 || !G.GMSpawn(Id == 1001 ? 0 : 1, Cell, Card, false).IsEmpty()) return false;
    }
    auto& U = G.Army[0];
    auto& V = G.Army[1];
    FMarch View;
    auto Foot = [&](int32 I, float Alpha = 1.f) { return View[I].Foot(Centers,G.Army[I],Alpha,false); };
    for (int32 Sign : {1,-1})
    {
        View.Reset();
        U.Feet = U.PreviousFeet = G.CenterXY(Cell) - FIntPoint(Sign * 1500,0);
        V.Feet = V.PreviousFeet = U.Feet + FIntPoint(Sign * 3015,0);
        U.AI.Plan = {EAIIntent::Attack,{EAITarget::Unit,V.Serial,Cell}};
        V.AI.Plan = {EAIIntent::Attack,{EAITarget::Unit,U.Serial,Cell}};
        const double Raw = 112. * 3015 / G.GridScale;
        for (int32 K = 0; K < 4; ++K)
        {
            const FVector Last = K ? Foot(0) : FVector::ZeroVector;
            ++G.Tick;
            const auto Hash = G.StateHash();
            View.Advance(G,Centers);
            if (K) TestTrue(TEXT("No jump between steps"),Foot(0,0).Equals(Last));
            TestEqual(TEXT("Spacing is visual only"),G.StateHash(),Hash);
        }
        TestTrue(TEXT("Both shields separate once even for reciprocal attacks"),
                 FMath::IsNearlyEqual(Sign * (Foot(1).Y - Foot(0).Y),112. * .47,.01));
        TestTrue(TEXT("Duel midpoint stays fixed"),
                 (Foot(0) + Foot(1)).Equals(View[0].EndFoot + View[1].EndFoot));
        U.AI.Plan = V.AI.Plan = {};
        for (int32 K = 0; K < 4; ++K)
        {
            ++G.Tick;
            View.Advance(G,Centers);
            if (!K) TestTrue(TEXT("Release is gradual"),Sign * (Foot(1).Y - Foot(0).Y) > Raw);
        }
        TestTrue(TEXT("Nearby idle enemies keep their original feet"),
                 Foot(0).Equals(View[0].EndFoot) && Foot(1).Equals(View[1].EndFoot));
    }
    // Infantry is flush against a tower. Only the skeleton has room to give.
    G.Tiles[Cell+1].Site = ESite::Tower;
    U.Feet = U.PreviousFeet = G.CenterXY(Cell) + FIntPoint(G.GridScale/2 - G.BodyRadius(U),0);
    V.Feet = V.PreviousFeet = U.Feet - FIntPoint(3015,0);
    V.AI.Plan = {EAIIntent::Attack,{EAITarget::Unit,U.Serial,Cell}};
    ++G.Tick;
    View.Advance(G,Centers);
    TestTrue(TEXT("No room behind the defender"),Foot(0).Equals(View[0].EndFoot));
    TestTrue(TEXT("Attacker still makes room"),Foot(1).Y < View[1].EndFoot.Y);
    return true;
}

// Archived movement tests exercise reserved edges and fixed formation slots.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFormationTest, "ZGame.Landscape.Formation",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFormationTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    G.Start(G.MapFor(false), 312, false, EReplayRules::Hand131Building68);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMeleeStanceTest, "ZGame.Landscape.MeleeStance",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMeleeStanceTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    G.Start(G.MapFor(false), 312, false, EReplayRules::Hand131Building68);
    const int32 Infantry = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    if (Infantry < 0 || Archer < 0)
        return false;
    const int32 Cell = G.Cols * (G.Rows / 2) + G.Cols / 2;
    TArray<FVector> Centers;
    Centers.Init(FVector::ZeroVector, G.Tiles.Num());
    auto& Site = G.Tiles[Cell + 1];
    Site.Site = ESite::Mine;
    Site.HP = 1000;
    FMarch View;
    auto Reset = [&]()
    {
        G.Tick = 10;
        G.Army.Reset();
        G.Impacts.Reset();
        View.Reset();
    };
    auto Add = [&](int32 Side, int32 Card)
    {
        auto& U = G.Army.Add_GetRef(FSoldier{Side, Card, Cell, -1, 100});
        U.Serial = 20 + G.Army.Num();
    };
    auto Strike = [&](int32 A, int32 B, int32 Delay)
    {
        auto& U = G.Army[A];
        U.AimCell = B < 0 ? Cell + 1 : Cell;
        U.AttackAge = 0;
        FImpact Hit{G.Tick, Cell, U.AimCell, 10, false};
        Hit.Target = B < 0 ? INDEX_NONE : G.Army[B].Serial;
        Hit.Source = U.Serial;
        Hit.Melee = G.AttackRange(U) <= 0;
        Hit.DelayMs = Delay;
        G.Impacts.Add(Hit);
    };
    auto Advance = [&]()
    {
        G.IndexArmy();
        const auto Before = G.StateHash();
        View.Advance(G, Centers);
        TestEqual(TEXT("Combat poses cannot alter the replay"), G.StateHash(), Before);
        ++G.Tick;
        for (auto& U : G.Army)
            U.AttackAge += BattleTime::Seconds;
    };
    auto Foot = [&](int32 I, float Alpha = 1.f) { return View[I].Foot(Centers, G.Army[I], Alpha, false); };
    FMeleeStance Nudge;
    Nudge.MoveTo({0, 6, 0}, 0, 80, 112);
    TestTrue(TEXT("Short adjustments still plant on the hit"), Nudge.DurationMs == 80 && Nudge.Offset(80) == Nudge.Goal);
    auto Settle = [&]()
    {
        for (int32 Step = 0; Step < BattleTime::Hz; ++Step)
        {
            bool Moving = false;
            for (int32 I = 0; I < G.Army.Num(); ++I)
            {
                const auto& Stance = View[I].Melee;
                const double Limit = 1.5 * 112 * double(G.Cards[G.Army[I].Card].Speed) * BattleTime::Step;
                TestTrue(TEXT("Approach and withdrawal respect stride speed"),
                    (Foot(I) - Foot(I, 0)).Size2D() <= Limit + .001);
                Moving |= Stance.ClockMs + BattleTime::Ms < Stance.StartMs + Stance.DurationMs;
            }
            if (!Moving) return;
            Advance();
        }
        AddError(TEXT("Melee formation did not settle"));
    };
    for (const int32 Side : {0, 1})
        for (const double Depth : {-98., 0., 98.})
        {
            Reset();
            const double Sign = Side ? -1. : 1.;
            Centers[Cell + 1] = FVector(Depth, Sign * (Depth == 0 ? 112 : 56), 0);
            Site.Side = 1 - Side;
            for (int32 I = 0; I < 5; ++I)
                Add(Side, Infantry);
            Advance();
            const auto First = Foot(0);
            for (int32 I = 0; I < 5; ++I)
                Strike(I, -1, 80);
            Advance();
            TestTrue(TEXT("First swing starts on the original foot"), Foot(0, 0).Equals(First));
            const auto Mid = Foot(0);
            Advance();
            TestTrue(TEXT("Interpolate across tick boundaries"), Foot(0, 0).Equals(Mid));
            TestTrue(TEXT("A distant wall cannot pull a rear soldier across the tile on contact"),
                (Foot(1, .6f) - Centers[Cell] - FMarchPose::StandingOffset(Side, 1)).Size2D() <=
                1.5 * .080 * 112 * double(G.Cards[Infantry].Speed) + .001);
            Settle();
            const auto Planted = Foot(0);
            TestTrue(TEXT("Soldiers settle toward the wall without changing the impact time"),
                     G.Impacts[0].DelayMs == 80 &&
                     (Planted - Centers[Cell + 1]).Size2D() < (First - Centers[Cell + 1]).Size2D());
            for (int32 I = 0; I < 5; ++I)
            {
                const auto P = Foot(I);
                TestTrue(TEXT("Stay inside the hex facing the attacked side"),
                         FMath::Abs(P.Y) < 56 && FMath::Abs(P.X) + FMath::Abs(P.Y) * 98 / 168 < 65.34 &&
                         View[I].AttackMirrored == bool(Side) && View[I].Melee.Wall.X * Sign < 0);
                for (int32 J = 0; J < I; ++J)
                    TestFalse(TEXT("Five attackers keep distinct feet"), P.Equals(Foot(J), 1.));
            }
            G.Impacts.Reset();
            Advance();
            TestTrue(TEXT("Cooldown holds the position without an impact in the queue"), Foot(0).Equals(Planted));
            Strike(0, -1, 80);
            Advance();
            TestTrue(TEXT("Consecutive strikes do not bob back"), Foot(0, 0).Equals(Planted) && Foot(0).Equals(Planted));
            G.Army[0].AimCell = INDEX_NONE;
            G.Army[0].Next = Cell + 1;
            Site.Site = ESite::Empty;
            Advance();
            TestTrue(TEXT("Resume travel from the planted foot"), Foot(0, 0).Equals(Planted));
            Site.Site = ESite::Mine;
        }

    Reset();
    for (int32 I = 0; I < 4; ++I)
        Add(I % 2, Infantry);
    Advance();
    const auto Guard = Foot(0);
    Strike(2, 3, 80);
    Strike(3, 2, 220);
    Advance();
    Advance();
    Settle();
    const auto Pair = Foot(3) - Foot(2);
    TestTrue(TEXT("Rear slots close without crossing"), Pair.Y > 35 && Pair.Y < 50);
    TestTrue(TEXT("Only combatants move"), Guard.Equals(Foot(0)));
    const auto Survivor = Foot(2);
    G.Army.RemoveAt(0, 2);
    Advance();
    TestTrue(TEXT("Stable pairing after compaction"), Foot(0).Equals(Survivor) && View[0].Melee.Target == G.Army[1].Serial);
    G.Army.RemoveAt(1);
    Advance();
    TestTrue(TEXT("Exit eases from the last foot"), Foot(0, 0).Equals(Survivor));
    Settle();
    TestTrue(TEXT("Restore the original slot after the target leaves"), Foot(0).Equals(FMarchPose::StandingOffset(0, 1)));

    Reset();
    for (int32 I = 0; I < 4; ++I)
        Add(I % 2, Infantry);
    Advance();
    Strike(3, 2, 220);
    Advance();
    Advance();
    Strike(2, 3, 80);
    Advance();
    Settle();
    const double Spacing = Foot(3).Y - Foot(2).Y;
    TestTrue(TEXT("A late counterattack only closes the remaining gap"), Spacing > 35 && Spacing < 50);
    Strike(3, 2, 220);
    Advance();
    Settle();
    TestTrue(TEXT("Alternating attacks do not lunge back out"), FMath::IsNearlyEqual(Foot(3).Y - Foot(2).Y, Spacing, .001));

    Reset();
    Add(0, Infantry);
    Add(1, Archer);
    Centers[Cell + 1] = FVector(0, 112, 0);
    G.Army[1].Next = Cell + 1;
    G.Army[1].Progress = .4f;
    G.Army[1].HoldEdge = true;
    Advance();
    const auto Bow = Foot(1);
    Strike(0, 1, 80);
    Strike(1, 0, 200);
    Advance();
    Advance();
    Settle();
    TestTrue(TEXT("Close to a held edge without shifting the archer"), Foot(1).Equals(Bow) && Bow.Y - Foot(0).Y < 50);

    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
    if (Rider < 0) return false;
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        Reset();
        Add(1, Rider);
        G.Army[0].Form = Form;
        Centers[Cell + 1] = FVector(98, -56, 0);
        Site.Side = 0;
        Advance();
        const auto Planted = Foot(0);
        Strike(0, INDEX_NONE, G.Cards[Rider].Spec(Form).ImpactMs);
        for (int32 I = 0; I < 5; ++I)
        {
            Advance();
            TestTrue(TEXT("A mounted wall strike keeps its original footing"),
                     Foot(0, 0).Equals(Planted) && Foot(0, .5f).Equals(Planted) && Foot(0).Equals(Planted));
        }
        TestTrue(TEXT("Still face the building and compute wall contact"),
                 View[0].AttackMirrored && View[0].Melee.Wall.Y > 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRiderGaitTest, "ZGame.Landscape.DeathKnight.Gallop",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRiderGaitTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load()) return false;
    G.Start(G.MapFor(false), 312, false, EReplayRules::Hand131Building68);
    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
    if (Rider < 0) return false;
    G.Tiles[0].Terrain = 0;
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        const auto& Ends = G.Cards[Rider].Spec(Form).Frames[1];
        if (Ends.Num() != 8 || Ends.Last() != 700) return false;
        auto Center = [&](int32 I) { return ((I ? Ends[I-1] : 0) + Ends[I]) * .5f / Ends.Last(); };
        for (float Scale : {.5f, 1.f, 1.5f})
        for (int32 Side : {0, 1})
        {
            const double Sign = Side ? -1. : 1.;
            TArray<FVector> Centers = {FVector::ZeroVector, FVector(0, Sign * 112, 0)};
            G.Army.Reset();
            auto& U = G.Army.Add_GetRef(FSoldier{Side, Rider, 0, -1, 460});
            U.Serial = 7;
            U.Form = Form;
            U.Next = 1;
            G.IndexArmy();
            FMarch View;
            const auto Hash = G.StateHash();
            View.Advance(G, Centers, {nullptr, Scale});
            const auto& Pose = View[0];
            const float Travel = (Pose.Foot(Centers, U, 1, false) - Pose.Foot(Centers, U, 0, false)).Y;
            if (!TestTrue(TEXT("Travel drives a mirrored stride"), Pose.Cycles > 0 && Pose.Mirrored == bool(Side)))
                return false;
            const float Stride = Sign * Travel / (Pose.Cycles * Scale * Pose.Size());
            // Source coordinates measured at the steel soles, excluding detached flames.
            const bool Advanced = Form == EUnitForm::Advanced;
            const float Fore = Advanced ? 75.f / 6.22f : 87.f / 5.77f;
            const float Hind = Advanced ? 111.f / 6.22f : 96.f / 5.77f;
            TestTrue(TEXT("Fore contact drifts less than one unit"),
                     FMath::Abs(Stride * (Center(3) - Center(Advanced ? 1 : 0)) - Fore) < 1);
            TestTrue(TEXT("Hind contact drifts less than one unit"),
                     FMath::Abs(Stride * (Center(7) - Center(5)) - Hind) < 1);
            for (int32 I = 0; I < Ends.Num(); ++I)
            {
                const float Phase = Center(I) + .03f;
                const float Shift = Pose.HoofOffset(Phase, I, Ends);
                const float Expected = I == FMarchPose::GatheredPose ? 0.f : -.03f * Stride * Sign;
                TestTrue(TEXT("Only planted poses counter the horizontal step"), FMath::IsNearlyEqual(Shift, Expected, .001f));
            }
            TestEqual(TEXT("Gait is cosmetic"), G.StateHash(), Hash);
        }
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
    Game.Start(Game.MapFor(false), 312, false, EReplayRules::Hand131Building68);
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

    // A command can reverse an edge between AI decisions, then release the
    // reservation on the last step. Neither boundary may snap to a cell center.
    View.Reset();
    Game.Army.Reset();
    Game.Tick = 100;
    Game.Tiles[0].Terrain = 0;
    Game.Cards[0].Speed = 1;
    auto& Runner = Game.Army.Add_GetRef(FSoldier{0, 0, 0, INDEX_NONE, 100});
    Runner.Serial = 42;
    Runner.Next = 1;
    const FFixed Travel = Game.Cards[0].Speed * Game.MoveRate(Runner) * BattleTime::FixedStep;
    auto RunStep = [&]()
    {
        ++Game.Tick;
        Game.IndexArmy();
        View.Advance(Game, Cells);
    };
    RunStep();
    for (int32 I = 1; I <= 5; ++I)
    {
        Runner.Progress += Travel;
        RunStep();
    }
    const auto Origin = Cells[0] + FMarchPose::StandingOffset(0, View[0].Slot);
    for (int32 I = 4; I >= 0; --I)
    {
        const auto Last = View[0].Foot(Cells, Runner, 1, false);
        Runner.Progress = Travel * I;
        if (!I) Runner.Next = INDEX_NONE;
        RunStep();
        const auto End = View[0].Foot(Cells, Runner, 1, false);
        TestTrue(TEXT("Retracing stays continuous and steady through release"),
            View[0].Moving() && View[0].Mirrored && View[0].Foot(Cells, Runner, 0, false).Equals(Last, .001) &&
            End.Y < Last.Y && Last.Y - End.Y <= 1.2 * 112 * double(Travel));
    }
    RunStep();
    TestTrue(TEXT("Only one arrival interval, without reserving the abandoned cell"),
        !View[0].OnEdge() && View[0].Foot(Cells, Runner, 0, false).Equals(Origin, .001) && Game.Tiles[1].Count[0] == 0);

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
