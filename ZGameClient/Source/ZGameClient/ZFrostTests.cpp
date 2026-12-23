#include "ZCombatVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZIceTest, "ZGame.Landscape.Ice",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZIceTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Infantry = Find(1001), Angel = Find(1008);
    auto Reset = [&]()
    {
        G.Start(G.MapFor(false), 312);
        G.Gold[1] = 0;
        G.Tick = 0;
    };
    Reset();
    const int32 Cell = G.Tiles.IndexOfByPredicate([](const FTile& Tile) { return Tile.Terrain == 104; });
    if (Cell < 0 || Infantry < 0 || Angel < 0)
        return false;
    // Keep this crossing mid-edge until the freeze at 2 s even when faction.xlsx changes infantry speed.
    const FFixed NormalSpeed = G.Cards[Infantry].Speed;
    G.Programs[0].Add(1001); // Measure ice speed without the guard movement penalty.
    G.Cards[Infantry].Speed = 1.f;
    const int32 Next = Cell + 1;
    G.Tiles[Next].Terrain = 104;
    G.Tiles[Next + 1].Terrain = 0;
    G.Tick = -BattleTime::Countdown;
    if (!G.GMSpawn(0, Cell, Infantry, false).IsEmpty())
        return false;
    auto StepTo = [&](int32 End) { while (G.Tick < End && G.Winner == -2) G.Step(); };
    constexpr int32 Freeze = 2 * BattleTime::Hz, ThawAt = 4 * BattleTime::Hz, Again = 6 * BattleTime::Hz;
    StepTo(0);
    auto& U = G.Army[0];
    TestTrue(TEXT("Countdown does not count as ice residency"), U.Frost.Entered == 0 && G.MoveRate(U) == .5f);
    U.Next = Next;
    U.Progress = .99f;
    G.Step();
    TestTrue(TEXT("Adjacent ice keeps the original deadline"), U.Cell == Next && U.Frost.Entered == 0);
    U.Next = Next + 1;
    U.Cooldown = 3;
    StepTo(Freeze - 1);
    TestFalse(TEXT("No early freeze"), U.Frost.Frozen(G.Tick));
    const FFixed Progress = U.Progress;
    G.Step();
    TestTrue(TEXT("Freeze stops mid-edge before movement"), U.Frost.Frozen(Freeze) && !G.MoveRate(U) &&
             U.Progress == Progress && U.Next == Next + 1);
    const int32 Held = U.MotionMs(Freeze);
    const auto Rising = FFrostVisual::Sample(U.Frost, Freeze, 45);
    const auto Full = FFrostVisual::Sample(U.Frost, Freeze + BattleTime::FromTenths(3), 0);
    TestTrue(TEXT("Frost reaches the feet before the tall facets, then settles"), Rising.Front > 0 && Rising.Back == 0 &&
             Full.Front == 1 && Full.Back == 1 && Full.Ice == 1);
    FFrostVisual Previous;
    for (int32 Ms = 0; Ms <= 300; Ms += 5)
    {
        const auto V = FFrostVisual::Sample(U.Frost, Freeze + Ms / BattleTime::Ms, Ms % BattleTime::Ms);
        TestTrue(TEXT("Ice grows without overshoot or reversal"),
                 V.Front >= Previous.Front && V.Back >= Previous.Back && V.Back <= V.Front && V.Front <= 1);
        Previous = V;
    }
    U.PlaySkill(1, G.Tick);
    StepTo(ThawAt - 1);
    TestTrue(TEXT("Cooldown continues while the action and position hold"),
             U.SkillSlot == 0 && U.MotionMs(ThawAt - 1, BattleTime::Ms - 1) == Held && U.Progress == Progress && U.Cooldown == 0);
    G.Step();
    const auto Thaw = FFrostVisual::Sample(U.Frost, G.Tick, 0);
    TestTrue(TEXT("Resume at the held frame and remove both layers immediately"),
             !U.Frost.Frozen(ThawAt) && U.MotionMs(ThawAt) == Held && U.Progress > Progress &&
             Thaw.Front == 0 && Thaw.Back == 0 && Thaw.Ice == 1);
    U.Progress = .99f;
    G.Step();
    TestTrue(TEXT("Exit restores speed and fades the tint"), !U.Frost.OnIce() && G.MoveRate(U) == 1 &&
             FFrostVisual::Sample(U.Frost, G.Tick + BattleTime::FromTenths(3), 0).Chill == 0);

    G.Cards[Infantry].Speed = NormalSpeed;
    Reset();
    // This fixture measures the attack clock on thaw. Test holy shield separately in Angel.
    G.Programs[0].Add(1008, FAIProgram{});
    if (!G.GMSpawn(0, Cell, Angel, false).IsEmpty() || !G.GMSpawn(1, Cell, Infantry, false).IsEmpty())
        return false;
    for (auto& Soldier : G.Army)
        Soldier.Cooldown = 2.1f;
    TestFixedEqual(*this, TEXT("FlyingAffected also slows flyers"), G.MoveRate(G.Army[0]), .5f);
    StepTo(ThawAt - 1);
    TestTrue(TEXT("Both sides frozen, neither can start an attack"), G.Army[0].Frost.Frozen(ThawAt - 1) &&
             G.Army[1].Frost.Frozen(ThawAt - 1) && G.Impacts.IsEmpty());
    G.Step();
    TestTrue(TEXT("Both can attack on thaw"), G.Impacts.Num() == 2);
    StepTo(Again - 1);
    TestFalse(TEXT("Full action window before refreeze"), G.Army[0].Frost.Frozen(Again - 1));
    G.Step();
    TestTrue(TEXT("Refreeze without leaving the ice"), G.Army[0].Frost.Frozen(Again));
    G.Army[0].Cell = G.Tiles.IndexOfByPredicate([](const FTile& T) { return !T.Terrain && T.Site == ESite::Empty; });
    G.Step();
    TestTrue(TEXT("Displacement clears residency but not an applied freeze"),
             !G.Army[0].Frost.OnIce() && G.Army[0].Frost.Frozen(Again + 1));
    G.Army[0].Cell = Cell;
    G.Step();
    TestEqual(TEXT("No refreeze time accrues before thaw"), G.Army[0].Frost.NextFreeze, 10 * BattleTime::Hz);
    Reset();
    G.Terrain[104]->SetBoolField(TEXT("flyingAffected"), false);
    if (!G.GMSpawn(0, Cell, Angel, false).IsEmpty())
        return false;
    TestTrue(TEXT("Flying exemption covers tint and speed"), !G.Army[0].Frost.OnIce() && G.MoveRate(G.Army[0]) == 1);
    return true;
}

// Run a real ice crossing on map 101. Only the camera and the initial placements are staged.
void AZBattleHUD::CheckIceFX()
{
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal || Game.Cols != 22)
        {
            UE_LOG(LogTemp, Error, TEXT("Ice preview requires -ZAutoBattle -ZMap=101"));
            TestStep = INDEX_NONE;
            return;
        }
        Speed = 0;
        Game.Auto = false;
        Game.Gold[1] = 0;
        Game.Tick = 0;
        Table->March.Reset();
        Table->Scenic = true;
        Table->Zoom = Mobile ? 2.2f : 2.85f;
        const int32 Start = 2 * Game.Cols + 9;
        const auto Mid = Table->Centers[Start + 1];
        Table->Pan = {Mid.Y + 75, Mid.X + 94};
        for (int32 Id : {2002, 1001, 1008})
        {
            const int32 Cell = Start + Game.Army.Num();
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            if (!Game.GMSpawn(0, Cell, Card, false).IsEmpty() || !Game.Army.Last().Frost.OnIce())
            {
                UE_LOG(LogTemp, Error, TEXT("Ice preview placement failed for %d"), Id);
                TestStep = INDEX_NONE;
                return;
            }
            Game.Army.Last().Next = Cell + 1;
        }
        Game.IndexArmy();
    }
    const int32 N = TestStep++ - 6;
    SamplePreview(N, 0);
    if (N >= 0 && N < 150 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Ice-%s-%03d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
    if (N == 150)
    {
        UE_LOG(LogTemp, Display, TEXT("Ice preview complete: 150 frames, compact %d"), Mobile);
        TestStep = INDEX_NONE;
    }
}
#endif
