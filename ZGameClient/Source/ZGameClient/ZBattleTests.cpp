#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "Algo/Count.h"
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
    const int32 Counts[] = {12, 8, 14}, Lengths[] = {1125, 1501, 840};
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
    for (const auto& Default : G.Deck)
        TestTrue(TEXT("Each faction has eight legal cards"), Default.Num() == 8 && G.ValidDeck(Default));
    Deck = {0, 1, 2, 3, 4, 5, 6, 7};
    TestTrue(TEXT("Two legendaries and two epics together"), G.ValidDeck(Deck));
    Deck[0] = 14;
    TestFalse(TEXT("Third legendary"), G.ValidDeck(Deck));
    Deck[0] = 12;
    TestFalse(TEXT("Third epic"), G.ValidDeck(Deck));
    Deck[0] = 0;
    Deck.Add(8);
    TestFalse(TEXT("Ninth card"), G.ValidDeck(Deck));
    Deck.Pop();
    Deck[6] = Deck[0];
    TestFalse(TEXT("Duplicate card"), G.ValidDeck(Deck));
    Deck[6] = INDEX_NONE;
    TestFalse(TEXT("Unknown card"), G.ValidDeck(Deck));
    Deck.Pop();
    TestFalse(TEXT("Empty slot is never a playable card"), G.ValidDeck(Deck));
    TestFalse(TEXT("Three cards with all required ranks"), G.ValidDeck({0, 2, 4}));
    TestTrue(TEXT("Minimum deck with no legend"), G.ValidDeck({0, 1, 2, 4}));
    TestTrue(TEXT("Minimum deck with a legend"), G.ValidDeck({0, 2, 4, 6}));
    TestFalse(TEXT("No rare"), G.ValidDeck({0, 1, 4, 6}));
    TestFalse(TEXT("No epic"), G.ValidDeck({0, 1, 2, 6}));
    for (int32 Size = MinDeckSize; Size <= DeckSize; ++Size)
    {
        Deck = {0, 2, 4, 6, 1, 3, 5, 7};
        Deck.SetNum(Size);
        TestTrue(TEXT("Every size between four and eight is usable"), G.ValidDeck(Deck));
    }

    Deck = {4, 5, 12, 13, 6, 7, 14, 15};
    G.CompleteDeck(Deck);
    TestTrue(TEXT("Preserve legal slots and repair both overflows"),
             G.ValidDeck(Deck) && Deck == TArray<int32>({4, 5, 0, 1, 6, 7, 2, 3}));
    Deck = {0, 2, 4, 5, 12};
    G.CompleteDeck(Deck);
    TestTrue(TEXT("Repairing a third epic keeps the smaller preset size"),
             G.ValidDeck(Deck) && Deck == TArray<int32>({0, 2, 4, 5, 1}));
    Deck = {0, 1, 2, 3, 4, 5, 6, 7, 12, 14};
    TestTrue(TEXT("Previous recordings allow three epics and three legendaries"),
             !G.ValidDeck(Deck) && G.ValidDeck(Deck, EReplayRules::Hand122Building61));
    Deck = {2, 3, 9, 10, 11, 4, 5, 6, 7, 8};
    G.CompleteDeck(Deck);
    TestTrue(TEXT("Keep a required common from the tenth slot before adding a new card"),
             G.ValidDeck(Deck) && Deck == TArray<int32>({2, 3, 9, 10, 11, 4, 5, 8}));
    Deck = {2, 3, 9, 10, 11, 4, 5, 12, 6, 7};
    TestTrue(TEXT("Only old recordings can omit commons"), !G.ValidDeck(Deck) &&
             G.ValidDeck(Deck, EReplayRules::Hand117Building57) && !G.BuildOdds(0, 2).Weights[0]);
    G.CompleteDeck(Deck);
    TestTrue(TEXT("Repair the last redundant slot in an old deck"), G.ValidDeck(Deck) &&
             Deck == TArray<int32>({2, 3, 9, 10, 11, 4, 5, 0}));
    if (!TestTrue(TEXT("Legendaries are optional"), G.ValidDeck(Deck)))
        return false;
    for (int32 Marker = 2; Marker <= 5; ++Marker)
    {
        const auto Odds = G.BuildOdds(0, Marker);
        const auto Enemy = G.BuildOdds(1, Marker);
        TestEqual(TEXT("No legendary draw"), Odds.Weights[3], 0);
        TestEqual(TEXT("Preserve eligible ratio"), Odds.Weights[1] * Enemy.Weights[2], Odds.Weights[2] * Enemy.Weights[1]);
        TestEqual(TEXT("Preserve miss probability"), Odds.Percent(4), Enemy.Percent(4));
        TestEqual(TEXT("Weights sum"), Odds.Weights[0] + Odds.Weights[1] + Odds.Weights[2] + Odds.Weights[4], Odds.Total);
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
        TestEqual(TEXT("Eight neighbours around the starting castle"), B.Tiles[Base].Adjacent.Num(), 8);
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
        TestEqual(TEXT("No capture after the defender dies"), B.Tiles[Cell].Side, 0);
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
            for (int32 Index=0; Index<B.Army.Num(); ++Index)
            {
                const auto& U=B.Army[Index];
                if (U.HP<=0 || U.OnTower()) continue;
                if (!B.FreeFoot(B.FeetXY(U),B.BodyRadius(U),B.Cards[U.Card].Spec(U.Form).Flying,Index))
                {
                    AddError(FString::Printf(TEXT("Map %d tick %d: blocked foot on soldier %d at %d"),I,B.Tick,U.Serial,U.Cell));
                    return false;
                }
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Map %d peak %d tick %d winner %d"), I + 1, Peak, B.Tick, B.Winner);
        TestTrue(TEXT("Auto match"), Peak > 0 && B.Winner != -2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerCombatTest, "ZGame.Landscape.TowerCombat",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerCombatTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    auto Reset = [&](bool Hand)
    {
        G.Start(G.MapFor(false), 47, Hand);
        G.RedAuto = false;
        G.Tick = 0;
    };
    for (bool Hand : {false, true})
        for (const auto& Route : G.TowerRoutes)
        {
            Reset(Hand);
            const auto& Row = G.Towers[Route.Base];
            const int32 A = G.Cols / 2 - 1, B = A + Row->GetIntegerField(TEXT("range"));
            const bool Magic = Row->GetArrayField(TEXT("damageTypes"))[0]->AsNumber() == 102;
            const float Power = Row->GetNumberField(TEXT("atk")) * (Magic ? .5f : 1.f);
            if (!G.GMBuild(0, A, ESite::Tower, Route.Base).IsEmpty() ||
                !G.GMBuild(1, B, ESite::Tower, Route.Base).IsEmpty()) return false;
            auto& Blue = G.Tiles[A];
            auto& Red = G.Tiles[B];
            G.Step();
            TestTrue(TEXT("Both towers fire at maximum range without soldiers"), G.Impacts.Num() == 2 &&
                Blue.HP == Blue.MaxHP - Power && Red.HP == Red.MaxHP - Power &&
                G.Impacts[0].From == A && G.Impacts[0].To == B && G.Impacts[0].Target == INDEX_NONE &&
                G.Impacts[1].From == B && G.Impacts[1].To == A);
            G.Step();
            TestTrue(TEXT("One shot per cooldown"), G.Impacts.Num() == 2 && Blue.Cooldown > 0 && Red.Cooldown > 0);
            Blue.Cooldown = Red.Cooldown = 0;
            Blue.HP = Red.HP = 1;
            G.Step();
            TestTrue(TEXT("Simultaneous lethal hits free both slots without moving the border"),
                Blue.Ruin && Red.Ruin && Blue.Side == 0 && Red.Side == 1 &&
                Blue.Site == ESite::Empty && Red.Site == ESite::Empty && G.Impacts.Last().Amount == 1 &&
                !G.TowerStatus(0, Route.Kind).KindCount && !G.TowerStatus(1, Route.Kind).KindCount);
        }

    Reset(true);
    const auto& Ring = G.Tiles[G.Castle[1]].Adjacent;
    const int32 Arrow = G.TowerRoot(1), Cannon = G.TowerRoot(2);
    if (!G.GMBuild(0, Ring[0], ESite::Tower, Arrow).IsEmpty() ||
        !G.GMBuild(0, Ring[1], ESite::Tower, Cannon).IsEmpty() ||
        !G.GMBuild(1, Ring[2], ESite::Mine).IsEmpty() ||
        !G.GMBuild(1, Ring[3], ESite::Camp, G.Deck[1][0]).IsEmpty() ||
        !G.GMBuild(1, G.Tiles[G.Castle[0]].Adjacent[0], ESite::Tower, Arrow).IsEmpty()) return false;
    G.Step();
    TestTrue(TEXT("No fire at friendly or distant towers, other buildings, or from castles at towers"),
             G.Impacts.IsEmpty() && G.Tiles[Ring[0]].Cooldown <= 0);

    Reset(true);
    const int32 At = G.Cols / 2 - 1, Target = At + 2;
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (!G.GMBuild(0, At, ESite::Tower, Arrow).IsEmpty() ||
        !G.GMBuild(1, Target, ESite::Tower, Cannon).IsEmpty() ||
        !G.GMSpawn(1, At - 2, Guard, false).IsEmpty()) return false;
    G.Tiles[Target].Cooldown = G.Army[0].Cooldown = 10;
    G.Step();
    TestTrue(TEXT("An equally close soldier takes the single shot"), G.Impacts.Num() == 1 &&
        G.Impacts[0].Target == G.Army[0].Serial && G.Tiles[Target].HP == G.Tiles[Target].MaxHP);
    G.Tiles[At].Cooldown = 0;
    G.Army[0].ShieldUntil = 10;
    G.Step();
    TestTrue(TEXT("An invincible soldier does not block a tower target"),
             G.Impacts.Num() == 2 && G.Impacts.Last().To == Target);

    Reset(true);
    if (!G.GMBuild(0, At, ESite::Tower, Cannon).IsEmpty() ||
        !G.GMBuild(1, Target, ESite::Tower, Arrow).IsEmpty() ||
        !G.GMBuild(1, Target + 1, ESite::Tower, Cannon).IsEmpty() ||
        !G.GMBuild(0, Target - 1, ESite::Tower, Arrow).IsEmpty()) return false;
    for (int32 Cell : {Target - 1, Target, Target + 1}) G.Tiles[Cell].Cooldown = 10;
    G.Step();
    const float Blast = G.Towers[Cannon]->GetNumberField(TEXT("atk"));
    TestTrue(TEXT("A basic cannon splashes its target hex only"),
        G.Impacts.Num() == 1 && G.Tiles[Target].HP == G.Tiles[Target].MaxHP - Blast &&
        G.Tiles[Target + 1].HP == G.Tiles[Target + 1].MaxHP &&
        G.Tiles[Target - 1].HP == G.Tiles[Target - 1].MaxHP);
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
                TestTrue(TEXT("Nearest clear spawn with a unique foot and no overlapping bodies"),
                         G.Distance(U.Cell,Cell)<=1 && U.Side == Side && U.Home == INDEX_NONE &&
                         U.Serial == G.Army.Num()-1 && G.FreeFoot(U.Feet,G.BodyRadius(U),false,G.Army.Num()-1));
            }
        TestTrue(TEXT("Contest preserves the starting half"), G.GMUsed && G.Tiles[Cell].Side == 0);
        TestTrue(TEXT("Air and ground use independent collision layers"), G.GMSpawn(0, Cell, Air, false).IsEmpty() &&
                 G.Army.Last().Cell == Cell && G.Army.Last().Feet == G.CenterXY(Cell));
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
                // Reserve ring[3] for the mine, including maps with fewer than six neighbours.
                while (N < G.Tiles.Num() && (N == Ring[3] || G.Tiles[N].Terrain || G.Tiles[N].Site != ESite::Empty))
                    ++N;
                if (!G.Tiles.IsValidIndex(N)) return false;
                const int32 Site = N++;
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
                 G.Army[1].Form == EUnitForm::Advanced && G.Army[1].HP == C.AdvancedSpec.MaxHP(4));
        G.Cards[Ground].Cap = 2;
        Camp.Timer = C.AdvancedSpec.Spawn;
        G.Step();
        TestFixedEqual(*this, TEXT("Full camp clears saved progress"), Camp.Timer, 0.f);
        G.Step();
        TestFixedEqual(*this, TEXT("Full camp stays idle"), Camp.Timer, 0.f);
        G.Army[0].HP = 0;
        G.Step();
        TestFixedEqual(*this, TEXT("Casualty starts a fresh cooldown"), Camp.Timer, BattleTime::Seconds);
        TestEqual(TEXT("No instant replacement"), G.Population(0), 1);
        Camp.Timer = C.AdvancedSpec.Spawn - BattleTime::Seconds;
        G.Step();
        TestEqual(TEXT("Replacement after cooldown"), G.Population(0), 2);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGMTowersTest, "ZGame.Landscape.GMTowers",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGMTowersTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    for (bool Hand : {false, true})
        for (int32 I = 0; I < G.Towers.Num(); ++I)
        {
            G.Start(Map, 23, Hand);
            const int32 Side = I % 2, Cell = G.Tiles[G.Castle[Side]].Adjacent[0];
            const auto& Row = G.Towers[I];
            const auto& T = G.Tiles[Cell];
            const auto& Stats = G.TowerStats[I];
            if (Hand)
            {
                G.Tick = 31 * BattleTime::Hz;
                for (int32& Credits : G.Hands[Side].TowerCredits) Credits = I % 3;
            }
            const int32 Gold = G.Gold[Side], Count = G.Hands[Side].Count(), Start = FMath::Max(0, G.Tick);
            if (!TestTrue(TEXT("GM places the selected form"), G.GMBuild(Side, Cell, ESite::Tower, I).IsEmpty() &&
                G.GMUsed && T.Site == ESite::Tower && T.Side == Side && T.Tower == I && !T.Garrisoned() &&
                T.Level == Row->GetIntegerField(TEXT("level")) && T.HP == T.MaxHP && T.HP == Row->GetNumberField(TEXT("hp"))))
                return false;
            TestTrue(TEXT("GM uses no gold, cards, credits or regular tower slots"),
                     G.Gold[Side] == Gold && G.Hands[Side].Count() == Count && !G.TowerStatus(Side).TotalCount);
            for (int32 Credits : G.Hands[Side].TowerCredits)
                TestEqual(TEXT("GM leaves every kind's balance intact"), Credits, Hand ? I % 3 : 0);
            TestTrue(TEXT("Visible immediately, cooldowns count from placement or battle start"),
                     T.TowerState.GMPlaced && T.TowerState.ReadyAt[0] == Start + Stats.Skills[0].Cooldown &&
                     T.TowerState.ReadyAt[1] == Start + Stats.Skills[1].Cooldown);
            if (const auto* Charge = Stats.Skill(3023))
            {
                TestTrue(TEXT("Laser begins with a full charge interval"),
                         G.LaserPhase(Cell) == ETowerPhase::Charging && G.LaserRemaining(Cell) == Charge->Ticks(0));
                G.Tick = Start + Charge->Ticks(0);
                TestTrue(TEXT("Laser fires on schedule"), G.LaserPhase(Cell) == ETowerPhase::Firing);
            }
        }

    G.Start(Map, 23);
    G.Tick = 100;
    G.Gold[0] = 10000;
    const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
    auto& Site = G.Tiles[At];
    Site.Marker = 1;
    const auto& Route = G.TowerRoutes[0];
    TestTrue(TEXT("Regular construction still requires level one"), !G.Build(0, At, Route.Third).IsEmpty());
    if (!G.GMBuild(0, At, ESite::Tower, Route.Third).IsEmpty()) return false;
    TestEqual(TEXT("Free GM placement cannot generate gold"), G.TowerRefund(0, At), 0);
    ++G.Tick;
    TestTrue(TEXT("Placed level three can upgrade once, retaining the original cooldown start"),
             G.Upgrade(0, At, 1).IsEmpty() && Site.Tower == Route.Branches[0] && Site.Level == 4 &&
             Site.TowerState.ReadyAt[1] == 100 + G.TowerStats[Site.Tower].Skills[1].Cooldown &&
             !G.Upgrade(0, At, 2).IsEmpty());
    TestEqual(TEXT("Only the paid branch contributes to resale"), G.TowerRefund(0, At), (10000 - G.Gold[0]) * 7 / 10);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGMSpawnDeckTest, "ZGame.Landscape.GMSpawnDeck",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGMSpawnDeckTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    G.Deck[0][0] = G.Deck[1][0];
    const auto Roster = G.Deck[0], Enemy = G.Deck[1];
    G.Cards[Roster[0]].Stars = 4;
    G.Cards[Roster[0]].Advanced = true;
    G.Cards[Roster[1]].Stars = 1;
    G.Cards[Roster[1]].Advanced = false;
    for (int32 Map = 0; Map < G.Maps.Num(); ++Map)
        for (bool Hand : {true, false})
        {
            G.Start(Map, 42, Hand);
            const int32 Tick = G.Tick;
            const FBattleHand Before[] = {G.Hands[0], G.Hands[1]};
            G.Gold[0] = G.Gold[1] = 0;
            if (!TestTrue(TEXT("One complete wave during countdown"), G.GMSpawnDeck().IsEmpty() &&
                          G.GMUsed && G.Tick == Tick && G.Army.Num() == 2 * Roster.Num()))
                return false;
            for (int32 Side : {0, 1})
            {
                const auto& H = G.Hands[Side];
                TestTrue(TEXT("No price, card consumption or redraw"), !G.Gold[Side] &&
                         H.Count() == Before[Side].Count() && H.NextToken == Before[Side].NextToken &&
                         H.Random.GetCurrentSeed() == Before[Side].Random.GetCurrentSeed());
                for (int32 Id : Roster)
                {
                    const auto& C = G.Cards[Id];
                    const auto* U = G.Army.FindByPredicate([=](const FSoldier& S) { return S.Side == Side && S.Card == Id; });
                    TestTrue(TEXT("Each side copies the player's stars and form on friendly land"),
                             U && U->Stars(C) == C.Stars && U->Form == C.LobbyForm() && U->HP == G.MaxHP(*U) &&
                             U->Home == INDEX_NONE && G.Tiles[U->Cell].Side == Side && !G.Tiles[U->Cell].Terrain &&
                             G.Tiles[U->Cell].Site == ESite::Empty && G.Tiles[U->Cell].Count[Side] == 1 &&
                             G.Distance(U->Cell, G.Castle[1 - Side]) < G.Distance(G.Castle[0], G.Castle[1]));
                }
            }
            G.Tick = 10;
            TestTrue(TEXT("Repeat adds a wave without replacing either deck"), G.GMSpawnDeck().IsEmpty() &&
                     G.Tick == 10 && G.Army.Num() == 4 * Roster.Num() && G.Deck[0] == Roster && G.Deck[1] == Enemy);
            G.Winner = 1;
            TestFalse(TEXT("Cannot deploy after the match"), G.GMSpawnDeck().IsEmpty());
        }

    // Archived reservation/capacity check. Current waves use free feet.
    G.Start(G.MapFor(false), 42, true, EReplayRules::Hand131Building68);
    const auto& Ring = G.Tiles[G.Castle[1]].Adjacent;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        if (G.Tiles[I].Side == 1 && G.Tiles[I].Site == ESite::Empty && I != Ring[0] && I != Ring[1])
            G.Tiles[I].Site = ESite::Mine;
    for (int32 I = 0; I < 2 * FTile::CapacityPerTeam - Roster.Num(); ++I)
        G.Army.Add(FSoldier{1, Enemy[0], Ring[0], INDEX_NONE, 1.f});
    G.Army.Add(FSoldier{1, Enemy[0], G.Castle[1], INDEX_NONE, 1.f});
    G.Army.Last().Next = Ring[1];
    G.IndexArmy();
    const uint32 Before = G.StateHash();
    TestTrue(TEXT("One missing red slot rejects both waves without changing the match"),
             !G.GMSpawnDeck().IsEmpty() && !G.GMUsed && G.StateHash() == Before);
    G.Army.Last().Next = INDEX_NONE;
    TestTrue(TEXT("Clearing the reservation leaves exactly one wave of slots"), G.GMSpawnDeck().IsEmpty() &&
             G.Tiles[Ring[0]].Count[1] == 5 && G.Tiles[Ring[1]].Count[1] == 5);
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
#include "ZRiderExit.h"
#include "ZCampDoors.h"
#include "ZGraveExit.h"
#include "ZCryptLight.h"
#include "ZGraveyardLight.h"
#include "ZGrimoireLight.h"
#include "ZManorLight.h"
#include "ZNighthallLight.h"
#include "ZPagodaLight.h"
#include "ZArbiterLight.h"
#include "ZOssuaryMist.h"
#include "ZCaptainLight.h"
#include "ZRoostLight.h"
#include "ZFoundryLight.h"
#include "ZObservatoryLight.h"
#include "ZSanctumLight.h"
#include "ZCourtyard.h"
#include "ZLandscapeUI.h"
#include "ZTable.h"
#include "ZPlagueVisual.h"
#include "ZJudgmentBalance.h"
#include "Camera/CameraTypes.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Input/HittestGrid.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZJudgmentBalanceTest, "ZGame.Landscape.JudgmentBalance",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZJudgmentBalanceTest::RunTest(const FString&)
{
    using namespace ZGame;
    const FAtlasRect Sheet{0, {0, 0}, {896, 1168}, {1, 1}};
    FVector Corners[6];
    for (int32 K = 0; K < 6; ++K) Corners[K] = GetDefault<AZTable>()->Corner(K);
    for (float Angle : {-.26f, 0.f, .26f})
    {
        const FJudgmentBalance Balance(Sheet, FVector::ZeroVector, 1008, Angle, .7f, 0.f);
        const auto& Beam = Balance.Parts[0];
        const auto& Left = Balance.Parts[1];
        const auto& Right = Balance.Parts[2];
        TestTrue(TEXT("Pans remain level at opposite ends of the rotating beam"),
            Balance.Parts.Num() == 3 && Left.X.X == 0 && Right.X.X == 0 &&
            (Right.Center - Left.Center).GetSafeNormal().Equals(Beam.X.GetSafeNormal(), .0001));
        for (const auto& Part : Balance.Parts)
        {
            // At a map edge the part must end at the last included cell, with no atlas bleed.
            FSurface Cut;
            Part.Draw(Cut, Part.Center, Corners);
            if (Cut.Indices.IsEmpty()) return false;
            for (int32 I = 0; I < Cut.P.Num(); ++I)
            {
                const auto Offset = Cut.P[I] - Part.Center;
                const auto UV = (Cut.UV[I] - Part.Art.Pixel) / Part.Art.Size;
                if (FMath::Abs(Offset.Y) > 56.001 || FMath::Abs(Offset.X) + FMath::Abs(Offset.Y) * 98 / 168 > 65.334 ||
                    UV.X < -.0001 || UV.Y < -.0001 || UV.X > 1.0001 || UV.Y > 1.0001)
                    return false;
            }
        }
    }
    const FJudgmentBalance Flash(Sheet, FVector::ZeroVector, 1008, 0.f, .7f, 1.f);
    return TestEqual(TEXT("One flare per gem after exchange"), Flash.Parts.Num(), 5);
}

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

    T.Site = ESite::Camp;
    T.CampRule = 0;
    TestTrue(TEXT("Live temporary camp stays intact"), View.CollapseAge(T, 5) < 0);
    View.CanvasRatio = 1;
    T = FTile{};
    T.CampExpired = true;
    TestEqual(TEXT("Expiry without a ruin starts the blast"), View.CollapseAge(T, 6), 0.f);
    TestEqual(TEXT("Empty cell keeps the same blast"), View.CollapseAge(T, 6.25), .25f);
    TestTrue(TEXT("Expired camp never explodes twice"), View.CollapseAge(T, 7.2) < 0 && View.CollapseAge(T, 8) < 0);

    T = FTile{};
    T.Site = ESite::Camp;
    T.CampRule = 0;
    T.HP = 100;
    TestTrue(TEXT("New temporary camp"), View.CollapseAge(T, 9) < 0);
    View.CanvasRatio = 1;
    T = FTile{};
    TestTrue(TEXT("Moving a camp leaves the previous cell quiet"), View.CollapseAge(T, 10) < 0);

    T.Site = ESite::Mine;
    T.HP = 100;
    View.UpgradeAge(T, 11, 11);
    View.FacadeSite = T.Site;
    View.CanvasRatio = 1;
    T = FTile{};
    T.Ruin = true;
    View.Update(0, 12);
    View.UpgradeAge(T, 12, 12);
    TestEqual(TEXT("A captured mine collapses after cleanup"), View.CollapseAge(T, 12), 0.f);
    TestEqual(TEXT("The falling mine keeps its original width"), AbbeyRestFraction(View.FacadeSite), .81f);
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
    Game.Army[0].LeavingCamp = true;
    TestEqual(TEXT("The camp stays opaque during its own departure"), Opacity(), 1.f);
    Game.Army[0].LeavingCamp = false;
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
    Art.Add(AbbeyCamp(2011, 2), ESite::Camp);
    Art.Add(AbbeyCamp(2012, 2), ESite::Camp);
    Art.Add(GuardTowerArt, ESite::Tower);
    for (const auto& Card : Game.Cards)
    {
        Art.Add(AbbeyCamp(Card.Id), ESite::Camp);
        Art.Add(AbbeyCamp(Card.Id, 2), ESite::Camp);
    }
    TSet<FString> TowerPaths;
    for (const auto& Tower : Game.Towers)
    {
        const auto Path = AbbeyTower(Tower);
        if (Tower->GetIntegerField(TEXT("kind")) <= 6)
        {
            TestFalse(TEXT("Tower levels and branches have distinct sprites"), TowerPaths.Contains(Path));
            TowerPaths.Add(Path);
        }
        Art.Add(Path, ESite::Tower);
    }
    TestTrue(TEXT("All launch routes include the black hole tower"), TowerPaths.Num() >= 31 && TowerPaths.Contains(AbbeyAsset(TEXT("tower_642"))) &&
             TowerPaths.Contains(AbbeyAsset(TEXT("tower_343"))));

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
            const bool Portal = Entry.Key.StartsWith(AbbeyAsset(TEXT("tower_6")));
            const auto Blue = AbbeyLayout(Tile, Step, Fraction, 1.f, Portal);
            Tile.Side = 1;
            const auto Red = AbbeyLayout(Tile, Step, Fraction, 1.f, Portal);
            const float Target = Step * (Tile.Site == ESite::Castle ? .94f : Tile.Site == ESite::Mine ? .81f :
                                         Tile.Site == ESite::Tower && !Portal ? .72f : .90f);
            TestTrue(Entry.Key + TEXT(" same centred footprint on both sides"),
                     FMath::IsNearlyEqual(Blue.Width, Target, .001f) && Blue.Width == Red.Width &&
                     Blue.Canvas == Red.Canvas && Blue.Canvas * Fraction <= Target + .001f);
            if (Fraction >= .72f)
                TestTrue(Entry.Key + TEXT(" body fills target width"),
                         FMath::IsNearlyEqual(Blue.Canvas * Fraction, Target, .001f));
            TestTrue(Entry.Key + TEXT(" caps narrow tower height"), Blue.Canvas <= Step * 1.25f);
            if (Tile.Site == ESite::Tower && !Portal)
                TestTrue(Entry.Key + TEXT(" compact tower at rest"), Blue.Canvas <= Step + .001f);
            const auto Peak = AbbeyLayout(Tile, Step, Fraction, 1.12f * FBuildingImpact::Sample(.078f).Pulse, Portal);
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
        TestTrue(TEXT("Hidden monastery emits no light"), Sample(2.f, false, 0.f).P.IsEmpty());
        TestTrue(TEXT("Paused light holds its position and intensity"), Blue.P == Paused.P && Blue.Colors == Paused.Colors);
        TestTrue(TEXT("Healing mark breathes on both levels"), Blue.Colors != Sample(2.8f).Colors);
        if (!TestEqual(TEXT("Matching light geometry"), Blue.P.Num(), Red.P.Num()))
            return false;
        for (int32 I = 0; I < Blue.P.Num(); ++I)
            if (!Blue.P[I].Equals(Red.P[I] * FVector(1, -1, 1)))
            {
                AddError(FString::Printf(TEXT("Sanctum mirror mismatch at vertex %d"), I));
                return false;
            }
        bool RidgeLight = false, BookLight = false, BellLight = false;
        for (int32 Frame = 0; Frame < 96; ++Frame)
            for (const FVector& P : Sample(Frame / 30.f).P)
            {
                if (FMath::Abs(P.Y) > 122 || P.Z > (Advanced ? -50 : -54) || P.Z < -248)
                {
                    AddError(FString::Printf(TEXT("Sanctum level %d frame %d outside footprint at (%.2f, %.2f)"),
                                             Advanced ? 2 : 1, Frame, P.Y + 128., -P.Z));
                    return false;
                }
                RidgeLight |= FMath::Abs(P.Y) < 16 && P.Z > -115;
                BookLight |= FMath::Abs(P.Y + 2) < 4 && FMath::Abs(P.Z + 156) < 4;
                BellLight |= P.Y < -65 && P.Z > -135;
            }
        TestTrue(TEXT("Both levels light the book and bronze bell"), BookLight && BellLight);
        TestEqual(TEXT("The roof emerald belongs to the priest camp"), RidgeLight, Advanced);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRiderExitTest, "ZGame.Landscape.RiderExit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRiderExitTest::RunTest(const FString&)
{
    using namespace ZGame;
    const FVector Up = FVector::UpVector, Head(0, 0, 248);
    const FAtlasRect Plate{0, {0, 0}, {256, 256}, {1. / 256, 1. / 256}};
    TestFalse(TEXT("Foot soldiers keep their normal arrival"), FRiderExit::Mounted(1001));
    TestTrue(TEXT("Wave starts at the first hoof contact"), FRiderExit::WaveAge(199) == INDEX_NONE &&
             FRiderExit::WaveAge(200) == 0 && FRiderExit::WaveAge(540) == FMarchPose::SpawnDurationMs);
    for (int32 Card : {1006, 2007})
    for (bool Advanced : {false, true})
    {
        const auto Blue = FRiderExit::At(Head, Up, 256, false, Card);
        const auto Red = FRiderExit::At(Head, Up, 256, true, Card);
        const FVector Goal(58, 110, 4), Mirror(1, -1, 1);
        const auto End = FRiderExit::EndMs;
        TestTrue(TEXT("The recruit starts inside the gate"), Blue.Foot(Up, Goal, 0.f, 0).Equals(Blue.Sill + Up * 16));
        TestTrue(TEXT("Wave and hooves agree"), Blue.Foot(Up, Goal, 0.f, FRiderExit::ContactMs).Equals(Blue.Contact()));
        TestTrue(TEXT("Rider progress comes from the first edge even after the gate closes"),
                 Blue.Foot(Up, Goal, .25f, 370).Equals(FMath::Lerp(Blue.Contact(), Goal, .25f)) &&
                 Blue.Foot(Up, Goal, .25f, End + 400).Equals(Blue.Foot(Up, Goal, .25f, 370)));
        TestTrue(TEXT("Rider grows out of the arch"), Blue.Scale(1.18f, 70) < Blue.Scale(1.18f, 200) &&
                 Blue.Scale(1.18f, 200) < Blue.Scale(1.18f, 355));
        TestTrue(TEXT("No residual displacement or scale"), Blue.Foot(Up, Goal, 1.f, End).Equals(Goal) &&
                 FMath::IsNearlyEqual(Blue.Scale(1.18f, End), 1.18f));
        for (int32 Ms = 0; Ms <= End; Ms += 15)
        {
            const auto P = Blue.Foot(Up, Goal, float(Ms) / End, Ms);
            TestTrue(TEXT("Mirror from the doorway to the moving slot"), (P * Mirror).Equals(Red.Foot(Up, Goal * Mirror, float(Ms) / End, Ms)));
            FSurface Art, Ink;
            DrawRiderGate(Art, Ink, Plate, Blue, Up, FVector::ForwardVector, false, Advanced, Ms, FLinearColor::White);
            TestEqual(TEXT("Doors close at both ends of the cue"), Art.P.IsEmpty(), Ms == 0 || Ms == End);
            TestFalse(TEXT("Door pixels stay in their own plate"), Art.UV.ContainsByPredicate(
                [](FVector2D UV) { return UV.X < 0 || UV.Y < 0 || UV.X > 1 || UV.Y > 1; }));
        }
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
                    {
                        AddError(FString::Printf(TEXT("Cavalry glint mismatch at %dms, level %d, mobile %d, (%.2f, %.2f)"),
                                                 Ms, Royal ? 2 : 1, Mobile, P.Y + 128., -P.Z));
                        return false;
                    }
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGrimoireLightTest, "ZGame.Landscape.GrimoireLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGrimoireLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    TestTrue(TEXT("Green and violet arrival rings"), GrimoireTint(false).G > .9f && GrimoireTint(true).B > .9f);
    for (bool Advanced : {false, true})
    for (bool Mobile : {false, true})
    {
        const auto Sample = [=](float Time, int32 Age = INDEX_NONE, bool Red = false, float Alpha = 1.f)
        {
            FSurface S;
            DrawGrimoireLight(S, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced, 136, Time, Alpha, Age, Mobile);
            return S;
        };
        const auto Idle = Sample(2), End = Sample(2, FMarchPose::SpawnDurationMs), Next = Sample(2.5f);
        TestTrue(TEXT("Book embers move and eyes pulse"), Idle.P != Next.P && Idle.Colors != Next.Colors);
        TestTrue(TEXT("Arrival ends exactly at idle"), Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("Hidden camp suppresses all lights"), Sample(2, 240, false, 0).P.IsEmpty());
        const auto Burst = Sample(2, 240), Paused = Sample(2, 240), Red = Sample(2, 240, true);
        TestTrue(TEXT("A spawn adds the portal"), Burst.P.Num() > Idle.P.Num());
        TestTrue(TEXT("Paused portal is stable"), Burst.P == Paused.P && Burst.Colors == Paused.Colors);
        bool Mirrored = Red.P.Num() == Burst.P.Num() && Red.Colors == Burst.Colors;
        for (int32 I = 0; Mirrored && I < Burst.P.Num(); ++I)
            Mirrored = Red.P[I].Equals(FVector(0, -Burst.P[I].Y, Burst.P[I].Z));
        TestTrue(TEXT("Red camp mirrors the book, skull and gate"), Mirrored);
        for (int32 Step = 0; Step <= 80; ++Step)
        {
            const auto S = Sample(Step * .05f, Step * FMarchPose::SpawnDurationMs / 80);
            if (S.P.ContainsByPredicate([](FVector P) { return P.ContainsNaN() || FMath::Abs(P.Y) > 116 || P.Z > 0 || P.Z < -248; }) ||
                S.Indices.ContainsByPredicate([&](int32 I) { return !S.P.IsValidIndex(I); }))
            {
                AddError(TEXT("Invalid grimoire geometry or light outside its tile"));
                return false;
            }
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZNighthallLightTest, "ZGame.Landscape.NighthallLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZNighthallLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    TestTrue(TEXT("Soul fire changes from cyan to violet"), NighthallTint(false).G > .8f && NighthallTint(true).R > .5f);
    for (bool Advanced : {false, true})
    for (bool Mobile : {false, true})
    {
        const auto Sample = [=](float Time, int32 Age = INDEX_NONE, bool Red = false, float Alpha = 1.f, int32 Cell = 136)
        {
            FSurface S;
            DrawNighthallLight(S, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced, Cell, Time, Alpha, Age, Mobile);
            return S;
        };
        const auto Idle = Sample(2), Loop = Sample(6), End = Sample(2, FMarchPose::SpawnDurationMs);
        TestTrue(TEXT("Four-second flame cycle"), !Idle.P.IsEmpty() && Idle.P == Loop.P && Idle.Colors == Loop.Colors);
        TestTrue(TEXT("Glint belongs to the commander's crown"), Idle.P.ContainsByPredicate(
            [](FVector P) { return P.Z > -65; }) == Advanced);
        TestTrue(TEXT("Adjacent fires are staggered"), Idle.P != Sample(2, INDEX_NONE, false, 1, 137).P);
        TestTrue(TEXT("No residual spawn light"), Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("Hidden castle is dark"), Sample(2, 180, false, 0).P.IsEmpty());
        const auto Burst = Sample(2, 180), Held = Sample(2, 180), Red = Sample(2, 180, true);
        TestTrue(TEXT("Only a live arrival draws converging trails"), Burst.P.Num() > Idle.P.Num());
        const auto Sweep = Sample(2, 340);
        TestTrue(TEXT("The burst reaches both flanking towers"),
                 Sweep.P.ContainsByPredicate([](FVector P) { return P.Y > 76; }) &&
                 Sweep.P.ContainsByPredicate([](FVector P) { return P.Y < -76; }));
        const auto Impact = [=](int32 Age)
        {
            FSurface S;
            DrawNighthallImpact(S, FVector::ZeroVector, FVector::UpVector, 1.12f, NighthallTint(Advanced), Age, Mobile);
            return S;
        };
        const auto Wave = Impact(180);
        TestTrue(TEXT("No impact without a live arrival"),
                 Impact(INDEX_NONE).P.IsEmpty() && Impact(FMarchPose::SpawnDurationMs).P.IsEmpty());
        TestTrue(TEXT("Shock front expands from first contact"),
                 !Wave.P.IsEmpty() && Wave.P[0].Y > Impact(40).P[0].Y && Wave.P[0].Y < Impact(320).P[0].Y);
        TestTrue(TEXT("The hoof shock wave pauses with the rider"), Wave.P == Impact(180).P);
        TestTrue(TEXT("Pausing holds the trails"), Burst.P == Held.P && Burst.Colors == Held.Colors);
        if (!TestTrue(TEXT("Mirror preserves brightness"), Burst.P.Num() == Red.P.Num() && Burst.Colors == Red.Colors))
            return false;
        for (int32 I = 0; I < Burst.P.Num(); ++I)
            if (!Red.P[I].Equals(Burst.P[I] * FVector(1, -1, 1)))
            {
                AddError(TEXT("Nighthall lights do not follow the mirrored facade"));
                return false;
            }
        for (int32 I = 0; I <= 120; ++I)
        {
            const auto S = Sample(I / 30.f, I * FMarchPose::SpawnDurationMs / 120);
            const auto Ground = Impact(I * FMarchPose::SpawnDurationMs / 120);
            if (Ground.P.ContainsByPredicate([](FVector P)
                { return P.ContainsNaN() || P.SizeSquared2D() > 56 * 56 || P.Z < 0 || P.Z > 38; }))
            {
                AddError(TEXT("Nighthall shock wave exceeds the hoof contact area"));
                return false;
            }
            if (S.P.ContainsByPredicate([](FVector P) { return P.ContainsNaN() || FMath::Abs(P.Y) > 122 || P.Z > 0 || P.Z < -248; }))
            {
                AddError(TEXT("Nighthall lights exceed the registered facade"));
                return false;
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPagodaLightTest, "ZGame.Landscape.PagodaLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPagodaLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    TestTrue(TEXT("Oni altar has two distinct forms"), AbbeyCamp(2010) == AbbeyAsset(TEXT("pagoda")) &&
             AbbeyCamp(2010, 2) == AbbeyAsset(TEXT("pagoda_lv2")));
    const auto Early = FPagodaSummon::Sample(100), Lift = FPagodaSummon::Sample(300);
    const auto Exit = FPagodaSummon::Sample(600), EndPose = FPagodaSummon::Sample(FPagodaSummon::DurationMs);
    TestTrue(TEXT("Water breaks before the soldier surfaces"), Early.Beam > 0 && Early.Rise == 0 &&
        Lift.Beam > .7f && Lift.Rise > 0 && Lift.Rise < 1 && Lift.Descent == 0);
    TestTrue(TEXT("The beam clears as the soldier leaves"), Exit.Rise == 1 && Exit.Descent > 0 && Exit.Descent < 1 &&
        Exit.Beam < Lift.Beam && EndPose.Descent == 1 && EndPose.Beam == 0);
    for (bool Advanced : {false, true})
    for (bool Mobile : {false, true})
    {
        const auto Sample = [=](float Time, int32 Age = INDEX_NONE, bool Red = false, float Alpha = 1, int32 Cell = 136)
        {
            FSurface S;
            DrawPagodaLight(S, FVector::ZeroVector, FVector::UpVector, 256, Red, Advanced, Cell, Time, Alpha, Age, Mobile);
            return S;
        };
        const auto Pool = PagodaPool(FVector::ZeroVector, FVector::UpVector, 256, false, Advanced);
        const auto Shrine = FPagodaExit::At(FVector::ZeroVector, FVector::UpVector, 256, false, Advanced);
        const FVector Target(48, 90, -248);
        const auto AtRest = FPagodaSummon::Sample(FPagodaSummon::LandMs);
        TestTrue(TEXT("Oni lands at the stairs, independent of the reserved slot"),
            Shrine.Foot(FVector::UpVector, Target, 0, AtRest.Descent).Equals(Shrine.Threshold, .001) &&
            Shrine.Foot(FVector::UpVector, Target, .25f, EndPose.Descent).Equals(FMath::Lerp(Shrine.Threshold, Target, .25f), .001));
        FSurface Shaft;
        DrawPagodaColumn(Shaft, Pool, FVector::RightVector, FVector::UpVector, Advanced, 1, 220, Mobile);
        TestTrue(TEXT("One vertical beam starts in the pool"), !Shaft.P.IsEmpty() && Shaft.P[0].Equals(Pool) &&
            Shaft.P.ContainsByPredicate([Pool](FVector P) { return P.Z > Pool.Z + 130; }));
        FSurface Dark;
        DrawPagodaColumn(Dark, Pool, FVector::RightVector, FVector::UpVector, Advanced, 1, INDEX_NONE, Mobile);
        TestTrue(TEXT("No beam for idle or blocked camp"), Dark.P.IsEmpty());
        const auto Idle = Sample(2), Loop = Sample(6), End = Sample(2, FPagodaSummon::DurationMs);
        TestTrue(TEXT("Four-second altar cycle"), !Idle.P.IsEmpty() && Idle.P == Loop.P && Idle.Colors == Loop.Colors);
        TestTrue(TEXT("Only the general has a luminous crown"), Idle.P.ContainsByPredicate(
            [](FVector P) { return P.Z > -65; }) == Advanced);
        TestTrue(TEXT("Adjacent shrines are staggered"), Idle.P != Sample(2, INDEX_NONE, false, 1, 137).P);
        TestTrue(TEXT("No residual spawn light"), Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("Hidden shrine is dark"), Sample(2, 180, false, 0).P.IsEmpty());
        const auto Burst = Sample(2, 180), Held = Sample(2, 180), Red = Sample(2, 180, true);
        TestTrue(TEXT("Arrival sends an extra wave"), Burst.P.Num() > Idle.P.Num());
        TestTrue(TEXT("Pausing holds the flame"), Burst.P == Held.P && Burst.Colors == Held.Colors);
        if (!TestTrue(TEXT("Mirror preserves brightness"), Burst.P.Num() == Red.P.Num() && Burst.Colors == Red.Colors))
            return false;
        for (int32 I = 0; I < Burst.P.Num(); ++I)
            if (!Red.P[I].Equals(Burst.P[I] * FVector(1, -1, 1)))
            {
                AddError(TEXT("Pagoda effects did not mirror"));
                return false;
            }
        for (int32 I = 0; I <= 120; ++I)
        {
            const auto S = Sample(I / 30.f, I * FPagodaSummon::DurationMs / 120);
            if (S.P.ContainsByPredicate([](FVector P) { return P.ContainsNaN() || FMath::Abs(P.Y) > 116 || P.Z > 0 || P.Z < -248; }))
            {
                AddError(TEXT("Pagoda effects exceed the registered facade"));
                return false;
            }
        }
    }
    return true;
}

static int32 TestCampKit(const ZGame::FBattle& Game, int32 Card)
{
    using namespace ZGame;
    if (!Game.Cards.IsValidIndex(Card)) return INDEX_NONE;
    const int32 RankBit = 1 << (Game.Cards[Card].Rank - 1);
    return Game.HandConfig.Specials.IndexOfByPredicate([RankBit](const FSpecialCard& Item)
        { return Item.Effect == ESpecialEffect::Camp && (Item.TargetMask & RankBit); });
}

static FString DeployTestCamp(ZGame::FBattle& Game, int32 Side, int32 Cell, int32 Card, bool Advanced)
{
    using namespace ZGame;
    const int32 Kit = TestCampKit(Game, Card);
    if (Kit < 0)
        return TEXT("Missing matching camp kit");
    auto& Hand = Game.Hands[Side];
    const int32 A = Hand.NextToken++, B = Hand.NextToken++;
    Hand.Slots[0] = {A, INDEX_NONE, 0, Game.Tick, false, Kit};
    Hand.Slots[1] = {B, Card, Advanced ? HandRules::Breakthrough : 0, Game.Tick};
    const int32 Token = Hand.NextToken;
    const auto Error = Game.MergeCards(Side, A, B);
    return Error.IsEmpty() ? Game.PlayCard(Side, Token, Cell) : Error;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZExitPaceTest, "ZGame.Landscape.ExitPace",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZExitPaceTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load()) return false;
    // Current waves use free feet. The last hex-grid replay still reserves a march leg.
    for (EReplayRules Rules : {EReplayRules::Current, EReplayRules::Hand131Building68})
    for (int32 Id : {1001,1002,1003,1004,1005,1006,1007,1008,2001,2002,2003,2004,2005,2006,2007,2010,2014})
    for (int32 Side : {0,1})
    for (bool Advanced : {false,true})
    {
        G.Start(G.MapFor(false), 312, false, Rules);
        G.Auto = G.RedAuto = false;
        G.Tick = 2;
        const int32 Home = G.Castle[Side] + (Side ? -1 : 1);
        const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C){ return C.Id == Id; });
        if (Card < 0 || !G.GMBuild(Side, Home, ESite::Camp, Card).IsEmpty() ||
            (Advanced && !G.GMUpgradeCamp(Home).IsEmpty())) return false;
        auto& Camp = G.Tiles[Home];
        const auto& Spec = G.Cards[Card].Spec(Camp.CampForm());
        Camp.Timer = Spec.Spawn;
        G.Step();
        // A direct recruit may summon allies in the same tick. Only camp production has this Home.
        const auto Recruits = G.Army.FilterByPredicate([Home](const FSoldier& U) { return U.Home == Home; });
        if (!TestEqual(FString::Printf(TEXT("Camp %d produced one recruit"), Id), Recruits.Num(), 1)) return false;
        if (Rules == EReplayRules::Current || Id == 2014)
        {
            const auto& Recruit = Recruits[0];
            TestTrue(FString::Printf(TEXT("Camp %d places the correct form directly in a neighbour"), Id),
                     !Recruit.LeavingCamp && Recruit.Card == Card && Recruit.Side == Side && Camp.Adjacent.Contains(Recruit.Cell) &&
                     (Recruit.Form == EUnitForm::Advanced) == Advanced);
            continue;
        }
        if (!TestEqual(TEXT("Reserved recruit cannot cast before leaving"), G.Army.Num(), 1)) return false;
        const int32 Destination = G.Army[0].Next;
        if (!TestTrue(TEXT("Birth reserves one adjacent tile"), G.Army[0].LeavingCamp && G.Army[0].Cell == Home &&
            Camp.Adjacent.Contains(Destination) && G.Tiles[Destination].Count[Side] == 1 &&
            G.Tiles[Destination].Occupants.IsEmpty())) return false;
        for (int32 I = 0; I < FCampMarch::ReadyTicks(Id); ++I) G.Step();
        TestTrue(TEXT("Threshold before real movement"), G.Army[0].Progress == 0 && G.Army[0].Cell == Home);
        if (Id == 1002)
        {
            const FFixed Step = Spec.Speed * G.MoveRate(G.Army[0]) * BattleTime::Seconds;
            G.Step();
            TestTrue(TEXT("First movement uses the configured pike speed"), FixedNear(G.Army[0].Progress, Step));
            G.Army[0].Frost.FrozenAt = G.Tick;
            G.Army[0].Frost.Until = G.Tick + 3;
            G.Step();
            G.Step();
            TestTrue(TEXT("Freeze holds position and reservation"), G.Army[0].Progress == Step &&
                G.Army[0].Next == Destination && G.Tiles[Destination].Count[Side] == 1);
            G.Army[0].Frost.ChillUntil = G.Tick + 2;
            G.Army[0].Frost.ChillMove = .5f;
            G.Step();
            TestTrue(TEXT("Thaw resumes at half speed without catching up"),
                     FixedNear(G.Army[0].Progress, 1.5f * Step));
            G.Step();
            TestTrue(TEXT("Ordinary step after chill ends"), FixedNear(G.Army[0].Progress, 2.5f * Step));
        }
        for (int32 I = 0; I < 100 && G.Army[0].LeavingCamp; ++I)
        {
            const auto& U = G.Army[0];
            const FFixed Progress = U.Progress, Step = Spec.Speed * G.MoveRate(U) * BattleTime::Seconds;
            G.Step();
            const auto& Next = G.Army[0];
            if (Next.LeavingCamp && !FixedNear(Next.Progress - Progress, Step, .0001f))
            {
                AddError(FString::Printf(TEXT("Unexpected first step for %d: %.4f instead of %.4f"), Id, double(Next.Progress - Progress), double(Step)));
                return false;
            }
        }
        TestTrue(TEXT("Only landing moves occupancy and clears the reservation"), G.Army[0].Cell == Destination &&
            !G.Army[0].LeavingCamp && G.Army[0].Next == INDEX_NONE && Camp.Count[Side] == 0 &&
            G.Tiles[Destination].Count[Side] == 1 && G.Tiles[Destination].Occupants.Contains(0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampDoorsTest, "ZGame.Landscape.CampDoors",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampDoorsTest::RunTest(const FString&)
{
    using namespace ZGame;
    const FAtlasRect Plate{0, {0,0}, {256,256}, {1./256,1./256}};
    const FVector Head(0, 0, 248), Mirror(1,-1,1), Live(85, 115, 3);
    for (int32 Id : {1006,2001,2002,2007,2010,int32(INDEX_NONE)})
        TestFalse(TEXT("Dedicated exits and direct deployments bypass the door"), FCampGate::Supports(Id));
    TestTrue(TEXT("Original cue lengths"), CampArrivalDuration(2007) == 540 && CampArrivalDuration(2010) == 960 &&
             CampArrivalDuration(INDEX_NONE) == 540);
    TestEqual(TEXT("Haunted house uses its own 800 ms release"), CampArrivalDuration(2013), 800);
    TestFalse(TEXT("The Tamer's sliding door is not a generic camp gate"), FCampGate::Supports(2013));
    for (int32 Id : {1001,1002,1003,1004,1005,1007,1008,2003,2004,2005,2006,2014})
    for (bool Advanced : {false, true})
    {
        const FVector Up = FVector::UpVector;
        const auto Blue = FCampGate::At(Head, Up, 256, false, Id, Advanced);
        const auto Red = FCampGate::At(Head, Up, 256, true, Id, Advanced);
        const int32 Contact = Blue.ContactMs(), End = FCampGate::CueMs;
        const auto& D = Blue.Opening;
        if (Id == 2014)
        {
            TestTrue(TEXT("Shipyard hands off to the moving soldier"), Blue.JoinMarch(Contact) == 0 &&
                     Blue.Foot(Up, Live, Blue.JoinMarch(End), End).Equals(Live));
        }
        TestTrue(TEXT("Registered arch"), D.Crown < D.Jamb && D.Jamb < D.Floor && D.Floor < 248 &&
            D.X > D.HalfWidth && D.X + D.HalfWidth < 256 && D.Portal == (Id == 2003 || Id == 2006 || Id == 2014));
        TestTrue(TEXT("Feet and light share the threshold"), Blue.Foot(Up, Live, 0.f, Contact).Equals(Blue.Threshold) &&
            Blue.WaveAge(Contact-1) == INDEX_NONE && Blue.WaveAge(Contact) == 0 &&
            Blue.Ground(0) == 0 && Blue.Ground(Contact) == 1 && Blue.Flight(0) == 0);
        TestTrue(TEXT("Join live position, scale and animation"), Blue.Foot(Up, Live, 1.f, End).Equals(Live) &&
            Blue.Scale(1.18f, End) == 1.18f && Blue.Flight(End) == 1 &&
            Blue.WaveAge(End) == FMarchPose::SpawnDurationMs && Blue.Open(End) == 0);
        for (int32 Ms = 0; Ms <= End; Ms += 20)
        {
            TestTrue(TEXT("Mirrored route"), (Blue.Foot(Up, Live, float(Ms) / End, Ms) * Mirror).Equals(Red.Foot(Up, Live * Mirror, float(Ms) / End, Ms)));
            FSurface Art, Ink, Light;
            DrawCampDoors(Art, Ink, Light, Plate, Red, Up, FVector::ForwardVector, true, Advanced,
                          Ms, FLinearColor::White, Ms % 40 == 0);
            TestEqual(TEXT("Only closed doorways have leaves"), Art.P.IsEmpty(), D.Portal || Red.Open(Ms) == 0);
            TestFalse(TEXT("Leaves stay within the source image"), Art.UV.ContainsByPredicate(
                [](FVector2D UV) { return UV.X < 0 || UV.Y < 0 || UV.X > 1 || UV.Y > 1; }));
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGraveExitTest, "ZGame.Landscape.GraveExit",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGraveExitTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load()) return false;
    TestFalse(TEXT("Ghosts retain their own arrival"), FGraveExit::Supports(2003));
    for (int32 Id : {2001, 2002})
    for (bool Advanced : {false, true})
    {
        const FVector Head(0, 0, 248), Goal(85, 130, 2), Mirror(1, -1, 1);
        const auto Blue = FGraveExit::At(Head, FVector::UpVector, 256, false, Id, Advanced);
        const auto Red = FGraveExit::At(Head, FVector::UpVector, 256, true, Id, Advanced);
        const int32 Contact = Blue.ContactMs(), End = FGraveExit::CueMs;
        TestTrue(TEXT("Hidden in the coffin before rising"), Blue.Rise(0) == 0 &&
            Blue.Foot(Goal, 0.f, 130).Equals(Blue.Mouth) && Blue.Rise(130) > 0 && Blue.Rise(130) < 1);
        TestTrue(TEXT("Only the front step emits a ring"), Blue.WaveAge(Contact - 1) == INDEX_NONE &&
            Blue.WaveAge(Contact) == 0 && Blue.Foot(Goal, 0.f, Contact).Equals(Blue.Threshold) &&
            Blue.Rise(Contact) == 1 && Blue.Ground(160) == 0 && Blue.Ground(Contact) == 1);
        TestTrue(TEXT("No pop on the last frame"), Blue.Foot(Goal, 1.f, End).Equals(Goal) &&
            Blue.Scale(1.18f, End) == 1.18f && Blue.WaveAge(End) == FMarchPose::SpawnDurationMs);
        for (int32 Ms = 0; Ms <= End; Ms += 15)
            TestTrue(TEXT("Mirror and monotonic reveal"), (Blue.Foot(Goal, float(Ms) / End, Ms) * Mirror).Equals(Red.Foot(Goal * Mirror, float(Ms) / End, Ms))
                && Blue.Rise(Ms) >= Blue.Rise(Ms - 1));

        // The last wave is born and detached in a single simulation step.
        Game.Start(Game.MapFor(false), 312, true);
        Game.Tick = 2;
        Game.Auto = Game.RedAuto = false;
        Game.Gold[0] = 1000;
        const int32 Card = Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
        const int32 Home = Game.Tiles[Game.Castle[0]].Adjacent[0];
        if (!TestTrue(TEXT("Deploy cemetery"), DeployTestCamp(Game, 0, Home, Card, Advanced).IsEmpty())) return false;
        auto& Camp = Game.Tiles[Home];
        // The configured lifetime need not align with a wave. Exercise a final wave exactly at expiry.
        FUnitSpec& Spec = Advanced ? Game.Cards[Card].AdvancedSpec : Game.Cards[Card];
        Spec.CampDuration = Spec.SpawnTicks();
        Camp.BuiltTick = Game.Tick + 1 - Spec.CampDuration - Game.CampBuildDuration(Camp);
        TArray<FVector> Centers;
        Centers.Init(FVector::ZeroVector, Game.Tiles.Num());
        FMarch March;
        March.Advance(Game, Centers);
        Game.Step();
        March.Advance(Game, Centers);
        if (!TestTrue(TEXT("Origin survives expiry without occupying the tile"), Camp.Site == ESite::Empty && Camp.CampExpired &&
            Game.Army.Num() == 1 && Game.Army[0].Home == INDEX_NONE && Game.Army[0].SpawnCamp == Home)) return false;
        const int32 Start = Game.Tick;
        for (int32 Age = 0; Age < End; Age += BattleTime::Ms)
        {
            TestEqual(TEXT("Keeps the same birth tick during the exit"), March[0].SpawnTick, Start);
            Game.Step();
            March.Advance(Game, Centers);
        }
        TestEqual(TEXT("Returns to the live pose"), March[0].SpawnTick, INDEX_NONE);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPagodaArrivalTest, "ZGame.Landscape.PagodaArrival",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPagodaArrivalTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle Game;
    if (!Game.Load())
        return false;
    const int32 Oni = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2010; });
    if (!TestTrue(TEXT("Oni card exists"), Oni != INDEX_NONE))
        return false;
    for (int32 Side : {0, 1})
    for (bool Advanced : {false, true})
    for (bool Temporary : {false, true})
    {
        Game.Start(Game.MapFor(false), 312, Temporary);
        Game.Tick = 2;
        Game.Auto = Game.RedAuto = false;
        Game.Gold[Side] = 1000;
        const int32 Home = Game.Tiles[Game.Castle[Side]].Adjacent[0];
        if (Temporary)
        {
            if (!TestTrue(TEXT("Deploy a merged legendary camp"), DeployTestCamp(Game, Side, Home, Oni, Advanced).IsEmpty()))
                return false;
        }
        else if (!Game.GMBuild(Side, Home, ESite::Camp, Oni).IsEmpty() ||
                 (Advanced && !Game.GMUpgradeCamp(Home).IsEmpty()))
            return false;
        TArray<FVector> Centers;
        for (int32 I = 0; I < Game.Tiles.Num(); ++I)
            Centers.Emplace(0., 112. * I, 0.);
        FMarch March;
        March.Advance(Game, Centers);
        auto& Camp = Game.Tiles[Home];
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        if (Temporary)
        {
            FUnitSpec& Spec = Advanced ? Game.Cards[Oni].AdvancedSpec : Game.Cards[Oni];
            Spec.CampDuration = Spec.SpawnTicks();
            Camp.BuiltTick = Game.Tick + 1 - Spec.CampDuration - Game.CampBuildDuration(Camp);
        }
        else
            Camp.Timer = Game.Cards[Oni].Spec(Form).Spawn;
        Game.Step();
        March.Advance(Game, Centers);
        const auto* Recruit = Game.Army.FindByPredicate([Home](const FSoldier& U)
            { return U.Home == Home || U.SpawnCamp == Home; });
        if (!TestTrue(TEXT("Both shrine levels produce the expected form"), Recruit && Recruit->Form == Form))
            return false;
        if (Temporary)
            TestTrue(TEXT("Final wave keeps its origin while the temporary building expires"),
                Camp.Site == ESite::Empty && Camp.CampExpired && !Camp.Ruin && Recruit->Home == INDEX_NONE && Recruit->SpawnCamp == Home);
        const int32 Serial = Recruit->Serial, Start = Game.Tick;
        const int32 Destination = Recruit->Next;
        if (!TestTrue(TEXT("A summoned recruit waits at the altar with the exit cell reserved"),
            Recruit->LeavingCamp && Recruit->Cell == Home && Destination != INDEX_NONE &&
            Game.Tiles[Destination].Count[Side] == 1)) return false;
        const int32 End = FMath::DivideAndRoundUp(FPagodaSummon::DurationMs, BattleTime::Ms);
        for (int32 I = 0; I <= End; ++I)
        {
            const auto* Pose = March.Find(Serial);
            const auto* Current = Game.Soldier(Serial);
            if (!TestTrue(TEXT("No chase or early split before completing the first edge"),
                Current && Current->LeavingCamp && Current->Next == Destination && Game.Army.Num() == 1 &&
                Pose && Pose->CampEdge && (I > FCampMarch::ReadyTicks(2010) || Current->Progress == 0))) return false;
            if (!TestTrue(TEXT("The cue survives the normal camp cutoff and expires once"),
                          Pose && Pose->SpawnTick == (I == End ? INDEX_NONE : Start)))
                return false;
            if (I < End)
            {
                Game.Step();
                March.Advance(Game, Centers);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArbiterLightTest, "ZGame.Landscape.ArbiterLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArbiterLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    TestTrue(TEXT("The two neutral camps use distinct plates"),
             AbbeyCamp(2011, 2) == AbbeyAsset(TEXT("grim_reaper")) &&
             AbbeyCamp(2012, 2) == AbbeyAsset(TEXT("scales_arbiter")));
    for (bool Reduced : {false, true})
    {
        const auto Sample = [Reduced](float Time, int32 Age = INDEX_NONE, bool Red = false, float Alpha = 1.f)
        {
            FSurface S;
            DrawArbiterLight(S, FVector::ZeroVector, FVector::UpVector, 256, Red, 137, Time, Alpha, Age, Reduced);
            return S;
        };
        const auto Idle = Sample(2), End = Sample(2, FMarchPose::SpawnDurationMs);
        const auto Born = Sample(2, 220), Paused = Sample(2, 220), Red = Sample(2, 220, true);
        TestTrue(TEXT("Idle light cycles"), !Idle.P.IsEmpty() && Idle.Colors != Sample(3).Colors);
        TestTrue(TEXT("Only an arrival adds streams"), Born.P.Num() > Idle.P.Num() &&
                 Idle.P == End.P && Idle.Colors == End.Colors);
        TestTrue(TEXT("No lingering light on a hidden altar"), Sample(2, 220, false, 0).P.IsEmpty());
        TestTrue(TEXT("Pause freezes all effects"), Born.P == Paused.P && Born.Colors == Paused.Colors);
        bool Mirrored = Red.P.Num() == Born.P.Num() && Red.Colors == Born.Colors;
        for (int32 I = 0; Mirrored && I < Born.P.Num(); ++I)
            Mirrored = Red.P[I].Equals(FVector(0, -Born.P[I].Y, Born.P[I].Z));
        TestTrue(TEXT("The hearts keep their colours on the opposite side"), Mirrored);
        for (int32 Age = 0; Age <= FMarchPose::SpawnDurationMs; Age += 15)
        {
            const auto Frame = Sample(Age / 135.f, Age);
            if (!TestFalse(TEXT("Arbiter light does not spill outside its lot"),
                Frame.P.ContainsByPredicate([](FVector V)
                { return V.ContainsNaN() || FMath::Abs(V.Y) > 122 || V.Z > 0 || V.Z < -248; }))) return false;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCaptainLightTest, "ZGame.Landscape.CaptainLight",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCaptainLightTest::RunTest(const FString&)
{
    using namespace ZGame;
    struct FFrame { FSurface Light, Fog; };
    const FAtlasRect Smoke{0, {0, 0}, {256, 256}, {1. / 256, 1. / 256}};
    for (bool Mobile : {false, true})
    for (bool Advanced : {false, true})
    {
        const auto Sample = [&](float Time, int32 Age, bool Red = false, float Alpha = 1.f)
        {
            FFrame Frame;
            DrawCaptainLight(Frame.Light, Frame.Fog, Smoke, FVector::ZeroVector, FVector::UpVector,
                             256, Red, Advanced, 136, Time, Alpha, Age, Mobile);
            return Frame;
        };
        const auto Idle = Sample(1, INDEX_NONE), Later = Sample(1.4f, INDEX_NONE);
        const auto Burst = Sample(1, 160), Red = Sample(1, 160, true), Paused = Sample(1, 160);
        const auto End = Sample(5, FCampGate::CueMs), Hidden = Sample(1, 160, false, 0.f);
        TestTrue(TEXT("No light during collapse"), Hidden.Light.P.IsEmpty() && Hidden.Fog.P.IsEmpty());
        TestTrue(TEXT("Only admiral has gun flames"), Advanced == Idle.Light.P.ContainsByPredicate(
            [](const FVector& P) { return FMath::Abs(P.Y) > 65 && P.Z > -65; }));
        for (auto Layer : {&FFrame::Light, &FFrame::Fog})
        {
            const auto& A = Burst.*Layer;
            const auto& B = Red.*Layer;
            TestTrue(TEXT("Idle light and mist move"), (Idle.*Layer).P != (Later.*Layer).P);
            TestTrue(TEXT("Burst responds to production"), A.Colors != (Idle.*Layer).Colors);
            TestTrue(TEXT("Pause holds all light and mist"), A.P == (Paused.*Layer).P && A.Colors == (Paused.*Layer).Colors);
            TestTrue(TEXT("Four-second loop and clean release"),
                     (End.*Layer).P == (Idle.*Layer).P && (End.*Layer).Colors == (Idle.*Layer).Colors);
            if (!TestTrue(TEXT("Both sides emit equally"), A.P.Num() == B.P.Num() && A.Colors == B.Colors))
                return false;
            for (int32 I = 0; I < A.P.Num(); ++I)
                if (!A.P[I].Equals(B.P[I] * FVector(1, -1, 1)))
                {
                    AddError(TEXT("Shipyard effects did not mirror with the hull"));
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
            TestEqual(TEXT("Monks start in the bell monastery"), Base, AbbeyAsset(TEXT("sanctum")));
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
        if (Id == 2006)
            TestEqual(TEXT("Necromancer camp starts with the green grimoire"), Base, AbbeyAsset(TEXT("necromancer")));
        if (Id == 2007)
            TestEqual(TEXT("Death knight starts with the night hall"), Base, AbbeyAsset(TEXT("nighthall")));
        if (Id == 2010)
            TestEqual(TEXT("Oni camp starts with the katana shrine"), Base, AbbeyAsset(TEXT("pagoda")));
        if (Id == 2013)
            TestEqual(TEXT("Ghost Tamer starts with the haunted house"), Base, AbbeyAsset(TEXT("ghost_tamer")));
        if (Id == 2014)
            TestEqual(TEXT("Ghost Captain starts with the shipyard"), Base, AbbeyAsset(TEXT("ghost_captain")));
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
                                 : Id == 2005 ? AbbeyAsset(TEXT("blood_manor_lv2"))
                                 : Id == 2006 ? AbbeyAsset(TEXT("necromancer_lv2"))
                                 : Id == 2007 ? AbbeyAsset(TEXT("nighthall_lv2"))
                                 : Id == 2010 ? AbbeyAsset(TEXT("pagoda_lv2"))
                                 : Id == 2013 ? AbbeyAsset(TEXT("ghost_tamer_lv2"))
                                 : Id == 2014 ? AbbeyAsset(TEXT("ghost_captain_lv2")) : Base;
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
    Game.Programs[1].Add(1001); // Keep the two critical strikes on consecutive ticks.
    Game.Army[0].Cooldown = 100;
    TestFalse(TEXT("Spawn hides health"), Game.Army[0].ShowHealth(Game.Tick));
    Game.Step();
    if (Game.Army.Num() != 2 || Game.Impacts.IsEmpty())
        return false;
    const auto& Ally = Game.Reports[0][Infantry];
    const auto& Enemy = Game.Reports[1][Infantry];
    const FFixed Hit = Game.Impacts[0].Amount;
    TestTrue(TEXT("Enemy crit on friendly unit"), Game.Impacts[0].Critical && Game.Impacts[0].Target == Game.Army[0].Serial &&
             Game.Army[0].ShowHealth(Game.Tick) && !Game.Army[1].ShowHealth(Game.Tick));
    TestTrue(TEXT("Only the attacker gains DPS"), Hit > 0 && Enemy.Damage == Hit && Enemy.DPS() == Hit / 5 &&
             Ally.Taken == Hit && Ally.Damage == 0 && Enemy.Taken == 0);
    Game.Army[1].Cooldown = 0;
    Game.Step();
    Game.Army[1].Cooldown = 100;
    TestTrue(TEXT("Second hit refreshes visibility for three seconds"), Game.Army[0].ShowHealth(1 + 3 * BattleTime::Hz) &&
             !Game.Army[0].ShowHealth(2 + 3 * BattleTime::Hz));
    const FFixed Total = Enemy.Damage;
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

// Map 101, above the pool. The offscreen capture and simulation use identical waves.
static bool SpawnPoolCrowd(ZGame::FBattle& G)
{
    using namespace ZGame;
    for (int32 Team : {0,1})
    {
        const int32 Id=Team ? 2001 : 1001;
        const int32 Card=G.Cards.IndexOfByPredicate([=](const FCard& C){return C.Id==Id;});
        if (Card<0) return false;
        G.Programs[Team].Add(Id).Rules.Add({1,{2},{},{},{FAIRef::NearestUnitInRadius,4},{{3}}});
        static constexpr int32 Infantry[]={10,8}, Skeletons[]={12,13,14,15,16,13};
        for (int32 X : Team ? MakeArrayView(Skeletons) : MakeArrayView(Infantry))
            if (!G.GMSpawn(Team,4*G.Cols+X,Card,false).IsEmpty()) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZPoolCrowdTest, "ZGame.Landscape.RTS.PoolCrowd",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZPoolCrowdTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map=G.Maps.IndexOfByPredicate([](const FRow& M){return M->GetIntegerField(TEXT("id"))==101;});
    if (Map<0) return false;
    G.Start(Map,312,true);
    G.GMUsed=true;
    G.Auto=G.RedAuto=false;
    G.Tick=0;
    if (!SpawnPoolCrowd(G)) return false;
    TSet<int32> Attackers;
    TMap<int32,FIntPoint> Previous;
    int32 Reversals=0;
    bool Fought=false;
    for (int32 N=0; N<120; ++N)
    {
        G.Step();
        Fought |= !G.Impacts.IsEmpty();
        for (int32 I=0; I<G.Army.Num(); ++I)
        {
            const auto& U=G.Army[I];
            if (U.Side!=1 || U.HP<=0) continue;
            if (!G.FreeFoot(U.Feet,G.BodyRadius(U),false,I))
            {
                AddError(TEXT("Invalid foot or overlapping bodies at the pool"));
                return false;
            }
            if (U.AttackAge==0 && U.Cooldown>0) Attackers.Add(U.Serial);
            const auto D=U.Feet-U.PreviousFeet;
            auto& Last=Previous.FindOrAdd(U.Serial,FIntPoint::ZeroValue);
            if (int64(D.X)*Last.X+int64(D.Y)*Last.Y < -100000) ++Reversals;
            Last=D;
        }
    }
    TestTrue(TEXT("Front line engages"),Fought);
    TestEqual(TEXT("All six skeletons find a strike without waiting for a death"),Attackers.Num(),6);
    TestTrue(TEXT("Approaches do not oscillate at the water"),Reversals<6);
    return true;
}

static FORCENOINLINE void CheckFleetPreview(AZBattleHUD& HUD, int32& TestStep, bool InPreview)
{
    using namespace ZGame;
    auto& Game = HUD.Game;
    auto* Table = HUD.Table.Get();
    if (!InPreview || Game.Cols < 12 || Game.Rows < 7)
    {
        UE_LOG(LogTemp, Error, TEXT("Fleet preview requires -ZAutoBattle -ZMap=101"));
        TestStep = INDEX_NONE;
        return;
    }
    const bool Wreck = FParse::Param(FCommandLine::Get(), TEXT("ZCheckWreck"));
    const int32 Mid = (Game.Rows/2)*Game.Cols + Game.Cols/2;
    const int32 Captain = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2014; });
    const int32 Guard = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (!TestStep)
    {
        HUD.Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.GMUsed = true;
        Game.Army.Reset();
        Game.Tick = 1;
        Table->March.Reset();
        Table->ResetView();
        Table->Zoom = 1.32f;
        const auto P = Table->Centers[Mid-1];
        Table->Pan = {P.Y, P.X};
        for (int32 I=0; I<Game.Tiles.Num(); ++I)
            if (Game.Distance(Mid,I)<=4) Game.Tiles[I].Terrain = 0;
        auto& Admiral = Game.Army.Add_GetRef(FSoldier{0,Captain,Mid-3,-1,600});
        Admiral.Form = Wreck ? EUnitForm::Base : EUnitForm::Advanced;
        Admiral.HandStars = Wreck ? 0 : 4;
        Admiral.Serial = 400;
        for (int32 D : {0, 1, Game.Cols, 1-Game.Cols, Game.Cols+1, 2, Game.Cols+2})
        {
            auto& Victim = Game.Army.Add_GetRef(FSoldier{1,Guard,Mid+D,-1,6000});
            Victim.Serial = 400 + Game.Army.Num();
            Victim.HandStars = 0;
            Victim.CastingUntil = 500;
        }
        Game.IndexArmy();
    }
    // Run actual casts and death handling. Skip the long XP grind and the middle of the charge.
    const int32 N = TestStep++ - 8;
    if (N >= 0) Game.Step();
    const int32 Site = Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Ship(); });
    if (N >= 30 && Site >= 0)
    {
        if (N == 30) HUD.Activate(EZAction::Select, Site);
        auto& Hull = Game.Tiles[Site];
        auto& Ship = Hull.TowerState.Ship;
        if (N == 45) Game.Army[0].CastingUntil = 200;
        if (N == 46)
        {
            auto& FirstLoss = Game.Army.Add_GetRef(FSoldier{1,Guard,Mid,-1,0});
            FirstLoss.HandStars = 0;
            FirstLoss.Serial = 501;
        }
        if (N == 46 || N == 64)
            for (int32 I = 0; I < (N == 46 ? 3 : 2); ++I)
            {
                auto& Loss = Game.Army.Add_GetRef(FSoldier{1,Captain,Mid,-1,0});
                Loss.HandStars = 4;
                Loss.Serial = 500 + N + I;
            }
        if (N == 70 && Game.Gunship(Hull))
            Ship.ChargeWork = Game.ShipRules(Hull).Charge - 16 * Ship.RateFactor;
    }
    if (N >= 0 && (N < 52 || N % 2 == 0) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%03d.png"),
            Wreck ? TEXT("Shipwreck") : TEXT("Longship"), N), true, false);
    if (Wreck && N >= 70)
    {
        if (Site == INDEX_NONE && Game.Army[1].Frost.Stunned(Game.Tick))
        { UE_LOG(LogTemp, Display, TEXT("Shipwreck OK: transient hull and stun")); }
        else { UE_LOG(LogTemp, Error, TEXT("Shipwreck preview failed")); }
        TestStep = INDEX_NONE;
        return;
    }
    if (N >= 202)
    {
        const bool OK = Site == Mid && HUD.Selected == Site && Game.Gunship(Game.Tiles[Site]) &&
            Game.Tiles[Site].TowerState.Ship.Phase == ETowerPhase::Cooling &&
            Game.Army.ContainsByPredicate([](const FSoldier& U) { return U.Raised() && U.Side == 0; });
        if (OK) { UE_LOG(LogTemp, Display, TEXT("Fleet OK: selected gunship %d"), Site); }
        else { UE_LOG(LogTemp, Error, TEXT("Fleet preview: gunship missing or not firing")); }
        TestStep = INDEX_NONE;
    }
}

template<class TPress>
static FORCENOINLINE void CheckRangePreview(AZBattleHUD& HUD, int32& TestStep, bool Capture, TPress& Press)
{
    using A = EZAction;
    using namespace ZGame;
    bool OK = true;
    switch (TestStep)
    {
    case 0: OK = Press(A::Pause); break;
    case 1: OK = Press(A::Home); HUD.Activate(A::Roster, 0); break;
    case 2:
        HUD.Inspect = HUD.Game.Cards.IndexOfByPredicate([](const FCard& C){return C.Id == 1007;});
        OK = HUD.Inspect >= 0;
        break;
    case 5: HUD.ClearTip(); HUD.Abilities.Offset = HUD.Abilities.MaxOffset; break;
    case 3: case 6:
    {
        const auto& Card = HUD.Game.Cards[HUD.Inspect];
        const auto& Ability = TestStep == 3 ? Card.StarSkills[0] : Card.Traits[1];
        const int32 Index = Ability.Links.IndexOfByPredicate([](const FCardLink& Link)
            { return Link.Shape != ESkillArea::None; });
        OK = Index >= 0 && Press(A::Tip, TestStep == 3 ? 12 : 11, Index) && HUD.TipInlineLink == Index;
        break;
    }
    case 8:
        HUD.ClearTip();
        HUD.Inspect = INDEX_NONE;
        HUD.Pane = AZBattleHUD::EquipmentPane;
        HUD.Activate(A::SetLink, Equipment::UndeadCourt);
        break;
    case 9:
    {
        const auto* Word = HUD.Hits.FindByPredicate([](const FZHit& Target)
            { return Target.Action == A::Tip && Target.InlineLink >= 0; });
        OK = Word && Press(A::Tip, Word->Index, Word->InlineLink);
        break;
    }
    case 4: case 7: case 10:
        if (Capture) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("SkillRange-%s-%d.png"),
            HUD.Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        break;
    default:
        UE_LOG(LogTemp, Display, TEXT("ZGame skill range links OK"));
        TestStep = -1;
        return;
    }
    if (!OK) UE_LOG(LogTemp, Error, TEXT("Skill range check failed at step %d"), TestStep);
    TestStep = OK ? TestStep+1 : -1;
}

template<class TPress, class TGesture, class TTrackpad>
static FORCENOINLINE void CheckAIExample(AZBattleHUD& HUD, int32& TestStep, bool Capture, bool OK,
                                         TPress& Press, TGesture& Gesture, TTrackpad& Trackpad)
{
    using namespace ZGame;
    using A = EZAction;
    using E = EAIEdit;
    auto& AIEditor = HUD.AIEditor;
    auto Click = [&](E Op, int32 Value = 0) { return Press(A::EditAI, int32(Op), Value); };
    // Recreate the two-condition mage example entirely through the game's hit regions.
    const auto SlotOf = [](EAIBlock Kind, int32 I = 0) { return FAIEditor::SlotKey(Kind, I); };
    using K = EAIBlock;
    switch (TestStep)
    {
    case 0: HUD.Activate(A::Home); break;
    case 1: OK &= Press(A::Slot,6) && HUD.Game.Cards[HUD.Inspect].Id == 1007; break;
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
    case 22: OK &= Trackpad((HUD.AIGrid.Bounds.Min+HUD.AIGrid.Bounds.Max)*.5,{0,-410}) && HUD.AIGrid.Offset>0 && HUD.AIChain.Offset==0; break;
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
            for (const auto& Zone : HUD.Hits)
                if (Zone.Action == A::EditAI && Zone.Index == int32(Op) && Zone.InlineLink == Value)
                    return (Zone.Min + Zone.Max)*.5;
            return FVector2D(-1,-1);
        };
        OK &= Gesture(CenterOf(E::Install,2), CenterOf(E::Socket,SlotOf(K::Condition))) &&
              AIEditor.Draft.Rules[0].Conditions[0].Id==2;
        break;
    }
    case 39: OK &= Click(E::Undo) && AIEditor.Draft.Rules[0].Conditions[0].Id==3; break;
    // Copy from the open card and the folded overview, then try to exceed the limit.
    case 40: OK &= Click(E::CopyRule,0) && AIEditor.Draft.Rules.Num()==4 && AIEditor.Rule==1; break;
    case 41: OK &= Click(E::Join,1) && AIEditor.Draft.Rules[1].Conditions[1].Id==FAIRef::Or &&
                   AIEditor.Draft.Rules[0].Conditions[1].Id==FAIRef::And; break;
    case 42: OK &= Click(E::Fold) && AIEditor.Folded; break;
    case 43: OK &= Click(E::CopyRule,3) && !AIEditor.Folded && AIEditor.Rule==4 && AIEditor.Draft.Rules.Num()==5; break;
    case 44:
    {
        const int32 Count = AIEditor.Draft.Rules.Num();
        if (Count < AIEditor.RuleLimit())
        {
            OK &= Click(E::CopyRule,Count-1) && AIEditor.Rule==Count && AIEditor.Draft.Rules.Num()==Count+1;
            if (OK) return; // Wait for the new last row to scroll into view before copying it.
        }
        break;
    }
    case 45: OK &= Click(E::CopyRule,AIEditor.Rule) && AIEditor.Draft.Rules.Num()==AIEditor.RuleLimit(); break;
    case 46: OK &= Click(E::Undo) && AIEditor.Draft.Rules.Num()==AIEditor.RuleLimit()-1; break;
    case 47:
        UE_LOG(LogTemp, Display, TEXT("Unit AI example OK (mobile=%d)"), HUD.Mobile);
        TestStep=INDEX_NONE;
        return;
    }
    if (Capture && (TestStep==14 || TestStep==21 || TestStep==23 || TestStep==31 || TestStep==33 || TestStep==41 || TestStep==44))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitAI-%s-Mage-%02d.png"),
            HUD.Mobile?TEXT("Mobile"):TEXT("Desktop"), TestStep),true,false);
    if (!OK)
    {
        UE_LOG(LogTemp, Error, TEXT("Unit AI example failed at step %d"), TestStep);
        TestStep=INDEX_NONE;
        return;
    }
    ++TestStep;
}

void AZBattleHUD::CheckControls()
{
    using A = EZAction;
    using namespace ZGame;
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckRTS")))
    {
        const bool Crowd = FParse::Param(FCommandLine::Get(),TEXT("ZCheckCrowd"));
        const bool Stride = Crowd || FParse::Param(FCommandLine::Get(),TEXT("ZCheckStride"));
        if (!TestStep)
        {
            Speed = 0;
            Game.GMUsed = true;
            Game.Auto = Game.RedAuto = false;
            Game.Tick = 0;
            Game.Army.Reset();
            Game.IndexArmy();
            Table->March.Reset();
            Table->ResetView();
            Table->Focus({0,0});
            const int32 Mid = Game.Cols/2;
            if (Crowd && !SpawnPoolCrowd(Game))
                UE_LOG(LogTemp,Error,TEXT("Pool crowd preview requires -ZMap=101"));
            if (!Crowd) for (int32 Team : {0,1})
            {
                const int32 Sign = Team ? 1 : -1;
                const int32 Front = Mid - (Team ? 0 : 1);
                auto At = [&](int32 Depth, int32 Offset)
                { return (Game.Rows/2+Offset)*Game.Cols+Front+Sign*Depth; };
                if (Stride)
                {
                    // Map 101, between the ice and water. Two unobscured
                    // encounters, including reversed teams, at normal speed.
                    auto Add = [&](int32 Id, int32 Column, int32 Row)
                    {
                        const int32 Card=Game.Cards.IndexOfByPredicate([=](const FCard& C){return C.Id==Id;});
                        if (Card>=0) Game.GMSpawn(Team,Row*Game.Cols+Column,Card,false);
                    };
                    const int32 Id=Team ? 2001 : 1001;
                    Game.Programs[Team].Add(Id).Rules.Add({1,{2},{},{},{FAIRef::NearestUnitInRadius,4},{{3}}});
                    Add(Id,Team ? 12 : 9,4);
                    Add(Id,Team ? 9 : 12,8);
                    continue;
                }
                Game.GMBuild(Team,At(4,-3),ESite::Tower,0);
                Game.GMBuild(Team,At(5,2),ESite::Mine);
                auto Deploy = [&](int32 Id,int32 Depth,int32 Row,bool Advanced=false)
                {
                    const int32 Card=Game.Cards.IndexOfByPredicate([=](const FCard& C){return C.Id==Id;});
                    if (Card>=0) Game.GMSpawn(Team,At(Depth,Row),Card,Advanced);
                };
                for (int32 Row : {-1,0,1})
                {
                    Deploy(Team ? 2001 : 1001,2,2*Row-1);
                    Deploy(Team ? 2002 : 1002,3,2*Row,true);
                }
                Deploy(Team ? 2007 : 1006,2,3,true);
                Deploy(Team ? 2006 : 1003,4,1);
                Deploy(Team ? 2006 : 1007,4,-1);
            }
        }
        const int32 Frame=TestStep-12;
        SamplePreview(Frame,0);
        if (Frame>=0 && Frame<=180 && (Stride || Frame%3==0) && FParse::Param(FCommandLine::Get(),TEXT("ZCaptureUI")))
        {
            // Pair the rendered frame with the fixed-step collision geometry in the preview log.
            FString Bodies;
            for (const auto& U : Game.Army)
            {
                if (U.HP<=0 || U.OnTower()) continue;
                const auto P=Game.FeetXY(U);
                Bodies+=FString::Printf(TEXT(" %d,%d,%d,%d,%d,%d,%d"), U.Serial, U.Side, Game.Cards[U.Card].Id,
                    P.X, P.Y, Game.BodyRadius(U), int32(Game.Cards[U.Card].Spec(U.Form).Flying));
            }
            UE_LOG(LogTemp,Display,TEXT("ZRTSFrame %d %d%s"),Frame,Game.Tick,*Bodies);
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%03d.png"), Crowd ? TEXT("Crowd") : Stride ? TEXT("Stride") : TEXT("RTS"), Frame),true,false);
        }
        if (++TestStep>193) TestStep=INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckMageFX")))
        return CheckMageFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckBlizzardFX")))
        return CheckBlizzardFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckFireballFX")))
        return CheckFireballFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerFX")))
        return CheckTowerFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCombatFX")))
        return CheckCombatFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckOniFX")))
        return CheckOniFX();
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckDeathKnightFX")))
        return CheckDeathKnightFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckNecromancerFX")))
        return CheckNecromancerFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGhostFX")))
        return CheckGhostFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGhostTamerFX")))
        return CheckGhostTamerFX();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckReapedSoul")))
        return CheckReapedSoul();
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckFleet")))
        return CheckFleetPreview(*this, TestStep, Preview && InBattle);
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
                for (int32 K = 0; K < C.TrackCount(); ++K)
                    for (int32 F = 0; F < C.Ends(K).Num(); ++F)
                    {
                        const auto Key = C.FrameKey(K, F);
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCampExits")))
    {
        // Align the initial timers only in this preview. Real camp production drives each shot.
        static constexpr int32 Camps[] = {1001,1002,1003,1004,1005,1006,1007,1008,2001,2002,2003,2004,2005,2006,2007,2010,2014};
        int32 Only = INDEX_NONE;
        const bool Single = FParse::Value(FCommandLine::Get(), TEXT("ZExitCard="), Only);
        const int32 Frames = Single ? 111 : 102;
        const int32 Count = Single ? 1 : int32(UE_ARRAY_COUNT(Camps));
        const int32 Pair = TestStep / Frames, N = TestStep % Frames;
        if (!Preview || !InBattle || (Game.MapId != 101 && Game.MapId != 103) || Pair >= Count || (Single && !Algo::Find(Camps, Only)))
        {
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Id = Single ? Only : Camps[Pair];
        const bool Solo = Single && FParse::Param(FCommandLine::Get(), TEXT("ZSingleCamp"));
        // Optional second family for checking similar silhouettes and simultaneous gate effects.
        int32 Beside = INDEX_NONE;
        const bool Compare = Single && !Solo && FParse::Value(FCommandLine::Get(), TEXT("ZBesideCard="), Beside);
        if (Compare && !Algo::Find(Camps, Beside))
        {
            UE_LOG(LogTemp, Error, TEXT("Invalid neighbouring camp %d"), Beside);
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Lots = Compare ? 4 : Solo ? 1 : 2;
        const int32 Side = FParse::Param(FCommandLine::Get(), TEXT("ZRedBarracks")) ? 1 : 0;
        const int32 Dir = Side ? -1 : 1;
        if (!N)
        {
            Game.Start(MapIndex, 312, Game.HandMode);
            Game.Tick = 1;
            Game.Auto = Game.RedAuto = false;
            Game.Gold[Side] = 1000;
            Accumulator = 0;
            Table->March.Reset();
            const int32 Base = Game.Castle[Side] + Dir;
            // Leave room for the build and spawn timers. Negative BuiltTick disables
            // construction and shifts the first wave out of the capture window.
            if (Game.HandMode)
                for (const auto& C : Game.Cards)
                    if (C.Id == Id || (Compare && C.Id == Beside))
                        Game.Tick = FMath::Max(Game.Tick, Game.HandConfig.CampBuildTicks +
                                              FMath::Max(C.SpawnTicks(), C.AdvancedSpec.SpawnTicks()));
            for (int32 Lot = 0; Lot < Lots; ++Lot)
            {
                const int32 Family = Lot < 2 ? Id : Beside;
                const int32 Card = Game.Cards.IndexOfByPredicate([Family](const FCard& C){ return C.Id == Family; });
                const int32 Level = 1 + Lot % 2;
                const int32 Cell = Base + Lot * Dir;
                FString Error = Game.HandMode ? DeployTestCamp(Game, Side, Cell, Card, Level == 2)
                                              : Game.GMBuild(Side, Cell, ESite::Camp, Card);
                if (Error.IsEmpty() && !Game.HandMode && Level == 2)
                    Error = Game.GMUpgradeCamp(Cell);
                if (!Error.IsEmpty())
                {
                    UE_LOG(LogTemp, Error, TEXT("Camp exit %d level %d: %s"), Family, Level, *Error);
                    TestStep = INDEX_NONE;
                    return;
                }
                auto& Tile = Game.Tiles[Cell];
                const auto& Unit = Game.Cards[Card].Spec(Tile.CampForm());
                if (Game.HandMode)
                    Tile.BuiltTick = Game.Tick + BattleTime::Hz * 3 / 2 - Unit.SpawnTicks() - Game.CampBuildDuration(Tile);
                else
                    Tile.Timer = Unit.Spawn - 1.5f;
            }
            // Include the castle and both pairs in a comparison, keeping the original single-pair framing.
            const double CenterY = Compare ? Table->Centers[Base + Dir].Y :
                (Table->Centers[Base].Y + Table->Centers[Base + Dir].Y) * .5;
            Table->Zoom = Table->Scenic ? (Compare ? 1.92f : 3.45f) : 1.f;
            Table->Focus({CenterY, 0.});
            if (Table->Scenic)
                Table->Pan = {CenterY, Table->Centers[Base].X - 38.};
        }
        if (N == 53)
        {
            for (int32 Lot = 0; Lot < Lots; ++Lot)
            {
                const int32 Cell = Game.Castle[Side] + (Lot + 1) * Dir;
                const int32 Family = Lot < 2 ? Id : Beside;
                const int32 Level = 1 + Lot % 2;
                if (!Game.Army.ContainsByPredicate([&](const FSoldier& U)
                    { return (U.Home == Cell || U.SpawnCamp == Cell) && Game.Cards[U.Card].Id == Family && (U.Form == EUnitForm::Advanced) == (Level == 2); }))
                    UE_LOG(LogTemp, Error, TEXT("Missing camp exit %d level %d"), Family, Level);
            }
        }
        if ((Table->Scenic || Single ? N >= 36 : N == 48 || N == 53 || N == 58 || N == 64 || N == 73 || N == 85 || N == 98) &&
            FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        {
            const TCHAR* View = Table->Scenic ? TEXT("near") : Table->bTopDown ? TEXT("top") : TEXT("field");
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("CampExit-%s-%d-%d-%02d.png"), View, Side, Id, N), true, false);
        }
        if (++TestStep == Frames * Count) TestStep = INDEX_NONE;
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
        const bool Nighthall = FParse::Param(FCommandLine::Get(), TEXT("ZNighthall"));
        const bool Grimoire = FParse::Param(FCommandLine::Get(), TEXT("ZGrimoire"));
        const bool Yomi = FParse::Param(FCommandLine::Get(), TEXT("ZYomi"));
        const bool HandCamps = (Yomi || Crypt || Ossuary) && Game.HandMode;
        const bool GraveFilm = (Crypt || Ossuary) && FParse::Param(FCommandLine::Get(), TEXT("ZGraveExit"));
        const bool TamerHouse = FParse::Param(FCommandLine::Get(), TEXT("ZTamerHouse"));
        const bool Shipyard = FParse::Param(FCommandLine::Get(), TEXT("ZCaptainCamp"));
        // Optional clean take for the right half of the side-by-side replay.
        const bool SoloTake = TamerHouse && Table->Scenic && FParse::Param(FCommandLine::Get(), TEXT("ZTamerSolo"));
        const int32 CampId = Shipyard ? 2014 : TamerHouse ? 2013 : Yomi ? 2010 : Nighthall ? 2007 : Manor ? 2005 : Roost ? 2004 : Angel ? 1008 : Observatory ? 1007 : Archery ? 1003 : Sanctum ? 1004
                                      : Foundry ? 1005 : Cavalry ? 1006 : Crypt ? 2001 : Ossuary ? 2002 :
                                        Graveyard ? 2003 : Grimoire ? 2006 : 1001;
        const int32 Card = Game.Cards.IndexOfByPredicate([CampId](const FCard& C){ return C.Id == CampId; });
        const int32 Kit = HandCamps ? TestCampKit(Game, Card) : INDEX_NONE;
        const int32 LastDuration = Kit < 0 ? 0 :
            FMath::Max(Game.Cards[Card].CampDuration, Game.Cards[Card].AdvancedSpec.CampDuration);
        const int32 ExpiryFrame = FMath::DivideAndRoundUp(LastDuration * 30, BattleTime::Hz);
        const int32 GraveStep = HandCamps ? ExpiryFrame : Ossuary ? 180 : 60;
        const bool CloseUp = Shipyard || TamerHouse || Yomi || Grimoire || Nighthall || Manor || Roost || Archery || Sanctum || Cavalry || Foundry || Angel || Observatory || Crypt || Ossuary || Graveyard;
        // Include the first spawn (mages at 7s, angels at 8s) and its glow at 30 fps.
        // Record a complete four-second light cycle after the upgrade settles.
        const int32 LastStep = Shipyard && Table->Scenic ? 179 : TamerHouse ? 109 : GraveFilm ? GraveStep + 37 : Yomi ? FMath::Max(425, ExpiryFrame + 37) :
                               Nighthall ? 264 : Manor ? 335 : Angel ? 269 : Observatory ? 239 : Ossuary || Graveyard ? 221 :
                               Grimoire ? 185 : Cavalry ? 177 : (Foundry || Roost) ? 158 : CloseUp ? 131 : 70;
        const int32 Dir = Side ? -1 : 1;
        const int32 Base = Game.Castle[Side] + ((Archery || Foundry || TamerHouse) ? 2 : 1) * Dir, Heavy = Base + (TamerHouse ? 2 : 1) * Dir;
        FString Error;
        if (!TestStep)
        {
            Game.Auto = false;
            Game.Gold[1] = 0;
            Game.Tick = 1;
            if (HandCamps)
            {
                Game.RedAuto = false;
                Game.Gold[Side] = 1000;
                Error = DeployTestCamp(Game, Side, Base, Card, false);
                if (Error.IsEmpty())
                    Error = DeployTestCamp(Game, Side, Heavy, Card, true);
            }
            else
            {
                Error = Game.GMBuild(Side, Base, ESite::Camp, Card);
                if (Error.IsEmpty())
                    Error = Game.GMBuild(Side, Heavy, ESite::Camp, Card);
            }
            Table->Zoom = Table->Scenic ? (CloseUp ? 3.45f : 1.62f) : 1.f;
            Table->Focus({(Table->Centers[Base].Y + Table->Centers[Heavy].Y) * .5, 0.});
            if (CloseUp && Table->Scenic)
                Table->Pan = {(Table->Centers[Base].Y + Table->Centers[Heavy].Y) * .5, Table->Centers[Base].X - 38.};
        }
        if (TamerHouse && !TestStep && Error.IsEmpty())
        {
            Game.RedAuto = false;
            Game.Tiles[Base].Timer = Game.Tiles[Heavy].Timer = -30;
            if (Table->Scenic)
            {
                Table->Zoom = 2.68f;
                Table->Pan = {FMath::Lerp(Table->Centers[Base].Y,Table->Centers[Heavy].Y,.735),Table->Centers[Base].X - 53.};
            }
            UE_LOG(LogTemp, Display, TEXT("Tamer house preview id=%d cell=%d advanced=%d"), CampId, Base, Heavy);
        }
        if (TestStep == 20 && !HandCamps)
            Error = Game.GMUpgradeCamp(Heavy);
        if (TamerHouse && TestStep == 50)
        {
            // Synchronise the first regular production only. Do not create the units by hand.
            for (const int32 Home : {Base, Heavy})
            {
                if (SoloTake && Home==Base) continue;
                auto& Lot = Game.Tiles[Home];
                Lot.Timer = Game.Cards[Card].Spec(Lot.CampForm()).Spawn - .5f;
            }
        }
        if (TamerHouse && TestStep == 72)
        {
            for (const int32 Home : {Base, Heavy})
            {
                if (SoloTake && Home==Base) continue;
                const auto* Recruit = Game.Army.FindByPredicate([&](const FSoldier& Unit)
                    { return Unit.Home == Home && Unit.Card == Card && (Unit.Form == EUnitForm::Advanced) == (Home == Heavy); });
                if (!Recruit)
                {
                    UE_LOG(LogTemp, Error, TEXT("Missing Tamer recruit, camp %d"), Home);
                }
                else
                {
                    UE_LOG(LogTemp, Display, TEXT("Tamer recruit home=%d, cell=%d, birth=%d, tick=%d, advanced=%d"),
                        Home, int32(Recruit->Cell), int32(Recruit->AI.Born), int32(Game.Tick), int32(Home==Heavy));
                }
            }
        }
        const bool Collapse = FParse::Param(FCommandLine::Get(), TEXT("ZCollapse"));
        if (Collapse && TestStep == 32)
            Game.Tiles[Base].HP = 0;
        if (!Collapse && !HandCamps && TestStep == 60 && !Table->Scenic && !TamerHouse)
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
        if ((Yomi || Grimoire || Nighthall || Manor || Roost || Cavalry || Foundry || Angel || Observatory || Crypt || Ossuary || Graveyard) && TestStep == LastStep)
        {
            const auto Produced = [&](int32 Cell, EUnitForm Form)
            {
                return Game.Army.ContainsByPredicate([=](const FSoldier& U)
                    { return (HandCamps ? U.SpawnCamp : U.Home) == Cell && U.Form == Form; });
            };
            if (!Produced(Base, EUnitForm::Base) || !Produced(Heavy, EUnitForm::Advanced))
            {
                UE_LOG(LogTemp, Error, TEXT("Camp preview did not produce both forms"));
            }
            else if (HandCamps && Yomi)
            {
                UE_LOG(LogTemp, Display, TEXT("Oni and Yomi spawned from temporary shrines"));
            }
            else if (HandCamps)
            {
                // The lots are empty after expiry. Read the original camp type, not the replacement site.
                const int32 Id = Crypt ? 2001 : 2002;
                UE_LOG(LogTemp, Display, TEXT("Both forms spawned from temporary %s and %s"),
                       *AbbeyCamp(Id, 1), *AbbeyCamp(Id, 2));
            }
            else if (Yomi)
            {
                UE_LOG(LogTemp, Display, TEXT("Oni and Yomi spawned from %s and %s"), *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Grimoire)
            {
                UE_LOG(LogTemp, Display, TEXT("Necromancer and lord spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
            }
            else if (Nighthall)
            {
                UE_LOG(LogTemp, Display, TEXT("Death knight and dark commander spawned from %s and %s"),
                       *AbbeySite(Game, Game.Tiles[Base]), *AbbeySite(Game, Game.Tiles[Heavy]));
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
        if (TamerHouse)
        {
            if (TestStep >= 44 && (Table->Scenic || TestStep % 3 == 0) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            {
                const TCHAR* View = SoloTake ? TEXT("solo") : Table->Scenic ? TEXT("near") : Table->bTopDown ? TEXT("top") : TEXT("field");
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Exit-%s-%03d.png"), View, TestStep-44), true, false);
            }
        }
        else if (Yomi)
        {
            const int32 AfterExpiry = TestStep - ExpiryFrame;
            if (((Table->Scenic && FParse::Param(FCommandLine::Get(), TEXT("ZYomiFilm"))) ||
                 (HandCamps && (AfterExpiry == 5 || AfterExpiry == 18 || AfterExpiry == 36)) ||
                 TestStep == 18 || TestStep == 55 || TestStep == 104 || TestStep == 340 ||
                 (TestStep >= 361 && TestStep <= 391 && TestStep % 3 == 0) || TestStep == 365 ||
                 TestStep == 375 || TestStep == 383 || TestStep == 391 || TestStep == 401 || TestStep == 416)
                && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            {
                const TCHAR* View = Table->Scenic ? TEXT("near") : Table->bTopDown ? TEXT("top") : TEXT("field");
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Yomi-%s-%d-%03d.png"), View, Side, TestStep), true, false);
            }
        }
        else if (GraveFilm && !Collapse)
        {
            const int32 N = TestStep - GraveStep;
            if ((Table->Scenic ? N >= -14 : N == 2 || N == 5 || N == 9 || N == 13 || N == 18 || N == 24 || N == 34)
                && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(true);
        }
        else if (Collapse)
        {
            if (TestStep >= 24 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Collapse-%03d.png"), TestStep), true, false);
        }
        else if ((Cavalry || Nighthall) && FParse::Param(FCommandLine::Get(), TEXT("ZRiderExit")))
        {
            if (TestStep >= LastStep - 57 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(true);
        }
        else if (Cavalry && TestStep >= 138 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        else if (!Cavalry && CloseUp && Table->Scenic && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(true);
        else if ((TestStep == 14 || TestStep == 26 || TestStep == 55 || TestStep == 70 ||
                 (Crypt && TestStep == LastStep) ||
                 (Grimoire && (TestStep == 100 || TestStep == 151 || TestStep == 156 || TestStep == 161 || TestStep == LastStep)) ||
                 (Nighthall && (TestStep == 120 || TestStep == 226 || TestStep == 230 || TestStep == 236 || TestStep == LastStep)) ||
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
            const auto* Ready = Table->BattleFrame(Card.FrameKey(2, Card.Frames[2].Num() - 1));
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
        const bool Reaper = FParse::Param(FCommandLine::Get(), TEXT("ZGrimReaper"));
        const bool Solo = Reaper || FParse::Param(FCommandLine::Get(), TEXT("ZDeathKnight"));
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
            Table->Zoom = Reaper ? 1.f : 1.14f;
            Table->Pan = {0, 85};
            if (Reaper)
            {
                const int32 Index = Game.NeutralUnits.IndexOfByPredicate([](const FCard& C) { return C.Id == 2011; });
                const int32 Center = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
                if (Index < 0 || !Game.GMSpawn(0, Center - 2, Game.PlayerCardCount + Index, false).IsEmpty() ||
                    !Game.GMSpawn(1, Center + 1, Game.PlayerCardCount + Index, true).IsEmpty())
                {
                    UE_LOG(LogTemp, Error, TEXT("Unable to place the two Grim Reapers"));
                    TestStep = INDEX_NONE;
                    return;
                }
                // Both summons are neutral. Their targets, not a player's
                // castle, determine which direction they face on this timeline.
                Game.Army[0].AimCell = Center - 1;
                Game.Army[1].AimCell = Center;
            }
            for (int32 I = 0; !Reaper && I < Game.Cards.Num(); ++I)
                for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
                {
                    const auto& C = Game.Cards[I].Spec(Form);
                    if (C.SkillClips.IsEmpty() || (Solo && C.Id != 2007))
                        continue;
                    const int32 N = Game.Army.Num();
                    const int32 Col = Game.Cols / 2 + (Solo ? N * 3 - 2 : (N % 5) * 2 - 5);
                    const int32 Row = Game.Rows / 2 + (Solo ? 0 : (N / 5) * 2 - 3);
                    const int32 Cell = Row * Game.Cols + Col;
                    auto& U = Game.Army.Add_GetRef(FSoldier{Solo ? N : 0, I, Cell, Game.Castle[0], C.HP});
                    U.Serial = N;
                    U.Form = Form;
                }
        }
        else if (Table->Units.Num() != Game.Army.Num() || Table->Units.Num() < (Solo ? 2 : 13) ||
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
                if (Card.Id != 1006 && Card.Id != 2007)
                    continue;
                ++Riders;
                const auto& Spec = Card.Spec(U.Form);
                const auto* Idle = Table->BattleFrame(Spec.FrameKey(0, 0));
                const float K = FMarchPose::BaseSize * Card.BattleScale(U.Side, U.Form) * Table->UnitPercent / 100.f;
                if (!Idle || !FMath::IsNearlyEqual(Label.Scale * Label.Sprite->Density, K, .0001f) ||
                    !Label.ShadowSize.Equals(FVector2f(Idle->Size) * (K / Idle->Density), .001f) ||
                    !FMath::IsNearlyEqual((Label.StatusHead - Label.Foot).Size(),
                        ((Card.Id == 2007 ? 52. : 38.) + Idle->Offset.Get(Spec.Offset[0]).Y + Idle->Size.Y * .5 / Idle->Density) * K, .001))
                {
                    UE_LOG(LogTemp, Error, TEXT("Cavalry size or status drift: %s step %d"), *Spec.Dir, TestStep);
                    TestStep = INDEX_NONE;
                    return;
                }
            }
            if (Riders != (Reaper ? 0 : Solo ? 2 : 4))
            {
                UE_LOG(LogTemp, Error, TEXT("Unit motion preview missing mounted forms"));
                TestStep = INDEX_NONE;
                return;
            }
        }
        if (N >= 150)
        {
            UE_LOG(LogTemp, Display, TEXT("Battle motion preview OK: %d forms, 150 frames, %s"), Game.Army.Num(),
                   Reaper ? TEXT("Grim Reaper") : TEXT("mounted shadows and status anchors stable"));
            TestStep = INDEX_NONE;
            return;
        }
        const int32 Scaled = FMath::Max(N, 0) * BattleTime::Hz;
        Game.Tick = Scaled / 30;
        Accumulator = (Scaled % 30) / (30.f * ZGame::BattleTime::Hz);
        for (auto& U : Game.Army)
        {
            const auto& C = Game.Cards[U.Card].Spec(U.Form);
            const int32 Direction = Reaper ? (&U == &Game.Army[0] ? 1 : -1) : (U.Side ? -1 : 1);
            if (N == 30)
            {
                U.Next = U.Cell + Direction;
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
                U.AimCell = U.Cell + Direction;
            }
            if (N >= 63)
                U.AttackAge = (Game.Tick - BattleTime::FromTenths(21)) * BattleTime::Seconds;
            if (N == 96 && !C.SkillClips.IsEmpty())
                U.PlaySkill(C.SkillClips.Last().Slots[0], Game.Tick, C.SkillClips.Last().Finish);
        }
        Game.IndexArmy();
        if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UnitMotion-%s-%03d.png"),
                Reaper ? TEXT("GrimReaper") : Solo ? TEXT("DeathKnight") : Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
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
        const int32 IdleN = Motion.Poses[0].Num();
        const int32 RunEnd = IdleN + Motion.Poses[1].Num();
        const int32 TotalN = RunEnd + Motion.Poses[2].Num();
        if (N > 0)
        {
            const int32 K = N <= IdleN ? 0 : N <= RunEnd ? 1 : 2;
            const auto& Expected = Motion.Poses[K][N - 1 - (K == 0 ? 0 : K == 1 ? IdleN : RunEnd)];
            const FArtRegion* R = Table->Units.Num() == 1 ? Table->Units[0].Sprite : nullptr;
            const float ExpectedSize = FMarchPose::BaseSize * Card.AdvScale * Table->UnitPercent / 100.f;
            if (!R || R != Table->BattleFrame(Expected.Key) || !FMath::IsNearlyEqual(R->Density, Expected.Density) ||
                !FMath::IsNearlyEqual(Table->Units[0].Scale * R->Density, ExpectedSize, .0001f) ||
                !R->Opaque.Contains(true) || !FMath::IsNearlyEqual(R->EffectScale, .66f))
            {
                UE_LOG(LogTemp, Error, TEXT("Zombie preview pose failed at %d"), N);
                TestStep = -1;
                return;
            }
        }
        if (N >= TotalN)
        {
            UE_LOG(LogTemp, Display, TEXT("Zombie preview OK, %d poses at fixed form scale %.2f"), TotalN, Card.AdvScale);
            TestStep = -1;
            return;
        }
        const int32 K = N < IdleN ? 0 : N < RunEnd ? 1 : 2;
        const int32 Index = FMath::Max(0, N - (K == 0 ? 0 : K == 1 ? IdleN : RunEnd));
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
    auto Absolute = [&](FVector2D Point)
    {
        const auto& Geo = Interface->GetCachedGeometry();
        return Geo.LocalToAbsolute((Origin + Point * Ratio) * (Geo.GetLocalSize().X / Screen.X));
    };
    // Route a complete gesture between frames, including the hit test and capture in PIE.
    auto Gesture = [&](FVector2D From, FVector2D To, FKey Button = EKeys::LeftMouseButton,
                       float HoldSeconds = 0, int32 FramesAtEnd = 0)
    {
        auto& App = FSlateApplication::Get();
        const auto Widget = Interface->TakeWidget();
        const auto Window = App.FindWidgetWindow(Widget);
        if (!Window)
            return false;
        const FVector2D StartPos = Absolute(From), EndPos = Absolute(To);
        const FWidgetPath Path(Window->GetHittestGrid().GetBubblePath(StartPos, 0, false, 0));
        if (!Path.ContainsWidget(&Widget.Get()))
            return false;
        const TSet<FKey> Pressed{Button}, Released;
        auto Event = [&](FVector2D Pos, FVector2D Prev, bool Held)
        {
            if (Mobile && Button == EKeys::LeftMouseButton)
                return FPointerEvent(0u, 0u, Pos, Prev, Held ? 1.f : 0.f, Held);
            return FPointerEvent(FSlateApplication::CursorPointerIndex, Pos, Prev, Held ? Pressed : Released,
                                 Button, 0.f, FModifierKeysState());
        };
        const bool Handled = App.RoutePointerDownEvent(Path, Event(StartPos, StartPos, true)).IsEventHandled();
        PressTime -= HoldSeconds; // Simulate holding before moving within this single-frame gesture.
        if (StartPos != EndPos)
            App.RoutePointerMoveEvent(Path, Event(EndPos, StartPos, true), false);
        for (int32 I = 0; I < FramesAtEnd; ++I)
            HandleInput(1.f / 30); // Hold still under capture, without another move event.
        return App.RoutePointerUpEvent(Path, Event(EndPos, EndPos, false)).IsEventHandled() && Handled && !Down;
    };
    auto CheckBattlePan = [&]()
    {
        const FVector2D From(688, 410), To(800, 453);
        const auto Before = Table->Pan;
        const auto Anchor = Table->GroundAt(Origin + From * Ratio);
        for (const FKey& Button : {EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton})
        {
            if (!Gesture(From, To, Button)) return false;
            Configure();
            const auto After = Table->Pan;
            const auto End = Table->GroundAt(Origin + To * Ratio);
            if (After.X >= Before.X || (Table->MaxPan.Y > 0 && After.Y <= Before.Y) ||
                (!FMath::IsNearlyEqual(After.X, -Table->MaxPan.X) && !FMath::IsNearlyEqual(Anchor.X, End.X, .05)) ||
                (!FMath::IsNearlyEqual(After.Y, Table->MaxPan.Y) && !FMath::IsNearlyEqual(Anchor.Y, End.Y, .05)))
                return false;
            if (!Gesture(To, From, Button) || Table->Pan.X <= After.X ||
                (Table->MaxPan.Y > 0 && Table->Pan.Y >= After.Y))
                return false;
            Table->Focus(Before);
            Configure();
            if (Mobile) break; // The primary gesture uses touch events on mobile.
        }
        return true;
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
    auto TapKey = [](const FKey& Key, uint32 Character)
    {
        auto& App = FSlateApplication::Get();
        App.SetAllUserFocusToGameViewport();
        const FKeyEvent Event(Key, FModifierKeysState(), 0u, false, Character, 0);
        App.ProcessKeyDownEvent(Event);
        App.ProcessKeyUpEvent(Event);
    };
    auto Press = [&](A Action, int32 Index = 0, int32 InlineLink = INDEX_NONE, FKey Button = EKeys::LeftMouseButton)
    {
        for (const auto& Region : Hits)
        {
            if (Region.Action != Action || Region.Index != Index || Region.InlineLink != InlineLink)
                continue;
            const auto Center = (Region.Min + Region.Max) * .5;
            const auto Actual = HitAt(Center);
            if (Actual.Action != Action || Actual.Index != Index || Actual.InlineLink != InlineLink)
                continue;
            const bool Handled = Gesture(Center, Center, Button);
            // This fixture asserts the command result on the same line, including while time is stopped.
            if (Handled && InBattle && (Action == A::Build || Action == A::TowerChoice || Action == A::Improve ||
                                       Action == A::SellTower || Action == A::Cast || Action == A::Auto ||
                                       Action == A::ToggleCommand || Action == A::Recruit))
                Match->ApplyTestInputs(Game);
            return Handled;
        }
        return false;
    };
    auto TowerActions = [&](int32 Upgrades)
    {
        const auto* Sale = Hits.FindByPredicate([](const FZHit& R) { return R.Action == A::SellTower; });
        if (!Sale || Sale->Max.X >= UnitDetails.Bounds.Min.X ||
            HitAt((Sale->Min + Sale->Max) * .5).Action != A::SellTower) return false;
        int32 Count = 0;
        for (const auto& Hit : Hits)
        {
            if (Hit.Action == A::SellTower && &Hit != Sale) return false;
            if (Hit.Action != A::Improve) continue;
            if (Hit.Min.Y != Sale->Min.Y || Hit.Max.Y != Sale->Max.Y || Hit.Max.X >= Sale->Min.X) return false;
            ++Count;
        }
        return Count == Upgrades;
    };
    const bool Capture = FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI"));
    if (Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckReplayUI")))
    {
        bool OK = true;
        if (TestStep == 0) LeaveMatch();
        if (TestStep == 4) OK = Press(A::Replay) && ReplayLibrary;
        if (TestStep == 10 && Capture)
            FScreenshotRequest::RequestScreenshot(TEXT("ReplayLibrary.png"), true, false);
        if (TestStep == 14) OK = Press(A::ReplayPick) && Watching();
        if (TestStep == 18) OK = Press(A::ReplayHold) && ReplayHeld;
        if (TestStep == 22)
        {
            const auto* Bar = Hits.FindByPredicate([](const FZHit& Hit){ return Hit.Action == A::ReplayScrub; });
            OK = Bar && Gesture(FMath::Lerp(Bar->Min, Bar->Max, .12), (Bar->Min + Bar->Max) * .5);
        }
        if (TestStep == 23 && Match->Seeking()) return;
        if (TestStep == 24)
        {
            OK = Watching() && ReplayHeld && Game.Tick == FMath::RoundToInt(.5 * Match->Tape.Hashes.Num()) - BattleTime::Countdown;
            if (Capture) FScreenshotRequest::RequestScreenshot(TEXT("ReplayTimeline.png"), true, false);
        }
        if (TestStep == 28) OK = Press(A::ReplayJump, -5);
        if (TestStep == 29 && Match->Seeking()) return;
        if (TestStep == 30)
            OK = Game.Tick == FMath::RoundToInt(.5 * Match->Tape.Hashes.Num()) - BattleTime::Countdown - 5*BattleTime::Hz &&
                 Press(A::ReplayHold) && !ReplayHeld;
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("Replay UI failed step=%d tick=%d"), TestStep, Game.Tick);
            TestStep = -1;
        }
        else if (++TestStep == 36)
        {
            UE_LOG(LogTemp, Display, TEXT("Replay UI verified mobile=%d tick=%d"), int32(Mobile), Game.Tick);
            TestStep = -1;
        }
        return;
    }
    if (Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckResult")))
    {
        // Keep the preview's actual armies, control of the map and damage. Change only the ending.
        auto Shot = [&](const TCHAR* State)
        {
            if (Capture)
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Result-%s-%s.png"),
                    Mobile ? TEXT("Mobile") : TEXT("Desktop"), State), true, false);
        };
        bool OK = true;
        if (TestStep == 0)
        {
            OK = InBattle && Game.Winner == -2;
            Game.Tiles[Game.Castle[1]].HP = 0;
            Game.Winner = 0;
        }
        else if (TestStep == 30)
        {
            OK = Hits.Num() == 3 && !Press(A::Pause) && !Press(A::ToggleGM) &&
                 HitAt({500, 400}).Action == A::None;
            Shot(TEXT("Victory"));
        }
        else if (TestStep == 32)
        {
            Game.Tiles[Game.Castle[0]].HP = 0;
            Game.Tiles[Game.Castle[1]].HP = 458;
            Game.Winner = 1;
            Game.GMUsed = true;
        }
        else if (TestStep == 35)
            Shot(TEXT("Defeat"));
        else if (TestStep == 37)
        {
            Game.Tiles[Game.Castle[1]].HP = 0;
            Game.GMUsed = false;
            Game.Winner = -1;
        }
        else if (TestStep == 40)
            Shot(TEXT("Draw"));
        else if (TestStep == 42)
        {
            Match->Playback = true;
            Game.Tiles[Game.Castle[0]].HP = Game.Tiles[Game.Castle[1]].HP = 1250;
            Game.Tick = BattleTime::Limit;
            Game.Winner = Game.Area(0) == Game.Area(1) ? -1 : Game.Area(0) > Game.Area(1) ? 0 : 1;
        }
        else if (TestStep == 45)
        {
            OK = Hits.Num() == 3 && !Press(A::Play) && Hits.ContainsByPredicate(
                [](const FZHit& Hit) { return Hit.Action == A::ReplayRestart; });
            Shot(TEXT("Replay"));
        }
        else if (TestStep == 47)
            Match->Playback = false;
        else if (TestStep == 49)
            OK = Press(A::Play) && InBattle && Game.Winner == -2 && !Game.GMUsed;
        else if (TestStep == 51)
            OK = Press(A::Pause) && Paused;
        else if (TestStep == 53)
        {
            OK = Press(A::Pause) && !Paused;
            Game.Tiles[Game.Castle[0]].HP = 0;
            Game.Winner = 1;
        }
        else if (TestStep == 56)
            OK = Press(A::Home) && !InBattle && Pane == BattleLobby;
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame result check failed step=%d hits=%d"), TestStep, Hits.Num());
        }
        else if (TestStep == 56)
        {
            UE_LOG(LogTemp, Display, TEXT("ZGame result check OK mobile=%d"), Mobile);
        }
        TestStep = !OK || TestStep == 56 ? INDEX_NONE : TestStep + 1;
        return;
    }
    if (!Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckTitle")))
    {
        bool OK = !InBattle;
        // A key reaches the controller on the next input tick. Check each repaint, then tap the original theme.
        const int32 Count = int32(EZTitleArt::Count);
        const int32 TapStep = Mobile ? 0 : 2 * Count;
        if (TestStep <= TapStep && TestStep % 2 == 0)
        {
            const int32 Initial = FParse::Param(FCommandLine::Get(), TEXT("ZTitleClassic")) ? int32(EZTitleArt::Classic)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleDusk")) ? int32(EZTitleArt::Dusk)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleSiege")) ? int32(EZTitleArt::Siege)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleBreach")) ? int32(EZTitleArt::Breach)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleSortie")) ? int32(EZTitleArt::Sortie)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleClash")) ? int32(EZTitleArt::Clash)
                                : FParse::Param(FCommandLine::Get(), TEXT("ZTitleLegion")) ? int32(EZTitleArt::Legion)
                                : int32(EZTitleArt::Clash);
            OK &= Pane == TitlePane && int32(TitleArt) == (Initial + TestStep / 2) % Count && Hits.Num() == 1;
            OK &= LobbyProgress() == 1.f && Images.FindRef(TEXT("common/title/sortie/bar")) != nullptr;
            OK &= Images.FindRef(TEXT("common/lobby/vista")) != nullptr;
            const bool Gilded = TitleArt == EZTitleArt::Legion || TitleArt == EZTitleArt::Dusk || TitleArt == EZTitleArt::Breach;
            OK &= Images.FindRef(Gilded ? TEXT("common/title/legion/logo") : TEXT("common/title/clash/logo")) != nullptr;
            if (TitleArt == EZTitleArt::Legion)
            {
                OK &= Images.FindRef(TEXT("common/title/dusk/enter")) != nullptr;
                const TCHAR* Scene = Screen.X < Screen.Y * 1.74 ? TEXT("common/title/legion/storm_tablet")
                                   : Screen.X >= Screen.Y * 2 ? TEXT("common/title/legion/storm_wide")
                                   : TEXT("common/title/legion/storm");
                OK &= Images.FindRef(Scene) != nullptr;
            }
            if (TitleArt == EZTitleArt::Clash)
            {
                OK &= Images.FindRef(TEXT("common/title/sortie/enter")) != nullptr;
                const TCHAR* Scene = Screen.X < Screen.Y * 1.74 ? TEXT("common/title/clash/valley_tablet")
                                   : Screen.X >= Screen.Y * 2 ? TEXT("common/title/clash/valley_wide")
                                   : TEXT("common/title/clash/valley");
                OK &= Images.FindRef(Scene) != nullptr;
            }
            if (TitleArt == EZTitleArt::Legion || TitleArt == EZTitleArt::Clash)
            {
                if (Hits.Num() == 1)
                {
                    const auto Pixel = Origin + (Hits[0].Min + Hits[0].Max) * (.5 * Ratio);
                    OK &= FMath::Abs(Pixel.X - Screen.X * .5) < 1 && Pixel.Y > Screen.Y * .75;
                }
            }
            if (TitleArt == EZTitleArt::Sortie)
            {
                OK &= Images.FindRef(TEXT("common/title/sortie/enter")) != nullptr;
                const TCHAR* Scene = Screen.X < Screen.Y * 1.74 ? TEXT("common/title/sortie/road_tablet")
                                   : Screen.X >= Screen.Y * 2 ? TEXT("common/title/sortie/road_wide")
                                   : TEXT("common/title/sortie/road");
                OK &= Images.FindRef(Scene) != nullptr;
            }
            if (TitleArt == EZTitleArt::Breach)
            {
                OK &= Images.FindRef(TEXT("common/title/breach/enter")) != nullptr;
                const TCHAR* Scene = Screen.X < Screen.Y * 1.74 ? TEXT("common/title/breach/gate_tablet")
                                   : Screen.X >= Screen.Y * 2 ? TEXT("common/title/breach/gate_wide")
                                   : TEXT("common/title/breach/gate");
                OK &= Images.FindRef(Scene) != nullptr;
            }
            if (OK && TestStep < TapStep)
                TapKey(EKeys::Tab, 9);
        }
        if (TestStep == TapStep)
        {
            OK &= Pane == TitlePane && Hits.Num() == 1 && Hits[0].Action == A::Roster && Hits[0].Index == BattleLobby;
            if (OK)
            {
                const auto Center = (Hits[0].Min + Hits[0].Max) * .5;
                const auto Outside = Center * .5;
                OK = Gesture(Outside, Outside) && Pane == TitlePane &&
                     Gesture(Center, Outside) && Pane == TitlePane &&
                     Gesture(Center, Center) && Pane == BattleLobby;
            }
        }
        else if (TestStep > TapStep)
        {
            OK &= Pane == BattleLobby && Hits.ContainsByPredicate([](const FZHit& Region) { return Region.Action == A::Play; });
            for (const auto& Asset : Images)
                OK &= !Asset.Key.StartsWith(TEXT("common/title/"));
            if (OK)
                UE_LOG(LogTemp, Display, TEXT("ZGame title to lobby OK, mobile=%d, theme=%d"), Mobile, int32(TitleArt));
        }
        if (!OK)
            UE_LOG(LogTemp, Error, TEXT("ZGame title check failed at step %d, pane=%d"), TestStep, Pane);
        TestStep = OK && TestStep <= TapStep ? TestStep + 1 : INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGMGold")))
    {
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            Game.Auto = Game.RedAuto = false;
            if (Game.HandMode)
            {
                Game.Hands[0].Debt = 100;
                Game.Hands[0].HalfGold = 1;
            }
            OK = Preview && !Game.GMUsed && Press(A::ToggleGM);
            break;
        case 2:
        case 4:
        case 10:
        {
            const int32 Before = Game.Gold[0], Other = Game.Gold[1];
            const auto& Hand = Game.Hands[0];
            OK = Press(A::GMAddGold) && Game.Gold[0] == Before + 999 && Game.Gold[1] == Other &&
                 Game.GMUsed && GMPanel == EZGMPanel::Menu && EncodeProfile() == GMCheckProfile &&
                 (!Game.HandMode || (Hand.Debt == 100 && Hand.HalfGold == 1));
            break;
        }
        case 6: OK = Press(A::ToggleGM) && !Paused; break;
        case 7: GMCheckTick = Game.Tick; OK = Press(A::Pause) && Paused; break;
        case 8: OK = Press(A::ToggleGM); break;
        case 12: OK = Press(A::ToggleGM) && Paused && Game.Tick == GMCheckTick; break;
        case 13: OK = Press(A::Home) && !InBattle; break;
        case 14: OK = Press(A::ToggleGM); break;
        case 15:
            OK = !Press(A::GMAddGold) && Press(A::ToggleGM);
            if (OK) UE_LOG(LogTemp, Display, TEXT("ZGame GM gold OK mobile=%d hand=%d"), Mobile, Game.HandMode);
            break;
        }
        if (Capture && (TestStep == 1 || TestStep == 3 || TestStep == 5))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GMGold-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        if (!OK) UE_LOG(LogTemp, Error, TEXT("ZGame GM gold failed at step %d, %s"), TestStep, *Notice);
        if (!OK || ++TestStep > 15) TestStep = -1;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGMTowers")))
    {
        const int32 FirstTowerCell = Game.Castle[0] + 1, Enemy = FirstTowerCell + 2 - 4 * Game.Cols;
        const int32 Laser = Game.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetIntegerField(TEXT("id")) == 242; });
        const int32 Bone = Game.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetIntegerField(TEXT("id")) == 541; });
        auto Tap = [&](int32 Cell)
        {
            if (!Table->Centers.IsValidIndex(Cell)) return false;
            const auto Point = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
            return Gesture(Point, Point);
        };
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            Game.Auto = Game.RedAuto = false;
            OK = Press(A::ToggleGM);
            break;
        case 2: OK = Press(A::GMTowers) && Deploying(); break;
        case 4: OK = Press(A::GMTower, Laser) && GMTool == A::GMTower && GMIndex == Laser && !Game.GMUsed; break;
        case 6:
            // Four placements during countdown exceed the regular three-tower limit.
            for (int32 Cell = FirstTowerCell; Cell < FirstTowerCell + 4 && OK; ++Cell)
                OK = Tap(Cell) && Game.Tiles[Cell].Tower == Laser && Game.LaserPhase(Cell) == ETowerPhase::Charging;
            OK &= !Game.TowerStatus(0).TotalCount && !Game.TowerStatus(0, 2).Available;
            break;
        case 8: OK = Press(A::GMSide, 1) && Press(A::GMTower, Bone); break;
        case 10:
            OK = Tap(Enemy) && Game.Tiles[Enemy].Tower == Bone && Game.Tiles[Enemy].Side == 1 &&
                 Game.Tiles[Enemy].Level == 4 && Game.GMUsed && !Game.TowerStatus(1).TotalCount;
            break;
        case 13: OK = Press(A::GMTower, Bone) && GMTool == A::None && Press(A::GMBuildings); break;
        case 15: OK = Press(A::GMTowers) && GMTool == A::None; break;
        case 17:
            OK = Press(A::ToggleGM) && !Deploying() && EncodeProfile() == GMCheckProfile;
            if (OK) UE_LOG(LogTemp, Display, TEXT("ZGame GM towers OK mobile=%d hand=%d"), Mobile, Game.HandMode);
            break;
        }
        if (Capture && (TestStep == 1 || TestStep == 5 || TestStep == 7 || TestStep == 12))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GMTowers-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        if (!OK) UE_LOG(LogTemp, Error, TEXT("ZGame GM towers failed at step %d, %s"), TestStep, *Notice);
        if (!OK || ++TestStep > 17) TestStep = -1;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGMHand")))
    {
        const auto& Hand = Game.Hands[0];
        auto Shot = [&](const TCHAR* Name)
        {
            if (Capture) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GMHand-%s-%s.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), Name), true, false);
        };
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            Game.Auto = Game.RedAuto = false;
            Game.Tick = 1;
            OK = Game.HandMode && Hand.Mines() == 1 && Press(A::ToggleGM);
            break;
        case 2: Shot(TEXT("Menu")); break;
        case 4:
            OK = Press(A::GMHandTroops) && GMPanel == EZGMPanel::Hand;
            GMCheckTick = Game.Tick;
            break;
        case 6: OK = Press(A::GMHandLevel, 0); break;
        case 8: Shot(TEXT("Troops")); break;
        case 10:
            OK = Press(A::GMHandAdd, 8) && Hand.Count() == 4 && Hand.Slots[3].Card == 8 && !Hand.Slots[3].Level;
            break;
        case 12: OK = Press(A::GMHandLevel, HandRules::Breakthrough); break;
        case 14: OK = Press(A::GMHandAdd, 0) && Hand.Slots[4].Advanced(); break;
        case 16: OK = Press(A::GMHandSpecials); break;
        case 18: Shot(TEXT("Specials")); break;
        case 20: OK = Press(A::GMHandAdd, 8) && Hand.Slots[Game.HandConfig.TroopCapacity].Special == 8; break;
        case 22: OK = Press(A::GMHandCamps) && GMHandOptions().Num() == Game.Cards.Num(); break;
        case 24: Shot(TEXT("Camps")); break;
        case 26: OK = Press(A::GMHandAdd, 0) && Hand.Slots[5].IsBuilding() && Hand.Slots[5].Advanced(); break;
        case 27: OK = Press(A::GMHandMine) && Hand.Mines() == 2 && Hand.Count() == 7; break;
        case 28:
            for (int32 I = Hand.Count(); OK && I < Game.HandConfig.TroopCapacity + 1; ++I)
                OK = Press(A::GMHandAdd, 0) && Hand.Count() == I + 1;
            break;
        case 30:
        {
            const uint32 Before = Game.StateHash();
            OK = !Press(A::GMHandAdd, 0) && Game.StateHash() == Before && Game.Tick == GMCheckTick;
            const int32 Expected = FMath::Min(3, Game.HandConfig.MineQuota.Limit);
            OK &= Press(A::GMHandMine) && Hand.Mines() == Expected && Hand.Count() == Game.HandConfig.TroopCapacity + 1;
            Shot(TEXT("Full"));
            break;
        }
        case 32: OK = Press(A::ToggleGM) && GMPanel == EZGMPanel::Closed && !Paused; break;
        case 35: OK = Game.Tick > GMCheckTick && Game.GMUsed && EncodeProfile() == GMCheckProfile; Shot(TEXT("Result")); break;
        case 37: OK = Press(A::Pause) && Paused; GMCheckTick = Game.Tick; break;
        case 39: OK = Press(A::ToggleGM); break;
        case 41: OK = Press(A::GMHandTroops); break;
        case 43: OK = Press(A::GMBack) && GMPanel == EZGMPanel::Menu; break;
        case 45: OK = Press(A::ToggleGM) && Paused && Game.Tick == GMCheckTick; break;
        case 47:
            UE_LOG(LogTemp, Display, TEXT("ZGame GM hand controls OK mobile=%d"), Mobile);
            TestStep = -1;
            return;
        }
        if (!OK) UE_LOG(LogTemp, Error, TEXT("ZGame GM hand failed step=%d: %s"), TestStep, *Notice);
        if (!OK) TestStep = -1;
        else ++TestStep;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGMDeck")))
    {
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            GMCheckProfile = EncodeProfile();
            OK = Preview && Game.Army.IsEmpty() && Press(A::ToggleGM);
            break;
        case 2:
            OK = Press(A::GMSpawnDeck) && GMPanel == EZGMPanel::Closed && Game.GMUsed && Game.Army.Num() == 2 * DeckSize;
            break;
        case 4:
            GMCheckTick = Game.Tick;
            OK = Press(A::Pause) && Paused;
            break;
        case 5:
            PlayerOwner->ConsoleCommand(TEXT("GMSpawnDeck"));
            OK = Game.Tick == GMCheckTick && Paused && Game.Army.Num() == 4 * DeckSize && EncodeProfile() == GMCheckProfile;
            break;
        case 6:
            OK = Press(A::Home) && !InBattle;
            break;
        case 7:
            PlayerOwner->ConsoleCommand(TEXT("GMSpawnDeck"));
            OK = Game.Army.Num() == 4 * DeckSize && EncodeProfile() == GMCheckProfile;
            if (OK) UE_LOG(LogTemp, Display, TEXT("ZGame GM deck check OK"));
            break;
        }
        if (Capture && (TestStep == 1 || TestStep == 3))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GMDeck-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        if (!OK) UE_LOG(LogTemp, Error, TEXT("ZGame GM deck failed at step %d, %s"), TestStep, *Notice);
        if (!OK || ++TestStep > 7) TestStep = -1;
        return;
    }
    // Keep the hand scenarios separate so MSVC can optimize CheckControls.
    const auto CheckHandControls = [&]()
    {
        auto& Hand = Game.Hands[0];
        const int32 Capacity = Game.HandConfig.TotalCapacity();
        const int32 FirstSpecial = Game.HandConfig.TroopCapacity;
        auto Point = [&](int32 Token)
        {
            for (const auto& Hit : Hits)
                if (Hit.Action == A::HandCard && Hit.Index == Token) return (Hit.Min + Hit.Max) * .5;
            return FVector2D(-1, -1);
        };
        auto Shot = [&](const TCHAR* Name)
        {
            if (Capture) FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Hand-%s-%s.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), Name), true, false);
        };
        // A gesture runs between paints. Aim above the mobile card detail from the previous paint.
        const FVector2D FieldPoint(640, Mobile ? 280 : 380);
        auto SelectSpecial = [&](int32 Token)
        {
            const uint32 Before = Game.StateHash();
            if (!Press(A::HandCard, Token)) return false;
            Match->ApplyTestInputs(Game);
            return ActiveToken() == Token && Hand.Find(Token) && BattlePopup == A::None && Before == Game.StateHash();
        };
        auto CampKit = [&](int32 Id)
        {
            return Game.HandConfig.Specials.IndexOfByPredicate(
                [Id](const FSpecialCard& C) { return C.Id == Id && C.Effect == ESpecialEffect::Camp; });
        };
        bool OK = true;
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTroopView")))
        {
            auto Pitch = [&]()
            {
                FMinimalViewInfo View;
                Table->CalcCamera(0, View);
                return View.Rotation.Pitch;
            };
            auto PitchIs = [&](double Expected) { return FMath::IsNearlyEqual(Pitch(), Expected, .01); };
            auto Transitioning = [&]() { return Pitch() < -16.5 && Pitch() > -42; };
            const int32 Arrow = HandRules::TowerToken(1);
            const int32 Magic = HandRules::TowerToken(3);
            // Keep the mouse button down across rendered frames, including the automatic view change.
            auto DragTo = [&](FVector2D At, bool Held = true)
            {
                if (Mobile)
                {
                    Pointer = At;
                    PointerInput(Held);
                    return;
                }
                const auto& Geo = Interface->GetCachedGeometry();
                const FKey Button = EKeys::LeftMouseButton;
                const TSet<FKey> Pressed{Button}, Released;
                const FPointerEvent Event(FSlateApplication::CursorPointerIndex, Absolute(At), Absolute(Down ? Pointer : At),
                                          Held ? Pressed : Released, Button, 0.f, FModifierKeysState());
                if (!Held) Interface->NativeOnMouseButtonUp(Geo, Event);
                else if (!Down) Interface->NativeOnMouseButtonDown(Geo, Event);
                else Interface->NativeOnMouseMove(Geo, Event);
            };
            auto Deploy = [&](int32 Token, ESite Site = ESite::Empty)
            {
                for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
                {
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    if (!Game.CanDrop(0, Token, Cell) || HitAt(P).Action != A::Select) continue;
                    if (DraggingHand()) DragTo(P, false);
                    else if (!Gesture(P, P)) return false;
                    Match->ApplyTestInputs(Game);
                    if (Site != ESite::Empty) return Game.Tiles[Cell].Site == Site && !Hand.Find(Token);
                    return !Hand.Find(Token) && !Game.Army.IsEmpty() && Game.Army.Last().Cell == Cell;
                }
                return false;
            };
            switch (TestStep)
            {
            case 0:
                OK = !AutoPlacementView && PitchIs(-16.5);
                AutoPlacementView = true; // Exercise the opt-in camera before testing both menu toggles.
                Game.Auto = Game.RedAuto = false;
                Game.Tick = BattleTime::Hz;
                Game.Gold[0] = 999;
                SpecialPoolShownAt = -1;
                Hand = {};
                for (int32 I = 0; I < 3; ++I) Hand.Slots[I] = {I + 1, Game.Deck[0][0], 1};
                Hand.NextToken = 4;
                Hand.AddMine(INDEX_NONE);
                Hand.TowerCredits[0] = 1;
                Table->Zoom = 1.1f;
                Table->Focus({-300, 0});
                break;
            case 1:
            {
                const auto Before = Table->Pan;
                OK = CheckBattlePan();
                Table->Focus(Before);
                const auto Edge = (FVector2D(Screen.X - 2, Screen.Y * .5) - Origin) / Ratio;
                OK &= Gesture(Point(1), Edge, EKeys::LeftMouseButton, 0, 1) && Hand.Find(1) && !DraggingHand();
                const auto Step = Table->Pan - Before;
                const double Travel = Step.X * Table->ScaleAt({Before.Y, Before.X, 0}) / Ratio;
                OK &= Mobile ? Step.IsZero() : FMath::IsNearlyEqual(Travel, 1300. / 30, .01) && Step.Y == 0;
                OK &= Gesture(Point(1), Edge, EKeys::LeftMouseButton, 0, 2) && Table->Pan.Equals(Before + Step * 3, .01);
                OK &= Gesture(Point(1), Point(1) + FVector2D(12, 0), EKeys::LeftMouseButton, 0, 2) &&
                      Table->Pan.Equals(Before + Step * 3, .01);
                Table->Focus(Before);
                break;
            }
            case 2:
                DragTo(Point(1));
                DragTo(Point(2));
                break;
            case 3:
                OK = DraggingHand() && PitchIs(-16.5);
                DragTo({420, 310});
                break;
            case 4:
                OK = Transitioning() && Table->PlacementAmount() < Table->PlacementBlend;
                Shot(TEXT("TroopEntering"));
                break;
            case 5:
                if (Table->PlacementBlend < 1) return;
                OK = PitchIs(-42) && !Table->bTopDown;
                Shot(TEXT("TroopDrag"));
                if (Mobile) Table->Focus({-360, 0});
                else DragTo({46, 480}); // Card flush left, pointer still half a card inside the field.
                break;
            case 6:
                if (Mobile) break;
                OK = Table->Pan.X < -300 && DraggingHand() && PitchIs(-42);
                Shot(TEXT("HandAtLeftEdge"));
                break;
            case 7:
                TestPlacementPan = Mobile ? FVector2D(-300, 0) : Table->Pan;
                OK = Table->Pan.X < -300 && Deploy(1);
                break;
            case 8:
                OK = Transitioning() && (Mobile ? Table->Pan.X > -360 && Table->Pan.X < -300 :
                                          Table->Pan.Equals(TestPlacementPan, .01));
                Shot(TEXT("TroopReturning"));
                break;
            case 9:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && Table->Pan.Equals(TestPlacementPan, .01) && Table->Zoom == 1.1f;
                if (!Mobile)
                {
                    UE_LOG(LogTemp, Display, TEXT("ZGame left card edge pan at release=%.1f after placement=%.1f"),
                           TestPlacementPan.X, Table->Pan.X);
                    if (Table->Units.IsEmpty()) { OK = false; break; }
                    const auto& Unit = Table->Units[0];
                    // The first legal drop can end up outside the low-angle view after the tilt.
                    Table->Focus({Unit.Foot.Y, Unit.Foot.X});
                    Configure();
                    const auto Focused = Table->Pan;
                    const auto P = (Table->ProjectAt((Unit.Head + Unit.Foot) * .5) - Origin) / Ratio;
                    OK &= HitAt(P).Action == A::Soldier && Gesture(P, P, EKeys::MiddleMouseButton) &&
                          SelectedSoldier == INDEX_NONE && Table->Pan.Equals(Focused, .01);
                    Table->Focus(TestPlacementPan);
                    Configure();
                }
                Shot(TEXT("TroopPlaced"));
                break;
            case 10: OK = Press(A::HandCard, 2); break;
            case 12: OK = Transitioning() && Deploy(2); break; // Release on the visible, moving grid.
            case 14: OK = PitchIs(-16.5) && Press(A::HandCard, 4); break;
            case 16: OK = Transitioning() && Press(A::HandCard, 3); break;
            case 18: OK = Transitioning() && Press(A::HandCard, 3); break;
            case 20:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && Press(A::ViewMode);
                break;
            case 21: OK = CheckBattlePan() && Press(A::HandCard, 3); break;
            case 22:
                if (!Mobile)
                    OK = Gesture({688, 410}, {688, 410}, EKeys::MiddleMouseButton) && ActiveToken() == 3;
                break;
            case 23: OK = PitchIs(-42) && Press(A::HandCard, 3); break;
            case 25: OK = PitchIs(-42) && Table->bTopDown && Press(A::ViewMode); break;
            case 26: OK = Press(A::Pause) && Paused; break;
            case 28: Shot(TEXT("SystemOn")); break;
            case 29: OK = Press(A::ToggleAutoPlacementView) && !AutoPlacementView && Paused; break;
            case 30: Shot(TEXT("SystemOff")); break;
            case 31: OK = Press(A::Pause) && !Paused; break;
            case 32: OK = Press(A::HandCard, 4) && ActiveToken() == 4; break;
            case 33: OK = PitchIs(-16.5) && Press(A::HandCard, Arrow) && ActiveToken() == Arrow; break;
            case 34: OK = PitchIs(-16.5) && Press(A::HandCard, 3); break;
            case 35: OK = PitchIs(-16.5) && Deploy(3); break;
            case 37: OK = Press(A::Pause); break;
            case 38: OK = Press(A::ToggleAutoPlacementView) && AutoPlacementView; break;
            case 39:
                OK = Press(A::Pause);
                Hand.Slots[0] = {Hand.NextToken++, Game.Deck[0][0], 1};
                break;
            case 41: OK = Press(A::HandCard, Hand.Slots[0].Token); break;
            case 43:
                if (Table->PlacementBlend < 1) return;
                Table->Focus({-360, 0});
                OK = PitchIs(-42) && Press(A::HandCard, Hand.Slots[0].Token);
                break;
            case 44:
                // Reselect during the return. Keep the original pan until the final release.
                OK = Transitioning() && Press(A::HandCard, Hand.Slots[0].Token);
                break;
            case 45:
                OK = PitchIs(-42);
                Hand.Slots[0] = {}; // Auto-play consumed the selected deal.
                break;
            case 47:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && ActiveToken() == INDEX_NONE && Table->Pan.Equals(TestPlacementPan, .01);
                // Keep the touch fixture within both pitch limits on the narrower map 102.
                Table->Focus({Mobile ? -360. : -550., 0});
                break;
            case 48:
                DragTo(Point(Arrow));
                DragTo({420, 310});
                OK = DraggingHand() && ActiveToken() == Arrow;
                break;
            case 49:
                if (Table->PlacementBlend < 1) return;
                OK = PitchIs(-42);
                Shot(TEXT("TowerDrag"));
                if (!Mobile) DragTo({1559 - 46, 480}); // Touch the field boundary before the sidebar.
                break;
            case 50:
                TestPlacementPan = Table->Pan;
                OK = (Mobile || Table->Pan.X > -550) && Deploy(Arrow, ESite::Tower) && Hand.TowerCredits[0] == 0;
                break;
            case 51:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && Table->Pan.Equals(TestPlacementPan, .01) &&
                     Press(A::HandCard, Arrow) && ActiveToken() == INDEX_NONE;
                break;
            case 52: OK = PitchIs(-16.5) && Press(A::HandCard, 4); break;
            case 53:
                if (Table->PlacementBlend < 1) return;
                OK = PitchIs(-42);
                Shot(TEXT("MinePlacement"));
                break;
            case 54: OK = Deploy(4, ESite::Mine); break;
            case 56:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && Hand.Mines() == 0 && Table->Zoom == 1.1f;
                Hand.Slots[0] = {Hand.NextToken++, Game.Deck[0][0], 1};
                break;
            case 57:
                DragTo(Point(Hand.Slots[0].Token));
                DragTo({420, 310});
                break;
            case 58:
                OK = Transitioning();
                DragTo({Mobile ? 1288. : 1513., 480});
                break;
            case 59:
                // Cancelling back onto the source slot during the tilt also keeps the scroll.
                OK = Mobile ? Table->Pan.Equals(TestPlacementPan, .01) : Table->Pan.X > TestPlacementPan.X;
                TestPlacementPan = Table->Pan;
                DragTo(Point(Hand.Slots[0].Token), false);
                break;
            case 60:
                if (Table->PlacementBlend > 0) return;
                OK = PitchIs(-16.5) && Table->Pan.Equals(TestPlacementPan, .01) &&
                     ActiveToken() == INDEX_NONE && Hand.Slots[0].IsTroop();
                Hand.TowerCredits[2] = 1;
                break;
            case 61:
                DragTo(Point(Magic));
                DragTo(FieldPoint);
                OK = DraggingHand() && ActiveToken() == Magic;
                break;
            case 62: // Dragging the magic tower.
            case 66: // Click the arrow tower, then point at the grid.
            case 69: // Repeat with an aura and the card details still open.
            {
                if (Table->PlacementBlend < 1) return;
                const int32 Token = TestStep == 66 ? Arrow : Magic;
                // Aim at a visible buildable hex after the camera settles.
                int32 Aim = INDEX_NONE;
                double Nearest = DBL_MAX;
                for (int32 Cell = 0; Cell < Game.Tiles.Num(); ++Cell)
                {
                    if (!Game.CanDrop(0, Token, Cell)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    const double Dist = (P - FieldPoint).SizeSquared();
                    if (Dist >= Nearest || HitAt(P).Action != A::Select) continue;
                    Aim = Cell;
                    Nearest = Dist;
                }
                if (Aim == INDEX_NONE) { OK = false; break; }
                DragTo((Table->ProjectAt(Table->Centers[Aim]) - Origin) / Ratio);
                OK = HandDropCell() == Aim && ActiveToken() == Token && DraggingHand() == (TestStep == 62);
                Shot(TestStep == 62 ? TEXT("TowerAuraDrag") : Token == Arrow ? TEXT("TowerClick") : TEXT("TowerAuraClick"));
                break;
            }
            case 63:
                DragTo(Point(Magic));
                OK = DraggingHand() && HandDropCell() == INDEX_NONE;
                Shot(TEXT("TowerDragOffBoard"));
                break;
            case 64:
                DragTo(Point(Magic), false);
                OK = ActiveToken() == INDEX_NONE && Hand.TowerCredits[2] == 1;
                Hand.TowerCredits[0] = 1;
                break;
            case 65: OK = Press(A::HandCard, Arrow) && ActiveToken() == Arrow; break;
            case 68: OK = Press(A::HandCard, Magic) && ActiveToken() == Magic; break;
            case 67:
            case 70:
            {
                const int32 Cell = HandDropCell();
                DragTo(Pointer, false);
                Match->ApplyTestInputs(Game);
                OK = ActiveToken() == INDEX_NONE && Game.Tiles.IsValidIndex(Cell) &&
                     Game.Tiles[Cell].Site == ESite::Tower && Game.Tiles[Cell].Tower == Game.TowerRoot(TestStep == 67 ? 1 : 3);
                if (TestStep == 67) break;
                if (!OK) break;
                UE_LOG(LogTemp, Display, TEXT("ZGame troop view OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckDeckEdit")))
        {
            const TArray<int32> Small{0, 1, 2, 4};
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 1: OK = !Press(A::Slot, DeckSize) && Press(A::Slot, DeckSize - 1); break;
            case 2: case 3: case 4:
                OK = Press(A::RemoveCard) && EditingDeck().Num() == DeckSize + 1 - TestStep &&
                     Slot == EditingDeck().Num() - 1 && Game.Deck[0] == EditingDeck();
                break;
            case 5: OK = Press(A::Slot, 3); break;
            case 6: OK = Press(A::Slot, 4); break;
            case 7:
                OK = Press(A::RemoveCard) && EditingDeck().Num() == 5 && Notice.Contains(TEXT("史诗"));
                break;
            case 8: OK = Press(A::Slot, 3); break;
            case 9: OK = Press(A::RemoveCard) && EditingDeck() == Small; break;
            case 10: Shot(TEXT("SmallDeck")); break;
            case 11:
                OK = Press(A::RemoveCard) && EditingDeck() == Small && Notice.Contains(TEXT("至少上阵 4"));
                ApplySwap(2, 5);
                OK &= EditingDeck() == Small && Notice.Contains(TEXT("稀有"));
                ApplySwap(3, 3);
                OK &= EditingDeck() == Small && Notice.Contains(TEXT("史诗"));
                NoticeTime = 0;
                break;
            case 12: OK = Press(A::Roster, AddCardPane) && Pane == AddCardPane && Inspect == 3; break;
            case 13: Shot(TEXT("AddCard")); OK = !Press(A::Choose, 0) && Press(A::Choose, 5); break;
            case 14: OK = Press(A::AddCard) && EditingDeck().Num() == 5 && EditingDeck().Last() == 5; break;
            case 15: OK = Press(A::RemoveCard) && EditingDeck() == Small; break;
            case 16: OK = Press(A::Preset, 1); break;
            case 17: OK = Press(A::Slot, DeckSize - 1); break;
            case 18: OK = Press(A::RemoveCard) && EditingDeck().Num() == DeckSize - 1 && Game.Deck[0] == Small; break;
            case 19:
            {
                const FString Saved = EncodeProfile();
                Decks[0] = Decks[1] = Decks[2];
                DecodeProfile(Saved);
                ResetSelection(BattleLobby);
                OK = EncodeProfile() == Saved && EditingDeck() == Small && Decks[1].Num() == DeckSize - 1 && Slot == 3;
                break;
            }
            case 20: Shot(TEXT("SmallLobby")); break;
            case 21: OK = Press(A::Play) && Game.Deck[0] == Small && Game.Deck[1] == Small; break;
            case 22:
                OK = Game.Tick < 0 && !Press(A::BattleDeck) && !Press(A::Odds) && !Press(A::SpecialPool) && BattlePopup == A::None;
                Game.Tick = 1;
                break;
            case 23: OK = Press(A::Odds); break;
            case 24: Shot(TEXT("SmallOdds")); break;
            case 25: OK = Press(A::BattleDeck); break;
            case 26: Shot(TEXT("SmallBattleDeck")); OK = !Press(A::Slot, 4) && Press(A::Slot, 3) && Inspect == 4; break;
            case 27: Activate(A::Home); break;
            case 28: OK = Press(A::Preset, 2); break;
            case 29: OK = Press(A::Roster, AllCardsPane); break;
            case 30: OK = Press(A::Choose, 1); break;
            case 31: OK = Press(A::RemoveCard) && Pane == AllCardsPane && !EditingDeck().Contains(1) && Inspect == 1; break;
            case 32: OK = Press(A::AddCard) && EditingDeck().Num() == DeckSize && EditingDeck().Last() == 1; break;
            case 33: OK = Press(A::SetActive) && Press(A::Roster, BattleLobby); break;
            case 34: OK = Press(A::Play) && Game.Deck[0].Num() == DeckSize; Game.Tick = 1; break;
            case 35: OK = Press(A::Odds); break;
            case 36: Shot(TEXT("FullOdds")); break;
            case 37:
                UE_LOG(LogTemp, Display, TEXT("ZGame deck editing OK mobile=%d"), Mobile);
                TestStep = INDEX_NONE;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckLobbyStyle")))
        {
            constexpr auto Human=ECastleRace::Human, Undead=ECastleRace::Undead;
            const auto& Set=TowerPresets[0];
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2: Shot(TEXT("Hall")); break;
            case 3: OK=Press(A::LobbyTowerSlot,2); break;
            case 4: OK=Press(A::TowerPage,3); break;
            case 5: OK=Press(A::ApplyTower,4) && Set.Find(4)==2; break;
            case 6: OK=Press(A::Roster,BattleLobby); break;
            case 7: OK=Press(A::CastleMenu) && CastleMenuOpen; break;
            case 8:
                Shot(TEXT("CastleList"));
                OK=Algo::CountIf(Hits,[](const FZHit& Hit) { return Hit.Action==A::CastleRace; })==
                   FMath::Min(5,int32(UE_ARRAY_COUNT(CastleTraits::Races))) && !Press(A::Play);
                break;
            case 9: OK=Press(A::Tip,2) && CastleMenuOpen && Tip==2 && CastlePresets[0]==Human && Set.Find(4)==2; break;
            case 10: Shot(TEXT("ReadTrait")); break;
            case 11: OK=Press(A::Tip,2) && Tip==0; break;
            case 12: OK=Press(A::CastleRace,2) && !CastleMenuOpen && Tip==2 && Game.CastleRaces[0]==Undead && Game.TowerSets[0].Count()==2 &&
                      Set.Kinds[0]==1 && Set.Kinds[1]==2 && !Set.Kinds[2] && TowerPresets[1].Count()==3; break;
            case 13: Shot(TEXT("Unloaded")); break;
            case 14: OK=Press(A::TipBack) && !Tip; break;
            case 15: OK=Press(A::LobbyTowerSlot,2); break;
            case 16: OK=Press(A::TowerPage,3); break;
            case 17:
                Shot(TEXT("Locked"));
                OK=!Press(A::ApplyTower,4);
                Activate(A::ApplyTower,4);
                OK &= !Set.Kinds[2];
                NoticeTime=0;
                break;
            case 18: OK=Press(A::TowerPage,4); break;
            case 19: OK=Press(A::ApplyTower,5) && Set.Find(5)==2; break;
            case 20: OK=Press(A::Roster,BattleLobby); break;
            case 21:
            {
                const FString Saved=EncodeProfile();
                DecodeProfile(Saved.Left(Saved.Find(TEXT(" castles-v1"))));
                OK=CastlePresets[0]==Human && !Set.Kinds[2];
                DecodeProfile(Saved);
                OK &= Set.Kinds[2]==5 && CastlePresets[0]==Undead && EncodeProfile()==Saved;
                break;
            }
            case 22: Shot(TEXT("BoneTower")); break;
            case 23: OK=Press(A::CastleMenu) && CastleMenuOpen; break;
            case 24: OK=Press(A::CastleRace,1) && !CastleMenuOpen && Set.Count()==2 && Set.Find(5)<0; break;
            case 25: OK=Tip==int32(Human); Shot(TEXT("Workshop")); break;
            case 26: OK=Press(A::CastleMenu) && CastleMenuOpen && !Tip; break;
            case 27: OK=Press(A::CastleRace,2) && !CastleMenuOpen && Set.Count()==2; break;
            case 28: OK=Press(A::Preset,1) && CastlePresets[1]==Human && TowerPresets[1].Count()==3; break;
            case 29: OK=Press(A::Preset,0) && Set.Count()==2 && CastlePresets[0]==Undead; NoticeTime=0; break;
            case 30: OK=Press(A::Slot,7); break;
            case 31: Shot(TEXT("CardDeck")); break;
            case 32: OK=Press(A::Roster,AllCardsPane); break;
            case 34: Shot(TEXT("Album")); break;
            case 35: OK=Press(A::Roster,EquipmentPane); break;
            case 36: OK=Press(A::PreviewRank,4); break;
            case 37: Shot(TEXT("Rank")); break;
            case 38: OK=EquipmentSets[0].RankAt(0)==1 && Press(A::Roster,SpecialPane); break;
            case 40: Shot(TEXT("Specials")); break;
            case 41: OK=Press(A::Roster,BattleLobby); break;
            case 42: OK=Press(A::Play) && InBattle && Game.CastleRaces[0]==Undead && !Game.TowerSets[0].Kinds[2]; break;
            case 44:
                UE_LOG(LogTemp,Display,TEXT("ZGame lobby style OK mobile=%d"),Mobile);
                TestStep=INDEX_NONE;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCastles")))
        {
            switch (TestStep)
            {
            case 0:
                OK = Game.CastleRaces[0] == ECastleRace::Human && Game.CastleRaces[1] == ECastleRace::Undead &&
                     Game.HandCost(0, Hand.MineCards[0].Token) == 48;
                Game.Auto = Game.RedAuto = false;
                while (Game.Tick < BattleTime::Hz && OK) OK = Match->Step(Game);
                SpecialPoolShownAt = SpecialPoolExitAt = -1;
                break;
            case 2: OK = Press(A::Center); break;
            case 5: Shot(TEXT("HumanCastle")); break;
            case 6: Activate(A::Home); break;
            case 8: Shot(TEXT("HumanLobby")); break;
            case 9: OK = Press(A::Preset, 1); break;
            case 10: OK = Press(A::CastleMenu) && CastleMenuOpen; break;
            case 11:
                OK = Press(A::CastleRace, int32(ECastleRace::Undead)) &&
                     CastlePresets[1] == ECastleRace::Undead && Game.CastleRaces[0] == ECastleRace::Human;
                break;
            case 13: OK = Press(A::SetActive); break;
            case 14:
            {
                const auto Saved = EncodeProfile();
                DecodeProfile(Saved.Left(Saved.Find(TEXT(" castles-v1"))));
                OK = CastlePresets[1] == ECastleRace::Human;
                DecodeProfile(Saved);
                OK &= CastlePresets[0] == ECastleRace::Human && CastlePresets[1] == ECastleRace::Undead &&
                      ActivePreset == 1 && EncodeProfile() == Saved;
                NoticeTime = 0;
                break;
            }
            case 16: Shot(TEXT("UndeadLobby")); break;
            case 17: OK = Press(A::CastleMenu) && CastleMenuOpen; break;
            case 18:
            {
                const FVector2D Outside(Mobile ? 1150 : 1650, Mobile ? 675 : 970);
                OK = CastleMenuOpen && Gesture(Outside,Outside) && !CastleMenuOpen && !InBattle &&
                     CastlePresets[1] == ECastleRace::Undead;
                break;
            }
            case 19: OK = Press(A::CastleMenu) && CastleMenuOpen; break;
            case 20: OK = Press(A::CastleRace,2) && !CastleMenuOpen && !Tip; break;
            case 21: OK = Press(A::CastleMenu) && CastleMenuOpen; break;
            case 22: TapKey(EKeys::Escape,27); break;
            case 24: OK = !CastleMenuOpen && !InBattle && CastlePresets[1] == ECastleRace::Undead; break;
            case 25:
                OK = Press(A::Play) && Game.CastleRaces[0] == ECastleRace::Undead &&
                     Game.CastleRaces[1] == ECastleRace::Human && Game.HandCost(0, Hand.MineCards[0].Token) == 60;
                Game.Auto = Game.RedAuto = false;
                while (Game.Tick < CastleTraits::CampInterval + 3 * BattleTime::Hz && OK) OK = Match->Step(Game);
                break;
            case 27:
                OK = Press(A::Center) && Game.Tiles.ContainsByPredicate([](const FTile& T) { return T.CastleCamp(); }) &&
                     !Game.Army.IsEmpty();
                break;
            case 35: Shot(TEXT("UndeadCastle")); break;
            case 37: Selected = Game.Tiles.IndexOfByPredicate([](const FTile& T) { return T.CastleCamp(); }); break;
            case 40: Shot(TEXT("SkeletonCamp")); break;
            case 41:
                UE_LOG(LogTemp, Display, TEXT("ZGame castle controls OK mobile=%d"), Mobile);
                TestStep = INDEX_NONE;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerScroll")))
        {
            const auto ListCenter = (Candidates.Bounds.Min + Candidates.Bounds.Max) * .5;
            const FVector2D DragDistance(0, 80);
            const int32 LastRoute = Game.TowerRoutes.Num() - 1;
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2: OK = Press(A::Roster, 2) && Pane == 2; break;
            case 4:
                Shot(TEXT("TowerScrollTop"));
                OK = Candidates.Offset == 0 && ScrollAt(ListCenter) == &Candidates && Press(A::TowerSlot, 1);
                break;
            case 6:
                OK = Gesture(ListCenter + DragDistance, ListCenter - DragDistance) &&
                    Candidates.Offset == Candidates.MaxOffset && TowerPage == 0 && ChosenTowerSlot == 1;
                break;
            case 8: OK = Press(A::TowerPage, LastRoute) && TowerPage == LastRoute && ChosenTowerSlot == 1; break;
            case 10: Shot(TEXT("TowerScrollBottom")); break;
            case 11:
                Pointer = ListCenter;
                Wheel(-1);
                OK = Candidates.Offset == 0 && TowerPage == LastRoute;
                break;
            case 12:
                OK = Trackpad(ListCenter, {0,-15}) && Candidates.Offset > 0 &&
                    Candidates.Offset < Candidates.MaxOffset && TowerPage == LastRoute;
                break;
            case 14:
                OK = Gesture(ListCenter - DragDistance, ListCenter + DragDistance) &&
                    Candidates.Offset == 0 && TowerPage == LastRoute;
                break;
            case 16:
                OK = Press(A::TowerPage, LastRoute) && FMath::IsNearlyEqual(Candidates.Offset, Candidates.MaxOffset, .1f);
                break;
            case 18:
                UE_LOG(LogTemp, Display, TEXT("ZGame tower scroll OK mobile=%d"), Mobile);
                TestStep = INDEX_NONE;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerDetails")))
        {
            // Two overview frames per route, then click, capture and verify each configured form.
            int32 Frame = TestStep - 4, RouteIndex = 0;
            while (Game.TowerRoutes.IsValidIndex(RouteIndex))
            {
                const int32 Duration = 2 + 3 * (3 + Game.TowerRoutes[RouteIndex].Branches.Num()) +
                    (Game.TowerRoutes[RouteIndex].Kind == 5 ? 6 : 0);
                if (Frame < Duration) break;
                Frame -= Duration;
                ++RouteIndex;
            }
            if (!TestStep) Activate(A::Home);
            else if (TestStep == 2) OK = Press(A::Roster, 2) && Pane == 2 && TowerForm == INDEX_NONE;
            else if (!Game.TowerRoutes.IsValidIndex(RouteIndex))
            {
                UE_LOG(LogTemp, Display, TEXT("ZGame tower details OK mobile=%d forms=%d"), Mobile, Game.Towers.Num());
                TestStep = INDEX_NONE;
                return;
            }
            else if (Frame >= 0)
            {
                const auto& Route = Game.TowerRoutes[RouteIndex];
                const int32 LinkFrame = Frame - 2 - 3 * (3 + Route.Branches.Num());
                if (Frame == 0)
                    OK = Press(A::TowerPage, RouteIndex) && TowerForm == INDEX_NONE;
                else if (Frame == 1)
                {
                    OK = Algo::CountIf(Hits, [](const FZHit& H) { return H.Action == A::EditAI; }) ==
                         (Game.TowerStats[Route.Base].Portal() ? 0 : 1);
                    Shot(*FString::Printf(TEXT("TowerOverview%d"), Route.Kind));
                }
                else if (LinkFrame >= 0)
                {
                    const int32 Key = LinkFrame < 3 ? 3068 : 3069;
                    if (LinkFrame % 3 == 0)
                        OK = Press(A::Tip, Key, 0) && Tip == Key && TipInlineLink == 0;
                    else if (LinkFrame % 3 == 1)
                    {
                        OK = Tip == Key && Hits.ContainsByPredicate([](const FZHit& H) { return H.Action == A::TipBack; });
                        Shot(Key == 3068 ? TEXT("TowerAging") : TEXT("TowerFear"));
                    }
                    else OK = Press(A::TipBack) && !Tip;
                }
                else
                {
                    const int32 BaseForms[] = {Route.Base, Route.Second, Route.Third};
                    const int32 Node = (Frame - 2) / 3;
                    const int32 At = Node < 3 ? BaseForms[Node] : Route.Branches[Node - 3];
                    if ((Frame - 2) % 3 == 0)
                        OK = Press(A::InspectTower, At) && TowerForm == At;
                    else if ((Frame - 2) % 3 == 1)
                    {
                        OK = TowerForm == At && ChosenTowerSlot == INDEX_NONE &&
                             Algo::CountIf(Hits, [](const FZHit& H) { return H.Action == A::InspectTower; }) == 3 + Route.Branches.Num() &&
                             Algo::CountIf(Hits, [](const FZHit& H) { return H.Action == A::TowerSlot; }) == HandRules::MaxTowerSlots;
                        Shot(*FString::Printf(TEXT("TowerInfo%d"), Game.Towers[At]->GetIntegerField(TEXT("id"))));
                    }
                    else
                        OK = TowerForm == At && TowerPage == RouteIndex && TowerPresets[0].Count() == 3;
                }
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerGuide")))
        {
            // Click every visible route, then replace and restore one of the preset slots.
            if (!TestStep) Activate(A::Home);
            else if (TestStep == 2) OK = Press(A::Roster, 2) && Pane == 2;
            else if (TestStep >= 4 && TestStep < 19)
            {
                const int32 Index = (TestStep - 4) / 3;
                if ((TestStep-4) % 3 == 0) OK = Press(A::TowerPage, Index) && TowerPage == Index;
                if ((TestStep-4) % 3 == 2) Shot(*FString::Printf(TEXT("TowerGuide%d"), Index+1));
            }
            else if (TestStep == 19) OK = Press(A::TowerSlot, 1) && ChosenTowerSlot == 1 && TowerPresets[0].Kinds[1] == 2;
            else if (TestStep == 20) OK = Press(A::TowerPage, 3) && TowerPresets[0].Count() == 3;
            else if (TestStep == 22) Shot(TEXT("TowerPending"));
            else if (TestStep == 23) OK = Press(A::InspectTower, Game.TowerRoutes[3].Branches[0]);
            else if (TestStep == 25) OK = Press(A::InspectTower, Game.TowerRoutes[3].Branches[1]);
            else if (TestStep == 27) OK = TowerForm == Game.TowerRoutes[3].Branches[1] && ChosenTowerSlot == 1;
            else if (TestStep == 29) OK = Press(A::ApplyTower, 4) && ChosenTowerSlot == INDEX_NONE &&
                Game.TowerSets[0].Kinds[1] == 4 && TowerPresets[0].Kinds[0] == 1 && TowerPresets[0].Kinds[1] == 4 &&
                TowerPresets[0].Kinds[2] == 3 && TowerPresets[1].Kinds[1] == 2;
            else if (TestStep == 31) Shot(TEXT("TowerGuideEquipped"));
            else if (TestStep == 32) OK = Press(A::TowerSlot, 2);
            else if (TestStep == 34) OK = Press(A::ApplyTower, 4) && TowerPresets[0].Kinds[1] == 3 &&
                TowerPresets[0].Kinds[2] == 4 && Game.ValidTowers(TowerPresets[0]);
            else if (TestStep == 36) OK = Press(A::TowerSlot, 0);
            else if (TestStep == 38) OK = Press(A::TowerSlot, 0) && ChosenTowerSlot == INDEX_NONE;
            else if (TestStep == 39) OK = Press(A::TowerSlot, 1);
            else if (TestStep == 40) OK = Press(A::Preset, 1) && ChosenTowerSlot == INDEX_NONE && TowerPresets[1].Kinds[1] == 2;
            else if (TestStep == 42) OK = Press(A::Roster, BattleLobby);
            else if (TestStep == 44) Shot(TEXT("TowerLobbyPreview"));
            else if (TestStep == 46) OK = Press(A::LobbyTowerSlot, 2) && Pane == 2 && Preset == 1 &&
                ChosenTowerSlot == 2 && Game.TowerRoutes[TowerPage].Kind == 3;
            else if (TestStep == 47) OK = Press(A::Roster, BattleLobby);
            else if (TestStep == 48) OK = Press(A::Preset, 0);
            else if (TestStep == 50) Shot(TEXT("TowerLobby"));
            else if (TestStep == 51) OK = Press(A::LobbyTowerSlot, 2) && Pane == 2 && Preset == ActivePreset &&
                ChosenTowerSlot == 2 && Game.TowerRoutes[TowerPage].Kind == 4;
            else if (TestStep == 53)
            {
                UE_LOG(LogTemp, Display, TEXT("ZGame tower guide controls OK mobile=%d"), Mobile);
                TestStep = INDEX_NONE;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckRecruit")))
        {
            const auto& Rules = Game.HandConfig;
            switch (TestStep)
            {
            case 0:
                Game.Auto = Game.RedAuto = false;
                // Hold the last locked tick across layout, click and capture frames.
                Speed = 0;
                SpecialPoolShownAt = -1;
                Game.Tick = Rules.RecruitUnlock - 1;
                Game.Gold[0] = Rules.RecruitCost + 100;
                break;
            case 2:
                Shot(TEXT("RecruitLocked"));
                OK = Press(A::Recruit) && Game.Gold[0] == Rules.RecruitCost + 100;
                break;
            case 4: Game.Tick = Rules.RecruitUnlock; NoticeTime = 0; break;
            case 6: Shot(TEXT("RecruitReady")); break;
            case 8:
                OK = Press(A::Recruit) && Game.Gold[0] == 100 && Hand.Count() == Rules.Opening + 1 &&
                     Hand.Slots[Rules.Opening].IsTroop() && Hand.RecruitReady == Game.Tick + Rules.RecruitCooldown;
                break;
            case 10: Shot(TEXT("RecruitCooldown")); break;
            case 12: OK = Press(A::Recruit) && Game.Gold[0] == 100 && Hand.Count() == Rules.Opening + 1; break;
            case 14:
                UE_LOG(LogTemp, Display, TEXT("ZGame recruit controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckNeutralCamp")))
        {
            const bool Judge = FParse::Param(FCommandLine::Get(), TEXT("ZArbiter"));
            const bool Sequence = Judge && FParse::Param(FCommandLine::Get(), TEXT("ZArbiterSequence"));
            const int32 Kit = CampKit(13);
            const auto SummonIndex = [&](int32 Id)
            {
                return Game.HandConfig.Specials.IndexOfByPredicate([Id](const FSpecialCard& R) { return R.Id == Id; });
            };
            const int32 Summon = SummonIndex(Judge ? 59 : 41);
            // Keep the live spawn clock for a side-by-side capture through the first wave.
            if (Sequence && TestStep >= 19)
            {
                const int32 Frame = TestStep - 19;
                if (Frame < 360)
                {
                    if (Capture && (Table->Scenic || Frame == 50 || Frame == 305 || Frame == 325))
                        Shot(*FString::Printf(TEXT("ArbiterCamp-%03d"), Frame));
                    ++TestStep;
                    return;
                }
                const bool Spawned = Game.Army.ContainsByPredicate([&](const FSoldier& U)
                    { return U.Side == NeutralSide && U.Home != INDEX_NONE && Game.Cards[U.Card].Id == 2012; });
                if (Spawned) { UE_LOG(LogTemp, Display, TEXT("ZGame arbiter camp sequence OK")); }
                else { UE_LOG(LogTemp, Error, TEXT("Missing arbiter from the altar")); }
                TestStep = INDEX_NONE;
                return;
            }
            switch (TestStep)
            {
            case 0:
                if (Kit < 0 || Summon < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.Tick = BattleTime::Hz; // Inspect the badges after the deal animation.
                SpecialPoolShownAt = -1;
                Game.SpecialPool = {Kit, Summon};
                GMCheckProfile = EncodeProfile();
                Hand = {};
                Hand.Slots[FirstSpecial] = {1, INDEX_NONE, 0, INDEX_NONE, false, Kit};
                Hand.Slots[FirstSpecial + 1] = {2, INDEX_NONE, 0, INDEX_NONE, false, Summon};
                Hand.NextToken = 5; // Reserve tokens 3 and 4 for the second pair.
                break;
            case 1:
                Pointer = Point(1);
                PointerInput(true);
                Pointer = Point(2);
                PointerInput(true);
                break;
            case 2:
                OK = DraggingHand() && ActiveToken() == 1 && Hand.Count() == 2;
                Shot(TEXT("LegendaryDrag"));
                break;
            case 3:
                CancelPointer();
                OK = Press(A::HandCard, Mobile ? 2 : 1);
                break;
            case 5: Shot(TEXT("LegendarySelect")); break;
            case 7:
                OK = Press(A::HandCard, Mobile ? 1 : 2);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Index(5) == 0 && Hand.Find(5)->IsBuilding() && Game.Army.IsEmpty();
                Hand.Slots[FirstSpecial] = {3, INDEX_NONE, 0, INDEX_NONE, false, Kit};
                Hand.Slots[FirstSpecial + 1] = {4, INDEX_NONE, 0, INDEX_NONE, false, Sequence ? SummonIndex(41) : Summon};
                break;
            case 10:
                OK = Mobile ? Gesture(Point(3), Point(4)) : Gesture(Point(4), Point(3));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Index(6) == 1 && Hand.Find(6)->Advanced() && Hand.Count() == 2;
                break;
            case 14: OK = Press(A::HandCard, 5) && UnitInspection().HandCard == Hand.Find(5); break;
            case 16: Shot(TEXT("NeutralCampDetail")); break;
            case 18:
            {
                OK = false;
                double Best = MAX_dbl;
                int32 At = INDEX_NONE;
                FVector2D Target = FVector2D::ZeroVector;
                for (int32 Cell = 0; Cell < Game.Tiles.Num(); ++Cell)
                {
                    if (!Game.CanDrop(0, 5, Cell) || Game.Distance(Cell, Game.Castle[0]) <= 2) continue;
                    if (Sequence && (Cell % Game.Cols == 0 || !Game.CanDrop(0, 6, Cell - 1))) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    const double D = (P - FVector2D(Mobile ? 720 : 860, Mobile ? 340 : 430)).Size();
                    if (D >= Best || HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                    Best = D;
                    At = Cell;
                    Target = P;
                }
                if (At < 0) break;
                OK = Gesture(Point(5), Target);
                Match->ApplyTestInputs(Game);
                const auto& T = Game.Tiles[At];
                OK &= T.TemporaryCamp() && Game.Cards[T.Card].Id == (Judge ? 2012 : 2011) && !Hand.Find(5);
                if (OK && Sequence)
                {
                    const int32 Beside = At - 1;
                    OK = Game.PlayCard(0, 6, Beside).IsEmpty();
                    if (Table->bTopDown)
                    {
                        const int32 Rear = Game.Tiles[At].Adjacent.IndexOfByPredicate([&](int32 Cell)
                        {
                            const auto Delta = Table->Centers[Cell] - Table->Centers[At];
                            return Delta.X > 0 && Delta.Y < 0;
                        });
                        const int32 Manor = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2005; });
                        Game.Gold[0] = 1000;
                        OK &= Rear >= 0 && DeployTestCamp(Game, 0, Game.Tiles[At].Adjacent[Rear], Manor, false).IsEmpty();
                    }
                    const FVector Mid = (Table->Centers[At] + Table->Centers[Beside]) * .5;
                    Table->Scenic = !Mobile && FParse::Param(FCommandLine::Get(), TEXT("ZAltarClose"));
                    Table->Zoom = Table->Scenic ? 3.1f : 1.f;
                    Table->Pan = {Mid.Y, Mid.X + (Table->Scenic ? 45. : 0.)};
                }
                break;
            }
            case 47: Shot(TEXT("NeutralCampBuilt")); break;
            case 49:
                for (int32 I = 0; I < 240 + Game.HandConfig.CampBuildTicks && Game.Army.IsEmpty() && OK; ++I) OK = Match->Step(Game);
                OK &= Game.Winner == -2 && Game.Army.Num() == 1 && Game.Army[0].Side == NeutralSide &&
                      Game.Cards[Game.Army[0].Card].Id == (Judge ? 2012 : 2011) &&
                      Game.Tiles.IsValidIndex(Game.Army[0].Home) && Game.Tiles[Game.Army[0].Home].TemporaryCamp() &&
                      EncodeProfile() == GMCheckProfile;
                break;
            case 55: Shot(TEXT("NeutralCampSpawn")); break;
            case 58:
                UE_LOG(LogTemp, Display, TEXT("ZGame neutral camp controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTerrainHand")))
        {
            const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols / 2;
            const int32 Cells[] = {Center - 3, Center, Center + 3};
            const int32 Grounds[] = {104, 103, 101};
            switch (TestStep)
            {
            case 0:
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1;
                Table->Focus({0, 0});
                Hand = {};
                Game.SpecialPool.Reset();
                for (int32 Id : {60, 61, 62})
                {
                    const auto& Cards = Game.HandConfig.Specials;
                    const int32 Index = Cards.IndexOfByPredicate([Id](const FSpecialCard& R) { return R.Id == Id; });
                    if (Index < 0 || !Image(Cards[Index].Icon)) { OK = false; break; }
                    const int32 N = Game.SpecialPool.Add(Index);
                    Hand.Slots[FirstSpecial + N] = {1 + N, INDEX_NONE, 0, INDEX_NONE, false, Index};
                }
                Hand.NextToken = 4;
                break;
            case 5: OK = SelectSpecial(1); break;
            case 8: Shot(TEXT("TerrainDetail")); break;
            case 12:
            case 24:
            case 36:
            {
                const int32 N = TestStep / 12 - 1;
                const auto P = (Table->ProjectAt(Table->Centers[Cells[N]]) - Origin) / Ratio;
                OK = Gesture(N ? Point(N + 1) : P, P);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(N + 1) && Game.Tiles[Cells[N]].Terrain == Grounds[N];
                break;
            }
            case 55:
                OK = Table->Centers[Cells[0]].Z > 0 && Table->Centers[Cells[1]].Z == Table->Centers[Cells[2]].Z;
                if (!FParse::Param(FCommandLine::Get(), TEXT("ZTerrainFlashFrames"))) Shot(TEXT("TerrainCards"));
                break;
            case 58:
                UE_LOG(LogTemp, Display, TEXT("ZGame terrain hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
            if (TestStep >= 10 && TestStep <= 55 && FParse::Param(FCommandLine::Get(), TEXT("ZTerrainFlashFrames")))
                Shot(*FString::Printf(TEXT("TerrainFlash-%03d"), TestStep));
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCastleTransfer")))
        {
            // Map 101, 30 FPS. Aim with real taps on the contested hex beside the red castle.
            const int32 Castle = Game.Castle[1], From = Castle - 1, To = Castle - 5;
            auto TapHex = [&](int32 Cell)
            {
                const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                const bool Pressed = Gesture(P, P);
                Match->ApplyTestInputs(Game);
                return Pressed;
            };
            switch (TestStep)
            {
            case 0:
            {
                if (Game.MapId != 101) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1;
                Hand = {};
                Game.SpecialPool.Reset();
                for (int32 Id : {55, 57})
                {
                    const int32 Index = Game.HandConfig.Specials.IndexOfByPredicate(
                        [Id](const FSpecialCard& R) { return R.Id == Id; });
                    if (Index < 0) { OK = false; break; }
                    const int32 PoolSlot = Game.SpecialPool.Add(Index);
                    Hand.Slots[FirstSpecial + PoolSlot] = {1 + PoolSlot, INDEX_NONE, 0, INDEX_NONE, false, Index};
                }
                Hand.NextToken = 3;
                const auto At = Table->Centers[(From + To) / 2];
                Table->Focus({At.Y, At.X});
                Game.Tiles[Castle].Cooldown = 300;
                for (int32 Side : {0, 1})
                {
                    const int32 Card = Game.Cards.IndexOfByPredicate([Side](const FCard& C)
                        { return C.Id == (Side ? 2001 : 1001); });
                    OK &= Game.GMSpawn(Side, From, Card, false).IsEmpty();
                    if (Side) OK &= Game.GMSpawn(Side, To, Card, false).IsEmpty();
                }
                for (auto& U : Game.Army) U.CastingUntil = 300;
                break;
            }
            case 5: OK = SelectSpecial(1); break;
            case 12: OK = TapHex(From) && FirstChoice(1) == From; break;
            case 20: OK = TapHex(To) && !Hand.Find(1) && Game.RuleEffects.Num() == 1; break;
            case 50: OK = Game.Army[0].Cell == From && Game.Teleports.IsEmpty(); break;
            case 85:
                OK = Game.Teleports.Num() == 2 && Game.Army[0].Cell == To && Game.Army[1].Cell == To &&
                     Game.Army[2].Cell == To && Game.Army[2].TeleportedAt == INDEX_NONE;
                break;
            case 105: OK = SelectSpecial(2); break;
            case 115: OK = TapHex(From) && !Hand.Find(2) && Game.DropLocked(Castle, Game.Tick); break;
            case 140:
                UE_LOG(LogTemp, Display, TEXT("ZGame castle transfer controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ZTransferFrames")))
                Shot(*FString::Printf(TEXT("CastleTransfer-%03d"), TestStep));
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckRuleHand")))
        {
            auto Drop = [&](int32 Token, A Type, int32 Id)
            {
                DropHand(Token, FZHit{{}, {}, Type, Id});
                Match->ApplyTestInputs(Game);
            };
            switch (TestStep)
            {
            case 0:
            {
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1;
                Table->Focus({0, 0});
                Hand = {};
                Game.SpecialPool.Reset();
                const int32 Foot = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
                if (Foot < 0) { OK = false; break; }
                Hand.Slots[0] = {1, Foot, 3};
                int32 N = 0;
                for (int32 Id : {51, 55, 56, 57, 58})
                {
                    const int32 I = Game.HandConfig.Specials.IndexOfByPredicate([Id](const FSpecialCard& R) { return R.Id == Id; });
                    if (I < 0) { OK = false; break; }
                    Game.SpecialPool.Add(I);
                    Hand.Slots[FirstSpecial + N] = {N + 2, INDEX_NONE, 0, INDEX_NONE, false, I};
                    ++N;
                }
                Hand.NextToken = 7;
                break;
            }
            case 3:
            {
                const auto& Swap = Game.HandConfig.Specials[Game.SpecialPool[1]];
                double Best = MAX_dbl;
                int32 At = INDEX_NONE;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    if (!Game.CanRuleCell(0, Swap, I) || !Game.CanDrop(0, 1, I)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[I]) - Origin) / Ratio;
                    const double D = (P - FVector2D(Mobile ? 650 : 790, Mobile ? 340 : 430)).Size();
                    if (D < Best) { Best = D; At = I; }
                }
                if (At == INDEX_NONE) { OK = false; break; }
                for (int32 Side : {0, 1})
                {
                    OK &= Game.GMSpawn(Side, At, Hand.Slots[0].Card, false).IsEmpty();
                    Game.Army.Last().HandStars = Side ? 3 : 2;
                    Game.Army.Last().CastingUntil = 300;
                }
                break;
            }
            case 5: OK = SelectSpecial(4); break;
            case 6: Shot(TEXT("LifeLinkDetail")); break;
            case 7:
                Drop(4, A::Select, Game.Army[0].Cell);
                OK = !Hand.Find(4) && Game.RuleEffects.Num() == 1 &&
                     Game.RuleEffects[0].HasLink(Game.Army[0].Serial) && Game.RuleEffects[0].HasLink(Game.Army[1].Serial);
                break;
            case 9: Shot(TEXT("LifeLink")); break;
            case 11: OK = SelectSpecial(2); break;
            case 13:
                Drop(2, A::Select, Game.Army[0].Cell);
                OK = !Hand.Find(2) && Game.RuleEffects.Last().PendingNote();
                break;
            case 15:
                Pointer = (Table->ProjectAt(Table->Centers[Game.Army[0].Cell]) - Origin) / Ratio;
                Drop(1, A::Select, Game.Army[0].Cell);
                OK = !Hand.Find(1) && Game.RuleEffects.Last().First == 3;
                if (OK) Game.Army.Last().CastingUntil = 300;
                break;
            case 17: OK = SelectSpecial(3); break;
            case 18: Shot(TEXT("TransferDetail")); break;
            case 19:
                Drop(3, A::Select, Game.Army[0].Cell);
                OK = FirstChoice(3) == Game.Army[0].Cell;
                break;
            case 21:
            {
                const int32 From = FirstChoice(3);
                const auto& Swap = Game.HandConfig.Specials[Game.SpecialPool[1]];
                int32 Dest = INDEX_NONE;
                double Best = MAX_dbl;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    if (!Game.CanRuleCell(0, Swap, From, I) || !Game.Tiles[I].CanStand(0, false) ||
                        Game.Tiles[I].Terrain || Game.Distance(From, I) < 4) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[I]) - Origin) / Ratio;
                    const double D = (P - FVector2D(Mobile ? 1030 : 1320, Mobile ? 250 : 310)).Size();
                    if (D < Best) { Best = D; Dest = I; }
                }
                if (Dest < 0) { OK = false; break; }
                Drop(3, A::Select, Dest);
                OK = !Hand.Find(3) && Game.RuleEffects.Num() == 3;
                break;
            }
            case 24: Shot(TEXT("RuleWarning")); break;
            case 27: Drop(6, A::Select, Game.Army[0].Cell); OK = !Hand.Find(6); break;
            case 29: Drop(5, A::Select, Game.Army[0].Cell); OK = !Hand.Find(5); break;
            case 55:
                OK = Game.Army.Num() == 3 && Game.RuleEffects.Num() == 5 && Game.Teleports.IsEmpty();
                Shot(TEXT("TransferCharge"));
                break;
            case 85:
                OK = Game.Army.Num() == 3 && Game.RuleEffects.Num() == 4 && Game.Teleports.Num() == 3 &&
                     Game.Teleports[0].Formation && Game.Army[0].Cell == Game.Teleports[0].To;
                Shot(TEXT("TransferRelease"));
                break;
            case 91:
                Shot(TEXT("RuleField"));
                break;
            case 97:
            {
                const int32 Start = Game.Army[0].Cell;
                int32 Dest = INDEX_NONE;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                    if (Game.Distance(Start, I) == 2 && Game.Tiles[I].CanStand(1, false) && !Game.Tiles[I].Terrain &&
                        (Dest < 0 || Table->Centers[I].Y < Table->Centers[Dest].Y)) Dest = I;
                if (Dest < 0) { OK = false; break; }
                Game.Army[1].Cell = Dest;
                Game.Army[1].TeleportedAt = Game.Tick;
                Game.IndexArmy();
                break;
            }
            case 102:
                OK = Game.RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
                    { return R.HasLink(Game.Army[0].Serial) && R.HasLink(Game.Army[1].Serial); });
                Shot(TEXT("LifeLinkRange"));
                break;
            case 105:
                UE_LOG(LogTemp, Display, TEXT("ZGame rule hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckNeutralHand")))
        {
            const bool Judge = FParse::Param(FCommandLine::Get(), TEXT("ZArbiter"));
            // Record a full trial in real battle time, without the keyframe jumps below.
            if (Judge && TestStep >= 8 && FParse::Param(FCommandLine::Get(), TEXT("ZArbiterSequence")))
            {
                if (TestStep < 164)
                {
                    Shot(*FString::Printf(TEXT("Arbiter-%03d"), TestStep - 8));
                    ++TestStep;
                    return;
                }
                const bool Exchanged = Game.ScaleTrials.Num() == 1 && Game.ScaleTrials[0].Judged.Num() == 2 &&
                    Game.Army.Num() == 3 && Game.Army[1].HP > Game.Army[2].HP;
                if (Exchanged) { UE_LOG(LogTemp, Display, TEXT("ZGame arbiter sequence OK")); }
                else { UE_LOG(LogTemp, Error, TEXT("ZGame arbiter sequence missed exchange")); }
                TestStep = -1;
                return;
            }
            const int32 Index = Game.HandConfig.Specials.IndexOfByPredicate(
                [Judge](const FSpecialCard& R) { return R.Id == (Judge ? 59 : 41); });
            switch (TestStep)
            {
            case 0:
                if (Index < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1;
                Hand = {};
                Game.SpecialPool = {Index};
                Hand.Slots[FirstSpecial] = {1, INDEX_NONE, 0, INDEX_NONE, false, Index};
                Hand.NextToken = 2;
                GMCheckProfile = EncodeProfile();
                Table->Focus({0, 0});
                break;
            case 3: OK = Press(A::HandCard, 1) && ActiveToken() == 1 && Hand.Find(1); break;
            case 5: Shot(Judge ? TEXT("ArbiterDetail") : TEXT("ReaperDetail")); break;
            case 7:
            {
                // Show the entire seal on desktop and exercise clipping at the back row on mobile.
                const FVector2D Aim = Mobile ? FVector2D(650, 340) : FVector2D(790, Judge && !Table->bTopDown ? 545 : 430);
                int32 Cell = INDEX_NONE;
                FVector2D Target = FVector2D::ZeroVector;
                double Best = MAX_dbl;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    if (!Game.CanSummonNeutral(0, Game.HandConfig.Specials[Index], I)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[I]) - Origin) / Ratio;
                    const double D = (P - Aim).Size();
                    if (D < Best && HitAt(P).Action == A::Select && Table->Pick(P * Ratio + Origin) == I)
                    {
                        Best = D;
                        Cell = I;
                        Target = P;
                    }
                }
                OK = Cell >= 0 && Gesture(Mobile ? Point(1) : Target, Target);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(1) && Game.Army.Num() == 1 && Game.Army[0].Cell == Cell &&
                      Game.Army[0].Side == NeutralSide && EncodeProfile() == GMCheckProfile;
                if (OK && Judge)
                {
                    const int32 Foot = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
                    const auto& Ring = Game.Tiles[Cell].Adjacent;
                    if (Foot < 0 || Ring.Num() < 2) { OK = false; break; }
                    for (int32 Side : {0, 1})
                    {
                        OK &= Game.GMSpawn(Side, Side ? Ring.Last() : Ring[0], Foot, false).IsEmpty();
                        auto& U = Game.Army.Last();
                        U.Frost.FrozenAt = Game.Tick;
                        U.Frost.Until = 500;
                        if (!Side) U.HP = Game.MaxHP(U) / 5;
                        U.RevealHealth(Game.Tick);
                    }
                }
                else if (OK) Game.Army[0].CastingUntil = Game.Army[0].ExpiresAt;
                break;
            }
            case 9: if (Judge) Shot(TEXT("ArbiterIdle")); break;
            case 10:
                if (Judge) Game.Tick = Game.Army[0].AI.Born + Game.Cards[Game.Army[0].Card].Judgment.First - 1;
                break;
            case 14: Shot(Judge ? TEXT("ArbiterWarning") : TEXT("ReaperSpawn")); break;
            case 16:
                if (Judge)
                {
                    OK = Game.ScaleTrials.Num() == 1 && Game.ScaleTrials[0].Release > Game.Tick;
                    if (OK) Game.Tick = Game.ScaleTrials[0].Release - 4;
                }
                break;
            case 17: if (Judge) Shot(TEXT("ArbiterCharged")); break;
            case 18:
                Game.Tick = Judge ? Game.ScaleTrials[0].Release - 1 : Game.Army[0].ExpiresAt - 4;
                break;
            case 22: if (Judge) Shot(TEXT("ArbiterExchange")); break;
            case 30:
                if (Judge)
                {
                    OK = Game.Army.Num() == 3 && Game.Army[1].HP > Game.Army[2].HP &&
                        Game.ScaleTrials.Num() == 1 && Game.ScaleTrials[0].Judged.Num() == 2;
                    if (OK) Game.Tick = Game.Army[0].ExpiresAt - 4;
                }
                else { OK = Game.Army.IsEmpty() && Game.Deaths.IsEmpty(); Shot(TEXT("ReaperMist")); }
                break;
            case 36: if (!Judge) Shot(TEXT("ReaperWisp")); break;
            case 41:
                if (Judge)
                {
                    OK = Game.Army.Num() == 2 && Game.ScaleTrials.IsEmpty();
                    Shot(TEXT("ArbiterExpired"));
                }
                break;
            case 49:
                UE_LOG(LogTemp, Display, TEXT("ZGame neutral summon controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckWheel")))
        {
            const bool Multiple = FParse::Param(FCommandLine::Get(), TEXT("ZWheelBonus"));
            const int32 Wheel = Game.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& R) { return R.Effect == ESpecialEffect::Wheel; });
            switch (TestStep)
            {
            case 0:
            {
                if (Wheel < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1; // Start the fixture after the opening reveal.
                Game.SpecialPool = {Wheel, 0, 3, 8, 9};
                int32 Seed = 2;
                FParse::Value(FCommandLine::Get(), TEXT("ZWheelSeed="), Seed);
                Hand = {};
                for (int32 I = 0; I < 3; ++I) Hand.Slots[I] = {I + 1, Game.Deck[0][I]};
                Hand.Random.Initialize(Seed);
                Hand.Slots[FirstSpecial] = {4, INDEX_NONE, 0, INDEX_NONE, false, Wheel};
                Hand.NextToken = 5;
                if (Multiple)
                {
                    Hand.Doubles = 1;
                    Game.HandConfig.MirrorChance = HandRules::Scale;
                    Game.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
                }
                break;
            }
            case 5: OK = SelectSpecial(4) && Hand.WheelSpins.IsEmpty(); break;
            case 8:
                OK = Gesture(Point(4), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(4) && Hand.WheelSpins.Num() == 1 &&
                      Hand.WheelSpins[0].Results.Num() == (Multiple ? 3 : 1);
                break;
            case 26: case 49: case 68:
            {
                const bool Shown = TestStep == 68;
                OK = Hand.WheelSpins.Num() == 1 && HitAt(Mobile ? FVector2D(667, 319) : FVector2D(780, 412)).Action == A::Select;
                OK &= Point(1).X > 0 && Hand.Count(Game.Tick) == (Shown ? Hand.Count() : 3);
                for (const auto& Item : Hand.Slots)
                    if (Item.Token >= 5) OK &= (Point(Item.Token).X >= 0) == Shown;
                for (int32 I = 0; I < Hand.Mines(); ++I)
                    OK &= (Point(Hand.MineCards[I].Token).X >= 0) == (Shown && I == 0);
                Shot(Shown ? TEXT("WheelPrize") : TestStep == 49 ? TEXT("WheelBeforeStop") : TEXT("WheelSpin"));
                break;
            }
            case 96:
                OK = Hand.WheelSpins.IsEmpty();
                if (!OK) break;
                UE_LOG(LogTemp, Display, TEXT("ZGame wheel controls OK mobile=%d bonus=%d"), Mobile, Multiple);
                TestStep = -1;
                return;
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ZWheelFrames")))
                Shot(*FString::Printf(TEXT("WheelFX-%03d"), TestStep));
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHomeGates")))
        {
            constexpr int32 GateFrames = 42;
            const bool White = TestStep >= GateFrames;
            const int32 Token = White ? 2 : 1;
            // Capture synchronized entrance and exit passes without moving the live game camera.
            int32 Pass = 0;
            FParse::Value(FCommandLine::Get(), TEXT("ZGateFrames="), Pass);
            auto FocusHome = [&]()
            {
                const auto At = Table->Centers[Game.Castle[White ? 0 : 1]];
                Table->Focus({At.Y, At.X});
            };
            auto Aim = [&](int32 Cell) { return (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio; };
            switch (TestStep % GateFrames)
            {
            case 0:
                if (White) break;
                Game.Auto = Game.RedAuto = false;
                Game.Tick = 1;
                SpecialPoolShownAt = -1;
                Hand = {};
                Game.SpecialPool.Reset();
                for (int32 Id : {39, 40})
                {
                    const int32 Index = Game.HandConfig.Specials.IndexOfByPredicate(
                        [Id](const FSpecialCard& R) { return R.Id == Id; });
                    if (Index < 0) { OK = false; break; }
                    Game.SpecialPool.Add(Index);
                    Hand.Slots[FirstSpecial + Id - 39] = {Id - 38, INDEX_NONE, 0, INDEX_NONE, false, Index};
                }
                Hand.NextToken = 3;
                Table->Focus({0, 0});
                break;
            case 3:
                if (White) break;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    const auto P = Aim(I);
                    if ((P - FVector2D(Mobile ? 665 : 780, Mobile ? 360 : 440)).Size() > 105 ||
                        Game.Tiles[I].Terrain || Game.Tiles[I].Site != ESite::Empty ||
                        Game.Distance(I, Game.Castle[0]) < 4 || Game.Distance(I, Game.Castle[1]) < 4 ||
                        Table->Pick(P * Ratio + Origin) != I || HitAt(P).Action != A::Select) continue;
                    // Use visibly distinct armies on opposite edges of the same empty target.
                    if (!Game.Tiles[I].Adjacent.Contains(I - 1) || !Game.Tiles[I].Adjacent.Contains(I + 1) ||
                        !Game.Tiles[I - 1].CanStand(0, false) || !Game.Tiles[I + 1].CanStand(0, false)) continue;
                    for (int32 Side : {1, 0})
                    {
                        const int32 Card = Game.Cards.IndexOfByPredicate([Side](const FCard& C)
                            { return C.Id == (Side ? 2001 : 1001); });
                        for (int32 At : {I - 1, I + 1})
                            OK &= Game.GMSpawn(Side, At, Card, false).IsEmpty();
                    }
                    // Keep the center empty so the same hex can test both casts.
                    for (auto& U : Game.Army) { U.CastingUntil = Game.Tick + 150; U.AimCell = I; }
                    break;
                }
                OK &= Game.Army.Num() == 4;
                break;
            case 5: OK = Press(A::HandCard, Token) && ActiveToken() == Token; break;
            case 7: Shot(White ? TEXT("WhiteAim") : TEXT("BlackAim")); break;
            case 9:
            {
                const auto P = Aim(Game.Army.Last().AimCell);
                OK = Gesture(Mobile ? Point(Token) : P, P);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(Token) && Game.Teleports.Num() == 2;
                if (Pass == 2) FocusHome();
                break;
            }
            case 11: Shot(White ? TEXT("WhitePull") : TEXT("BlackPull")); break;
            case 13: Shot(White ? TEXT("WhiteEntry") : TEXT("BlackEntry")); break;
            case 16: if (!Pass) FocusHome(); break;
            case 21: Shot(White ? TEXT("WhiteExit") : TEXT("BlackExit")); break;
            case 26: Shot(White ? TEXT("WhiteJump") : TEXT("BlackJump")); break;
            case 33: Shot(White ? TEXT("WhiteLand") : TEXT("BlackLand")); break;
            case 40:
                OK = Game.Teleports.IsEmpty();
                Table->Focus({0, 0});
                if (White && OK)
                {
                    UE_LOG(LogTemp, Display, TEXT("ZGame home gate controls OK mobile=%d"), Mobile);
                    TestStep = -1;
                    return;
                }
                break;
            }
            if (Pass && TestStep % GateFrames >= 8 && TestStep % GateFrames < 40)
                Shot(*FString::Printf(TEXT("Gate-%d-%s-%02d"), Pass, White ? TEXT("White") : TEXT("Black"), TestStep % GateFrames));
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTactics")))
        {
            auto Kind = [&](int32 Id) { return Game.HandConfig.Specials.IndexOfByPredicate(
                [Id](const FSpecialCard& R) { return R.Id == Id; }); };
            auto Aim = [&](int32 Cell) { return (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio; };
            switch (TestStep)
            {
            case 0:
                Game.Auto = Game.RedAuto = false;
                Game.SpecialPool = {Kind(38), Kind(15), Kind(21), Kind(32), Kind(20)};
                OK = !Game.SpecialPool.Contains(INDEX_NONE);
                break;
            case 2: Shot(TEXT("TacticPool")); break;
            case 4:
                Game.Tick = 1;
                Hand = {};
                Hand.Random.Initialize(312 ^ 0x42d5ac19);
                Hand.Slots[0] = {1, Game.Deck[0][0], 4};
                Hand.Slots[1] = {2, Game.Deck[0][7], 1};
                for (int32 I = 0; I < 3; ++I)
                    Hand.Slots[FirstSpecial + I] = {I + 3, INDEX_NONE, 0, INDEX_NONE, false, Game.SpecialPool[I]};
                Hand.NextToken = 6;
                break;
            case 6: OK = Press(A::HandCard, 4); break;
            case 8: OK = Press(A::HandCard, 1) && FirstChoice(4) == 1; break;
            case 10: Shot(TEXT("SwapTargets")); break;
            case 11:
                OK = Press(A::HandCard, 2);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[0].Level == 1 && Hand.Slots[1].Level == 4 && !Hand.Find(4);
                break;
            case 13: OK = SelectSpecial(5); break;
            case 14: OK = Gesture(Point(5), FieldPoint) && BattlePopup == A::Chest; break;
            case 16: OK = Press(A::ChooseChest, 0); break;
            case 18: OK = Press(A::ChooseChest, 2) && MarketMask == 5; break;
            case 20: Shot(TEXT("Market")); break;
            case 21:
                OK = Press(A::ConfirmMarket);
                Match->ApplyTestInputs(Game);
                OK &= BattlePopup == A::None && !Hand.Find(5) && Hand.Count() == 5 &&
                      Game.Hands[1].Count() == Game.HandConfig.Opening + 1;
                break;
            case 24: OK = Press(A::HandCard, 3) && ActiveToken() == 3; break;
            case 26:
            {
                OK = false;
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                {
                    const auto P = Aim(I);
                    if ((P - FVector2D(Mobile ? 665 : 780, Mobile ? 360 : 440)).Size() > 125 ||
                        Game.Tiles[I].Terrain || Game.Tiles[I].Site != ESite::Empty ||
                        HitAt(P).Action != A::Select || Table->Pick(P * Ratio + Origin) != I) continue;
                    OK = Gesture(P, P);
                    Match->ApplyTestInputs(Game);
                    OK &= !Hand.Find(3) && Game.HandZones.Num() == 1 && Game.HandZones[0].Cell == I;
                    if (!OK) break;
                    for (int32 At : Game.Tiles[I].Adjacent)
                    {
                        if (Game.Tiles[At].Site != ESite::Empty || Game.Tiles[At].Terrain) continue;
                        Game.GMSpawn(0, At, Game.Deck[0][0], false);
                        auto& U = Game.Army.Last();
                        U.HP *= .35f;
                        U.CastingUntil = Game.Tick + 120;
                        U.RevealHealth(Game.Tick);
                        if (Game.Army.Num() == 3) break;
                    }
                    break;
                }
                break;
            }
            case 33: Shot(TEXT("Totem")); break;
            case 62:
                OK = !Game.Army.IsEmpty() && Game.Army[0].HealedAt > 0;
                Shot(TEXT("TotemPulse"));
                break;
            case 65:
                UE_LOG(LogTemp, Display, TEXT("ZGame tactics controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckEquipmentDetail")))
        {
            using E = Equipment::EEffect;
            auto& Set = Game.Loadouts[0];
            const auto* Cast = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Cast; });
            const auto Active = Cast ? (Cast->Min + Cast->Max) * .5 : FVector2D(-1, -1);
            const auto* Close = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Close; });
            switch (TestStep)
            {
            case 0:
                Game.Auto = Game.RedAuto = false;
                OK = !Press(A::EquipmentSlot, 3);
                Set = {{int32(E::Haste), int32(E::Fortify), int32(E::Draw), int32(E::Income)}};
                break;
            case 2: OK = Press(A::HandCard, 1) && ActiveToken() == 1; break;
            case 3: OK = Press(A::EquipmentSlot, 1) && InspectedEquipmentSlot() == 1 && ActiveToken() < 0; break;
            case 5:
                OK = Close && (Mobile ? Close->Max.X <= 1334 && Close->Max.Y < Active.Y :
                    Close->Min.X > 1559 && Close->Min.Y > 245 && Close->Max.Y < Ranks[0].Bounds.Min.Y);
                Shot(TEXT("PassiveDetail"));
                break;
            case 6: OK = Press(A::EquipmentSlot, 2) && InspectedEquipmentSlot() == 2; break;
            case 7: Shot(TEXT("DualPassive")); break;
            case 8: OK = Press(A::EquipmentSlot, 2) && InspectedEquipmentSlot() < 0; break;
            case 9: OK = !Close && Press(A::EquipmentSlot, 3) && InspectedEquipmentSlot() == 3; break;
            case 10: OK = Press(A::Close) && InspectedEquipmentSlot() < 0; break;
            case 11:
                Game.Tick = 1;
                OK = Cast && Press(A::HandCard, 1);
                Pointer = Active;
                PointerInput(true);
                OK &= InspectedEquipmentSlot() < 0;
                PressTime -= .5f;
                break;
            case 13:
                OK = InspectedEquipmentSlot() == 0 && ActiveToken() < 0 && !Close;
                Shot(TEXT("ActiveDetail"));
                break;
            case 14:
                PointerInput(false);
                Match->ApplyTestInputs(Game);
                OK = InspectedEquipmentSlot() < 0 && ActiveToken() == 1 && !Game.Haste &&
                     Game.Uses[0] == INDEX_NONE && Game.Ready[0] <= Game.Tick;
                break;
            case 15: OK = Press(A::Cast) && Game.Haste > Game.Tick && Game.Ready[0] > Game.Tick && ActiveToken() < 0; break;
            case 16:
                Set = {{int32(E::DeathBook), int32(E::Crown), int32(E::Cloak), int32(E::Ring)}};
                Game.Ready[0] = 0;
                Game.Haste = 0;
                break;
            case 17:
                OK = Cast && Gesture(Active, Active, EKeys::LeftMouseButton, .5f) && !AimDeathBook && Game.Ready[0] <= Game.Tick;
                Pointer = Active;
                PointerInput(true);
                PressTime -= .5f;
                break;
            case 19:
                OK = InspectedEquipmentSlot() == 0 && Algo::CountIf(Hits, [](const FZHit& Hit)
                {
                    return Hit.Action == A::Tip && Hit.Index == 105;
                }) == 2;
                Shot(TEXT("ActiveSetDetail"));
                break;
            case 20:
                PointerInput(false);
                OK = !AimDeathBook && Press(A::Cast) && AimDeathBook;
                break;
            case 21: OK = Press(A::EquipmentSlot, 1) && !AimDeathBook && InspectedEquipmentSlot() == 1; break;
            case 22: OK = Press(A::HandCard, 1) && InspectedEquipmentSlot() < 0 && ActiveToken() == 1; break;
            case 23:
                Set = {{int32(E::Haste), int32(E::SpellDrop), int32(E::WaxSeal), int32(E::Income)}};
                break;
            case 25: OK = Press(A::EquipmentSlot, 1); break;
            case 27: OK = Press(A::Tip, Equipment::ContractBuff, 0) && Tip == Equipment::ContractBuff; break;
            case 29: Shot(TEXT("BattleContract")); break;
            case 30: OK = Press(A::TipBack) && !Tip && InspectedEquipmentSlot() == 1; break;
            case 31: Set.Ids[2] = int32(E::FeatherRobe); break;
            case 32: OK = Press(A::EquipmentSlot, 2); break;
            case 34: OK = Press(A::Tip, 116, 0) && Tip == 116; break;
            case 36: Shot(TEXT("BattleHolyShield")); break;
            case 37: OK = Press(A::TipBack) && !Tip && InspectedEquipmentSlot() == 2; break;
            case 38:
                UE_LOG(LogTemp, Display, TEXT("ZGame equipment detail OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHandDetail")))
        {
            const int32 Monk = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1004; });
            const int32 Infantry = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
            auto Shows = [&](int32 Token, int32 Stars, EUnitForm Form)
            {
                const auto Info = UnitInspection();
                return Info.HandCard && Info.HandCard == Hand.Find(Token) && Info.Card == Info.HandCard->Card &&
                       Info.Stars == Stars && Info.Form == Form && !Info.Soldier && SelectedSoldier == INDEX_NONE;
            };
            auto DetailVisible = [&](int32 Token)
            {
                const auto* Close = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Close; });
                if (ActiveToken() != Token || !Close || HitAt((Close->Min + Close->Max) * .5).Action != A::Close)
                    return false;
                // Phones point at the selected slot, desktops keep details below the minimap.
                const auto Card = Point(Token);
                return Mobile ? Close->Min.X > Card.X && Close->Min.X < Card.X + 200 &&
                                Close->Max.Y < Card.Y && HitAt({Card.X, Close->Max.Y + 32}).Action == A::None :
                                Close->Min.X > 1559 && Close->Min.Y > 245 && Close->Max.Y < Ranks[0].Bounds.Min.Y;
            };
            const int32 Arrow = HandRules::TowerToken(1);
            switch (TestStep)
            {
            case 0:
                if (Monk < 0 || Infantry < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Hand = {};
                Hand.TowerCredits[0] = 1;
                Hand.Slots[0] = {1, Monk, 3};
                Hand.Slots[1] = {2, Infantry, 0};
                Hand.Slots[2] = {3, Monk, HandRules::Breakthrough};
                Hand.Slots[3] = {4, Monk, 1};
                Hand.NextToken = 5;
                Hand.AddMine(INDEX_NONE);
                break;
            case 1: OK = Game.Tick < 0 && Press(A::HandCard, 1) && Shows(1, 3, EUnitForm::Base); break;
            case 2: OK = Press(A::HandCard, 4) && Shows(4, 1, EUnitForm::Base); break;
            case 3: Game.Tick = 1; break;
            case 4:
                OK = false;
                for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
                {
                    if (!Game.CanDrop(0, 4, Cell)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    if (HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                    OK = Gesture(P, P);
                    Match->ApplyTestInputs(Game);
                    OK &= !Hand.Find(4) && !UnitInspection().HandCard && Game.Army.Num() == 1;
                    break;
                }
                break;
            case 6: OK = Press(A::HandCard, 1); break;
            case 8:
                OK = Shows(1, 3, EUnitForm::Base) && UnitDetails.Bounds.Max.Y > 0 && DetailVisible(1);
                Shot(TEXT("UnitDetail"));
                break;
            case 10: OK = Press(A::Tip, 15) && Tip == 15 && Shows(1, 3, EUnitForm::Base); break;
            case 12:
                if (Mobile)
                {
                    const auto* Popup = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::TipBack; });
                    OK = Popup && Popup->Max.Y < 633 &&
                         (Popup->Min.X > UnitDetails.Bounds.Max.X || Popup->Max.X < UnitDetails.Bounds.Min.X);
                }
                Shot(TEXT("UnitSkill"));
                break;
            case 13: OK = Gesture({290, 250}, {290, 250}) && !Tip && Shows(1, 3, EUnitForm::Base); break;
            case 14: OK = Press(A::HandCard, 2) && !Tip && Shows(2, 0, EUnitForm::Base); break;
            case 16: Shot(TEXT("UnitZero")); break;
            case 18: OK = Press(A::HandCard, 3) && Shows(3, 4, EUnitForm::Advanced); break;
            case 20: Shot(TEXT("UnitAdvanced")); break;
            case 22: OK = Press(A::Close) && ActiveToken() < 0 && UnitInspection().Card == INDEX_NONE; break;
            case 24: OK = Press(A::HandCard, 5) && UnitInspection().Card == INDEX_NONE; break;
            case 25: OK = DetailVisible(5); Shot(TEXT("MineDetail")); break;
            case 26: OK = Press(A::HandCard, 1) && Shows(1, 3, EUnitForm::Base); break;
            case 28: OK = Press(A::HandCard, 1) && ActiveToken() < 0 && !UnitInspection().HandCard; break;
            case 30:
                Match->ApplyTestInputs(Game);
                OK = Hand.Count() == 3 && Hand.NextToken == 6 && Game.Army.Num() == 1 && CampKit(12) >= 0;
                Hand.Slots[FirstSpecial] = {Hand.NextToken++, INDEX_NONE, 0, INDEX_NONE, false, CampKit(12)};
                break;
            case 32: OK = Press(A::HandCard, 5); break;
            case 34: OK = DetailVisible(5) && Press(A::HandCard, Arrow); break;
            case 36: OK = DetailVisible(Arrow); Shot(TEXT("TowerDetail")); break;
            case 38: OK = Press(A::HandCard, 6); break;
            case 40: OK = DetailVisible(6); Shot(TEXT("CampKitDetail")); break;
            case 42: OK = Press(A::Close) && ActiveToken() < 0 && Hand.Find(6); break;
            case 44: OK = Press(A::HandCard, 6); break;
            case 46:
                OK = DetailVisible(6);
                Hand.Slots[FirstSpecial] = {};
                Hand.AddMine(Game.Tick);
                break;
            case 48:
                Match->ApplyTestInputs(Game);
                OK = ActiveToken() < 0 && !Press(A::Close) && Hand.Count() == 3 && Hand.Mines() == 2 && Hand.NextToken == 8;
                Hand.Slots[FirstSpecial] = {Hand.NextToken++, INDEX_NONE, 0, INDEX_NONE, false,
                    Game.HandConfig.Specials.IndexOfByPredicate([](const FSpecialCard& Rule)
                        { return Rule.Effect == ESpecialEffect::Bombard; })};
                OK &= Hand.Slots[FirstSpecial].IsSpecial();
                break;
            case 50:
                Pointer = Point(8);
                PointerInput(true);
                PressTime -= .5f;
                break;
            case 52:
                OK = ActiveToken() == 8 && PickedToken == INDEX_NONE;
                Shot(TEXT("HeldSpecial"));
                break;
            case 54:
                PointerInput(false);
                Match->ApplyTestInputs(Game);
                OK = ActiveToken() < 0 && Hand.Find(8) && Game.Meteors.IsEmpty();
                if (!OK) break;
                UE_LOG(LogTemp, Display, TEXT("ZGame hand detail OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckChestHand")))
        {
            const int32 Chest = Game.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Chest; });
            switch (TestStep)
            {
            case 0:
                if (Chest < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.SpecialPool = {Chest, 8, 6, 10, 9};
                break;
            case 2: Shot(TEXT("ChestPool")); break;
            case 4:
                Game.Tick = 1;
                Hand.MineCards.Reset();
                Hand.Slots[FirstSpecial] = {4, INDEX_NONE, 0, 1, false, Chest};
                Hand.NextToken = 5;
                break;
            case 5: OK = SelectSpecial(4); break;
            case 6: Shot(TEXT("ChestSelected")); break;
            case 7: OK = Gesture(FieldPoint, FieldPoint) && BattlePopup == A::Chest; break;
            case 9:
                OK = !Press(A::HandCard, 1) && !Press(A::Cast) && Hand.Find(4);
                Shot(TEXT("ChestChoices"));
                break;
            case 11: OK = Press(A::Chest) && BattlePopup == A::None && Hand.Find(4); break;
            case 13: OK = Gesture(Point(4), FieldPoint) && BattlePopup == A::Chest; break;
            case 15:
            {
                const auto Options = Game.ChestOptions(0, 4);
                OK = Options.Num() == 3 && Press(A::ChooseChest, 1) && BattlePopup == A::None;
                Match->ApplyTestInputs(Game);
                const auto* Reward = Hand.Find(5);
                OK = OK && Hand.Count() == 4 && !Hand.Find(4) && Reward &&
                    Reward->Special == Options[1].Special && Reward->Card == Options[1].Card &&
                    Reward->Level == Options[1].Level && (Hand.Index(5) >= Game.HandConfig.TroopCapacity) == Reward->IsSpecial();
                break;
            }
            case 30: Shot(TEXT("ChestReward")); break;
            case 32:
                UE_LOG(LogTemp, Display, TEXT("ZGame chest controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckArrowTower")))
        {
            const int32 Kit = Game.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& R) { return R.Effect == ESpecialEffect::ArrowTower; });
            auto Unit = [&](int32 Id) { return Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
            const int32 Archer = Unit(1003), Ghost = Unit(2003), Oni = Unit(2010), Mage = Unit(1007), Warrior = Unit(1001);
            switch (TestStep)
            {
            case 0:
                if (Kit < 0 || Archer < 0 || Ghost < 0 || Oni < 0 || Mage < 0 || Warrior < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.Tick = BattleTime::Hz;
                Game.Gold[0] = 200;
                Game.HandConfig.MirrorChance = 0;
                // Show the same boosted attack and attack speed in the merged card and on the platform.
                OK = Game.Loadouts[0].Equip(3, int32(Equipment::EEffect::Blade)) && Game.Cast(0).IsEmpty();
                SpecialPoolShownAt = -1;
                Game.SpecialPool = {Kit};
                Hand = {};
                Hand.Slots[FirstSpecial] = {1, INDEX_NONE, 0, INDEX_NONE, false, Kit};
                Hand.Slots[1] = {2, Archer, 3};
                Hand.Slots[2] = {3, Oni, HandRules::Breakthrough};
                Hand.Slots[3] = {4, Ghost, HandRules::Breakthrough};
                Hand.Slots[FirstSpecial + 1] = {5, INDEX_NONE, 0, INDEX_NONE, false, Kit};
                Hand.Slots[5] = {6, Mage, 4};
                Hand.NextToken = 7;
                break;
            case 2: OK = Press(A::HandCard, 1); break;
            case 4: Shot(TEXT("ArrowSelect")); break;
            case 5:
                OK = Gesture(Point(1), Point(3));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(1) && Hand.Find(3) && Hand.NextToken == 7 && !Game.CanMakeBuilding(*Hand.Find(1), *Hand.Find(3));
                break;
            case 6: OK = Press(A::HandCard, 1) && ActiveToken() == 1; break;
            case 7:
                OK = Press(A::HandCard, 2);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(7) && Game.IsArrowTower(*Hand.Find(7));
                break;
            case 9:
                OK = Gesture(Point(4), Point(5));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(8) && Game.IsArrowTower(*Hand.Find(8)) && Hand.Find(8)->Advanced();
                break;
            case 23: OK = Press(A::HandCard, 7); break;
            case 25:
                OK = Table->TopDownAmount() > 0 && Game.Loadouts[0].Has(Equipment::EEffect::Blade) &&
                     Game.HornAttackRate(0) > 1.f;
                Shot(TEXT("ArrowMerged"));
                break;
            case 28:
            case 32:
            {
                const int32 Token = TestStep == 28 ? 7 : 8;
                double Best = MAX_dbl;
                int32 At = INDEX_NONE;
                FVector2D Target = FVector2D::ZeroVector;
                for (int32 Cell = 0; Cell < Game.Tiles.Num(); ++Cell)
                {
                    if (!Game.CanDrop(0, Token, Cell) || Game.Distance(Cell, Game.Castle[0]) <= 2) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    const double D = (P - FVector2D((Mobile ? 630 : 755) + (Token - 7) * 220, Mobile ? 370 : 465)).Size();
                    if (D >= Best || HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                    Best = D;
                    At = Cell;
                    Target = P;
                }
                if (At < 0) { OK = false; break; }
                OK = Gesture(Point(Token), Target);
                Match->ApplyTestInputs(Game);
                OK &= Game.Tiles[At].Garrisoned() && !Hand.Find(Token);
                break;
            }
            case 49:
            {
                // Projection changes which tower has the lower tile index. Inspect the archer, not the ghost.
                const int32 Cell = Game.Tiles.IndexOfByPredicate([&](const FTile& Tile)
                {
                    const auto* Unit = Game.TowerGuard(Tile);
                    return Unit && Unit->Card == Archer;
                });
                if (Cell == INDEX_NONE || Table->PlacementBlend > 0) { OK = false; break; }
                Activate(A::Select, Cell);
                const auto* Guard = Game.TowerGuard(Game.Tiles[Cell]);
                OK = Guard && UnitInspection().Soldier == Guard && Game.AttackRate(*Guard) == Game.HornAttackRate(0) &&
                    Game.EffectiveAttack(*Guard) > Game.Cards[Archer].AttackPower(Guard->HandStars);
                break;
            }
            case 51:
                Shot(TEXT("ArrowSkills"));
                OK = Hits.ContainsByPredicate([](const FZHit& R) { return R.Action == A::Tip; }) &&
                     !Hits.ContainsByPredicate([](const FZHit& R) { return R.Action == A::Improve; });
                break;
            case 53: OK = Press(A::Close); break;
            case 55: Shot(TEXT("ArrowBuilt")); break;
            case 56:
                for (int32 I = 0; I < Game.Tiles.Num(); ++I)
                    if (Game.TowerGuard(Game.Tiles[I]) && Game.TowerGuard(Game.Tiles[I])->Card == Ghost)
                    {
                        OK = Game.GMSpawn(1, I + 1, Warrior, false).IsEmpty();
                        if (OK) Game.Army.Last().CastingUntil = 1000;
                        break;
                    }
                break;
            case 65: Shot(TEXT("ArrowAttack")); break;
            case 74:
                for (auto& Tile : Game.Tiles) if (Tile.Garrisoned()) Tile.HP = 0;
                break;
            case 96:
                OK = !Game.Tiles.ContainsByPredicate([](const FTile& Tile) { return Tile.Garrisoned(); }) &&
                     Game.Army.ContainsByPredicate([&](const FSoldier& U) { return U.Card == Archer && !U.OnTower(); });
                Shot(TEXT("ArrowReleased"));
                break;
            case 99:
                UE_LOG(LogTemp, Display, TEXT("ZGame arrow tower controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckCampHand")))
        {
            const int32 Kit = CampKit(11), Epic = CampKit(12), Legendary = CampKit(13);
            const int32 Refresh = Game.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& R) { return R.Effect == ESpecialEffect::RefreshBuildings; });
            switch (TestStep)
            {
            case 0:
                if (Kit < 0 || Epic < 0 || Legendary < 0 || Refresh < 0) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.SpecialPool = {Kit, Epic, Legendary, Refresh, 1};
                break;
            case 2: Shot(TEXT("CampPool")); break;
            case 4:
                Game.Tick = 1;
                Hand = {};
                Hand.Slots[0] = {1, Game.Deck[0][0], 2};
                Hand.Slots[1] = {2, Game.Deck[0][2], 5};
                Hand.Slots[2] = {3, Game.Deck[0][4], 3};
                Hand.Slots[FirstSpecial] = {4, INDEX_NONE, 0, 1, false, Kit};
                Hand.Slots[FirstSpecial + 1] = {5, INDEX_NONE, 0, 1, false, Kit};
                Hand.NextToken = 6;
                break;
            case 6: OK = Press(A::HandCard, 4) && ActiveToken() == 4; break;
            case 8: Shot(TEXT("CampSelect")); break;
            case 10:
                OK = Press(A::HandCard, 2);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(6) && Hand.Find(6)->IsBuilding() && Hand.Find(6)->Advanced();
                break;
            case 14:
                OK = Gesture(Point(1), Point(5));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(7) && Hand.Find(7)->IsBuilding() && Hand.Find(7)->Level == 2;
                Hand.Slots[4] = {Hand.NextToken++, Game.Deck[0][0], 1};
                Hand.Slots[3] = {Hand.NextToken++, Game.Deck[0][0], 0};
                break;
            case 17: OK = Press(A::HandCard, 8) && ActiveToken() == 8; break;
            case 19: Shot(TEXT("CampUpgradePreview")); break;
            case 20:
                OK = Press(A::HandCard, 7);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[0].Token == 10 && Hand.Slots[0].Special == Kit && Hand.Slots[0].Level == 3;
                break;
            case 24:
                OK = Gesture(Point(9), Point(10));
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(9) && Hand.Slots[0].Token == 11 && Hand.Slots[0].Special == Kit &&
                      Hand.Slots[0].Level == 4;
                break;
            case 31: Shot(TEXT("CampMerged")); break;
            case 32: OK = Press(A::HandCard, 11) && UnitInspection().HandCard == Hand.Find(11) &&
                          UnitInspection().Stars == 4 && UnitInspection().Form == EUnitForm::Base; break;
            case 33: OK = Press(A::HandCard, 11) && ActiveToken() < 0; break;
            case 34:
            case 38:
            {
                const int32 Token = TestStep == 34 ? 6 : 11;
                OK = false;
                for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
                {
                    if (!Game.CanDrop(0, Token, Cell)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    if (HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                    const int32 Price = Game.HandCost(0, Token), Gold = Game.Gold[0];
                    OK = Gesture(Point(Token), P);
                    Match->ApplyTestInputs(Game);
                    OK &= Game.Tiles[Cell].CampRule == Kit && Game.Tiles[Cell].CampStars == 4 &&
                          Game.Tiles[Cell].Level == (Token == 6 ? 2 : 1) && !Hand.Find(Token) && Game.Gold[0] == Gold - Price;
                    break;
                }
                break;
            }
            case 40:
                Hand.Slots[FirstSpecial] = {Hand.NextToken++, INDEX_NONE, 0, Game.Tick, false, Epic};
                Hand.Slots[FirstSpecial + 1] = {Hand.NextToken++, INDEX_NONE, 0, Game.Tick, false, Legendary};
                Hand.Slots[5] = {Hand.NextToken++, Game.Deck[0][2], HandRules::Breakthrough};
                Hand.Slots[0] = {Hand.NextToken++, Game.Deck[0][0], 0};
                Hand.Slots[1] = {Hand.NextToken++, Game.Deck[0][6], 2};
                break;
            case 42: OK = Press(A::HandCard, 12) && ActiveToken() == 12; break;
            case 44: Shot(TEXT("CampRanks")); break;
            case 46:
                OK = Press(A::HandCard, 14);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[5].Special == Epic && Hand.Slots[5].Advanced();
                break;
            case 49:
                OK = Gesture(Point(3), Point(13));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[2].Special == Legendary && Hand.Slots[2].Level == 3;
                break;
            case 65: Shot(TEXT("CampBuilt")); break;
            case 67:
                for (int32 I = 0; I < 42 + Game.HandConfig.CampBuildTicks; ++I) OK &= Match->Step(Game);
                Hand.Slots[FirstSpecial] = {Hand.NextToken++, INDEX_NONE, 0, Game.Tick, false, Refresh};
                break;
            case 78: Shot(TEXT("CampSpawn")); break;
            case 79:
            {
                const int32 Token = Hand.Slots[FirstSpecial].Token;
                OK = Gesture(Point(Token), FieldPoint);
                OK &= Match->Step(Game) && !Hand.Find(Token);
                for (const auto& Tile : Game.Tiles)
                    if (Tile.TemporaryCamp() && Tile.Side == 0)
                    {
                        const auto& Spec = Game.Cards[Tile.Card].Spec(Tile.CampForm());
                        OK &= Game.CampEnd(Tile, Spec) == Game.Tick + Spec.CampDuration;
                    }
                break;
            }
            case 83: Shot(TEXT("CampRefreshed")); break;
            case 85:
            {
                // Selecting a hand card clears the HUD's selected tile. Track both deployed sites directly.
                TMap<int32, int32> Expiries;
                int32 Expected = 0, ExpiryTick = Game.Tick;
                for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
                {
                    const auto& Tile = Game.Tiles[Cell];
                    if (!Tile.TemporaryCamp()) continue;
                    const auto& Spec = Game.Cards[Tile.Card].Spec(Tile.CampForm());
                    const int32 End = Game.CampEnd(Tile, Spec);
                    Expiries.Add(Cell, End);
                    ExpiryTick = FMath::Max(ExpiryTick, End);
                    Expected += (End - Game.CampStart(Tile)) / Spec.SpawnTicks();
                }
                // A recruit may die before the longer-lived camp expires. Count each spawn once.
                TSet<int32> Recruits;
                for (;;)
                {
                    for (const auto& U : Game.Army)
                        if (Expiries.Contains(U.SpawnCamp)) Recruits.Add(U.Serial);
                    for (const auto& Site : Expiries)
                    {
                        const auto& Tile = Game.Tiles[Site.Key];
                        OK &= Game.Tick < Site.Value ? Tile.TemporaryCamp() : Tile.Site == ESite::Empty && Tile.CampExpired;
                    }
                    if (Game.Tick >= ExpiryTick || !OK) break;
                    OK = Match->Step(Game);
                }
                UE_LOG(LogTemp, Display, TEXT("Camp expiry tick=%d/%d sites=%d recruited=%d/%d alive=%d"),
                    Game.Tick, ExpiryTick, Expiries.Num(), Recruits.Num(), Expected, Game.Army.Num());
                OK &= Expiries.Num() == 2 && Recruits.Num() == Expected;
                break;
            }
            case 90: Shot(TEXT("CampExpired")); break;
            case 92:
                UE_LOG(LogTemp, Display, TEXT("ZGame camp hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckFortune")))
        {
            const int32 Fortune = Game.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& R) { return R.Effect == ESpecialEffect::Fortune; });
            const auto* Badge = Game.Buffs.Find(121);
            switch (TestStep)
            {
            case 0:
            {
                if (Fortune < 0 || !Badge || !Image(Badge->Sprite) || Game.NeutralUnits.IsEmpty()) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.SpecialPool = {Fortune, 0, 1, 2, 3};
                Game.Tick = BattleTime::Hz;
                SpecialPoolShownAt = -1;
                Hand.MineCards.Reset();
                Hand.Slots[FirstSpecial] = {4, INDEX_NONE, 0, INDEX_NONE, false, Fortune};
                Hand.NextToken = 5;
                const int32 Mid = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2;
                for (int32 I = 0; I < 4; ++I)
                {
                    const int32 Cell = Mid - 2 + I;
                    Game.Tiles[Cell].Terrain = 0;
                    OK &= Game.GMSpawn(I == 3, Cell, I == 2 ? Game.PlayerCardCount : Game.Deck[0][I], I == 1).IsEmpty();
                    if (!OK) break;
                    Game.Army.Last().CastingUntil = Game.Tick + 20 * BattleTime::Hz;
                }
                Table->Zoom = Mobile ? 1.5f : 1.8f;
                const FVector Center = (Table->Centers[Mid - 1] + Table->Centers[Mid]) * .5;
                Table->Focus({Center.Y, Center.X + 50});
                break;
            }
            case 4: OK = SelectSpecial(4) && !Game.FortuneTicks(0); break;
            case 5: Shot(TEXT("FortuneHand")); break;
            case 8:
                OK = Gesture(FieldPoint, FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(4) && Game.FortuneTicks(0) > 0;
                break;
            case 32:
                for (const auto& U : Game.Army)
                    OK &= Game.BuffIcons(U).Contains(Badge) == (U.Side != 1);
                Shot(TEXT("FortuneActive"));
                break;
            case 34: SelectedSoldier = Game.Army[0].Serial; break;
            case 38: Shot(TEXT("FortuneStatus")); break;
            case 40:
                UE_LOG(LogTemp, Display, TEXT("ZGame fortune controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckFieldHand")))
        {
            switch (TestStep)
            {
            case 0:
                Game.Auto = Game.RedAuto = false;
                if (Game.HandConfig.Specials.Num() < 10) { OK = false; break; }
                Game.SpecialPool = {8, 9, 0, 2, 4};
                break;
            case 2: Shot(TEXT("FieldPool")); break;
            case 4:
            {
                Game.Tick = 1;
                Hand.MineCards.Reset();
                Hand.Slots[FirstSpecial] = {4, INDEX_NONE, 0, 1, false, 8};
                Hand.Slots[FirstSpecial + 1] = {5, INDEX_NONE, 0, 1, false, 9};
                Hand.NextToken = 6;
                const auto& Rim = Game.Tiles[Game.Castle[0]].Adjacent;
                for (int32 I = 0; I < 6; ++I)
                {
                    const int32 Cell = Rim[I % Rim.Num()];
                    OK &= Game.GMSpawn(I % 2, Cell, Game.Deck[0][I == 4 ? 7 : I % 4], false).IsEmpty();
                }
                break;
            }
            case 6: OK = SelectSpecial(5); break;
            case 8: Shot(TEXT("IceSelected")); break;
            case 10:
                OK = Gesture(FieldPoint, FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(5) && Game.SnowEnd > Game.Tick;
                for (const auto& U : Game.Army)
                    OK &= U.Frost.Frozen(Game.Tick) == (U.Side != MySide());
                break;
            case 30: Shot(TEXT("FieldIce")); break;
            case 42: OK = SelectSpecial(4) && Game.Meteors.IsEmpty(); break;
            case 45:
                OK = Gesture(Point(4), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(4) && Game.Meteors.Num() == Game.HandConfig.Specials[8].Shots;
                break;
            case 48:
                // Center on the first launched meteor, while later shots are still waiting to aim.
                OK = !Game.Meteors.IsEmpty() && Game.Tiles.IsValidIndex(Game.Meteors[0].Cell);
                if (OK)
                {
                    const FVector At = Table->Centers[Game.Meteors[0].Cell];
                    Table->Focus({At.Y, At.X});
                }
                break;
            case 70: Shot(TEXT("FieldFall")); break;
            case 81: Shot(TEXT("FieldBomb")); break;
            case 101: Shot(TEXT("FieldSnowEnd")); break;
            case 120:
                UE_LOG(LogTemp, Display, TEXT("ZGame field hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckSpecialPoolFX")))
        {
            const FVector2D Center = Mobile ? FVector2D(667, 345) : FVector2D(780, 465);
            switch (TestStep)
            {
            case 0:
                OK = !Game.SpecialPool.IsEmpty();
                Game.Auto = Game.RedAuto = false;
                Game.Tick = -BattleTime::Hz;
                Accumulator = 0;
                // CheckControls starts after warmup. Capture the first visible frame as well.
                SpecialPoolShownAt = SpecialPoolExitAt = -1;
                break;
            case 1: case 57: case 69:
                OK = SpecialPoolShownAt == Clock && SpecialPoolExitAt < 0 && HitAt(Center).Action == A::None;
                if (TestStep == 1)
                {
                    OK &= !Press(A::BattleDeck) && !Press(A::Odds) && !Press(A::SpecialPool) && BattlePopup == A::None;
                    Activate(A::BattleDeck);
                    Activate(A::Odds);
                    Activate(A::SpecialPool);
                    OK &= BattlePopup == A::None;
                }
                break;
            case 20:
                OK = SpecialPoolShownAt >= 0 && SpecialPoolShownAt < Clock && SpecialPoolExitAt < 0 &&
                     Press(A::InspectSpecial, Game.SpecialPool.Last()) && SpecialFocus == Game.SpecialPool.Last();
                break;
            case 62:
                OK = SpecialPoolShownAt >= 0 && SpecialPoolShownAt < Clock && SpecialPoolExitAt < 0 &&
                     Press(A::InspectSpecial, Game.SpecialPool[0]) && SpecialFocus == Game.SpecialPool[0];
                break;
            case 32: case 66: case 72:
                OK = SpecialPoolExitAt >= SpecialPoolShownAt && SpecialPoolShownAt >= 0 &&
                     HitAt(Center).Action == A::Select && BattlePopup == A::None && SpecialFocus == INDEX_NONE &&
                     !Press(A::InspectSpecial, Game.SpecialPool[0]);
                break;
            case 56: OK = SpecialPoolShownAt < 0 && Press(A::SpecialPool) && BattlePopup == A::SpecialPool; break;
            case 68: OK = SpecialPoolExitAt >= 0 && Press(A::SpecialPool) && BattlePopup == A::SpecialPool; break;
            case 64: case 70: OK = Press(A::SpecialPool) && BattlePopup == A::None; break;
            case 92:
                if (SpecialPoolShownAt >= 0 || SpecialPoolExitAt >= 0) { OK = false; break; }
                UE_LOG(LogTemp, Display, TEXT("ZGame special pool FX OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
            if (Capture) Shot(*FString::Printf(TEXT("PoolFX-%03d"), TestStep));
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckSpecialHand")))
        {
            switch (TestStep)
            {
            case 0:
                if (Game.HandConfig.Specials.Num() < 8) { OK = false; break; }
                Game.Auto = Game.RedAuto = false;
                Game.SpecialPool = {0, 2, 3, 4, 6, 5, 7};
                break;
            case 2: Shot(TEXT("SpecialOpening")); break;
            case 4:
                Game.Tick = 1;
                Hand = {};
                Hand.Slots[0] = {1, Game.Deck[0][6], 4};
                Hand.Slots[1] = {2, Game.Deck[0][7], 1};
                Hand.Slots[2] = {3, Game.Deck[0][0], 2};
                if (Game.HandConfig.SpecialCapacity != 5) { OK = false; break; }
                for (int32 I = 0; I < Game.HandConfig.SpecialCapacity; ++I)
                    Hand.Slots[FirstSpecial + I] = {4 + I, INDEX_NONE, 0, 1, false, Game.SpecialPool[I]};
                Hand.NextToken = 9;
                break;
            case 5:
            {
                // Reuse the same visible slot and token to exercise every enabled special's tap path.
                const auto OriginalPool = Game.SpecialPool;
                auto& TestCard = Hand.Slots[FirstSpecial];
                const int32 Original = TestCard.Special;
                for (int32 I = 0; I < Game.HandConfig.Specials.Num(); ++I)
                {
                    TestCard.Special = I;
                    Game.SpecialPool = {I};
                    OK = SelectSpecial(4) && Press(A::HandCard, 4) && ActiveToken() < 0;
                    // A move beyond the drag threshold that ends inside the slot must not play it.
                    const auto Start = Point(4);
                    OK &= Gesture(Start, Start + FVector2D(12, 0));
                    Match->ApplyTestInputs(Game);
                    OK &= Hand.Find(4) && BattlePopup == A::None && ActiveToken() < 0;
                    if (!OK)
                    {
                        UE_LOG(LogTemp, Error, TEXT("ZGame special tap or return failed id=%d"), Game.HandConfig.Specials[I].Id);
                        break;
                    }
                }
                TestCard.Special = Original;
                Game.SpecialPool = OriginalPool;
                break;
            }
            case 6: OK = Press(A::SpecialPool) && BattlePopup == A::SpecialPool; break;
            case 7: SpecialPoolShownAt = 0; break; // Use the warmup time to finish the staggered reveal.
            case 8:
            {
                const uint32 Before = Game.StateHash();
                for (int32 Index : Game.SpecialPool)
                    OK &= Press(A::InspectSpecial, Index) && SpecialFocus == Index && BattlePopup == A::SpecialPool;
                Match->ApplyTestInputs(Game);
                OK &= ActiveToken() == INDEX_NONE && Game.StateHash() == Before;
                Shot(TEXT("SpecialPool"));
                break;
            }
            case 9:
            {
                const auto* Close = Hits.FindByPredicate([](const FZHit& R) { return R.Action == A::Close; });
                const auto* LastCard = Hits.FindByPredicate([&](const FZHit& R)
                    { return R.Action == A::InspectSpecial && R.Index == Game.SpecialPool.Last(); });
                OK = Close && LastCard && Close->Min.X > LastCard->Max.X && Press(A::Close) &&
                     SpecialFocus == INDEX_NONE && BattlePopup == A::SpecialPool;
                break;
            }
            case 10:
                OK = Press(A::InspectSpecial, Game.SpecialPool[0]) && Press(A::SpecialPool) &&
                     BattlePopup == A::None && SpecialFocus == INDEX_NONE;
                break;
            case 11:
                OK = Press(A::HandCard, 1) && ActiveToken() == 1 && SelectSpecial(8);
                break;
            case 12: OK = Press(A::HandCard, 8) && ActiveToken() < 0 && Hand.Find(8); break;
            case 13: Shot(TEXT("SpecialHand")); break;
            case 14: OK = Press(A::HandCard, 4) && ActiveToken() == 4; break;
            case 16: Shot(TEXT("SpecialTarget")); break;
            case 17:
                OK = Gesture(Point(4), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Find(4) && ActiveToken() == 4 && Hand.NextToken == 9;
                break;
            case 18:
                OK = Press(A::HandCard, 3);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(4) && Hand.Slots[2].Level == 3 && Hand.Find(1) && Hand.Find(2);
                break;
            case 19: OK = SelectSpecial(5); break;
            case 20:
                OK = Gesture(Point(5), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Count() == 6 && Hand.Slots[0].Advanced() && Hand.Slots[1].Level == 2;
                break;
            case 26: Shot(TEXT("SpecialTrail")); break;
            case 34: Shot(TEXT("SpecialHit")); break;
            case 36:
                OK = Gesture(Point(8), Point(Hand.Slots[0].Token));
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(8) && Hand.Slots[3].Card == Hand.Slots[0].Card && Hand.Slots[3].Advanced() &&
                      Hand.Slots[0].Advanced() && Hand.Slots[3].Token != Hand.Slots[0].Token && Hand.LastSpecial.Source == 0;
                break;
            case 42: Shot(TEXT("SpecialCopy")); break;
            case 44:
                OK = Gesture(Point(6), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(6) && Hand.Slots[4].Card >= 0 && Game.Cards[Hand.Slots[4].Card].Rank == 3;
                break;
            case 50:
                Shot(TEXT("SpecialSummon"));
                Hand.Slots[2] = {Hand.NextToken++, Game.Deck[0][2], HandRules::Breakthrough};
                break;
            case 51: OK = Press(A::HandCard, 7) && ActiveToken() == 7; break;
            case 52: OK = Press(A::HandCard, Hand.Slots[1].Token) && ActiveToken() == 7 && Hand.Find(7); break;
            case 53:
                OK = Press(A::HandCard, Hand.Slots[2].Token);
                Match->ApplyTestInputs(Game);
                OK &= !Hand.Find(7) && Hand.Slots[2].Advanced() && Game.Cards[Hand.Slots[2].Card].Rank == 3;
                break;
            case 54: Shot(TEXT("SpecialReforge")); break;
            case 55:
                // No green or blue troops remain. Selection is safe, dragging to the field discards.
                Hand.Slots[FirstSpecial + 1] = {Hand.NextToken++, INDEX_NONE, 0, Game.Tick, false, Game.SpecialPool[3]};
                break;
            case 56: OK = Press(A::HandCard, Hand.Slots[FirstSpecial + 1].Token) && ActiveToken() == Hand.Slots[FirstSpecial + 1].Token; break;
            case 58:
                OK = Gesture(Point(Hand.Slots[FirstSpecial + 1].Token), FieldPoint);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[FirstSpecial + 1].Token < 0 && !Hand.LastSpecial.Hits && Notice.Contains(TEXT("丢弃"));
                break;
            case 60: Shot(TEXT("SpecialDiscard")); break;
            case 61:
            {
                const int32 Midas = Game.HandConfig.Specials.IndexOfByPredicate(
                    [](const FSpecialCard& Card) { return Card.Id == 8; });
                if (Midas < 0) { OK = false; break; }
                Hand.Slots[FirstSpecial + 1] = {Hand.NextToken++, INDEX_NONE, 0, Game.Tick, false, Midas};
                Hand.Slots[2] = {Hand.NextToken++, Game.Deck[0][0], HandRules::Breakthrough};
                break;
            }
            case 63: OK = Press(A::HandCard, Hand.Slots[FirstSpecial + 1].Token) && ActiveToken() == Hand.Slots[FirstSpecial + 1].Token; break;
            case 64: Shot(TEXT("MidasTarget")); break;
            case 65:
                OK = Press(A::HandCard, Hand.Slots[2].Token);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Slots[FirstSpecial + 1].Token < 0 && Hand.Slots[2].Advanced() && Game.Cards[Hand.Slots[2].Card].Rank == 4;
                break;
            case 67:
                Shot(TEXT("MidasResult"));
                UE_LOG(LogTemp, Display, TEXT("ZGame special hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckSpecialList")))
        {
            const auto& Cards = Game.HandConfig.Specials;
            const int32 Meteor = Cards.IndexOfByPredicate(
                [](const FSpecialCard& Card) { return Card.Effect == ESpecialEffect::Bombard; });
            auto SummonIndex = [&](int32 UnitId)
            {
                return Cards.IndexOfByPredicate([UnitId](const FSpecialCard& Card)
                {
                    return Card.Effect == ESpecialEffect::SummonNeutral && Card.Params[0] == UnitId;
                });
            };
            const int32 Reaper = SummonIndex(2011), Judge = SummonIndex(2012);
            auto SummonDetail = [&](int32 Index)
            {
                const int32 Unit = Game.PlayerCardCount + Cards[Index].NeutralIndex;
                if (SpecialFocus != Index || AbilityCard != Unit || Inspect != EditingDeck()[Slot] ||
                    Game.Cards.Num() != Game.PlayerCardCount || Abilities.Offset != 0) return false;
                const auto& Portrait = Game.DeployUnit(Unit).Portrait(true, NeutralSide, EUnitForm::Advanced);
                return !Portrait.CardDir.IsEmpty() && Images.Contains(Portrait.CardDir / TEXT("1")) &&
                    !Hits.ContainsByPredicate([](const FZHit& Hit)
                    {
                        return Hit.Action == A::Promote || Hit.Action == A::Detail || Hit.Action == A::ToggleCardForm ||
                               Hit.Action == A::CardOdds || Hit.Action == A::EditAI || Hit.Action == A::AddCard ||
                               Hit.Action == A::RemoveCard;
                    });
            };
            const int32 Refresh = Cards.IndexOfByPredicate(
                [](const FSpecialCard& Card) { return Card.Effect == ESpecialEffect::RefreshBuildings; });
            const int32 Fortune = Cards.IndexOfByPredicate(
                [](const FSpecialCard& Card) { return Card.Effect == ESpecialEffect::Fortune; });
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2:
                GMCheckProfile = EncodeProfile();
                OK = Press(A::Roster, SpecialPane) && Pane == SpecialPane && Meteor >= 0;
                break;
            case 4:
                OK = !Press(A::Slot, 0) && !Press(A::Choose, 0) && !Press(A::SpecialPool) &&
                     Image(TEXT("card_hd/icons/skill_meteor")) != nullptr &&
                     Image(TEXT("card_hd/icons/skill_freeze")) != nullptr &&
                     Image(TEXT("card_hd/icons/skill_camp")) != nullptr;
                OK &= Judge >= 0 && Reaper >= 0 && Cards[Reaper].Icon == TEXT("card_hd/icons/skill_summonneutral") &&
                      Image(Cards[Reaper].Icon) && Image(TEXT("card_hd/icons/career_10")) && Image(TEXT("common/lobby/job10"));
                OK &= Refresh >= 0 && Cards[Refresh].Icon == TEXT("card_hd/icons/skill_refreshbuildings") &&
                      Image(Cards[Refresh].Icon) != nullptr;
                OK &= Fortune >= 0 && Cards[Fortune].Icon == TEXT("card_hd/icons/skill_fortune") &&
                      Image(Cards[Fortune].Icon) != nullptr;
                for (const auto& Entry : Cards)
                    if (Entry.RuleCard() || Entry.Effect == ESpecialEffect::SummonNeutral)
                        OK &= Image(Entry.Icon) != nullptr;
                for (int32 I = 0; I < FMath::Min(Cards.Num(), 12) && OK; ++I)
                    OK = Press(A::InspectSpecial, I) && SpecialFocus == I;
                OK &= Press(A::InspectSpecial, Meteor);
                break;
            case 6:
                OK = SpecialFocus == Meteor && GMCheckProfile == EncodeProfile();
                Shot(TEXT("SpecialList"));
                break;
            case 7: OK = Press(A::Preset, 1) && Pane == SpecialPane && SpecialFocus == Meteor; break;
            case 8: OK = Press(A::InspectSpecial, CampKit(11)) && SpecialFocus == CampKit(11); break;
            case 9: Shot(TEXT("CampDetail")); break;
            case 10: OK = Press(A::InspectSpecial, CampKit(12)) && SpecialFocus == CampKit(12); break;
            case 11: Shot(TEXT("EpicCampDetail")); break;
            case 13:
            {
                const auto P = (SpecialGrid.Bounds.Min + SpecialGrid.Bounds.Max) * .5;
                const float Row = SpecialGrid.Step / .3f;
                OK = SpecialGrid.MaxOffset > 0 && Gesture(P, P - FVector2D(0, Row)) &&
                     SpecialGrid.Offset > 0 && SpecialFocus == CampKit(12);
                break;
            }
            case 15: OK = Press(A::InspectSpecial, CampKit(13)) && SpecialFocus == CampKit(13); break;
            case 16: Shot(TEXT("LegendaryCampDetail")); break;
            case 17:
                // The six-column catalogue can extend past the reaper's row.
                SpecialGrid.Offset = FMath::Min(SpecialGrid.MaxOffset, (Reaper / 6) * (SpecialGrid.Step / .3f));
                break;
            case 18: OK = Press(A::InspectSpecial, Reaper) && SpecialFocus == Reaper; break;
            case 19: OK = SummonDetail(Reaper); Shot(TEXT("ReaperCollection")); break;
            case 20: OK = Press(A::Tip, 1) && Tip == 1; break;
            case 21: Shot(TEXT("ReaperHealth")); break;
            case 22: OK = Press(A::TipBack) && !Tip; break;
            case 23: OK = Press(A::InspectSpecial, Refresh) && SpecialFocus == Refresh; break;
            case 24: OK = !Press(A::Tip, 1); Shot(TEXT("RefreshBuildingsDetail")); break;
            case 25: OK = Press(A::InspectSpecial, Fortune) && SpecialFocus == Fortune; break;
            case 26: Shot(TEXT("FortuneDetail")); break;
            case 27: SpecialGrid.Offset = FMath::Min(SpecialGrid.MaxOffset, (Judge / 6) * (SpecialGrid.Step / .3f)); break;
            case 28: OK = Press(A::InspectSpecial, Judge); break;
            case 29: OK = SummonDetail(Judge); Shot(TEXT("JudgeCollection")); break;
            case 30: OK = Press(A::Tip, 10) && Tip == 10; break;
            case 31: Shot(TEXT("JudgeTrait")); break;
            case 32: OK = Press(A::TipBack) && !Tip; break;
            case 33: SpecialGrid.Offset = SpecialGrid.MaxOffset; break;
            case 34: OK = Press(A::InspectSpecial, Cards.Num() - 1) && SpecialFocus == Cards.Num() - 1; break;
            case 35: Shot(TEXT("RuleCollection")); break;
            case 36: OK = Press(A::Roster, EquipmentPane); break;
            case 37: OK = Pane == EquipmentPane && !Press(A::InspectSpecial, 0) && Press(A::Roster, SpecialPane); break;
            case 38: OK = SpecialGrid.Offset == 0 && SpecialFocus == 0 && Press(A::Roster, 0); break;
            case 39: OK = Pane == 0 && Press(A::Slot, 0); break;
            case 41:
                UE_LOG(LogTemp, Display, TEXT("ZGame special collection controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckEquipmentSets")))
        {
            const auto& Set = EquipmentSets[0];
            auto LobbyWithoutSetLink = [&]()
            {
                return Pane == BattleLobby && ChosenSlot == INDEX_NONE &&
                    !Hits.ContainsByPredicate([](const FZHit& Hit) { return Hit.Action == A::SetLink; });
            };
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2:
                OK = LobbyWithoutSetLink() && !Hits.ContainsByPredicate([](const FZHit& Hit)
                {
                    return Hit.Action == A::Roster && Hit.Index == EquipmentPane && Hit.Min.X > 210;
                });
                Shot(TEXT("BattleLobby"));
                break;
            case 3: OK = Press(A::Roster, EquipmentPane); break;
            case 4: OK = Press(A::SetLink, Equipment::Dawn) && SetTip == Equipment::Dawn; break;
            case 5: Shot(TEXT("SetPreview")); OK = !Press(A::Roster, BattleLobby) && !Press(A::FilterEquipment, 1); break;
            case 6: OK = Press(A::InspectEquipment, 17) && Pane == EquipmentPane && EquipmentFocus == 17; break;
            case 8: OK = EquipmentGrid.Offset > 0 && Press(A::InspectEquipment, 17) && Press(A::Roster, 0); break;
            case 10: OK = !Press(A::Play) && !Press(A::EquipmentSlot, 3); Shot(TEXT("TroopsOnly")); break;
            case 11: OK = Press(A::Roster, BattleLobby); break;
            case 13: OK = Press(A::EquipmentSlot, 0) && ChosenSlot == 0; break;
            case 14: OK = Press(A::FilterEquipment, SetFilter); break;
            case 15: OK = EquipmentFilter == SetFilter && !Press(A::InspectEquipment, 3) &&
                          !Press(A::InspectEquipment, 0) && !Press(A::InspectEquipment, 2) &&
                          Press(A::InspectEquipment, 8); break;
            case 16: Shot(TEXT("ActiveSetFilter")); break;
            case 17: OK = Press(A::Tip, 105, 0) && Tip == 105; break;
            case 18: OK = Press(A::TipBack) && !Tip && ChosenSlot == 0; break;
            case 19: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 20: OK = Press(A::InspectEquipment, 10) && ChosenSlot < 0 && Pane == EquipmentPane &&
                          EquipmentFocus == 10 && Set.Ids[0] == 0; break;
            case 21: OK = Press(A::InspectEquipment, 10) && Press(A::Roster, BattleLobby); break;
            case 23: OK = Press(A::EquipmentSlot, 0); break;
            case 25: OK = EquipmentFilter == 0 && Press(A::InspectEquipment, 8); break;
            case 27: OK = Press(A::Equip, 8) && ChosenSlot < 0 && Set.Ids[0] == 8; break;
            case 29: OK = LobbyWithoutSetLink() && Press(A::EquipmentSlot, 1); break;
            case 30: OK = Press(A::FilterEquipment, SetFilter); break;
            case 31: OK = !Press(A::InspectEquipment, 5) && !Press(A::InspectEquipment, 8) &&
                          !Press(A::InspectEquipment, 4) && Press(A::InspectEquipment, 9); break;
            case 32: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 33: Shot(TEXT("SetMissing")); break;
            case 34: OK = Gesture({10,10}, {10,10}) && !SetTip && Pane == BattleLobby && ChosenSlot == 1; break;
            case 37: Shot(TEXT("PassiveSetFilter")); break;
            case 38: OK = Press(A::Equip, 9) && Set.Ids[1] == 9; break;
            case 40: OK = Press(A::EquipmentSlot, 2); break;
            case 41: OK = EquipmentFilter == 0 && Press(A::FilterEquipment, SetFilter); break;
            case 42: OK = !Press(A::InspectEquipment, 9) && Press(A::InspectEquipment, 10); break;
            case 43: OK = Press(A::FilterEquipment, 0) && EquipmentFocus == 10; break;
            case 44: Shot(TEXT("PassiveChoices")); break;
            case 45: OK = Press(A::Equip, 10) && Set.Ids[2] == 10; break;
            case 47: OK = Press(A::EquipmentSlot, 3) && ChosenSlot == 3; break;
            case 49: OK = Press(A::InspectEquipment, 11); break;
            case 51: OK = Press(A::Equip, 11) && Set.Valid() && Set.Ids[3] == 11; break;
            case 53: OK = LobbyWithoutSetLink(); Shot(TEXT("PartyLobby")); break;
            case 54: OK = Press(A::Roster, EquipmentPane); break;
            case 55: OK = Press(A::FilterEquipment, SetFilter); break;
            case 56: OK = Press(A::InspectEquipment, 8); break;
            case 57: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 58: Shot(TEXT("PartyActive")); break;
            case 59: OK = Press(A::SetLink) && !SetTip; break;
            case 60: OK = Press(A::Roster, BattleLobby); break;
            case 61: OK = Press(A::Play) && InBattle && Game.HasSet(0, Equipment::ZombieParty); break;
            case 63: Game.Tick = 1; OK = Press(A::Cast) && AimDeathBook; break;
            case 65:
            {
                Shot(TEXT("BookAim"));
                OK = false;
                for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
                {
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    if (HitAt(P).Action != A::Select) continue;
                    OK = Gesture(P, P);
                    Match->ApplyTestInputs(Game);
                    OK &= !AimDeathBook && Game.Ready[0] > Game.Tick;
                    break;
                }
                break;
            }
            case 67: Shot(TEXT("BookBattle")); break;
            case 69:
                UE_LOG(LogTemp, Display, TEXT("ZGame equipment sets OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHeroSets")))
        {
            if (TestStep == 0) { Activate(A::Home); GMCheckProfile = EncodeProfile(); }
            if (TestStep == 2) OK = Press(A::Roster, EquipmentPane);
            if (TestStep == 4) OK = Press(A::FilterEquipment, SetFilter);
            if (TestStep >= 6 && TestStep < 36)
            {
                const int32 Group = (TestStep - 6) / 10;
                const int32 Id = int32(Equipment::EEffect::SoulHelm) + 3*Group;
                const int32 SetId = Equipment::UndeadCourt + Group;
                switch ((TestStep - 6) % 10)
                {
                case 0: FocusEquipment(Id+1); break;
                case 2: OK = Press(A::InspectEquipment, Id+1); break;
                case 3: OK = Press(A::PreviewRank, 5); break;
                case 5:
                    OK = EquipmentFocus == Id+1 && EquipmentRank == 5;
                    for (int32 I = Id; I < Id+3; ++I)
                        OK = OK && Image(Equipment::Cards[I].Icon) && Game.HandConfig.EquipmentRules[I].Set == SetId;
                    Shot(*FString::Printf(TEXT("HeroRank%d"), SetId));
                    break;
                case 6: OK = Press(A::SetLink, SetId); break;
                case 8: Shot(*FString::Printf(TEXT("HeroSet%d"), SetId)); break;
                case 9: OK = Press(A::InspectEquipment, Id) && !SetTip && EquipmentFocus == Id; break;
                }
            }
            if (TestStep == 37) OK = GMCheckProfile == EncodeProfile() && Press(A::Roster, BattleLobby);
            // Preview runs never save to the player's profile. Exercise all nine real picker entries.
            if (TestStep >= 39 && TestStep < 102)
            {
                const int32 I = (TestStep - 39) / 7;
                const int32 HeroKitSlot = 1 + I%3, Id = int32(Equipment::EEffect::SoulHelm) + I;
                switch ((TestStep - 39) % 7)
                {
                case 0: OK = Press(A::EquipmentSlot, HeroKitSlot) && ChosenSlot == HeroKitSlot; break;
                case 1: OK = Press(A::FilterEquipment, SetFilter); break;
                case 2: FocusEquipment(Id); break;
                case 4: OK = Press(A::InspectEquipment, Id); break;
                case 5: OK = Press(A::Equip, Id) && EquipmentSets[Preset].Ids[HeroKitSlot] == Id; break;
                case 6:
                    if (HeroKitSlot == 3)
                    {
                        const int32 SetId = Game.HandConfig.EquipmentRules[Id].Set;
                        OK = Game.EquipmentBuffs.FindChecked(SetId).Complete(EquipmentSets[Preset]);
                        Shot(*FString::Printf(TEXT("HeroLobby%d"), SetId));
                    }
                    break;
                }
            }
            if (TestStep == 103) OK = Press(A::Play) && InBattle && Game.HasSet(0, Equipment::DawnHymn);
            if (TestStep == 106) OK = Press(A::EquipmentSlot, 1) && InspectedEquipmentSlot() == 1;
            if (TestStep == 108) Shot(TEXT("HeroBattle"));
            if (TestStep == 110)
            {
                UE_LOG(LogTemp, Display, TEXT("ZGame hero sets OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHeavyArmor")))
        {
            const int32 Id = int32(Equipment::EEffect::HeavyArmor);
            if (TestStep == 0) { Activate(A::Home); GMCheckProfile = EncodeProfile(); }
            if (TestStep == 2) OK = Press(A::Roster, EquipmentPane);
            if (TestStep == 4) FocusEquipment(Id);
            if (TestStep >= 6 && TestStep < 21)
            {
                const int32 Rank = (TestStep - 6) / 3 + 1;
                if (TestStep % 3 == 0) OK = Press(A::PreviewRank, Rank);
                if (TestStep % 3 == 2)
                {
                    OK = EquipmentFocus == Id && EquipmentRank == Rank && Image(Equipment::Cards[Id].Icon) &&
                         Game.EquipmentText[Id].Ranks[Rank - 1].Passive.Contains(FString::Printf(TEXT("+%d"), 2 * Rank));
                    Shot(*FString::Printf(TEXT("HeavyArmorRank%d"), Rank));
                }
            }
            if (TestStep == 23 && (OK = GMCheckProfile == EncodeProfile()))
            {
                UE_LOG(LogTemp, Display, TEXT("ZGame heavy armor equipment ranks OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckEquipmentList")))
        {
            switch (TestStep)
            {
            case 0: Activate(A::Home); GMCheckProfile = EncodeProfile(); break;
            case 2: OK = Press(A::Roster, EquipmentPane) && Pane == EquipmentPane && ChosenSlot < 0; break;
            case 4: Shot(TEXT("EquipmentList")); break;
            case 5:
                OK = !Hits.ContainsByPredicate([](const FZHit& Hit)
                {
                    return Hit.Action == A::Preset || Hit.Action == A::SetActive || Hit.Action == A::EquipmentSlot ||
                           Hit.Action == A::Equip || (Hit.Action == A::InspectEquipment && Hit.Index == 6);
                }) && Press(A::FilterEquipment, 1);
                break;
            case 7: OK = !Press(A::InspectEquipment, 1) && Press(A::InspectEquipment, 8); break;
            case 9: OK = Press(A::PreviewRank, 3) && EquipmentRank == 3; break;
            case 11: Shot(TEXT("DeathBookPreview")); break;
            case 12: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 14: OK = !Press(A::FilterEquipment, 0) && Press(A::InspectEquipment, 11) && !SetTip &&
                          EquipmentFilter == 0 && EquipmentRank == 1 && EquipmentFocus == 11; break;
            case 16: OK = EquipmentGrid.Offset > 0 && Press(A::InspectEquipment, 11);
                     Shot(TEXT("MemberJump")); break;
            case 18: OK = Press(A::FilterEquipment, 2); break;
            case 20:
            {
                const auto P = (EquipmentGrid.Bounds.Min + EquipmentGrid.Bounds.Max) * .5;
                OK = Gesture(P, P + FVector2D(0, EquipmentGrid.MaxOffset + 20)) && EquipmentGrid.Offset == 0;
                break;
            }
            case 22: OK = !Press(A::InspectEquipment, 0) && Press(A::InspectEquipment, 2); break;
            case 24: OK = Press(A::PreviewRank, 5); break;
            case 26: Shot(TEXT("DualPassive")); break;
            case 27:
                Activate(A::Equip, 2);
                Activate(A::EquipmentSlot, 1);
                OK = Pane == EquipmentPane && ChosenSlot < 0 && GMCheckProfile == EncodeProfile() &&
                     Press(A::FilterEquipment, 1);
                break;
            case 29: OK = Press(A::InspectEquipment, 2) && Press(A::FilterEquipment, 0); break;
            case 31:
            {
                const auto P = (EquipmentGrid.Bounds.Min + EquipmentGrid.Bounds.Max) * .5;
                OK = Trackpad(P, FVector2D(0, -85)) && EquipmentGrid.Offset > 0 && EquipmentFocus == 2;
                Pointer = P;
                Wheel(-1);
                OK &= EquipmentGrid.Offset == 0;
                break;
            }
            case 33: OK = Press(A::FilterEquipment, DualFilter); break;
            case 35:
                for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
                    OK &= MatchesEquipment(Id) == (Id == int32(Equipment::EEffect::Draw) || Id == int32(Equipment::EEffect::Purse));
                OK &= EquipmentFocus == 2 && !Press(A::InspectEquipment, 0) && !Press(A::InspectEquipment, 1) &&
                      Press(A::InspectEquipment, 12);
                break;
            case 37: Shot(TEXT("DualFilter")); break;
            case 38: OK = Press(A::FilterEquipment, SetFilter); break;
            case 40:
                for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
                    OK &= MatchesEquipment(Id) == (Game.HandConfig.EquipmentRules[Id].Set != 0);
                OK &= EquipmentFocus == 0 && !Press(A::InspectEquipment, 12) && Press(A::InspectEquipment, 8);
                break;
            case 42: Shot(TEXT("SetFilter")); break;
            case 43: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 45: OK = Press(A::InspectEquipment, 11) && EquipmentFilter == SetFilter && EquipmentFocus == 11; break;
            case 47: OK = Press(A::FilterEquipment, 0) && GMCheckProfile == EncodeProfile(); break;
            case 49: FocusEquipment(int32(Equipment::EEffect::RevivalCrown)); break;
            case 51: OK = Press(A::InspectEquipment, int32(Equipment::EEffect::RevivalCrown)); break;
            case 52: OK = Press(A::SetLink, Equipment::AngelGrace); break;
            case 53: Shot(TEXT("AngelGrace")); break;
            case 54: OK = Press(A::SetLink) && !SetTip; break;
            case 55: FocusEquipment(int32(Equipment::EEffect::CourageSword)); break;
            case 57: OK = Press(A::SetLink, Equipment::Brotherhood); break;
            case 58: Shot(TEXT("Brotherhood")); break;
            case 59: OK = Press(A::InspectEquipment, int32(Equipment::EEffect::CourageSpear)); break;
            case 61: Shot(TEXT("CourageSpear")); break;
            case 62: FocusEquipment(int32(Equipment::EEffect::YomiBracers)); break;
            case 64: OK = Press(A::SetLink, Equipment::DemonCourt); break;
            case 65: Shot(TEXT("DemonCourt")); break;
            case 66: OK = Press(A::InspectEquipment, int32(Equipment::EEffect::Muramasa)); break;
            case 68:
                FocusEquipment(int32(Equipment::EEffect::FeatherRobe));
                OK = Press(A::PreviewRank, 1);
                break;
            case 70: Shot(TEXT("AngelRobe")); break;
            case 71: OK = Press(A::PreviewRank, 5); break;
            case 73: Shot(TEXT("AngelRobeMax")); break;
            case 74: FocusEquipment(int32(Equipment::EEffect::SpellDrop)); break;
            case 76: Shot(TEXT("SealEarring")); break;
            case 77: OK = Press(A::PreviewRank, 2); break;
            case 79: Shot(TEXT("SealEarringSecond")); break;
            case 80: OK = Press(A::PreviewRank, 5); break;
            case 82: Shot(TEXT("SealEarringMax")); break;
            case 83: FocusEquipment(int32(Equipment::EEffect::WaxSeal)); break;
            case 85: OK = Press(A::PreviewRank, 5); break;
            case 87: Shot(TEXT("WaxSealMax")); break;
            case 88: OK = Press(A::SetLink, Equipment::SilenceWager); break;
            case 90: Shot(TEXT("SilenceWager")); break;
            case 91:
                OK = Game.Buffs.Contains(Equipment::ContractBuff) &&
                     !Game.Buffs[Equipment::ContractBuff].Detail.IsEmpty() &&
                     Press(A::Tip, Equipment::ContractBuff, 0) && Tip == Equipment::ContractBuff;
                break;
            case 93: Shot(TEXT("ContractBuff")); break;
            case 94: OK = Press(A::TipBack) && !Tip && SetTip == Equipment::SilenceWager; break;
            case 96: OK = Press(A::SetLink) && !SetTip; break;
            case 98: OK = Press(A::Tip, Equipment::ContractBuff, 0) && Tip == Equipment::ContractBuff; break;
            case 100: OK = Press(A::TipBack) && !Tip; break;
            case 101: FocusEquipment(int32(Equipment::EEffect::DeathBook)); break;
            case 102:
                OK = Game.Buffs.Contains(105) && !Game.Buffs[105].Detail.IsEmpty() &&
                     Press(A::Tip, 105, 0) && Tip == 105;
                break;
            case 104: Shot(TEXT("DeathBookInfection")); break;
            case 105: OK = Press(A::TipBack) && !Tip && EquipmentRank == 1; break;
            case 106: OK = Press(A::PreviewRank, 5); break;
            case 107: OK = Press(A::Tip, 105, 0) && Tip == 105; break;
            case 108: OK = Press(A::TipBack) && !Tip && EquipmentRank == 5; break;
            case 109: OK = Press(A::SetLink, Equipment::ZombieParty); break;
            case 110: OK = Press(A::Tip, 105, 0) && Tip == 105; break;
            case 112: Shot(TEXT("ZombiePartyInfection")); break;
            case 113: OK = Press(A::TipBack) && !Tip && SetTip == Equipment::ZombieParty; break;
            case 114: OK = Press(A::SetLink) && !SetTip && EquipmentRank == 5; break;
            case 115: FocusEquipment(int32(Equipment::EEffect::CourageBow)); break;
            case 117: Shot(TEXT("CourageBow")); break;
            case 118: OK = Press(A::PreviewRank, 5); break;
            case 120: Shot(TEXT("CourageBowMax")); break;
            case 121: FocusEquipment(int32(Equipment::EEffect::FeatherRobe)); break;
            case 123: OK = Press(A::Tip, 116, 0) && Tip == 116; break;
            case 125: Shot(TEXT("RobeHolyShield")); break;
            case 126: OK = Press(A::TipBack) && !Tip && EquipmentRank == 1; break;
            case 127: OK = Press(A::PreviewRank, 5); break;
            case 129: OK = Press(A::Tip, 116, 0) && Tip == 116; break;
            case 131: Shot(TEXT("RobeHolyShieldMax")); break;
            case 132: OK = Press(A::TipBack) && !Tip && EquipmentRank == 5; break;
            case 133: FocusEquipment(int32(Equipment::EEffect::WingAegis)); break;
            case 135: OK = Press(A::Tip, 116, 0) && Tip == 116; break;
            case 137: Shot(TEXT("WingHolyShield")); break;
            case 138: OK = Press(A::TipBack) && !Tip; break;
            case 139:
                OK = GMCheckProfile == EncodeProfile();
                if (!OK) break;
                UE_LOG(LogTemp, Display, TEXT("ZGame equipment list OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckGMEquipmentRank")))
        {
            using E = Equipment::EEffect;
            const auto& Set = EquipmentSets[0];
            switch (TestStep)
            {
            case 0: Activate(A::Home); GMCheckProfile = EncodeProfile(); break;
            case 2: OK = Press(A::EquipmentSlot, 1); break;
            case 4: OK = Press(A::GMEquipmentRank, 4) && EquipmentRank == 4; break;
            case 6: OK = Press(A::InspectEquipment, int32(E::Mirror)) && EquipmentRank == 4; break;
            case 8: OK = Press(A::PreviewRank, 2) && PendingEquipmentRank == 4; break;
            case 10: OK = Press(A::CloseEquipment) && EncodeProfile() == GMCheckProfile; break;
            case 12: OK = Press(A::EquipmentSlot, 1) && PendingEquipmentRank == 1; break;
            case 14: OK = Press(A::GMEquipmentRank, 5); break;
            case 16: Shot(TEXT("GMEquipmentRank")); break;
            case 18: OK = Press(A::GMApplyEquipmentRank, int32(E::Income)) && Set.PassiveRank(E::Income) == 5; break;
            case 20: OK = Press(A::EquipmentSlot, 3) && PendingEquipmentRank == 1; break;
            case 22: OK = Press(A::GMEquipmentRank, 3); break;
            case 24: OK = Press(A::InspectEquipment, int32(E::Purse)) && EquipmentRank == 3; break;
            case 26: OK = Press(A::PreviewRank, 5); break;
            case 28: OK = Press(A::Equip, int32(E::Purse)) && Set.PassiveRank(E::Purse) == 3; break;
            case 30: OK = Press(A::EquipmentSlot, 0); break;
            case 32: OK = Press(A::InspectEquipment, int32(E::Frost)); break;
            case 34: OK = Press(A::GMEquipmentRank, 4); break;
            case 36: OK = Press(A::Equip, int32(E::Frost)) && Set.RankAt(0) == 4; break;
            case 38:
            {
                const FString Saved = EncodeProfile();
                DecodeProfile(GMCheckProfile);
                OK = !Set.HasGMRanks();
                DecodeProfile(Saved);
                OK &= Set.RankAt(0) == 4 && Set.RankAt(1) == 5 && Set.RankAt(2) == 1 && Set.RankAt(3) == 3 &&
                      !EquipmentSets[1].HasGMRanks() && !EquipmentSets[2].HasGMRanks() && EncodeProfile() == Saved;
                break;
            }
            case 40: Shot(TEXT("GMEquipmentLobby")); break;
            case 42: OK = Press(A::Play) && Game.GMUsed && !Game.Loadouts[1].HasGMRanks() &&
                          Game.Gold[0] == Game.HandConfig.InitialGold + 240 &&
                          Game.Tiles[Game.Castle[0]].Income == Game.Tiles[Game.Castle[1]].Income + 4; break;
            case 45: Game.Tick = 1; OK = Press(A::Cast) && Game.Slow == Game.Tick + 8 * BattleTime::Hz; break;
            case 47: OK = Press(A::EquipmentSlot, 1); break;
            case 49: Shot(TEXT("GMEquipmentBattle")); break;
            case 51:
                UE_LOG(LogTemp, Display, TEXT("ZGame GM equipment rank OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckEquipment")))
        {
            const auto& Set = EquipmentSets[0];
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2: OK = Press(A::EquipmentSlot, 3); break;
            case 4:
                for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
                    OK &= MatchesEquipment(Id) == (Equipment::IsCard(Id) && Equipment::Cards[Id].Passive && Set.SlotOf(Id) < 0);
                OK &= !Press(A::InspectEquipment, 0) && !Press(A::InspectEquipment, 1) &&
                      !Press(A::InspectEquipment, 2) && !Press(A::InspectEquipment, 6);
                Shot(TEXT("EmptySlotChoices"));
                break;
            case 6:
            {
                const auto P = (EquipmentGrid.Bounds.Min + EquipmentGrid.Bounds.Max) * .5;
                OK = Gesture(P, P - FVector2D(0, EquipmentGrid.MaxOffset + 10)) &&
                     EquipmentGrid.Offset == EquipmentGrid.MaxOffset;
                break;
            }
            case 8:
            {
                // Check the last eligible card even when new equipment has been appended.
                int32 LastCardId = Equipment::CardCount - 1;
                while (LastCardId >= 0 && !MatchesEquipment(LastCardId)) --LastCardId;
                OK = LastCardId >= 0 && Press(A::InspectEquipment, LastCardId) && EquipmentFocus == LastCardId;
                break;
            }
            case 10: OK = !Press(A::Play) && Gesture({10,10}, {10,10}) && ChosenSlot < 0 && Set.Ids[3] < 0; break;
            case 12: OK = Press(A::EquipmentSlot, 2); break;
            case 14: OK = Press(A::InspectEquipment, 7); break;
            case 16: OK = Press(A::Equip, 7) && Set.Ids[2] == 7 && ChosenSlot < 0; break;
            case 18: OK = Press(A::EquipmentSlot, 0); break;
            case 20: OK = Press(A::InspectEquipment, 2); break;
            case 22: OK = Press(A::Equip, 2) && Set.Active() == Equipment::EEffect::Draw && !Set.Has(Equipment::EEffect::Draw); break;
            case 24: OK = Press(A::EquipmentSlot, 0); break;
            case 26: OK = !Press(A::InspectEquipment, 2) && Press(A::InspectEquipment, 4); break;
            case 28: OK = Press(A::Equip, 4) && Set.Skill() == 2; break;
            case 30: OK = Press(A::EquipmentSlot, 3); break;
            case 32: OK = Press(A::InspectEquipment, 5); break;
            case 34: OK = Press(A::Equip, 5) && Set.Ids[3] == 5; break;
            case 36: OK = Press(A::Preset, 1) && EquipmentSets[1].Ids[3] == INDEX_NONE; break;
            case 38: OK = Press(A::Preset, 0) && Set.Valid(); break;
            case 40:
            {
                const FString Profile = EncodeProfile();
                const auto Prefix = Profile.Left(Profile.Find(TEXT(" equipment-v2")));
                DecodeProfile(Prefix + TEXT(" equipment-v1 3 1 5 4 6 7 0 1 2"));
                OK = Set.Skill() == 1 && Set.Ids[3] == INDEX_NONE && EquipmentSets[1].Skill() == 2 &&
                     EquipmentSets[1].Ids[1] == INDEX_NONE && EquipmentSets[1].Ids[2] == 7;
                DecodeProfile(Prefix + TEXT(" equipment-v2 4 1 6 5 0 2 7 6 3 6 1 2"));
                OK &= Set.Ids[2] == INDEX_NONE && Set.Ids[3] == 5 && EquipmentSets[1].Ids[2] == 7 &&
                      EquipmentSets[1].Ids[3] == INDEX_NONE && EquipmentSets[2].Ids[1] == INDEX_NONE;
                DecodeProfile(Prefix);
                OK &= Set.Skill() == 0 && Set.Ids[2] == 2;
                DecodeProfile(Profile);
                OK &= Set.Skill() == 2 && Set.Ids[1] == 1 && Set.Ids[2] == 7 &&
                      EquipmentSets[1].Skill() == 0 && EncodeProfile() == Profile;
                break;
            }
            case 42: OK = Press(A::Play) && InBattle && !Game.GMUsed && Game.Loadouts[0].Skill() == 2 &&
                          Game.Loadouts[0].Has(Equipment::EEffect::Fortify) &&
                          Game.Loadouts[0].Has(Equipment::EEffect::Mirror); break;
            case 60:
                Game.Tick = 1;
                OK = Game.DrawInterval(0) == Game.HandConfig.Interval + Game.HandConfig.DrawBonus &&
                     Press(A::Cast) && Game.Slow > Game.Tick && !Game.Haste;
                break;
            case 62: Shot(TEXT("EquippedBattle")); break;
            case 64:
            {
                // Force the effect for the capture without changing the deck or the configured rate.
                const int32 At = Game.Tiles[Game.Castle[0]].Adjacent[0];
                const int32 Count = Game.Army.Num();
                Hand.Slots[0] = {Hand.NextToken++, Game.Deck[0][0], 2};
                TGuardValue<int32> Guaranteed(Game.HandConfig.MirrorChance, HandRules::Scale);
                OK = Game.PlayCard(0, Hand.Slots[0].Token, At).IsEmpty() && Game.Army.Num() == Count + 2 &&
                     Hand.MirroredAt == Game.Tick;
                break;
            }
            case 73: Shot(TEXT("MirrorTriggered")); break;
            case 75:
                UE_LOG(LogTemp, Display, TEXT("ZGame equipment controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerAI")))
        {
            using E = EAIEdit;
            auto Click = [&](E Op, int32 Value = 0) { return Press(A::EditAI, int32(Op), Value); };
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2: OK = Press(A::Roster, 2) && Pane == 2; break;
            case 4: Shot(TEXT("TowerAIRoutes")); break;
            case 5: OK = Click(E::OpenTower, 1) && AIEditor.TowerKind == 1 &&
                         AIEditor.TowerDraft.Id == FAIRef::NearestInvader; break;
            case 7: Shot(TEXT("TowerAI")); break;
            case 8: OK = !Click(E::Tab, int32(EAIBlock::Action)) && !Click(E::Library) &&
                         !Click(E::Install, FAIRef::NearestEnemyMine) && Click(E::Install, 6); break;
            case 10: OK = !Click(E::Equip) && Click(E::Value, 50); break;
            case 12: Shot(TEXT("TowerAIParam")); break;
            case 13: OK = Click(E::Equip) && !AIEditor.Open && Game.TowerTargets[0].FindRef(1) == FAIRef{6,50}; break;
            case 14: OK = Press(A::TowerPage, 1); break;
            case 15: OK = Click(E::OpenTower, 2); break;
            case 17: OK = Click(E::Install, 18); break;
            case 19: OK = Click(E::Equip) && Game.TowerTargets[0].FindRef(2) == FAIRef{18}; break;
            case 21: NoticeTime = 0; break;
            case 22: Shot(TEXT("TowerAIEquipped")); OK = Press(A::TowerPage, 0); break;
            case 23: OK = Click(E::OpenTower, 1) && AIEditor.TowerDraft == FAIRef{6,50}; break;
            case 25: OK = Click(E::Install, 10); break;
            case 27: Shot(TEXT("TowerAIJob")); break;
            case 28: OK = Click(E::Value, 2); break;
            case 29: OK = Click(E::Value, 10) && AIEditor.TowerDraft == FAIRef{10,10}; break;
            case 30: OK = Click(E::Back) && Game.TowerTargets[0].FindRef(1) == FAIRef{6,50}; break;
            case 32: OK = Click(E::OpenTower, 1); break;
            case 34: OK = Click(E::Default) && !Game.TowerTargets[0].Contains(1) &&
                          Game.TowerTargets[0].FindRef(2) == FAIRef{18}; break;
            case 35: OK = Press(A::Roster, BattleLobby); break;
            case 36: OK = Press(A::Play) && InBattle && Game.TowerTargets[0].FindRef(2) == FAIRef{18}; break;
            case 38:
                UE_LOG(LogTemp, Display, TEXT("ZGame tower AI controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerHand")))
        {
            const int32 Arrow = HandRules::TowerToken(1);
            const int32 Cannon = HandRules::TowerToken(2);
            if (Capture && TestStep >= 46 && TestStep <= 48 && FParse::Param(FCommandLine::Get(), TEXT("ZTowerSaleSequence")))
            {
                Shot(*FString::Printf(TEXT("TowerSale-%04d"), FMath::RoundToInt(Clock * 1000)));
                if (TestStep == 48 && !Game.TowerSales.IsEmpty()) return;
            }
            switch (TestStep)
            {
            case 0: Activate(A::Home); break;
            case 2: OK = Press(A::Roster, 2) && Pane == 2; break;
            case 3: OK = Press(A::TowerSlot, 1); break;
            case 4: Shot(TEXT("TowerRoutes")); OK = Press(A::TowerPage, 1); break;
            case 5: OK = Press(A::RemoveTower, 2) && TowerPresets[0].Find(2) < 0; break;
            case 7: OK = Press(A::Preset, 1) && Pane == 2 && TowerPresets[1].Find(2) >= 0; break;
            case 9: OK = Press(A::Preset, 0) && Pane == 2 && TowerPresets[0].Find(2) < 0; break;
            case 10:
            {
                const auto Saved = EncodeProfile();
                DecodeProfile(Saved.Left(Saved.Find(TEXT(" towers-v1"))));
                OK = TowerPresets[0].Count() == 3;
                DecodeProfile(Saved);
                OK &= TowerPresets[0].Count() == 2 && TowerPresets[1].Count() == 3 && Saved == EncodeProfile();
                break;
            }
            case 11: Shot(TEXT("TowerUnequipped")); OK = Press(A::Roster, BattleLobby); break;
            case 12:
                OK = Press(A::Play) && Game.TowerSets[0].Find(2) < 0;
                Game.Tick = 1;
                Game.Gold[0] = 1200;
                Game.Auto = Game.RedAuto = false;
                break;
            case 14:
                OK = Point(Cannon).X < 0 && Point(Arrow).X > 0;
                Activate(A::Home);
                break;
            case 16: OK = Press(A::Roster, 2); break;
            case 17: OK = Press(A::TowerPage, 1); break;
            case 18: OK = Press(A::ApplyTower, 2) && TowerPresets[0].Count() == 3; break;
            case 19: OK = Press(A::Roster, BattleLobby); break;
            case 20:
                OK = Press(A::Play) && Game.TowerSets[0].Find(2) >= 0;
                Game.Tick = 1;
                Game.Auto = Game.RedAuto = false;
                Game.Gold[0] = 1200;
                Hand = {};
                for (int32 I = 0; I < 8; ++I)
                    Hand.Slots[I] = {I + 1, Game.Deck[0][I], I % 5};
                Hand.NextToken = 9;
                break;
            case 22:
                Shot(TEXT("Towers"));
                OK = Gesture(Point(Arrow), Point(Arrow)) && ActiveToken() < 0 && Notice.Contains(TEXT("额度不足"));
                Game.Tick = Game.HandConfig.TowerQuota.Interval - 1;
                Game.Step();
                OK &= Game.TowerStatus(0, 1).Available == 1 && Game.TowerStatus(0, 2).Available == 1;
                break;
            case 23:
                OK = Gesture(Point(Arrow), Point(Cannon)) && Hand.Count() == 8 && Game.Gold[0] == 1200;
                break;
            case 25:
            {
                OK = false;
                // Keep the hammer and platform clear of the castle in both UI layouts.
                for (int32 Cell : {Game.Castle[0] + 3, Game.Castle[0] + 1, Game.Castle[0] - 1})
                {
                    if (!Game.CanDrop(0, Arrow, Cell)) continue;
                    const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                    if (HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                    Game.Capture(Cell, 1);
                    OK = Game.Tiles[Cell].Side == 1 && Gesture(Point(Arrow), P);
                    Match->ApplyTestInputs(Game);
                    OK &= Game.Tiles[Cell].Side == 0 && Game.Tiles[Cell].Site == ESite::Tower &&
                          Game.Tiles[Cell].Tower == Game.TowerRoot(1) && Game.Tiles[Cell].Level == 1 &&
                          Game.Gold[0] == 1200 - Game.HandCost(0, Arrow) && Hand.Count() == 8;
                    OK &= Game.TowerBuilding(Game.Tiles[Cell]) == (Game.HandConfig.TowerBuildTicks > 0);
                    Shot(TEXT("TowerFoundation"));
                    break;
                }
                break;
            }
            case 26:
            {
                const int32 Cell = Game.Tiles.IndexOfByPredicate([](const FTile& T)
                    { return T.Site == ESite::Tower && T.Side == 0; });
                if (Cell < 0) { OK = false; break; }
                const auto& T = Game.Tiles[Cell];
                const int32 Duration = Game.HandConfig.TowerBuildTicks;
                const int32 Elapsed = Game.Tick - T.BuiltTick;
                if (Elapsed < Duration / 2)
                {
                    Game.Tick = T.BuiltTick + Duration / 2;
                    Shot(TEXT("TowerBuilding"));
                    return;
                }
                if (Selected != Cell)
                {
                    // Inspect a damaged, incomplete tower. Its health must not replace the progress bar.
                    Game.Tick = T.BuiltTick + Duration * 3 / 4;
                    Game.Tiles[Cell].HP -= 25;
                    OK = Press(A::Select, Cell) && Selected == Cell;
                    Shot(TEXT("TowerBuildingSelected"));
                    if (OK) return;
                    break;
                }
                if (Game.TowerBuilding(T))
                {
                    OK = TowerActions(0);
                    Game.Tick = T.BuiltTick + Duration;
                    if (OK) return;
                    break;
                }
                Shot(TEXT("TowerUpgradeFirst"));
                // Only the right-hand inspector keeps a close button.
                OK = TowerActions(1) && !Hits.ContainsByPredicate([&](const FZHit& R)
                    { return R.Action == A::Close && R.Min.X < UnitDetails.Bounds.Min.X; });
                break;
            }
            case 27:
            {
                OK = Point(Arrow).X > 0 && Press(A::Improve, 0) && Game.Tiles[Selected].Level == 2;
                if (OK)
                {
                    const int32 Next = Game.NextTower(Game.Tiles[Selected].Tower, 0);
                    Game.Gold[0] = Game.Towers[Next]->GetIntegerField(TEXT("price")) - 1;
                }
                break;
            }
            case 28: OK = TowerActions(1); Shot(TEXT("TowerUpgradeShort")); break;
            case 29:
            {
                const int32 Before = Game.Gold[0];
                OK = Press(A::Improve) && Notice.Contains(TEXT("金币不足")) &&
                     Game.Gold[0] == Before && Game.Tiles[Selected].Level == 2;
                NoticeTime = 0;
                ++Game.Gold[0];
                break;
            }
            case 31:
            {
                Shot(TEXT("TowerUpgradeReady"));
                const auto* Button = Hits.FindByPredicate([](const FZHit& R) { return R.Action == A::Improve; });
                if (!Button) { OK = false; break; }
                const FVector2D Label = (Button->Min + Button->Max) * .5 - FVector2D(0, 50);
                OK = HitAt(Label).Action == A::None && Gesture(Label, Label);
                Match->ApplyTestInputs(Game);
                OK &= Game.Tiles.IsValidIndex(Selected) && Game.Tiles[Selected].Level == 2;
                break;
            }
            case 32:
                OK = Press(A::Improve) && Game.Tiles[Selected].Level == 3 && Game.Gold[0] == 0;
                Game.Gold[0] = 1200;
                break;
            case 33:
            {
                const int32 Cell = Selected;
                const auto Empty = (Table->ProjectAt(Table->Centers[Game.Castle[0] + 2]) - Origin) / Ratio;
                OK = Gesture(Empty, Empty) && Selected == INDEX_NONE;
                Match->ApplyTestInputs(Game);
                OK &= Game.Tiles[Cell].Level == 3 && Game.Gold[0] == 1200;
                break;
            }
            case 34:
            {
                const int32 Cell = Game.Tiles.IndexOfByPredicate([](const FTile& T)
                    { return T.Site == ESite::Tower && T.Side == 0 && T.Level == 3; });
                OK = !Hits.ContainsByPredicate([](const FZHit& R) { return R.Action == A::Improve; }) &&
                     Cell != INDEX_NONE && Press(A::Select, Cell) && Selected == Cell;
                break;
            }
            case 35: OK = TowerActions(2); Shot(TEXT("TowerBranches")); break;
            case 36: OK = Press(A::Improve, 2) && Game.Tiles[Selected].Level == 4 && Hand.Count() == 8; break;
            case 37: Shot(TEXT("TowerSkills")); break;
            case 38:
                OK = TowerActions(0) && UnitDetails.Bounds.Max.Y > UnitDetails.Bounds.Min.Y;
                if (Mobile) OK &= Press(A::ToggleReport) && ReportOpen;
                break;
            case 40:
                if (Mobile)
                {
                    const auto Mid = (UnitDetails.Bounds.Min + UnitDetails.Bounds.Max) * .5;
                    OK = ScrollAt(Mid) == &UnitDetails && UnitDetails.Bounds.Max.Y < Ranks[0].Bounds.Min.Y;
                    if (UnitDetails.MaxOffset > 0)
                        OK &= Gesture(Mid, Mid - FVector2D(0, 60)) && UnitDetails.Offset > 0;
                }
                break;
            case 41: if (Mobile) Shot(TEXT("TowerSkillsReport")); break;
            case 42:
                if (Mobile) OK = Press(A::ToggleReport) && !ReportOpen;
                OK &= Press(A::Close) && Selected == INDEX_NONE;
                break;
            case 43:
                OK = Gesture(Point(Arrow), Point(Arrow)) && ActiveToken() < 0 && Notice.Contains(TEXT("额度不足")) &&
                     Game.TowerStatus(0, 1).KindCount == 1 && Game.TowerStatus(0, 2).CanBuild() &&
                     Gesture(Point(Cannon), Point(Cannon)) && ActiveToken() == Cannon;
                break;
            case 44: Shot(TEXT("TowersBuilt")); OK = Press(A::HandCard, Cannon) && ActiveToken() < 0; break;
            case 45:
            {
                const int32 Cell = Game.Tiles.IndexOfByPredicate([](const FTile& T)
                    { return T.Site == ESite::Tower && T.Side == 0 && T.Level == 4; });
                OK = Cell >= 0 && Press(A::Select, Cell) && Selected == Cell;
                break;
            }
            case 47:
            {
                const int32 Cell = Selected, Gold = Game.Gold[0];
                const int32 Refund = Game.TowerRefund(0, Cell);
                OK = Refund > 0 && Press(A::SellTower, Game.Tiles[Cell].TowerState.SaleToken) &&
                     Selected == INDEX_NONE && Game.Tiles[Cell].Site == ESite::Empty && Game.Gold[0] == Gold + Refund &&
                     Notice.Contains(TEXT("已出售")) && !Game.TowerStatus(0).TotalCount &&
                     !Game.TowerStatus(0, 1).CanBuild() && Game.TowerStatus(0, 2).CanBuild();
                break;
            }
            case 55: Shot(TEXT("TowerSold")); break;
            case 56: NoticeTime = 0; OK = Press(A::Odds); break;
            case 58: Shot(TEXT("TowerOdds")); break;
            case 60:
                UE_LOG(LogTemp, Display, TEXT("ZGame tower hand controls OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
        }
        // Record a drag merge, a timed refill of the vacated slot and a tap-to-merge breakthrough.
        else if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHandFX")))
        {
            switch (TestStep)
            {
            case 0:
                OK = Game.HandMode && Hand.Count() == 3 && Hand.Mines() == 1;
                Hand.MineCards.Reset();
                Hand.NextToken = 4;
                Game.Tick = 1;
                Game.Auto = Game.RedAuto = false;
                Hand.Elapsed = FMath::Max(0, Game.HandConfig.Interval - 25);
                for (int32 I = 0; I < 3; ++I)
                    Hand.Slots[I] = {I + 1, Game.Deck[0][0], I + 1};
                break;
            case 2: OK = Press(A::HandCard, 1) && ActiveToken() == 1; break;
            case 4: OK = Press(A::HandCard, 1) && ActiveToken() == INDEX_NONE; break;
            case 6:
                OK = Gesture(Point(1), Point(2));
                Match->ApplyTestInputs(Game);
                OK &= Hand.Count() == 2 && Hand.Slots[1].FromMerge && Hand.Slots[1].Level == 3;
                break;
            case 36:
                Hand.Elapsed = Game.HandConfig.Interval - 1;
                OK = Match->Step(Game) && Hand.Count() == 3 && Hand.Slots[0].ArrivalTick == Game.Tick &&
                     !Hand.Slots[0].FromMerge && Hand.Slots[0].Token == 5;
                break;
            case 64: OK = Press(A::HandCard, 3); break;
            case 66:
            {
                const int32 Before = Game.Gold[0], Refund = Game.HandConfig.MergeRefund(6);
                OK = Press(A::HandCard, 4);
                Match->ApplyTestInputs(Game);
                OK &= Hand.Count() == 2 && Hand.Slots[1].FromMerge && Hand.Slots[1].Advanced() &&
                      Game.Gold[0] == Before + Refund && (!Refund || Notice.Contains(FString::Printf(TEXT("返还 %d 金"), Refund)));
                break;
            }
            case 96:
                UE_LOG(LogTemp, Display, TEXT("ZGame hand FX OK mobile=%d"), Mobile);
                TestStep = -1;
                return;
            }
            if (Capture) Shot(*FString::Printf(TEXT("FX-%03d"), TestStep));
        }
        else switch (TestStep)
        {
        case 0:
            OK = Game.HandMode && Hand.Count() == Game.HandConfig.Opening && Hand.Mines() == 1 && Game.Deck[1] == Decks[0];
            Game.Tick = 1;
            Game.Auto = Game.RedAuto = false;
            break;
        case 2: Shot(TEXT("Opening")); break;
        case 4:
            // This fixture deploys a merged unit and a mine without waiting for income.
            Game.Gold[0] = Game.HandConfig.Cost[Game.Cards[Game.Deck[0][0]].Rank - 1] + Game.MineBuildPrice(0, 0);
            Hand.MineCards.Reset();
            Hand.NextToken = Capacity + 1;
            for (int32 I = 0; I < Game.HandConfig.TroopCapacity; ++I)
                Hand.Slots[I] = {I + 1, Game.Deck[0][I == 1 ? 0 : I % DeckSize], I < 2 ? 3 : I == 7 ? 5 : I % 4 + 1};
            for (int32 I = Game.HandConfig.TroopCapacity; I < Capacity; ++I)
                Hand.Slots[I] = Game.SpecialPool.IsValidIndex(I - Game.HandConfig.TroopCapacity)
                    ? FHandCard{I + 1, INDEX_NONE, 0, INDEX_NONE, false, Game.SpecialPool[I - Game.HandConfig.TroopCapacity]}
                    : FHandCard{I + 1, Game.Deck[0][0]};
            Hand.AddMine(INDEX_NONE);
            Hand.AddMine(Game.Tick);
            break;
        case 6:
            OK = Point(0).X < 0 && Hand.Count() == Capacity && Hand.Mines() == 2 && Point(Capacity + 2).X < 0;
            for (int32 Token = 1; Token <= Capacity + 1; ++Token)
            {
                const auto P = Point(Token);
                const bool Upper = Token > FirstSpecial && Token <= Capacity;
                OK &= P.X > 0 && HitAt(P).Index == Token && (P.Y < (Mobile ? 633 : 898)) == Upper;
            }
            Shot(TEXT("Full"));
            break;
        case 8:
        {
            const int32 Before = Game.Gold[0];
            OK = Gesture(Point(1), Point(2));
            Match->ApplyTestInputs(Game);
            OK &= Hand.Count() == Capacity - 1 && Hand.Slots[1].Advanced() && Hand.Slots[1].Token == Capacity + 3 &&
                  Game.Gold[0] == Before + Game.HandConfig.MergeRefund(6);
            break;
        }
        case 10:
        case 13:
        {
            const bool Mine = TestStep == 13;
            OK = false;
            for (int32 Cell : Game.Tiles[Game.Castle[0]].Adjacent)
            {
                if (!Game.CanDrop(0, Capacity + 1, Cell)) continue;
                const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
                if (HitAt(P).Action != A::Select || Table->Pick(Origin + P * Ratio) != Cell) continue;
                if (!Mine) Game.Capture(Cell, 1);
                OK = Game.Tiles[Cell].Side == (Mine ? 0 : 1) && Gesture(Point(Mine ? Capacity + 1 : Capacity + 3), P);
                Match->ApplyTestInputs(Game);
                OK &= Game.Tiles[Cell].Side == 0 && Hand.Count() == Capacity - 2 &&
                    (Mine ? Game.Tiles[Cell].Site == ESite::Mine && !Hand.Find(Capacity + 1) && Hand.Mines() == 1 :
                    Game.Army.Num() == 1 && Game.Army[0].Cell == Cell && Game.Army[0].Form == EUnitForm::Advanced);
                break;
            }
            break;
        }
        case 15: OK = !Press(A::Cast, 1) && !Press(A::Cast, 2) && Press(A::Cast) && Game.Haste > Game.Tick; break;
        case 17: OK = Press(A::Odds); break;
        case 19:
            for (int32 I = FirstSpecial; I < Capacity; ++I)
            {
                const int32 Token = Hand.Slots[I].Token;
                const auto Over = HitAt(Point(Token));
                OK &= Over.Action == A::HandCard && Over.Index == Token;
            }
            Shot(TEXT("Odds"));
            break;
        case 20: OK = Press(A::BattleDeck) && BattlePopup == A::BattleDeck; break;
        case 21:
            for (int32 I = 0; I < DeckSize; ++I)
                OK &= Press(A::Slot, I) && Inspect == Game.Deck[0][I] && BattlePopup == A::BattleDeck;
            Shot(TEXT("BattleDeck"));
            break;
        case 22:
        {
            Activate(A::Home);
            const FString Profile = EncodeProfile();
            DecodeProfile(TEXT("0 0 0 1002 1001 1003 1004 1005 1006 1007 1008"));
            OK = Game.ValidDeck(Decks[0]) && Decks[0][0] == 1 && Decks[0][1] == 0;
            DecodeProfile(TEXT("7 12 0 1 decks-v3 1001 1002 1003 1004 1005 1006 1007 1008 2001 2002 ")
                          TEXT("2001 2002 2003 2004 2005 2006 2007 2010 1001 1002 1001 1003 1005 1006 2005 0 0 0 0 0 ")
                          TEXT("cards-v2 1001 4 17 6 1 equipment-v2 0 1 2 -1 0 2 1 -1 0 1 2 -1 towers-v1 1 2 3 3 2 1 1 2 3"));
            OK &= Decks[0] == TArray<int32>({0, 1, 2, 3, 4, 5, 6, 7}) &&
                  Decks[1] == TArray<int32>({8, 9, 10, 11, 12, 13, 14, 15}) && Game.Deck[0] == Decks[1] &&
                  Decks[2] == TArray<int32>({0, 2, 4, 5, 1}) && Game.Cards[0].Shards == 17 &&
                  Game.Cards[0].AdvMats == 6 && EquipmentSets[1].Ids[1] == 2 && Game.TowerSets[0].Kinds[0] == 3;
            DecodeProfile(TEXT("7 12 0 1 1002 1001 1003 1004 1005 1006 1007 1008 ")
                          TEXT("2001 2002 2003 2004 2005 2006 2007 2010 1005 1006 2005 2006 1007 1008 2007 2010 ")
                          TEXT("cards-v2 1001 4 17 6 1 equipment-v2 0 1 2 -1 0 2 1 -1 0 1 2 -1 towers-v1 1 2 3 3 2 1 1 2 3"));
            OK &= ActivePreset == 1 && Game.Deck[0] == Decks[1] && Decks[0][0] == 1 && Decks[1][0] == 8 &&
                  Decks[2] == TArray<int32>({4, 5, 0, 1, 6, 7, 2, 3}) && Game.Cards[0].Advanced && Game.Cards[0].Shards == 17 &&
                  Game.Cards[0].AdvMats == 6 && EquipmentSets[1].Ids[1] == 2 && Game.TowerSets[0].Kinds[0] == 3;
            for (const auto& Deck : Decks) OK &= Game.ValidDeck(Deck);
            const FString Migrated = EncodeProfile();
            DecodeProfile(Migrated);
            OK &= EncodeProfile() == Migrated;
            DecodeProfile(Profile);
            OK &= EncodeProfile() == Profile;
            break;
        }
        case 23: Shot(TEXT("Lobby")); break;
        case 24: OK = Press(A::Slot, DeckSize - 1) && Pane == 0 && Inspect == EditingDeck().Last(); break;
        case 25:
            Shot(TEXT("Deck"));
            OK = Press(A::Slot, DeckSize - 2) && Inspect == EditingDeck().Last(1) &&
                 Press(A::Slot, DeckSize - 1) && Inspect == EditingDeck().Last() && !Press(A::Slot, DeckSize);
            break;
        case 26: OK = Press(A::CardOdds) && ShowCardOdds; break;
        case 28: Shot(TEXT("CardOdds")); break;
        case 30: OK = Press(A::CardOdds) && !ShowCardOdds; break;
        case 32: OK = Press(A::CardOdds) && ShowCardOdds; break;
        case 34: OK = Gesture({80, 80}, {80, 80}) && !ShowCardOdds; break;
        case 35: OK = Press(A::Roster, BattleLobby); break;
        case 36: OK = Press(A::EquipmentSlot, 0) && ChosenSlot == 0; break;
        case 38: Shot(TEXT("Equipment")); break;
        case 39: OK = !Press(A::Play) && !Press(A::CardOdds) && Press(A::InspectEquipment, 3) && EquipmentFocus == 3; break;
        case 40: Shot(TEXT("Codex")); break;
        case 41: OK = Press(A::InspectEquipment, 4) && EquipmentFocus == 4; break;
        case 42: Shot(TEXT("Staff")); break;
        case 43: OK = !Press(A::InspectEquipment, 5) && Press(A::CloseEquipment) && ChosenSlot < 0; break;
        case 45: OK = Press(A::EquipmentSlot, 1) && ChosenSlot == 1; break;
        case 47: OK = Press(A::InspectEquipment, 5) && EquipmentFocus == 5; break;
        case 48: Shot(TEXT("Shield")); break;
        case 49: OK = !Press(A::InspectEquipment, 2) && !Press(A::InspectEquipment, 1); break;
        case 51: OK = Gesture({10, 10}, {10, 10}) && ChosenSlot < 0; break;
        // Start another match with a mixed active deck while viewing a different preset.
        case 53: OK = Press(A::Preset, 1); break;
        case 54:
        {
            ApplySwap(2, Decks[0][2]);
            ApplySwap(4, Decks[0][4]);
            ApplySwap(6, Decks[0][6]);
            OK = EditingDeck()[4] == Decks[0][4] && EditingDeck()[6] == Decks[0][6];
            const FString Full = EncodeProfile();
            ApplySwap(0, Decks[0][5]);
            OK &= Notice.Contains(TEXT("史诗卡最多")) && EncodeProfile() == Full;
            ApplySwap(0, Decks[0][7]);
            OK &= Notice.Contains(TEXT("传说卡最多")) && EncodeProfile() == Full;
            break;
        }
        case 55: OK = Press(A::SetActive) && ActivePreset == 1 && Decks[1][2] == Decks[0][2] &&
                      Press(A::Roster, BattleLobby); break;
        case 56: OK = Press(A::Preset, 0); break;
        case 57:
            OK = Press(A::Play) && InBattle && Game.Deck[0] == Decks[1] && Game.Deck[1] == Decks[1] &&
                 Match->Tape.Setup.Deck[0].Num() == DeckSize && Match->Tape.Setup.Deck[1] == Match->Tape.Setup.Deck[0];
            Game.RedAuto = false;
            while (OK && Game.Tick < Game.DrawInterval(1)) OK = Match->Step(Game);
            OK &= Game.Hands[1].Count() + Game.Hands[1].Mines() == Game.HandConfig.Opening + 2;
            for (const auto& Card : Game.Hands[1].Slots)
                if (Card.IsTroop()) OK &= Decks[1].Contains(Card.Card);
            break;
        case 58:
            OK = Algo::CountIf(Hits, [](const FZHit& Hit) { return Hit.Action == A::Center; }) == 2 &&
                 Press(A::Reset) && Overview;
            break;
        case 59:
            OK = Press(A::Center, 1) && !Overview && Selected == Game.Castle[1];
            break;
        case 60:
            OK = Press(A::Center, 0) && Selected == Game.Castle[0];
            break;
        case 61: TapKey(EKeys::Tab, 9); break;
        case 63:
            OK = Selected == Game.Castle[1] && Table->Pan.X > 0;
            Shot(TEXT("EnemyCastle"));
            TapKey(EKeys::SpaceBar, 32);
            break;
        case 65:
            OK = Selected == Game.Castle[0] && Table->Pan.X < 0;
            Shot(TEXT("HomeCastle"));
            break;
        case 66:
            UE_LOG(LogTemp, Display, TEXT("ZGame hand controls OK mobile=%d"), Mobile);
            TestStep = -1;
            return;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame hand controls failed at %d"), TestStep);
            TestStep = -1;
        }
        else ++TestStep;
    };
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckAICommands")))
    {
        using E = EAIEdit;
        auto Click = [&](E Op, int32 Value = 0) { return Press(A::EditAI, int32(Op), Value); };
        bool OK = Preview;
        switch (TestStep)
        {
        case 0:
            OK &= Game.Commands[0].IsEmpty() && !Press(A::CommandMenu) && !Press(A::ToggleCommand);
            Activate(A::Home);
            Activate(A::Roster, 0);
            Activate(A::Choose, Decks[ActivePreset][0]);
            break;
        case 1: OK &= Press(A::EditAI, int32(E::Open)) && AIEditor.Open; break;
        case 2: OK &= Click(E::Tab, int32(EAIBlock::Modifier)); break;
        case 3: OK &= Click(E::Install, FAIRef::Command) && AIEditor.Panel == EAIPanel::Commands; break;
        case 4: OK &= Click(E::NewCommand) && AINameInput; break;
        case 5: AINameInput->SetText(FText::FromString(TEXT("  冲锋  "))); break;
        case 6: OK &= Click(E::SaveName) && !AINameInput && AIEditor.Draft.Rules[0].CommandName == TEXT("冲锋"); break;
        case 8: OK &= Click(E::Select, 1); break;
        case 9: OK &= Click(E::Install, FAIRef::Command) && AIEditor.CommandOptions.Num() == 1; break;
        case 11: OK &= Click(E::NewCommand) && AINameInput; break;
        case 12: AINameInput->SetText(FText::FromString(TEXT("集结"))); break;
        case 13: OK &= Click(E::SaveName) && AIEditor.Draft.Rules[1].CommandName == TEXT("集结"); break;
        case 14: EditAI(E::Sandbox, 0); OK &= AIEditor.Sandbox && AIEditor.Sandbox->Commands[0].Num() == 2; break;
        case 15: OK &= Click(E::ToggleCommand) && AIEditor.Sandbox->ActiveCommands[0].Contains(TEXT("冲锋")); break;
        case 17: OK &= Click(E::Back); break;
        case 18: OK &= Click(E::Equip, -1) && !AIEditor.Open; break;
        case 19: OK &= Press(A::EditAI, int32(E::Open)) && AIEditor.Open; break;
        case 20: OK &= Click(E::Tab, int32(EAIBlock::Modifier)); break;
        case 21: OK &= Click(E::Install, FAIRef::Command); break;
        case 22: OK &= Click(E::AskDeleteCommand, 1) && AIEditor.Panel == EAIPanel::DeleteCommand; break;
        case 23: OK &= Click(E::Dismiss, 1) && AIEditor.CommandOptions.Num() == 2; break;
        case 24: OK &= Click(E::AskDeleteCommand, 1); break;
        case 26:
        {
            OK &= Click(E::ConfirmDeleteCommand, 1) && AIEditor.CommandOptions.Num() == 1;
            TArray<FString> Options;
            Game.ProgramFor(0, Inspect).AppendCommands(Options);
            OK &= Options == TArray<FString>{TEXT("冲锋")};
            break;
        }
        case 27: OK &= Click(E::Dismiss); break;
        case 28: OK &= Click(E::Library); break;
        case 29: OK &= Trackpad((AITemplates.Bounds.Min + AITemplates.Bounds.Max) * .5, {0,-900}); break;
        case 30: OK &= Click(E::Load, 1011) && AIEditor.Name == TEXT("集结·冲锋"); break;
        case 32: OK &= Click(E::Equip, -1) && !AIEditor.Open; break;
        case 33:
        {
            // A second unit supplies three more names to exercise the upward wrap.
            auto& Other = Game.Programs[0].Add(Game.Cards[Decks[ActivePreset][1]].Id);
            for (const TCHAR* Name : {TEXT("回防"), TEXT("突袭"), TEXT("守卫")})
            {
                auto& R = Other.Rules.AddDefaulted_GetRef();
                R.Id = Other.Rules.Num();
                R.Modifier = {FAIRef::Command};
                R.CommandName = Name;
                R.Actions.Add({4});
            }
            Activate(A::Roster, BattleLobby);
            break;
        }
        case 34:
            OK &= Press(A::Play) && InBattle && Game.Commands[0].Num() == 4 && Game.ActiveCommands[0].IsEmpty();
            while (OK && Game.Tick < 1) OK = Match->Step(Game);
            break;
        case 37: OK &= !CommandMenuOpen && !Press(A::ToggleCommand) && Press(A::CommandMenu) && CommandMenuOpen; break;
        case 38:
        {
            auto Get = [&](int32 I) { return Hits.FindByPredicate([&](const FZHit& R)
                { return R.Action == A::ToggleCommand && R.Index == I; }); };
            OK &= Get(0) && Get(1) && Get(2) && Get(3) && Get(0)->Min.Y == Get(2)->Min.Y &&
                Get(0)->Max.X < Get(1)->Min.X && Get(1)->Max.X < Get(2)->Min.X && Get(3)->Max.Y < Get(0)->Min.Y;
            OK &= Press(A::ToggleCommand) && Game.ActiveCommands[0].Contains(TEXT("冲锋"));
            break;
        }
        case 40: OK &= Press(A::ToggleCommand, 3) && Game.ActiveCommands[0].Num() == 2; break;
        case 41: OK &= Press(A::CommandMenu) && !CommandMenuOpen; break;
        case 43: OK &= !Press(A::ToggleCommand) && Game.ActiveCommands[0].Num() == 2 && Press(A::CommandMenu); break;
        case 44: OK &= Press(A::ToggleCommand) && Game.ActiveCommands[0].Num() == 1; break;
        case 45: OK &= Press(A::Center, 1) && Selected == Game.Castle[1] && !CommandMenuOpen; break;
        case 46: OK &= Press(A::Center) && Selected == Game.Castle[0]; break;
        case 47: OK &= Press(A::Reset) && Overview; break;
        case 48: OK &= Press(A::ViewMode) && Table->bTopDown; break;
        case 49:
            UE_LOG(LogTemp, Display, TEXT("AI command controls OK (mobile=%d)"), Mobile);
            TestStep = INDEX_NONE;
            return;
        }
        if (Capture && (TestStep == 7 || TestStep == 10 || TestStep == 16 || TestStep == 25 || TestStep == 31 ||
                        TestStep == 36 || TestStep == 39 || TestStep == 42))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Commands-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        if (!OK) UE_LOG(LogTemp, Error, TEXT("AI command controls failed at step %d"), TestStep);
        TestStep = OK ? TestStep + 1 : INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckHand")))
        return CheckHandControls();
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckUnitAI")))
    {
        using E = EAIEdit;
        auto Click = [&](E Op, int32 Value = 0) { return Press(A::EditAI, int32(Op), Value); };
        bool OK = Preview;
        // Scroll past the first page and let the next paint register the remaining presets.
        if (AIEditor.Panel == EAIPanel::Library && AITemplates.Offset == 0 &&
            AITemplates.MaxOffset > 0 && (TestStep == 15 || TestStep == 25 || TestStep == 54) &&
            Trackpad((AITemplates.Bounds.Min + AITemplates.Bounds.Max) * .5, {0,-160}))
            return;
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckShieldAI")))
        {
            // Exercise both parameter pickers on the third rule of the home-defense template.
            switch (TestStep)
            {
            case 0:
            {
                Activate(A::Home);
                Activate(A::Roster, 0);
                const int32 Infantry = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
                if (Infantry >= 0) Activate(A::Choose, Infantry);
                else OK = false;
                break;
            }
            case 1: OK &= Press(A::EditAI,int32(E::Open)) && AIEditor.Open; break;
            case 2: OK &= Click(E::Library); break;
            case 3: OK &= Click(E::Load,1006) && AIEditor.Draft.Rules.Num() == 5; break;
            case 4: OK &= Click(E::Select,2); break;
            case 6: OK &= Click(E::Pick,FAIEditor::SlotKey(EAIBlock::Action,0)); break;
            case 8:
                if (Capture) FScreenshotRequest::RequestScreenshot(TEXT("InfantryShieldOptions.png"),true,false);
                break;
            case 9: OK &= Click(E::Value,5); break;
            case 10: OK &= Click(E::Pick,FAIEditor::SlotKey(EAIBlock::Condition,0)); break;
            case 11: OK &= Click(E::Value,5); break;
            case 12:
            {
                const auto& R = AIEditor.Draft.Rules[2];
                OK &= R.Complete && R.Actions[0] == FAIRef{1,5} && R.Conditions[0] == FAIRef{21,5};
                if (Capture) FScreenshotRequest::RequestScreenshot(TEXT("InfantryShieldRule.png"),true,false);
                break;
            }
            case 13:
                UE_LOG(LogTemp, Display, TEXT("Infantry shield AI selection OK (mobile=%d)"), Mobile);
                TestStep=INDEX_NONE;
                return;
            }
            if (!OK)
                UE_LOG(LogTemp, Error, TEXT("Infantry shield AI failed at step %d"), TestStep);
            TestStep = OK ? TestStep + 1 : INDEX_NONE;
            return;
        }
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
            case 0: Activate(A::Home); Activate(A::Roster, 0); break;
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
            case 11:
                OK &= !Click(E::Redo) && Click(E::Rename) && AINameInput;
                if (AINameInput)
                {
                    AINameInput->SetText(FText::FromString(TEXT("回防小队")));
                    EditAI(E::SaveName, 0);
                }
                OK &= !AINameInput && UI.Name==TEXT("回防小队");
                break;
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
            case 46: OK &= Click(E::Library); break;
            case 47: OK &= Click(E::Load,1008) && UI.Draft.TemplateId==1008 && UI.Name==TEXT("只攻击敌方金矿"); break;
            case 48: OK &= Click(E::Library); break;
            case 49: OK &= Click(E::Load,1009) && UI.Draft.TemplateId==1009 && UI.Name==TEXT("优先攻击防御塔"); break;
            case 50: OK &= Click(E::Library); break;
            case 51: OK &= Click(E::Load,1006) && UI.Draft.TemplateId==1006 && UI.Draft.Rules.Num()==5; break;
            case 52: OK &= Click(E::Library); break;
            case 53: OK &= Trackpad(Center,{0,-160}); break;
            case 54: OK &= Click(E::Load,1010) && UI.Draft.TemplateId==1010 && UI.Draft.Rules.Num()==4; break;
            case 55:
            {
                const auto& Cast = UI.Draft.Rules[0];
                const auto& Attack = UI.Draft.Rules[1];
                OK &= Cast.Complete && Cast.Conditions.Num()==1 && Cast.Conditions[0]==FAIRef{21,0} &&
                    Cast.Actions.Num()==1 && Cast.Actions[0]==FAIRef{1,0} &&
                    Attack.Complete && Attack.Target==FAIRef{FAIRef::NearestInRadius,4};
                break;
            }
            case 56: OK &= Click(E::Library); break;
            case 57: OK &= Click(E::Load,1002) && UI.Draft.Rules.Num()==3 &&
                UI.Draft.Rules[1].Target==FAIRef{FAIRef::NearestInRadiusWithCastle,3}; break;
            case 58: OK &= Click(E::Tab,int32(EAIBlock::Action)); break;
            case 59: OK &= Click(E::Help,101) && UI.Help && UI.HelpTopic==101; break;
            case 60: OK &= UI.Block==EAIBlock::Action && !Game.AI.Table(UI.Block).Rows.FindChecked(1).Tip.IsEmpty(); break;
            case 61: OK &= Click(E::Dismiss) && !UI.Help; break;
            case 62:
                UE_LOG(LogTemp, Display, TEXT("Unit AI templates OK (mobile=%d)"), Mobile);
                TestStep=INDEX_NONE;
                return;
            }
            if (Capture && (TestStep==8 || TestStep==12 || TestStep==14 || TestStep==17 || TestStep==18 ||
                            TestStep==25 || TestStep==32 || TestStep==38 || TestStep==58 || TestStep==60))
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
            return CheckAIExample(*this, TestStep, Capture, OK, Press, Gesture, Trackpad);
        switch (TestStep)
        {
        case 0: Activate(A::Home); break;
        case 1: OK &= Press(A::Roster, 0); break;
        case 2: OK &= Press(A::EditAI, int32(E::Open)) && AIEditor.Open; break;
        case 3: OK &= AIEditor.Panel==EAIPanel::Blocks && AIEditor.Block==EAIBlock::Condition && Click(E::Library); break;
        case 4: OK &= Click(E::Load,1002) && AIEditor.Draft.TemplateId == 1002; break;
        case 5: OK &= Click(E::Select,1); break;
        case 6: OK &= Click(E::Socket,32); break;
        case 8: OK &= Click(E::Install,1); break;
        case 10: OK &= Click(E::Value,100) && AIEditor.Draft.Rules[1].Conditions[0].A == 100; break;
        case 11: OK &= Click(E::Up,1) && AIEditor.Rule == 0; break;
        case 12: OK &= Click(E::Down,0) && AIEditor.Rule == 1; break;
        case 13: OK &= !Click(E::Sandbox) && Click(E::Help,-1) && AIEditor.Help && AIEditor.HelpTopic == -1; break;
        case 14: OK &= Click(E::Dismiss) && !AIEditor.Help; break;
        case 15:
            // Exercise the sandbox controls directly while the entry button is hidden.
            EditAI(E::Sandbox,0);
            OK &= AIEditor.Sandbox.IsValid();
            break;
        case 16: OK &= Click(E::Scenario,1); break;
        case 17: OK &= Click(E::Pause) && AIEditor.Paused; break;
        case 18: OK &= Click(E::Next) && AIEditor.Sandbox->Tick == 1; break;
        case 19: OK &= Click(E::Pause); break;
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
        case 64: OK &= !Click(E::Redo) && AIEditor.Draft.Rules.Num()==3; break;
        case 65: OK &= Click(E::Library); break;
        case 66: OK &= Click(E::Default) && Game.Programs[0].IsEmpty(); break;
        case 67: OK &= Press(A::Roster, BattleLobby); break;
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
        case 24:
        {
            const int32 Other = Game.MapFor(!Mobile);
            OK = Press(A::SelectMap, Other) && Pane == BattleLobby && MapIndex == Other;
            const auto Profile = EncodeProfile();
            MapIndex = Game.MapFor(Mobile);
            DecodeProfile(Profile);
            OK &= MapIndex == Other;
            break;
        }
        case 25: OK = Press(A::Play) && InBattle && Game.MapId == (Mobile ? 101 : 102); break;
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckTowerSale")))
    {
        const int32 Cell = Game.Castle[0] + 1;
        auto& Tile = Game.Tiles[Cell];
        const int32 Root = Game.TowerRoot(4);
        const int32 Cost = Game.Towers[Root]->GetIntegerField(TEXT("price"));
        bool OK = true;
        switch (TestStep)
        {
        case 0:
            Game.Auto = Game.RedAuto = false;
            Speed = 0;
            Game.Tick = 0;
            Game.Gold[0] = Cost * 2;
            Tile.Marker = 1;
            OK = Game.Build(0, Cell, Root).IsEmpty() && Press(A::BuildMode) && ChoosingSite;
            Game.Tick = BattleTime::Hz;
            break;
        case 1:
        {
            if (Table->BuildBlend < 1) return;
            const auto P = (Table->ProjectAt(Table->Centers[Cell]) - Origin) / Ratio;
            OK = Gesture(P, P) && Selected == Cell;
            break;
        }
        case 2:
            OK = TowerActions(1);
            CaptureSite(TEXT("TowerSale"));
            break;
        case 3:
            OK = Press(A::SellTower, Tile.TowerState.SaleToken) &&
                 Selected == INDEX_NONE && Tile.Site == ESite::Empty && Game.Gold[0] == Cost + Cost * 7 / 10;
            break;
        case 4:
            Game.Tick += BattleTime::FromTenths(3);
            CaptureSite(TEXT("TowerSold"));
            break;
        default:
            OK = !HasControl(A::SellTower) && Tile.Marker == 1 &&
                 (Mobile || (Press(A::Build, Cell, INDEX_NONE, EKeys::MiddleMouseButton) && TowerCell == INDEX_NONE)) &&
                 Press(A::Build, Cell) && TowerCell == Cell;
            if (OK) UE_LOG(LogTemp, Display, TEXT("ZGame construction tower sale OK mobile=%d"), Mobile);
            break;
        }
        if (!OK) UE_LOG(LogTemp, Error, TEXT("ZGame construction tower sale failed at step %d"), TestStep);
        if (!OK || ++TestStep > 5) TestStep = INDEX_NONE;
        return;
    }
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCheckMagicAttack")))
    {
        const int32 Angel = Game.Deck[0][7], Mage = Game.Deck[0][6], Bomber = Game.Deck[0][4];
        bool OK = Game.Cards[Angel].Id == 1008 && Game.Cards[Mage].Id == 1007 && Game.Cards[Bomber].Id == 1005;
        switch (TestStep)
        {
        case 0:
            Game.Tick = 1;
            OK &= Game.GMSpawn(0, Game.Rows / 2 * Game.Cols + Game.Cols / 2, Angel, true).IsEmpty();
            if (OK) SelectedSoldier = Game.Army.Last().Serial;
            break;
        case 1: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 2: Game.Army.Last().Angel.SwordUntil = Game.Tick + 1; break;
        case 3: ++Game.Tick; break; // The open tooltip must revert with the icon.
        case 4:
            ClearTip();
            OK &= Game.GMSpawn(0, Game.Army.Last().Cell + 1, Bomber, true).IsEmpty();
            if (OK) SelectedSoldier = Game.Army.Last().Serial;
            break;
        case 5: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 6: OK &= Press(A::Pause); break;
        case 7: OK &= Press(A::Home); break;
        case 8:
            Game.Cards[Mage].Stars = 4;
            Game.Cards[Mage].Advanced = true;
            OK &= Press(A::Slot, 6) && Inspect == Mage;
            break;
        case 9: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 10: CompareCard(7, Mage); break;
        case 11: OK &= Press(A::Tip, -2) && Tip == -2; break;
        case 12: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 13:
            Activate(A::CancelSwap);
            Inspect = Game.Deck[1][3];
            OK &= Game.Cards[Inspect].Id == 2004;
            Game.Cards[Inspect].Stars = 3;
            break;
        case 14: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 15: Game.Cards[Inspect].Stars = 4; break;
        case 16: ClearTip(); Inspect = Bomber; break;
        case 17: OK &= Press(A::Tip, 2) && Tip == 2; break;
        case 18: OK &= Press(A::Tip, 10, 0) && Tip == 10 && TipInlineLink == 0; break;
        case 19: ClearTip(); CompareCard(6, Bomber); break;
        case 20: OK &= Press(A::Tip, 2) && Tip == 2; break;
        default:
            UE_LOG(LogTemp, Display, TEXT("Basic attack UI check OK"));
            TestStep = INDEX_NONE;
            return;
        }
        if (!OK)
        {
            UE_LOG(LogTemp, Error, TEXT("Basic attack UI check failed at step %d"), TestStep);
            TestStep = INDEX_NONE;
            return;
        }
        if (Capture && TestStep != 6 && TestStep != 7)
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BasicAttack-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), TestStep), true, false);
        ++TestStep;
        return;
    }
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
            Activate(A::Roster, 0);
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
        const auto* Scene = Image(Idle.DetailBackground());
        const auto* Backdrop = Image(Idle.Background);
        if (!Backdrop || (Idle.Background.EndsWith(TEXT("-hd")) && Backdrop->GetNumMips() < 2) ||
            !Scene || Scene->GetSizeX() < 908 || Scene->GetSizeY() < 424 || DetailBackgrounds.Num() > 2)
        {
            UE_LOG(LogTemp, Error, TEXT("ZGame card backdrop check failed on %s"), *Idle.Background);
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
        if (Capture && (!Advanced || Idle.Background != Card.Idle.Background ||
                        Card.Id == 1005 || Card.Id == 1006 || Card.Id == 1008 || Card.Id == 2002 ||
                        Card.Id == 2005 || Card.Id == 2006 || Card.Id == 2007))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("CardArt-%s-%s.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), *FPaths::GetCleanFilename(Idle.CardDir)), true, false);
        return;
    }
    if (Preview && FParse::Param(FCommandLine::Get(), TEXT("ZCheckSkillRanges")))
        return CheckRangePreview(*this, TestStep, Capture, Press);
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
        {
            OK &= Press(A::Home);
            Activate(A::Roster, 0);
        }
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
    auto ChooseAndCompare = [&](int32 Card)
    {
        const int32 Target = Slot;
        return Press(A::Choose, Card) && !Comparing && Inspect == Card && Slot == Target &&
               Press(A::Detail) && Comparing;
    };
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
                           EKeys::LeftMouseButton, From == A::Choose ? .3f : 0.f) && !Comparing && DragCard == INDEX_NONE;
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
                Success = Drag(A::Choose, 3, 2) && EditingDeck()[2] == 3 && Game.ValidDeck(EditingDeck()) && SwapTime > 0;
            break;
        case 20:
            if (Mobile)
            {
                // A tap outside the current deck only inspects the card.
                if (!RaceMenuOpen && !HasControl(A::Slot) && Press(A::Choose, 1) && Inspect == 1 && !Comparing &&
                    EditingDeck() == Game.Deck[1] && Press(A::Rank, 4) && Press(A::RaceMenu))
                    return; // Wait for the dropdown's hit regions.
                Success = Press(A::Race, 2) && !RaceMenuOpen &&
                          Game.Cards[Inspect].RaceId == 2 && Game.Cards[Inspect].Rank == 4;
                break;
            }
            // Editing another preset must not change the active deck.
            Success = Drag(A::Slot, 2, 2, A::Choose) && EditingDeck()[2] == 2 && Game.Deck[0] == Decks[0] &&
                      Slot == 2 && Inspect == 2 && SwapTime > 0 && !Candidates.Offset;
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
            if (!RaceMenuOpen && Press(A::Rank, 4) && Press(A::RaceMenu))
                return;
            Success = Press(A::Race, 2) && FilterRank == 4 && FilterRace == 2 && !RaceMenuOpen;
            break;
        case 29:
            Success = ChooseAndCompare(15);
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
            // Range is appended after the buff in the link list, but appears before it on screen.
            Success = !Press(A::Tip, 15) && Press(A::None, 15) && !Tip &&
                      Ability.Links.Num() == 2 && Ability.Spans.Num() == 5 &&
                      Ability.Spans[0].LinkIndex == 1 && Ability.Spans[1].LinkIndex == 0 &&
                      Ability.Links[1].Shape == ESkillArea::Square && Ability.Links[1].Radius == 0 &&
                      Ability.Spans[2].LinkIndex == INDEX_NONE && Ability.Spans[3].LinkIndex == INDEX_NONE &&
                      Ability.Spans[4].LinkIndex == INDEX_NONE;
            break;
        }
        case 49:
            Success = !Press(A::Tip, 15, 2) && Press(A::Tip, 15, 0) && Tip == 15 && TipInlineLink == 0 &&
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
            Success = Mobile ? ChooseAndCompare(7) : Press(A::Choose, 7) && Inspect == 7 && !Comparing;
            break;
        case 72:
            Success = !Mobile || (ScrollAt(Candidates.Bounds.Min) == nullptr && Press(A::CancelSwap));
            break;
        case 73:
        {
            if (RaceMenuOpen)
            {
                Success = Press(A::Race, 1) && !Candidates.Offset && !RaceMenuOpen;
                break;
            }
            const auto Start = Candidates.Bounds.Min + FVector2D(80, 40);
            Success = Gesture(Start, Start + FVector2D(0, 150)) && Candidates.Offset < Candidates.MaxOffset;
            Pointer = Start;
            Wheel(-.5f);
            Success &= FMath::IsNearlyEqual(Candidates.Offset, Candidates.MaxOffset - 150 - .5f * Candidates.Step, .1f);
            Wheel(1);
            if (Success && Candidates.Offset > 0 && Press(A::RaceMenu))
                return;
            Success = false;
            break;
        }
        case 74:
            if (!RaceMenuOpen && !Candidates.MaxOffset && !ScrollAt(Candidates.Bounds.Min) && Press(A::RaceMenu))
                return;
            Success = Press(A::Race, 0) && !FilterRace && !RaceMenuOpen;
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
        {
            // Details follow each slot click while the ghost stays selected for comparison.
            const auto Before = EditingDeck();
            if (Mobile)
                Success = Press(A::Slot, 4) && Game.Cards[Inspect].Id == 2003;
            else
                Success = Press(A::Choose, 10) && Inspect == 10 && !Comparing &&
                          Press(A::Slot, 4) && Inspect == Before[4] && !Comparing &&
                          Press(A::Slot, 6) && Slot == 6 && Inspect == Before[6] && SwapCandidate == 10;
            Success &= !Comparing && EditingDeck() == Before;
            break;
        }
        case 81:
        {
            const auto& C = Game.Cards[Inspect];
            const FString Before = EncodeProfile();
            Success = AbilityCard == Inspect && Press(A::ToggleCardForm) && !C.Advanced && C.DisplayName(InspectForm) == C.AdvName &&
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
                      (Mobile ? Pane == 1 : Comparing && Slot == 6 && Inspect == 10 && ProposedDeck()[6] == 10);
            break;
        case 84:
            Success = Mobile ? Press(A::Detail)
                             : Press(A::CancelSwap) && Inspect == EditingDeck()[6] && SwapCandidate == INDEX_NONE;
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
                Success = Drag(A::Slot, 0, 14, A::Choose) && NoticeTime > 0 && Notice.Contains(TEXT("传说卡最多"));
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
            Expected[6] = 0;
            Expected[7] = 1;
            Success = Game.ValidDeck(EditingDeck()) && EditingDeck() == Expected && Game.Deck[0] == Expected;
            break;
        }
        case 100:
            Success = Press(A::Roster, 0) && Press(A::Preset, 2);
            break;
        case 101:
            Success = Press(A::Slot, 6) && Press(A::Roster, AllCardsPane) && Pane == AllCardsPane &&
                      Inspect == EditingDeck()[6] && !Candidates.Offset;
            break;
        case 102:
        {
            if (RaceMenuOpen)
            {
                Success = Press(A::Race, 2) && FilterRank == 4 && FilterRace == 2 && !RaceMenuOpen;
                break;
            }
            // The desktop collection uses the deck strip's space for a third row.
            int32 Visible = 0;
            Success = !HasControl(A::Slot) && !HasControl(A::TowerList);
            for (const auto& Hit : Hits)
                if (Hit.Action == A::Choose)
                {
                    const auto Actual = HitAt((Hit.Min + Hit.Max) * .5);
                    Success &= Hit.Index == Visible && Actual.Action == A::Choose && Actual.Index == Visible;
                    ++Visible;
                }
            if (Success && Visible == FMath::Min(Game.Cards.Num(), Mobile ? 8 : 18) &&
                HasControl(A::More) == (Visible < Game.Cards.Num()) && Press(A::Rank, 4) && Press(A::RaceMenu))
                return;
            Success = false;
            break;
        }
        case 103:
            Success = !HasControl(A::More) && Press(A::Choose, 15) && Inspect == 15 && !Comparing &&
                      Press(A::Detail) && Comparing;
            break;
        case 104:
            Success = Press(A::CancelSwap) && Pane == AllCardsPane && Inspect == 15 && !Comparing;
            break;
        case 105:
            Success = Press(A::Roster, 0) && Pane == 0 && !FilterRace && !FilterRank;
            break;
        case 106:
            Success = HasControl(A::Slot) && HasControl(A::TowerList) == !HandRules::Enabled &&
                      HasControl(A::Choose) == !Mobile && (!Mobile || Press(A::Detail));
            break;
        case 107:
            Success = !HasControl(A::Race) && Press(A::RaceMenu) && RaceMenuOpen;
            break;
        case 108:
        {
            // A tap on the grid outside the menu must only dismiss it, even in replacement mode.
            const auto Point = Candidates.Bounds.Max - FVector2D(90, 60);
            const int32 Before = Inspect;
            Success = !HasControl(A::Choose) && !ScrollAt(Point) && ScrollAt(RaceOptions.Bounds.Min) == &RaceOptions &&
                      Gesture(Point, Point) && !RaceMenuOpen && Inspect == Before && !Comparing && !FilterRace;
            break;
        }
        case 109:
            Success = Press(A::RaceMenu) && RaceMenuOpen;
            break;
        case 110:
        {
            // A larger roster must let us pick the last race without scrolling the cards underneath.
            if (RaceOptions.MaxOffset > 0 && !RaceOptions.Offset)
            {
                const auto Start = RaceOptions.Bounds.Max - FVector2D(40, 20);
                if (Gesture(Start, Start - FVector2D(0, RaceOptions.MaxOffset + 10)) &&
                    RaceOptions.Offset == RaceOptions.MaxOffset && RaceMenuOpen && !Candidates.Offset)
                    return;
                break;
            }
            int32 LastRace = 0;
            for (const auto& Card : Game.Cards)
                LastRace = FMath::Max(LastRace, Card.RaceId);
            Success = Press(A::Race, LastRace) && FilterRace == LastRace && !RaceMenuOpen && !Candidates.Offset;
            break;
        }
        case 111:
            Success = HasControl(A::Choose) && !HasControl(A::Race) && Press(A::RaceMenu);
            for (const auto& Hit : Hits)
                if (Hit.Action == A::Choose)
                    Success &= Game.Cards[Hit.Index].RaceId == FilterRace;
            break;
        case 112:
            Success = Hits.ContainsByPredicate([&](const FZHit& Hit) { return Hit.Action == A::Race && Hit.Index == FilterRace; }) &&
                      Press(A::Race, 0) && !FilterRace && CandidateCards().Num() == Game.Cards.Num();
            break;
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
                                    TestStep == 100 || TestStep == 101 || TestStep == 104 || TestStep == 106 ||
                                    TestStep == 107 || TestStep == 110 || TestStep == 111 ||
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
        Success = ChooseAndCompare(6) && !Game.ValidDeck(ProposedDeck());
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
        if (!RaceMenuOpen && Press(A::RaceMenu))
            return;
        Success = Press(A::Race, 1) && FilterRace == 1 && !RaceMenuOpen;
        break;
    case 16:
        Success = ChooseAndCompare(2) && EditingDeck() == Game.Deck[1] && Game.ValidDeck(ProposedDeck());
        break;
    case 17:
        Success = Press(A::CancelSwap) && !Comparing && EditingDeck() == Game.Deck[1];
        break;
    case 18:
        Success = ChooseAndCompare(2);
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
        Success = !Press(A::Roster, 3) && Press(A::Roster, AllCardsPane) && Pane == AllCardsPane;
        break;
    case 28:
        Success = Press(A::Roster, BattleLobby) && Pane == BattleLobby;
        break;
    case 29:
        // Keep -ZMap=103 through the lobby so the same build checks run on sand and stone.
        Success = Press(A::SelectMap, Game.MapId == SunkenPassId ? MapIndex : Game.MapFor(Mobile)) && Pane == BattleLobby;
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
        Success = Press(A::Center, 1) && !Overview && Selected == Game.Castle[1] &&
                  Press(A::Center, 0) && Selected == Game.Castle[0];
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
            const FFixed Chance = Mage.Crit;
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
        if (!Gesture(Point, Point, EKeys::RightMouseButton) || Game.Gold[0] != Gold)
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
        Success = CheckBattlePan();
        break;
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
        // No troops or report rows yet. All slots must come from the active preset.
        Success = !HasControl(A::Troop) && !HasControl(A::Slot) && Press(A::BattleDeck) &&
                  BattlePopup == A::BattleDeck && !Paused;
        break;
    case 107:
    {
        const FString Before = EncodeProfile();
        Success = Game.Tick > GMCheckTick && Game.Deck[0] == Decks[ActivePreset] &&
                  !HasControl(A::Choose) && !HasControl(A::Promote);
        for (int32 I = 0; I < DeckSize; ++I)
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
        Success = HasControl(A::Troop) && Press(A::Slot, DeckSize - 1) && Inspect == Decks[ActivePreset].Last() &&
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
        const auto* LastCard = Hits.FindByPredicate([](const FZHit& Hit) { return Hit.Action == A::Slot && Hit.Index == DeckSize - 1; });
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
