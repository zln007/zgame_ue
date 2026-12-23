#include "ZFireballVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

namespace
{
bool FireballDuel(FBattle& G, int32 Cell, bool Advanced)
{
    // Hold the targets in their original tile. Only the real 1017 cast can damage them.
    G.Auto = false;
    G.Army.Reset();
    G.Gold[1] = G.Tick = 0;
    for (int32 I = 0; I < 3; ++I)
    {
        const int32 Id = I == 0 ? 1007 : I == 1 ? 2002 : 2005;
        const int32 Card = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
        const int32 At = Cell + (I == 0 ? (Advanced ? 1 : -1) : (Advanced ? -1 : 1));
        G.Tiles[At].Terrain = 0;
        if (!G.GMSpawn(Advanced ? I == 0 : I != 0, At, Card, Advanced && I == 0).IsEmpty())
            return false;
        auto& U = G.Army.Last();
        U.Cooldown = 30;
        U.SwarmReady = 100; // Keep the vampire target passive during the fireball and its burn.
        U.BlizzardReady = 100;
        U.Mage.MeteorReady = 100; // Isolate the fireball even on the promoted caster.
        if (I)
            G.Cards[Card].Speed = 0;
    }
    return true;
}
}

void AZBattleHUD::CheckFireballFX()
{
    const bool Advanced = FParse::Param(FCommandLine::Get(), TEXT("ZFireballReverse"));
    const bool HUD = FParse::Param(FCommandLine::Get(), TEXT("ZFireballHUD"));
    if (!TestStep)
    {
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2;
        if (!Preview || !InBattle || !Game.Horizontal || !FireballDuel(Game, Cell, Advanced))
        {
            UE_LOG(LogTemp, Error, TEXT("Fireball preview requires a landscape battle"));
            TestStep = INDEX_NONE;
            return;
        }
        Speed = 0;
        Table->March.Reset();
        Table->Zoom = HUD ? 1.f : 2.f;
        Table->Scenic = !HUD;
        const FVector Mid = Table->Centers[Cell];
        Table->Pan = {Mid.Y, Mid.X + 96};
    }
    const int32 Frame = TestStep - 6;
    SamplePreview(Frame);
    if (Frame == 30 && (Game.Fireballs.Num() != 1 || Game.Impacts.Num() != 2))
        UE_LOG(LogTemp, Error, TEXT("Fireball preview: expected a single landing and two hits"));
    if (Frame == 60)
    {
        UE_LOG(LogTemp, Display, TEXT("Fireball preview complete: advanced %d mobile %d"), Advanced, Mobile);
        TestStep = INDEX_NONE;
        return;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Fireball%s%s-%s-%03d.png"),
            Advanced ? TEXT("Reverse") : TEXT(""), HUD ? TEXT("HUD") : TEXT(""),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    ++TestStep;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFireballTest, "ZGame.Landscape.Fireball",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFireballTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto Start = [&](bool Advanced)
    {
        G.Start(G.MapFor(false), 312);
        return FireballDuel(G, G.Rows / 2 * G.Cols + G.Cols / 2, Advanced);
    };
    const auto Until = [&](int32 Step) { while (G.Tick < Step && G.Winner == -2) G.Step(); };
    for (bool Advanced : {false, true})
    {
        if (!Start(Advanced))
            return false;
        const int32 Mage = G.Army[0].Card, Side = G.Army[0].Side;
        const auto& Spec = G.Cards[Mage].Spec(G.Army[0].Form);
        const auto& Rules = Spec.Fireball;
        const auto& Target = G.Cards[G.Army[1].Card];
        const int32 Stars = Target.BattleStars(G.Army[1].Side, G.Army[1].Form);
        const FFixed HP = G.Army[1].HP, Armor = Target.Armor(Stars);
        const int32 Release = 1 + Rules.ReleaseTicks, Landing = Release + Rules.FlightTicks;
        Until(Release - 1);
        if (!TestTrue(TEXT("Casting stays put without firing early"), G.Fireballs.IsEmpty() &&
            G.Army[0].Fireball.Cell == G.Army[1].Cell && G.Army[0].Fireball.ReadyAt == 1 + G.SkillCooldown(G.Army[0], Rules.Cooldown) &&
            G.Army[0].SkillSlot == 5 && G.MovementLocked(G.Army[0]) && G.Impacts.IsEmpty()))
            return false;
        G.Step();
        const auto Pose = Spec.Sample(G.Army[0], false, 0, G.Army[0].MotionMs(G.Tick), 3000);
        if (!TestTrue(TEXT("One launch at the registered staff pose"), Pose.Track >= 3 &&
            Pose.Index == (Advanced ? 11 : 8) && G.Fireballs.Num() == 1 && G.Fireballs[0].Contact == Landing))
            return false;
        const auto Shot = G.Fireballs[0];
        Until(Landing - 1);
        TestTrue(TEXT("Flight never deals early damage"), G.Army[1].HP == HP && G.Impacts.IsEmpty());
        G.Step();
        const FFixed Direct = Rules.Damage - .8f * Armor;
        if (!TestTrue(TEXT("Two enemies, one landing and immediate magic damage"),
            G.Fireballs.Num() == 1 && G.Impacts.Num() == 2 && G.Impacts[0].MageHit == EMageHit::Fireball &&
            G.Impacts[1].ContactMs() == Landing * BattleTime::Ms && G.Army[1].HP == HP - Direct &&
            G.Army[1].SpellBurns.Num() == 1 && G.Army[2].SpellBurns.Num() == 1 && G.BuffIcons(G.Army[1]).Num() == 1))
            return false;
        G.Army[0].Fireball.ReadyAt = 100;
        Until(Landing + Rules.BurnTicks);
        const FFixed NetBurn = Rules.Burn - .7f * Armor - Target.Zombie.Regeneration(Stars, HP);
        TestTrue(TEXT("Three burn ticks include the final second and credit the caster despite regeneration"),
            FixedNear(G.Army[1].HP, HP - Direct - 3 * NetBurn, .001f) &&
            G.Reports[Side][Mage].Damage > Direct * 2 && G.Army[1].SpellBurns.IsEmpty() && G.Fireballs.IsEmpty());

        // Compare geometry sampled at the same clock after a seek. No mutable particle state.
        auto Sample = [&](int32 Age)
        {
            FSurface Ink, Glow;
            FFireballPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, Advanced};
            FX.Draw(Shot, Landing * BattleTime::Ms + Age, FVector(0, -200, 30), FVector::ZeroVector, .28f);
            return MoveTemp(Ink.P);
        };
        const auto Flight = Sample(-150), Burst = Sample(90), Ash = Sample(470);
        TestTrue(TEXT("Distinct trail, burst, embers, stable pause and full cleanup"),
            !Flight.IsEmpty() && Burst.Num() > Flight.Num() && !Ash.IsEmpty() && Ash.Num() < Burst.Num() &&
            Flight == Sample(-150) && Burst == Sample(90) && Sample(Shot.BurstMs).IsEmpty());
    }
    if (!Start(false))
        return false;
    Until(1 + G.Cards[G.Army[0].Card].Fireball.ReleaseTicks);
    G.Army[0].HP = 0;
    G.Army[1].Cell = G.Army[2].Cell = G.Army[0].Cell;
    Until(1 + BattleTime::Hz);
    TestTrue(TEXT("A miss after caster death still explodes on the locked cell"),
        G.Fireballs.Num() == 1 && G.Impacts.IsEmpty() && G.Fireballs[0].TargetCell != G.Army[0].Cell);
    if (!Start(false))
        return false;
    Until(G.Cards[G.Army[0].Card].Fireball.ReleaseTicks);
    G.Army[0].Frost.Until = BattleTime::Hz;
    Until(1 + BattleTime::Hz);
    TestTrue(TEXT("Frozen at release cancels the shot; rematch keeps no old explosions"),
        G.Fireballs.IsEmpty() && G.Impacts.IsEmpty());
    return true;
}
#endif
