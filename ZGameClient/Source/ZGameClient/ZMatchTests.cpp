#include "ZMatchLink.h"
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "Misc/FileHelper.h"
#include "ZMarch.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFixedBattleTest, "ZGame.Landscape.Frames.FixedPoint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFixedBattleTest::RunTest(const FString&)
{
    constexpr auto E = FFixed::FromRaw(1);
    constexpr auto Half = FFixed::FromRaw(5000);
    constexpr auto Cap = FFixed::FromRaw(FFixed::Limit);
    TestTrue(TEXT("Half units round away from zero"), E * Half == E && -E * Half == -E &&
        E / 2 == E && -E / 2 == -E && E / 3 == 0);
    TestTrue(TEXT("Large products and quotients saturate with sign"), Cap * 2 == Cap &&
        -Cap / Half == -Cap && Cap + E == Cap && -Cap - E == -Cap && Cap * Half == Cap / 2 &&
        (Cap - E) * (Cap - E) == Cap && Cap / Cap == 1);
    TestTrue(TEXT("Time conversion respects the exact tick boundary"),
        BattleTime::FixedStep * BattleTime::Hz == 1 && BattleTime::FromSeconds(BattleTime::FixedStep) == 1 &&
        BattleTime::FromSeconds(BattleTime::FixedStep + E) == 2);
    FRandomStream Stream(17), Reference(17);
    const bool Never = BattleRandom::Roll(Stream, 0);
    const bool Always = BattleRandom::Roll(Stream, 1);
    Reference.GetUnsignedInt();
    Reference.GetUnsignedInt();
    TestTrue(TEXT("Guaranteed and impossible chances each consume one draw"),
        !Never && Always && Stream.GetCurrentSeed() == Reference.GetCurrentSeed());

    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 726);
    G.Tick = 0;
    G.RedAuto = G.Auto = false;
    const int32 Id = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Id == INDEX_NONE) return false;
    auto& Card = G.Cards[Id];
    Card.Advanced = false;
    Card.StarStats.Reset();
    Card.Attack = 15;
    Card.Defense = 4.6;
    Card.Crit = 0;
    const int32 At = G.Cols * (G.Rows / 2) + G.Cols / 2;
    G.Tiles[At].Terrain = 0;
    for (int32 Side : {0, 1})
    {
        G.Programs[Side].Add(Card.Id);
        if (!G.GMSpawn(Side, At, Id, false).IsEmpty()) return false;
    }
    G.Army[0].Cooldown = 0;
    auto& Target = G.Army[1];
    Target.Cooldown = 100;
    Target.HP = 100;
    Target.Ward = {E, E, 10};
    // Place the second infantry at physical contact for this single-tick precision test.
    Target.Feet=Target.PreviousFeet=G.Army[0].Feet+FIntPoint(G.BodyRadius(G.Army[0])+G.BodyRadius(Target),0);
    G.Step();
    if (!TestEqual(TEXT("Both soldiers survive"), G.Army.Num(), 2)) return false;
    TestEqual(TEXT("15 attack minus a 0.0001 ward and 4.6 armor"), G.Army[1].HP.Raw(), int64(896001));
    TestEqual(TEXT("Attacker credit preserves the final digit"), G.Reports[0][Id].Damage.Raw(), int64(103999));
    TestEqual(TEXT("Damage taken agrees exactly"), G.Reports[1][Id].Taken.Raw(), int64(103999));
    const uint32 Hash = G.StateHash();
    G.Army[1].HP += E;
    TestNotEqual(TEXT("One raw unit changes the frame digest"), G.StateHash(), Hash);
    G.Army[1].HP -= E;
    G.Reports[0][Id].Damage += FFixed::FromRaw(1LL << 32);
    TestNotEqual(TEXT("Digest includes the high word of totals"), G.StateHash(), Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCadenceTest, "ZGame.Landscape.Frames.Cadence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCadenceTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 726);
    G.RedAuto = false;
    FMatchSession S;
    S.Begin(G, 726);
    for (int32 Frame = 1; Frame <= 180; ++Frame)
    {
        S.Advance(G, 1. / 60);
        TestEqual(TEXT("Three 60 FPS samples per simulation step"), G.Tick, Frame / 3 - 60);
        TestTrue(TEXT("Interpolation time stays within one tick"), S.Fraction() >= 0 && S.Fraction() < .05f);
    }
    if (!TestEqual(TEXT("Three second countdown"), G.Tick, 0)) return false;
    const int32 At = G.Cols * (G.Rows / 2) + G.Cols / 2;
    G.Tiles[At].Terrain = 0;
    const int32 Id = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (!G.GMSpawn(0, At, Id, false).IsEmpty() || !G.GMSpawn(1, At, Id, false).IsEmpty())
        return false;
    G.Army[0].Cooldown = .1f;
    G.Programs[0].Add(1001); // Cache a basic attack, not a first-tick self cast.
    G.Army[1].Cooldown = 100.f;
    const FFixed HP = G.Army[1].HP;
    const int32 Gold = G.Gold[0];
    for (int32 Tick = 1; Tick <= 20; ++Tick)
    {
        S.Advance(G, .05);
        if (!TestEqual(TEXT("One step per 50 ms"), G.Tick, Tick) || G.Army.Num() != 2)
            return false;
        TestEqual(TEXT("Choose every other step"), G.Army[0].AI.Decisions, (Tick + 1) / 2);
        if (Tick == 1) TestFixedEqual(*this, TEXT("Cooldown still running"), G.Army[1].HP, HP);
        if (Tick == 2) TestTrue(TEXT("Cached attack resolves between decisions"), G.Army[1].HP < HP);
        if (Tick < 20) TestEqual(TEXT("No extra income"), G.Gold[0], Gold);
    }
    TestEqual(TEXT("One payment per second"), G.Gold[0], Gold + G.Tiles[G.Castle[0]].Income);
    G.Tick = BattleTime::Limit - 2;
    S.Step(G);
    TestEqual(TEXT("No early timeout"), G.Winner, -2);
    S.Step(G);
    TestTrue(TEXT("Three minute timeout"), G.Tick == 3600 && G.Winner != -2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMatchReplayTest, "ZGame.Landscape.Frames.Replay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMatchReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load()) return false;
    TestTrue(TEXT("Headless needs no clips or portrait"), Live.Cards[0].Frames[2].IsEmpty() &&
        Live.Cards[0].Idle.Ends.IsEmpty() && Live.ConfigHash == View.ConfigHash);
    Live.Cards[0].Stars = 4;
    Live.Cards[0].Advanced = true;
    Live.Deck[0].Swap(0, 3);
    Live.Programs[0].Add(Live.Cards[0].Id, Live.AI.Default(Live.Cards[0].JobId));
    Live.Start(Live.MapFor(false), 456);
    Live.RedAuto = false;
    FMatchSession Source;
    Source.Begin(Live, 456);
    Source.Advance(Live, 2.5);
    TestEqual(TEXT("Bounded catch-up"), Live.Tick, 8 - BattleTime::Countdown);
    for (int32 I = 0; I < 10; ++I)
        Source.Advance(Live, .05);
    TestEqual(TEXT("Unpaid ticks preserved"), Live.Tick, 0);
    const int32 Mine = Live.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 0 && T.Marker == 0; });
    const int32 Enemy = Live.Tiles.IndexOfByPredicate([](const FTile& T) { return T.Side == 1 && T.Marker == 0; });
    TestFalse(TEXT("Bad side"), Source.Submit(Live, -1, {EMatchOp::Auto, 1}));
    TestFalse(TEXT("Bad tile"), Source.Submit(Live, 1, {EMatchOp::Build, -1}));
    TestTrue(TEXT("Blue mine"), Source.Submit(Live, 0, {EMatchOp::Build, Mine}));
    TestTrue(TEXT("Red mine"), Source.Submit(Live, 1, {EMatchOp::Build, Enemy}));
    TestTrue(TEXT("Red spell"), Source.Submit(Live, 1, {EMatchOp::Cast, 0}));
    TestTrue(TEXT("Blue spell"), Source.Submit(Live, 0, {EMatchOp::Cast, 2}));
    TestEqual(TEXT("Unsealed inputs cannot change state"), Live.Tiles[Mine].Site, ESite::Empty);
    Source.Step(Live);
    TestTrue(TEXT("Two independent commanders"), Live.Tiles[Mine].Site == ESite::Mine &&
        Live.Tiles[Enemy].Site == ESite::Mine && Live.RedHaste > 0 && !Live.Haste &&
        Live.Slow > 0 && Live.RedUses[0] == Live.Uses[0] - 1 && Live.Uses[2] == Live.RedUses[2] - 1);
    while (Live.Tick < 30 * BattleTime::Hz) Source.Step(Live);
    Source.Submit(Live, 0, {EMatchOp::Upgrade, Mine});
    Source.Submit(Live, 0, {EMatchOp::Auto, 1});
    Source.Submit(Live, 1, {EMatchOp::Auto, 1});
    Source.Step(Live);
    TestTrue(TEXT("Upgrade and auto follow command order"), Live.Tiles[Mine].Level == 2 && Live.Auto && Live.RedAuto);
    while (Live.Winner == -2 && Live.Tick < BattleTime::Limit) Source.Step(Live);
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Match-"), TEXT(".zrp"));
    FMatchTape Tape;
    if (!TestTrue(TEXT("Save tape"), Source.Tape.Save(Path)) ||
        !TestTrue(TEXT("Read tape before loading any map"), Tape.Load(Path, View)))
        return false;
    TArray<uint8> Bytes;
    FFileHelper::LoadFileToArray(Bytes, *Path);
    Bytes.Last() ^= 1;
    FFileHelper::SaveArrayToFile(Bytes, *Path);
    FMatchTape Bad;
    TestFalse(TEXT("Corrupt file rejected"), Bad.Load(Path, View));
    IFileManager::Get().Delete(*Path);
    TestTrue(TEXT("Recorded both sides and same-frame order"), Tape.Inputs.Num() == 7 &&
        Tape.Inputs[3].Tick == 1 && Tape.Inputs[3].Sequence == 3 && Tape.Inputs[4].Sequence == 0);
    auto Wrong = Tape;
    Wrong.Setup.Config ^= 1;
    FMatchSession Player;
    TestFalse(TEXT("Config mismatch"), Player.Replay(View, MoveTemp(Wrong)));
    Wrong = Tape;
    Wrong.Hashes[2] ^= 1;
    if (!Player.Replay(View, MoveTemp(Wrong))) return false;
    Player.Advance(View, .8);
    TestTrue(TEXT("First divergent frame stops playback"), !Player.Error.IsEmpty() && View.Tick == 3 - BattleTime::Countdown);
    // Change only art, including the original 600 -> 700 ms infantry regression.
    View.Cards[0].Frames[2].Last() += 100;
    for (auto& C : View.Cards)
    {
        C.AdvancedMotion.Reset();
        C.SkillClips.Reset();
        C.AdvancedSpec.SkillClips.Reset();
    }
    for (int32 FPS : {30, 60, 120})
    {
        auto Copy = Tape;
        if (!Player.Replay(View, MoveTemp(Copy))) return false;
        TestFalse(TEXT("Playback blocks local commands"), Player.Submit(View, 0, {EMatchOp::Auto, 1}));
        TestTrue(TEXT("Snapshot restores profile and AI"), View.Cards[0].Advanced &&
            View.Deck[0] == Live.Deck[0] && View.Programs[0].Contains(Live.Cards[0].Id));
        Player.Advance(View, 1., 0);
        TestEqual(TEXT("Paused"), View.Tick, -BattleTime::Countdown);
        FMarch March;
        TArray<FVector> Centers;
        for (const auto& T : View.Tiles) Centers.Add(FVector(T.Cube) * 100.);
        Player.OnFrame = [&](const FBattle& State, TConstArrayView<FMatchCommand>, uint32)
        {
            March.Advance(State, Centers);
        };
        const double Rate = FPS == 120 ? 2. : 1.;
        for (int32 I = 0; I < 185 * FPS && View.Winner == -2 && Player.Error.IsEmpty(); ++I)
        {
            Player.Advance(View, 1. / FPS, Rate);
            March.Advance(View, Centers);
        }
        Player.OnFrame = {};
        TestTrue(*FString::Printf(TEXT("%d FPS: every frame and final result match"), FPS),
            Player.Error.IsEmpty() && View.Tick == Live.Tick && View.Winner == Live.Winner &&
            Live.StateHash() == View.StateHash());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMatchLinkTest, "ZGame.Landscape.Frames.Direct",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMatchLinkTest::RunTest(const FString&)
{
    FBattle Blue, Red;
    if (!Blue.Load(false) || !Red.Load(false)) return false;
    Blue.TowerSets[0] = {{3, 0, 2}};
    Red.TowerSets[0] = {{1, 2, 0}};
    Red.CastleRaces[0] = ECastleRace::Undead;
    Blue.TowerTargets[0].Add(2, FAIRef{6, 50});
    Red.TowerTargets[0].Add(2, FAIRef{18});
    FMatchSession Host, Guest;
    FMatchLink A, B;
    // Keep the real shared pool and independent streams. Expanding the catalogue changes
    // the seed which deals both peers a chest on the first special refill.
    int32 Seed = 314;
    if (HandRules::Enabled)
    {
        FBattle Probe = Blue;
        const int32 ChestIndex = Probe.HandConfig.Specials.IndexOfByPredicate(
            [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Chest; });
        if (ChestIndex < 0) return false;
        for (Seed = 1; Seed <= 4096; ++Seed)
        {
            Probe.Start(Probe.MapFor(false), Seed, true);
            auto First = [&](int32 Side)
            {
                return Probe.SpecialAtRoll(BattleRandom::Range(Probe.Hands[Side].SpecialRandom, 1, Probe.SpecialWeight()));
            };
            if (First(0) == ChestIndex && First(1) == ChestIndex) break;
        }
        if (!TestTrue(TEXT("Find a shared first chest"), Seed <= 4096)) return false;
    }
    if (!TestTrue(TEXT("Two TCP peers"), A.Listen(0, 102, Seed, false, true) && A.Port() > 0 &&
        B.Join(TEXT("127.0.0.1"), A.Port()))) return false;
    auto Pump = [&](double Dt)
    {
        if (A.Pump(Blue, Host, Dt) && B.Pump(Red, Guest, Dt)) return true;
        AddError(A.Error + B.Error + Host.Error + Guest.Error);
        return false;
    };
    for (int32 I = 0; I < 500 && !A.Ready(); ++I)
    {
        if (!Pump(.001)) return false;
        FPlatformProcess::Sleep(.001f);
    }
    if (!TestTrue(TEXT("Version, config and handshake"), A.Ready() && B.Ready() &&
        Blue.StateHash() == Red.StateHash() && !Blue.RedAuto && !Red.Auto)) return false;
    TestTrue(TEXT("Both peers and tapes agree on independent tower goals"),
        Red.TowerTargets[0].FindRef(2) == FAIRef{6, 50} && Blue.TowerTargets[1].FindRef(2) == FAIRef{18} &&
        Host.Tape.Setup.TowerTargets[1].FindRef(2) == FAIRef{18} &&
        Guest.Tape.Setup.TowerTargets[0].FindRef(2) == FAIRef{6, 50});
    if (Blue.HandMode)
    {
        TestTrue(TEXT("Peers and tapes agree on both castle choices"),
            Blue.CastleRaces[1] == ECastleRace::Undead && Red.CastleRaces[0] == ECastleRace::Human &&
            Host.Tape.Setup.CastleRaces[1] == ECastleRace::Undead && Guest.Tape.Setup.CastleRaces[1] == ECastleRace::Undead);
        TestTrue(TEXT("Each peer keeps its selected towers"), Blue.TowerSets[1].Find(3) < 0 &&
            Red.TowerSets[0].Find(1) < 0 && Host.Tape.Setup.TowerSets[1].Find(2) == 1 &&
            Guest.Tape.Setup.TowerSets[0].Find(3) == 0);
    }
    for (int32 I = 0; I < 36; ++I)
        if (!Pump(.1)) return false;
    const int32 Mine = Red.Tiles.IndexOfByPredicate([&](const FTile& T)
        { return T.Side == 1 && (Red.HandMode ? !T.Terrain && T.Site == ESite::Empty : T.Marker == 0); });
    if (Red.HandMode && !TestTrue(TEXT("Guest received an opening mine"), Red.Hands[1].Mines() > 0)) return false;
    const auto Purchase = Red.HandMode ? FMatchInput{EMatchOp::PlayCard, Red.Hands[1].MineCards[0].Token, Mine}
                                       : FMatchInput{EMatchOp::Build, Mine};
    TestTrue(TEXT("Guest requests mine and spell"), B.Input(Red, Guest, Purchase) &&
        B.Input(Red, Guest, {EMatchOp::Cast, Red.HandMode ? 0 : 1}));
    TestTrue(TEXT("Guest cannot advance on elapsed time"), B.Pump(Red, Guest, .8) && Red.Tick <= Blue.Tick);
    if (Blue.HandMode)
    {
        for (int32 I = 0; I < 300 && Red.Tick < Red.HandConfig.SpecialInterval; ++I)
            if (!Pump(.1)) return false;
        const int32 Chest = Blue.Hands[0].Slots[Blue.HandConfig.TroopCapacity].Token;
        const auto Left = Blue.ChestOptions(0, Chest), Right = Red.ChestOptions(1, Chest);
        if (!TestTrue(TEXT("Chests dealt to both peers"), Left.Num() == 3 && Right.Num() == 3)) return false;
        TestTrue(TEXT("Each peer sends only its own token and choice"),
            A.Input(Blue, Host, {EMatchOp::ChooseChest, Chest, 2}) && B.Input(Red, Guest, {EMatchOp::ChooseChest, Chest, 0}));
        for (int32 I = 0; I < 10; ++I)
            if (!Pump(.1)) return false;
        const auto* L = Blue.Hands[0].Find(Chest + 1);
        const auto* R = Red.Hands[1].Find(Chest + 1);
        TestTrue(TEXT("Each player gets their previewed reward"), L && R &&
            L->Card == Left[2].Card && L->Special == Left[2].Special && L->Level == Left[2].Level &&
            R->Card == Right[0].Card && R->Special == Right[0].Special && R->Level == Right[0].Level);
        for (int32 I = 0; I < 1800 && Red.Tick < Red.HandConfig.RecruitUnlock; ++I)
            if (!Pump(.1)) return false;
        // Regular draws now fill the troop slots before recruitment unlocks. Free a slot over TCP.
        const int32 Soldier = Red.Hands[1].Slots[0].Token;
        const int32 Drop = Red.Tiles.IndexOfByPredicate([&](const FTile& T)
            { return T.Side == 1 && !T.Terrain && T.Site == ESite::Empty; });
        if (!TestTrue(TEXT("Guest deploys before recruiting"), Red.CanDrop(1, Soldier, Drop) &&
            B.Input(Red, Guest, {EMatchOp::PlayCard, Soldier, Drop}))) return false;
        TestTrue(TEXT("Guest requests a troop through the normal command channel"),
            B.Input(Red, Guest, {EMatchOp::Recruit}));
        for (int32 I = 0; I < 10; ++I)
            if (!Pump(.1)) return false;
        TestTrue(TEXT("Recruitment and cooldown reached both peers"),
            !Red.Hands[1].Find(Soldier) && Red.Hands[1].RecruitReady > Red.Tick &&
            Blue.Hands[1].RecruitReady == Red.Hands[1].RecruitReady);
        const int32 Arrow = HandRules::TowerToken(1);
        const int32* Lot = Red.Tiles[Red.Castle[1]].Adjacent.FindByPredicate(
            [&](int32 Cell) { return Red.CanDrop(1, Arrow, Cell); });
        if (!TestTrue(TEXT("Guest builds a tower"), Lot && B.Input(Red, Guest, {EMatchOp::PlayCard, Arrow, *Lot})))
            return false;
        const int32 At = *Lot;
        for (int32 I = 0; I < 10; ++I)
            if (!Pump(.1)) return false;
        TestTrue(TEXT("Both peers see the same construction start"), Red.TowerBuilding(Red.Tiles[At]) &&
            Blue.TowerBuilding(Blue.Tiles[At]) && Red.Tiles[At].BuiltTick == Blue.Tiles[At].BuiltTick);
        if (!TestTrue(TEXT("Guest sells its tower through the command channel"), Red.TowerRefund(1, At) > 0 &&
            B.Input(Red, Guest, {EMatchOp::SellTower, At, Red.Tiles[At].TowerState.SaleToken}))) return false;
        for (int32 I = 0; I < 10; ++I)
            if (!Pump(.1)) return false;
        TestTrue(TEXT("Both peers applied the same sale"),
            Red.Tiles[At].Site == ESite::Empty && Blue.Tiles[At].Site == ESite::Empty &&
            Red.Tiles[At].PaidGold > 0 && Red.Tiles[At].PaidGold == Blue.Tiles[At].PaidGold);
    }
    TestTrue(TEXT("Two-sided orders"), A.Input(Blue, Host, {EMatchOp::Auto, 1}) &&
        B.Input(Red, Guest, {EMatchOp::Auto, 1}));
    for (int32 I = 0; I < 2300 && Red.Winner == -2; ++I)
    {
        if (!Pump(.1)) return false;
        if (!(I % 16)) FPlatformProcess::Sleep(.001f);
    }
    TestTrue(TEXT("Host sealed guest intents"), Host.Tape.Inputs.Num() == (Blue.HandMode ? 10 : 4) &&
        (Blue.HandMode ? Blue.RedUses[0] == INDEX_NONE && Red.Uses[0] == INDEX_NONE &&
                         Blue.RedReady[0] > 0 && Blue.RedReady[0] == Red.RedReady[0] && !Red.Ready[0] :
                         Blue.RedUses[1] == 1 && Red.Uses[1] == 2) && Blue.RedAuto && Red.Auto);
    TestTrue(TEXT("Peers match through final frame"), Red.Winner != -2 && Red.Winner == Blue.Winner &&
        Guest.Tape.Hashes == Host.Tape.Hashes && Blue.StateHash() == Red.StateHash());
    TestFalse(TEXT("Duplicate frame rejected"), Guest.Receive(Red, Red.Tick, {}, 0));
    if (Blue.HandMode)
    {
        const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Chest-"), TEXT(".zrp"));
        FMatchSession Replay;
        FMatchTape Tape;
        const uint32 Final = Blue.StateHash();
        const bool Loaded = Host.Tape.Save(Path) && Tape.Load(Path, Blue);
        IFileManager::Get().Delete(*Path);
        if (!Loaded || !Replay.Replay(Blue, MoveTemp(Tape))) return false;
        while (Blue.Winner == -2 && Replay.Step(Blue)) {}
        TestTrue(TEXT("Two chest choices replay through the final frame"),
            Replay.Error.IsEmpty() && Final == Blue.StateHash());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMatchArtTest, "ZGame.Landscape.Frames.ArtIsolation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMatchArtTest::RunTest(const FString&)
{
    FBattle Baseline, Edited;
    if (!Baseline.Load(false) || !Edited.Load()) return false;
    const int32 Infantry = Edited.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Infantry < 0 || Edited.Cards[Infantry].Frames[2].IsEmpty()) return false;
    Edited.Cards[Infantry].Frames[2].Last() += 100;
    const auto& Row = Edited.Data->GetArrayField(TEXT("units"))[Infantry]->AsObject();
    Row->GetObjectField(TEXT("clips"))->SetArrayField(TEXT("attack"), {MakeShared<FJsonValueNumber>(700.)});
    TestEqual(TEXT("Art and rule fingerprints are independent"),
        FBattle::RulesHash(Edited.Data, Edited.AI.SourceHash), Baseline.ConfigHash);
    for (int32 I = 0; I < Baseline.Maps.Num(); ++I)
    {
        Baseline.Start(I, 456);
        Edited.Start(I, 456);
        Baseline.Auto = Edited.Auto = true;
        while (Baseline.Winner == -2 && Baseline.Tick < BattleTime::Limit)
        {
            Baseline.Step();
            Edited.Step();
            if (Baseline.StateHash() != Edited.StateHash())
            {
                AddError(FString::Printf(TEXT("Animation divergence on map %d tick %d"), Baseline.MapId, Baseline.Tick));
                return false;
            }
        }
        UE_LOG(LogTemp, Display, TEXT("Art isolation map=%d tick=%d winner=%d hash=%08x"),
               Baseline.MapId, Baseline.Tick, Baseline.Winner, Baseline.StateHash());
    }
    Row->SetNumberField(TEXT("atk"), Row->GetNumberField(TEXT("atk")) + 1);
    TestNotEqual(TEXT("Balance changes invalidate tapes"),
        FBattle::RulesHash(Edited.Data, Edited.AI.SourceHash), Baseline.ConfigHash);
    return true;
}
#endif
