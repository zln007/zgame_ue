#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZGhostVisual.h"

using namespace ZGame;

namespace
{
bool ReaperScene(FBattle& G, int32 Cell)
{
    G.Tick = 0;
    G.Auto = G.RedAuto = false;
    for (int32 Castle : G.Castle) G.Tiles[Castle].Cooldown = 30;
    G.Tiles[Cell].Terrain = 0;
    const int32 Reaper = G.NeutralUnits.IndexOfByPredicate([](const FCard& C) { return C.Id == 2011; });
    return Reaper >= 0 && G.GMSpawn(0, Cell, G.PlayerCardCount + Reaper, true).IsEmpty() && G.Army.Last().Cell == Cell;
}

bool AddVictim(FBattle& G, int32 Cell, int32 Side, int32 Id, bool Advanced = false)
{
    G.Tiles[Cell].Terrain = 0; // The centre of map 101 is water after every restart.
    const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
    if (Card < 0 || !G.GMSpawn(Side, Cell, Card, Advanced).IsEmpty() || G.Army.Last().Cell != Cell) return false;
    G.Army.Last().Cooldown = 30;
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZReapedSoulTest, "ZGame.Landscape.ReapedSoul",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZReapedSoulTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Map = G.MapFor(false);
    G.Start(Map, 312);
    const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
    if (!TestTrue(TEXT("Place a reaper and opposing archers"), ReaperScene(G, Cell) &&
        AddVictim(G, Cell, 0, 1003) && AddVictim(G, Cell, 1, 1003))) return false;
    const int32 Reaper = G.Army[0].Card;
    TestTrue(TEXT("Neutral traits loaded"), G.Cards[Reaper].ReapSoul && G.Army[0].VoidBody);
    // At low power both soldiers survive normal damage. Seed 3 rolls .73 and .29 after the shared crit.
    G.Cards[Reaper].AdvancedSpec.Attack = 1;
    G.Cards[Reaper].ReapChance = .5f;
    G.Random.Initialize(3);
    const FFixed HP = G.Army[1].HP;
    const FFixed VictimHP = G.Army[2].HP;
    const int32 Victim = G.Army[2].Serial;
    G.Step();
    if (!TestTrue(TEXT("Independent execution rolls on opposite sides of the same cell"),
        G.Army.Num() == 2 && G.Army[1].HP == HP - 1 && G.ReapedSouls.Num() == 1 &&
        G.ReapedSouls[0].Serial == Victim && G.ReapedSouls[0].InstantDeath &&
        G.ReapedSouls[0].StartMs == BattleTime::Ms + 300)) return false;
    const FReapedSoul Soul = G.ReapedSouls[0];
    TestTrue(TEXT("Only the normal hit shows a number, both hits retain actual damage"),
        G.Impacts.Num() == 2 && G.Impacts[0].HasDamageNumber() && !G.Impacts[1].HasDamageNumber() &&
        G.Impacts[1].Target == Victim && G.Impacts[1].Amount == VictimHP &&
        G.Reports[NeutralSide][Reaper].Damage == 1 + VictimHP);
    G.Army[0].Cooldown = 30;
    while (G.Winner == -2 && G.Tick * BattleTime::Ms < Soul.StartMs + Soul.LifetimeMs - BattleTime::Ms) G.Step();
    TestTrue(TEXT("Soul outlives shatter and impact"), G.Deaths.IsEmpty() && G.Impacts.IsEmpty() && G.ReapedSouls.Num() == 1);
    G.Step();
    TestTrue(TEXT("Gone two battle seconds after contact"), G.ReapedSouls.IsEmpty());

    G.Start(Map, 312, true);
    if (!TestTrue(TEXT("Place group and adjacent archer"), ReaperScene(G, Cell) &&
        AddVictim(G, Cell, 0, 2001) && AddVictim(G, Cell, 1, 1003) && AddVictim(G, Cell, 1, 2005, true) &&
        AddVictim(G, Cell, 0, 1001) && AddVictim(G, Cell, 0, 2003) && AddVictim(G, Cell + 1, 1, 1003))) return false;
    G.Cards[Reaper].ReapChance = 0;
    G.Cards[Reaper].AdvancedSpec.Attack = 10000;
    G.Army[4].Ward = {20000, 20000, 100};
    const int32 First = G.Army[1].Serial, Second = G.Army[2].Serial, Count = G.Army[3].Serial;
    G.Step();
    TestTrue(TEXT("Only actual kills release souls, including ordinary damage and corpseless units"),
        G.ReapedSouls.Num() == 2 && G.ReapedSouls[0].Serial == First && G.ReapedSouls[1].Serial == Second &&
        !G.ReapedSouls[0].InstantDeath && !G.ReapedSouls[1].InstantDeath &&
        G.Army.Num() == 5 && G.Soldier(Count) && G.Soldier(Count)->RevivedMs >= 0);
    const uint32 Digest = G.StateHash();
    G.ReapedSouls.Reset();
    TestEqual(TEXT("Presentation is excluded from simulation hash"), G.StateHash(), Digest);

    G.Start(Map, 312);
    if (!ReaperScene(G, Cell) || !AddVictim(G, Cell, 1, 1003) || !AddVictim(G, Cell, 0, 2001)) return false;
    G.Army[1].HP = G.Army[2].HP = 1;
    G.Cards[Reaper].ReapChance = .5f;
    G.Cards[Reaper].AdvancedSpec.Crit = 1.f;
    G.Random.Initialize(3);
    G.Step();
    if (!TestTrue(TEXT("Same swing, two deaths, only the second rolled instant death"),
        G.ReapedSouls.Num() == 2 && !G.ReapedSouls[0].InstantDeath && G.ReapedSouls[1].InstantDeath)) return false;
    TestTrue(TEXT("Critical execution does not hide the other victim's critical number"),
        G.Impacts.Num() == 2 && G.Impacts[0].Critical && G.Impacts[1].Critical &&
        G.Impacts[0].HasDamageNumber() && !G.Impacts[1].HasDamageNumber());
    for (bool Mobile : {false, true})
        for (int32 Age : {-1, 0, 100, 245, 500, 719, 720})
            for (const auto& Event : G.ReapedSouls)
            {
                FSurface Ink, Glow, Face;
                FGhostPaint{Ink, Glow, FVector::RightVector, FVector::UpVector, Event.StartMs + Age, Mobile}
                    .Execution(FVector::ZeroVector, 1, Event, Face, FAtlasRect{});
                const bool Visible = Event.InstantDeath && Age >= 0 && Age < FGhostPaint::ExecutionMs;
                TestTrue(TEXT("Only a confirmed execution draws one timed skull and flare"),
                    Face.P.Num() == (Visible ? 4 : 0) && Glow.P.IsEmpty() != Visible &&
                    (Visible || Ink.P.IsEmpty()));
                if (Visible && Age < 355) TestFalse(TEXT("Cuts appear at contact"), Ink.P.IsEmpty());
            }

    G.Start(Map, 312);
    G.Tick = 0;
    G.RedAuto = false;
    if (!TestTrue(TEXT("Place normal attacker and victim"), AddVictim(G, Cell, 0, 1002) &&
        AddVictim(G, Cell, 1, 1003))) return false;
    G.Army[0].Cooldown = 0;
    G.Army[1].HP = 1;
    G.Step();
    TestTrue(TEXT("Other lethal hits never release a soul"), G.Deaths.Num() == 1 && G.ReapedSouls.IsEmpty());

    for (bool Mobile : {false, true})
        for (int32 Age : {-1, 0, 250, 750, 1150, 1650, 1900, 1999, 2000})
        {
            FSurface Ink, Glow;
            const FVector Origin(7, 31, 49);
            FGhostPaint{Ink, Glow, FVector::RightVector, FVector::UpVector, Soul.StartMs + Age, Mobile}
                .ReapedSoul(Origin, 1, Soul);
            if (Age < 0 || Age >= 2000)
                TestTrue(TEXT("No geometry outside lifetime"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
            else
            {
                if (!TestTrue(TEXT("Visible in both render passes"), !Glow.P.IsEmpty() && !Ink.P.IsEmpty())) return false;
                TestTrue(TEXT("Starts at the victim centre and drifts up"),
                    Age == 0 ? Glow.P[0].Equals(Origin) : Glow.P[0].Z > Origin.Z);
                if (Age == 1900) TestTrue(TEXT("Fades before expiry"), Glow.Colors[0].A < .15f);
            }
        }
    return true;
}

void AZBattleHUD::CheckReapedSoul()
{
    const bool Group = FParse::Param(FCommandLine::Get(), TEXT("ZReapGroup"));
    const bool Execution = FParse::Param(FCommandLine::Get(), TEXT("ZReapExecution"));
    const bool HUD = FParse::Param(FCommandLine::Get(), TEXT("ZReapHUD"));
    const bool Critical = FParse::Param(FCommandLine::Get(), TEXT("ZReapCritical"));
    if (!TestStep)
    {
        Speed = 0;
        Game.Army.Reset();
        const int32 Cell = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        if (!ReaperScene(Game, Cell) || !AddVictim(Game, Cell, 1, 1003) ||
            (Group && !AddVictim(Game, Cell, 0, 2001)))
        {
            UE_LOG(LogTemp, Error, TEXT("Reaped soul preview needs an open cell on map 101"));
            TestStep = INDEX_NONE;
            return;
        }
        for (int32 I = 1; I < Game.Army.Num(); ++I) Game.Army[I].HP = 1;
        // Use the normal strike code. In the pair, the left skeleton rolls execution, the right archer does not.
        if (Execution)
        {
            Game.Cards[Game.Army[0].Card].ReapChance = .5f;
            if (Critical) Game.Cards[Game.Army[0].Card].AdvancedSpec.Crit = 1.f;
            Game.Random.Initialize(Group ? 3 : 1);
        }
        Table->March.Reset();
        Table->Scenic = !HUD;
        Table->Zoom = Mobile ? 2.25f : 2.7f;
        const FVector Mid = Table->Centers[Cell];
        Table->Pan = {Mid.Y + (Group ? 0 : 12), Mid.X + 56};
    }
    const int32 Frame = TestStep++ - 12;
    SamplePreview(Frame);
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame == 5 || Frame == 10 || Frame == 18 || Frame == 34 || Frame == 50 || Frame == 62 ||
         Frame == 71 || FParse::Param(FCommandLine::Get(), TEXT("ZReapSequence"))))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("ReapedSoul-%s-%03d.png"),
            HUD ? (Critical ? TEXT("CritHUD") : TEXT("HUD")) :
            Execution ? (Group ? TEXT("Compare") : TEXT("Execution")) : (Group ? TEXT("Group") : TEXT("Single")),
            Frame), true, false);
    if (Frame == 20 && Game.ReapedSouls.Num() != (Group ? 2 : 1))
        UE_LOG(LogTemp, Error, TEXT("Expected one soul per victim"));
    if (Frame == 20 && Execution && (Game.ReapedSouls.IsEmpty() || !Game.ReapedSouls.Last().InstantDeath ||
        (Group && Game.ReapedSouls[0].InstantDeath)))
        UE_LOG(LogTemp, Error, TEXT("Unexpected execution roll in preview"));
    if (Frame == 78)
    {
        if (!Game.ReapedSouls.IsEmpty()) UE_LOG(LogTemp, Error, TEXT("Soul exceeded two seconds"));
        UE_LOG(LogTemp, Display, TEXT("Reaped soul preview complete"));
        TestStep = INDEX_NONE;
    }
}
#endif
