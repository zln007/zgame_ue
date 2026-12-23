#include "ZBattle.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGargoyleTest, "ZGame.Landscape.Gargoyle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZGargoyleTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C){ return C.Id == Id; }); };
    const int32 Bird = Find(2004), Guard = Find(1001), Ghost = Find(2003);
    if (Bird < 0 || Guard < 0 || Ghost < 0)
        return false;
    auto& C = G.Cards[Bird];
    TestTrue(TEXT("Both gargoyle forms are flying assassins"), C.JobId == 2 && C.Flying && C.AdvancedSpec.Flying);
    const auto& Infantry = G.Cards[Guard];
    TestFixedEqual(*this, TEXT("3039 still applies to a flying assassin"),
        Infantry.AttackPower(4, false, C.JobId, C.Flying), Infantry.AttackPower(4) * FFixed::Percent(125));
    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        TestFixedEqual(*this, TEXT("1001 HP"), C.MaxHP(Stars), C.HP * 1.1f, .001f);
        TestFixedEqual(*this, TEXT("1002 attack"), C.AttackPower(Stars), C.Attack * (Stars >= 2 ? 1.1f : 1.f), .001f);
        TestFixedEqual(*this, TEXT("1008 speed"), C.MoveScale(Stars), Stars >= 3 ? 1.2f : 1.f, .001f);
        TestFixedEqual(*this, TEXT("1065 range"), C.AttackRange(Stars), Stars >= 4 ? 1.f : 0.f);
    }
    int32 Cell;
    auto Reset = [&](bool Advanced = false)
    {
        G.Start(G.MapFor(false), 723);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        for (int32 Side : {0,1})
        {
            G.Programs[Side].Reset();
            G.Tiles[G.Castle[Side]].Cooldown = 60;
        }
        C.Stars = 4;
        C.Advanced = false;
        C.Crit = C.AdvancedSpec.Crit = 0;
        TestTrue(TEXT("Spawn gargoyle"), G.GMSpawn(0, Cell, Bird, Advanced).IsEmpty());
    };
    auto Advance = [&](int32 Tick)
    {
        while (G.Tick < Tick && G.Winner == -2)
            G.Step();
    };
    Reset();
    G.Army[0].HP = G.MaxHP(G.Army[0]) * .30f;
    G.Step();
    TestFalse(TEXT("Strict threshold"), G.Army[0].Petrified(G.Tick));
    G.Army[0].HP = 10;
    Advance(3);
    const int32 Start = G.Army[0].StoneStart;
    if (!TestTrue(TEXT("Default AI lands mid-move"), Start == 3 && G.Army[0].Next < 0 && G.Army[0].Cell == Cell))
        return false;
    TestEqual(TEXT("30s cooldown from landing"), G.Army[0].StoneReady, Start + 600);
    TestTrue(TEXT("Target in melee"), G.GMSpawn(1, Cell, Guard, false).IsEmpty());
    G.Army[1].Cooldown = 30;
    const FFixed MaxLife = G.MaxHP(G.Army[0]);
    const FFixed Pulse = MaxLife * .2f;
    for (int32 I = 1; I <= 5; ++I)
    {
        Advance(Start + 20*I - 1);
        TestTrue(TEXT("No early pulse, attacks or movement"), G.Army[0].Petrified(G.Tick) &&
            G.MoveRate(G.Army[0]) == 0 && G.Impacts.IsEmpty() && FixedNear(G.Army[0].HP, 10 + Pulse*(I-1), .001f));
        G.Step();
        TestFixedEqual(*this, TEXT("One capped pulse per second"), G.Army[0].HP, FMath::Min(MaxLife, 10 + Pulse*I), .001f);
    }
    TestFalse(TEXT("Airborne after fifth pulse"), G.Army[0].Petrified(G.Tick));
    TestTrue(TEXT("Attacks resume"), !G.Impacts.IsEmpty());
    G.Army[0].HP = 10;
    Advance(Start + 104);
    TestFalse(TEXT("No recast on cooldown"), G.Army[0].Petrified(G.Tick));

    Reset();
    G.Programs[0].Add(2004).Rules.Add({90, {2}, {}, {}, {}, {{1,5}}});
    G.Tiles[Cell].Terrain = 102;
    G.Step();
    TestFalse(TEXT("Explicit AI cannot land on water"), G.Army[0].Petrified(G.Tick));
    G.Tiles[Cell].Terrain = 0;
    G.Army[0].SealUntil = 4;
    Advance(3);
    TestFalse(TEXT("Seal blocks casting"), G.Army[0].Petrified(G.Tick));
    Advance(5);
    TestTrue(TEXT("Explicit AI overrides HP threshold"), G.Army[0].Petrified(G.Tick));

    for (bool Advanced : {false,true})
    {
        Reset(Advanced);
        TestTrue(TEXT("Adjacent ghost"), G.GMSpawn(1, Cell+1, Ghost, false).IsEmpty());
        G.Army[1].Cooldown = 30;
        G.Step();
        TestTrue(TEXT("Sonic hits physical-immune adjacent target"), G.Impacts.Num() &&
            G.Impacts[0].Projectile == EAttackProjectile::Sonic && G.Impacts[0].Amount > 0 &&
            G.Impacts[0].DelayMs == (Advanced ? 375 : 345));

        Reset(Advanced);
        // Stay below the 30% petrification threshold on either form.
        const FFixed Wounded = G.MaxHP(G.Army[0]) * .25f;
        G.Army[0].HP = Wounded;
        TestTrue(TEXT("Enemy sonic"), G.GMSpawn(1, Cell+1, Bird, false).IsEmpty());
        const FFixed OriginalAttack = C.Attack;
        C.Attack = 40.f / 1.1f;
        G.Step();
        const FFixed StoneArmor = (Advanced ? C.AdvancedSpec.Defense : C.Defense) + 10;
        TestTrue(TEXT("Wounded defender landed"), G.Army[0].Petrified(G.Tick));
        TestFixedEqual(*this, TEXT("1041 before 1023 magic armor"), G.Army[0].HP,
                  Wounded - ((Advanced ? 20.f : 40.f) - StoneArmor * .8f), .002f);
        C.Attack = OriginalAttack;
    }
    return true;
}

void AZBattleHUD::CheckGargoyleFX()
{
    const bool Advanced = FParse::Param(FCommandLine::Get(), TEXT("ZObsidian"));
    if (!TestStep)
    {
        const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        Speed = 0;
        Game.Tick = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Army.Reset();
        for (int32 Side : {0,1})
        {
            Game.Tiles[Game.Castle[Side]].Cooldown = 30;
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C){ return C.Id == (Side ? 1001 : 2004); });
            Game.Tiles[Center-1+Side].Terrain = 0;
            if (Card < 0 || !Game.GMSpawn(Side, Center-1+Side, Card, Advanced && !Side).IsEmpty())
            {
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[Card].Stars = 4;
            Game.Cards[Card].Speed = Game.Cards[Card].AdvancedSpec.Speed = 0;
        }
        Game.Army[0].HP = 23;
        Game.Army[1].Cooldown = 30;
        Table->March.Reset();
        Table->Scenic = true;
        Table->Zoom = 2.7f;
        const auto Mid = (Table->Centers[Center] + Table->Centers[Center-1]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    SamplePreview(Frame);
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame == 1 || Frame == 11 || Frame == 38 || Frame == 82 || Frame == 154 || Frame == 159 || Frame == 164))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Gargoyle%s-%03d.png"),
            Advanced ? TEXT("Advanced") : TEXT("Base"), Frame), true, false);
    if (Frame == 180)
        TestStep = INDEX_NONE;
}
#endif
