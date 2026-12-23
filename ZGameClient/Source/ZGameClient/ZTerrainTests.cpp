#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZCombatVisual.h"
#include "ZTable.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTerrainStatusTest, "ZGame.Landscape.TerrainStatus",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTerrainStatusTest::RunTest(const FString&)
{
    using namespace ZGame;
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Ground = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Flyer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1008; });
    if (Ground < 0 || Flyer < 0)
        return false;
    G.Programs[0].Add(1001); // Isolate terrain icons and movement multipliers.
    auto Reset = [&]()
    {
        G.Start(G.MapFor(false), 312);
        G.Gold[1] = 0;
        G.Tick = BattleTime::FromTenths(7);
    };
    Reset();
    const int32 Lava = G.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Terrain == 103; });
    const int32 Swamp = G.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Terrain == 101; });
    const int32 Ice = G.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Terrain == 104; });
    if (Lava < 0 || Swamp < 0 || Ice < 0 || !G.GMSpawn(0, Lava, Ground, false).IsEmpty())
        return false;
    auto Has = [&](int32 Id)
    {
        return G.BuffIcons(G.Army[0]).Contains(G.Buffs.Find(Id));
    };
    auto Advance = [&](int32 End) { while (G.Tick < End && G.Winner == -2) G.Step(); };
    const int32 First = G.Tick + BattleTime::Hz;
    const FFixed HP = G.MaxHP(G.Army[0]);
    TestTrue(TEXT("Burn icon before the first damage tick or health bar"), Has(101) && !G.Army[0].ShowHealth(G.Tick));
    G.Army[0].Next = Lava + 1;
    G.Army[0].Progress = .99f;
    G.Step();
    TestTrue(TEXT("Adjacent lava retains the entry timer"), G.Army[0].Cell == Lava + 1 && G.Army[0].Burn.NextHit == First);
    G.Cards[Ground].Speed = 0;
    Advance(First - 1);
    TestFixedEqual(*this, TEXT("No hit on the global second"), G.Army[0].HP, HP);
    G.Step();
    TestTrue(TEXT("One full interval deals unmitigated damage"), G.Army[0].HP == HP - 20 &&
             G.Impacts.Num() == 1 && G.Impacts[0].Terrain == 103 && G.Army[0].ShowHealth(First));
    FHitVisual Hit;
    Hit.Observe(G.Impacts[0], 1700);
    TestNull(TEXT("Damage over time has no melee impact"), Hit.Event);
    G.Army[0].Cell = Swamp;
    G.Step();
    TestTrue(TEXT("Two independent icons and poison slow"), Has(101) && Has(104) &&
             G.BuffIcons(G.Army[0]).Num() == 2 && G.MoveRate(G.Army[0]) == .7f);
    G.Army[0].Cell = Lava;
    G.Step();
    TestTrue(TEXT("Returning refreshes without stacking or resetting damage"),
             G.Army[0].Burn.NextHit == First + BattleTime::Hz && G.MoveRate(G.Army[0]) == .7f);
    G.Army[0].Cell = Ice;
    G.Step();
    TestTrue(TEXT("Standing ice overrides residual slow"), G.MoveRate(G.Army[0]) == .5f && Has(108));
    Advance(First + BattleTime::Hz + 1);
    TestTrue(TEXT("Poison uses max health alongside fixed burn damage"),
             FixedNear(G.Army[0].HP, HP - 40 - HP * .08f, .001f));
    Advance(First + 3 + 2 * BattleTime::Hz);
    TestTrue(TEXT("Chill, freeze, burn and poison are all represented"),
             Has(108) && Has(102) && Has(101) && Has(104) && G.BuffIcons(G.Army[0]).Num() == 4);
    G.Buffs[108].Sprite.Empty();
    TestTrue(TEXT("No placeholder or unused space for an unconfigured icon"),
             !Has(108) && G.BuffIcons(G.Army[0]).Num() == 3);
    Advance(First + 2 + 3 * BattleTime::Hz);
    TestTrue(TEXT("Poison expires exactly three seconds after exit"), !Has(104) && Has(101));
    G.Step();
    TestTrue(TEXT("Burn expires independently during freeze"), !Has(101) && Has(102));

    Reset();
    // Exercise raw flying/terrain rules without the angel shielding itself.
    G.Programs[1].Add(1008, FAIProgram{});
    if (!G.GMSpawn(1, Lava, Flyer, false).IsEmpty())
        return false;
    G.Cards[Flyer].Speed = 0;
    Advance(First);
    TestTrue(TEXT("Flying protects from lava and its icon"), G.Impacts.IsEmpty() && G.BuffIcons(G.Army[0]).IsEmpty());
    G.Army[0].Cell = Swamp;
    G.Step();
    TestTrue(TEXT("Flying does not protect from swamp"), Has(104) && G.MoveRate(G.Army[0]) == .7f);
    G.Army[0].HP = 1;
    Advance(First + BattleTime::Hz + 1);
    TestTrue(TEXT("Environmental death awards no kill and reports only the remaining HP"),
             G.Army.IsEmpty() && G.Deaths.Num() == 1 && G.Kills[0] == 0 && G.Reports[1][Flyer].Taken == 1);
    return true;
}

// Side-by-side comparison on a temporary preview board. Keep the HUD visible to check
// the icon row before and after damage, during a freeze, and once the soldier thaws.
void AZBattleHUD::CheckTerrainFX()
{
    using namespace ZGame;
    if (!TestStep)
    {
        const int32 Card = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
        if (!Preview || !InBattle || !Game.Horizontal || !Game.Army.IsEmpty() || Card == INDEX_NONE)
        {
            UE_LOG(LogTemp, Error, TEXT("Use -ZAutoBattle -ZCheckUI -ZCheckTerrainFX on a fresh landscape map"));
            TestStep = INDEX_NONE;
            return;
        }
        Speed = 0;
        Game.Auto = false;
        Game.Tick = 0;
        Game.Gold[1] = 0;
        const int32 Middle = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
        Game.Cards[Card].Speed = 0;
        for (int32 TerrainId : {103, 104, 101})
        {
            const int32 Cell = Middle - 1 + Game.Army.Num();
            auto& T = Game.Tiles[Cell];
            T.Side = T.Marker = INDEX_NONE;
            T.Terrain = TerrainId;
            if (!Game.GMSpawn(0, Cell, Card, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Terrain preview placement failed"));
                TestStep = INDEX_NONE;
                return;
            }
        }
        Table->Setup(Game, Mobile);
        const auto& Center = Table->Centers[Middle];
        Table->Zoom = Mobile ? 2.1f : 2.5f;
        Table->Pan = {Center.Y, Center.X + 65};
    }
    const int32 N = TestStep++ - 6;
    SamplePreview(N, 0);
    if (N == 95)
    {
        Table->Zoom = 1;
        if (!Mobile)
            SelectedSoldier = Game.Army.Last().Serial;
    }
    if ((N == 16 || N == 55 || N == 87 || N == 108 || N == 124 || N == 146) &&
        FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Terrain-%s-%03d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
    if (N == 150)
    {
        UE_LOG(LogTemp, Display, TEXT("Terrain preview complete, compact %d"), Mobile);
        TestStep = INDEX_NONE;
    }
}
#endif
