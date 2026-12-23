#include "ZBattle.h"
#include "ZMarch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGrimReaperTest, "ZGame.Landscape.GrimReaper",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGrimReaperTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 N = G.NeutralUnits.IndexOfByPredicate([](const FCard& C) { return C.Id == 2011; });
    if (!TestTrue(TEXT("Reaper is registered separately"), N >= 0 && !G.Cards.ContainsByPredicate(
            [](const FCard& C) { return C.Id == 2011; }))) return false;
    const int32 Index = G.PlayerCardCount + N;
    const auto& C = G.DeployUnit(Index);
    TestTrue(TEXT("Reaper job matches the AI job list"), C.JobId == 10 && C.Job == TEXT("规则系") &&
        G.AI.Names[1].FindRef(C.JobId) == C.Job && G.AI.ValidTowerTarget(FAIRef{10, C.JobId}));
    TestTrue(TEXT("Summon icon uses the complete HD idle"), C.Idle.CardDir == TEXT("card_hd/2011") &&
        C.Idle.Ends == C.Frames[0]);
    const auto Row = G.Data->GetArrayField(TEXT("neutralUnits"))[N]->AsObject();
    TestTrue(TEXT("Flying, no corpse, full-width stats"), C.Flying && !C.LeavesCorpse &&
        C.HP == Row->GetNumberField(TEXT("hp")) && C.Knowledge == Row->GetIntegerField(TEXT("knowledge")) &&
        C.AdvancedSpec.HP == Row->GetObjectField(TEXT("advStats"))->GetNumberField(TEXT("hp")));
    TestTrue(TEXT("Exactly three tracks"), C.TrackCount() == 3 && C.Frames[0].Num() == 6 &&
        C.Frames[1].Num() == 8 && C.Frames[2].Num() == 16);
    for (bool Hand : {false, true})
    {
        G.Start(G.MapFor(false), 312, Hand);
        const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
        TestTrue(TEXT("Clean roster on restart"), G.Cards.Num() == G.PlayerCardCount && !G.GMUsed);
        for (int32 Side : {0, 1})
        {
            if (!G.GMSpawn(Side, Cell, Index, Side == 1).IsEmpty()) return false;
            const auto& U = G.Army.Last();
            const auto& Body = G.Cards[U.Card].Spec(U.Form);
            TestTrue(TEXT("Neutral has a report slot and shared motion"), G.GMUsed &&
                G.Reports[U.Side].IsValidIndex(Index) && Body.Dir == TEXT("grim_reaper") &&
                Body.Sample(U, false, 0, 0, INDEX_NONE).Track == 0 && Body.Sample(U, true, 0, 0, INDEX_NONE).Track == 1 &&
                Body.Sample(U, false, 0, 0, 299).Index == 5 && Body.Sample(U, false, 0, 0, 300).Index == 6 &&
                Body.Sample(U, false, 0, 0, 820).Track == 0);
        }
        auto Deck = G.Deck[0];
        Deck[0] = Index;
        TestFalse(TEXT("Not a deck option"), G.ValidDeck(Deck));
        TestFalse(TEXT("Not a barracks"), G.GMBuild(0, Cell + 1, ESite::Camp, Index).IsEmpty());
        if (Hand)
            TestFalse(TEXT("Not a troop card"), G.GMAddHandCard({INDEX_NONE, Index, 1}).IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZUnitScaleTest, "ZGame.Landscape.UnitScale",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZUnitScaleTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    G.Start(G.MapFor(false), 312);
    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1006; });
    if (Rider == INDEX_NONE)
        return false;
    auto& Card = G.Cards[Rider];
    const FRow Row = MakeShared<FJsonObject>();
    Card.LoadBattleScales(Row);
    TestEqual(TEXT("Legacy export defaults to original size"), Card.BaseScale, 1.f);
    Row->SetNumberField(TEXT("scale"), .8);
    Card.LoadBattleScales(Row);
    TestEqual(TEXT("Missing advanced scale inherits base"), Card.AdvScale, .8f);
    Row->SetNumberField(TEXT("advScale"), 1.4);
    Card.LoadBattleScales(Row);
    Card.Advanced = true;
    TestEqual(TEXT("Breakthrough uses advanced scale"), Card.BattleScale(0, EUnitForm::Standard), 1.4f);
    TestEqual(TEXT("Enemy keeps base scale"), Card.BattleScale(1, EUnitForm::Standard), .8f);

    // Two explicit forms share a cell even with a saved breakthrough.
    const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
    if (!G.GMSpawn(0, Cell, Rider, false).IsEmpty() || !G.GMSpawn(0, Cell, Rider, true).IsEmpty())
        return false;
    TArray<FVector> Centers;
    Centers.Init(FVector::ZeroVector, G.Tiles.Num());
    FMarch View;
    View.Advance(G, Centers);
    const FMarchPose Base = View[0], Advanced = View[1];
    Card.BaseScale = Card.AdvScale = 1.f;
    View.Reset();
    View.Advance(G, Centers);
    TestTrue(TEXT("Each form multiplies the original solo size once, even in a shared cell"),
             FMath::IsNearlyEqual(Base.Size(), 1.18f * .8f, .0001f) &&
             FMath::IsNearlyEqual(Advanced.Size(), 1.18f * 1.4f, .0001f));
    TestTrue(TEXT("Scaling leaves both ground anchors fixed"),
             Base.Foot(Centers, G.Army[0], 0, false).Equals(View[0].Foot(Centers, G.Army[0], 0, false)) &&
             Advanced.Foot(Centers, G.Army[1], 0, false).Equals(View[1].Foot(Centers, G.Army[1], 0, false)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZUnitMotionTest, "ZGame.Landscape.UnitMotion",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZUnitMotionTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Load battle data"), G.Load()))
        return false;

    int32 Clips = 0, Frames = 0, Skills = 0;
    for (const FCard& Card : G.Cards)
        for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            const auto& C = Card.Spec(Form);
            if (Form == EUnitForm::Advanced && C.Dir == Card.Dir)
                continue;
            for (int32 K = 0; K < C.TrackCount(); ++K)
            {
                const auto& Times = C.Ends(K);
                const FString Dir = C.Dir / C.Action(K);
                if (!TestFalse(*Dir, Times.IsEmpty()))
                    return false;
                ++Clips;
                FSoldier U{0, 0, 0, 0, 100};
                bool Moving = K == 1;
                U.Oni.EnchantedSwing = K == 2;
                if (C.IsSkillTrack(K))
                {
                    ++Skills;
                    const auto& Skill = C.SkillClips[K - 3];
                    Moving = Skill.Loop;
                    if (!TestFalse(*Dir, Skill.Slots.IsEmpty()))
                        return false;
                    for (int32 S : Skill.Slots)
                    {
                        U.PlaySkill(S, -BattleTime::Countdown, Skill.Finish);
                        TestEqual(*Dir, C.Sample(U, Moving, 0, 0, 0).Track, K);
                    }
                }
                int32 Start = 0;
                for (int32 I = 0; I < Times.Num(); ++I)
                {
                    const FString File = Dir / FString::Printf(TEXT("%d.png"), I + 1);
                    TestTrue(*File, FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B/battleunits") / File));
                    TestTrue(*File, Start < Times[I]);
                    for (int32 Ms : {Start, Times[I] - 1})
                    {
                        const auto Frame = C.Sample(U, Moving, (Ms + .5f) / Times.Last(), Ms, K == 2 || K == C.SteelTrack() ? Ms : 10000);
                        TestEqual(*File, Frame.Track, K);
                        TestEqual(*File, Frame.Index, I);
                    }
                    Start = Times[I];
                    ++Frames;
                }
                TestEqual(*Dir, C.Sample(U, false, 0, Start, 10000).Track, 0);
                if (U.ChargeFinish)
                    TestEqual(TEXT("No second swing after charge"), C.Sample(U, false, 0, Start, Start).Track, 0);
                if ((K == 2 || K == C.SteelTrack()) && C.ImpactMs)
                    TestEqual(*Dir, C.Sample(U, true, 0, Start, C.ImpactMs).Track, K);
            }
        }
    TestTrue(TEXT("Numbered skill clips exported for both tiers"), Skills >= 15);
    UE_LOG(LogTemp, Display, TEXT("Unit motion: %d clips including %d skills, %d frames checked"), Clips, Skills, Frames);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZUnitCueTest, "ZGame.Landscape.UnitCues",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZUnitCueTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    for (int32 Id : {1005, 1006, 2004})
        for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        {
            G.Start(G.MapFor(false), 312);
            G.Tick = 2;
            const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
            const int32 Index = Find(Id);
            G.Cards[Index].Stars = 4;
            const auto& Spec = G.Cards[Index].Spec(Form);
            G.Army.Add(FSoldier{0, Index, Cell, -1, 100});
            G.Army[0].Form = Form;
            G.Army[0].Serial = 1;
            G.Army.Add(FSoldier{1, Find(1001), Cell, -1, 1000});
            G.Army[1].Serial = 2;
            if (Id == 1006)
            {
                G.Army[0].Cell = G.Tiles[Cell].Adjacent[0];
                G.Army[0].Next = Cell;
                G.Army[0].Progress = .999f;
                G.Army[0].ChargeTicks = Spec.ChargeMs / BattleTime::Ms - 1;
                G.Step();
                TestEqual(TEXT("Charge loop on approach"), G.Army[0].SkillSlot, 5);
            }
            G.Step();
            if (Id == 1005)
            {
                TestTrue(TEXT("Windup plays on the living unit"), G.Soldier(1) && G.TerminalAttacks.IsEmpty() &&
                         Spec.Sample(G.Army[0], false, 0, 0, 0).Track == 2);
                for (int32 I = 0; I < Spec.Bomber.ImpactTicks; ++I)
                    G.Step();
                TestNull(TEXT("Bomber removed on time"), G.Soldier(1));
                TestEqual(TEXT("Detonation still visible"), G.TerminalAttacks.Num(), 1);
                for (int32 I = 0; I < BattleTime::FromTenths(12); ++I)
                    G.Step();
                TestTrue(TEXT("Cleanup after last frame"), G.TerminalAttacks.IsEmpty());
                continue;
            }
            const auto Sample = Spec.Sample(G.Army[0], false, 0, (G.Tick + BattleTime::Countdown) * BattleTime::Ms, 0);
            TestEqual(TEXT("Charge finish or sonic strike"), Spec.Action(Sample.Track),
                      FString(Id == 1006 ? TEXT("skill/skill5_1") : Form == EUnitForm::Base ? TEXT("skill/skill1") : TEXT("attack")));
        }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAngelStanceTest, "ZGame.Landscape.AngelStance",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAngelStanceTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    G.Start(G.MapFor(false), 312);
    const int32 Index = G.Cards.IndexOfByPredicate([](const FCard& Card) { return Card.Id == 1008; });
    if (Index == INDEX_NONE || G.Cards[Index].Frames[2].IsEmpty())
        return false;
    const auto& Card = G.Cards[Index];
    const int32 End = Card.Frames[2].Last();
    if (Card.AdvancedSpec.Frames[2].IsEmpty())
        return false;
    const int32 AdvancedEnd = Card.AdvancedSpec.Frames[2].Last();
    TArray<FVector> Centers;
    Centers.Init(FVector::ZeroVector, G.Tiles.Num());
    FMarch March;
    for (const auto Form : {EUnitForm::Standard, EUnitForm::Base, EUnitForm::Advanced, EUnitForm::Advanced, EUnitForm::Advanced})
    {
        auto& U = G.Army.Add_GetRef(FSoldier{0, Index, 0, -1, 100});
        U.Serial = G.Army.Num();
        U.Form = Form;
        U.AttackAge = 0;
    }
    March.Advance(G, Centers);
    const int32 Start = G.Army[0].MotionMs(G.Tick);
    for (int32 I : {0, 1, 2})
    {
        const auto& Pose = March[I].Angel;
        const auto& Body = Card.Spec(Card.BattleForm(0, G.Army[I].Form));
        const int32 Recovery = Start + Body.Frames[2].Last();
        TestEqual(TEXT("Starts airborne"), Pose.GroundFraction(Start), 0.f);
        TestEqual(TEXT("Landed by impact"), Pose.GroundFraction(Start + Body.ImpactMs), 1.f);
        TestTrue(TEXT("Ready for two seconds after recovery"), Pose.Ready(Recovery + 1999));
        TestFalse(TEXT("Idle at the boundary"), Pose.Ready(Recovery + 2000));
        TestEqual(TEXT("Hover resumes"), Pose.GroundFraction(Recovery + 2280), 0.f);
    }
    for (int32 I = 1; I <= BattleTime::Hz; ++I)
    {
        ++G.Tick;
        G.Army[0].AttackAge = I == BattleTime::Hz ? 0 : I * BattleTime::Seconds;
        G.Army[1].AttackAge = I * BattleTime::Seconds;
        G.Army[2].AttackAge = G.Army[0].AttackAge;
        G.Army[3].AttackAge = G.Army[4].AttackAge = I * BattleTime::Seconds;
        if (I == BattleTime::Hz - 1)
        {
            TestFalse(TEXT("Ready does not lock movement"), G.MovementLocked(G.Army[1]));
            G.Army[1].Next = 1;
            TestFalse(TEXT("Grounded seraph remains free to act"), G.MovementLocked(G.Army[3]));
            G.Army[3].Next = 1;
            G.Army[4].Angel.Slot = FAngelSpell::Sword;
            G.Army[4].Angel.Start = G.Tick;
            G.Army[4].PlaySkill(FAngelSpell::Sword, G.Tick);
        }
        March.Advance(G, Centers);
    }
    TestEqual(TEXT("No hop between swings"), March[0].Angel.GroundFraction(Start + 1000), 1.f);
    TestTrue(TEXT("New recovery restarts the wait"), March[0].Angel.Ready(Start + End + 2999));
    TestFalse(TEXT("Moving cancels the wait"), March[1].Angel.Ready(Start + 1000));
    TestEqual(TEXT("Seraph follow-up stays grounded"), March[2].Angel.GroundFraction(Start + 1000), 1.f);
    TestTrue(TEXT("Seraph hold restarts after the next recovery"), March[2].Angel.Ready(Start + AdvancedEnd + 2999));
    TestFalse(TEXT("Seraph hover starts after the new hold"), March[2].Angel.Ready(Start + AdvancedEnd + 3000));
    TestFalse(TEXT("Seraph leaves ready pose to move"), March[3].Angel.Ready(Start + 1000));
    TestFalse(TEXT("Seraph leaves ready pose to cast"), March[4].Angel.Ready(Start + 1000));
    TestTrue(TEXT("No change to flight rules"), Card.Flying);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRiderStopTest, "ZGame.Landscape.DeathKnight.ActionStop",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRiderStopTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Rider < 0 || Guard < 0) return false;
    // A lethal first strike removes the target long before the painted blade lands.
    // A surviving target also exercises the visual melee approach and a second swing.
    for (bool Hand : {false, true})
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    for (bool Lethal : {true, false})
    {
        G.Start(G.MapFor(false), 312, Hand);
        G.Tick = 2;
        G.Auto = G.RedAuto = false;
        G.Programs[0].Add(2007);
        G.Programs[1].Add(1001);
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        auto& RiderUnit = G.Army.Add_GetRef(FSoldier{0, Rider, Cell, -1, 460});
        RiderUnit.Serial = 1;
        RiderUnit.Form = Form;
        RiderUnit.HandStars = Hand ? 0 : INDEX_NONE;
        auto& Target = G.Army.Add_GetRef(FSoldier{1, Guard, Cell, -1, Lethal ? 1.f : 10000.f});
        Target.Serial = 2;
        Target.Cooldown = 50;
        G.IndexArmy();
        TArray<FVector> Centers;
        Centers.Init(FVector::ZeroVector, G.Tiles.Num());
        FMarch View;
        View.Advance(G, Centers);
        const auto Foot = View[0].Foot(Centers, G.Army[0], 0, false);
        const auto& Spec = G.Cards[Rider].Spec(Form);
        const int32 Steps = Form == EUnitForm::Advanced ? 16 : 18;
        TestEqual(*Spec.Dir, Spec.RecoveryTicks(Form), Steps);
        TestEqual(TEXT("Finish on the first step after the last pose"),
                  FMath::DivideAndRoundUp(Spec.Frames[2].Last(), BattleTime::Ms), Steps);
        for (int32 I = 0; I <= (Lethal ? Steps : 2 * BattleTime::Hz); ++I)
        {
            G.Step();
            View.Advance(G, Centers);
            const auto& U = G.Army[0];
            if (I == 0 && !TestTrue(TEXT("Real basic attack"), U.AttackAge == 0 && (G.Soldier(2) == nullptr) == Lethal))
                return false;
            if (Lethal && I == Steps)
            {
                TestTrue(TEXT("Pursuit resumes during cooldown with the run track"), U.Next >= 0 && U.Cooldown > 0 &&
                    View[0].Moving() && Spec.ActionTrack(U, true, U.MotionMs(G.Tick), Steps * BattleTime::Ms) == 1);
                break;
            }
            if (!TestTrue(*Spec.Dir, U.Cell == Cell && U.Next == INDEX_NONE && U.Progress == 0 &&
                View[0].Foot(Centers, U, 0, false).Equals(Foot) && View[0].Foot(Centers, U, 1, false).Equals(Foot)))
                return false;
        }
        if (!Lethal)
            TestTrue(TEXT("Second attack still fires"), G.Army[0].AttackAge < 1.f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZActionStopTest, "ZGame.Landscape.ActionStop",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZActionStopTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    FMarch View;
    TArray<FVector> Centers;
    auto Reset = [&](int32 Id, EUnitForm Form)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 2;
        G.Gold[1] = 0;
        View.Reset();
        Centers.Reset();
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
            Centers.Add(FVector(0, I * 112., 0));
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        const int32 Card = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
        G.Cards[Card].Stars = 4;
        auto& U = G.Army.Add_GetRef(FSoldier{0, Card, Cell, -1, 100});
        U.Form = Form;
        U.Serial = 1;
        return Cell;
    };
    auto Step = [&]()
    {
        G.Step();
        View.Advance(G, Centers);
    };
    // A killing blow removes the last target immediately. Neither pathfinding nor formation
    // easing may move the attacker through the remaining frames, even on the opposing side.
    G.Programs[0].Add(1001); // Start the killing swing on the first step.
    for (int32 Id : {1001, 1003, 1006, 2002, 2004})
    {
        const int32 Cell = Reset(Id, Id == 2002 ? EUnitForm::Advanced : EUnitForm::Base);
        const auto& Card = G.Cards[G.Army[0].Card];
        const auto& Spec = Card.Spec(G.Army[0].Form);
        const int32 Side = Id == 1003 ? 1 : 0;
        G.Army[0].Side = Side;
        if (Id == 1006)
            G.Army[0].ChargeTicks = Spec.ChargeMs / BattleTime::Ms;
        G.Army.Add_GetRef(FSoldier{1 - Side, 0, Cell, -1, 1}).Serial = 2;
        G.IndexArmy();
        View.Advance(G, Centers);
        const auto Foot = View[0].Foot(Centers, G.Army[0], 1, Spec.Flying);
        Step();
        if (!TestTrue(TEXT("Target died on first hit without a conversion in building mode"),
            !G.Soldier(2) && G.Army.Num() == 1))
            return false;
        const auto& U = G.Army[0];
        const int32 Duration = Spec.RecoveryTicks(U.Form, Id == 1006) * BattleTime::Ms;
        TestEqual(TEXT("Recovery is owned by combat"), U.Recovery * BattleTime::Ms, Duration);
        for (int32 Ms = 0; Ms < Duration; Ms += BattleTime::Ms)
        {
            if (!TestTrue(*Spec.Dir, U.Cell == Cell && U.Next == INDEX_NONE && U.Progress == 0 &&
                          View[0].Foot(Centers, U, 0, Spec.Flying).Equals(Foot) &&
                          View[0].Foot(Centers, U, 1, Spec.Flying).Equals(Foot)))
                break;
            Step();
        }
        TestTrue(TEXT("Route resumes before cooldown ends"), U.Next >= 0 && U.Cooldown > 0 && U.Cooldown < Spec.Interval);
    }

    const int32 Cell = Reset(1007, EUnitForm::Base);
    Step();
    Step();
    auto& Mage = G.Army[0];
    const int32 Next = Mage.Next;
    const FFixed Progress = Mage.Progress;
    if (!TestTrue(TEXT("Caster is mid-step"), Next >= 0 && Progress > 0))
        return false;
    const auto Foot = View[0].Foot(Centers, Mage, 1, false);
    // The cast clock owns the movement lock even when the shared gesture ends sooner.
    Mage.Fireball = {Next, G.Tick + 1, G.Tick + 100};
    Mage.PlaySkill(FFireballRules::Slot, Mage.Fireball.Start);
    const int32 CastTicks = G.Cards[Mage.Card].Fireball.CastTicks;
    for (int32 CastTick = 0; CastTick < CastTicks; ++CastTick)
    {
        Step();
        if (!TestTrue(TEXT("Cast holds the edge, slot, and foot position"),
                      Mage.Cell == Cell && Mage.Next == Next && G.Tiles[Next].Count[0] == 1 &&
                      Mage.Progress == Progress && View[0].Foot(Centers, Mage, 1, false).Equals(Foot)))
            break;
    }
    Step();
    TestTrue(TEXT("Continue along the reserved route after casting"), Mage.Next == Next && Mage.Progress > Progress);
    return true;
}
#endif
