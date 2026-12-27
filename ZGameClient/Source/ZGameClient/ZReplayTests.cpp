#include "ZMatchLink.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "ZBattleFixedTest.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRevivalSync, "ZGame.Landscape.Frames.Revival",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRevivalSync::RunTest(const FString&)
{
    uint32 Expected = 0;
    for (int32 Mode : {0, 1, 2})
    {
        FBattle G;
        if (!G.Load(Mode != 0)) return false;
        G.Start(G.MapFor(false), 723);
        G.Tick = 0;
        G.RedAuto = G.Auto = false;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles) T.Terrain = 0;
        for (int32 Side : {0, 1})
        {
            G.Programs[Side].Add(1001);
            G.Programs[Side].Add(2010);
            G.Tiles[G.Castle[Side]].Cooldown = 30;
        }
        for (int32 Id : {2005, 1001, 2010})
        {
            const int32 I = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            if (I < 0) return false;
            auto& C = G.Cards[I];
            C.Stars = 4;
            C.Advanced = false;
            if (Mode == 2 && Id == 2010) C.ImpactMs = 80;
            if (!G.GMSpawn(Id == 2005 ? 0 : 1, Cell, I, Id == 2005).IsEmpty()) return false;
        }
        G.Army[0].HP = 1;
        G.Army[0].CastingUntil = 100;
        G.Army[1].Cooldown = G.Army[2].Cooldown = 0;
        G.Step();
        if (!TestTrue(TEXT("The second strike can curse the revived Count"),
            G.Army.Num() == 3 && G.Impacts.Num() == 2 && G.Army[0].ReviveReady > 0 &&
            G.Army[0].NoHealUntil == 121)) return false;
        if (!Mode) Expected = G.StateHash();
        TestEqual(TEXT("Missing or coincident animation contacts preserve the same combat outcome"), G.StateHash(), Expected);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZReplayArchiveTest, "ZGame.Landscape.Frames.Archive",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZReplayArchiveTest::RunTest(const FString&)
{
    const FString Folder = FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString();
    ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Folder, false, true); };
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    FMatchSession Recorder, Player;
    for (bool Hand : {false, true})
    {
        Live.Start(Live.MapFor(false), 725, Hand);
        Recorder.Begin(Live, 725);
        if (!Recorder.Submit(Live, 0, {EMatchOp::Auto, 1})) return false;
        while (Live.Winner == -2 && Recorder.Step(Live)) {}
        if (!TestTrue(TEXT("Save each completed game"), Recorder.Tape.SaveHistory(Folder))) return false;
    }
    const auto Rows = FMatchTape::History(Folder);
    if (!TestTrue(TEXT("History retains both modes with the latest first"), Rows.Num() == 2 &&
        Rows[0].Supported && Rows[0].HandMode && !Rows[1].HandMode &&
        Rows[0].Frames == Recorder.Tape.Hashes.Num() && Rows[0].Winner == Live.Winner)) return false;

    // Simulate a new balance export. Playback must load the embedded tables, not just bypass validation.
    auto Changed = MakeShared<FBattleSources>(*View.Sources);
    const FString Interval = FString::FromInt(View.HandConfig.SpecialInterval * BattleTime::Ms);
    const FString NewValue = FString::FromInt((View.HandConfig.SpecialInterval + BattleTime::Hz) * BattleTime::Ms);
    const int32 Key = Changed->Hand.Find(TEXT("\"specialIntervalMs\""));
    const int32 Position = Changed->Hand.Find(Interval, ESearchCase::CaseSensitive, ESearchDir::FromStart, Key);
    if (Key < 0 || Position < 0) return false;
    Changed->Hand = Changed->Hand.Left(Position) + NewValue + Changed->Hand.Mid(Position + Interval.Len());
    FBattle Updated;
    if (!Updated.LoadSources(Changed, false)) return false;
    const uint32 Current = Updated.MatchHash(true);
    TestNotEqual(TEXT("Changed rules have a distinct fingerprint"), Current, Live.MatchHash(true));
    FMatchTape Stored;
    if (!Stored.Load(Rows[0].Path, Updated)) return false;
    auto Wrong = Stored.Setup;
    Wrong.CastleRaces[0] = ECastleRace::Human;
    Wrong.TowerSets[0] = {{1, 2, 5}};
    TestFalse(TEXT("Human castles cannot equip the bone tower on replay"), Wrong.Apply(View));
    if (!Player.Replay(Updated, MoveTemp(Stored))) return false;
    TestEqual(TEXT("Restored the original hand configuration"), Updated.MatchHash(true), Live.MatchHash(true));
    TestEqual(TEXT("Archived interval takes precedence over the installed interval"),
        Updated.HandConfig.SpecialInterval, Live.HandConfig.SpecialInterval);
    const int32 Last = Player.LastTick();
    for (int32 Aim : {Last, Last - 1, Last / 2, 3, -BattleTime::Countdown, Last / 3, Last + 200})
    {
        if (!Player.Seek(Updated, Aim)) return false;
        while (Player.Seeking()) Player.Advance(Updated, 0., 0.);
        const int32 Tick = FMath::Clamp(Aim, -BattleTime::Countdown, Last);
        if (!TestTrue(TEXT("Paused seek reaches the target"), Player.Error.IsEmpty() && Updated.Tick == Tick)) return false;
        if (Tick > -BattleTime::Countdown)
            TestEqual(TEXT("Restored state matches the recorded tick"), Updated.StateHash(),
                      Recorder.Tape.Hashes[Tick - BattleTime::FirstFrame]);
    }
    auto Broken = Recorder.Tape;
    Broken.Hashes[30] ^= 1;
    if (!Player.Replay(Updated, MoveTemp(Broken)) || !Player.Seek(Updated, Last)) return false;
    while (Player.Seeking()) Player.Advance(Updated, 0., 0.);
    TestTrue(TEXT("A seek checks skipped frames"), !Player.Error.IsEmpty() && Updated.Tick == BattleTime::FirstFrame + 30);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZInfantryReplayTest, "ZGame.Landscape.Frames.InfantryStrike",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZInfantryReplayTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1006; });
    const int32 Ghost = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2003; });
    if (Rider < 0 || Ghost < 0) return false;
    // Ghosts were flying assassins in all three versions. Compare power before physical immunity.
    for (bool Hand : {false, true})
    {
        G.Start(G.MapFor(false), 312, Hand);
        FMatchSetup Setup;
        Setup.Capture(G, 312);
        const auto Current = Setup;
        FSoldier U{0, Rider, 0, INDEX_NONE, 100}, T{1, Ghost, 0, INDEX_NONE, 100};
        U.HandStars = 4;
        for (auto Rules : {EReplayRules::Hand98Building55, EReplayRules::Hand99Building56, EReplayRules::Hand102, EReplayRules::Hand103,
                           EReplayRules::Hand122Building61, EReplayRules::Hand123Building62, EReplayRules::Hand124Building63, EReplayRules::Current})
        {
            Setup = Current;
            Setup.ReplayRules = Rules;
            if (FBattle::DeckLimits(Rules).Size == PreviousDeckLimits.Size)
            {
                Setup.Deck[0].Append({2005, 2007});
                Setup.Deck[1].Append({1005, 1007});
            }
            if (!Setup.Apply(G)) return false;
            const FFixed Mul = Rules != EReplayRules::Hand98Building55 && Rules != EReplayRules::Hand99Building56
                ? 1 : G.Cards[Rider].Cavalry.InfantryStrikeMul;
            TestFixedEqual(*this, TEXT("Only historical replays apply 1054 to flying assassins"),
                G.EffectiveAttack(U, FBattle::FAuras{}, false, &T), G.Cards[Rider].AttackPower(4) * Mul);
        }
    }
    // Optional recorded battle from an earlier build, checked against every archived frame.
    FString Path;
    if (FParse::Value(FCommandLine::Get(), TEXT("ZReplayFixture="), Path))
    {
        FMatchTape Tape;
        FMatchSession Player;
        if (!Tape.Load(Path, G) || !Player.Replay(G, MoveTemp(Tape))) return false;
        while (G.Winner == -2 && Player.Step(G)) {}
        return TestTrue(TEXT("Recorded battle verified through its last frame"),
                        Player.Error.IsEmpty() && G.Tick == Player.LastTick() && G.Winner != -2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFrameReceipts, "ZGame.Landscape.Frames.Receipts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFrameReceipts::RunTest(const FString&)
{
    FBattle Blue, Red;
    if (!Blue.Load(false) || !Red.Load(false)) return false;
    FMatchSession Host, Guest;
    FMatchLink A, B;
    if (!A.Listen(0, 102, 170, false, true) || !B.Join(TEXT("127.0.0.1"), A.Port())) return false;
    int32 Yes = 0, No = 0;
    B.OnReceipt = [&](int32 Sequence, int32 Frame, const FString& Reason)
    {
        TestEqual(TEXT("Receipts retain input sequence"), Sequence, Yes + No + 1);
        if (!Reason.IsEmpty()) ++No;
        else
        {
            ++Yes;
            TestEqual(TEXT("The host assigns the same frame to the burst"), Frame, BattleTime::FirstFrame);
        }
    };
    auto Drain = [&](auto Ready)
    {
        for (int32 I = 0; I < 500 && !Ready(); ++I)
        {
            if (!A.Pump(Blue, Host, 0) || !B.Pump(Red, Guest, 0)) return false;
            FPlatformProcess::Sleep(.001f);
        }
        return Ready();
    };
    if (!Drain([&] { return A.Ready() && B.Ready(); })) return false;
    for (int32 I = 0; I <= FMatchSession::CommandsPerSide; ++I)
        if (!B.Input(Red, Guest, {EMatchOp::Auto, int32(I == FMatchSession::CommandsPerSide)})) return false;
    if (!Drain([&] { return Yes + No == 17; })) return false;
    TestTrue(TEXT("Exactly one rejection and sixteen recorded intents"), No == 1 && Host.Tape.Inputs.Num() == 16);
    Blue.Tiles[Blue.Castle[1]].HP = Red.Tiles[Red.Castle[1]].HP = 0;
    for (int32 I = 0; I < 100 && Blue.Winner == -2; ++I)
        if (!A.Pump(Blue, Host, .1) || !B.Pump(Red, Guest, 0)) return false;
    TestFalse(TEXT("Writing the last frame alone cannot settle the game"), A.Settled());
    TestTrue(TEXT("Both participants confirm the same last frame"),
        Drain([&] { return A.Settled() && B.Settled(); }) && A.AcknowledgedTick() == Blue.Tick &&
        B.AcknowledgedTick() == Blue.Tick && Blue.StateHash() == Red.StateHash());
    return true;
}
#endif
