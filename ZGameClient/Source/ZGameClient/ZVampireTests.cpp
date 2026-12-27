#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"


using namespace ZGame;

void AZBattleHUD::CheckVampireFX()
{
    const bool Advanced = !FParse::Param(FCommandLine::Get(), TEXT("ZBaseVampire"));
    const bool AuraPreview = FParse::Param(FCommandLine::Get(), TEXT("ZBloodAura"));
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
        if (AuraPreview)
        {
            // Left to right: out of range, adjacent ally, source, adjacent enemy.
            const int32 Guard = Game.Army[1].Card;
            for (int32 Cell : {Center - 2, Center - 3})
            {
                Game.Tiles[Cell].Terrain = 0;
                if (!Game.GMSpawn(0, Cell, Guard, false).IsEmpty() || Game.Army.Last().Cell != Cell)
                {
                    UE_LOG(LogTemp, Error, TEXT("Blood aura preview needs two extra open cells"));
                    TestStep = INDEX_NONE;
                    return;
                }
            }
            Game.Army[0].SwarmReady = 10 * BattleTime::Hz;
            if (FParse::Param(FCommandLine::Get(), TEXT("ZVampireHUD")))
                SelectedSoldier = Game.Army[2].Serial;
        }
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZVampireHUD"));
        Table->Zoom = AuraPreview ? (Mobile ? 1.65f : 1.9f) : (Mobile ? 2.25f : 2.7f);
        const auto Mid = (Table->Centers[Center] + Table->Centers[Center - (AuraPreview ? 3 : 1)]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    if (Frame == 48 && Advanced && !AuraPreview)
    {
        Game.Army[0].HP = 1;
        Game.Cast(2, 1);
    }
    SamplePreview(Frame);
    if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame == 11 || Frame == 33 || Frame == 61 || Frame == 72))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%03d.png"),
            AuraPreview ? TEXT("BloodAura") : TEXT("Vampire"), Frame), true, false);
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
            G.Programs[S].Add(1001); // First-tick basic hits for drain and lethal damage.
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
        auto& Unit = G.Army.Last();
        // Place the opposing pair in melee contact instead of relying on random spawn offsets.
        if (Offset == 0 && G.Army.Num() == 1) Unit.PreviousFeet = Unit.Feet = G.CenterXY(Unit.Cell);
        if (Offset == 0 && G.Army[0].Side != Side)
            Unit.PreviousFeet = Unit.Feet = G.Army[0].Feet + FIntPoint(G.BodyRadius(Unit) + G.BodyRadius(G.Army[0]), 0);
        Unit.Cooldown = 30;
        return G.Army.Last();
    };
    for (int32 Stars : {1, 2, 3})
    {
        Reset(Stars);
        Add(Bat, 0).Cooldown = 0;
        TestFixedEqual(*this, TEXT("Life boost once"), G.Army[0].HP, G.Cards[Bat].HP * 1.15f, .001f);
        TestFixedEqual(*this, TEXT("Attack unlock"), G.Cards[Bat].AttackPower(Stars),
                  G.Cards[Bat].Attack * (Stars == 1 ? 1.f : 1.15f), .001f);
        G.Army[0].HP = 100;
        Add(Guard, 1).HP = 10;
        G.Step();
        TestFixedEqual(*this, TEXT("Drain excludes overkill, includes own aura"), G.Army[0].HP, Stars == 3 ? 105.5f : 104.f, .001f);
    }
    Reset(3);
    Add(Bat, 0).Cooldown = 0;
    G.Army[0].HP = 100;
    Add(Skeleton, 1);
    G.Step();
    TestFixedEqual(*this, TEXT("No drain from undead"), G.Army[0].HP, 100.f);

    Reset(3);
    Add(Guard, 0).Cooldown = 0;
    G.Army[0].HP = 50;
    Add(Bat, 0);
    Add(Bat, 0);
    Add(Guard, 1);
    G.Step();
    TestFixedEqual(*this, TEXT("Aura does not stack"), G.BloodAura(G.Army[0]), .15f, .001f);
    TestTrue(TEXT("Ally drains on normal attack"), G.Army[0].HP > 50);

    for (bool Advanced : {false, true})
    {
        Reset(3);
        Add(Bat, 0, 0, Advanced).SwarmReady = 100;
        TestEqual(TEXT("Eight neighbors at the center"), G.Tiles[At].Adjacent.Num(), 8);
        for (int32 Cell : G.Tiles[At].Adjacent)
        {
            const auto& Ally = Add(Guard, 0, Cell - At);
            TestFixedEqual(*this, TEXT("Every adjacent ally receives lifesteal at full HP"), G.BloodAura(Ally), .15f, .001f);
        }
        TestFixedEqual(*this, TEXT("No second ring"), G.BloodAura(Add(Guard, 0, 2)), 0.f);
        TestFixedEqual(*this, TEXT("No enemy aura"), G.BloodAura(Add(Guard, 1, 1)), 0.f);
        G.Programs[0].FindChecked(1001).Rules.Add({1, {2}, {}, {{13}}, {}, {{4}}});
        FUnitBrain(G, G.Army[1]).Decide();
        TestEqual(TEXT("AI detects the adjacent benefit"), G.Army[1].AI.LastRule, 1);
        G.Army[0].HP = 0;
        TestFixedEqual(*this, TEXT("Dead source stops granting lifesteal immediately"), G.BloodAura(G.Army[1]), 0.f);
        FUnitBrain(G, G.Army[1]).Decide();
        TestEqual(TEXT("AI clears the benefit with the aura"), G.Army[1].AI.LastRule, 0);
    }

    Reset(3);
    Add(Guard, 0).Cooldown = 0;
    G.Army[0].HP = 50;
    Add(Bat, 0, -1).HandStars = 2;
    TestFixedEqual(*this, TEXT("Locked per-soldier aura"), G.BloodAura(G.Army[0]), 0.f);
    G.Army[1].HandStars = 3;
    Add(Guard, 1).HP = 100;
    G.Step();
    const FFixed Lost = 100.f - G.Army[2].HP;
    TestTrue(TEXT("Neighbor heals for 15% of actual basic attack damage"),
        Lost > 0 && FixedNear(G.Army[0].HP, 50.f + Lost * .15f, .001f));
    Add(Bat, 0);
    TestFixedEqual(*this, TEXT("Same-cell and adjacent auras do not stack"), G.BloodAura(G.Army[0]), .15f, .001f);
    G.Army.Last().HP = 0;
    TestFixedEqual(*this, TEXT("Remaining adjacent source still applies"), G.BloodAura(G.Army[0]), .15f, .001f);

    Reset(3);
    Add(Bat, 0);
    auto& Walker = Add(Guard, 0, 1);
    G.Cards[Guard].Speed = 1;
    Walker.PathGoal = At + 2;
    TestFixedEqual(*this, TEXT("Reservation does not remove aura early"), G.BloodAura(Walker), .15f, .001f);
    Walker.Cell = At + 2;
    G.ResetFoot(Walker);
    G.IndexArmy();
    TestTrue(TEXT("Leaving the last aura removes it on arrival"), Walker.Cell == At + 2 && !G.BloodAura(Walker));
    Walker.Cell = At + 1;
    G.ResetFoot(Walker);
    G.IndexArmy();
    TestTrue(TEXT("Re-entering restores aura on arrival"), Walker.Cell == At + 1 && G.BloodAura(Walker) > 0);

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
        const FFixed SwarmBite = FMath::Max(FFixed(1), FFixed(G.Cards[Bat].Knowledge) * G.Cards[Bat].Vampire.DamageMul - G.Armor(G.Army[1]));
        TestFixedEqual(*this, TEXT("Actual HP from two bites"), Source.HP, 100.f + 2 * SwarmBite * .4f, .001f);
        TestFalse(TEXT("Invincible target excluded"), G.Army[3].Bats.Active(G.Tick));
        for (int32 I = 0; I < 8 * BattleTime::Hz; ++I)
            G.Step();
        TestFixedEqual(*this, TEXT("Exactly eight bites"), G.Army[1].HP, 150.f - 8 * SwarmBite, .001f);
        TestFalse(TEXT("Expired"), G.Army[1].Bats.Active(G.Tick));
    }

    Reset(4);
    Add(Bat, 0);
    Add(Bat, 0).SwarmReady = 5;
    Add(Guard, 1, 1).HP = 150;
    const FFixed SwarmBite = FMath::Max(FFixed(1), FFixed(G.Cards[Bat].Knowledge) * G.Cards[Bat].Vampire.DamageMul - G.Armor(G.Army[2]));
    G.Step();
    for (int32 I = 0; I < 5; ++I)
        G.Step();
    TestFixedEqual(*this, TEXT("Refresh preserves first bite clock"), G.Army[2].HP, 150.f - SwarmBite, .001f);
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
    TestFixedEqual(*this, TEXT("Count revives at 80 percent"), G.Army[0].HP, G.Cards[Bat].AdvancedSpec.MaxHP(4) * .8f, .001f);
    TestTrue(TEXT("No death or debuff"), G.Kills[1] == 0 && G.Deaths.IsEmpty() && !G.Army[0].Sealed(G.Tick) &&
             G.Army[0].ReviveReady == 1 + 30 * BattleTime::Hz);
    G.Army[0].HP = 1;
    G.Cast(2, 1);
    TestTrue(TEXT("Second death during cooldown"), G.Army[0].HP <= 0 && G.Kills[1] == 1);

    // Physical swarm skips ghost (2003), hits min-1 floor on high armor, and respects 3038 physical reduction.
    const int32 Ghost = Find(2003);
    if (Ghost < 0) return false;
    Reset(4);
    Add(Bat, 0);
    Add(Ghost, 1, 1);
    G.Step();
    TestFalse(TEXT("Physical swarm skips physical-immune ghost alone"), G.Army[1].Bats.Active(G.Tick) || G.Army[0].SwarmReady > G.Tick);
    Reset(4);
    Add(Bat, 0);
    Add(Ghost, 1, 1);
    Add(Guard, 1, 1, true).HP = 150;
    G.Step();
    const FFixed HeavyBite = FMath::Max(FFixed(1), (FFixed(G.Cards[Bat].Knowledge) * G.Cards[Bat].Vampire.DamageMul - G.Armor(G.Army[2])) *
                                                   G.Cards[Guard].AdvancedSpec.Multipliers(4).PhysicalTaken);
    TestTrue(TEXT("Swarm hits heavy infantry with physical reduction and skips co-located ghost"),
        !G.Army[1].Bats.Active(G.Tick) && G.Army[2].Bats.Active(G.Tick));
    TestFixedEqual(*this, TEXT("Swarm respects heavy infantry armor and 3038 physical reduction"), 150.f - G.Army[2].HP, HeavyBite, .001f);
    const auto SavedGuardDef = G.Cards[Guard].Defense;
    G.Cards[Guard].Defense = 100;
    Reset(4);
    Add(Bat, 0);
    Add(Guard, 1, 1).HP = 150;
    G.Step();
    TestFixedEqual(*this, TEXT("Swarm hits min-1 floor against high armor"), 150.f - G.Army[1].HP, 1.f, .001f);
    G.Cards[Guard].Defense = SavedGuardDef;
    return true;
}
#endif
