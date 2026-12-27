#include "ZBattle.h"
#include "ZMarch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBattleFramesTest, "ZGame.Landscape.BattleFrames",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBattleFramesTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    int32 Forms = 0, Tracks = 0, Frames = 0;
    auto Check = [&](const FRow& Row)
    {
        FUnitSpec Spec{};
        Spec.LoadClips(Row);
        const TArray<TSharedPtr<FJsonValue>>* Skills = nullptr;
        if (Row->TryGetArrayField(TEXT("skillClips"), Skills))
            TestEqual(*Spec.Dir, Spec.SkillClips.Num(), Skills->Num());
        FCardIdle Fallback;
        TestTrue(*Spec.Dir, Fallback.Load(Row, {}) && Fallback.CardDir.IsEmpty() &&
                 Fallback.IdleOffsets.Num() == Spec.Frames[0].Num());
        FBattleFrames Set;
        if (!TestTrue(*Spec.Dir, Set.Load(Spec.Dir)))
            return false;
        ++Forms;
        for (int32 K = 0; K < Spec.TrackCount(); ++K)
        {
            if (Spec.Ends(K).IsEmpty())
                continue;
            TArray<FMotionFrame> Poses;
            TArray<int32> Ends;
            if (!TestTrue(*Spec.FrameKey(K, 0), Set.Read(Spec.Action(K), Poses, Ends) && Ends == Spec.Ends(K)))
                return false;
            for (int32 I = 0; I < Poses.Num(); ++I)
                TestEqual(*Spec.Dir, Poses[I].Key, Spec.FrameKey(K, I));
            ++Tracks;
            Frames += Poses.Num();
        }
        return true;
    };
    for (const TCHAR* Key : {TEXT("units"), TEXT("neutralUnits")})
        for (const auto& Value : G.Data->GetArrayField(Key))
        {
            const auto& Row = Value->AsObject();
            if (!Check(Row) || (Row->HasField(TEXT("advPortrait")) && !Check(Row->GetObjectField(TEXT("advPortrait")))))
                return false;
        }
    FBodyMotion Skin;
    if (!TestTrue(TEXT("Zombie decay"), Skin.Load(TEXT("zombie_v2"), TEXT("decay"))))
        return false;
    for (const auto& Poses : Skin.Poses)
    {
        ++Tracks;
        Frames += Poses.Num();
    }
    UE_LOG(LogTemp, Display, TEXT("Registered battle art: %d forms, %d tracks, %d frames"), Forms + 1, Tracks, Frames);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostCaptainTest, "ZGame.Landscape.GhostCaptain",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostCaptainTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Captain = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2014; });
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (!TestTrue(TEXT("Captain and opponent available"), Captain != INDEX_NONE && Guard != INDEX_NONE))
        return false;
    for (EUnitForm Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        G.Start(G.MapFor(false), 312);
        const FCard& Card = G.Cards[Captain];
        const FUnitSpec& Spec = Card.Spec(Form);
        const bool Advanced = Form == EUnitForm::Advanced;
        TestTrue(TEXT("Legendary undead summoner"), Card.Rank == LegendaryRank && Card.RaceId == 2 && Card.JobId == 9);
        TestEqual(TEXT("Appearance"), Spec.Dir, FString(Advanced ? TEXT("ghost_captain_v2") : TEXT("ghost_captain")));
        TestEqual(TEXT("HD portrait"), (Advanced ? Card.AdvIdle : Card.Idle).CardDir,
                  FString(Advanced ? TEXT("card_hd/2014_v2") : TEXT("card_hd/2014")));
        TestEqual(TEXT("Idle"), Spec.Frames[0].Num(), 6);
        TestEqual(TEXT("Run"), Spec.Frames[1].Num(), 8);
        if (!TestEqual(TEXT("Slash"), Spec.Frames[2].Num(), 24)) return false;
        TestEqual(TEXT("Slash hits at frame ten"), Spec.Frames[2][8], Spec.ImpactMs);
        TestTrue(TEXT("Full slash before pursuit"), Spec.RecoveryTicks(Form) * BattleTime::Ms >= Spec.Frames[2].Last());

        // The saber raise is available as art independently of the assigned skill slots.
        FBattleFrames Set;
        TArray<FMotionFrame> Poses;
        TArray<int32> Ends;
        if (!TestTrue(TEXT("Saber raise"), Set.Load(Spec.Dir) && Set.Read(TEXT("skill/skill1"), Poses, Ends)))
            return false;
        TestEqual(TEXT("Raise frames"), Poses.Num(), 24);
        TestTrue(TEXT("Raise duration"), !Ends.IsEmpty() && Ends.Last() == 1080);

        G.Tick = BattleTime::FromTenths(3) - 1;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        auto& Sailor = G.Army.Add_GetRef(FSoldier{0, Captain, Cell, -1, 460});
        Sailor.Serial = 101;
        Sailor.Form = Form;
        Sailor.RamReady = Sailor.TideReady = G.Tick + BattleTime::Hz; // Isolate the basic slash.
        G.Army.Add_GetRef(FSoldier{1, Guard, Cell, -1, 300}).Serial = 102;
        G.Step();
        TestTrue(TEXT("Melee impact follows the saber"), G.Impacts.ContainsByPredicate([&](const FImpact& E)
        {
            return E.Source == 101 && E.SourceCard == Captain && E.Melee && E.DelayMs == 180;
        }));

        G.Start(G.MapFor(false), 312, false);
        G.RedAuto = G.Auto = false;
        G.Tick = 2;
        const int32 Home = G.Castle[0] + 1;
        if (!TestTrue(TEXT("Build captain camp"), G.GMBuild(0, Home, ESite::Camp, Captain).IsEmpty()) ||
            (Advanced && !TestTrue(TEXT("Upgrade captain camp"), G.GMUpgradeCamp(Home).IsEmpty())))
            return false;
        G.Tiles[Home].Timer = G.Cards[Captain].Spec(Form).Spawn;
        G.Step();
        if (!TestEqual(TEXT("One recruit from captain camp"), G.Army.Num(), 1)) return false;
        const auto& Recruit = G.Army[0];
        TestTrue(TEXT("Camp level determines recruit form"),
                 Recruit.Home == Home && Recruit.Card == Captain && Recruit.Form == Form);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostFleetTest, "ZGame.Landscape.GhostFleet",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostFleetTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Captain = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2014; });
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Captain < 0 || Guard < 0 || !G.Cards[Captain].Fleet) return false;
    const auto& R = *G.Cards[Captain].Fleet;
    TestTrue(TEXT("Star and promotion limits"), R.Cap(0,false)==0 && R.Cap(1,false)==2 && R.Cap(2,false)==2 &&
             R.Cap(3,false)==3 && R.Cap(4,false)==4 && R.Cap(4,true)==5);
    auto ShipCell = [&] { return G.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Ship(); }); };
    auto Advance = [&](int32 Count) { for (int32 I=0; I<Count; ++I) G.Step(); };
    for (int32 Stars : {0, 4})
    {
        G.Start(G.MapFor(false), 312, false);
        G.Auto = G.RedAuto = false;
        G.Tick = 2;
        const int32 Mid = (G.Rows/2)*G.Cols + G.Cols/2;
        for (int32 I=0; I<G.Tiles.Num(); ++I)
            if (G.Distance(Mid,I)<=4) G.Tiles[I].Terrain = 0;
        int32 Serial = 500;
        auto Add = [&](int32 Card, int32 Side, int32 Cell, int32 RankStars, int32 HP) -> FSoldier&
        {
            auto& V = G.Army.Add_GetRef(FSoldier{Side,Card,Cell,-1,HP});
            V.HandStars = RankStars;
            V.Serial = Serial++;
            if (Side) V.CastingUntil = 10000;
            return V;
        };
        Add(Captain,0,Mid-2,Stars,500).Form = Stars ? EUnitForm::Advanced : EUnitForm::Base;
        Add(Guard,1,Mid,0,9000);
        Add(Guard,1,Mid+1,0,9000);
        Add(Guard,1,Mid+2,0,9000);
        Add(Guard,1,Mid+1+G.Cols,0,9000);
        Add(Guard,1,Mid+2+G.Cols,0,9000);
        Add(Guard,1,Mid+2+2*G.Cols,0,9000);
        Advance(4);
        const int32 Arrival = G.Army[0].FleetRelease;
        if (!TestTrue(TEXT("Ship sails before contact"), Arrival>G.Tick && Arrival-G.Tick <= R.SailTicks)) return false;
        Advance(Arrival - G.Tick - 1);
        TestTrue(TEXT("No early hull or damage"), ShipCell()==INDEX_NONE && G.Army[1].HP==9000);
        // Test continuous movement separately from the cell-centre samples.
        if (!Stars)
        {
            auto& Outside = Add(Guard,1,Mid-2*G.Cols,0,9000);
            Outside.FeetCell = Outside.Cell;
            Outside.PreviousFeet = Outside.Feet = G.CenterXY(Outside.Cell) - FIntPoint(0,1);
            auto& Inside = Add(Guard,1,Mid+2-G.Cols,0,9000);
            Inside.FeetCell = Inside.Cell;
            Inside.PreviousFeet = Inside.Feet = G.CenterXY(Inside.Cell) - FIntPoint(3*FBattle::GridScale/10,0);
        }
        G.Step();
        TestTrue(TEXT("Ram uses knowledge times 1.5"), R.Ram==FFixed(1.5));
        TestTrue(TEXT("Radius two includes (2,0) and (1,1), excludes (2,1) and (2,2)"),
            R.RamRadius==2 && R.ShellRadius==1 && R.Range==3 && G.Army[3].HP<9000 &&
            G.Army[5].HP==9000 && G.Army[6].HP==9000);
        TestTrue(TEXT("Circular stun lasts 2.5 seconds"),
            G.Army[4].HP<9000 && G.Army[4].Frost.StunUntil==G.Tick+50 &&
            G.Army[1].Frost.Stunned(G.Tick+49) && !G.Army[1].Frost.Stunned(G.Tick+50) &&
            G.Army[3].Frost.Stunned(G.Tick) && !G.Army[5].Frost.Stunned(G.Tick) && !G.Army[0].Frost.Stunned(G.Tick));
        if (!TestTrue(TEXT("AI casts and strikes real target and neighbours only"),
            G.Army[0].RamReady >= R.RamCD && G.Army[1].HP < 9000 && G.Army[2].HP < 9000 && G.Army[3].HP < 9000))
            return false;
        const int32 Cell = ShipCell();
        if (!Stars)
        {
            TestTrue(TEXT("A foot one fixed unit beyond the boundary escapes the ram"),
                     G.Army[7].HP==9000 && !G.Army[7].Frost.Stunned(G.Tick));
            TestTrue(TEXT("A foot at (1.7,-1) in a cell centred outside the circle is hit"),
                     G.Army[8].HP<9000 && G.Army[8].Frost.Stunned(G.Tick));
            TestEqual(TEXT("Zero stars leaves no tower"), Cell, INDEX_NONE);
            TestTrue(TEXT("Zero stars breaks up at contact"), !G.FleetCues.IsEmpty() &&
                G.FleetCues.Last().Cell==Mid && G.FleetCues.Last().From==INDEX_NONE);
            continue;
        }
        if (!TestTrue(TEXT("Ship stays exactly on the struck cell"), Cell==Mid && G.SiteClear(Mid))) return false;
        auto& T = G.Tiles[Cell];
        auto& S = T.TowerState.Ship;
        TestTrue(TEXT("Summon has independent tower statistics"), T.MaxHP == R.Levels[0].HP &&
                 S.Attack > R.Levels[0].Attack && S.Owner == G.Army[0].Serial && S.Cap == 5);
        Advance(21);
        TestTrue(TEXT("Tidal vortex gathers enemies and starts its own cooldown"),
                 G.Army[0].TideReady >= R.TideCD && G.Army[1].Cell == G.Army[2].Cell);
        G.Army[0].CastingUntil = 10000;
        const int32 Other = Mid - 4;
        if (!TestTrue(TEXT("Second ship for soul arbitration"),
                      G.GMBuild(0, Other, ESite::Tower, T.Tower).IsEmpty())) return false;
        auto& Second = G.Tiles[Other];
        Second.TowerState = T.TowerState;
        Second.TowerState.Ship.Owner = 899;
        G.Army[1].HP = 0;
        G.Step();
        TestTrue(TEXT("One ordinary 0-star soul gives one XP"), S.XP == 1 && S.Souls.Num()==1);
        TestTrue(TEXT("No duplicate XP or soul on a farther ship"), Second.TowerState.Ship.XP == 0 &&
                 Second.TowerState.Ship.Souls.IsEmpty());
        Second.ClearSite();
        Add(Captain,1,Mid,4,0);
        G.Step();
        TestTrue(TEXT("4-star rank 4 soul gives 17, carrying excess XP to the next level"),
                 T.Level == 2 && S.XP == 18-R.Levels[0].XP && S.Souls.Num()==2);
        Add(Captain,1,Mid,4,0);
        G.Step();
        TestTrue(TEXT("Level three applies star and rank advantages"), G.ShipAura(T) &&
                 G.ShipBonus(G.Army[0],G.Army[1]) == R.StarBonus * 4 + R.RankBonus * 3);
        auto Ally = G.Army[0];
        Ally.Cell = Cell + 2 + 2*G.Cols;
        TestTrue(TEXT("Ship aura includes corners of its two-tile square"), G.ShipBonus(Ally, G.Army[1]) > 0);
        Ally.Cell = Cell + 3;
        TestTrue(TEXT("Ship aura no longer buffs distant allies"), G.ShipBonus(Ally, G.Army[1]) == 0);
        Add(Captain,1,Mid,4,0);
        G.Step();
        if (!TestTrue(TEXT("Level four begins revenge clock"), G.ShipRevives(T) && S.ReviveAt == G.Tick+R.ReviveCD))
            return false;
        const int32 Count = S.Souls.Num();
        Advance(R.ReviveCD-1);
        TestEqual(TEXT("No early revival"), S.Souls.Num(), Count);
        G.Step();
        TestTrue(TEXT("One soul returns as friendly undead"), S.Souls.Num()==Count-1 &&
                 G.Army.Last().Side==0 && G.Army.Last().Card==Guard && G.Race(G.Army.Last())==2);
        G.Army.Last().HP = 0;
        G.Step();
        TestEqual(TEXT("Raised soldier cannot be recycled"), S.Souls.Num(), Count-1);
        Add(Captain,1,Mid,4,0);
        Add(Captain,1,Mid,4,0);
        G.Step();
        if (!TestTrue(TEXT("Promotion transforms level five hull"), G.Gunship(T) && S.Phase == ETowerPhase::Charging))
            return false;
        const FFixed OldRate = S.Rate;
        G.Army[0].RallyEnd = G.Tick + 100;
        G.Army[0].RallyPercent = 50;
        G.Step();
        TestTrue(TEXT("Captain haste affects guns and charge work"), S.Rate > OldRate && S.ChargeWork == S.RateFactor);
        G.Army.SetNum(1);
        for (int32 Delta : {-1,1,-G.Cols-1,-G.Cols+1,G.Cols-1,G.Cols+1,-G.Cols})
            Add(Guard,1,Cell+Delta,0,20000);
        S.ChargeWork = R.Charge - S.RateFactor;
        T.Cooldown = 1;
        G.Step();
        TestTrue(TEXT("Beam fires"), S.Phase == ETowerPhase::Firing);
        for (int32 I=1; I<=6; ++I) TestTrue(TEXT("Each of six rays hits"), G.Army[I].HP < 20000);
        TestTrue(TEXT("No vertical seventh ray"), G.Army[7].HP == 20000);
        G.TowerCues.Reset();
        T.Cooldown = 0;
        G.Step();
        if (!TestTrue(TEXT("Shell fires while beams are active"), !G.TowerCues.IsEmpty() && S.Phase == ETowerPhase::Firing))
            return false;
        const int32 Burst = G.TowerCues.Last().To;
        for (int32 I=1; I<=7; ++I)
            TestEqual(TEXT("Broadside hits by distance to the centre, not by square rings"),
                      G.Impacts.ContainsByPredicate([&](const FImpact& E)
                      { return E.Tick==G.Tick && E.Tower && E.From==Cell && E.Target==G.Army[I].Serial; }),
                      FVector2D(G.FeetXY(G.Army[I])-G.CenterXY(Burst)).Size() <= R.ShellRadius*FBattle::GridScale);
        Advance(R.Duration-1);
        TestTrue(TEXT("Full beam duration then cooldown"), S.Phase == ETowerPhase::Cooling);
        Advance(R.Cooldown);
        TestTrue(TEXT("Charge cycle resumes"), S.Phase == ETowerPhase::Charging);
        TestTrue(TEXT("Summon cannot be sold"), G.TowerRefund(0, Cell) == INDEX_NONE);
        T.ClearSite();
        TestTrue(TEXT("Losing the ship removes its aura"), G.ShipBonus(G.Army[0], G.Army[1]) == 0);
    }
    return true;
}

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
    TestTrue(TEXT("Exactly three tracks"), C.TrackCount() == 3 && C.Frames[0].Num() == 12 &&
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
                const FString Dir = FBattleFrames::Folder(C.Dir) / C.Action(K);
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
                    const FString File = C.FrameKey(K, I) + TEXT(".png");
                    TestTrue(*File, FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("B") / File));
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
            // The rider's collision disc can extend past this tile during the approach.
            G.Tiles[Cell].Terrain = 0;
            for (const int32 Adjacent : G.Tiles[Cell].Adjacent) G.Tiles[Adjacent].Terrain = 0;
            const int32 Index = Find(Id);
            G.Cards[Index].Stars = 4;
            const auto& Spec = G.Cards[Index].Spec(Form);
            G.Army.Add(FSoldier{0, Index, Cell, -1, 100});
            G.Army[0].Form = Form;
            G.Army[0].Serial = 1;
            G.Army.Add(FSoldier{1, Find(1001), Cell, -1, 1000});
            G.Army[1].Serial = 2;
            const int32 Contact = G.BodyRadius(G.Army[0]) + G.BodyRadius(G.Army[1]);
            G.Army[0].FeetCell = G.Army[1].FeetCell = Cell;
            G.Army[0].Feet = G.CenterXY(Cell) - FIntPoint(2000, 0);
            G.Army[1].Feet = G.Army[0].Feet + FIntPoint(Contact, 0);
            if (Id == 1006)
            {
                // A real step from just outside the 0.08-cell melee tolerance.
                G.Army[0].Feet.X -= 900;
                G.Army[0].ChargeTicks = Spec.ChargeMs / BattleTime::Ms - 1;
                G.Step();
                TestTrue(*FString::Printf(TEXT("Final charge step reaches contact (walk %d, charge %d, range %lld, contact %d)"),
                         int32(G.Army[0].Walking), G.Army[0].ChargeTicks, int64(G.Reach(G.Army[0], G.Army[1]).Raw()), Contact),
                         G.Army[0].Walking &&
                         G.Reach(G.Army[0], G.Army[1]).Raw() <= Contact + 800);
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
            G.Army[1].Walking = true;
            TestFalse(TEXT("Grounded seraph remains free to act"), G.MovementLocked(G.Army[3]));
            G.Army[3].Walking = true;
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
