#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"


using namespace ZGame;

void AZBattleHUD::CheckVampireFX()
{
    const bool Advanced = !FParse::Param(FCommandLine::Get(), TEXT("ZBaseVampire"));
    if (!TestStep)
    {
        const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Tick = 0;
        Game.Army.Reset();
        for (int32 Cell : Game.Castle)
            Game.Tiles[Cell].Cooldown = 30;
        for (int32 Side : {0,1})
        {
            const int32 Id = Side ? 1001 : 2005;
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            const int32 Cell = Center - 1 + Side;
            Game.Tiles[Cell].Terrain = 0;
            if (Card < 0 || !Game.GMSpawn(Side, Cell, Card, Advanced && !Side).IsEmpty() ||
                Game.Army.Last().Cell != Cell)
            {
                UE_LOG(LogTemp, Error, TEXT("Vampire preview needs two open cells on map 101"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[Card].Stars = 4;
            Game.Cards[Card].Speed = Game.Cards[Card].AdvancedSpec.Speed = 0;
        }
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZVampireHUD"));
        Table->Zoom = Mobile ? 2.25f : 2.7f;
        const auto Mid = (Table->Centers[Center] + Table->Centers[Center-1]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    if (Frame == 48 && Advanced)
    {
        Game.Army[0].HP = 1;
        Game.Cast(2, 1);
    }
    SamplePreview(Frame);
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame == 11 || Frame == 33 || Frame == 61 || Frame == 72))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Vampire-%03d.png"), Frame), true, false);
    if (Frame == 90)
        TestStep = INDEX_NONE;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZVampireSkillsTest, "ZGame.Landscape.Vampire.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZVampireSkillsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Bat = Find(2005), Guard = Find(1001), Skeleton = Find(2001);
    if (Bat < 0 || Guard < 0 || Skeleton < 0)
        return false;
    int32 At;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 723);
        G.Tick = 0;
        G.RedAuto = false;
        At = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        for (int32 S : {0, 1})
        {
            G.Programs[S].Reset();
            G.Tiles[G.Castle[S]].Cooldown = 30;
        }
        for (auto& C : G.Cards)
        {
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Crit = C.AdvancedSpec.Crit = 0;
        }
        G.Cards[Bat].Stars = Stars;
        G.Cards[Bat].Advanced = false;
    };
    auto Add = [&](int32 Card, int32 Side, int32 Offset = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("GM spawn on the requested tile"), G.GMSpawn(Side, At + Offset, Card, Advanced).IsEmpty() &&
                 G.Army.Last().Cell == At + Offset);
        G.Army.Last().Cooldown = 30;
        return G.Army.Last();
    };
    for (int32 Stars : {1, 2, 3})
    {
        Reset(Stars);
        Add(Bat, 0).Cooldown = 0;
        TestEqual(TEXT("Life boost once"), G.Army[0].HP, 276.f, .001f);
        TestEqual(TEXT("Attack unlock"), G.Cards[Bat].AttackPower(Stars), Stars == 1 ? 24.f : 27.6f, .001f);
        G.Army[0].HP = 100;
        Add(Guard, 1).HP = 10;
        G.Step();
        TestEqual(TEXT("Drain excludes overkill, includes own aura"), G.Army[0].HP, Stars == 3 ? 105.5f : 104.f, .001f);
    }
    Reset(3);
    Add(Bat, 0).Cooldown = 0;
    G.Army[0].HP = 100;
    Add(Skeleton, 1);
    G.Step();
    TestEqual(TEXT("No drain from undead"), G.Army[0].HP, 100.f);

    Reset(3);
    Add(Guard, 0).Cooldown = 0;
    G.Army[0].HP = 50;
    Add(Bat, 0);
    Add(Bat, 0);
    Add(Guard, 1);
    G.Step();
    TestEqual(TEXT("Aura does not stack"), G.BloodAura(G.Army[0]), .15f, .001f);
    TestTrue(TEXT("Ally drains on normal attack"), G.Army[0].HP > 50);

    for (bool Advanced : {false, true})
    {
        Reset(4);
        Add(Bat, 0, 0, Advanced).HP = 100;
        Add(Guard, 1, 2).HP = 150;
        Add(Guard, 1, 2).HP = 150;
        Add(Guard, 1, 2).ShieldUntil = 100;
        G.Step();
        const auto& Source = G.Army[0];
        TestTrue(TEXT("Cast and cooldown"), Source.SkillSlot == 4 && Source.SwarmReady == 1 + 16 * BattleTime::Hz &&
                 Source.CastingUntil == 1 + BattleTime::FromTenths(8));
        TestEqual(TEXT("Actual HP from two bites"), Source.HP, 109.6f, .001f);
        TestFalse(TEXT("Invincible target excluded"), G.Army[3].Bats.Active(G.Tick));
        for (int32 I = 0; I < 8 * BattleTime::Hz; ++I)
            G.Step();
        TestEqual(TEXT("Exactly eight bites"), G.Army[1].HP, 54.f, .001f);
        TestFalse(TEXT("Expired"), G.Army[1].Bats.Active(G.Tick));
    }

    Reset(4);
    Add(Bat, 0);
    Add(Bat, 0).SwarmReady = 5;
    Add(Guard, 1, 1).HP = 150;
    G.Step();
    for (int32 I = 0; I < 5; ++I)
        G.Step();
    TestEqual(TEXT("Refresh preserves first bite clock"), G.Army[2].HP, 138.f, .001f);
    TestEqual(TEXT("Second caster owns refresh"), G.Army[2].Bats.Owner.Serial, G.Army[1].Serial);
    TestEqual(TEXT("Next bite remains on original clock"), G.Army[2].Bats.Next, 1 + BattleTime::Hz);
    Add(Find(1004), 1, 1);
    for (int32 I = 0; I < BattleTime::Hz; ++I)
        G.Step();
    TestFalse(TEXT("Holy heal removes swarm"), G.Army[2].Bats.Active(G.Tick));

    Reset(4);
    Add(Bat, 0, 0, true).HP = 1;
    G.Army[0].SealUntil = 99;
    Add(Guard, 1).Cooldown = 0;
    G.Step();
    TestEqual(TEXT("Count revives at 80 percent"), G.Army[0].HP, 220.8f, .001f);
    TestTrue(TEXT("No death or debuff"), G.Kills[1] == 0 && G.Deaths.IsEmpty() && !G.Army[0].Sealed(G.Tick) &&
             G.Army[0].ReviveReady == 1 + 30 * BattleTime::Hz);
    G.Army[0].HP = 1;
    G.Cast(2, 1);
    TestTrue(TEXT("Second death during cooldown"), G.Army[0].HP <= 0 && G.Kills[1] == 1);
    return true;
}
#endif
