#include "Misc/AutomationTest.h"
#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBodyMotionTest, "ZGame.Landscape.ZombieMotion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBodyMotionTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    auto* C = G.Cards.FindByPredicate([](const FCard& Item) { return Item.Id == 2002; });
    if (!C || !C->AdvancedMotion)
        return false;
    C->Advanced = false;
    TestNull(TEXT("Base zombie"), C->Motion());
    C->Advanced = true;
    TestNull(TEXT("The enemy does not inherit local progress"), C->Motion(1));
    const auto& Skin = *C->Motion();
    const int32 Counts[] = {6, 8, 14}, Lengths[] = {1125, 1501, 840};
    for (int32 K = 0; K < 3; ++K)
    {
        TestEqual(TEXT("Pose count"), Skin.Poses[K].Num(), Counts[K]);
        TestEqual(TEXT("Clip length"), Skin.Ends[K].Last(), Lengths[K]);
        for (int32 F = 0; F < Skin.Ends[K].Num(); ++F)
        {
            for (const int32 Ms : {F ? Skin.Ends[K][F - 1] : 0, Skin.Ends[K][F] - 1})
                TestEqual(TEXT("Pose boundary"), Skin.Sample(K == 1, K == 2 ? Ms : 5000, Ms).Key, Skin.Poses[K][F].Key);
        }
    }
    TestEqual(TEXT("Run loop"), Skin.Sample(true, 5000, 1501).Key, Skin.Poses[1][0].Key);
    TestEqual(TEXT("Impact"), Skin.ImpactMs, 160);
    TestEqual(TEXT("Fist lands even if movement starts"), Skin.Sample(true, 160, 0).Key, Skin.Poses[2][4].Key);
    TestEqual(TEXT("Recover to idle"), Skin.Sample(false, 840, 0).Key, Skin.Poses[0][0].Key);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDeckTest, "ZGame.Landscape.Deck",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZDeckTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    auto& Deck = G.Deck[0];
    TestTrue(TEXT("Two legendaries"), G.ValidDeck(Deck));
    Deck[0] = G.Deck[1][6];
    TestFalse(TEXT("Third legendary"), G.ValidDeck(Deck));
    Deck[6] = Deck[0];
    TestFalse(TEXT("Duplicate card"), G.ValidDeck(Deck));
    Deck[6] = INDEX_NONE;
    TestFalse(TEXT("Unknown card"), G.ValidDeck(Deck));
    Deck.Pop();
    TestFalse(TEXT("Incomplete deck"), G.ValidDeck(Deck));

    // All five rares and three epics. Neither common nor legendary is required.
    Deck = {2, 3, 9, 10, 11, 4, 5, 12};
    if (!TestTrue(TEXT("No minimum by rank"), G.ValidDeck(Deck)))
        return false;
    for (int32 Marker = 2; Marker <= 5; ++Marker)
    {
        const auto Odds = G.BuildOdds(0, Marker);
        const auto Enemy = G.BuildOdds(1, Marker);
        TestEqual(TEXT("No common draw"), Odds.Weights[0], 0);
        TestEqual(TEXT("No legendary draw"), Odds.Weights[3], 0);
        TestEqual(TEXT("Preserve eligible ratio"), Odds.Weights[1] * Enemy.Weights[2], Odds.Weights[2] * Enemy.Weights[1]);
        TestEqual(TEXT("Preserve miss probability"), Odds.Percent(4), Enemy.Percent(4));
        TestEqual(TEXT("Weights sum"), Odds.Weights[1] + Odds.Weights[2] + Odds.Weights[4], Odds.Total);
        for (int32 Seed = 0; Seed < 12; ++Seed)
        {
            G.Start(G.MapFor(false), Seed);
            G.Tick = 0;
            G.Gold[0] = G.Prices[Marker];
            const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
            auto& Tile = G.Tiles[Cell];
            Tile.Marker = Marker;
            const auto Result = G.Build(0, Cell);
            TestTrue(TEXT("Only draw roster cards or a configured miss"),
                     Tile.Ruin ? Odds.Weights[4] > 0 : Result.IsEmpty() && Tile.Site == ESite::Camp && Deck.Contains(Tile.Card));
        }
    }
    for (int32 Card : Deck)
        G.Cards[Card].Rank = 1;
    TestEqual(TEXT("No eligible weighted rank falls back to the deck"), G.BuildOdds(0, 4).Percent(0), 100.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBattleTest, "ZGame.Landscape.Match",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBattleTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle B;
    if (!TestTrue(TEXT("Read configuration"), B.Load()))
        return false;
    for (const auto& Card : B.Cards)
    {
        TestEqual(TEXT("Four star skills"), Card.StarSkills.Num(), 4);
        for (const auto& Skill : Card.StarSkills)
            TestTrue(TEXT("Skill text resolved"), !Skill.Name.IsEmpty() && !Skill.Detail.Contains(TEXT("{")));
        for (int32 I = 0; I < Card.Frames[0].Num(); ++I)
        {
            const int32 StartMs = I ? Card.Frames[0][I - 1] : 0;
            TestEqual(TEXT("Idle start"), Card.Idle.IdleFrame((StartMs + .5f) / 1000), I);
            TestEqual(TEXT("Idle end"), Card.Idle.IdleFrame((Card.Frames[0][I] - .5f) / 1000), I);
        }
        TestEqual(TEXT("Idle loop"), Card.Idle.IdleFrame((Card.Frames[0].Last() + .5f) / 1000), 0);
    }
    for (int32 I = 0; I < B.Maps.Num(); ++I)
    {
        B.Start(I, 123);
        TestTrue(TEXT("Player appears left"), B.Horizontal ? B.Castle[0] % B.Cols < B.Castle[1] % B.Cols
                                                           : B.Castle[0] / B.Cols > B.Castle[1] / B.Cols);
        for (int32 J = 0; J < B.Tiles.Num(); ++J)
            for (int32 N : B.Tiles[J].Adjacent)
                if (!B.Tiles[N].Adjacent.Contains(J) || B.Distance(J, N) != 1)
                    return false;
        if (B.Horizontal)
        {
            bool Mobile = I == B.MapFor(true);
            TestEqual(TEXT("Landscape columns"), B.Cols, Mobile ? 16 : 22);
            TestEqual(TEXT("Landscape rows"), B.Rows, Mobile ? 10 : 14);
            TestEqual(TEXT("Symmetric ownership"), B.Area(0), B.Area(1));
            for (int32 Side : {0, 1})
                for (int32 N : B.Tiles[B.Castle[Side]].Adjacent)
                    TestEqual(TEXT("Buildable ring"), B.Tiles[N].Side, Side);
        }
        const int32 Base = B.Castle[0];
        TestEqual(TEXT("Six starting cells"), B.Tiles[Base].Adjacent.Num(), 6);
        int32 Cell = B.Tiles[Base].Adjacent[0];
        auto& T = B.Tiles[Cell];
        T.Marker = 1;
        TestFalse(TEXT("Countdown blocks build"), B.Build(0, Cell).IsEmpty());
        B.Tick = 0;
        TestTrue(TEXT("Build tower"), B.Build(0, Cell).IsEmpty());
        TestEqual(TEXT("Gold"), B.Gold[0], 0);
        B.Gold[0] = 1000;
        B.Upgrade(0, Cell);
        B.Upgrade(0, Cell);
        TestFalse(TEXT("Branch required"), B.Upgrade(0, Cell).IsEmpty());
        TestTrue(TEXT("Choose branch"), B.Upgrade(0, Cell, 2).IsEmpty());
        TestEqual(TEXT("Level 4"), T.Level, 4);
        Cell = B.Tiles[Base].Adjacent[1];
        B.Army.Add(FSoldier{0, 0, Cell, Base, 10});
        B.Army.Add(FSoldier{1, 1, Cell, Base, 10});
        B.IndexArmy();
        B.Capture(Cell, 1);
        TestEqual(TEXT("Defended"), B.Tiles[Cell].Side, 0);
        B.Army[0].HP = 0;
        B.Capture(Cell, 1);
        TestEqual(TEXT("Capture"), B.Tiles[Cell].Side, 1);
        TestEqual(TEXT("Capture preserves the opening owner"), B.Tiles[Cell].InitialSide, 0);
        B.Start(I, 456);
        TestTrue(TEXT("A new match resets opening territory on every map"),
                 !B.Tiles.ContainsByPredicate([](const FTile& T) { return T.InitialSide != T.Side; }));
        B.Auto = true;
        int32 Peak = 0;
        for (int32 K = 0; K < BattleTime::MaxSteps && B.Winner == -2; ++K)
        {
            B.Step();
            Peak = FMath::Max(Peak, B.Army.Num());
            for (const auto& Tile : B.Tiles)
                for (int32 Side : {0, 1})
                    if (Tile.Count[Side] > 5)
                    {
                        int32 Converted = 0;
                        for (int32 Index : Tile.Occupants)
                        {
                            const auto& Unit = B.Army[Index];
                            Converted += Unit.Side == Side && Unit.ConvertedAt >= 0 && Unit.Home == INDEX_NONE &&
                                         B.Cards[Unit.Card].Id == 2002 && Unit.Form == EUnitForm::Base;
                        }
                        if (!TestTrue(TEXT("Only in-place conversions may exceed five including reservations"),
                                      Tile.Count[Side] - Converted <= 5))
                            return false;
                    }
        }
        UE_LOG(LogTemp, Display, TEXT("Map %d peak %d tick %d winner %d"), I + 1, Peak, B.Tick, B.Winner);
        TestTrue(TEXT("Auto match"), Peak > 0 && B.Winner != -2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGMPlacementTest, "ZGame.Landscape.GMPlacement",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGMPlacementTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Ground = G.Cards.IndexOfByPredicate([](const FCard& C) { return !C.Flying && C.Cap > 1; });
    const int32 Air = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Flying; });
    if (Ground < 0 || Air < 0)
        return false;
    for (bool Mobile : {false, true})
    {
        G.Start(G.MapFor(Mobile), 23);
        const auto Ring = G.Tiles[G.Castle[0]].Adjacent;
        const int32 Cell = Ring[0], Seed = G.Random.GetCurrentSeed();
        TestFalse(TEXT("Invalid side"), G.GMSpawn(2, Cell, Ground, false).IsEmpty());
        TestFalse(TEXT("Invalid cell"), G.GMSpawn(0, INDEX_NONE, Ground, false).IsEmpty());
        TestFalse(TEXT("Invalid soldier"), G.GMSpawn(0, Cell, INDEX_NONE, false).IsEmpty());
        TestFalse(TEXT("Invalid camp"), G.GMBuild(0, Cell, ESite::Camp, G.Cards.Num()).IsEmpty());
        TestFalse(TEXT("Invalid tower"), G.GMBuild(0, Cell, ESite::Tower, -1).IsEmpty());
        TestFalse(TEXT("No additional castles"), G.GMBuild(0, Cell, ESite::Castle).IsEmpty());
        TestFalse(TEXT("Cannot replace castle"), G.GMBuild(0, G.Castle[0], ESite::Mine).IsEmpty());
        TestFalse(TEXT("Rejected commands do not flag the match"), G.GMUsed);
        for (int32 Side : {1, 0})
            for (int32 N = 0; N < 5; ++N)
            {
                if (!G.GMSpawn(Side, Cell, Ground, false).IsEmpty())
                    return false;
                const auto& U = G.Army.Last();
                TestTrue(TEXT("Direct, unique, independent spawn"), U.Cell == Cell && U.Side == Side &&
                         U.Home == INDEX_NONE && U.Serial == G.Army.Num() - 1 && U.Slot == N);
            }
        TestTrue(TEXT("Enemy captured, contested cell stays red"), G.GMUsed && G.Tiles[Cell].Side == 1);
        TestTrue(TEXT("Sixth soldier shares air/ground cap"), G.GMSpawn(0, Cell, Air, false).IsEmpty() &&
                 G.Distance(G.Army.Last().Cell, Cell) == 1);
        TestFalse(TEXT("Enemy blocks camp"), G.GMBuild(0, Cell, ESite::Camp, Ground).IsEmpty());
        TestTrue(TEXT("Castle redirects soldier"), G.GMSpawn(1, G.Castle[1], Ground, true).IsEmpty() &&
                 G.Distance(G.Army.Last().Cell, G.Castle[1]) == 1);
        G.Tiles[Ring[2]].Terrain = 102;
        G.Tiles[Ring[2]].Side = -1;
        TestFalse(TEXT("No construction on water"), G.GMBuild(0, Ring[2], ESite::Mine).IsEmpty());
        TestTrue(TEXT("Ground redirects from water"), G.GMSpawn(0, Ring[2], Ground, false).IsEmpty() &&
                 G.Army.Last().Cell != Ring[2]);
        TestTrue(TEXT("Flight preserves neutral water"), G.GMSpawn(0, Ring[2], Air, true).IsEmpty() &&
                 G.Army.Last().Cell == Ring[2] && G.Tiles[Ring[2]].Side == -1);
        TestEqual(TEXT("Placement leaves RNG alone"), G.Random.GetCurrentSeed(), Seed);

        G.Start(G.MapFor(Mobile), 23);
        TestFalse(TEXT("Restart clears GM"), G.GMUsed);
        TArray<int32> Markers;
        for (auto& T : G.Tiles)
            Markers.Add(T.Marker);
        int32 N = 0;
        for (int32 I = 0; I < G.Towers.Num(); ++I)
            if (G.Towers[I]->GetIntegerField(TEXT("level")) == 1)
            {
                const int32 Site = Ring[N++];
                TestTrue(TEXT("Chosen tower"), G.GMBuild(1, Site, ESite::Tower, I).IsEmpty() &&
                         G.Tiles[Site].Tower == I && G.Tiles[Site].Side == 1 && G.Tiles[Site].Marker == -1);
                Markers[Site] = -1;
            }
        auto& Mine = G.Tiles[Ring[3]];
        Mine.Ruin = true;
        Mine.Marker = -1;
        Mine.Level = 4;
        Mine.Timer = 7;
        TestTrue(TEXT("Reclaim ruin without marker"), G.GMBuild(1, Ring[3], ESite::Mine).IsEmpty() &&
                 Mine.Level == 1 && Mine.Timer == 0 && Mine.Income > 0 && !Mine.Ruin && Mine.Side == 1);
        Markers[Ring[3]] = -1;
        TestFalse(TEXT("Only camps have GM upgrades"), G.GMUpgradeCamp(Ring[3]).IsEmpty());
        for (int32 I = 0; I < Markers.Num(); ++I)
            if (Markers[I] != G.Tiles[I].Marker)
                return false;
        TestEqual(TEXT("Free construction"), G.Gold[1], 100);
        TestEqual(TEXT("No draws or expansion"), G.Random.GetCurrentSeed(), Seed);

        G.Start(G.MapFor(Mobile), 23);
        const auto& C = G.Cards[Ground];
        auto& Camp = G.Tiles[Cell];
        TestTrue(TEXT("Camp in countdown"), G.GMBuild(0, Cell, ESite::Camp, Ground).IsEmpty() &&
                 Camp.Card == Ground && Camp.HP == C.BuildingHP && Camp.BuiltTick == INDEX_NONE);
        G.Tick = 1;
        Camp.Timer = C.Spawn;
        G.Step();
        if (!TestEqual(TEXT("Camp produces"), G.Army.Num(), 1))
            return false;
        Camp.HP -= 10;
        TestTrue(TEXT("Upgrade without heal"), G.GMUpgradeCamp(Cell).IsEmpty() && Camp.Level == 2 &&
                 Camp.HP == C.BuildingHP - 10 && G.Gold[0] == 100);
        TestFalse(TEXT("Level cap"), G.GMUpgradeCamp(Cell).IsEmpty());
        Camp.Timer = C.AdvancedSpec.Spawn;
        G.Step();
        TestTrue(TEXT("Only new soldiers advance"), G.Army.Num() == 2 && G.Army[0].Form == EUnitForm::Base &&
                 G.Army[1].Form == EUnitForm::Advanced && G.Army[1].HP == C.AdvancedSpec.HP);
        G.Winner = 0;
        TestFalse(TEXT("No post-match placement"), G.GMSpawn(0, Cell, Ground, false).IsEmpty());
        TestFalse(TEXT("No post-match build"), G.GMBuild(0, Ring[1], ESite::Mine).IsEmpty());
    }
    G.Start(G.MapFor(false), 23);
    for (int32 I = 0; I < G.Cards.Num(); ++I)
        for (bool Advanced : {false, true})
        {
            const auto& C = G.Cards[I];
            if (!G.GMSpawn(I % 2, G.Castle[I % 2], I, Advanced).IsEmpty())
                return false;
            const auto& U = G.Army.Last();
            TestTrue(TEXT("Both forms can be placed"), U.Card == I && U.HP == G.MaxHP(U) &&
                     C.BattleName(U.Side, U.Form) == (Advanced ? C.AdvName : C.Name));
        }
    for (int32 I = 0; I < 180; ++I)
        G.Step();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPopulationTest, "ZGame.Landscape.Population",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPopulationTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle B;
    if (!B.Load())
        return false;
    for (bool Mobile : {false, true})
        for (int32 Side : {0, 1})
        {
            B.Start(B.MapFor(Mobile), 123);
            B.Tick = 1;
            const int32 PreviousLimit = Mobile ? 60 : 120;
            const int32 Card = B.Deck[Side][0];
            const int32 Home = B.Tiles[B.Castle[Side]].Adjacent[0];
            auto& Camp = B.Tiles[Home];
            Camp.Site = ESite::Camp;
            Camp.Card = Card;
            Camp.Marker = -1;
            Camp.HP = Camp.MaxHP = B.Cards[Card].BuildingHP;
            Camp.Timer = B.Cards[Card].Spawn;
            for (int32 I = 0; I < B.Tiles.Num() && B.Army.Num() < PreviousLimit; ++I)
            {
                const auto& T = B.Tiles[I];
                if (T.Site != ESite::Empty || T.Side != Side || T.Terrain || B.Distance(I, Home) < 2)
                    continue;
                for (int32 J = 0; J < 4; ++J)
                    B.Army.Add(FSoldier{Side, Card, I, -1, B.Cards[Card].HP});
            }
            TestEqual(TEXT("Filled to former limit"), B.Population(Side), PreviousLimit);
            B.Step();
            TestEqual(TEXT("Camp keeps spawning"), B.Population(Side), PreviousLimit + 1);
            const int32 Serial = B.Army.Last().Serial;
            B.Army[0].HP = 0;
            B.Step();
            TestTrue(TEXT("Selection survives compaction"), B.Soldier(Serial) == &B.Army.Last());
            B.Army.Last().HP = 0;
            Camp.Timer = B.Cards[Card].Spawn;
            B.Step();
            TestNull(TEXT("A replacement cannot inherit selection"), B.Soldier(Serial));
            TestEqual(TEXT("Camp replaced casualty"), B.Population(Side), PreviousLimit);
        }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZLoadTest, "ZGame.Landscape.Army",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZLoadTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle B;
    if (!B.Load())
        return false;
    for (int32 N : {120, 240, 480})
    {
        TArray<double> Times;
        for (int32 Round = 0; Round < 4; ++Round)
        {
            B.Start(2, Round + 1);
            B.Tick = 0;
            B.Gold[1] = 0;
            TArray<int32> Ground;
            for (int32 I = 0; I < B.Tiles.Num(); ++I)
                if (!B.Tiles[I].Terrain && B.Tiles[I].Site == ESite::Empty)
                    Ground.Add(I);
            if (Ground.Num() < 50)
                return false;
            for (int32 I = 0; I < N; ++I)
            {
                int32 Card = (I / 2) % 3;
                B.Army.Add(FSoldier{I % 2, Card, Ground[Ground.Num() / 2 - 25 + (I / 2) % 50], -1, B.Cards[Card].HP});
            }
            for (int32 J = 0; J < 35; ++J)
            {
                double Begin = FPlatformTime::Seconds();
                B.Step();
                Times.Add((FPlatformTime::Seconds() - Begin) * 1000);
            }
        }
        Times.Sort();
        UE_LOG(LogTemp, Display, TEXT("ZPerf %d initial, p50 %.3f ms p95 %.3f ms"), N, Times[70], Times[133]);
    }
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "ZBattleHUD.h"
#include "ZSeraphLight.h"
#include "ZArcheryLight.h"
#include "ZCavalryLight.h"
#include "ZCryptLight.h"
#include "ZGraveyardLight.h"
#include "ZManorLight.h"
#include "ZOssuaryMist.h"
#include "ZRoostLight.h"
#include "ZFoundryLight.h"
#include "ZObservatoryLight.h"
#include "ZSanctumLight.h"
#include "ZCourtyard.h"
#include "ZLandscapeUI.h"
#include "ZTable.h"
#include "ZPlagueVisual.h"
#include "Camera/CameraTypes.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Input/HittestGrid.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPlagueVisualTest, "ZGame.Landscape.PlagueAura",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPlagueVisualTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (double Pitch : {16.5, 42.})
    {
        const FVector Look = FRotator(-Pitch, 0, 0).Vector();
        const FVector Up = Look.Cross(FVector::RightVector);
        auto Sample = [&](int32 Ms, int32 Serial, bool Mobile)
        {
            FSurface Ground, Glow;
            FPlagueVisual::Draw(Ground, Glow, FVector::ZeroVector, -Look * 700, FVector::RightVector,
                                Up, 1.f, Ms, Serial, Mobile);
            for (const auto* Part : {&Ground, &Glow})
            {
                TestTrue(TEXT("All vertices above the floor"), !Part->P.IsEmpty() &&
                    !Part->P.ContainsByPredicate([](FVector V) { return V.ContainsNaN() || V.Z < 0; }));
                TestFalse(TEXT("No invalid triangle indices"), Part->Indices.ContainsByPredicate(
                    [Part](int32 I) { return !Part->P.IsValidIndex(I); }));
            }
            return MoveTemp(Ground.P);
        };
        const auto Ring = Sample(550, 1, false);
        TestTrue(TEXT("Pause and countdown loop"), Ring == Sample(550, 1, false) &&
            Ring == Sample(550 - FPlagueVisual::PeriodMs, 1, false));
        TestTrue(TEXT("Motion and offset between carriers"), Ring != Sample(750, 1, false) && Ring != Sample(550, 2, false));
        TestTrue(TEXT("Lighter mobile mesh"), Sample(550, 1, true).Num() < Ring.Num());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCollapseTest, "ZGame.Landscape.BuildingCollapse",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCollapseTest::RunTest(const FString&)
{
    using namespace ZGame;
    FTileVisual View;
    FTile T;
    T.Ruin = true;
    TestTrue(TEXT("No flash for a mystery ruin"), View.CollapseAge(T, 0) < 0);
    T.Ruin = false;
    T.Site = ESite::Camp;
    View.CanvasRatio = 1;
    TestEqual(TEXT("Lethal hit before cleanup"), View.CollapseAge(T, 1), 0.f);
    View.Update(1, 1.1);
    T.Site = ESite::Empty;
    T.Ruin = true;
    TestEqual(TEXT("Capture preserves the collapse"), View.CollapseAge(T, 1.25), .25f);
    TestEqual(TEXT("Paused"), View.CollapseAge(T, 1.25), .25f);
    TestTrue(TEXT("Expires once"), View.CollapseAge(T, 2.2) < 0 && View.CollapseAge(T, 3) < 0);
    T.Site = ESite::Castle;
    T.Ruin = false;
    T.HP = 100;
    TestTrue(TEXT("Live castle resets the previous effect"), View.CollapseAge(T, 3.5) < 0);
    View.CanvasRatio = 1;
    T.HP = 0;
    TestEqual(TEXT("Castle remains a site"), View.CollapseAge(T, 4), 0.f);
    T.HP = 100;
    TestTrue(TEXT("New building cancels debris"), View.CollapseAge(T, 4.1) < 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCaptureFlashTest, "ZGame.Landscape.CaptureFlash",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCaptureFlashTest::RunTest(const FString&)
{
    FTileVisual Tile;
    Tile.Update(0, 0.);
    TestEqual(TEXT("No flash on initial ownership"), Tile.CaptureOpacity(0.), 0.f);
    TestFalse(TEXT("Initial territory has no border"), Tile.CaptureMark(0., false, 0).IsSet());
    TestTrue(TEXT("Red takes the tile"), Tile.Update(1, 1.));
    TestEqual(TEXT("Starts at full opacity"), Tile.CaptureOpacity(1.), 1.f);
    TestFalse(TEXT("Unchanged ownership does not restart the flash"), Tile.Update(1, 1.1));
    TestEqual(TEXT("Linear fade"), Tile.CaptureOpacity(1.15), .5f);
    TestEqual(TEXT("Expires after 300 ms"), Tile.CaptureOpacity(1.3), 0.f);
    const auto Red = Tile.CaptureMark(1.3, false, 0);
    const auto Sand = Tile.CaptureMark(1.3, true, 0);
    TestTrue(TEXT("Stone retains a red edge when the flash ends"),
             Red && Red->Edge.R > Red->Edge.B && Red->Edge.A == .15f && Red->Flash == 0);
    TestTrue(TEXT("Sand retains a stronger edge and wash"),
             Red && Sand && Sand->Edge.A == .36f && Sand->FillScale > Red->FillScale);
    Tile.Update(0, 2.);
    TestEqual(TEXT("Blue can recapture"), Tile.CaptureOpacity(2.), 1.f);
    const auto Blue = Tile.CaptureMark(2., false, 0);
    TestTrue(TEXT("Recapture replaces the colour at full intensity"),
             Blue && Blue->Edge.B > Blue->Edge.R && Blue->Edge.A == 1.f);
    Tile.Update(1, 2.1);
    TestEqual(TEXT("Rapid recapture restarts the flash"), Tile.CaptureOpacity(2.1), 1.f);
    Tile.Update(1, 62.);
    const auto Held = Tile.CaptureMark(62., false, 0);
    TestTrue(TEXT("Only the latest owner persists without another flash"),
             Held && Red && Held->Edge == Red->Edge && Held->Flash == 0);
    Tile.Update(INDEX_NONE, 63.);
    TestEqual(TEXT("Neutral terrain stays clear"), Tile.CaptureOpacity(63.), 0.f);
    TestFalse(TEXT("Neutral terrain clears the edge"), Tile.CaptureMark(63., true, INDEX_NONE).IsSet());
    Tile.Update(1, 64.);
    TestFalse(TEXT("Initial red ownership after reset has no edge"), Tile.CaptureMark(64., false, 1).IsSet());
    for (int32 Home : {0, 1})
    {
        for (bool Desert : {false, true})
        {
            FTileVisual View;
            View.Update(1 - Home, 0.);
            const auto Away = View.CaptureMark(1., Desert, Home);
            TestTrue(TEXT("Loading occupied land restores its tint without replaying the flash"),
                     Away && Away->Flash == 0 && (Home ? Away->Edge.B > Away->Edge.R : Away->Edge.R > Away->Edge.B));
            View.Update(Home, 2.);
            const auto Peak = View.CaptureMark(2., Desert, Home);
            const auto Half = View.CaptureMark(2.15, Desert, Home);
            TestTrue(TEXT("Reclaim flashes in the home colour and fades both fill and edge to zero"),
                     Peak && Half && (Home ? Peak->Edge.R > Peak->Edge.B : Peak->Edge.B > Peak->Edge.R) &&
                     Half->Edge.A == .5f && FMath::IsNearlyEqual(Half->FillScale, Peak->FillScale * .5f));
            TestFalse(TEXT("No home colour remains at 300 ms"), View.CaptureMark(2.3, Desert, Home).IsSet());
            View.Update(Home, 3.);
            TestFalse(TEXT("Friendly movement stays clear"), View.CaptureMark(3., Desert, Home).IsSet());
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBuildingOpacityTest, "ZGame.Landscape.BuildingOpacity",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBuildingOpacityTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    Game.Tiles.SetNum(2);
    auto& Site = Game.Tiles[0];
    Site.Site = ESite::Camp;
    Site.Side = 0;
    auto Opacity = [&](float Phase = 1.f) { return FTileVisual::BuildingOpacity(Site, Game.Army, Phase); };
    constexpr float Faded = 135.f / 255.f;

    Game.Army.Add(FSoldier{0, 0, 1, -1, 100});
    Game.Army[0].Next = 0;
    Game.IndexArmy();
    TestEqual(TEXT("Reserving the building cell does not fade it"), Opacity(), 1.f);
    Game.Army[0].Cell = 0;
    Game.Army[0].Next = 1;
    Game.IndexArmy();
    TestEqual(TEXT("Occupied until the outgoing step completes"), Opacity(), Faded);
    TestEqual(TEXT("Construction starts transparent"), Opacity(0.f), 0.f);
    TestEqual(TEXT("Construction and occupancy multiply"), Opacity(.175f), Faded * .5f);
    Game.Army[0].Cell = 1;
    Game.Army[0].Next = INDEX_NONE;
    Game.IndexArmy();
    TestEqual(TEXT("Last departure restores the building"), Opacity(), 1.f);

    Game.Army[0].Cell = 0;
    Game.Army.Add(FSoldier{1, 0, 0, -1, 100});
    Game.IndexArmy();
    TestEqual(TEXT("Multiple occupants fade only once"), Opacity(), Faded);
    Game.Army[0].HP = 0;
    TestEqual(TEXT("An enemy alone still counts"), Opacity(), Faded);
    Game.Army[1].HP = 0;
    TestEqual(TEXT("Last death restores the building before reindexing"), Opacity(), 1.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBuildingSpacingTest, "ZGame.Landscape.BuildingSpacing",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBuildingSpacingTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load())
        return false;
    const FColor Mask[] = {FColor::Transparent, FColor::White, FColor::Transparent, FColor(0, 0, 0, 63),
                           FColor::Transparent, FColor::Transparent, FColor(0, 0, 0, 64), FColor::Transparent};
    TestEqual(TEXT("Span across rows ignores faint fringes"), AbbeyBodyFraction(Mask, 4, 2), .5f);
    TMap<FString, ESite> Art;
    Art.Add(AbbeyAsset(TEXT("keep")), ESite::Castle);
    Art.Add(AbbeyAsset(TEXT("citadel")), ESite::Castle);
    Art.Add(AbbeyAsset(TEXT("mine")), ESite::Mine);
    Art.Add(AbbeyAsset(TEXT("mine_lv2")), ESite::Mine);
    for (const auto& Card : Game.Cards)
    {
        Art.Add(AbbeyCamp(Card.Id), ESite::Camp);
        Art.Add(AbbeyCamp(Card.Id, 2), ESite::Camp);
    }
    for (const auto& Tower : Game.Towers)
        Art.Add(AbbeyTower(Tower), ESite::Tower);

    for (const auto& Entry : Art)
    {
        FImage Image;
        const FString Path = FPaths::ProjectContentDir() / TEXT("B") / (Entry.Key + TEXT(".png"));
        if (!TestTrue(Path, FImageUtils::LoadImage(*Path, Image) && Image.SizeX == 256 && Image.SizeY == 256))
            return false;
        Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        const float Fraction = AbbeyBodyFraction(Image.AsBGRA8().GetData(), Image.SizeX, Image.SizeY);
        FTile Tile;
        Tile.Site = Entry.Value;
        for (float Step : {112.f, 98.f})
        {
            Tile.Side = 0;
            const auto Blue = AbbeyLayout(Tile, Step, Fraction);
            Tile.Side = 1;
            const auto Red = AbbeyLayout(Tile, Step, Fraction);
            const float Target = Step * (Tile.Site == ESite::Castle ? .94f : .90f);
            TestTrue(Entry.Key + TEXT(" same centred footprint on both sides"),
                     FMath::IsNearlyEqual(Blue.Width, Target, .001f) && Blue.Width == Red.Width &&
                     Blue.Canvas == Red.Canvas && Blue.Canvas * Fraction <= Target + .001f);
            if (Fraction >= .72f)
                TestTrue(Entry.Key + TEXT(" body fills target width"),
                         FMath::IsNearlyEqual(Blue.Canvas * Fraction, Target, .001f));
            TestTrue(Entry.Key + TEXT(" caps narrow tower height"), Blue.Canvas <= Step * 1.25f);
            const auto Peak = AbbeyLayout(Tile, Step, Fraction, 1.12f * FBuildingImpact::Sample(.078f).Pulse);
            TestTrue(Entry.Key + TEXT(" simultaneous bounces leave a gap"), Peak.Width <= Step * .95f);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArcheryLightTest, "ZGame.Landscape.ArcheryLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArcheryLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
    {
        auto Sample = [Mobile](bool Upgraded, bool Red, int32 Age)
        {
            FSurface Light;
            DrawArcheryLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red, 2.f, 12, 1.f, Age, Mobile, Upgraded);
            return Light;
        };
        const auto Plain = Sample(false, false, 245);
        const auto Winged = Sample(true, false, 245);
        const auto Mirrored = Sample(true, true, 245);
        const auto Idle = Sample(true, false, INDEX_NONE);
        const auto End = Sample(true, false, FMarchPose::SpawnDurationMs);
        const auto AtWingTip = [](FVector P) { return P.Z > -118. && P.Y > 57.; };
        TestTrue(TEXT("Only the advanced camp has wing-tip glints"),
                 !Plain.P.ContainsByPredicate(AtWingTip) && Winged.P.ContainsByPredicate(AtWingTip));
        TestTrue(TEXT("No residual burst after production"), Idle.P == End.P && Idle.Colors == End.Colors);
        if (!TestEqual(TEXT("Both sides draw identical geometry counts"), Winged.P.Num(), Mirrored.P.Num()))
            return false;
        for (int32 I = 0; I < Winged.P.Num(); ++I)
            if (!Winged.P[I].Equals(Mirrored.P[I] * FVector(1, -1, 1)))
                return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSanctumLightTest, "ZGame.Landscape.SanctumLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSanctumLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        const auto Sample = [=](float Time, bool Red = false, float Opacity = 1.f)
        {
            FSurface Light;
            DrawSanctumLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced, 12, Time,
                              Opacity, Mobile);
            return Light;
        };
        const auto Blue = Sample(2.f), Red = Sample(2.f, true), Paused = Sample(2.f);
        TestTrue(TEXT("Hidden chapel emits no light"), Sample(2.f, false, 0.f).P.IsEmpty());
        TestTrue(TEXT("Paused light holds its position and intensity"), Blue.P == Paused.P && Blue.Colors == Paused.Colors);
        TestTrue(TEXT("Window breathes on both levels"), Blue.Colors != Sample(2.8f).Colors);
        if (!TestEqual(TEXT("Matching light geometry"), Blue.P.Num(), Red.P.Num()))
            return false;
        for (int32 I = 0; I < Blue.P.Num(); ++I)
            if (!Blue.P[I].Equals(Red.P[I] * FVector(1, -1, 1)))
            {
                AddError(FString::Printf(TEXT("Sanctum mirror mismatch at vertex %d"), I));
                return false;
            }
        bool WingLight = false;
        for (int32 Frame = 0; Frame < 96; ++Frame)
            for (const FVector& P : Sample(Frame / 30.f).P)
            {
                if (FMath::Abs(P.Y) > 122 || P.Z > (Advanced ? -50 : -54) || P.Z < -248)
                {
                    AddError(FString::Printf(TEXT("Sanctum level %d frame %d outside footprint at (%.2f, %.2f)"),
                                             Advanced ? 2 : 1, Frame, P.Y + 128., -P.Z));
                    return false;
                }
                WingLight |= P.Y < -50 && P.Z > -170;
            }
        TestEqual(TEXT("Only the priest camp lights the outer wings"), WingLight, Advanced);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCavalryLightTest, "ZGame.Landscape.CavalryLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCavalryLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
        for (bool Royal : {false, true})
        {
            const auto Sample = [=](int32 Age, bool Red = false, float Alpha = 1.f)
            {
                FSurface Light;
                DrawCavalryLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red, Alpha, Age, Mobile, Royal);
                return Light;
            };
            TestTrue(TEXT("No cavalry burst before arrival or after its end"),
                     Sample(INDEX_NONE).P.IsEmpty() && Sample(FMarchPose::SpawnDurationMs).P.IsEmpty());
            TestTrue(TEXT("Hidden camp does not emit light"), Sample(221, false, 0).P.IsEmpty());
            const auto Crest = Sample(115), Paused = Sample(115);
            TestTrue(TEXT("A paused horse glint holds"), !Crest.P.IsEmpty() && Crest.P == Paused.P &&
                     Crest.Colors == Paused.Colors);
            TestTrue(TEXT("Both lamps ignite"), Sample(221).P.ContainsByPredicate(
                [](FVector P) { return P.Z < -180 && FMath::Abs(P.Y) > 40; }));
            TestEqual(TEXT("Only royal cavalry lights the crown"), Sample(312).P.ContainsByPredicate(
                [](FVector P) { return P.Z > -109 && FMath::Abs(P.Y) < 17; }), Royal);
            for (int32 Ms = 0; Ms < FMarchPose::SpawnDurationMs; Ms += 16)
            {
                const auto Blue = Sample(Ms), Red = Sample(Ms, true);
                if (Blue.Colors != Red.Colors || Blue.P.Num() != Red.P.Num())
                    return false;
                for (int32 I = 0; I < Blue.P.Num(); ++I)
                {
                    const FVector P = Blue.P[I];
                    if (!P.Equals(Red.P[I] * FVector(1, -1, 1)) || FMath::Abs(P.Y) > 122 || P.Z > -72 || P.Z < -248)
                        return false;
                }
            }
        }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCryptLightTest, "ZGame.Landscape.CryptLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCryptLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    struct FCryptFrame { FSurface Light, Fog; };
    const FAtlasRect Smoke{0, {0, 0}, {256, 256}, {1. / 256, 1. / 256}};
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        auto Sample = [&](float Time, int32 Age, bool Red = false, float Alpha = 1.f, int32 Cell = 136)
        {
            FCryptFrame F;
            DrawCryptLight(F.Light, F.Fog, Smoke, FVector::ZeroVector, FVector::UpVector, 256,
                           Red, Advanced, Cell, Time, Alpha, Age, Mobile);
            return F;
        };
        const auto Idle = Sample(3.f, INDEX_NONE), Moving = Sample(3.37f, INDEX_NONE);
        const auto Other = Sample(3.f, INDEX_NONE, false, 1.f, 137), Hidden = Sample(3.f, 150, false, 0.f);
        const auto Peak = Sample(3.f, 150), Held = Sample(3.f, 150), Red = Sample(3.f, 150, true);
        const auto End = Sample(3.f, FMarchPose::SpawnDurationMs);
        TestTrue(TEXT("Moving flame and mist"), !Idle.Light.P.IsEmpty() && !Idle.Fog.P.IsEmpty() &&
                 Idle.Light.P != Moving.Light.P && Idle.Fog.P != Moving.Fog.P);
        TestTrue(TEXT("Adjacent camps drift independently"), Idle.Light.P != Other.Light.P && Idle.Fog.P != Other.Fog.P);
        TestTrue(TEXT("Hidden camp"), Hidden.Light.P.IsEmpty() && Hidden.Fog.P.IsEmpty());
        TestTrue(TEXT("Pause holds both layers"), Peak.Light.P == Held.Light.P && Peak.Light.Colors == Held.Light.Colors &&
                 Peak.Fog.P == Held.Fog.P && Peak.Fog.Colors == Held.Fog.Colors);
        TestTrue(TEXT("Arrival brightens the fire and then settles"), Peak.Light.Colors != Idle.Light.Colors &&
                 Idle.Light.Colors == End.Light.Colors && Idle.Light.P == End.Light.P);
        TestEqual(TEXT("Second wisp above the right graves"), Idle.Light.P.ContainsByPredicate(
                  [](const FVector& P){return P.Y > 42 && P.Z < -156;}), Advanced);
        for (bool Fog : {false, true})
        {
            const auto& A = Fog ? Peak.Fog : Peak.Light;
            const auto& B = Fog ? Red.Fog : Red.Light;
            if (!TestTrue(TEXT("Red and blue use the same layers"), A.P.Num() == B.P.Num() && A.Colors == B.Colors))
                return false;
            for (int32 I = 0; I < A.P.Num(); ++I)
                if (!A.P[I].Equals(B.P[I] * FVector(1, -1, 1)))
                    return false;
        }
        for (int32 N = 0; N < 120; ++N)
        {
            const auto F = Sample(N / 15.f, (N * 33) % 650);
            for (const auto* Layer : {&F.Light, &F.Fog})
                for (const FVector& P : Layer->P)
                    if (P.ContainsNaN() || FMath::Abs(P.Y) > 122 || P.Z > -61 || P.Z < -248)
                        return false;
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZManorLightTest, "ZGame.Landscape.ManorLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZManorLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    struct FLayers { FSurface Light, Ink; };
    for (bool Advanced : {false, true})
    for (bool Mobile : {false, true})
    {
        const auto Sample = [&](float Time, int32 Age, bool Red = false, float Alpha = 1.f, int32 Cell = 136)
        {
            FLayers F;
            DrawManorLight(F.Light, F.Ink, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced,
                           Cell, Time, Alpha, Age, Mobile);
            return F;
        };
        const auto Idle = Sample(2, INDEX_NONE), Loop = Sample(6, INDEX_NONE), End = Sample(2, FMarchPose::SpawnDurationMs);
        const auto Hidden = Sample(2, 188, false, 0), Burst = Sample(2, 188), Mirror = Sample(2, 188, true);
        const auto Held = Sample(2, 188);
        TestTrue(TEXT("Hidden facade has no light or bats"), Hidden.Ink.P.IsEmpty() && Hidden.Light.P.IsEmpty());
        TestTrue(TEXT("Only real arrivals release bats"), Idle.Ink.P.IsEmpty() && !Burst.Ink.P.IsEmpty());
        TestTrue(TEXT("Four second heartbeat and glints"), Idle.Light.P == Loop.Light.P && Idle.Light.Colors == Loop.Light.Colors);
        TestTrue(TEXT("Stagger the flicker by site"), Idle.Light.P != Sample(2, INDEX_NONE, false, 1, 137).Light.P);
        TestTrue(TEXT("Crown glints only on the upper tier"), Idle.Light.P.ContainsByPredicate(
            [](FVector P) { return P.Z > -46; }) == Advanced);
        for (auto Member : {&FLayers::Light, &FLayers::Ink})
        {
            const auto& A = Burst.*Member;
            const auto& B = Mirror.*Member;
            TestTrue(TEXT("Pause holds the arrival"), A.P == (Held.*Member).P && A.Colors == (Held.*Member).Colors);
            TestTrue(TEXT("No afterimage"), (Idle.*Member).P == (End.*Member).P && (Idle.*Member).Colors == (End.*Member).Colors);
            if (!TestTrue(TEXT("Same colors and particle count"), A.Colors == B.Colors && A.P.Num() == B.P.Num()))
                return false;
            for (int32 I = 0; I < A.P.Num(); ++I)
                if (!A.P[I].Equals(B.P[I] * FVector(1, -1, 1)))
                {
                    AddError(TEXT("Vampire effect did not mirror with its facade"));
                    return false;
                }
        }
        for (int32 N = 0; N <= 120; ++N)
        {
            const auto F = Sample(N / 30.f, N * FMarchPose::SpawnDurationMs / 120);
            for (const auto* Layer : {&F.Light, &F.Ink})
                for (const FVector& P : Layer->P)
                    if (P.ContainsNaN() || FMath::Abs(P.Y) > 124 || P.Z > 0 || P.Z < -248)
                    {
                        AddError(FString::Printf(TEXT("Manor effect outside its tile at step %d: %s"), N, *P.ToString()));
                        return false;
                    }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRoostLightTest, "ZGame.Landscape.RoostLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRoostLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Advanced : {false, true})
    for (bool Mobile : {false, true})
    {
        const auto Sample = [=](float Time, int32 Age = INDEX_NONE, bool Red = false, float Alpha = 1.f)
        {
            FSurface S;
            DrawRoostLight(S, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced, 136, Time, Alpha, Age, Mobile);
            return S;
        };
        const auto Idle = Sample(2), End = Sample(2, FMarchPose::SpawnDurationMs);
        TestTrue(TEXT("Eyes breathe between arrivals"), Idle.Colors != Sample(2.7f).Colors);
        TestTrue(TEXT("No lingering wings"), Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("No light from a hidden roost"), Sample(2, 200, false, 0).P.IsEmpty());
        const auto Born = Sample(2, 200), Paused = Sample(2, 200), Red = Sample(2, 200, true);
        TestTrue(TEXT("A birth adds spectral wings"), Born.P.Num() > Idle.P.Num());
        TestTrue(TEXT("Pausing freezes the burst"), Born.P == Paused.P && Born.Colors == Paused.Colors);
        bool Mirrored = Red.P.Num() == Born.P.Num() && Red.Colors == Born.Colors;
        for (int32 I = 0; Mirrored && I < Born.P.Num(); ++I)
            Mirrored = Red.P[I].Equals(FVector(0, -Born.P[I].Y, Born.P[I].Z));
        TestTrue(TEXT("All lights mirror with the red facade"), Mirrored);
        for (int32 Age = 0; Age <= FMarchPose::SpawnDurationMs; Age += 15)
        {
            const auto Frame = Sample(2 + Age * .001f, Age);
            if (Frame.P.ContainsByPredicate([](FVector V){ return FMath::Abs(V.Y) > 116 || V.Z > 0 || V.Z < -248; }))
            {
                AddError(TEXT("Roost light spills into adjacent sites"));
                return false;
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZOssuaryMistTest, "ZGame.Landscape.OssuaryMist",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZOssuaryMistTest::RunTest(const FString&)
{
    using namespace ZGame;
    struct FFrameLayers { FSurface Light, Fog; };
    const FAtlasRect Smoke{0, {0, 0}, {256, 256}, {1. / 256, 1. / 256}};
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        const auto Sample = [&](float Time, int32 Age, bool Red = false, float Alpha = 1.f, int32 Cell = 136)
        {
            FFrameLayers Frame;
            DrawOssuaryMist(Frame.Light, Frame.Fog, Smoke, FVector::ZeroVector, FVector::UpVector, 256,
                            Red, Advanced, Cell, Time, Alpha, Age, Mobile);
            return Frame;
        };
        const auto Idle = Sample(3, INDEX_NONE), Later = Sample(3.4f, INDEX_NONE);
        const auto Next = Sample(3, INDEX_NONE, false, 1, 137), Hidden = Sample(3, 140, false, 0);
        const auto Burst = Sample(3, 140), Red = Sample(3, 140, true), Held = Sample(3, 140);
        const auto End = Sample(3, FMarchPose::SpawnDurationMs);
        TestTrue(TEXT("Invisible grave emits nothing"), Hidden.Light.P.IsEmpty() && Hidden.Fog.P.IsEmpty());
        TestTrue(TEXT("Rolling fog and spores vary by time and cell"), Idle.Fog.P != Later.Fog.P &&
                 Idle.Light.P != Later.Light.P && Idle.Fog.P != Next.Fog.P);
        TestTrue(TEXT("Spawn adds plumes and spores"), Burst.Fog.P.Num() > Idle.Fog.P.Num() &&
                 Burst.Light.P.Num() > Idle.Light.P.Num());
        for (bool Fog : {false, true})
        {
            const auto& A = Fog ? Burst.Fog : Burst.Light;
            const auto& B = Fog ? Red.Fog : Red.Light;
            const auto& Pause = Fog ? Held.Fog : Held.Light;
            const auto& Rest = Fog ? Idle.Fog : Idle.Light;
            const auto& Settled = Fog ? End.Fog : End.Light;
            TestTrue(TEXT("Pause holds the burst"), A.P == Pause.P && A.Colors == Pause.Colors);
            TestTrue(TEXT("No burst residue"), Rest.P == Settled.P && Rest.Colors == Settled.Colors);
            if (!TestTrue(TEXT("Equal emission on both sides"), A.Colors == B.Colors && A.P.Num() == B.P.Num()))
                return false;
            for (int32 I = 0; I < A.P.Num(); ++I)
                if (!A.P[I].Equals(B.P[I] * FVector(1, -1, 1)))
                {
                    AddError(TEXT("Mist did not follow the mirrored coffin"));
                    return false;
                }
        }
        for (int32 N = 0; N <= 144; ++N)
        {
            const auto F = Sample(N / 30.f, (N * 17) % FMarchPose::SpawnDurationMs);
            for (const auto* Layer : {&F.Light, &F.Fog})
                for (const FVector& P : Layer->P)
                    if (P.ContainsNaN() || FMath::Abs(P.Y) > 124 || P.Z > -60 || P.Z < -248)
                    {
                        AddError(TEXT("Mist outside the grave plate"));
                        return false;
                    }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGraveyardLightTest, "ZGame.Landscape.GraveyardLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGraveyardLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    struct FLayers { FSurface Light, Fog; };
    const FAtlasRect Smoke{0, {0, 0}, {256, 256}, {1. / 256, 1. / 256}};
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        const auto Sample = [&](float Time, int32 Age, bool Red = false, float Alpha = 1.f, int32 Cell = 137)
        {
            FLayers Frame;
            DrawGraveyardLight(Frame.Light, Frame.Fog, Smoke, FVector::ZeroVector, FVector::UpVector, 256,
                               Red, Advanced, Cell, Time, Alpha, Age, Mobile);
            return Frame;
        };
        const auto Idle = Sample(3, INDEX_NONE), Moving = Sample(3.35f, INDEX_NONE);
        const auto Next = Sample(3, INDEX_NONE, false, 1, 138), Loop = Sample(7, INDEX_NONE);
        const auto Burst = Sample(3, 125), Red = Sample(3, 125, true), Held = Sample(3, 125);
        const auto End = Sample(3, FMarchPose::SpawnDurationMs), Hidden = Sample(3, 125, false, 0);
        TestTrue(TEXT("Hidden cemetery"), Hidden.Light.P.IsEmpty() && Hidden.Fog.P.IsEmpty());
        TestEqual(TEXT("Twin braziers on upgraded towers only"), Idle.Light.P.ContainsByPredicate(
                  [](FVector P) { return FMath::Abs(P.Y) > 45 && P.Z > -50; }), Advanced);
        if (!TestTrue(TEXT("Soul fire and mist present"), !Idle.Light.Colors.IsEmpty() && !Idle.Fog.P.IsEmpty()))
            return false;
        TestEqual(TEXT("Cyan or violet soul fire"), Idle.Light.Colors[0].R > Idle.Light.Colors[0].G, Advanced);
        for (auto Member : {&FLayers::Light, &FLayers::Fog})
        {
            const auto& A = Idle.*Member;
            const auto& B = Burst.*Member;
            const auto& R = Red.*Member;
            TestTrue(TEXT("Moving, staggered by cell"), A.P != (Moving.*Member).P && A.P != (Next.*Member).P);
            TestTrue(TEXT("Four-second loop"), A.P == (Loop.*Member).P && A.Colors == (Loop.*Member).Colors);
            TestTrue(TEXT("Spawn adds plumes"), B.P.Num() > A.P.Num());
            TestTrue(TEXT("Pause freezes motion"), B.P == (Held.*Member).P && B.Colors == (Held.*Member).Colors);
            TestTrue(TEXT("Returns to idle"), A.P == (End.*Member).P && A.Colors == (End.*Member).Colors);
            if (!TestTrue(TEXT("Both teams use the same emitters"), B.Colors == R.Colors && B.P.Num() == R.P.Num()))
                return false;
            for (int32 I = 0; I < B.P.Num(); ++I)
                if (!B.P[I].Equals(R.P[I] * FVector(1, -1, 1)))
                    return false;
        }
        for (int32 N = 0; N <= 120; ++N)
        {
            const auto F = Sample(N / 30.f, (N * 33) % 800);
            for (const auto* Layer : {&F.Light, &F.Fog})
                for (const FVector& P : Layer->P)
                    if (P.ContainsNaN() || FMath::Abs(P.Y) > 122 || P.Z > 0 || P.Z < -248)
                    {
                        AddError(TEXT("Graveyard effect outside the foundation or crown"));
                        return false;
                    }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFoundryLightTest, "ZGame.Landscape.FoundryLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFoundryLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        auto Sample = [=](float Time, int32 Age, bool Red = false, float Alpha = 1.f)
        {
            FSurface Light;
            DrawFoundryLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red,
                             Advanced, 12, Time, Alpha, Age, Mobile);
            return Light;
        };
        const auto Idle = Sample(2.f, INDEX_NONE), End = Sample(2.f, FMarchPose::SpawnDurationMs);
        const auto Burst = Sample(2.f, 295), Red = Sample(2.f, 295, true), Held = Sample(2.f, 295);
        TestTrue(TEXT("A hidden hall emits nothing"), Sample(2.f, 295, false, 0.f).P.IsEmpty());
        TestTrue(TEXT("Paused effects hold"), Held.P == Burst.P && Held.Colors == Burst.Colors);
        TestTrue(TEXT("Coals vary on the game clock"), Idle.Colors != Sample(2.4f, INDEX_NONE).Colors);
        TestTrue(TEXT("Crest burst expires"), Burst.P.Num() > Idle.P.Num() && Idle.P == End.P && Idle.Colors == End.Colors);
        TestEqual(TEXT("Only the tall furnace has a flame above the roof"),
                  Idle.P.ContainsByPredicate([](FVector P){ return P.Z > -56; }), Advanced);
        TestEqual(TEXT("Only the winged crest sweeps out past the orb"),
                  Burst.P.ContainsByPredicate([](FVector P){ return P.Y > 17 && P.Z > -145; }), Advanced);
        if (!TestEqual(TEXT("Mirrored vertex count"), Burst.P.Num(), Red.P.Num()))
            return false;
        for (int32 I = 0; I < Burst.P.Num(); ++I)
            if (!Burst.P[I].Equals(Red.P[I] * FVector(1, -1, 1)))
                return false;
        for (int32 Ms = 0; Ms <= 550; Ms += 10)
        {
            const auto Frame = Sample(Ms * .005f, Ms);
            for (const auto& P : Frame.P)
                if (P.ContainsNaN() || FMath::Abs(P.Y) > 122 || P.Z > 0 || P.Z < -248)
                    return false;
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSeraphLightTest, "ZGame.Landscape.SeraphLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSeraphLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
    {
        const auto Sample = [Mobile](float Time, int32 Age = INDEX_NONE, float Upgrade = -1.f,
                                     bool Red = false, float Alpha = 1.f)
        {
            FSurface Light;
            DrawSeraphLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red, 136, Time, Alpha,
                            Upgrade, Age, Mobile);
            return Light;
        };
        const auto Idle = Sample(2), End = Sample(2, FMarchPose::SpawnDurationMs);
        TestTrue(TEXT("Only the halo and ruby breathe at idle"), Idle.Colors != Sample(2.8f).Colors &&
                 !Idle.P.ContainsByPredicate([](FVector P){ return FMath::Abs(P.Y) > 48; }));
        TestTrue(TEXT("No residue after arrival"), Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("No light from a hidden building"), Sample(2, 270, -1, false, 0).P.IsEmpty());
        const auto Arrival = Sample(2, 270), Held = Sample(2, 270);
        const auto Upgrade = Sample(2, INDEX_NONE, FBuildingImpact::Duration * .5f);
        TestTrue(TEXT("Paused arrival holds its light"), Arrival.P == Held.P && Arrival.Colors == Held.Colors);
        TestTrue(TEXT("Upgrade and arrival light the same wings"), Arrival.P.Num() > Idle.P.Num() &&
                 Arrival.P == Upgrade.P && Arrival.Colors == Upgrade.Colors);
        uint8 Tips = 0;
        for (int32 Ms = 0; Ms <= FMarchPose::SpawnDurationMs; Ms += 10)
        {
            const auto Blue = Sample(Ms * .01f, Ms), Red = Sample(Ms * .01f, Ms, -1, true);
            if (Blue.Colors != Red.Colors || Blue.P.Num() != Red.P.Num())
                return false;
            for (int32 I = 0; I < Blue.P.Num(); ++I)
            {
                const FVector P = Blue.P[I];
                if (P.ContainsNaN() || !P.Equals(Red.P[I] * FVector(1, -1, 1)) ||
                    FMath::Abs(P.Y) > 122 || P.Z > 0 || P.Z < -248)
                    return false;
                if (FMath::Abs(P.Y + 9) > 36)
                {
                    const int32 Pair = P.Z > -85 ? 0 : P.Z < -200 ? 2 : 1;
                    Tips |= 1 << (Pair * 2 + (P.Y > 0));
                }
            }
        }
        TestEqual(TEXT("All six feather tips receive the sweep"), int32(Tips), 63);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZObservatoryLightTest, "ZGame.Landscape.ObservatoryLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZObservatoryLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    for (bool Mobile : {false, true})
    {
        const auto Sample = [Mobile](float Time, int32 Age, bool Red = false, float Alpha = 1.f)
        {
            FSurface Light;
            DrawObservatoryLight(Light, FVector::ZeroVector, FVector::UpVector, 256, Red,
                                 136, Time, Alpha, Age, Mobile);
            return Light;
        };
        const auto Idle = Sample(2, INDEX_NONE), End = Sample(2, FMarchPose::SpawnDurationMs);
        const auto Burst = Sample(2, 387), Held = Sample(2, 387);
        TestTrue(TEXT("Hidden observatory emits no light"), Sample(2, 235, false, 0).P.IsEmpty());
        TestTrue(TEXT("Orbit moves on the battle clock"), Idle.P != Sample(2.5f, INDEX_NONE).P);
        TestTrue(TEXT("Paused light holds"), Held.P == Burst.P && Held.Colors == Burst.Colors);
        TestTrue(TEXT("Only an arrival lights the door crest"),
                 !Idle.P.ContainsByPredicate([](FVector P) { return P.Z < -150; }) &&
                 Burst.P.ContainsByPredicate([](FVector P) { return P.Z < -150; }));
        TestTrue(TEXT("After arrival only the astrolabe shines"), Idle.P == End.P && Idle.Colors == End.Colors);
        for (int32 Frame = 0; Frame < 108; ++Frame)
        {
            const auto Blue = Sample(Frame / 30.f, Frame * 5), Red = Sample(Frame / 30.f, Frame * 5, true);
            if (Blue.P.Num() != Red.P.Num() || Blue.Colors != Red.Colors)
                return false;
            for (int32 I = 0; I < Blue.P.Num(); ++I)
            {
                const FVector P = Blue.P[I];
                if (!P.Equals(Red.P[I] * FVector(1, -1, 1)) || FMath::Abs(P.Y) > 92 || P.Z > 0 || P.Z < -248)
                {
                    AddError(FString::Printf(TEXT("Observatory frame %d vertex %d outside mirrored footprint"), Frame, I));
                    return false;
                }
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBuildingUpgradeTest, "ZGame.Landscape.BuildingUpgrade",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBuildingUpgradeTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load())
        return false;
    for (int32 Card = 0; Card < Game.Cards.Num(); ++Card)
    {
        FTile Tile;
        Tile.Site = ESite::Camp;
        Tile.Card = Card;
        const int32 Id = Game.Cards[Card].Id;
        const bool Infantry = Id == 1001 || Id == 1002;
        const FString Base = AbbeySite(Game, Tile);
        if (Infantry)
            TestEqual(TEXT("Infantry and pikemen start with the diamond crest"), Base, AbbeyAsset(TEXT("barracks")));
        if (Id == 1003)
            TestEqual(TEXT("Archers start with the plain bullseye"), Base, AbbeyAsset(TEXT("archery")));
        if (Id == 1004)
            TestEqual(TEXT("Monks start with the stone wings"), Base, AbbeyAsset(TEXT("sanctum")));
        if (Id == 1005)
            TestEqual(TEXT("Base foundry"), Base, AbbeyAsset(TEXT("foundry")));
        if (Id == 1006)
            TestEqual(TEXT("Heavy cavalry starts with the silver horse"), Base, AbbeyAsset(TEXT("stables")));
        if (Id == 1007)
            TestEqual(TEXT("Archmages start with the crystal spire"), Base, AbbeyAsset(TEXT("spire")));
        if (Id == 1008)
            TestEqual(TEXT("Angels start with the rose window"), Base, AbbeyAsset(TEXT("cathedral")));
        if (Id == 2001)
            TestEqual(TEXT("Skeleton camp starts with the stone cross"), Base, AbbeyAsset(TEXT("crypt")));
        if (Id == 2002)
            TestEqual(TEXT("Zombie camp starts with the broken coffin"), Base, AbbeyAsset(TEXT("ossuary")));
        if (Id == 2003)
            TestEqual(TEXT("Ghost camp starts with the hooded guardian"), Base, AbbeyAsset(TEXT("belfry_ghost_graveyard")));
        if (Id == 2004)
            TestEqual(TEXT("Gargoyle camp starts with the stone roost"), Base, AbbeyAsset(TEXT("roost")));
        if (Id == 2005)
            TestEqual(TEXT("Vampire camp starts with the blood gem"), Base, AbbeyAsset(TEXT("blood_manor")));
        Tile.Level = 2;
        const FString Expected = Infantry ? AbbeyAsset(TEXT("barracks_lv2"))
                                 : Id == 1003 ? AbbeyAsset(TEXT("archery_lv2"))
                                 : Id == 1004 ? AbbeyAsset(TEXT("sanctum_lv2"))
                                 : Id == 1005 ? AbbeyAsset(TEXT("foundry_lv2"))
                                 : Id == 1006 ? AbbeyAsset(TEXT("stables_lv2"))
                                 : Id == 1007 ? AbbeyAsset(TEXT("spire_lv2"))
                                 : Id == 1008 ? AbbeyAsset(TEXT("cathedral_lv2"))
                                 : Id == 2001 ? AbbeyAsset(TEXT("crypt_lv2"))
                                 : Id == 2002 ? AbbeyAsset(TEXT("ossuary_lv2"))
                                 : Id == 2003 ? AbbeyAsset(TEXT("belfry_ghost_graveyard_lv2"))
                                 : Id == 2004 ? AbbeyAsset(TEXT("roost_lv2"))
                                 : Id == 2005 ? AbbeyAsset(TEXT("blood_manor_lv2")) : Base;
        TestEqual(TEXT("Upgraded camps select their own crest"), AbbeySite(Game, Tile), Expected);
    }
    for (int32 Side : {0, 1})
    {
        Game.Start(Game.MapFor(false), 312);
        const auto& Ring = Game.Tiles[Game.Castle[Side]].Adjacent;
        const int32 Camp = Ring[0], Tower = Ring[1];
        if (!Game.GMBuild(Side, Camp, ESite::Camp, 0).IsEmpty() ||
            !Game.GMBuild(Side, Tower, ESite::Tower, 0).IsEmpty())
            return false;
        FTileVisual CampView, TowerView;
        CampView.Update(Side, 0.);
        TowerView.Update(Side, 0.);
        auto& C = Game.Tiles[Camp];
        auto& T = Game.Tiles[Tower];
        TestTrue(TEXT("Initial placement is quiet"), CampView.UpgradeAge(C, 0., 0) < 0 &&
                 TowerView.UpgradeAge(T, 0., 0) < 0);
        TestTrue(TEXT("GM camp upgrades during countdown"), Game.GMUpgradeCamp(Camp).IsEmpty() &&
                 CampView.UpgradeAge(C, 1., 0) == 0);
        TestTrue(TEXT("Paused feedback advances once, even after a rejected repeat"),
                 !Game.GMUpgradeCamp(Camp).IsEmpty() && CampView.UpgradeAge(C, 1.25, 0) == .25f &&
                 CampView.UpgradeAge(C, 1.82, 0) < 0);
        Game.Tick = 0;
        Game.Gold[Side] = 0;
        TestTrue(TEXT("Insufficient gold stays quiet"), !Game.Upgrade(Side, Tower).IsEmpty() &&
                 TowerView.UpgradeAge(T, 2., 3) < 0);
        Game.Gold[Side] = 1000;
        for (int32 Level = 2; Level <= 4; ++Level)
        {
            const double Now = 2. + Level * .25;
            TestTrue(TEXT("Each tower level and branch restarts the impact"),
                     Game.Upgrade(Side, Tower, Level == 4 ? Side + 1 : 0).IsEmpty() &&
                     TowerView.UpgradeAge(T, Now, 3) == 0);
            TowerView.Update(Side, Now + .125);
            TestEqual(TEXT("Redraw does not restart the effect"), TowerView.UpgradeAge(T, Now + .125, 4), .125f);
        }
        TestTrue(TEXT("Loading an upgraded tower stays quiet"), FTileVisual{}.UpgradeAge(T, 3.2, 4) < 0);
        auto Removed = TowerView;
        TowerView.Update(1 - Side, 3.25);
        TestTrue(TEXT("Changing ownership clears the impact"), TowerView.UpgradeAge(T, 3.25, 4) < 0);
        T.HP = 0;
        TestTrue(TEXT("Destruction immediately clears the impact"), Removed.UpgradeAge(T, 3.25, 4) < 0);
    }
    const auto Peak = FBuildingImpact::Sample(.078f), Echo = FBuildingImpact::Sample(.21f);
    TestTrue(TEXT("Cocos windup and peak"), FBuildingImpact::Sample(0).Pulse == .96f &&
             Peak.Pulse > 1.08f && Peak.Column == 1 && Peak.Surface * 255 > 161 &&
             Peak.MainAlpha == 1 && Peak.MainScale > 1.06f && Peak.EchoAlpha == 0);
    TestTrue(TEXT("Delayed echo and clean finish"), Echo.MainAlpha > 0 && Echo.EchoAlpha > 0 &&
             FBuildingImpact::Sample(.23f).Surface == 0 && FBuildingImpact::Sample(.31f).Pulse == 1 &&
             FBuildingImpact::Sample(.82f).EchoAlpha == 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampUpgradeTest, "ZGame.Landscape.CampUpgrade",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampUpgradeTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false))
        return false;
    for (const auto& Card : G.Cards)
        TestTrue(TEXT("Every enabled camp has a price without loading art"), Card.CampUpgradePrice > 0);
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    if (Archer == INDEX_NONE)
        return false;
    auto& Card = G.Cards[Archer];
    Card.Stars = 4;
    Card.Advanced = false;
    G.Deck[0] = {Archer};
    G.Start(G.MapFor(false), 312);
    G.Tick = 0;
    G.RedAuto = false;
    const int32 Cell = G.Castle[0] + 1;
    auto& Camp = G.Tiles[Cell];
    Camp.Marker = 2;
    if (!G.Build(0, Cell).IsEmpty() || Camp.Card != Archer)
        return false;
    const int32 Price = Card.CampUpgradePrice;
    G.Gold[0] = Price;
    TestEqual(TEXT("Four stars alone cannot upgrade"), G.Upgrade(0, Cell), FString(TEXT("未突破")));
    Card.Advanced = true;
    Camp.Timer = Card.Spawn;
    G.Step();
    if (!TestTrue(TEXT("Level one still spawns base soldiers after breakthrough"),
                  G.Army.Num() == 1 && G.Army[0].Form == EUnitForm::Base))
        return false;
    TestFalse(TEXT("Opponent cannot pay for our camp"), G.Upgrade(1, Cell).IsEmpty());
    TestFalse(TEXT("Camps have no tower branches"), G.Upgrade(0, Cell, 1).IsEmpty());
    Card.CampUpgradePrice = 0;
    TestFalse(TEXT("Missing price cannot grant a free level"), G.Upgrade(0, Cell).IsEmpty());
    Card.CampUpgradePrice = Price;
    TestEqual(TEXT("Invalid orders leave gold untouched"), G.Gold[0], Price);
    G.Gold[0] = Price - 1;
    TestTrue(TEXT("One gold short"), G.Upgrade(0, Cell) == TEXT("金币不足") &&
             G.Gold[0] == Price - 1 && Camp.Level == 1);
    ++G.Gold[0];
    Camp.HP -= 10;
    Camp.Timer = 1;
    TestTrue(TEXT("Exact payment upgrades without GM, healing or resetting production"),
             G.Upgrade(0, Cell).IsEmpty() && !G.GMUsed && G.Gold[0] == 0 && Camp.Level == 2 &&
             Camp.HP == Card.BuildingHP - 10 && Camp.MaxHP == Card.BuildingHP && Camp.Timer == 1);
    G.Gold[0] = Price;
    TestTrue(TEXT("Cannot buy twice"), !G.Upgrade(0, Cell).IsEmpty() && G.Gold[0] == Price);
    Camp.Timer = Card.AdvancedSpec.Spawn;
    G.Step();
    TestTrue(TEXT("Only new units change form and all share the camp"),
             G.Army.Num() == 2 && G.Army[0].Form == EUnitForm::Base && G.Army[1].Form == EUnitForm::Advanced &&
             G.Army[0].Home == Cell && G.Army[1].Home == Cell);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMineUpgradeTest, "ZGame.Landscape.MineUpgrade",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMineUpgradeTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load())
        return false;
    for (int32 Side : {0, 1})
    {
        Game.Start(Game.MapFor(false), 312);
        Game.Tick = 0;
        const int32 Cell = Game.Tiles.IndexOfByPredicate([Side](const FTile& T)
            { return T.Side == Side && T.Marker == 0; });
        if (Cell < 0 || !Game.GMBuild(Side, Cell, ESite::Mine).IsEmpty())
            return false;
        auto& Mine = Game.Tiles[Cell];
        TestEqual(TEXT("New mine uses the ore cluster"), AbbeySite(Game, Mine), AbbeyAsset(TEXT("mine")));
        FTileVisual Visual;
        Visual.Update(Side, 0.);
        TestTrue(TEXT("Construction stays separate"), Visual.UpgradeAge(Mine, 0.f, 0.f) < 0);
        Game.Gold[Side] = 0;
        TestTrue(TEXT("Rejected upgrade stays quiet"), !Game.Upgrade(Side, Cell).IsEmpty() &&
                 Visual.UpgradeAge(Mine, .5f, .5f) < 0);
        Game.Gold[Side] = 1000;
        if (!Game.Upgrade(Side, Cell).IsEmpty())
            return false;
        TestEqual(TEXT("Upgrade selects the large ore core"), AbbeySite(Game, Mine), AbbeyAsset(TEXT("mine_lv2")));
        TestEqual(TEXT("First frame"), Visual.UpgradeAge(Mine, 1.f, 1.f), 0.f);
        TestTrue(TEXT("Loading a level two mine stays quiet"), FTileVisual{}.UpgradeAge(Mine, 1.f, 1.f) < 0);
        TestEqual(TEXT("Running"), Visual.UpgradeAge(Mine, 1.25f, 1.25f), .25f);
        Visual.Update(Side, 12.);
        TestEqual(TEXT("Paused despite wall time advancing"), Visual.UpgradeAge(Mine, 12., 1.25f), .25f);
        auto Removed = Visual;
        TestTrue(TEXT("Expires once"), Visual.UpgradeAge(Mine, 2.1f, 2.1f) < 0 && Visual.UpgradeAge(Mine, 3.f, 3.f) < 0);
        Mine.Site = ESite::Empty;
        TestTrue(TEXT("Removal cancels the effect immediately"), Removed.UpgradeAge(Mine, 1.3f, 1.3f) < 0);
        Mine.Site = ESite::Tower;
        TestTrue(TEXT("No carryover to another structure"), Removed.UpgradeAge(Mine, 1.4f, 1.4f) < 0);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFeedbackTest, "ZGame.Landscape.Feedback",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFeedbackTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load())
        return false;
    const int32 Infantry = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Infantry < 0)
        return false;
    TestTrue(TEXT("Trait cooldown came from the skill catalog"), Game.Cards[Infantry].Traits[0].BaseCooldown > 0);
    Game.Start(Game.MapFor(false), 312);
    Game.Tick = 0;
    Game.Gold[0] = 500;
    const int32 Mine = Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 0 && T.Marker == 0; });
    if (Mine < 0 || !Game.Build(0, Mine).IsEmpty())
        return false;
    const auto& GoldMine = Game.Tiles[Mine];
    const auto& Castle = Game.Tiles[Game.Castle[0]];
    const int32 Balance = Game.Gold[0], First = GoldMine.Income;
    for (int32 I = 0; I < FTile::IncomeTicks - 1; ++I)
        Game.Step();
    TestTrue(TEXT("No income during first cycle"), Game.Gold[0] == Balance && GoldMine.PaidTick == INDEX_NONE &&
             Castle.PaidTick == INDEX_NONE && GoldMine.Timer == FTile::IncomeTicks - 1);
    Game.Step();
    TestTrue(TEXT("Each building records its own payout"), Game.Gold[0] == Balance + First + Castle.Income &&
             GoldMine.PaidTick == FTile::IncomeTicks && GoldMine.Timer == 0 && Castle.PaidGold == Castle.Income && Castle.PaidTick == FTile::IncomeTicks);
    TestTrue(TEXT("Upgrade preserves the amount already in flight"), Game.Upgrade(0, Mine).IsEmpty() &&
             GoldMine.PaidGold == First && GoldMine.Income > First);
    for (int32 I = 0; I < FTile::IncomeTicks; ++I)
        Game.Step();
    TestTrue(TEXT("Next payout uses new income"), GoldMine.PaidTick == 2 * FTile::IncomeTicks && GoldMine.PaidGold == GoldMine.Income);

    // Same card and hex for both armies. Check that a one-sided strike never leaks into the opposing DPS.
    Game.Start(Game.MapFor(false), 312);
    Game.Tick = 0;
    Game.Gold[1] = 0;
    const int32 Cell = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
    Game.Tiles[Cell].Terrain = 0;
    for (int32 Side : {0, 1})
        if (!Game.GMSpawn(Side, Cell, Infantry, false).IsEmpty())
            return false;
    Game.Cards[Infantry].Crit = 1;
    Game.Army[0].Cooldown = 100;
    TestFalse(TEXT("Spawn hides health"), Game.Army[0].ShowHealth(Game.Tick));
    Game.Step();
    if (Game.Army.Num() != 2 || Game.Impacts.IsEmpty())
        return false;
    const auto& Ally = Game.Reports[0][Infantry];
    const auto& Enemy = Game.Reports[1][Infantry];
    const float Hit = Game.Impacts[0].Amount;
    TestTrue(TEXT("Enemy crit on friendly unit"), Game.Impacts[0].Critical && Game.Impacts[0].Target == Game.Army[0].Serial &&
             Game.Army[0].ShowHealth(Game.Tick) && !Game.Army[1].ShowHealth(Game.Tick));
    TestTrue(TEXT("Only the attacker gains DPS"), Hit > 0 && Enemy.Damage == Hit && Enemy.DPS() == Hit / 5 &&
             Ally.Taken == Hit && Ally.Damage == 0 && Enemy.Taken == 0);
    Game.Army[1].Cooldown = 0;
    Game.Step();
    Game.Army[1].Cooldown = 100;
    TestTrue(TEXT("Second hit refreshes visibility for three seconds"), Game.Army[0].ShowHealth(1 + 3 * BattleTime::Hz) &&
             !Game.Army[0].ShowHealth(2 + 3 * BattleTime::Hz));
    const float Total = Enemy.Damage;
    while (Game.Tick < 1 + 5 * BattleTime::Hz)
        Game.Step();
    TestTrue(TEXT("First hit expires independently"), Enemy.DPS() == (Total - Hit) / 5);
    Game.Step();
    TestTrue(TEXT("Cumulative values survive DPS window"), Enemy.DPS() == 0 && Enemy.Damage == Total && Ally.Taken == Total);
    Game.Start(Game.MapFor(false), 312);
    TestTrue(TEXT("A rematch clears feedback and both reports"), Game.Impacts.IsEmpty() &&
             !Game.Reports[0][Infantry].Taken && !Game.Reports[1][Infantry].Damage && !Game.Tiles[Game.Castle[0]].PaidGold);
    FZCritClip FX;
    if (!TestTrue(TEXT("Read critical sheet"), FX.Load({254, 221})))
        return false;
    TestTrue(TEXT("PVFX frames use manifest timing and pivot"), FX.Sample(.069f) && FX.Sample(.071f) &&
             FX.Sample(.069f)->Size.X == 19 && FX.Sample(.071f)->Pivot.X == 40 && !FX.Sample(.70f));
    TestTrue(TEXT("Cocos pop curve"), FMath::IsNearlyEqual(FZCritClip::Pop(.09f), 1.7f) &&
             FMath::IsNearlyEqual(FZCritClip::Pop(.19f), .9f) && FZCritClip::Pop(.39f) == 1.f);
    return true;
}

void AZBattleHUD::SamplePreview(int32 Frame, int32 OpeningTick)
{
    if (Frame < 0)
        return;
    const int32 Scaled = Frame * ZGame::BattleTime::Hz;
    const int32 Target = OpeningTick + Scaled / 30;
    while (Game.Tick < Target && Game.Winner == -2)
        Game.Step();
    Accumulator = (Scaled % 30) / (30.f * ZGame::BattleTime::Hz);
}

void AZBattleHUD::CheckControls()
{
    using A = EZAction;
    using namespace ZGame;
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckMageFX")))
        return CheckMageFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckBlizzardFX")))
        return CheckBlizzardFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckFireballFX")))
        return CheckFireballFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCombatFX")))
        return CheckCombatFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckAngelFX")))
        return CheckAngelFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckMonkFX")))
        return CheckMonkFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckIceFX")))
        return CheckIceFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTerrainFX")))
        return CheckTerrainFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckInfectionFX")))
        return CheckInfectionFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGargoyleFX")))
        return CheckGargoyleFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckVampireFX")))
        return CheckVampireFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGhostFX")))
        return CheckGhostFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckZoomSteps")))
    {
        // Hold one battle tick and compare the same formation at each zoom step.
        constexpr int32 FramesPerStep = 5;
        constexpr int32 EndFrame = (AZTable::MaxZoomStep - AZTable::MinZoomStep + 1) * FramesPerStep;
        bool OK = true;
        if (!TestStep)
        {
            Speed = 0;
            Table->ResetView();
            Configure();
            OK &= Table->Zoom == 1.f;
            Activate(A::ZoomIn);
            OK &= Table->Zoom == 1.1f;
            Activate(A::ZoomIn);
            OK &= Table->Zoom == 1.2f;
            Activate(A::ZoomIn);
        }
        const int32 Step = AZTable::MaxZoomStep - TestStep / FramesPerStep;
        if (TestStep && TestStep % FramesPerStep == 0 && TestStep < EndFrame)
            Activate(A::ZoomOut);
        OK &= Table->Zoom == FMath::Max(AZTable::MinZoomStep, Step) / 10.f;
        if (TestStep % FramesPerStep == FramesPerStep - 1 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Zoom-%03d.png"), Step * 10), true, false);
        if (TestStep == EndFrame)
        {
            Activate(A::ZoomOut);
            OK &= Table->Zoom == .5f && Overview;
            Pointer = Mobile ? FVector2D(610, 340) : FVector2D(780, 500);
            for (int32 I = AZTable::MinZoomStep + 1; I <= AZTable::MaxZoomStep; ++I)
            {
                Wheel(-1);
                OK &= Table->Zoom == I / 10.f;
            }
            Wheel(-1);
            OK &= Table->Zoom == 1.2f;
            Table->Focus(FVector2D::ZeroVector);
            Configure();
            const auto P = Table->ProjectAt(FVector(0, -65, 0));
            const auto Anchor = Table->GroundAt(P);
            ZoomAt(-1, P);
            Configure();
            OK &= Table->Zoom == 1.1f && Table->GroundAt(P).Equals(Anchor, .05);
            CancelPointer();
            for (int32 I = 100; I > 90; --I)
                Pinch(P + FVector2D(I, 0), P + FVector2D(I - 1, 0), P);
            OK &= Table->Zoom == 1.f;
            Pinch(P + FVector2D(90, 0), P + FVector2D(100, 0), P);
            OK &= Table->Zoom == 1.1f;
            Pinch(P + FVector2D(100, 0), P + FVector2D(400, 0), P);
            OK &= Table->Zoom == 1.2f;
            Pinch(P + FVector2D(400, 0), P + FVector2D(30, 0), P);
            OK &= Table->Zoom == .5f;
            CancelPointer();
            Activate(A::Reset);
            OK &= Table->Zoom == 1.f && !Overview;
            if (OK)
                UE_LOG(LogTemp, Display, TEXT("Eight zoom steps OK: 120/110/100/90/80/70/60/50, wheel, pinch, reset"));
        }
        if (!OK)
            UE_LOG(LogTemp, Error, TEXT("Zoom check failed on step %d, zoom %.3f"), TestStep, Table->Zoom);
        TestStep = !OK || TestStep == EndFrame ? INDEX_NONE : TestStep + 1;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckRoster137")))
    {
        if (!Preview || !InBattle || Game.Cols < 12 || Game.Rows < 9)
        {
            UE_LOG(LogTemp, Error, TEXT("Roster preview requires a landscape map"));
            TestStep = INDEX_NONE;
            return;
        }
        const bool Advanced = TestStep >= 12;
        if (TestStep == 0 || TestStep == 12)
        {
            Speed = 0;
            Game.GMUsed = true;
            Game.Army.Reset();
            Table->March.Reset();
            Table->Scenic = true;
            Table->ResetView();
            Table->Focus({Table->StepX() * .75, 0});
            for (int32 I = 0; I < Game.Cards.Num(); ++I)
            {
                const auto& C = Game.Cards[I];
                if (Advanced && C.AdvancedSpec.Dir == C.Dir && !C.AdvancedMotion)
                    continue;
                const int32 N = Game.Army.Num();
                const int32 Cell = (Game.Rows / 2 - 4 + N / 6 * 4) * Game.Cols + Game.Cols / 2 - 5 + N % 6 * 2;
                if (!Game.Tiles.IsValidIndex(Cell))
                    break;
                auto& U = Game.Army.Add_GetRef(FSoldier{0, I, Cell, Game.Castle[0], C.HP});
                U.Serial = N;
                U.Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
            }
            Game.IndexArmy();
        }
        if (TestStep == 8 || TestStep == 20)
        {
            bool OK = Game.Army.Num() == Table->Units.Num() && !Game.Army.IsEmpty();
            // This preview places one soldier per cell. Verify the actual pixel scale against the export.
            const auto& Rows = Game.Data->GetArrayField(TEXT("units"));
            for (const auto& Label : Table->Units)
            {
                const auto& U = Game.Army[Label.Id];
                const auto& Row = Rows[U.Card]->AsObject();
                const float FormScale = Row->GetNumberField(Advanced ? TEXT("advScale") : TEXT("scale"));
                const float Expected = FMarchPose::BaseSize * FormScale * Table->UnitPercent / 100.f;
                if (!FMath::IsNearlyEqual(Label.Scale * Label.Sprite->Density, Expected, .0001f))
                {
                    UE_LOG(LogTemp, Error, TEXT("Roster scale mismatch: %s"), *Game.Cards[U.Card].BattleName(U.Side, U.Form));
                    OK = false;
                }
            }
            int32 Count = 0;
            const auto CheckFrame = [&](const FString& Key, bool Fade)
            {
                const auto* R = Table->BattleFrame(Key);
                if (!R || R->Density < 1.5f || !FMath::IsNearlyEqual(R->EffectScale, .66f) ||
                    R->Size.X > FMath::RoundToInt(137 * R->Density) || R->Size.Y > FMath::RoundToInt(137 * R->Density) ||
                    R->Opaque.Contains(true) == Fade)
                {
                    UE_LOG(LogTemp, Error, TEXT("Roster frame failed: %s"), *Key);
                    OK = false;
                }
                ++Count;
            };
            for (const auto& U : Game.Army)
            {
                if (const auto* Motion = Game.Cards[U.Card].Motion(U.Side, U.Form))
                {
                    for (const auto& Track : Motion->Poses)
                        for (const auto& Pose : Track)
                            CheckFrame(Pose.Key, false);
                    continue;
                }
                const auto& C = Game.Cards[U.Card].Spec(U.Form);
                for (int32 K = 0; K < 3 + C.SkillClips.Num(); ++K)
                    for (int32 F = 0; F < C.Ends(K).Num(); ++F)
                    {
                        const auto Key = FString::Printf(TEXT("battleunits/%s/%s/%d"), *C.Dir, *C.Action(K), F + 1);
                        CheckFrame(Key, C.Id == 1005 && K == 2 && F + 1 == C.Ends(K).Num());
                    }
            }
            if (OK)
            {
                UE_LOG(LogTemp, Display, TEXT("Roster OK: %d units, %d trimmed frames"), Game.Army.Num(), Count);
            }
            else
            {
                UE_LOG(LogTemp, Error, TEXT("Roster preview failed"));
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(Advanced ? TEXT("Roster-Advanced.png") : TEXT("Roster-Base.png"), true, false);
        }
        if (++TestStep > 21)
            TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckInfantryScale")))
    {
        // Compare the actual atlas silhouettes at the same point and camera.
        const int32 Infantry = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
        const int32 Spear = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1002; });
        if (!Preview || !InBattle || Infantry < 0 || Spear < 0)
        {
            UE_LOG(LogTemp, Error, TEXT("Infantry scale preview needs both base units"));
            TestStep = INDEX_NONE;
            return;
        }
        if (!TestStep)
        {
            Speed = 0;
            Game.Army.Reset();
            Table->March.Reset();
            Table->Scenic = true;
            const int32 Cell = (Game.Rows / 2) * Game.Cols + Game.Cols / 2;
            for (const int32 Card : {Infantry, Spear})
            {
                const int32 I = Game.Army.Num();
                auto& U = Game.Army.Add_GetRef(FSoldier{0, Card, Cell + I, Game.Castle[0], Game.Cards[Card].HP});
                U.Form = EUnitForm::Base;
                U.Serial = I;
            }
            Game.IndexArmy();
            const FVector Mid = (Table->Centers[Cell] + Table->Centers[Cell + 1]) * .5;
            Table->Focus({Mid.Y, Mid.X});
        }
        if (TestStep == 8)
        {
            auto VisibleHeight = [](const FUnitLabel& Unit)
            {
                const auto& Mask = Unit.Sprite->Opaque;
                const int32 W = Unit.Sprite->Size.X;
                return (Mask.FindLast(true) / W - Mask.Find(true) / W + 1) * Unit.Scale;
            };
            if (Table->Units.Num() != 2 || Table->Units.ContainsByPredicate([](const FUnitLabel& L)
                { return !L.Sprite || !L.Sprite->Opaque.Contains(true); }) ||
                !FMath::IsNearlyEqual(VisibleHeight(Table->Units[0]), VisibleHeight(Table->Units[1]), 1.5f) ||
                !FMath::IsNearlyEqual(VisibleHeight(Table->Units[0]) /
                    (Table->Units[0].Scale * Table->Units[0].Sprite->Density), 43.f, 1.5f))
            {
                UE_LOG(LogTemp, Error, TEXT("Infantry and pikeman scale mismatch"));
                TestStep = INDEX_NONE;
                return;
            }
            UE_LOG(LogTemp, Display, TEXT("Infantry scale OK: %.2f vs pikeman %.2f at 100%%"),
                   VisibleHeight(Table->Units[0]), VisibleHeight(Table->Units[1]));
            if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(TEXT("InfantryScale.png"), true, false);
        }
        if (++TestStep > 10)
            TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckBarracks")))
    {
        // Compare both levels under the same camera, then check the staggered row.
        if (!Preview || !InBattle || Game.MapId != 101)
        {
            UE_LOG(LogTemp, Error, TEXT("Barracks preview requires -ZMap=101"));
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Side = FParse::Param(FCommandLine::Get(), TEXT("ZRedBarracks")) ? 1 : 0;
        const bool Archery = FParse::Param(FCommandLine::Get(), TEXT("ZArchery"));
        const bool Sanctum = FParse::Param(FCommandLine::Get(), TEXT("ZSanctum"));
        const bool Cavalry = FParse::Param(FCommandLine::Get(), TEXT("ZCavalry"));
        const bool Foundry = FParse::Param(FCommandLine::Get(), TEXT("ZFoundry"));
        const bool Angel = FParse::Param(FCommandLine::Get(), TEXT("ZAngel"));
        const bool Observatory = FParse::Param(FCommandLine::Get(), TEXT("ZObservatory"));
        const bool Crypt = FParse::Param(FCommandLine::Get(), TEXT("ZCrypt"));
        const bool Ossuary = FParse::Param(FCommandLine::Get(), TEXT("ZOssuary"));
        const bool Graveyard = FParse::Param(FCommandLine::Get(), TEXT("ZGraveyard"));
        const bool Roost = FParse::Param(FCommandLine::Get(), TEXT("ZRoost"));
        const bool Manor = FParse::Param(FCommandLine::Get(), TEXT("ZManor"));
        const bool CloseUp = Manor || Roost || Archery || Sanctum || Cavalry || Foundry || Angel || Observatory || Crypt || Ossuary || Graveyard;
        // Include the first spawn (mages at 7s, angels at 8s) and its glow at 30 fps.
        const int32 LastStep = Manor ? 335 : Angel ? 269 : Observatory ? 239 : Ossuary || Graveyard ? 221 :
                               Cavalry ? 177 : (Foundry || Roost) ? 158 : CloseUp ? 131 : 70;
        const int32 Dir = Side ? -1 : 1;
        const int32 Base = Game.Castle[Side] + ((Archery || Foundry) ? 2 : 1) * Dir, Heavy = Base + Dir;
        FString Error;
        if (!TestStep)
        {
            Game.Auto = false;
            Game.Gold[1] = 0;
            Game.Tick = 1;
            const int32 CampId = Manor ? 2005 : Roost ? 2004 : Angel ? 1008 : Observatory ? 1007 : Archery ? 1003 : Sanctum ? 1004
                                          : Foundry ? 1005 : Cavalry ? 1006 : Crypt ? 2001 : Ossuary ? 2002 :
                                            Graveyard ? 2003 : 1001;
            const int32 Card = Game.Cards.IndexOfByPredicate([CampId](const FCard& C){ return C.Id == CampId; });
            Error = Game.GMBuild(Side, Base, ESite::Camp, Card);
            if (Error.IsEmpty())
                Error = Game.GMBuild(Side, Heavy, ESite::Camp, Card);
            Table->Zoom = Table->Scenic ? (CloseUp ? 3.45f : 1.62f) : 1.f;
            Table->Focus({(Table->Centers[Base].Y + Table->Centers[Heavy].Y) * .5, 0.});
            if (CloseUp && Table->Scenic)
                Table->Pan = {(Table->Centers[Base].Y + Table->Centers[Heavy].Y) * .5, Table->Centers[Base].X - 38.};
        }
        if (TestStep == 20)
            Error = Game.GMUpgradeCamp(Heavy);
        const bool Collapse = FParse::Param(FCommandLine::Get(), TEXT("ZCollapse"));
        if (Collapse && TestStep == 32)
            Game.Tiles[Base].HP = 0;
        if (!Collapse && TestStep == 60 && !Table->Scenic)
        {
            const int32 Pike = Game.Cards.IndexOfByPredicate([](const FCard& C){ return C.Id == 1002; });
            Error = Game.GMBuild(Side, Heavy + Dir, ESite::Camp, Pike);
            if (Error.IsEmpty())
                Error = Game.GMBuild(Side, FMath::Min(Base, Heavy) - Game.Cols, ESite::Camp, Pike);
        }
        if (!Error.IsEmpty())
        {
            UE_LOG(LogTemp, Error, TEXT("Barracks preview failed: %s"), *Error);
            TestStep = INDEX_NONE;
            return;
        }
        if (Archery && TestStep == 116 && !Game.Army.ContainsByPredicate([Heavy](const FSoldier& U)
            { return U.Home == Heavy && U.Form == EUnitForm::Advanced; }))
            UE_LOG(LogTemp, Error, TEXT("Upgraded archery camp did not produce an advanced unit"));
        if ((Manor || Roost || Cavalry || Foundry || Angel || Observatory || Crypt || Ossuary || Graveyard) && TestStep == LastStep)
        {
            const auto Produced = [&](int32 Cell, EUnitForm Form)
            {
                return Game.Army.ContainsByPredicate([=](const FSoldier& U) { return U.Home == Cell && U.Form == Form; });
            };
            if (!Produced(Base, EUnitForm::Base) || !Produced(Heavy, EUnitForm::Advanced))
            {
                UE_LOG(LogTemp, Error, TEXT("Camp preview did not produce both forms"));
            }
            else if (Graveyard)
            {
                UE_LOG(LogTemp, Display, TEXT("Ghost and wraith spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Manor)
            {
                UE_LOG(LogTemp, Display, TEXT("Vampire and count spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Roost)
            {
                UE_LOG(LogTemp, Display, TEXT("Gargoyle and obsidian gargoyle spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Ossuary)
            {
                UE_LOG(LogTemp, Display, TEXT("Zombie and zombie king spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Crypt)
            {
                UE_LOG(LogTemp, Display, TEXT("Skeleton and skeleton warrior spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Observatory)
            {
                UE_LOG(LogTemp, Display, TEXT("Archmage and astrologer spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Angel)
            {
                UE_LOG(LogTemp, Display, TEXT("Angel and seraph spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
        }
        if (Collapse)
        {
            if (TestStep >= 24 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Collapse-%03d.png"), TestStep), true, false);
        }
        else if (Cavalry && TestStep >= 138 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        else if (!Cavalry && CloseUp && Table->Scenic && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        else if ((TestStep == 14 || TestStep == 26 || TestStep == 55 || TestStep == 70 ||
                 (Crypt && TestStep == LastStep) ||
                 (Manor && (TestStep == 110 || (TestStep >= 148 && TestStep <= 170) || TestStep == LastStep)) ||
                 (Roost && (TestStep == 100 || TestStep == 111 || TestStep == 116 || TestStep == LastStep)) ||
                 (Graveyard && (TestStep == 79 || TestStep == 91 || TestStep == 94 || TestStep == 181 || TestStep == LastStep)) ||
                 (Ossuary && (TestStep == 94 || TestStep == 184 || TestStep == 189 || TestStep == LastStep)) ||
                 (Angel && (TestStep == 31 || TestStep == 247 || TestStep == LastStep)) ||
                 (Observatory && (TestStep == 212 || TestStep == 216 || TestStep == 221 || TestStep == LastStep)) ||
                 (Foundry && (TestStep == 139 || TestStep == 143 || TestStep == 148 || TestStep == 158)) ||
                 (Archery && (TestStep == 96 || TestStep == 116))) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        if (++TestStep > LastStep)
            TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckMineFX")))
    {
        // Exercise the actual level transition beside a mine that stays at level one.
        if (!Preview || !InBattle || Game.MapId != 101)
        {
            UE_LOG(LogTemp, Error, TEXT("Mine preview requires -ZMap=101"));
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Left = Game.Castle[0] + 2;
        FString Error;
        if (TestStep == 0)
        {
            Game.Auto = false;
            Game.Tick = 1;
            Game.Gold[0] = 500;
            Game.Gold[1] = 0;
            Error = Game.GMBuild(0, Left, ESite::Mine);
            if (Error.IsEmpty())
                Error = Game.GMBuild(0, Left + 1, ESite::Mine);
            Table->Zoom = Table->Scenic ? 1.62f : 1.f;
            Table->Focus({(Table->Centers[Left].Y + Table->Centers[Left + 1].Y) * .5, 0.});
        }
        if (TestStep == 20)
            Error = Game.Upgrade(0, Left + 1);
        if (!Error.IsEmpty())
        {
            UE_LOG(LogTemp, Error, TEXT("Mine preview failed: %s"), *Error);
            TestStep = INDEX_NONE;
            return;
        }
        if ((TestStep == 30 || TestStep == 83) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        if (++TestStep > 83)
            TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckSpawnFX")))
    {
        // Let the normal production timers and march renderer run in an unsaved match.
        TestStep = INDEX_NONE;
        if (!Preview || !InBattle || Game.MapId != 101)
        {
            UE_LOG(LogTemp, Error, TEXT("Camp arrival preview requires -ZMap=101"));
            return;
        }
        Game.Auto = false;
        Game.Gold[1] = 0;
        Game.Tick = 1;
        const int32 Left = Game.Castle[0] + 1;
        for (int32 Side : {0, 1})
        {
            const int32 Cell = Left + 4 * Side, Card = Game.Deck[Side][0];
            const auto Error = Game.GMBuild(Side, Cell, ESite::Camp, Card);
            if (!Error.IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Camp arrival preview: %s"), *Error);
                return;
            }
            // Keep capture feedback out of the preview of the arrival itself.
            for (int32 Neighbor : Game.Tiles[Cell].Adjacent)
                if (!Game.Tiles[Neighbor].Terrain && Game.Tiles[Neighbor].Site == ESite::Empty)
                    Game.Tiles[Neighbor].Side = Side;
            Game.Tiles[Cell].Timer = FMath::Max(0.f, Game.Cards[Card].Spawn - .7f - .3f * Side);
        }
        Table->Scenic = !Mobile;
        Table->Zoom = Mobile ? 1.f : 1.95f;
        const FVector Mid = Table->Centers[Left + 2];
        Table->Pan = {Mid.Y, Mid.X};
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckAngelReady")))
    {
        // Two attacks one second apart, then a full recovery and return to hovering.
        const int32 Id = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1008; });
        if (!Preview || !InBattle || Id == INDEX_NONE || Game.Cards[Id].Frames[2].IsEmpty())
        {
            UE_LOG(LogTemp, Error, TEXT("Angel preview needs battle art"));
            TestStep = INDEX_NONE;
            return;
        }
        const bool Advanced = FParse::Param(FCommandLine::Get(), TEXT("ZSeraph"));
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        const auto& Card = Game.Cards[Id].Spec(Form);
        if (!TestStep)
        {
            Speed = 0;
            Game.Army.Reset();
            Table->March.Reset();
            Table->Scenic = true;
            Table->Zoom = 2.6f;
            const int32 Cell = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
            const auto Anchor = Table->Centers[Cell];
            Table->Pan = {Anchor.Y, Anchor.X + 80};
            auto& Unit = Game.Army.Add_GetRef(FSoldier{0, Id, Cell, -1, Card.HP});
            Unit.Serial = 1;
            Unit.Form = Form;
            if (FParse::Param(FCommandLine::Get(), TEXT("ZShield")))
                Unit.ShieldUntil = 60;
            Game.IndexArmy();
        }
        const int32 N = TestStep - 6;
        if (N > 0)
        {
            const int32 Age = FMath::RoundToInt((N - 1 - 45) * (1000.f / 30));
            const int32 Hold = Age - Card.Frames[2].Last();
            const auto* Ready = Table->BattleFrame(FString::Printf(TEXT("battleunits/%s/attack/%d"), *Card.Dir, Card.Frames[2].Num()));
            if (Table->Units.Num() != 1 || !Ready || (Hold >= 0 && (Table->Units[0].Sprite == Ready) != (Hold < 2000)))
            {
                UE_LOG(LogTemp, Error, TEXT("Angel ready pose mismatch at %d ms after recovery"), Hold);
                TestStep = INDEX_NONE;
                return;
            }
        }
        if (N >= 150)
        {
            UE_LOG(LogTemp, Display, TEXT("Angel ready pose OK, two swings and 2000 ms grounded recovery (%s)"), *Card.Dir);
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Scaled = FMath::Max(N, 0) * BattleTime::Hz;
        Game.Tick = Scaled / 30;
        Accumulator = (Scaled % 30) / (30.f * ZGame::BattleTime::Hz);
        Game.Army[0].AttackAge = N < 15 ? 10.f : (Game.Tick - BattleTime::FromTenths(N < 45 ? 5 : 15)) * BattleTime::Seconds;
        if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("AngelReady-%03d.png"), N), true, false);
        ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckUnitMotion")))
    {
        // Fixed timeline in an unsaved preview. Exercise the actual atlases, including the GM pages.
        if (!Preview || !InBattle || Game.Cols < 12 || Game.Rows < 8)
        {
            UE_LOG(LogTemp, Error, TEXT("Unit motion preview needs a landscape battle"));
            TestStep = INDEX_NONE;
            return;
        }
        if (!TestStep)
        {
            Speed = 0;
            Game.GMUsed = true;
            Game.Army.Reset();
            Table->March.Reset();
            Table->Scenic = true;
            Table->Zoom = 1.14f;
            Table->Pan = {0, 85};
            for (int32 I = 0; I < Game.Cards.Num(); ++I)
                for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
                {
                    const auto& C = Game.Cards[I].Spec(Form);
                    if (C.SkillClips.IsEmpty())
                        continue;
                    const int32 N = Game.Army.Num();
                    const int32 Col = Game.Cols / 2 - 5 + (N % 5) * 2 + (N >= 10 ? 2 : 0);
                    const int32 Cell = (Game.Rows / 2 - 3 + 3 * (N / 5)) * Game.Cols + Col;
                    auto& U = Game.Army.Add_GetRef(FSoldier{0, I, Cell, Game.Castle[0], C.HP});
                    U.Serial = N;
                    U.Form = Form;
                }
        }
        else if (Table->Units.Num() != Game.Army.Num() || Table->Units.Num() < 13 ||
                 Table->Units.ContainsByPredicate([](const FUnitLabel& L) { return !L.Sprite || !L.Sprite->Opaque.Contains(true); }))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing battlefield sprite on motion step %d"), TestStep);
            TestStep = INDEX_NONE;
            return;
        }
        const int32 N = TestStep - 6;
        // This timeline keeps the riders on separate tiles. Compare every sampled pose,
        // including the widest swing and the charge finisher, against its own idle reference.
        if (N >= 0)
        {
            int32 Riders = 0;
            for (const auto& Label : Table->Units)
            {
                const auto& U = Game.Army[Label.Id];
                const auto& Card = Game.Cards[U.Card];
                if (Card.Id != 1006)
                    continue;
                ++Riders;
                const auto& Spec = Card.Spec(U.Form);
                const auto* Idle = Table->BattleFrame(TEXT("battleunits") / Spec.Dir / TEXT("idle/1"));
                const float K = FMarchPose::BaseSize * Card.BattleScale(U.Side, U.Form) * Table->UnitPercent / 100.f;
                if (!Idle || !FMath::IsNearlyEqual(Label.Scale * Label.Sprite->Density, K, .0001f) ||
                    !Label.ShadowSize.Equals(FVector2f(Idle->Size) * (K / Idle->Density), .001f) ||
                    !FMath::IsNearlyEqual((Label.StatusHead - Label.Foot).Size(),
                        (38. + Idle->Offset.Get(Spec.Offset[0]).Y + Idle->Size.Y * .5 / Idle->Density) * K, .001))
                {
                    UE_LOG(LogTemp, Error, TEXT("Cavalry size or status drift: %s step %d"), *Spec.Dir, TestStep);
                    TestStep = INDEX_NONE;
                    return;
                }
            }
            if (Riders != 2)
            {
                UE_LOG(LogTemp, Error, TEXT("Unit motion preview requires both cavalry forms"));
                TestStep = INDEX_NONE;
                return;
            }
        }
        if (N >= 150)
        {
            UE_LOG(LogTemp, Display, TEXT("Battle motion preview OK: %d forms, 150 frames, both cavalry shadows and status anchors stable"), Game.Army.Num());
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Scaled = FMath::Max(N, 0) * BattleTime::Hz;
        Game.Tick = Scaled / 30;
        Accumulator = (Scaled % 30) / (30.f * ZGame::BattleTime::Hz);
        for (auto& U : Game.Army)
        {
            const auto& C = Game.Cards[U.Card].Spec(U.Form);
            if (N == 30)
            {
                U.Next = U.Cell + 1;
                if (C.ChargeMs)
                    U.PlaySkill(5, Game.Tick);
            }
            if (N >= 30 && N < 60)
                U.Progress = (Game.Tick - BattleTime::Hz) * BattleTime::Seconds;
            if (N == 60)
            {
                U.Cell = U.Next;
                U.Next = INDEX_NONE;
                U.Progress = 0;
                U.SkillSlot = 0;
                U.AimCell = U.Cell + 1;
            }
            if (N >= 63)
                U.AttackAge = (Game.Tick - BattleTime::FromTenths(21)) * BattleTime::Seconds;
            if (N == 96)
                U.PlaySkill(C.SkillClips.Last().Slots[0], Game.Tick, C.SkillClips.Last().Finish);
        }
        Game.IndexArmy();
        if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitMotion-%s-%03d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
        ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckZombieMotion")))
    {
        // Preview-only timeline. Each frame goes through the live camera, atlas and mesh.
        const int32 Id = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
        if (!Preview || !InBattle || Id < 0 || !Game.Cards[Id].AdvancedMotion)
        {
            UE_LOG(LogTemp, Error, TEXT("Zombie preview cannot load motion"));
            TestStep = -1;
            return;
        }
        auto& Card = Game.Cards[Id];
        const auto& Motion = *Card.AdvancedMotion;
        const bool PlagueLoop = FParse::Param(FCommandLine::Get(), TEXT("ZPlagueLoop"));
        const int32 StartCell = PlagueLoop ? (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10 :
                                             Game.Rows / 2 * Game.Cols + Game.Cols / 2 - 3;
        if (TestStep == 0)
        {
            Speed = 0;
            Game.Army.Reset();
            Card.Advanced = true;
            Card.Stars = 4;
            const FVector Anchor = Table->Centers[StartCell];
            Table->Scenic = true;
            Table->Zoom = 3.6f;
            Table->Pan = PlagueLoop ? FVector2D(Anchor.Y - 24, Anchor.X + 38) : FVector2D(Anchor.Y + 18, Anchor.X + 108);
            auto& King = Game.Army.Add_GetRef(FSoldier{0, Id, StartCell, Game.Castle[0], Card.BattleHP(0, EUnitForm::Advanced)});
            King.Serial = 0;
            King.Form = EUnitForm::Advanced;
            Game.IndexArmy();
        }
        const int32 N = TestStep - 4;
        if (PlagueLoop)
        {
            // Two idle cycles at 24 fps, including the sub-tick clock used in combat.
            const int32 Ms = FMath::RoundToInt(FMath::Max(0, N) * 1000.f / 24.f);
            if (Ms >= FPlagueVisual::PeriodMs)
            {
                UE_LOG(LogTemp, Display, TEXT("Plague loop complete, %d frames"), N);
                TestStep = INDEX_NONE;
                return;
            }
            Game.Tick = Ms / BattleTime::Ms - BattleTime::Countdown;
            Accumulator = (Ms % BattleTime::Ms) * .001f;
            if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Plague-%s-%02d.png"),
                    Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
            ++TestStep;
            return;
        }
        if (N > 0)
        {
            const int32 K = N <= 6 ? 0 : N <= 14 ? 1 : 2;
            const auto& Expected = Motion.Poses[K][N - 1 - (K == 0 ? 0 : K == 1 ? 6 : 14)];
            const FArtRegion* R = Table->Units.Num() == 1 ? Table->Units[0].Sprite : nullptr;
            const float ExpectedSize = FMarchPose::BaseSize * Card.AdvScale * Table->UnitPercent / 100.f;
            // Keep native resolution when the source cannot fill the HD sampling window.
            const int32 SourcePixels = FMath::RoundToInt(137.f * Expected.Density / .66f);
            const float ExpectedDensity = FMath::Min(SourcePixels, K == 1 ? 411 : 343) / 137.f;
            if (!R || R != Table->BattleFrame(Expected.Key) || !FMath::IsNearlyEqual(R->Density, ExpectedDensity) ||
                !FMath::IsNearlyEqual(Table->Units[0].Scale * R->Density, ExpectedSize, .0001f) ||
                !R->Opaque.Contains(true) || !FMath::IsNearlyEqual(R->EffectScale, .66f))
            {
                UE_LOG(LogTemp, Error, TEXT("Zombie preview pose failed at %d"), N);
                TestStep = -1;
                return;
            }
        }
        if (N >= 28)
        {
            UE_LOG(LogTemp, Display, TEXT("Zombie preview OK, 28 poses at fixed form scale %.2f"), Card.AdvScale);
            TestStep = -1;
            return;
        }
        const int32 K = N < 6 ? 0 : N < 14 ? 1 : 2;
        const int32 Index = FMath::Max(0, N - (K == 0 ? 0 : K == 1 ? 6 : 14));
        const int32 Ms = Index ? Motion.Ends[K][Index - 1] + 1 : 1;
        auto& Unit = Game.Army[0];
        Unit.Cell = StartCell;
        Game.Tick = Ms / BattleTime::Ms - BattleTime::Countdown;
        Accumulator = (Ms % BattleTime::Ms) * .001f;
        Unit.AttackAge = K == 2 ? Ms / BattleTime::Ms * BattleTime::Seconds : 10.f;
        Unit.Next = K == 1 ? Unit.Cell + 1 : -1;
        Table->March.Reset();
        Unit.Progress = 0;
        if (K == 1)
        {
            // A full stride at the configured form scale can span more than one cell.
            const float Target = float(Ms) / Motion.Ends[1].Last();
            for (Game.Tick = 0; ; ++Game.Tick)
            {
                Table->March.Advance(Game, Table->Centers);
                const auto& Pose = Table->March[0];
                if (Pose.Cycles <= 0)
                {
                    UE_LOG(LogTemp, Error, TEXT("Zombie preview has no ground travel"));
                    TestStep = -1;
                    return;
                }
                if (Pose.Phase + Pose.Cycles >= Target)
                {
                    Accumulator = BattleTime::Seconds * (Target - Pose.Phase) / Pose.Cycles;
                    break;
                }
                Unit.Progress += Card.Speed * Game.MoveRate(Unit) * BattleTime::Seconds;
                if (Unit.Progress >= 1)
                {
                    Unit.Cell = Unit.Next;
                    if (Unit.Cell % Game.Cols == Game.Cols - 1)
                    {
                        UE_LOG(LogTemp, Error, TEXT("Zombie preview ran out of cells before reaching pose %d"), N);
                        TestStep = -1;
                        return;
                    }
                    Unit.Next = Unit.Cell + 1;
                    Unit.Progress = 0;
                }
            }
        }
        if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Zombie-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
        ++TestStep;
        return;
    }
    // Route a complete gesture between frames, including the hit test and capture in PIE.
    auto Gesture = [&](FVector2D From, FVector2D To, bool Right = false, float HoldSeconds = 0)
    {
        auto& App = FSlateApplication::Get();
        const auto Widget = Interface->TakeWidget();
        const auto Window = App.FindWidgetWindow(Widget);
        if (!Window)
            return false;
        const auto& Geo = Interface->GetCachedGeometry();
        auto Absolute = [&](FVector2D Point)
        {
            return Geo.LocalToAbsolute((Origin + Point * Ratio) * (Geo.GetLocalSize().X / Screen.X));
        };
        const FVector2D StartPos = Absolute(From), EndPos = Absolute(To);
        const FWidgetPath Path(Window->GetHittestGrid().GetBubblePath(StartPos, 0, false, 0));
        if (!Path.ContainsWidget(&Widget.Get()))
            return false;
        const FKey Button = Right ? EKeys::RightMouseButton : EKeys::LeftMouseButton;
        const TSet<FKey> Pressed{Button}, Released;
        auto Event = [&](FVector2D Pos, FVector2D Prev, bool Held)
        {
            if (Mobile && !Right)
                return FPointerEvent(0u, 0u, Pos, Prev, Held ? 1.f : 0.f, Held);
            return FPointerEvent(FSlateApplication::CursorPointerIndex, Pos, Prev, Held ? Pressed : Released,
                                 Button, 0.f, FModifierKeysState());
        };
        const bool Handled = App.RoutePointerDownEvent(Path, Event(StartPos, StartPos, true)).IsEventHandled();
        PressTime -= HoldSeconds; // Simulate holding before moving within this single-frame gesture.
        if (StartPos != EndPos)
            App.RoutePointerMoveEvent(Path, Event(EndPos, StartPos, true), false);
        return App.RoutePointerUpEvent(Path, Event(EndPos, EndPos, false)).IsEventHandled() && Handled && !Down;
    };
    auto Trackpad = [&](FVector2D Point, FVector2D Delta)
    {
        const auto& Geo = Interface->GetCachedGeometry();
        const auto Scale = Geo.GetLocalSize().X / Screen.X;
        const auto Pos = Geo.LocalToAbsolute((Origin + Point * Ratio) * Scale);
        const auto Pixels = Geo.LocalToAbsolute(Delta * Ratio * Scale) - Geo.LocalToAbsolute(FVector2D::ZeroVector);
        const FPointerEvent Scroll(Pos, Pos, {}, FModifierKeysState(), EGestureEvent::Scroll, EGesturePhase::Update, Pixels, false);
        return Interface->NativeOnTouchGesture(Geo, Scroll).IsEventHandled();
    };
    auto Press = [&](A Action, int32 Index = 0, int32 InlineLink = INDEX_NONE)
    {
        for (const auto& Region : Hits)
        {
            if (Region.Action != Action || Region.Index != Index || Region.InlineLink != InlineLink)
                continue;
            const auto Center = (Region.Min + Region.Max) * .5;
            const auto Actual = HitAt(Center);
            if (Actual.Action != Action || Actual.Index != Index || Actual.InlineLink != InlineLink)
                continue;
            const bool Handled = Gesture(Center, Center);
            // This fixture asserts the command result on the same line, including while time is stopped.
            if (Handled && InBattle && (Action == A::Build || Action == A::TowerChoice || Action == A::Improve ||
                                       Action == A::Cast || Action == A::Auto))
                Match->ApplyTestInputs(Game);
            return Handled;
        }
        return false;
    };
    const bool Capture = FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI"));
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckUnitAI")))
    {
        using E = EAIEdit;
        auto Click = [&](E Op, int32 Value = 0) { return Press(A::EditAI, int32(Op), Value); };
        bool OK = Preview;
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckAITemplates")))
        {
            using P = EAIPanel;
            auto& UI = AIEditor;
            auto& Lib = UI.Library;
            const auto Original = FAIEditor::ShortAITitle(Game.AI.Titles.FindChecked(1002));
            const int32 OriginalRules = Game.AI.Templates.FindChecked(1002).Rules.Num();
            const auto Center = (AITemplates.Bounds.Min + AITemplates.Bounds.Max) * .5;
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 1: OK &= Press(A::EditAI,int32(E::Open)); break;
            case 2: OK &= Click(E::Library); break;
            case 3: OK &= !Click(E::AskDeleteTemplate) && !Click(E::AskOverwrite) && Click(E::Load,1002); break;
            case 4: OK &= Click(E::Add) && UI.Name==Original; break;
            case 5: OK &= Click(E::Rename) && AINameInput && AINameInput->GetText().ToString()==Original; break;
            case 6:
                AINameInput->SetText(FText::FromString(TEXT("取消")));
                // This point would hit the rule chain if the outside click leaked through.
                OK &= Gesture({160,260},{160,260}) && !AINameInput && UI.Panel==P::Blocks && UI.Name==Original;
                break;
            case 7: OK &= Click(E::Rename) && AINameInput; break;
            case 8:
                AINameInput->SetText(FText::FromString(TEXT("回防小队")));
                break;
            case 9: OK &= Click(E::SaveName) && !AINameInput && UI.Name==TEXT("回防小队"); break;
            case 10: OK &= Click(E::Undo) && UI.Name==Original; break;
            case 11: OK &= Click(E::Redo) && UI.Name==TEXT("回防小队"); break;
            case 12: OK &= Click(E::Save); break;
            case 13: OK &= !Click(E::AskOverwrite) && Click(E::NewTemplate) && Lib.Templates.Num()==1; break;
            case 14: OK &= Click(E::Library); break;
            case 15: OK &= Click(E::LoadTemplate) && UI.Name==TEXT("回防小队"); break;
            case 16: OK &= Click(E::Add) && UI.Name==TEXT("回防小队"); break;
            case 17: OK &= Click(E::Save); break;
            case 18: OK &= Click(E::AskOverwrite) && UI.Panel==P::Overwrite; break;
            case 19: OK &= Click(E::Dismiss,1) && UI.Panel==P::Save && Lib.Templates[0].Program.Rules.Num()==OriginalRules+1; break;
            case 20: OK &= Click(E::AskOverwrite); break;
            case 21: OK &= Click(E::ConfirmTemplate) && Lib.Templates.Num()==1 && Lib.Templates[0].Program.Rules.Num()==OriginalRules+2; break;
            case 22: OK &= Click(E::Equip,-1) && !UI.Open; break;
            case 23: OK &= Press(A::EditAI,int32(E::Open)) && UI.Name==TEXT("回防小队"); break;
            case 24: OK &= Click(E::Library); break;
            case 25: OK &= Click(E::AskDeleteTemplate) && UI.Panel==P::DeleteTemplate; break;
            case 26: OK &= Click(E::Dismiss,1) && UI.Panel==P::Library && Lib.Templates.Num()==1; break;
            case 27: OK &= Click(E::AskDeleteTemplate); break;
            case 28: OK &= Click(E::ConfirmTemplate) && UI.Panel==P::Library && Lib.Templates.IsEmpty() &&
                UI.Name==TEXT("回防小队") && UI.Title(Game,Inspect)==UI.Name && Game.AI.Templates.Contains(1002); break;
            case 29:
                OK &= Click(E::Dismiss,1);
                for(int J=1;J<=FAILibrary::MaxTemplates;++J)
                    Lib.Templates.Add({FString::Printf(TEXT("t%d"),++Lib.Sequence),
                        FString::Printf(TEXT("回防小队 · %02d"),J),UI.Draft});
                break;
            case 30: OK &= Click(E::Save); break;
            case 31: OK &= !Click(E::NewTemplate) && !Click(E::AskOverwrite,19) && Trackpad(Center,{0,-150}) &&
                AITemplates.Offset>0 && AIGrid.Offset==0; break;
            case 32: OK &= Gesture(Center,Center-FVector2D(0,1200)) && UI.Panel==P::Save &&
                AITemplates.Offset==AITemplates.MaxOffset; break;
            case 33: OK &= Click(E::AskOverwrite,19); break;
            case 34: OK &= Click(E::Dismiss,1) && AITemplates.Offset==AITemplates.MaxOffset; break;
            case 35: OK &= Click(E::AskOverwrite,19); break;
            case 36: OK &= Click(E::ConfirmTemplate) && Lib.Templates.Last().Name==UI.Name; break;
            case 37: OK &= Click(E::Library); break;
            case 38: OK &= Trackpad(Center,{0,-2400}) && AITemplates.Offset==AITemplates.MaxOffset; break;
            case 39: OK &= Click(E::AskDeleteTemplate,19); break;
            case 40: OK &= Click(E::ConfirmTemplate) && UI.TemplateIndex==INDEX_NONE && Lib.Templates.Num()==19; break;
            case 41:
            {
                FAILibrary Saved;
                OK &= AITemplates.Offset==AITemplates.MaxOffset && Saved.Decode(Game.AI,Lib.Encode(Game.AI)) &&
                    Saved.Templates.Num()==19 && Saved.Chips.Num()==1 && Saved.Equipped.Num()==1;
                break;
            }
            case 42: OK &= Click(E::Dismiss,1); break;
            case 43: OK &= Click(E::Rename) && AINameInput; break;
            case 44:
                AINameInput->SetText(FText::FromString(TEXT("  ")));
                OK &= Click(E::SaveName) && AINameInput && UI.Name==TEXT("回防小队");
                break;
            case 45:
            {
                const FVector2D Margin = (FVector2D(5,5)-Origin)/Ratio;
                OK &= Gesture(Margin,Margin) && !AINameInput && UI.Panel==P::Blocks && UI.Name==TEXT("回防小队");
                break;
            }
            case 46:
                UE_LOG(LogTemp, Display, TEXT("Unit AI templates OK (mobile=%d)"), Mobile);
                TestStep=INDEX_NONE;
                return;
            }
            if (Capture && (TestStep==8 || TestStep==12 || TestStep==14 || TestStep==17 || TestStep==18 ||
                            TestStep==25 || TestStep==32 || TestStep==38))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitAI-%s-Templates-%02d.png"),
                    Mobile?TEXT("Mobile"):TEXT("Desktop"),TestStep),true,false);
            if(!OK)
            {
                UE_LOG(LogTemp, Error, TEXT("Unit AI templates failed at step %d"), TestStep);
                TestStep=INDEX_NONE;
                return;
            }
            ++TestStep;
            return;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckAIExample")))
        {
            // Recreate the two-condition mage example entirely through the game's hit regions.
            const auto SlotOf = [](EAIBlock Kind, int32 I = 0) { return FAIEditor::SlotKey(Kind, I); };
            using K = EAIBlock;
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 1: OK &= Press(A::Slot,6) && Game.Cards[Inspect].Id == 1007; break;
            case 2: OK &= Press(A::EditAI,int32(E::Open)); break;
            case 3: OK &= Click(E::Library); break;
            case 4: OK &= Click(E::Load,1005); break;
            case 5: OK &= Click(E::ConfirmRemove,1); break;
            case 6: OK &= Click(E::Remove,1) && AIEditor.Draft.Rules.Num()==3; break;
            case 7: OK &= Click(E::Socket,SlotOf(K::Modifier)); break;
            case 8: OK &= Click(E::Install,3); break;
            case 9: OK &= Click(E::Value,3); break;
            case 10: OK &= Click(E::Socket,SlotOf(K::Condition)); break;
            case 11: OK &= Click(E::Install,3); break;
            case 12: OK &= Click(E::Value,50); break;
            case 13: OK &= Click(E::Socket,SlotOf(K::Condition,1)); break;
            case 14: OK &= Click(E::Filter); break;
            case 15: OK &= Click(E::Group,5); break;
            case 16: OK &= Click(E::Install,21); break;
            case 17: OK &= Click(E::Value,5); break;
            case 18: OK &= Click(E::Pick,SlotOf(K::Action)); break;
            case 19: OK &= Click(E::Value,5); break;
            case 20: OK &= Click(E::Tab,int32(K::Condition)); break;
            case 21: OK &= AIEditor.Draft.Rules[0].Complete && AIEditor.Draft.Rules[0].Conditions.Num()==3; break;
            case 22: OK &= Trackpad((AIGrid.Bounds.Min+AIGrid.Bounds.Max)*.5,{0,-410}) && AIGrid.Offset>0 && AIChain.Offset==0; break;
            case 24: OK &= Click(E::Join,1) && AIEditor.Draft.Rules[0].Conditions[1].Id == FAIRef::Or; break;
            case 25: OK &= Click(E::Undo); break;
            case 26: OK &= Click(E::Tab,int32(K::Action)); break;
            case 27: OK &= Click(E::Filter); break;
            case 28: OK &= Click(E::Group,2); break;
            case 29: OK &= Click(E::Filter,1); break;
            case 30: OK &= Click(E::Subgroup,102); break;
            case 32: OK &= Click(E::Fold); break;
            case 34: OK &= Click(E::Select,0); break;
            case 35: OK &= Click(E::ClearSlot,SlotOf(K::Trigger)) && !AIEditor.Draft.Rules[0].Complete; break;
            case 36: OK &= Click(E::Undo) && AIEditor.Draft.Rules[0].Complete; break;
            case 37: OK &= Click(E::Tab,int32(K::Condition)); break;
            case 38:
            {
                const auto CenterOf = [&](E Op,int Value)
                {
                    for (const auto& Zone : Hits)
                        if (Zone.Action == A::EditAI && Zone.Index == int32(Op) && Zone.InlineLink == Value)
                            return (Zone.Min + Zone.Max)*.5;
                    return FVector2D(-1,-1);
                };
                OK &= Gesture(CenterOf(E::Install,2), CenterOf(E::Socket,SlotOf(K::Condition))) &&
                      AIEditor.Draft.Rules[0].Conditions[0].Id==2;
                break;
            }
            case 39: OK &= Click(E::Undo) && AIEditor.Draft.Rules[0].Conditions[0].Id==3; break;
            case 40:
                UE_LOG(LogTemp, Display, TEXT("Unit AI example OK (mobile=%d)"), Mobile);
                TestStep=INDEX_NONE;
                return;
            }
            if (Capture && (TestStep==14 || TestStep==21 || TestStep==23 || TestStep==31 || TestStep==33))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitAI-%s-Mage-%02d.png"),
                    Mobile?TEXT("Mobile"):TEXT("Desktop"), TestStep),true,false);
            if (!OK)
            {
                UE_LOG(LogTemp, Error, TEXT("Unit AI example failed at step %d"), TestStep);
                TestStep=INDEX_NONE;
                return;
            }
            ++TestStep;
            return;
        }
        switch (TestStep)
        {
        case 0: Activate(A::Home); break;
        case 2: OK &= Press(A::EditAI, int32(E::Open)) && AIEditor.Open; break;
        case 3: OK &= AIEditor.Panel==EAIPanel::Blocks && AIEditor.Block==EAIBlock::Condition && Click(E::Library); break;
        case 4: OK &= Click(E::Load,1002) && AIEditor.Draft.TemplateId == 1002; break;
        case 5: OK &= Click(E::Select,1); break;
        case 6: OK &= Click(E::Socket,32); break;
        case 8: OK &= Click(E::Install,1); break;
        case 10: OK &= Click(E::Value,100) && AIEditor.Draft.Rules[1].Conditions[0].A == 100; break;
        case 11: OK &= Click(E::Up,1) && AIEditor.Rule == 0; break;
        case 12: OK &= Click(E::Down,0) && AIEditor.Rule == 1; break;
        case 13: OK &= Click(E::Sandbox) && AIEditor.Sandbox.IsValid(); break;
        case 14: OK &= Click(E::Scenario,1); break;
        case 15: OK &= Click(E::Pause) && AIEditor.Paused; break;
        case 16: OK &= Click(E::Next) && AIEditor.Sandbox->Tick == 1; break;
        case 17: OK &= Click(E::Pause); break;
        case 48: OK &= Click(E::Back) && !AIEditor.Sandbox; break;
        case 49: OK &= Click(E::Equip,-1) && !AIEditor.Open && Game.Programs[0].Contains(Game.Cards[Inspect].Id); break;
        case 50: OK &= Press(A::EditAI,int32(E::Open)) && AIEditor.Chip == 0; break;
        case 51: OK &= Click(E::Save); break;
        case 52: OK &= Click(E::NewTemplate) && AIEditor.Open && AIEditor.TemplateIndex == 0; break;
        case 53: OK &= Click(E::Library); break;
        case 54: OK &= Click(E::LoadTemplate,0) && AIEditor.TemplateIndex == 0; break;
        case 55: OK &= Click(E::Equip,-1) && !AIEditor.Open && AIEditor.Library.Chips.Num() == 1 &&
                        AIEditor.Title(Game, Inspect) == AIEditor.Library.Templates[0].Name; break;
        case 56: OK &= Press(A::EditAI,int32(E::Open)) && AIEditor.Chip == 0; break;
        case 57: OK &= Click(E::Filter); break;
        case 58: OK &= Click(E::Group,3) && AIEditor.Sections(Game.AI).Num()==1; break;
        case 59: OK &= Click(E::Tab,int32(EAIBlock::Condition)) && AIEditor.Group==0; break;
        case 60: OK &= Click(E::Fold) && AIEditor.Folded; break;
        case 61: OK &= Click(E::Select,0) && !AIEditor.Folded; break;
        case 62: OK &= Click(E::Add) && AIEditor.Draft.Rules.Num()==4; break;
        case 63: OK &= Click(E::Undo) && AIEditor.Draft.Rules.Num()==3; break;
        case 64: OK &= Click(E::Redo) && AIEditor.Draft.Rules.Num()==4; break;
        case 65: OK &= Click(E::Undo) && AIEditor.Draft.Rules.Num()==3; break;
        case 66: OK &= Click(E::Library); break;
        case 67: OK &= Click(E::Default) && Game.Programs[0].IsEmpty(); break;
        case 68: OK &= Press(A::Play) && InBattle; break;
        case 69:
            UE_LOG(LogTemp, Display, TEXT("Unit AI UI OK (mobile=%d)"), Mobile);
            TestStep = INDEX_NONE;
            return;
        }
        if (Capture && (TestStep == 1 || TestStep == 3 || TestStep == 4 || TestStep == 7 || TestStep == 9 || TestStep == 46 || TestStep == 58 || TestStep == 59 || TestStep == 61))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitAI-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("Unit AI UI failed at step %d"), TestStep);
            TestStep = INDEX_NONE;
            return;
        }
        ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckSunkenPass")))
    {
        const int32 Pass = Game.Maps.IndexOfByPredicate([](const FRow& Map)
            { return Map->GetIntegerField(TEXT("id")) == SunkenPassId; });
        const auto Shot = [&](const TCHAR* Name)
        {
            if (Capture)
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Pass-%s-%s.png"),
                    Mobile ? TEXT("Mobile") : TEXT("Desktop"), Name), true, false);
        };
        bool OK = true;
        switch (TestStep)
        {
        case 0: OK = Preview && Game.MapId == SunkenPassId && Pass != INDEX_NONE; break;
        case 1: Shot(TEXT("Home")); break;
        case 2: Table->Focus({0,0}); break;
        case 4: Shot(TEXT("Center")); break;
        case 5: OK = Press(A::Reset) && Overview; break;
        case 7: Shot(TEXT("Overview")); break;
        case 8: OK = Press(A::ViewMode) && Table->bTopDown; break;
        case 10: Shot(TEXT("Tactical")); break;
        case 11: OK = Press(A::Reset) && !Overview; break;
        case 12: OK = Press(A::ViewMode) && !Table->bTopDown; break;
        case 13: Table->Zoom = 1.f; break;
        case 14: Table->Focus(Table->MaxPan); break;
        case 16: Shot(TEXT("FarRight")); break;
        case 17: Table->Focus(-Table->MaxPan); break;
        case 19: Shot(TEXT("NearLeft")); break;
        case 20: case 28: OK = Press(A::Pause) && Paused; break;
        case 21: case 29: OK = Press(A::Home) && !InBattle; break;
        case 22: case 30: OK = Press(A::Roster, 4) && Pane == 4; break;
        case 23: Shot(TEXT("Lobby")); break;
        case 24: OK = Press(A::SelectMap, Game.MapFor(Mobile)) && Pane == 0; break;
        case 25: OK = Press(A::Play) && InBattle && Game.MapId != SunkenPassId; break;
        case 27: Shot(TEXT("Courtyard")); break;
        case 31: OK = Press(A::SelectMap, Pass) && MapIndex == Pass; break;
        case 32:
        {
            const auto Profile = EncodeProfile();
            MapIndex = Game.MapFor(Mobile);
            DecodeProfile(Profile);
            OK = MapIndex == Pass && Press(A::Play) && InBattle && Game.MapId == SunkenPassId;
            break;
        }
        case 34: Shot(TEXT("Reentry")); break;
        case 35:
            UE_LOG(LogTemp, Display, TEXT("Sunken Pass UI check OK, 35 steps"));
            TestStep = INDEX_NONE;
            return;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("Sunken Pass UI check failed at step %d"), TestStep);
            TestStep = INDEX_NONE;
        }
        else
            ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckPlacement")))
    {
        const auto& Ring = Game.Tiles[Game.Castle[0]].Adjacent;
        const int32 Field = Ring[3], Camp = Ring[5], Mine = Ring[0], Tower = Ring[4];
        const int32 Card = Game.Deck[1][0];
        const int32 Cannon = Game.Towers.IndexOfByPredicate([](const FRow& Row)
            { return Row->GetIntegerField(TEXT("kind")) == 2 && Row->GetIntegerField(TEXT("level")) == 1; });
        auto Center = [&](int32 Cell) { return (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio; };
        auto Tap = [&](int32 Cell) { return Gesture(Center(Cell), Center(Cell)); };
        bool OK = false;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            GMCheckTick = Game.Tick;
            Accumulator = BattleTime::Seconds - .001f; // Cross a simulation step on the next HUD tick, even at high frame rates.
            OK = Preview && Game.Army.IsEmpty() && Press(A::ToggleGM);
            break;
        case 1:
            OK = Game.Tick > GMCheckTick && Press(A::GMBase) && Deploying() && !Game.GMUsed;
            break;
        case 2:
            OK = BuildMarkers.IsEmpty() && !Press(A::Build, Field) && Press(A::GMCard, Card);
            break;
        case 3:
            OK = Gesture(Center(Field), Center(Field) + FVector2D(30, 15)) && Game.Army.IsEmpty();
            break;
        case 4:
            GMCheckTick = Game.Tick;
            Accumulator = BattleTime::Seconds - .001f;
            OK = Tap(Field) && GMLastCell == Field && Game.Army.Num() == 1 && Game.Army[0].Card == Card;
            break;
        case 5:
            OK = Game.Tick > GMCheckTick && Tap(Field) && Game.Army.Num() == 2 && Game.Army[1].Slot == 1 && Press(A::GMCard, Card) &&
                 GMTool == A::None && Press(A::GMAdvanced);
            break;
        case 6:
            OK = Press(A::GMSide, 1) && Press(A::GMCard, 5) && Tap(Field) && Game.Army.Num() == 3 &&
                 Game.Army.Last().Side == 1 && Game.Army.Last().Form == EUnitForm::Advanced;
            break;
        case 7:
            OK = Press(A::GMBuildings);
            break;
        case 8:
            GMCheckTick = Game.Tick;
            Accumulator = BattleTime::Seconds - .001f;
            OK = Press(A::GMCard, 2) && Tap(Camp) && Game.Tiles[Camp].Site == ESite::Camp &&
                 Game.Tiles[Camp].Card == 2 && Game.Tiles[Camp].Side == 1;
            break;
        case 9:
            OK = Game.Tick > GMCheckTick && Press(A::GMSide, 0) && Press(A::GMUpgrade) && Tap(Camp) &&
                 Game.Tiles[Camp].Level == 2;
            break;
        case 10:
            OK = Press(A::GMMine) && Tap(Mine) && Game.Tiles[Mine].Site == ESite::Mine;
            break;
        case 11:
            OK = Press(A::GMTower, Cannon) && Tap(Tower) && Game.Tiles[Tower].Site == ESite::Tower &&
                 Game.Tiles[Tower].Tower == Cannon && Game.Gold[0] == 100 && Game.Gold[1] == 100;
            break;
        case 12:
            OK = Tap(Mine) && Game.Tiles[Mine].Site == ESite::Mine && NoticeTime > 0;
            break;
        case 13:
            OK = Press(A::GMBack) && GMPanel == EZGMPanel::Menu;
            break;
        case 14:
            OK = Press(A::GMBuildings) && Deploying() && GMTool == A::None;
            break;
        case 15:
            OK = GMCheckProfile == EncodeProfile() && Press(A::ToggleGM) &&
                 GMPanel == EZGMPanel::Closed && !Paused;
            break;
        case 16:
            OK = Press(A::Pause) && Paused;
            GMCheckTick = Game.Tick;
            Accumulator = BattleTime::Seconds - .001f;
            break;
        case 17:
            OK = Press(A::ToggleGM);
            break;
        case 18:
            OK = Press(A::GMBase);
            break;
        case 19:
            OK = Game.Tick == GMCheckTick && Press(A::GMCard, 0) && Tap(Field) && Game.Army.Num() == 4 &&
                 Press(A::ToggleGM) && Paused;
            break;
        case 20:
            OK = Game.Tick == GMCheckTick && Press(A::Pause) && !Paused;
            break;
        case 21:
            OK = Game.Tick > GMCheckTick && Press(A::ToggleGM);
            break;
        case 22:
            // Exercise the actual simulation, including an income payout and a camp spawn under the panel.
            OK = Press(A::GMBuildings);
            Game.Tick = 122;
            Game.Tiles[Mine].Timer = FTile::IncomeTicks - 1;
            Game.Tiles[Camp].Timer = Game.Cards[Game.Tiles[Camp].Card].AdvancedSpec.Spawn;
            Accumulator = BattleTime::Seconds - .001f;
            break;
        case 23:
            OK = Deploying() && Game.Tiles[Mine].PaidTick == 123 &&
                 Game.Army.ContainsByPredicate([Camp](const FSoldier& U)
                 { return U.Home == Camp && U.Form == EUnitForm::Advanced; }) && Press(A::GMBase);
            break;
        case 24:
            OK = Press(A::GMCard, 0) && Tap(Field) && Deploying();
            Game.Tick = BattleTime::Limit - 1;
            Accumulator = BattleTime::Seconds - .001f;
            break;
        case 25:
            OK = Game.Winner != -2 && GMPanel == EZGMPanel::Closed && GMTool == A::None &&
                 GMCheckProfile == EncodeProfile() && !Press(A::GMBase);
            break;
        default:
            UE_LOG(LogTemp, Display, TEXT("ZGame placement check OK, %d steps"), TestStep);
            TestStep = -1;
            return;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame placement failed at step %d, tool %d, cell %d, %s"),
                   TestStep, int32(GMTool), GMLastCell, *Notice);
            TestStep = -1;
            return;
        }
        if (Capture && (TestStep == 0 || TestStep == 4 || TestStep == 6 || TestStep == 11 || TestStep == 12 ||
                        TestStep == 15 || TestStep == 23 || TestStep == 25))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Placement-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGM")))
    {
        // This suite runs only on the preview roster. Never save or overwrite the player's file.
        using Panel = EZGMPanel;
        bool OK = false;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            OK = Preview && Press(A::ToggleGM) && GMPanel == Panel::Menu;
            break;
        case 1:
            GMCheckTick = Game.Tick;
            Accumulator = BattleTime::Seconds - .001f;
            OK = Table->UnitPercent == 100 && Press(A::GMUnitScale, -10) && Table->UnitPercent == 90 &&
                 Press(A::GMUnitScale, 10) && Table->UnitPercent == 100 &&
                 Press(A::GMUnitScale, 10) && Table->UnitPercent == 110 &&
                 Press(A::GMUnitScale) && Table->UnitPercent == 100 &&
                 !Press(A::Auto) && !Press(A::GMConfirmReset) && Press(A::GMResetStars);
            break;
        case 2:
            OK = GMCheckTick == Game.Tick && GMPanel == Panel::ConfirmReset && Press(A::GMBack) &&
                 GMPanel == Panel::Menu;
            break;
        case 3:
            OK = GMCheckTick < Game.Tick && EncodeProfile() == GMCheckProfile && Press(A::ToggleGM) &&
                 GMPanel == Panel::Closed && !Paused;
            break;
        case 4:
            OK = Press(A::Pause) && Paused;
            break;
        case 5:
            OK = Press(A::ToggleGM) && GMPanel == Panel::Menu;
            break;
        case 6:
            OK = Gesture({2, 2}, {2, 2}) && GMPanel == Panel::Closed && Paused;
            break;
        case 7:
            OK = Press(A::Home) && !InBattle;
            break;
        case 8:
            OK = Press(A::Preset, 1);
            break;
        case 9:
            OK = Press(A::Slot, 4) && Game.Cards[Inspect].Advanced;
            break;
        case 10:
            OK = Press(A::ToggleGM) && GMPanel == Panel::Menu;
            break;
        case 11:
            OK = !Press(A::Promote) && Press(A::GMResetStars) && GMPanel == Panel::ConfirmReset;
            break;
        case 12:
        {
            const auto Before = Game.Cards;
            OK = EncodeProfile() == GMCheckProfile && Press(A::GMConfirmReset) && GMPanel == Panel::Closed &&
                 Preset == 1 && Inspect == EditingDeck()[4];
            for (int32 I = 0; I < Before.Num(); ++I)
            {
                const auto& Old = Before[I];
                const auto& Now = Game.Cards[I];
                int32 Expected = Old.Shards;
                for (int32 J = 0; J < Old.Stars - 1; ++J)
                    Expected += Old.Costs[J];
                OK &= Now.Stars == 1 && !Now.Advanced && Now.Shards == Expected &&
                      Now.AdvMats == Old.AdvMats + (Old.Advanced ? Old.AdvCost : 0) && Now.Rank == Old.Rank;
            }
            const FString Saved = EncodeProfile();
            OK &= Saved.StartsWith(GMCheckProfile.Left(GMCheckProfile.Find(TEXT(" cards-v2"))) + TEXT(" cards-v2 "));
            GMCheckProfile = Saved;
            break;
        }
        case 13:
            OK = Press(A::ToggleGM);
            break;
        case 14:
            Activate(A::GMResetStars);
            Activate(A::GMConfirmReset);
            OK = !Press(A::GMResetStars) && GMPanel == Panel::Menu && EncodeProfile() == GMCheckProfile &&
                 Press(A::ToggleGM);
            break;
        case 15:
        case 16:
        case 17:
            OK = Press(A::Promote) && Game.Cards[Inspect].Stars == TestStep - 13 && !Game.Cards[Inspect].Advanced;
            break;
        case 18:
            // Rebuild the vampire with its refunds, then reload the one-star snapshot.
            OK = Press(A::Promote) && Game.Cards[Inspect].Advanced;
            DecodeProfile(GMCheckProfile);
            OK &= EncodeProfile() == GMCheckProfile && !Game.Cards[Inspect].Advanced && Game.Cards[Inspect].Stars == 1;
            ResetSelection();
            break;
        default:
            UE_LOG(LogTemp, Display, TEXT("ZGame GM check OK, %d steps, %d cards"), TestStep, Game.Cards.Num());
            TestStep = -1;
            return;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame GM check failed at step %d"), TestStep);
            TestStep = -1;
            return;
        }
        if (Capture && (TestStep == 0 || TestStep == 9 || TestStep == 10 || TestStep == 11 ||
                        TestStep == 12 || TestStep == 13))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GM-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        ++TestStep;
        return;
    }
    const bool RecordBuild = FParse::Param(FCommandLine::Get(), TEXT("ZBuildSequence"));
    const auto HasControl = [&](A Action)
    {
        return Hits.ContainsByPredicate([Action](const FZHit& Region) { return Region.Action == Action; });
    };
    const auto PressTroop = [&](int32 SlotIndex, EUnitForm Form = EUnitForm::Base)
    {
        return Press(A::Troop, Game.Deck[0][SlotIndex], int32(Form));
    };
    const auto CaptureSite = [&](const TCHAR* State)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureBuild")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BuildView-%s-%s.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), State), true, false);
    };
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCampUpgrade")))
    {
        const int32 Cell = Game.Castle[0] + 1;
        auto& Camp = Game.Tiles[Cell];
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            Game.Auto = Game.RedAuto = false;
            Speed = 0;
            Game.Tick = 0;
            Camp.Marker = 2;
            OK = Game.Build(0, Cell).IsEmpty() && Camp.Site == ESite::Camp;
            if (OK)
            {
                Game.Tick = BattleTime::Hz;
                Game.Cards[Camp.Card].Stars = 4;
                Game.Cards[Camp.Card].Advanced = false;
                Game.Gold[0] = Game.Cards[Camp.Card].CampUpgradePrice - 1;
            }
            break;
        case 1:
            OK = Press(A::Select, Cell) && Selected == Cell;
            CaptureSite(TEXT("CampLocked"));
            break;
        case 2:
            OK = !HasControl(A::Improve) && Camp.Level == 1;
            Game.Cards[Camp.Card].Advanced = true;
            CaptureSite(TEXT("CampShort"));
            break;
        case 3:
            OK = Press(A::Improve) && NoticeTime > 0 && Camp.Level == 1 &&
                 Game.Gold[0] == Game.Cards[Camp.Card].CampUpgradePrice - 1;
            NoticeTime = 0;
            ++Game.Gold[0];
            CaptureSite(TEXT("CampReady"));
            break;
        case 4:
            OK = HasControl(A::Improve) && Press(A::Close) && Press(A::BuildMode) && ChoosingSite;
            break;
        case 5:
        {
            if (Table->BuildBlend < 1)
                return;
            const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
            OK = Gesture(P, P) && Selected == Cell;
            CaptureSite(TEXT("CampBuildMode"));
            break;
        }
        case 6:
            OK = Press(A::Improve) && Camp.Level == 2 && Game.Gold[0] == 0 && !Game.GMUsed && ChoosingSite;
            break;
        default:
            OK = !HasControl(A::Improve);
            if (OK)
                UE_LOG(LogTemp, Display, TEXT("ZGame camp upgrade UI check OK"));
            TestStep = INDEX_NONE;
            break;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame camp upgrade UI check failed at step %d"), TestStep);
            TestStep = INDEX_NONE;
        }
        if (TestStep >= 0)
            ++TestStep;
        return;
    }
    auto CaptureBuild = [&]()
    {
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BattleBuild-%s-%03d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), BuildCaptureFrame++),true,false);
    };
    // Render the actual lobby at each size, with demo data only. Check all
    // frame textures, including those which would otherwise load on later ticks.
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckPortraits")))
    {
        if (TestStep == 0)
        {
            Press(A::Pause);
            ++TestStep;
            return;
        }
        if (TestStep == 1)
        {
            Press(A::Home);
            ++TestStep;
            return;
        }
        const int32 CardIndex = (TestStep - 2) / 2;
        const bool Advanced = TestStep % 2 != 0;
        if (!Game.Cards.IsValidIndex(CardIndex))
        {
            UE_LOG(LogTemp, Display, TEXT("ZGame portrait check OK, %d units"), Game.Cards.Num());
            TestStep = -1;
            return;
        }
        ++TestStep;
        auto& Card = Game.Cards[CardIndex];
        if (Advanced && Card.AdvIdle.Ends.IsEmpty())
            return;
        if (CardIndex > 0)
            Game.Cards[CardIndex - 1].Advanced = false;
        Inspect = CardIndex;
        Card.Advanced = Advanced;
        if (Advanced)
            Card.Stars = 4;
        const auto& Idle = Card.Portrait(true);
        const auto* Scene = Image(Card.DetailBackground());
        if (!Scene || Scene->GetSizeX() < 908 || Scene->GetSizeY() < 424 || DetailBackgrounds.Num() > 2)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame detail backdrop check failed on %s"), *Card.DetailBackground());
            TestStep = -1;
            return;
        }
        TArray<FString> Paths = {FString::Printf(TEXT("card_hd/icons/career_%d"), Card.JobId),
                                 FString::Printf(TEXT("card_hd/icons/faction_%d"), Card.RaceId)};
        for (int32 I = 1; I <= Idle.Ends.Num(); ++I)
            Paths.Add(Idle.CardDir / FString::FromInt(I));
        for (const auto& Path : Paths)
        {
            const UTexture2D* Tex = Image(Path);
            if (!Tex || Tex->GetSizeX() != 256 || Tex->GetSizeY() != 256 || Tex->GetNumMips() != 9)
            {
                UE_LOG(LogTemp, Error, TEXT("ZGame UI check failed on %s"), *Path);
                TestStep = -1;
                return;
            }
        }
        if (Capture && (!Advanced || Card.Id == 1005 || Card.Id == 1006 || Card.Id == 1008 || Card.Id == 2002 ||
                        Card.Id == 2005))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("CardArt-%s-%s.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), *FPaths::GetCleanFilename(Idle.CardDir)), true, false);
        return;
    }
    const bool CheckCards = FParse::Param(FCommandLine::Get(), TEXT("ZCheckCards"));
    // Use the demo vampire in the desktop candidate list and the mobile deck's leftmost slot.
    // The demo starts advanced, so reset this one card before clicking the actual breakthrough button.
    if (FParse::Param(FCommandLine::Get(), TEXT("ZBreakSequence")))
    {
        const int32 Id = Game.Cards.IndexOfByPredicate([](const FCard& Card) { return Card.Id == 2005; });
        const int32 Frame = TestStep - 3;
        bool OK = Id != INDEX_NONE;
        if (TestStep == 0)
            OK &= Press(A::Pause);
        else if (TestStep == 1)
            OK &= Press(A::Home);
        else if (TestStep == 2)
            OK &= Mobile ? Press(A::Preset, 1) : Press(A::Choose, Id);
        else if (Frame == 0)
        {
            OK &= (!Mobile || Press(A::Slot, 4)) && Inspect == Id;
            if (OK)
            {
                auto& C = Game.Cards[Id];
                C.Advanced = false;
                C.AdvMats = C.AdvCost;
            }
        }
        else if (Frame == 12)
            OK &= Press(A::Promote) && PromotedCard == Id && PromoteTime == BreakDuration;
        else if (Frame > 12)
            OK &= Game.Cards[Inspect].Advanced && Game.Cards[Inspect].AdvMats == 0;
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame breakthrough check failed at step %d"), TestStep);
            TestStep = -1;
            return;
        }
        if (Frame >= 0)
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Break-%s-%03d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
        if (Frame >= 130 && PromoteTime <= 0)
        {
            UE_LOG(LogTemp, Display, TEXT("ZGame breakthrough check OK, %d frames"), Frame + 1);
            TestStep = -1;
        }
        else
            ++TestStep;
        return;
    }
    if (Capture && !CheckCards && TestStep == 7 && PromoteTime > PromoteDuration - .85f)
    {
        if (PromoteTime < PromoteDuration - .48f && !CapturedPromotion)
        {
            FScreenshotRequest::RequestScreenshot(true);
            CapturedPromotion = true;
        }
        return;
    }
    bool Success = false;
    if (CheckCards)
    {
        auto Drag = [&](A From, int32 Index, int32 To, A TargetAction = A::Slot)
        {
            auto Find = [&](A Action, int32 Id)
            {
                return Hits.FindByPredicate([=](const FZHit& Hit) { return Hit.Action == Action && Hit.Index == Id; });
            };
            const auto* Source = Find(From, Index);
            const auto* Target = Find(TargetAction, To);
            if (!Source || !Target)
                return false;
            return Gesture((Source->Min + Source->Max) * .5, (Target->Min + Target->Max) * .5,
                           false, From == A::Choose ? .3f : 0.f) && !Comparing && DragCard == INDEX_NONE;
        };
        switch (TestStep)
        {
        case 0:
            Success = Press(A::Pause);
            break;
        case 1:
            Success = Press(A::Home);
            break;
        case 2:
            Success = Press(A::Slot, 7) && Game.Cards[Inspect].Flying;
            break;
        case 3:
            Success = Press(A::Tip, 8) && !Game.Flight.Detail.IsEmpty();
            break;
        case 4:
            Success = Press(A::Slot, 6) && !Tip && !Game.Cards[Inspect].Flying;
            break;
        case 5:
            Success = Press(A::Tip, 10);
            break;
        case 6:
            Success = Press(A::TipLink, 0) && TipPath.Num() == 1 &&
                      Game.Cards[Inspect].Traits[0].Links[0].Body.Contains(TEXT("0.5×知识"));
            break;
        case 7:
            Gesture({1, 1}, {1, 1});
            Success = TipPath.IsEmpty() && Tip == 10;
            break;
        case 8:
            Success = Press(A::Preset, 1) && !Tip;
            break;
        case 9:
            Success = Press(A::Slot, 7) && Press(A::Tip, 10);
            break;
        case 10:
            Success = Press(A::TipLink, 0) && TipPath.Num() == 1;
            break;
        case 11:
            Success = Press(A::TipLink, 1) && TipPath.Num() == 2;
            break;
        case 12:
            Gesture({1, 1}, {1, 1});
            Success = TipPath.Num() == 1 && Tip == 10;
            break;
        case 13:
            Success = Press(A::TipLink, 2) && TipPath.Num() == 2;
            break;
        case 14:
            Gesture({1, 1}, {1, 1});
            Success = TipPath.Num() == 1;
            break;
        case 15:
            Gesture({1, 1}, {1, 1});
            Success = TipPath.IsEmpty() && Tip == 10;
            break;
        case 16:
            Success = Press(A::Tip, 10) && Tip == 0;
            break;
        case 17:
        {
            const auto Deck = EditingDeck();
            Success = Drag(A::Slot, 0, 1) && EditingDeck()[1] == Deck[0] && EditingDeck()[0] == Deck[1] &&
                      Game.Deck[0] == Decks[0] && SwapSlot == 1 && SwapTime > 0;
            break;
        }
        case 18:
            Success = Drag(A::Slot, 1, 0) && EditingDeck() == Game.Deck[1];
            break;
        case 19:
            SwapTime = 0;
            if (Mobile)
                Success = Press(A::Roster, AllCardsPane) && Pane == AllCardsPane && Inspect == 0 && !Comparing;
            else
                Success = Drag(A::Choose, 6, 0) && EditingDeck() == Game.Deck[1] && NoticeTime > 0 && !SwapTime;
            break;
        case 20:
            if (Mobile)
            {
                // A tap outside the current deck only inspects the card.
                Success = !HasControl(A::Slot) && Press(A::Choose, 1) && Inspect == 1 && !Comparing &&
                          EditingDeck() == Game.Deck[1] && Press(A::Race, 2) && Press(A::Rank, 4) &&
                          Game.Cards[Inspect].RaceId == 2 && Game.Cards[Inspect].Rank == 4;
                break;
            }
            // Drag out the last common. Editing another preset must not change the active deck.
            Success = Drag(A::Slot, 0, 2, A::Choose) && EditingDeck()[0] == 2 && Game.Deck[0] == Decks[0] &&
                      Slot == 0 && Inspect == 2 && SwapTime > 0 && !Candidates.Offset;
            break;
        case 21:
            Success = Press(A::Preset, 0) && (!Mobile || (Pane == AllCardsPane && !Candidates.Offset &&
                      !HasControl(A::More) && Press(A::Choose, 15) && !Comparing && Press(A::Roster, 0) && Pane == 0));
            break;
        case 22:
            Success = Press(A::Slot, 1) && Game.Cards[Inspect].Stars == 3;
            break;
        case 23:
            Success = Press(A::Promote) && Game.Cards[Inspect].CanAdvance();
            PromoteTime = 0;
            break;
        case 24:
        {
            auto& C = Game.Cards[Inspect];
            const int32 Balance = C.Shards;
            C.AdvMats = C.AdvCost - 1;
            Success = Press(A::Promote) && !C.Advanced && C.AdvMats == C.AdvCost - 1 && Balance == C.Shards && !PromoteTime;
            C.AdvMats = C.AdvCost + 2;
            break;
        }
        case 25:
        {
            auto& C = Game.Cards[Inspect];
            const int32 Balance = C.Shards;
            Success = Press(A::Promote) && C.Advanced && C.AdvMats == 2 && C.Shards == Balance &&
                      C.DisplayName() == C.AdvName && &C.Portrait(true) == &C.AdvIdle &&
                      PromotedCard == Inspect && PromoteTime == BreakDuration && !SwapTime;
            break;
        }
        case 26:
        {
            if (Capture && PromoteTime > BreakDuration - 1.65f)
                return;
            if (Capture)
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Cards-%s-Break.png"),
                    Mobile ? TEXT("Mobile") : TEXT("Desktop")), true, false);
            auto& C = Game.Cards[Inspect];
            const FString Profile = EncodeProfile();
            const float Remaining = PromoteTime;
            Success = Press(A::Promote) && EncodeProfile() == Profile && PromoteTime == Remaining;
            const FString Old = Profile.Left(Profile.Find(TEXT(" cards-v2"))) + FString::Printf(TEXT(" %d 4 17"), C.Id);
            DecodeProfile(Old);
            Success &= !C.Advanced && C.Stars == 4 && C.Shards == 17;
            C.AdvMats = 0;
            DecodeProfile(Profile);
            Success &= C.Advanced && C.AdvMats == 2 && EncodeProfile() == Profile;
            break;
        }
        case 27:
            Success = Press(A::Detail);
            break;
        case 28:
            Success = Press(A::Race, 2) && Press(A::Rank, 4);
            break;
        case 29:
            Success = Press(A::Choose, 15) && Comparing;
            break;
        case 30:
            Success = Press(A::Tip, 10) && Comparing;
            break;
        case 31:
            Success = Press(A::TipLink, 0) && Comparing && TipPath.Num() == 1;
            break;
        case 32:
            Gesture({1, 1}, {1, 1});
            Success = Comparing && Tip == 10 && TipPath.IsEmpty();
            break;
        case 33:
            Success = Press(A::CancelSwap) && !Comparing && !Tip && TipPath.IsEmpty() && !SwapTime;
            break;
        case 34:
            // Skeleton and ghost share the first skill. Test both anchors and the ghost's locked third skill.
            ApplySwap(4, 8);
            CompareCard(4, 10);
            Success = Comparing && EditingDeck()[4] == 8 && Game.ValidDeck(ProposedDeck());
            break;
        case 35:
            Success = !Press(A::Tip, -10) && Press(A::Tip, -12) && Tip == -12 && Comparing;
            break;
        case 36:
            Success = Press(A::Tip, 12) && Tip == 12 && Comparing;
            break;
        case 37:
            Success = Press(A::Tip, 12) && !Tip && Comparing;
            break;
        case 38:
            Success = Press(A::Tip, 14) && Tip == 14 && Game.Cards[Inspect].Stars < 3;
            break;
        case 39:
            Success = Press(A::TipLink, 0) && TipPath.Num() == 1 && Comparing;
            break;
        case 40:
            Gesture({1, 1}, {1, 1});
            Success = Tip == 14 && TipPath.IsEmpty() && Comparing;
            break;
        case 41:
            Gesture({1, 1}, {1, 1});
            Success = !Tip && Comparing && !SwapTime && Press(A::ConfirmSwap) && !Comparing &&
                      SwapSlot == 4 && SwapTime > 0 && EditingDeck()[4] == 10;
            break;
        case 42:
            if (Capture && SwapTime > SwapDuration - .24f)
                return;
            Success = Inspect == EditingDeck()[4];
            break;
        case 43:
            Success = Press(A::Slot, 7) && Press(A::Promote) && Press(A::Promote) && Game.Cards[Inspect].Stars == 3;
            break;
        case 44:
            Success = Press(A::Promote) && Game.Cards[Inspect].Stars == 4 && !Game.Cards[Inspect].Advanced &&
                      PromotedCard == Inspect && PromoteTime == PromoteDuration && !SwapTime;
            break;
        case 45:
            if (Capture && PromoteTime > PromoteDuration - .56f)
                return;
            Success = !Game.Cards[Inspect].Advanced;
            break;
        case 46:
            PromoteTime = 0;
            Success = Press(A::Preset, 1);
            break;
        case 47:
            Success = Press(A::Slot, 4) && Game.Cards[Inspect].Id == 2005 &&
                      Game.Cards[Inspect].Advanced && Game.Cards[Inspect].Rank == 3;
            break;
        case 48:
        {
            const auto& Ability = Game.Cards[Inspect].StarSkills[3];
            // Bat swarm has one link followed by three independent values.
            Success = !Press(A::Tip, 15) && Press(A::None, 15) && !Tip &&
                      Ability.Links.Num() == 1 && Ability.Spans.Num() == 4 &&
                      Ability.Spans[0].LinkIndex == 0 && Ability.Spans[1].LinkIndex == INDEX_NONE &&
                      Ability.Spans[2].LinkIndex == INDEX_NONE && Ability.Spans[3].LinkIndex == INDEX_NONE;
            break;
        }
        case 49:
            Success = !Press(A::Tip, 15, 1) && Press(A::Tip, 15, 0) && Tip == 15 && TipInlineLink == 0 &&
                      TipPath.IsEmpty() && Game.Cards[Inspect].StarSkills[3].Links[0].BodySpans.Num() == 2;
            break;
        case 50:
            Success = Gesture({1, 1}, {1, 1}) && !Tip && TipInlineLink == INDEX_NONE && TipPath.IsEmpty();
            break;
        case 51:
            Success = Press(A::Preset, 0) && Press(A::Slot, 6) && Game.Cards[Inspect].Id == 1007;
            break;
        case 52:
        {
            // The mage's long skills must scroll without opening a tip or dragging a card.
            const auto& Bounds = Abilities.Bounds;
            const double X = (Bounds.Min.X + Bounds.Max.X) * .5;
            Success = Abilities.MaxOffset > 0 && !Abilities.Offset &&
                      Gesture({X, Bounds.Max.Y - 8}, {X, Bounds.Min.Y + 8}) &&
                      Abilities.Offset == Abilities.MaxOffset && !Tip && DragCard == INDEX_NONE;
            break;
        }
        case 53:
            Success = Press(A::Tip, 11, 0) && Tip == 11 && TipInlineLink == 0 &&
                      !Game.Cards[Inspect].Traits[1].Links[0].Buff;
            break;
        case 54:
            Success = Press(A::Slot, 5) && !Tip && Game.Cards[Inspect].Id == 1006;
            break;
        case 55:
        {
            // Switching cards returns to the first row. Only traits have a whole-row tooltip.
            Success = !Abilities.Offset;
            double Bottom = Abilities.Bounds.Min.Y;
            for (int32 Key : {10, 12, 13, 14, 15, 11})
            {
                const auto* Row = Hits.FindByPredicate([Key](const FZHit& Hit)
                    { return Hit.Action == (Key < 12 ? A::Tip : A::None) && Hit.Index == Key && Hit.InlineLink == INDEX_NONE; });
                if (!Row || Row->Min.Y < Bottom - .01 || Row->Max.Y > Abilities.Bounds.Max.Y)
                {
                    Success = false;
                    break;
                }
                Bottom = Row->Max.Y;
            }
            for (const auto& Trait : Game.Cards[Inspect].Traits)
                Success &= Trait.Spans.Num() == 3 && !Trait.Spans.ContainsByPredicate(
                    [](const FCardSpan& Span) { return Span.LinkIndex != INDEX_NONE; });
            break;
        }
        case 56:
            Success = Press(A::Slot, 6) && Game.Cards[Inspect].Id == 1007;
            break;
        case 57:
            // Blizzard's two independent links are now on the first star.
            Success = Game.Cards[Inspect].Stars == 1 && Press(A::Tip, 12, 0) && Tip == 12 && TipInlineLink == 0;
            break;
        case 58:
            Success = Press(A::Tip, 12, 1) && Tip == 12 && TipInlineLink == 1 && TipPath.IsEmpty();
            break;
        case 59:
            Success = Press(A::Tip, 12, 1) && !Tip && TipInlineLink == INDEX_NONE;
            break;
        case 60:
            Success = Press(A::Preset, 1) && Press(A::Slot, 4) && Game.Cards[Inspect].Id == 2005;
            if (Success)
            {
                Game.Cards[Inspect].Advanced = false;
                Game.Cards[Inspect].Stars = 1;
            }
            break;
        case 61:
            Success = !Press(A::Tip, 15) && Press(A::Tip, 15, 0) && TipInlineLink == 0 &&
                      Game.Cards[Inspect].StarSkills[3].Links[0].Title == TEXT("蝠群");
            break;
        case 62:
            Success = Gesture({1, 1}, {1, 1}) && !Tip && Press(A::Slot, 7);
            break;
        case 63:
            Success = Press(A::Tip, 10, 0) && Tip == 10 && TipInlineLink == 0;
            break;
        case 64:
            Success = Press(A::TipLink, 1) && TipPath.Num() == 1;
            break;
        case 65:
            Success = Gesture({1, 1}, {1, 1}) && TipPath.IsEmpty() && Tip == 10 && TipInlineLink == 0;
            break;
        case 66:
            Success = Gesture({1, 1}, {1, 1}) && !Tip && TipInlineLink == INDEX_NONE;
            break;
        case 67:
            Success = Press(A::Preset, 0) && Press(A::Slot, 5);
            break;
        case 68:
            Success = Mobile ? Press(A::Detail) && Pane == 1 : Press(A::Roster, 0);
            break;
        case 69:
        {
            const auto Start = Candidates.Bounds.Max - FVector2D(90, 60);
            const int32 Before = Inspect;
            Success = Candidates.MaxOffset > 0 && !Candidates.Offset && HitAt(Start).Action == A::Choose &&
                      Gesture(Start, Start - FVector2D(0, 120)) && FMath::IsNearlyEqual(Candidates.Offset, 120.f, .1f) &&
                      Inspect == Before && !Comparing && !Abilities.Offset;
            break;
        }
        case 70:
        {
            const auto& Bounds = Candidates.Bounds;
            const double X = Bounds.Min.X + 80;
            Success = HitAt({X, Bounds.Min.Y}).Action == A::Choose &&
                      HitAt({X, Bounds.Min.Y - 1}).Action != A::Choose &&
                      HitAt({X, Bounds.Max.Y}).Action != A::Choose &&
                      Gesture({X, Bounds.Max.Y - 30}, {X, Bounds.Min.Y + 30}) &&
                      Candidates.Offset == Candidates.MaxOffset && !Comparing;
            break;
        }
        case 71:
            // The last row was offscreen before the swipe. Picking it must use the new hit positions.
            Success = Press(A::Choose, 7) && Inspect == 7 && Comparing == Mobile;
            break;
        case 72:
            Success = !Mobile || (ScrollAt(Candidates.Bounds.Min) == nullptr && Press(A::CancelSwap));
            break;
        case 73:
        {
            const auto Start = Candidates.Bounds.Min + FVector2D(80, 40);
            Success = Gesture(Start, Start + FVector2D(0, 150)) && Candidates.Offset < Candidates.MaxOffset;
            Pointer = Start;
            Wheel(-.5f);
            Success &= FMath::IsNearlyEqual(Candidates.Offset, Candidates.MaxOffset - 150 - .5f * Candidates.Step, .1f);
            Wheel(1);
            Success &= Candidates.Offset > 0 && Press(A::Race, 1) && !Candidates.Offset;
            break;
        }
        case 74:
            Success = !Candidates.MaxOffset && !ScrollAt(Candidates.Bounds.Min) && Press(A::Race, 0);
            break;
        case 75:
        {
            const auto* Jump = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::More; });
            Success = Jump && Press(A::More, Jump->Index) && Candidates.Offset == Candidates.MaxOffset;
            break;
        }
        case 76:
            Success = Press(A::More, 0) && !Candidates.Offset;
            break;
        case 77:
        {
            // A quick vertical swipe can end directly over an active slot.
            const auto Start = Candidates.Bounds.Min + FVector2D(70, 110);
            const auto Deck = EditingDeck();
            const auto End = Start - FVector2D(0, Mobile ? 200 : 280);
            Success = HitAt(Start).Action == A::Choose && (Mobile || HitAt(End).Action == A::Slot) &&
                      Gesture(Start, End) && Candidates.Offset > 0 && EditingDeck() == Deck && !Comparing;
            break;
        }
        case 78:
        {
            const auto Point = Candidates.Bounds.Min + FVector2D(80, 70);
            const float Before = Candidates.Offset;
            Success = Trackpad(Point, {0, 12}) &&
                      FMath::IsNearlyEqual(Candidates.Offset, Before - 12, .1f);
            break;
        }
        case 79:
            Success = Press(A::Roster, 0) && Press(A::Preset, Mobile ? 0 : 2);
            break;
        case 80:
            // The ghost is a desktop candidate and was swapped into mobile slot 4 in step 41.
            Success = (Mobile ? Press(A::Slot, 4) : Press(A::Choose, 10)) && Game.Cards[Inspect].Id == 2003;
            break;
        case 81:
        {
            const auto& C = Game.Cards[Inspect];
            const FString Before = EncodeProfile();
            Success = Press(A::ToggleCardForm) && !C.Advanced && C.DisplayName(InspectForm) == C.AdvName &&
                      &C.Portrait(true, 0, InspectForm) == &C.AdvIdle && &C.Portrait(false) == &C.Idle &&
                      EncodeProfile() == Before && !PromoteTime;
            break;
        }
        case 82:
            Success = Press(A::ToggleCardForm) && InspectForm == EUnitForm::Standard &&
                      Game.Cards[Inspect].DisplayName(InspectForm) == Game.Cards[Inspect].Name;
            break;
        case 83:
            Success = Press(A::ToggleCardForm) && Press(A::Detail) && InspectForm == EUnitForm::Standard &&
                      (Mobile ? Pane == 1 : Comparing);
            break;
        case 84:
            Success = Mobile ? Press(A::Detail) : Press(A::CancelSwap);
            break;
        case 85:
            Success = Press(A::Preset, 1) && Press(A::Slot, 1) && Game.Cards[Inspect].Id == 2002;
            break;
        case 86:
        {
            const auto& C = Game.Cards[Inspect];
            Success = Press(A::ToggleCardForm) && C.Spec(C.LobbyForm(InspectForm)).HP != C.HP && C.CanAdvance();
            break;
        }
        case 87:
            Success = Press(A::Tip, 1) && Tip == 1 && InspectForm == EUnitForm::Advanced;
            break;
        case 88:
            Success = Press(A::ToggleCardForm) && !Tip && InspectForm == EUnitForm::Standard;
            break;
        case 89:
            Success = Press(A::ToggleCardForm) && Press(A::Promote) && Game.Cards[Inspect].Advanced &&
                      InspectForm == EUnitForm::Standard && PromoteTime == BreakDuration;
            PromoteTime = 0;
            break;
        case 90:
        {
            const auto& C = Game.Cards[Inspect];
            const FString Before = EncodeProfile();
            Success = Press(A::ToggleCardForm) && C.DisplayName(InspectForm) == C.Name &&
                      &C.Portrait(true, 0, InspectForm) == &C.Idle && C.Advanced && EncodeProfile() == Before;
            break;
        }
        case 91:
            Success = Press(A::Slot, 5) && InspectForm == EUnitForm::Standard && Game.Cards[Inspect].Id == 2006;
            break;
        case 92:
            Success = Press(A::ToggleCardForm) && !Game.Cards[Inspect].AdvIdle.CardDir.IsEmpty();
            break;
        case 93:
        {
            const auto& C = Game.Cards[Inspect];
            const int32 Stars = C.Stars, Shards = C.Shards;
            Success = Press(A::Promote) && C.Stars == Stars + 1 && C.Shards == Shards - C.Costs[Stars - 1] &&
                      !C.Advanced && InspectForm == EUnitForm::Advanced && PromoteTime == PromoteDuration;
            break;
        }
        case 94:
            Success = Press(A::Preset, 0) && InspectForm == EUnitForm::Standard;
            break;
        case 95:
        {
            const auto Before = EncodeProfile();
            if (Mobile)
                Success = Press(A::Roster, AllCardsPane) && !FilterRace && !FilterRank && !Candidates.Offset;
            else
                Success = Drag(A::Slot, 0, 14, A::Choose) && NoticeTime > 0 && Notice == LegendaryLimitText();
            Success &= EncodeProfile() == Before && !SwapTime;
            break;
        }
        case 96:
            if (Mobile)
            {
                const auto Start = Candidates.Bounds.Max - FVector2D(60, 30);
                Success = Press(A::Choose, 1) && Inspect == 1 && Slot == 1 && !Comparing &&
                          Gesture(Start, Start - FVector2D(0, 560)) && Candidates.Offset == Candidates.MaxOffset;
            }
            else
                Success = Drag(A::Slot, 6, 14, A::Choose) && EditingDeck()[6] == 14 &&
                          Game.Deck[0] == EditingDeck() && Inspect == 14 && SwapSlot == 6;
            break;
        case 97:
            if (Mobile)
                Success = Press(A::Choose, 8) && Inspect == 8 && !Comparing && Press(A::Detail) && Comparing;
            else
                Success = Drag(A::Choose, 6, 6) && EditingDeck()[6] == 6 && Game.Deck[0] == EditingDeck();
            break;
        case 98:
            if (Mobile)
                Success = Press(A::CancelSwap) && !Comparing && Pane == AllCardsPane && Inspect == 8 &&
                          Slot == 1 && EditingDeck()[1] == 1 && Candidates.Offset > 0;
            else
                Success = Drag(A::Slot, 0, 1, A::Choose) && EditingDeck()[0] == 1 && EditingDeck()[1] == 0;
            break;
        case 99:
        {
            // Only excess legendaries are replaced when importing an older preset.
            auto Expected = Game.Deck[1];
            Expected[2] = 6;
            Expected[3] = 7;
            Decks[0] = Expected;
            DecodeProfile(EncodeProfile());
            Expected[6] = EditingDeck()[6];
            Expected[7] = EditingDeck()[7];
            Success = Game.ValidDeck(EditingDeck()) && EditingDeck() == Expected && Game.Deck[0] == Expected;
            break;
        }
        default:
            UE_LOG(LogTemp, Display, TEXT("ZGame card check OK, %d steps"), TestStep);
            TestStep = -1;
            return;
        }
        if (Success && Capture && (TestStep == 3 || TestStep == 5 || TestStep == 6 || TestStep == 11 ||
                                    TestStep == 13 || TestStep == 23 || TestStep == 25 || TestStep == 28 || TestStep == 31 ||
                                    TestStep == 34 || TestStep == 35 || TestStep == 36 || TestStep == 38 || TestStep == 39 ||
                                    TestStep == 42 || TestStep == 45 || TestStep == 47 || TestStep == 48 || TestStep == 49 ||
                                    TestStep == 51 || TestStep == 52 || TestStep == 53 || TestStep == 55 ||
                                    TestStep == 57 || TestStep == 58 || TestStep == 60 || TestStep == 61 ||
                                    TestStep == 63 || TestStep == 64 ||
                                    TestStep == 68 || TestStep == 69 || TestStep == 70 ||
                                    TestStep == 80 || TestStep == 81 || TestStep == 85 || TestStep == 86 ||
                                    TestStep == 87 || TestStep == 90 || TestStep == 92 ||
                                    (Mobile && (TestStep == 19 || TestStep == 20 || TestStep == 95 ||
                                                TestStep == 96 || TestStep == 98))))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Cards-%s-%02d.png"), Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
    }
    else
    switch (TestStep)
    {
    case 0:
        Success = Press(A::Pause) && Paused;
        break;
    case 1:
        Success = Press(A::Home) && !InBattle;
        break;
    case 2:
        Success = Press(A::Slot, 2) && Slot == 2;
        break;
    case 3:
        Success = true;
        for (int32 Key = 1; Key <= 11; ++Key)
            Success &=
                Hits.ContainsByPredicate([Key](const FZHit& Hit) { return Hit.Action == A::Tip && Hit.Index == Key; });
        Success &= Press(A::Tip, 4) && Tip == 4;
        break;
    case 4:
        Success = Press(A::Tip, 4) && Tip == 0;
        break;
    case 5:
        Success = !Press(A::Tip, 15) && Press(A::None, 15) && !Tip && Game.Cards[Inspect].Stars < 4;
        break;
    case 6:
    {
        const auto& Card = Game.Cards[Inspect];
        const int32 Before = Card.Stars, Balance = Card.Shards;
        Success = Press(A::Promote) && Card.Stars == Before + 1 && Card.Shards == Balance - Card.Costs[Before - 1] &&
                  Tip == 0 && PromotedCard == Inspect && PromoteTime > 0;
        break;
    }
    case 7:
        Success = Press(A::Preset, 1) && Preset == 1 && ActivePreset == 0 && Game.Deck[0] == Decks[0];
        break;
    case 8:
        Success = Press(A::Slot, 0) && Slot == 0;
        break;
    case 9:
        Success = Press(A::Detail) && Pane == 1;
        break;
    case 10:
        // Replacing the only common is allowed, but a third legendary is not.
        Success = Press(A::Choose, 6) && Comparing && !Game.ValidDeck(ProposedDeck());
        break;
    case 11:
        Success = !Press(A::ConfirmSwap) && !Press(A::Play) && Press(A::CancelSwap) && !Comparing &&
                  EditingDeck() == Game.Deck[1];
        break;
    case 12:
        Success = Press(A::Detail) && Pane == 0;
        break;
    case 13:
        Success = Press(A::Slot, 2) && Slot == 2;
        break;
    case 14:
        Success = Press(A::Detail) && Pane == 1;
        break;
    case 15:
        Success = Press(A::Race, 1) && FilterRace == 1;
        break;
    case 16:
        Success = Press(A::Choose, 2) && Comparing && EditingDeck() == Game.Deck[1] && Game.ValidDeck(ProposedDeck());
        break;
    case 17:
        Success = Press(A::CancelSwap) && !Comparing && EditingDeck() == Game.Deck[1];
        break;
    case 18:
        Success = Press(A::Choose, 2) && Comparing;
        break;
    case 19:
    {
        const auto* Confirm = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::ConfirmSwap; });
        if (!Confirm)
            break;
        const FVector2D Gap(Mobile ? 667 : 960, (Confirm->Min.Y + Confirm->Max.Y) * .5);
        Success = HitAt(Gap).Action == A::None && Gesture(Gap, Gap) && Comparing && EditingDeck() == Game.Deck[1];
        break;
    }
    case 20:
        Success = Press(A::Tip, 12) && Tip == 12 && Comparing && Inspect == 2;
        break;
    case 21:
        Success = Press(A::ConfirmSwap) && !Comparing && !Tip && Pane == 0 && EditingDeck()[2] == 2 &&
                  Game.Deck[0] == Decks[0] && SwapSlot == 2 && SwapTime > 0;
        break;
    case 22:
        Success = Press(A::SetActive) && ActivePreset == 1 && Game.Deck[0] == Decks[1];
        break;
    case 23:
        Success = Press(A::Preset, 0) && ActivePreset == 1 && Game.Deck[0] == Decks[1];
        break;
    case 24:
    {
        // Round-trip the actual profile format in memory, without writing Landscape.ini.
        const FString Saved = EncodeProfile();
        ActivePreset = 0;
        Decks[1] = Game.Deck[1];
        Game.Cards[2].Stars = 1;
        DecodeProfile(Saved);
        ResetSelection();
        Success = Preset == 1 && ActivePreset == 1 && EditingDeck()[2] == 2 && Game.Cards[2].Stars == 3;
        break;
    }
    case 25:
        Success = Press(A::Preset, 2) && ActivePreset == 1;
        break;
    case 26:
        Success = Press(A::Roster, 2) && Pane == 2;
        break;
    case 27:
        Success = Press(A::Roster, 3) && Pane == 3;
        break;
    case 28:
        Success = Press(A::Roster, 4) && Pane == 4;
        break;
    case 29:
        // Keep -ZMap=103 through the lobby so the same build checks run on sand and stone.
        Success = Press(A::SelectMap, Game.MapId == SunkenPassId ? MapIndex : Game.MapFor(Mobile)) && Pane == 0;
        break;
    case 30:
        Success = Press(A::Play) && InBattle && !Game.Auto && Game.Deck[0] == Decks[1] && Preset == 1;
        while (Game.Tick < 0 && Success)
            Game.Step();
        if (Success)
            CaptureSite(Table->bTopDown ? TEXT("Direct") : TEXT("Battle"));
        break;
    case 31:
    {
        if (!Table->bTopDown && !ChoosingSite)
        {
            if (HasControl(A::Build) || HasControl(A::TowerChoice) || !BuildMarkers.IsEmpty() ||
                !Press(A::BuildMode) || !ChoosingSite)
                break;
            return;
        }
        if (ChoosingSite && Table->BuildBlend < 1)
            return;
        if (HasControl(A::BuildMode) != ChoosingSite || HasControl(A::TowerChoice) || !CanPickSite())
            break;
        Game.Gold[0] = 142;
        int32 Mine = Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 0 && T.Marker == 0; });
        const int32 Gold = Game.Gold[0];
        Success = Mine >= 0 && Press(A::Build, Mine) && ChoosingSite == !Table->bTopDown && Selected == INDEX_NONE &&
                  Game.Tiles[Mine].Site == ESite::Mine && Game.Tiles[Mine].BuiltTick == Game.Tick &&
                  Game.Gold[0] == Gold - Game.Prices[0];
        // Capture visible, simultaneous payouts and an unaffordable higher tier.
        for (int32 I = 0; I < 12; ++I)
            Game.Step();
        if (Success && Capture)
            FScreenshotRequest::RequestScreenshot(Mobile ? TEXT("Income-Mobile.png") : TEXT("Income-Desktop.png"), true, false);
        break;
    }
    case 32:
    {
        if (ChoosingSite)
        {
            if (Press(A::BuildMode) && !ChoosingSite)
                return;
            break;
        }
        if (Table->BuildBlend > 0)
            return;
        const int32 Mine =
            Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 0 && T.Site == ESite::Mine; });
        Success = Mine >= 0 && Table->bTopDown == !BuildMarkers.IsEmpty() &&
                  HasControl(A::BuildMode) != Table->bTopDown &&
                  (Table->bTopDown || (Table->Pan.Equals(SavedPan, .01) && Table->Zoom == SavedZoom)) &&
                  !BuildMarkers.ContainsByPredicate([Mine](const FZBuildMarker& M) { return M.Cell == Mine; }) &&
                  Press(A::Select, Mine) && Selected == Mine;
    }
    break;
    case 33:
        Success = Press(A::Improve) && Game.Tiles[Selected].Level == 2;
        break;
    case 34:
        Success = !HasControl(A::TowerChoice) && Press(A::Cast, 1) && Game.Uses[1] == 1 &&
                  (!Mobile || Press(A::ToggleReport));
        break;
    case 35:
        Success = Press(A::Report, 1) && Report == 1;
        break;
    case 36:
        Success = Press(A::Reset) && Overview;
        break;
    case 37:
        Success = !HasControl(A::TowerChoice) && !HasControl(A::Troop) && !Troops.MaxOffset;
        break;
    case 38:
        Success = Press(A::Center) && Selected == Game.Castle[0];
        break;
    case 39:
        Success = Press(A::Pause) && Paused;
        break;
    case 40:
        Success = Press(A::Pause) && !Paused;
        break;
    case 41:
    {
        // A fresh formation with no combat history, including a mirrored opponent and repeated friendly cards.
        Start();
        Game.Tick = 1;
        Speed = 0;
        ReportOpen = true;
        Game.Cast(0);
        Table->ResetView();
        Configure();
        for (int32 I = 0; I < 13; ++I)
        {
            const int32 Side = I == 3;
            const int32 Card = I == 1 ? Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1007; })
                                      : Game.Deck[Side][Side ? 5 : I % 8];
            const int32 Cell = (Game.Rows / 2 - 1 + I / 5) * Game.Cols + Game.Cols / 2 - 2 + I % 5;
            auto& U = Game.Army.Add_GetRef(FSoldier{Side, Card, Cell, -1, Game.Cards[Card].HP});
            U.Serial = 100 + I;
        }
        Game.IndexArmy();
        Success = Game.Population(0) == 12;
        break;
    }
    case 42:
    case 43:
    {
        const int32 Id = TestStep == 42 ? 3 : 1;
        if (!Table->Units.IsValidIndex(Id))
            break;
        const auto& Unit = Table->Units[Id];
        const auto Point = (Table->ProjectAt((Unit.Head + Unit.Foot) * .5) - Origin) / Ratio;
        Gesture(Point, Point);
        Success = SelectedSoldier == 100 + Id && Selected == INDEX_NONE &&
                  Game.Reports[Game.Army[Id].Side][Game.Army[Id].Card].Damage == 0;
        if (TestStep == 43)
        {
            // Run a real exchange after both picks. The mage and archer hit the same enemy in one tick.
            auto& Mage = Game.Cards[Game.Army[1].Card];
            const float Chance = Mage.Crit;
            Game.Army[1].BlizzardReady = Game.Army[1].Fireball.ReadyAt = Game.Tick + 2; // Exercise the critical basic attack.
            Mage.Crit = 1;
            Game.Step();
            Mage.Crit = Chance;
            Speed = 1;
            Accumulator = .05f;
            Success &= Game.Impacts.ContainsByPredicate([](const FImpact& E) { return E.Critical && E.Target == 103; }) &&
                       Game.Reports[1][Game.Deck[1][5]].Damage > 0;
        }
        break;
    }
    case 44:
        Success = Press(A::LocateSoldier, 101) && Press(A::Tip, 10) && Tip == 10;
        break;
    case 45:
    {
        const auto Center = (UnitDetails.Bounds.Min + UnitDetails.Bounds.Max) * .5;
        const float Zoom = Table->Zoom;
        Pointer = Center;
        Wheel(1);
        Success = HasControl(A::TipLink) && Table->Zoom == Zoom &&
                  UnitDetails.Offset == FMath::Min(UnitDetails.MaxOffset, UnitDetails.Step) &&
                  SelectedSoldier == 101 && Press(A::Report, 1) && Report == 1 && !Tip;
        break;
    }
    case 46:
        Success = Press(A::LocateSoldier, 103) && SelectedSoldier == 103 && UnitDetails.Offset == 0 &&
                  !Tip && Press(A::Report, 0);
        break;
    case 47:
    {
        const auto Center = (Ranks[0].Bounds.Min + Ranks[0].Bounds.Max) * .5;
        Gesture(Center, Center - FVector2D(0, 55));
        Success = FMath::IsNearlyEqual(Ranks[0].Offset, 55.f, .01f) && Ranks[1].Offset == 0 &&
                  SelectedSoldier == 103 && Press(A::Close) && SelectedSoldier == INDEX_NONE;
        break;
    }
    case 48:
        Success = Pane == 0 && !Hits.ContainsByPredicate([](const FZHit& Hit) { return Hit.Action == A::Close; }) &&
                  PressTroop(1) && InspectingCard() && Inspect == Game.Deck[0][1] && SelectedSoldier == 109;
        Activate(A::Soldier, 101);
        Game.Army[1].HP = 0;
        break;
    case 49:
        Success = SelectedSoldier == INDEX_NONE && Game.Population(0) == 11;
        Start();
        break;
    case 50:
    {
        // Fixture supplies one known tower slot. Exercise the actual icon and pointer path next paint.
        Game.Tick = 1;
        Game.Gold[0] = 500;
        int32 Mine = Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 0 && T.Marker == 0; });
        if (Mine < 0)
            break;
        for (auto& T : Game.Tiles)
            if (!T.Side && T.Marker == 1)
                T.Marker = 2;
        Game.Tiles[Mine].Marker = 1;
        BuildCaptureFrame = 0;
        Success = !HasControl(A::TowerChoice) && (Table->bTopDown || Press(A::BuildMode));
        break;
    }
    case 51:
    {
        if (ChoosingSite && Table->BuildBlend < 1)
            return;
        if (TowerCell != INDEX_NONE)
        {
            const int32 Index = TowerCell;
            const int32 Cost = Game.Towers[5]->GetIntegerField(TEXT("price"));
            Game.Gold[0] = Cost - 1;
            if (!Press(A::TowerChoice, 5, Index) || Game.Gold[0] != Cost - 1 ||
                Game.Tiles[Index].Marker != 1 || TowerCell != Index)
                break;
            Game.Gold[0] = Cost;
            Success = Press(A::TowerChoice, 5, Index) && Game.Tiles[Index].Site == ESite::Tower &&
                      Game.Tiles[Index].Tower == 5 && Game.Gold[0] == 0 &&
                      Selected == INDEX_NONE && TowerCell == INDEX_NONE && !ChoosingSite;
            break;
        }
        if (RecordBuild)
        {
            CaptureBuild();
            if (BuildCaptureFrame <= 12)
                return;
        }
        const auto* Hit = Hits.FindByPredicate([&](const FZHit& H)
                                               { return H.Action == A::Build && Game.Tiles[H.Index].Marker == 1; });
        if (!Hit)
            break;
        const auto Point = (Hit->Min + Hit->Max) * .5;
        const int32 Index = Hit->Index;
        const auto Before = Table->Pan;
        const int32 Gold = Game.Gold[0];
        Gesture(Point, Point - FVector2D(66, 0));
        if (Table->Pan == Before || Game.Gold[0] != Gold)
            break;
        Table->Focus(Before);
        if (!Gesture(Point, Point, true) || Game.Gold[0] != Gold)
            break;
        if (Gesture(Point, Point) && TowerCell == Index && Game.Gold[0] == Gold)
        {
            CaptureSite(TEXT("Towers"));
            return;
        }
        break;
    }
    case 52:
    {
        if (RecordBuild)
        {
            CaptureBuild();
            if (BuildCaptureFrame < 42)
                return;
        }
        if (Table->BuildBlend > 0)
            return;
        const bool Show = !RecordBuild && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureBuild"));
        if (Show && Game.Tick < 3)
            return;
        if (Show)
            FScreenshotRequest::RequestScreenshot(true);
        Success = true;
        break;
    }
    case 53:
    {
        Table->ResetView();
        Configure();
        const auto P = Table->ProjectAt(FVector(0, -65, 0));
        const auto Anchor = Table->GroundAt(P);
        ZoomAt(-1, P);
        Configure();
        Success = Table->GroundAt(P).Equals(Anchor, .01) && Table->Zoom == .9f;
        break;
    }
    case 54:
    {
        const auto Before = Table->Pan;
        Gesture(FVector2D(688, 410), FVector2D(800, 453));
        Success = Table->Pan.X < Before.X && (Table->Pan.Y > Before.Y || Table->MaxPan.Y == 0);
        break;
    }
    case 55:
    case 56:
    {
        const auto Target = Table->Pan;
        const float Scale = Table->Zoom;
        const bool WasTopDown = Table->bTopDown;
        const bool StartsTopDown = FParse::Param(FCommandLine::Get(), TEXT("ZClassicView"));
        const auto OriginPx = Table->ProjectAt(FVector(Target.Y, Target.X, 0));
        const auto RatioAtLens = [&]()
        {
            const auto V = FVector2D(0, (Mobile ? 290 : 420) * Ratio);
            const auto Near = Table->GroundAt(OriginPx + V);
            const auto Far = Table->GroundAt(OriginPx - V);
            return Table->ScaleAt({Near.Y, Near.X, 0}) / Table->ScaleAt({Far.Y, Far.X, 0});
        };
        const float Before = RatioAtLens();
        FMinimalViewInfo OldView;
        Table->CalcCamera(0, OldView);
        Success = WasTopDown == (TestStep == 55 ? StartsTopDown : !StartsTopDown) &&
                  Press(A::ViewMode) && WasTopDown != Table->bTopDown && Table->Pan.Equals(Target, .01) &&
                  Table->Zoom == Scale && (WasTopDown ? Before < RatioAtLens() : Before > RatioAtLens());
        FMinimalViewInfo NewView;
        Table->CalcCamera(0, NewView);
        // A wider lens alone must not pass the low-angle camera regression.
        Success &= FMath::IsNearlyEqual(OldView.Rotation.Pitch, WasTopDown ? -42. : -16.5, .01) &&
                   FMath::IsNearlyEqual(NewView.Rotation.Pitch, Table->bTopDown ? -42. : -16.5, .01);
        UE_LOG(LogTemp, Display, TEXT("Camera test top-down=%d pitch %.1f near/far scale %.3f"),
               Table->bTopDown, NewView.Rotation.Pitch, RatioAtLens());
        break;
    }
    case 57:
        // Run both interaction paths even when the preview starts in classic view.
        Success = !Table->bTopDown || Press(A::ViewMode);
        Table->Zoom = .9f;
        Table->Focus({-Table->Span().X * .25, 0});
        Game.Gold[0] = 500;
        CaptureSite(TEXT("Low"));
        break;
    case 58:
        Success = !Table->bTopDown && !HasControl(A::Build) && !HasControl(A::TowerChoice) &&
                  Press(A::BuildMode) && ChoosingSite && SavedZoom == .9f;
        break;
    case 59:
    {
        if (Table->BuildBlend < 1)
            return;
        FMinimalViewInfo Camera;
        Table->CalcCamera(0, Camera);
        Success = FMath::IsNearlyEqual(Camera.Rotation.Pitch, -42., .01) &&
                  HasControl(A::Build) && !HasControl(A::TowerChoice) && !BuildMarkers.IsEmpty() &&
                  !BuildMarkers.ContainsByPredicate([this](const FZBuildMarker& M) { return !HasMarker(M.Cell); });
        CaptureSite(TEXT("Sites"));
        break;
    }
    case 60:
    {
        const auto* Lot = BuildMarkers.FindByPredicate([](const FZBuildMarker& M) { return M.Type != 1; });
        if (!Lot)
            break;
        const int32 Cell = Lot->Cell;
        // Probe the ground outside the central badge. Insufficient funds must leave the camera up.
        const auto P = (Table->ProjectAt(Table->Centers[Cell] + Table->Corner(0) * .65) - Origin) / Ratio;
        Game.Gold[0] = 0;
        const auto Target = HitAt(P);
        Success = Target.Action == A::Build && Target.Index == Cell && Gesture(P, P) &&
                  ChoosingSite && HasMarker(Cell) && Game.Gold[0] == 0;
        Table->Move({60, 0});
        Table->Zoom = .8f;
        Success &= Press(A::BuildMode) && !ChoosingSite;
        break;
    }
    case 61:
        if (Table->BuildBlend > 0)
            return;
        Game.Gold[0] = 500;
        NoticeTime = 0;
        Success = Table->Pan.Equals(SavedPan, .01) && Table->Zoom == .9f && BuildMarkers.IsEmpty() &&
                  Press(A::ViewMode) && Table->bTopDown;
        CaptureSite(TEXT("Direct"));
        break;
    case 62:
    {
        const auto* Lot = BuildMarkers.FindByPredicate([](const FZBuildMarker& M) { return M.Type != 1; });
        if (!Lot || HasControl(A::BuildMode) || HasControl(A::TowerChoice))
            break;
        const int32 Cell = Lot->Cell, Balance = Game.Gold[0] - Lot->Price;
        Success = Press(A::Build, Cell) && !HasMarker(Cell) && Game.Gold[0] == Balance &&
                  Table->bTopDown && !ChoosingSite && Table->BuildBlend == 0;
        break;
    }
    case 63:
        if (BuildMarkers.ContainsByPredicate([this](const FZBuildMarker& M) { return !HasMarker(M.Cell); }))
            break;
        Start();
        Table->bTopDown = false;
        Game.Tick = 1;
        // Leave a single mine. Only its newly revealed neighbours can fund a second click.
        for (auto& Tile : Game.Tiles)
            if (Tile.Side == 0)
                Tile.Marker = INDEX_NONE;
        Game.Tiles[Game.Tiles[Game.Castle[0]].Adjacent[0]].Marker = 0;
        Success = true;
        break;
    case 64:
        Success = Press(A::BuildMode) && ChoosingSite;
        break;
    case 65:
    {
        if (Table->BuildBlend < 1)
            return;
        const int32 Mine = Game.Tiles[Game.Castle[0]].Adjacent[0];
        Game.Gold[0] = 2 * Game.Prices[0];
        Success = BuildMarkers.Num() == 1 && Press(A::Build, Mine) && ChoosingSite &&
                  Game.Gold[0] == Game.Prices[0] && Game.Tiles[Mine].Site == ESite::Mine;
        break;
    }
    case 66:
    {
        const auto* Next = BuildMarkers.FindByPredicate([](const FZBuildMarker& M) { return M.Type == 0; });
        if (!Next || !ChoosingSite)
            break;
        const int32 Mine = Next->Cell;
        Game.Gold[0] = Game.Prices[0];
        Success = Press(A::Build, Mine) && Game.Tiles[Mine].Site == ESite::Mine &&
                  Game.Gold[0] == 0 && !ChoosingSite;
        break;
    }
    case 67:
        // The enemy's matching soldier must not keep a friendly group alive after its last casualty.
        Start();
        Game.Deck[0][2] = Game.Deck[1][2]; // Restore the ghost swapped out in the lobby.
        Game.Deck[0][6] = Decks[0][7]; // Include the legendary angel for the name color capture.
        Speed = 0;
        Game.Tick = 1;
        Success = Game.GMSpawn(1, Game.Castle[1], Game.Deck[0][1], false).IsEmpty();
        for (int32 I : {3, 7, 6, 2, 1})
            Success &= Game.GMSpawn(0, Game.Castle[0] + 2, Game.Deck[0][I], false).IsEmpty();
        break;
    case 68:
        Success = PressTroop(1) && InspectingCard() && SelectedSoldier == Game.Army.Last().Serial &&
                  Game.Cards[Inspect].Id == 2002;
        Game.Army.Last().HP = 0;
        break;
    case 69:
        Success = !PressTroop(1) && SelectedSoldier == INDEX_NONE && !HasControl(A::LocateSoldier) &&
                  Press(A::Tip, 10) && Tip == 10;
        break;
    case 70:
        Success = Press(A::TipLink, 0) && TipPath.Num() == 1 && Game.Cards[Inspect].Traits[0].Links[0].Buff;
        break;
    case 71:
        Success = !Hits.ContainsByPredicate([this](const FZHit& H)
            { return H.Action == A::TipBack && H.Min.X > 0 && H.Max.X >= UnitDetails.Bounds.Min.X; }) &&
                  Gesture({1, 1}, {1, 1}) && TipPath.IsEmpty() && Tip == 10 && InspectingCard();
        break;
    case 72:
        Success = Press(A::Tip, 12) && Tip == 12 && UnitDetails.Offset == 0;
        break;
    case 73:
        Success = Press(A::Tip, 12) && !Tip && PressTroop(3) && Game.Cards[Inspect].Id == 2004;
        break;
    case 74:
        Success = Press(A::Tip, 15) && Tip == 15 && Game.Cards[Inspect].Stars < 4;
        break;
    case 75:
        Success = Press(A::TipLink, 0) && TipPath.Num() == 1 && !Game.Cards[Inspect].StarSkills[3].Links[0].Buff;
        break;
    case 76:
        Success = Gesture({1, 1}, {1, 1}) && TipPath.IsEmpty() && Tip == 15 &&
                  Game.GMSpawn(0, Game.Castle[0], Game.Deck[0][1], false).IsEmpty();
        break;
    case 77:
        Success = PressTroop(1) && !Tip &&
                  Game.GMBuild(0, Game.Tiles[Game.Castle[0]].Adjacent[0], ESite::Camp, Inspect).IsEmpty();
        break;
    case 78:
        Success = SelectedSoldier == Game.Army.Last().Serial && HasControl(A::LocateSoldier) &&
                  HasControl(A::Follow) && Press(A::Tip, 10);
        Game.Army.Last().HP = 0;
        break;
    case 79:
        Success = InspectingCard() && SelectedSoldier == INDEX_NONE && !HasControl(A::LocateSoldier) &&
                  HasControl(A::TipLink) && Press(A::Follow, Game.Tiles[Game.Castle[0]].Adjacent[0]) &&
                  !Tip && !InspectingCard() && Selected != INDEX_NONE;
        break;
    case 80:
        Success = PressTroop(7) && Game.Cards[Inspect].Id == 2010;
        break;
    case 81:
        Success = Press(A::Tip, 10);
        break;
    case 82:
        Success = Press(A::TipLink, 0) && TipPath.Num() == 1;
        break;
    case 83:
        Success = Press(A::TipLink, 1) && TipPath.Num() == 2;
        break;
    case 84:
        Success = Gesture({1, 1}, {1, 1}) && TipPath.Num() == 1 && Tip == 10;
        break;
    case 85:
        Success = Gesture({1, 1}, {1, 1}) && TipPath.IsEmpty();
        break;
    case 86:
        Success = PressTroop(2) && Game.Cards[Inspect].Id == 2003 && !Game.Cards[Inspect].Advanced;
        for (auto& U : Game.Army)
            if (U.Serial == SelectedSoldier)
                U.HP = 0;
        break;
    case 87:
    case 90:
    {
        const auto* Fourth = Hits.FindByPredicate([](const FZHit& H) { return H.Action == A::Tip && H.Index == 15; });
        const auto* Advanced = Hits.FindByPredicate([](const FZHit& H) { return H.Action == A::Tip && H.Index == 11; });
        Success = Fourth && Advanced && Advanced->Min.Y >= Fourth->Max.Y && UnitDetails.MaxOffset == 0 &&
                  Press(A::Tip, 11) && Tip == 11 && HasControl(A::LocateSoldier) == (TestStep == 90);
        break;
    }
    case 88:
        Success = HasControl(A::TipBack) && Press(A::Tip, 11) && !Tip &&
                  Game.GMSpawn(0, Game.Castle[0], Inspect, true).IsEmpty();
        break;
    case 89:
        Success = !PressTroop(2) && PressTroop(2, EUnitForm::Advanced) && InspectingCard() &&
                  SelectedSoldier == Game.Army.Last().Serial && Game.Army.Last().Form == EUnitForm::Advanced;
        break;
    case 91:
        Success = PressTroop(6) && !Tip && Game.Cards[Inspect].Id == 1008 && Game.Cards[Inspect].Rank == 4;
        break;
    case 92:
        Start();
        Speed = 0;
        Game.Tick = 1;
        // Capture the same card as a four-star base group and an advanced group side by side.
        Game.Cards[Game.Deck[0][0]].Stars = 4;
        Success = Game.GMSpawn(0, Game.Castle[0], Game.Deck[0][0], true).IsEmpty();
        for (int32 Id = 0; Id < Game.Cards.Num(); ++Id)
            Success &= Game.GMSpawn(0, Game.Castle[0], Id, false).IsEmpty();
        Success &= Game.GMSpawn(0, Game.Castle[0], Game.Deck[0][0], false).IsEmpty();
        break;
    case 93:
    {
        const auto Center = (Troops.Bounds.Min + Troops.Bounds.Max) * .5;
        const auto Pan = Table->Pan;
        const float Zoom = Table->Zoom;
        Pointer = Center;
        Wheel(1);
        Success = Images.FindRef(TEXT("card_hd/icons/troop_advanced")) &&
                  Troops.MaxOffset == (Game.Cards.Num() + 1) * Troops.Step - (Troops.Bounds.Max.X - Troops.Bounds.Min.X) &&
                  Troops.Offset == Troops.Step && Table->Zoom == Zoom &&
                  Gesture(Center, Center - FVector2D(240, 0)) &&
                  FMath::IsNearlyEqual(Troops.Offset, Troops.Step + 240, .1f) &&
                  Trackpad(Center, {12, 0}) && FMath::IsNearlyEqual(Troops.Offset, Troops.Step + 228, .1f) &&
                  Table->Pan.Equals(Pan, .01) && SelectedSoldier == INDEX_NONE;
        break;
    }
    case 94:
    {
        const auto& B = Troops.Bounds;
        const auto Center = (B.Min + B.Max) * .5;
        Success = HitAt({B.Min.X, Center.Y}).Action == A::Troop &&
                  HitAt({B.Min.X - 1, Center.Y}).Action != A::Troop &&
                  HitAt({B.Max.X, Center.Y}).Action != A::Troop &&
                  Gesture(Center, Center - FVector2D(Troops.MaxOffset, 0)) &&
                  Troops.Offset == Troops.MaxOffset && SelectedSoldier == INDEX_NONE;
        break;
    }
    case 95:
    {
        const auto LastGroup = HitAt(Troops.Bounds.Max - FVector2D(5, 20));
        Success = LastGroup.Action == A::Troop && !Game.Deck[0].Contains(LastGroup.Index) &&
                  Press(A::Troop, LastGroup.Index, LastGroup.InlineLink) && SelectedSoldier != INDEX_NONE &&
                  Inspect == LastGroup.Index;
        for (auto& U : Game.Army)
            if (U.Card != Game.Deck[0][0])
                U.HP = 0;
        break;
    }
    case 96:
        Success = !Troops.MaxOffset && !Troops.Offset && PressTroop(0, EUnitForm::Advanced) &&
                  SelectedSoldier == Game.Army[0].Serial && PressTroop(0) &&
                  SelectedSoldier != Game.Army[0].Serial && SelectedSoldier != INDEX_NONE;
        for (auto& U : Game.Army)
            if (U.Serial == SelectedSoldier)
                U.HP = 0;
        break;
    case 97:
        Success = SelectedSoldier == Game.Army.Last().Serial;
        Game.Army.Last().HP = 0;
        break;
    case 98:
        Success = SelectedSoldier == INDEX_NONE && !PressTroop(0) && PressTroop(0, EUnitForm::Advanced);
        break;
    case 99:
    {
        // Keep income from changing the balance between selecting the mine and confirming.
        Start();
        Table->bTopDown = false;
        Speed = 0;
        Game.Tick = 1;
        const int32 Mine = Game.Castle[0] + 1;
        Game.Tiles[Mine].Marker = 0;
        Success = Game.Build(0, Mine).IsEmpty() && Game.GMBuild(1, Game.Castle[0] - 1, ESite::Mine).IsEmpty();
        Game.Tick += 10;
        Game.Gold[0] = 0;
        break;
    }
    case 100:
        Success = Press(A::BuildMode) && ChoosingSite;
        break;
    case 101:
    case 103:
    {
        if (Table->BuildBlend < 1)
            return;
        if (TestStep == 101)
        {
            const auto Enemy = (Table->ProjectAt(Table->Centers[Game.Castle[0] - 1]) - Origin) / Ratio;
            if (!Gesture(Enemy, Enemy) || Selected != INDEX_NONE)
                break;
        }
        const int32 Mine = Game.Castle[0] + 1;
        const auto P = (Table->ProjectAt(Table->Centers[Mine]) - Origin) / Ratio;
        const int32 Balance = Game.Gold[0];
        Success = !HasControl(A::Improve) && Gesture(P, P) && Selected == Mine && ChoosingSite &&
                  Game.Tiles[Mine].Level == 1 && Game.Gold[0] == Balance && NoticeTime <= 0;
        if (TestStep == 103)
            CaptureSite(TEXT("MineConfirm"));
        break;
    }
    case 102:
        Success = Press(A::Improve) && NoticeTime > 0 && Game.Gold[0] == 0 && Game.Tiles[Game.Castle[0] + 1].Level == 1 &&
                  Press(A::Close) && Selected == INDEX_NONE && ChoosingSite;
        Game.Gold[0] = Game.Mines[1]->GetIntegerField(TEXT("price")) + Game.Prices[0];
        break;
    case 104:
        Success = Press(A::Improve) && ChoosingSite && Game.Gold[0] == Game.Prices[0] &&
                  Game.Tiles[Game.Castle[0] + 1].Level == 2;
        CaptureSite(TEXT("MineUpgraded"));
        break;
    case 105:
        Success = !HasControl(A::Improve) && HasControl(A::Build) && Press(A::BuildMode) &&
                  !ChoosingSite && Selected == INDEX_NONE;
        break;
    case 106:
        if (Table->BuildBlend > 0)
            return;
        Speed = 1;
        Accumulator = BattleTime::Seconds - .001f;
        GMCheckTick = Game.Tick;
        // No troops or report rows yet. All eight slots must come from the active preset.
        Success = !HasControl(A::Troop) && !HasControl(A::Slot) && Press(A::BattleDeck) &&
                  BattlePopup == A::BattleDeck && !Paused;
        break;
    case 107:
    {
        const FString Before = EncodeProfile();
        Success = Game.Tick > GMCheckTick && Game.Deck[0] == Decks[ActivePreset] &&
                  !HasControl(A::Choose) && !HasControl(A::Promote);
        for (int32 I = 0; I < 8; ++I)
            Success &= Press(A::Slot, I) && InspectingCard() && Inspect == Game.Deck[0][I] &&
                       SelectedSoldier == INDEX_NONE && BattlePopup == A::BattleDeck;
        Success &= EncodeProfile() == Before;
        break;
    }
    case 108:
        Success = Gesture({300, 230}, {300, 230}) && BattlePopup == A::None && InspectingCard();
        break;
    case 109:
    {
        Success = !HasControl(A::Slot) && Press(A::BattleDeck) && BattlePopup == A::BattleDeck;
        const int32 Extra = Decks[0].IndexOfByPredicate([this](int32 Id) { return !Game.Deck[0].Contains(Id); });
        Success &= Extra != INDEX_NONE && Game.GMSpawn(0, Game.Castle[0], Decks[0][Extra], false).IsEmpty();
        for (int32 I : {0, 1})
            Success &= Game.GMSpawn(0, Game.Castle[0], Game.Deck[0][I], false).IsEmpty();
        break;
    }
    case 110:
    {
        // The last slot still has no live unit. A reinforcement must not take its place.
        const auto* Cast = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Cast && Hit.Index == 1; });
        if (!Cast)
            break;
        const auto Point = (Cast->Min + Cast->Max) * .5;
        const int32 Uses = Game.Uses[1];
        Success = HasControl(A::Troop) && Press(A::Slot, 7) && Inspect == Decks[ActivePreset][7] &&
                  SelectedSoldier == INDEX_NONE && Gesture(Point, Point) && BattlePopup == A::None &&
                  Game.Uses[1] == Uses;
        break;
    }
    case 111:
    case 113:
        Success = Press(A::BattleDeck) && BattlePopup == A::BattleDeck;
        break;
    case 112:
    case 114:
    {
        const auto* LastCard = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Slot && Hit.Index == 7; });
        if (!LastCard)
            break;
        // Empty header area and the gap immediately before the last card.
        const auto Point = LastCard->Min + (TestStep == 112 ? FVector2D(10, -20) : FVector2D(-4, 40));
        Success = Gesture(Point, Point) && BattlePopup == A::None;
        break;
    }
    default:
        UE_LOG(LogTemp, Display, TEXT("ZGame UI check OK, %d steps"), TestStep);
        TestStep = -1;
        return;
    }
    if (!Success)
    {
        UE_LOG(LogTemp, Error, TEXT("ZGame UI check failed at step %d"), TestStep);
        TestStep = -1;
        return;
    }
    if (Capture && !CheckCards && (TestStep == 106 || TestStep == 109 || TestStep == 110))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BattleDeck-%s-%d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
    if (Capture && !CheckCards && (TestStep == 69 || TestStep == 70 || TestStep == 72 || TestStep == 74 ||
                                   TestStep == 75 || TestStep == 77 || TestStep == 83 || TestStep == 87 ||
                                   TestStep == 90 || TestStep == 91 || TestStep == 92 || TestStep == 94 || TestStep == 96))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitDetail-%s-%02d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
    if (Capture && !CheckCards && (TestStep == 2 || TestStep == 3 || TestStep == 5 || TestStep == 7 || TestStep == 10 ||
                    TestStep == 16 || TestStep == 43 || TestStep == 44 || TestStep == 45 || TestStep == 46 || TestStep == 47))
        FScreenshotRequest::RequestScreenshot(true);
    ++TestStep;
}
#endif
