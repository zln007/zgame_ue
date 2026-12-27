#include "ZMatch.h"
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandEconomyTest, "ZGame.Landscape.Hand.Economy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandEconomyTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    auto& R = G.HandConfig;
    TestTrue(TEXT("Exported hand prices"), R.Cost[0] == 25 && R.Cost[1] == 35 && R.Cost[2] == 55 &&
        R.Cost[3] == 80 && R.MineCost(0) == 60 && R.MineCost(1) == 80 && R.MineCost(2) == 100 &&
        R.MineCost(6) == 100 && R.MineUpgradeCost == 100 && R.RecruitCost == 120 &&
        R.RecruitUnlock == 60 * BattleTime::Hz && R.RecruitCooldown == 10 * BattleTime::Hz);
    G.CastleRaces[1] = ECastleRace::Undead;
    G.Start(Map, 715, true);
    G.RedAuto = false;
    G.Tick = 0;
    auto& H = G.Hands[0];
    const auto& Ring = G.Tiles[G.Castle[0]].Adjacent;
    R.MineQuota.Limit = 4; // Exercise all configurable price tiers, including above the default cap.
    for (int32 I = 0; I < 3; ++I) H.AddMine(0);
    const int32 First = H.MineCards[0].Token;
    if (!TestTrue(TEXT("Held cards do not inflate the discounted first price"), G.HandCost(0, First) == 48 &&
        G.PlayCard(0, First, Ring[0]).IsEmpty() && G.Gold[0] == 52)) return false;
    G.Gold[0] = 99;
    TestTrue(TEXT("Mine upgrade requires the full price"), !G.Upgrade(0, Ring[0]).IsEmpty() && G.Gold[0] == 99);
    G.Gold[0] = 100;
    TestTrue(TEXT("An upgraded mine still counts once"), G.Upgrade(0, Ring[0]).IsEmpty() && !G.Gold[0] &&
        G.Tiles[Ring[0]].Income == 5 && G.HandCost(0, First + 1) == 64 &&
        G.HandCost(1, G.Hands[1].MineCards[0].Token) == 60);
    G.Gold[0] = 144;
    TestTrue(TEXT("Consecutive placements reprice and then plateau"), G.PlayCard(0, First + 1, Ring[1]).IsEmpty() &&
        G.Gold[0] == 80 && G.PlayCard(0, First + 2, Ring[2]).IsEmpty() && !G.Gold[0] &&
        G.HandCost(0, First + 3) == 80);
    G.Tiles[Ring[0]].HP = G.Tiles[Ring[1]].HP = 0;
    TestEqual(TEXT("Destroyed mines release their price tiers immediately"), G.HandCost(0, First + 3), 64);

    G.Start(Map, 716, true);
    G.RedAuto = false;
    G.Gold[0] = R.RecruitCost;
    G.Tick = R.RecruitUnlock - 1;
    const uint32 Before = G.StateHash();
    TestTrue(TEXT("Locked requests have no effect"), !G.Recruit(0).IsEmpty() && Before == G.StateHash());
    G.Tick++;
    G.Gold[0]--;
    const uint32 Poor = G.StateHash();
    TestTrue(TEXT("Rejected requests cannot reroll"), !G.Recruit(0).IsEmpty() && G.StateHash() == Poor);
    G.Gold[0]++;
    H.Elapsed = 19;
    const int32 Token = H.NextToken;
    if (!TestTrue(TEXT("Exact price buys only a troop and preserves the timer"), G.Recruit(0).IsEmpty() &&
        !G.Gold[0] && H.Elapsed == 19 && H.Find(Token) && H.Find(Token)->IsTroop() &&
        G.Deck[0].Contains(H.Find(Token)->Card) && G.HandCost(0, Token) > 0 &&
        H.RecruitReady == G.Tick + R.RecruitCooldown && !G.Hands[1].RecruitReady)) return false;
    const uint32 Paid = G.StateHash();
    ++H.RecruitReady;
    TestNotEqual(TEXT("Cooldown participates in frame checks"), Paid, G.StateHash());
    --H.RecruitReady;
    G.Gold[0] = R.RecruitCost * 2;
    G.Tick = H.RecruitReady - 1;
    const uint32 Cooling = G.StateHash();
    TestTrue(TEXT("No early repeat"), !G.Recruit(0).IsEmpty() && Cooling == G.StateHash());
    ++G.Tick;
    R.TroopCapacity = H.Count() + 1;
    TestTrue(TEXT("Last slot resets progress"), G.Recruit(0).IsEmpty() && H.Count() == R.TroopCapacity && !H.Elapsed);
    G.Tick = H.RecruitReady;
    const uint32 Full = G.StateHash();
    TestTrue(TEXT("Full hand spends nothing"), !G.Recruit(0).IsEmpty() && G.StateHash() == Full);
    G.Start(Map, 716, false);
    G.Tick = R.RecruitUnlock;
    const FMatchInput Buy{EMatchOp::Recruit};
    TestTrue(TEXT("Legacy construction price and command rules are independent"), !H.RecruitReady &&
        !G.Recruit(0).IsEmpty() && !Buy.AllowedInMode(false) &&
        G.MineUpgradePrice() == G.Mines[1]->GetIntegerField(TEXT("price")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCastleTowersTest, "ZGame.Landscape.Hand.CastleTowers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCastleTowersTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    constexpr auto Human = ECastleRace::Human, Undead = ECastleRace::Undead;
    const FTowerLoadout Both{{5, 2, 4}};
    TestTrue(TEXT("Historic tower lists remain readable"), G.ValidTowers(Both));
    TestFalse(TEXT("A mixed selection cannot be equipped by humans"), G.ValidTowers(Both, Human));
    TestFalse(TEXT("A mixed selection cannot be equipped by undead"), G.ValidTowers(Both, Undead));
    auto A = Both, B = Both;
    TestTrue(TEXT("Remove only bone and preserve the other slots"), G.RemoveForeignTowers(A, Human) == 1 &&
        !A.Kinds[0] && A.Kinds[1] == 2 && A.Kinds[2] == 4 && G.ValidTowers(A, Human));
    TestTrue(TEXT("Remove only sentinel"), G.RemoveForeignTowers(B, Undead) == 1 &&
        B.Kinds[0] == 5 && B.Kinds[1] == 2 && !B.Kinds[2] && G.ValidTowers(B, Undead));
    TestTrue(TEXT("Switching back does not fill empty slots"), G.RemoveForeignTowers(B, Human) == 1 &&
        G.RemoveForeignTowers(B, Undead) == 0 && B.Count() == 1 && B.Kinds[1] == 2);
    TestTrue(TEXT("Default towers work for both castles"), G.ValidTowers({}, Human) && G.ValidTowers({}, Undead));
    TestFalse(TEXT("Unknown towers never qualify"), G.TowerAllowed(255, Human));
    TestFalse(TEXT("Duplicate towers rejected"), G.ValidTowers({{4,4,0}}, Human));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCastleTraitsTest, "ZGame.Landscape.Hand.Castles",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCastleTraitsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false), Period = 25 * BattleTime::Hz;
    const int32 Skeleton = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2001; });
    if (!G.IsPlayerCard(Skeleton)) return false;
    G.CastleRaces[0] = ECastleRace::Undead;
    G.Start(Map, 412, true);
    G.Tick = 0;
    G.RedAuto = false;
    const int32 Mage = HandRules::TowerToken(3);
    TestEqual(TEXT("Fractional workshop prices round up"), CastleTraits::BuildPrice(ECastleRace::Human, 101), 81);
    TestTrue(TEXT("Only human towers cost 80 percent"), G.HandCost(0, Mage) == 125 &&
        G.HandCost(1, Mage) == 100 && G.HandCost(1, HandRules::TowerToken(1)) == 80);
    const int32 At = G.Tiles[G.Castle[1]].Adjacent[0];
    G.Hands[1].TowerCredits[2] = 1;
    G.Gold[1] = 100;
    TestTrue(TEXT("Exact human price builds and resale counts only actual gold"),
        G.PlayCard(1, Mage, At).IsEmpty() && !G.Gold[1] && G.TowerRefund(1, At) == 70);
    G.Gold[1] = 65;
    G.Tick += G.HandConfig.TowerBuildTicks;
    TestTrue(TEXT("The upgrade is not discounted"), G.Upgrade(1, At).IsEmpty() &&
        !G.Gold[1] && G.TowerRefund(1, At) == 115);
    G.Start(Map, 412, true, EReplayRules::Hand113);
    TestTrue(TEXT("Rule 113 keeps the former workshop prices and modern targeting"),
        G.HandCost(1, Mage) == 113 && G.MineBuildPrice(1, 0) == 54 && !G.LegacyRuleTargets());

    // No skeleton in the draw pool, no special kit and no free hand slots required.
    if (G.Deck[0].Contains(Skeleton))
    {
        const int32 Slot = G.Deck[0].Find(Skeleton);
        for (int32 I = 0; I < G.PlayerCardCount; ++I)
        {
            if (I == Skeleton || G.Deck[0].Contains(I)) continue;
            G.Deck[0][Slot] = I;
            if (G.ValidDeck(G.Deck[0])) break;
        }
        if (!G.ValidDeck(G.Deck[0]) || G.Deck[0].Contains(Skeleton)) return false;
    }
    G.HandConfig.SpecialCount = 0;
    auto& Card = G.Cards[Skeleton];
    auto& H = G.Hands[0];
    for (bool Advanced : {false, true})
    {
        Card.Stars = Advanced ? 4 : 2;
        Card.Advanced = Advanced;
        // Exercise distinct timings even if the two exported forms currently match.
        if (Advanced) Card.AdvancedSpec.CampDuration = 2 * Card.AdvancedSpec.SpawnTicks();
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        const auto& Spec = Card.Spec(Form);
        G.Start(Map, 412, true);
        G.RedAuto = false;
        while (G.Tick < Period - 1) G.Step();
        const int32 Cell = G.CastleCampCell(0);
        if (!TestTrue(TEXT("No camp before 25 full battle seconds"), Cell >= 0 && G.Army.IsEmpty() &&
            !G.Tiles.ContainsByPredicate([](const FTile& T) { return T.CastleCamp(); }))) return false;
        while (H.FreeSlot(G.HandConfig) >= 0) G.DrawTroop(0);
        const int32 Token = H.NextToken, Seed = H.Random.GetCurrentSeed();
        G.Gold[0] = 0;
        G.Step();
        const auto& T = G.Tiles[Cell];
        TestTrue(TEXT("Free nearby camp snapshots the owner's unlocked tier at the boundary"),
            T.CastleCamp() && T.TemporaryCamp() && !G.CampBuilding(T) && T.BuiltTick == Period && G.Distance(Cell, G.Castle[0]) == 1 &&
            T.Card == Skeleton && T.CampForm() == Form && T.CampStars == Card.Stars && T.HP == Card.BuildingHP &&
            G.CampEnd(T, Spec) == Period + Spec.CampDuration && G.Army.IsEmpty() &&
            H.Count() == G.HandConfig.TroopCapacity && Token == H.NextToken && Seed == H.Random.GetCurrentSeed() &&
            G.Gold[0] == G.Tiles[G.Castle[0]].Income && !G.CanMoveSite(0, Cell, INDEX_NONE) && !G.Upgrade(0, Cell).IsEmpty());
        for (int32 Age = 1; Age <= Spec.CampDuration; ++Age)
        {
            G.Step();
            if (T.CastleCamp() != (Age < Spec.CampDuration) || G.Army.Num() != Age / Spec.SpawnTicks())
            {
                AddError(FString::Printf(TEXT("Castle wave or expiry mismatch at camp age %d"), Age));
                return false;
            }
        }
        TestTrue(TEXT("Expiry leaves the land and soldiers intact"), T.CampExpired && T.Side == 0 && !T.Ruin);
        for (const auto& U : G.Army)
            TestTrue(TEXT("Spawned skeleton keeps its stars and form"), U.Card == Skeleton &&
                U.HandStars == Card.Stars && U.Form == Form && U.Home == INDEX_NONE);
        while (G.Tick < 2 * Period && G.Winner == -2) G.Step();
        TestTrue(TEXT("The next camp is tied to battle time, not expiry"),
            G.Tiles.ContainsByPredicate([&](const FTile& Site) { return Site.CastleCamp() && Site.BuiltTick == G.Tick; }));
    }

    G.Start(Map, 412, true);
    G.RedAuto = false;
    const int32 Home = G.Castle[0];
    for (int32 I : G.Tiles[Home].Adjacent) G.Tiles[I].Side = 1;
    const int32 Second = G.CastleCampCell(0);
    if (!TestTrue(TEXT("Lost inner ring falls back to ring two"), Second >= 0 && G.Distance(Home, Second) == 2)) return false;
    for (int32 Side : {0, 1, NeutralSide})
    {
        G.Tiles[Second].Count[Side] = 1;
        TestNotEqual(TEXT("Reservations are respected"), G.CastleCampCell(0), Second);
        G.Tiles[Second].Count[Side] = 0;
    }
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        if (G.Distance(Home, I) == 2) G.Tiles[I].Side = 1;
    G.Tick = Period - 1;
    G.Step();
    TestTrue(TEXT("Never takes enemy land or goes further"), G.CastleCampCell(0) < 0 && H.NextCastleCamp == Period + BattleTime::Hz);
    G.Tiles[Second].Side = 0;
    for (int32 I = 0; I < BattleTime::Hz; ++I) G.Step();
    TestTrue(TEXT("Retry preserves cadence"), G.Tiles[Second].CastleCamp() && H.NextCastleCamp == 2 * Period);
    for (const auto Effect : {ESpecialEffect::Mobilize, ESpecialEffect::RefreshBuildings})
    {
        const int32 Rule = G.HandConfig.Specials.IndexOfByPredicate([&](const FSpecialCard& C) { return C.Effect == Effect; });
        if (Rule < 0) return false;
        G.SpecialPool.Add(Rule);
        H.Slots[0] = {H.NextToken++, INDEX_NONE, 0, G.Tick, false, Rule};
        TestTrue(TEXT("Castle camps are excluded from card-only reinforcements and refreshes"),
            G.UseSpecial(0, H.Slots[0].Token) == TEXT("特殊牌已丢弃") && H.Slots[0].Token < 0 && G.Army.IsEmpty() &&
            G.Tiles[Second].CampRefreshedUntil == INDEX_NONE);
    }
    G.Tiles[Second].HP = 0;
    G.Step();
    TestTrue(TEXT("Early loss stops the camp without advancing the clock"),
        !G.Tiles[Second].TemporaryCamp() && H.NextCastleCamp == 2 * Period);
    G.Tick = 2 * Period - 1;
    for (int32 I = 0; I <= 3 * BattleTime::Hz; ++I) G.Step();
    TestTrue(TEXT("Three missed retries skip only this cycle"), H.NextCastleCamp == 3 * Period &&
        !G.Tiles.ContainsByPredicate([](const FTile& T) { return T.CastleCamp(); }));
    G.Start(Map, 412, false);
    G.Tick = Period - 1;
    G.Step();
    TestFalse(TEXT("Construction mode unaffected"), G.Tiles.ContainsByPredicate([](const FTile& T) { return T.CastleCamp(); }));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCastleReplayTest, "ZGame.Landscape.Hand.CastleReplay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCastleReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    FMatchSession Record, Playback;
    Live.CastleRaces[0] = ECastleRace::Undead;
    Live.Start(Live.MapFor(false), 725, true);
    Live.Auto = true;
    Record.Begin(Live, 725);
    auto Invalid = Record.Tape.Setup;
    Invalid.CastleRaces[0] = ECastleRace(0);
    TestFalse(TEXT("Reject unknown castles"), Invalid.Apply(View));
    while (Live.Winner == -2 && Record.Step(Live)) {}
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Castle-"), TEXT(".zrp"));
    FMatchTape Tape;
    const bool Loaded = Record.Tape.Save(Path) && Tape.Load(Path, View);
    IFileManager::Get().Delete(*Path);
    if (!Loaded || !Playback.Replay(View, MoveTemp(Tape))) return false;
    while (View.Winner == -2 && Playback.Step(View)) {}
    return TestTrue(TEXT("Castle choices and all frames survive replay"), Playback.Error.IsEmpty() &&
        View.CastleRaces[0] == ECastleRace::Undead && View.CastleRaces[1] == ECastleRace::Human &&
        View.StateHash() == Live.StateHash());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRankRoundsTest, "ZGame.Landscape.Hand.RankRounds",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRankRoundsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    auto& Rules = G.HandConfig;
    Rules.Rarity[3] = 5;
    Rules.Rarity[2] = 10;
    Rules.Rarity[1] = 20;
    G.Deck[0] = {0, 2, 3, 4};
    G.Deck[1] = {0, 2, 3, 4, 6};
    G.Start(G.MapFor(false), 312, true);
    for (int32 Side : {0, 1})
    {
        const auto Odds = G.HandOdds(Side);
        const float ReachEpic = Side ? .95f : 1.f;
        TestTrue(TEXT("Missing legendary skips only its round"), Odds.Rates[3] == Side * 5 &&
            Odds.Rates[2] == 10 && Odds.Rates[1] == 20 && Odds.Rates[0] == 100 &&
            FMath::IsNearlyEqual(Odds.Percent(2), ReachEpic * 10) &&
            FMath::IsNearlyEqual(Odds.Percent(1), ReachEpic * 18) &&
            FMath::IsNearlyEqual(Odds.Percent(0), ReachEpic * 72));
        auto& Hand = G.Hands[Side];
        FRandomStream Expected = Hand.Random;
        int32 Hits[4] = {};
        for (int32 Draw = 0; Draw < 20000; ++Draw)
        {
            // The two rare troops share one check. A success must not consume lower rolls.
            const int32 Unit = Side && BattleRandom::Index(Expected, 100) < 5 ? 6 :
                               BattleRandom::Index(Expected, 100) < 10 ? 4 :
                               BattleRandom::Index(Expected, 100) < 20 ? 2 : 0;
            const int32 Card = Unit + BattleRandom::Index(Expected, Unit == 2 ? 2 : 1);
            const int32 Level = Rules.DrawLevel(G.Cards[Card].DrawTier(Side),
                                                BattleRandom::Range(Expected, 1, HandRules::Scale));
            Hand.Slots[0] = {};
            G.DrawTroop(Side);
            if (Hand.Slots[0].Card != Card || Hand.Slots[0].Level != Level ||
                Hand.Random.GetCurrentSeed() != Expected.GetCurrentSeed())
            {
                AddError(TEXT("Wrong rank, unit, star level or random stream after draw"));
                return false;
            }
            ++Hits[G.Cards[Card].Rank - 1];
        }
        for (int32 I = 0; I < 4; ++I)
            TestTrue(TEXT("Displayed percentages match observed draws"), FMath::Abs(Hits[I] / 200.f - Odds.Percent(I)) < 1.f);
    }
    Rules.Rarity[LegendaryRank - 1] = Rules.Rarity[EpicRank - 1] = 100;
    for (int32 Side : {0, 1})
    {
        auto& Hand = G.Hands[Side];
        Hand = {};
        for (int32 I = 0; I < Rules.TroopCapacity; ++I)
        {
            G.DrawTroop(Side);
            TestEqual(TEXT("Deck limits do not cap repeated epic or legendary draws"), Hand.Slots[I].Card, Side ? 6 : 4);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandTest, "ZGame.Landscape.Hand.Rules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    G.HandConfig.SpecialCount = 0; // Isolate the troop distribution and merge matrix.
    G.Start(Map, 715, true);
    G.RedAuto = false;
    auto& H = G.Hands[0];
    TestTrue(TEXT("Both openings include three troops plus one guaranteed mine"),
        H.Count() == 3 && G.Hands[1].Count() == 3 && H.Mines() == 1 && G.Hands[1].Mines() == 1);
    for (const auto& C : H.Slots)
        TestTrue(TEXT("No arrival effect on opening cards"), C.ArrivalTick < 0);
    for (const auto& T : G.Tiles) TestEqual(TEXT("No building markers"), T.Marker, INDEX_NONE);
    const int32 Cell = G.Castle[0], At = G.Tiles[Cell].Adjacent[0];
    TestTrue(TEXT("Countdown blocks hand"), !G.MergeCards(0, 1, 2).IsEmpty() && !G.PlayCard(0, 1, At).IsEmpty());
    while (G.Tick < 0) G.Step();
    TestEqual(TEXT("No countdown draw progress"), H.Elapsed, 0);
    TestTrue(TEXT("Horn only"), G.Cast(0).IsEmpty() && G.Haste > 0 && !G.Cast(1).IsEmpty() && !G.Cast(2).IsEmpty());
    TestEqual(TEXT("Passive income"), G.Tiles[Cell].Income, 6);
    TestEqual(TEXT("Default reinforcement uses the configured interval"), G.DrawInterval(0), G.HandConfig.Interval);
    const int32 Capacity = G.HandConfig.TroopCapacity;
    const int32 FillTick = G.DrawInterval(0) * (Capacity - G.HandConfig.Opening);
    while (G.Tick < FillTick - 1) G.Step();
    TestEqual(TEXT("No early draw"), H.Count(), Capacity - 1);
    G.Step();
    TestEqual(TEXT("Full after the final draw"), H.Count(), Capacity);
    const auto& Last = H.Slots[Capacity - 1];
    TestTrue(TEXT("Last refill plays even when the hand becomes full"),
             Last.ArrivalTick == G.Tick && !Last.FromMerge && H.Find(Last.Token) == &Last);
    const int32 Seed = H.Random.GetCurrentSeed();
    // Stay full through the first speedup, then free a slot at the new rate.
    while (G.Tick < G.HandConfig.FirstSpeedup) G.Step();
    TestTrue(TEXT("No banking or RNG on full hand"), H.Elapsed == 0 && H.Random.GetCurrentSeed() == Seed);
    for (const auto& C : H.Slots)
        TestTrue(TEXT("Draw only from the active deck"), C.Token < 0 || (C.Level >= 0 && C.Level <= 5 && G.Deck[0].Contains(C.Card)));
    const int32 Id = G.Deck[0][0];
    const auto& Card = G.Cards[Id];
    const int32 Saved = Card.Stars;
    H.Slots[0].Card = Id;
    H.Slots[1].Card = G.Deck[0][1];
    TestTrue(TEXT("Cannot merge another type"), !G.MergeCards(0, 1, 2).IsEmpty() && H.Count() == Capacity);
    TestTrue(TEXT("Rejected merge leaves the target unchanged"), H.Slots[1].ArrivalTick < 0);
    const int32 Rate = G.HandConfig.OverflowGoldPerStar;
    for (int32 A = 0; A <= 4; ++A)
        for (int32 B = 0; B <= 4; ++B)
        {
            H.Slots[0] = {1, Id, A};
            H.Slots[1] = {2, Id, B};
            const int32 Sum = G.HandConfig.MergeSum(A, B);
            const int32 Before = G.Gold[0];
            const int32 Refund = FMath::Max(0, Sum - G.HandConfig.MergeThreshold) * Rate;
            TestTrue(TEXT("Sum stars, refund only excess stars, consume exactly one slot"),
                G.MergeCards(0, 1, 2).IsEmpty() && H.Count() == Capacity - 1 && H.Slots[0].Token == INDEX_NONE &&
                H.Slots[1].Level == (Sum >= G.HandConfig.MergeThreshold ? HandRules::Breakthrough : Sum) &&
                H.Slots[1].RefundGold == Refund && G.Gold[0] == Before + Refund);
            TestTrue(TEXT("Only the result plays the merge effect"), H.Slots[0].ArrivalTick < 0 &&
                     H.Slots[1].FromMerge && H.Slots[1].ArrivalTick == G.Tick);
        }
    const int32 Promoted = H.Slots[1].Token;
    const int32 Gold = G.Gold[0];
    TestTrue(TEXT("Stale inputs cannot repeat a refund"),
        !G.MergeCards(0, 1, 2).IsEmpty() && !G.PlayCard(0, 2, At).IsEmpty() && G.Gold[0] == Gold);
    for (int32 I = 1; I < G.DrawInterval(0); ++I) G.Step();
    TestEqual(TEXT("Wait a full interval"), H.Count(), Capacity - 1);
    G.Step();
    TestEqual(TEXT("Refilled free slot"), H.Count(), Capacity);
    H.Slots[0].Card = Id;
    H.Slots[0].Level = 0;
    const int32 Basic = H.Slots[0].Token;
    TestFalse(TEXT("No further merge"), G.MergeCards(0, Basic, Promoted).IsEmpty());
    G.Gold[0] = 0;
    TestFalse(TEXT("Too expensive"), G.PlayCard(0, Basic, At).IsEmpty());
    G.Gold[0] = 500;
    TestTrue(TEXT("Cannot deploy on buildings or enemy side"), !G.PlayCard(0, Basic, Cell).IsEmpty() &&
             !G.PlayCard(0, Basic, G.Tiles[G.Castle[1]].Adjacent[0]).IsEmpty() && H.Count() == Capacity && G.Gold[0] == 500);
    if (!G.PlayCard(0, Basic, At).IsEmpty() || !G.PlayCard(0, Promoted, At).IsEmpty()) return false;
    TestTrue(TEXT("Independent unit progression"), G.Army[0].Stars(Card) == 0 && G.Army[1].Stars(Card) == 4 &&
        G.Army[0].Form == EUnitForm::Base && G.Army[1].Form == EUnitForm::Advanced && Saved == Card.Stars &&
        G.Army[0].HP == G.MaxHP(G.Army[0]) && G.Army[1].HP == G.MaxHP(G.Army[1]));
    for (int32 I = 2; I < 5; ++I) G.PlayCard(0, H.Slots[I].Token, At);
    TestTrue(TEXT("No sixth unit"), G.Army.Num() == 5 && !G.PlayCard(0, H.Slots[5].Token, At).IsEmpty());
    TestFalse(TEXT("No debug flags"), G.GMUsed);
    for (int32 Tier = 1; Tier <= HandRules::Breakthrough; ++Tier)
    {
        int32 Counts[6] = {};
        for (int32 P = 1; P <= HandRules::Scale; ++P)
            ++Counts[G.HandConfig.DrawLevel(Tier, P)];
        for (int32 I = 0; I < 6; ++I)
            TestEqual(TEXT("Exact percentile boundary"), Counts[I], G.HandConfig.StarOdds[Tier - 1][I]);
    }
    constexpr int32 Base[] = {3200, 3000, 2000, 1000, 500, 300};
    for (int32 I = 0; I < 6; ++I)
        TestEqual(TEXT("Base star rates"), G.HandConfig.StarOdds[0][I], Base[I]);

    // Compare identical deals across profiles. All opening troops are rolled before tick zero.
    for (auto& C : G.Cards)
    {
        C.Stars = 1;
        C.Advanced = false;
    }
    int32 Seen = 0, Improved = 0;
    for (int32 SeedValue = 0; SeedValue < 128; ++SeedValue)
    {
        G.Start(Map, SeedValue, true);
        const auto Opening = H;
        const int32 Chosen = H.Slots[0].Card;
        G.Cards[Chosen].Stars = 4;
        G.Cards[Chosen].Advanced = true;
        G.Start(Map, SeedValue, true);
        for (int32 I = 0; I < G.HandConfig.Opening; ++I)
        {
            const auto& A = Opening.Slots[I];
            const auto& B = H.Slots[I];
            Seen |= 1 << A.Level;
            if (B.Level > A.Level) ++Improved;
            if (A.Card != B.Card || B.Level < A.Level || (A.Card != Chosen && B.Level != A.Level))
            {
                AddError(TEXT("Only the upgraded unit may benefit"));
                return false;
            }
        }
        G.Cards[Chosen].Stars = 1;
        G.Cards[Chosen].Advanced = false;
    }
    TestTrue(TEXT("Opening can hit all six results, including breakthrough at one star"), Seen == 63 && Improved > 0);
    G.Start(Map, 311, true);
    G.RedAuto = false;
    FBattle Later = G;
    G.Tick = 0;
    Later.Tick = 130 * BattleTime::Hz;
    for (int32 I = 0; I < 100; ++I)
    {
        H.Slots[0] = Later.Hands[0].Slots[0] = {};
        H.Elapsed = G.DrawInterval(0) - 1;
        Later.Hands[0].Elapsed = Later.DrawInterval(0) - 1;
        G.Step();
        Later.Step();
        TestTrue(TEXT("Draw odds ignore elapsed battle time"), H.Slots[0].Card == Later.Hands[0].Slots[0].Card &&
                 H.Slots[0].Level == Later.Hands[0].Slots[0].Level);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMergeRefundTest, "ZGame.Landscape.Hand.MergeRefund",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMergeRefundTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 715, true);
    G.Tick = 0;
    const FHandConfig DefaultConfig = G.HandConfig;
    G.HandConfig.MergeThreshold = 4;
    G.HandConfig.OverflowGoldPerStar = 7;
    auto& Hand = G.Hands[1];
    const int32 Id = G.Deck[1][0], OtherGold = G.Gold[0], Seed = Hand.Random.GetCurrentSeed();
    Hand.Slots[0] = {1, Id, 4};
    Hand.Slots[1] = {2, Id, 0};
    Hand.Slots[2] = {3, G.Deck[1][1], 4};
    G.Gold[1] = 0;
    TestTrue(TEXT("Invalid high-star pair earns nothing"), !G.MergeCards(1, 1, 3).IsEmpty() && G.Gold[1] == 0);
    TestTrue(TEXT("Zero adds one above a custom threshold and pays the merging side only"),
        G.MergeCards(1, 1, 2).IsEmpty() && Hand.Slots[1].Advanced() && Hand.Slots[1].RefundGold == 7 &&
        G.Gold[1] == 7 && G.Gold[0] == OtherGold && Hand.Random.GetCurrentSeed() == Seed);
    G.HandConfig.OverflowGoldPerStar = 0;
    Hand.Slots[0] = {Hand.NextToken++, Id, 4};
    Hand.Slots[2] = {Hand.NextToken++, Id, 4};
    TestTrue(TEXT("Zero rate disables refunds without blocking breakthrough"),
        G.MergeCards(1, Hand.Slots[0].Token, Hand.Slots[2].Token).IsEmpty() &&
        Hand.Slots[2].Advanced() && Hand.Slots[2].RefundGold == 0 && G.Gold[1] == 7);

    // Default threshold (5) and refund rate (5): merging with a 4-star card treats every companion star as overflow.
    G.HandConfig = DefaultConfig;
    G.Start(G.MapFor(false), 715, true);
    G.Tick = 0;
    auto& DefaultHand = G.Hands[0];
    const struct FCase { int32 A, B, Level, Refund; } Cases[] = {
        {1, 1, 2, 0},
        {2, 2, 4, 0},
        {3, 2, HandRules::Breakthrough, 0},
        {3, 3, HandRules::Breakthrough, 5},
        {4, 0, HandRules::Breakthrough, 0},
        {0, 4, HandRules::Breakthrough, 0},
        {4, 1, HandRules::Breakthrough, 5},
        {1, 4, HandRules::Breakthrough, 5},
        {4, 2, HandRules::Breakthrough, 10},
        {4, 3, HandRules::Breakthrough, 15},
        {4, 4, HandRules::Breakthrough, 20},
    };
    for (const auto& Case : Cases)
    {
        G.Gold[0] = 0;
        const int32 First = DefaultHand.NextToken++, Second = DefaultHand.NextToken++;
        DefaultHand.Slots[0] = {First, Id, Case.A};
        DefaultHand.Slots[1] = {Second, Id, Case.B};
        TestTrue(FString::Printf(TEXT("Default merge %d+%d gives level %d and %d gold"),
                                 Case.A, Case.B, Case.Level, Case.Refund),
            G.MergeCards(0, First, Second).IsEmpty() &&
            DefaultHand.Slots[1].Level == Case.Level &&
            DefaultHand.Slots[1].RefundGold == Case.Refund &&
            G.Gold[0] == Case.Refund);
    }

    // Legacy Hand128 replays preserve the pre-fix overflow sums.
    G.ReplayRules = EReplayRules::Hand128;
    const FCase LegacyCases[] = {
        {4, 1, HandRules::Breakthrough, 0},
        {4, 4, HandRules::Breakthrough, 15},
    };
    for (const auto& Case : LegacyCases)
    {
        G.Gold[0] = 0;
        const int32 First = DefaultHand.NextToken++, Second = DefaultHand.NextToken++;
        DefaultHand.Slots[0] = {First, Id, Case.A};
        DefaultHand.Slots[1] = {Second, Id, Case.B};
        TestTrue(FString::Printf(TEXT("Legacy Hand128 merge %d+%d gives level %d and %d gold"),
                                 Case.A, Case.B, Case.Level, Case.Refund),
            G.MergeCards(0, First, Second).IsEmpty() &&
            DefaultHand.Slots[1].Level == Case.Level &&
            DefaultHand.Slots[1].RefundGold == Case.Refund &&
            G.Gold[0] == Case.Refund);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMineHandTest, "ZGame.Landscape.Hand.Mines",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMineHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    auto& Rules = G.HandConfig;
    auto& H = G.Hands[0];
    const int32 Map = G.MapFor(false);
    const int32 Opening = Rules.Opening;
    TestEqual(TEXT("Ten troop slots independent of the mine stack"), Rules.TroopCapacity, 10);
    TestTrue(TEXT("Exported mine quota"), Rules.MineQuota.Opening == 1 &&
        Rules.MineQuota.Interval == 30 * BattleTime::Hz && Rules.MineQuota.Limit == 2);
    Rules.SpecialCount = 0;
    for (int32 Seed = 0; Seed < 32; ++Seed)
    {
        G.Start(Map, Seed, true);
        for (int32 Side : {0, 1})
        {
            const auto& Hand = G.Hands[Side];
            if (!TestTrue(TEXT("Each side gets starting troops and one separate mine before the clock starts"),
                Hand.Count() == Opening && Hand.FreeSlot(Rules) == Opening && Hand.Mines() == 1 && Hand.MineCards[0].ArrivalTick < 0))
                return false;
            for (int32 I = 0; I < Opening; ++I)
                TestTrue(TEXT("Every opening slot draws from that side's active deck"),
                    Hand.Slots[I].IsTroop() && G.Deck[Side].Contains(Hand.Slots[I].Card));
        }
    }
    G.RedAuto = false;
    const int32 Interval = Rules.MineQuota.Interval;
    while (G.Tick < Interval - 1) G.Step();
    const int32 Held = H.Count();
    TestTrue(TEXT("Only troops refill before the mine timer"), H.Mines() == 1 && Held > Opening);
    H.Elapsed = G.DrawInterval(0) - 1; // Exercise both timers on the mine boundary for any troop rate.
    FBattle Control = G;
    ++Control.HandConfig.MineQuota.Interval;
    G.Step();
    Control.Step();
    const auto& OtherHand = Control.Hands[0];
    TestTrue(TEXT("Mine and troop arrive together on the 30 second boundary"), H.Mines() == 2 &&
        H.Count() == Held + 1 && H.Slots[Held].ArrivalTick == G.Tick && H.MineCards.Last().ArrivalTick == G.Tick &&
        H.MineCards[0].Token != H.MineCards.Last().Token && G.TowerStatus(0, 1).Available == 2);
    TestTrue(TEXT("Mine refresh has no draw, timer or random cost"), OtherHand.Mines() == 1 &&
        OtherHand.Elapsed == H.Elapsed && OtherHand.Random.GetCurrentSeed() == H.Random.GetCurrentSeed() &&
        OtherHand.Slots[Held].Card == H.Slots[Held].Card && OtherHand.Slots[Held].Level == H.Slots[Held].Level);
    while (G.Tick < 2 * Interval) G.Step();
    TestTrue(TEXT("Held cards cap automatic and GM mine grants"), H.Mines() == 2 &&
        !G.GMAddHandCard({INDEX_NONE, FHandCard::MineId}).IsEmpty() && !G.GMUsed);
    G.Start(Map, 715, true);
    G.RedAuto = false;
    const int32 Cell = G.Castle[0], At = G.Tiles[Cell].Adjacent[0], Other = G.Tiles[Cell].Adjacent[1];
    const int32 Token = H.MineCards[0].Token, Before = G.Gold[0];
    TestFalse(TEXT("No countdown mining"), G.PlayCard(0, Token, At).IsEmpty());
    G.Tick = 0;
    H.Elapsed = 12;
    TestTrue(TEXT("No permanent mine, merging or special activation"), G.HandCost(0, 0) < 0 &&
        !G.CanDrop(0, 0, At) && !G.PlayCard(0, 0, At).IsEmpty() &&
        !G.MergeCards(0, Token, 2).IsEmpty() && !G.UseSpecial(0, Token).IsEmpty());
    G.Tiles[At].Count[1] = 1;
    TestFalse(TEXT("Enemy reservation blocks a mine"), G.PlayCard(0, Token, At).IsEmpty());
    G.Tiles[At].Count[1] = 0;
    const int32 FirstPrice = G.MineBuildPrice(0, 0);
    G.Gold[0] = FirstPrice - 1;
    TestTrue(TEXT("Failed plays cost nothing"), !G.PlayCard(0, Token, At).IsEmpty() &&
        H.Count() == Opening && H.Find(Token) && G.Gold[0] == FirstPrice - 1);
    G.Gold[0] = Before;
    TestTrue(TEXT("A mine changes location, consumes one deal and preserves progress"),
        G.HandCost(0, Token) == FirstPrice && G.PlayCard(0, Token, At).IsEmpty() &&
        H.Count() == Opening && !H.Find(Token) && !H.Mines() && G.BuiltMines(0) == 1 && H.Elapsed == 12 &&
        G.Gold[0] == Before - FirstPrice && !G.PlayCard(0, Token, Other).IsEmpty() && !G.GMUsed);
    for (int32 I = 0; I < BattleTime::Hz; ++I) G.Step();
    TestEqual(TEXT("Both incomes paid once"), G.Gold[0], Before - FirstPrice + 6 + G.Tiles[At].Income);
    while (G.Tick < 2 * Interval) G.Step();
    if (!TestEqual(TEXT("A second mine is ready"), H.Mines(), 1)) return false;
    const int32 Drawn = H.MineCards[0].Token;
    TestTrue(TEXT("Live plus held cap is independent per side"), H.Mines() == 1 && G.Hands[1].Mines() == 2 &&
        !G.MineRoom(0) && !G.PlayCard(0, Token, Other).IsEmpty() && !G.MergeCards(0, Drawn, Drawn).IsEmpty());
    G.Gold[0] = G.MineBuildPrice(0, 1);
    TestTrue(TEXT("Building the last mine uses the second tier and no regular slot"),
        G.PlayCard(0, Drawn, Other).IsEmpty() && !H.Find(Drawn) && !H.Mines() && G.BuiltMines(0) == 2);
    G.Tiles[At].HP = 0;
    while (G.Tick < 3 * Interval - 1) G.Step();
    const int32 FullSeed = H.Random.GetCurrentSeed();
    TestTrue(TEXT("No immediate replacement after destruction"), !H.Mines() && G.BuiltMines(0) == 1 &&
        H.Count() == Rules.TroopCapacity && H.FreeSlot(Rules) == INDEX_NONE);
    G.Step();
    if (!TestEqual(TEXT("One replacement at the next boundary"), H.Mines(), 1)) return false;
    TestTrue(TEXT("A full hand permits a timed replacement without advancing the draw"),
        H.Count() == Rules.TroopCapacity && H.Mines() == 1 && H.MineCards[0].ArrivalTick == G.Tick &&
        !H.Elapsed && H.Random.GetCurrentSeed() == FullSeed && G.Hands[1].Mines() == 2);
    const uint32 FullHash = G.StateHash();
    H.MineCards.Last().Token++;
    TestNotEqual(TEXT("Mine tokens participate in frame checks"), G.StateHash(), FullHash);
    Rules.MineQuota = {0, 1, 1};
    G.Start(Map, 715, true);
    G.RedAuto = false;
    G.Tick = 0;
    TestEqual(TEXT("Configurable zero opening"), H.Mines(), 0);
    G.Step();
    TestEqual(TEXT("One-tick mine timer"), H.Mines(), 1);
    Rules.MineQuota = {1, Interval, 2};
    G.Start(Map, 715, true);
    G.Tick = 0;
    G.Auto = true;
    G.Step();
    TestTrue(TEXT("Both computer players must spend a real mine card"),
        G.BuiltMines(0) == 1 && G.BuiltMines(1) == 1 && !H.Mines() && !G.Hands[1].Mines() &&
        H.Count() == Opening && G.Hands[1].Count() == Opening);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGMHandTest, "ZGame.Landscape.Hand.GMGrant",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGMHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    auto& H = G.Hands[0];
    G.Start(Map, 327, false);
    const FHandCard Soldier{INDEX_NONE, G.Deck[1][2], 2};
    TestTrue(TEXT("No hand in building mode"), !G.GMAddHandCard(Soldier).IsEmpty() && !G.GMUsed);
    G.Start(Map, 327, true);
    const uint32 Before = G.StateHash();
    TestTrue(TEXT("Invalid choices are inert"), !G.GMAddHandCard({}).IsEmpty() &&
        !G.GMAddHandCard({INDEX_NONE, Soldier.Card, 6}).IsEmpty() &&
        !G.GMAddHandCard({INDEX_NONE, INDEX_NONE, 0, 0, false, G.HandConfig.Specials.Num()}).IsEmpty() &&
        !G.GMUsed && G.StateHash() == Before);
    G.RedAuto = false;
    while (H.FreeSlot(G.HandConfig) >= 0 && G.Winner == -2) G.Step();
    const uint32 Full = G.StateHash();
    TestTrue(TEXT("Naturally full hand is unchanged, including GM eligibility"),
        !G.GMAddHandCard(Soldier).IsEmpty() && !G.GMUsed && G.StateHash() == Full);
    H.Slots[1] = {};
    H.Slots[2] = {};
    H.Elapsed = 12;
    const int32 Next = H.NextToken, Seed = H.Random.GetCurrentSeed(), Gold = G.Gold[0];
    const auto Pool = G.SpecialPool, Deck = G.Deck[0];
    TestTrue(TEXT("First free slot, fresh token, keep draw progress"), G.GMAddHandCard(Soldier).IsEmpty() &&
        G.GMUsed && H.Slots[1].Token == Next && H.Slots[1].Card == Soldier.Card && H.Slots[1].Level == 2 &&
        H.Slots[1].ArrivalTick == G.Tick && H.Elapsed == 12 && !Deck.Contains(Soldier.Card));
    TestTrue(TEXT("Duplicates allowed, full stops the draw clock"), G.GMAddHandCard(Soldier).IsEmpty() &&
        H.Slots[2].Token == Next + 1 && !H.Elapsed && H.Random.GetCurrentSeed() == Seed &&
        G.SpecialPool == Pool && G.Deck[0] == Deck && G.Gold[0] == Gold);
    const uint32 Filled = G.StateHash();
    TestTrue(TEXT("No replacement at capacity"), !G.GMAddHandCard(Soldier).IsEmpty() && G.StateHash() == Filled);
    const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
    TestTrue(TEXT("Off-deck soldier is playable"), G.PlayCard(0, Next, At).IsEmpty() &&
        G.Army.Last().Card == Soldier.Card && G.Army.Last().HandStars == 2);
    for (int32 I = 0; I < G.HandConfig.Specials.Num(); ++I)
    {
        G.Start(Map, 337, true);
        G.SpecialPool.Reset(); // Force each test card to be outside the match pool.
        const FHandCard Choice{INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, I};
        const int32 Token = H.NextToken;
        if (!G.GMAddHandCard(Choice).IsEmpty() || !H.Find(Token) || H.Find(Token)->Special != I) return false;
        G.Tick = 0;
        if (G.IsBuildingKit(Choice))
        {
            auto Matches = [&](int32 Card) { return G.CanMakeBuilding(Choice, {INDEX_NONE, Card, HandRules::Breakthrough}); };
            const int32* Unit = Deck.FindByPredicate(Matches);
            const int32* Other = Deck.FindByPredicate([&](int32 Card) { return !Matches(Card); });
            if (!TestNotNull(TEXT("Matching troop for this camp"), Unit)) return false;
            if (Other)
                TestFalse(TEXT("GM rejects mismatched camps"),
                    G.GMAddHandCard({INDEX_NONE, *Other, 3, INDEX_NONE, false, I}).IsEmpty());
            const FHandCard Camp{INDEX_NONE, *Unit, HandRules::Breakthrough, INDEX_NONE, false, I};
            TestTrue(TEXT("Preassembled building uses its own rule"),
                G.GMAddHandCard(Camp).IsEmpty() && G.PlayCard(0, Token + 1, At).IsEmpty() &&
                (G.IsArrowTower(Camp) ? G.TowerGuard(G.Tiles[At]) && G.TowerGuard(G.Tiles[At])->Card == *Unit :
                    G.Tiles[At].CampRule == I && G.Tiles[At].Level == 2));
        }
        else
        {
            const auto& Rule = G.HandConfig.Specials[I];
            int32 Target = 0;
            if (Rule.SelectsTroop())
                for (const auto& C : H.Slots)
                    if (G.CanTargetTroop(Rule, C)) { Target = C.Token; break; }
            if (Rule.IsChoice())
            {
                const auto Options = G.ChestOptions(0, Token);
                TestTrue(TEXT("GM chest with no shared pool offers only the active deck"),
                    Options.Num() == 3 && !Options.ContainsByPredicate(
                        [&](const FHandCard& C) { return !C.IsTroop() || !Deck.Contains(C.Card); }));
                G.ChooseChest(0, Token, 1);
            }
            else if (Rule.TargetsCell() || Rule.TargetsUnit() || Rule.UsesPair())
            {
                TestTrue(TEXT("Field and paired actions need explicit targets"),
                    !G.UseSpecial(0, Token).IsEmpty() && H.Find(Token));
                G.DiscardSpecial(0, Token);
            }
            else
            {
                if (Rule.Effect == ESpecialEffect::Sacrifice)
                {
                    H.Slots[0] = {1, Deck[0], 3};
                    H.Slots[1] = {2, Deck[1], 1};
                    Target = 1;
                }
                G.UseSpecial(0, Token, Target);
            }
            TestTrue(TEXT("Off-pool special resolves or discards normally"),
                !H.Find(Token) && H.LastSpecial.Special == I && G.SpecialPool.IsEmpty());
        }
    }
    G.Winner = 0;
    TestFalse(TEXT("No grants after the result"), G.GMAddHandCard(Soldier).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSpecialHandTest, "ZGame.Landscape.Hand.Specials",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSpecialHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    G.Start(Map, 412, true);
    const auto Pool = G.SpecialPool;
    TestEqual(TEXT("Configured pool size"), Pool.Num(), G.HandConfig.SpecialCount);
    for (int32 I = 0; I < Pool.Num(); ++I)
        TestEqual(TEXT("Unique pool entries"), Pool.Find(Pool[I]), I);
    G.Start(Map, 412, true);
    TestTrue(TEXT("Repeatable pool"), Pool == G.SpecialPool);
    G.Start(Map, 412, false);
    TestTrue(TEXT("Building mode clears the pool"), G.SpecialPool.IsEmpty());
    G.HandConfig.SpecialCount = 1;
    G.HandConfig.SpecialInterval = BattleTime::Hz;
    G.Start(Map, 412, true);
    G.RedAuto = false;
    auto& H = G.Hands[0];
    for (const auto& C : H.Slots) TestFalse(TEXT("No opening specials"), C.IsSpecial());
    G.Tick = 0;
    for (int32 I = 0; I < 2 * G.HandConfig.SpecialInterval; ++I) G.Step();
    const int32 First = G.HandConfig.TroopCapacity;
    for (const auto& Hand : G.Hands)
        TestTrue(TEXT("Both sides draw repeatedly from one shared pool"),
            Hand.Slots[First].IsSpecial() && Hand.Slots[First].Special == G.SpecialPool[0] &&
            Hand.Slots[First + 1].Special == Hand.Slots[First].Special &&
            Hand.Slots[First].Token != Hand.Slots[First + 1].Token);
    const int32 RedSeed = G.Hands[1].Random.GetCurrentSeed();
    const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
    const int32 Dealt = H.Slots[First].Token;
    TestTrue(TEXT("Free, cannot deploy or merge"), G.HandCost(0, Dealt) == 0 && !G.CanDrop(0, Dealt, At) &&
        !G.PlayCard(0, Dealt, At).IsEmpty() && !G.MergeCards(0, Dealt, H.Slots[First + 1].Token).IsEmpty());
    TestFalse(TEXT("An opening card cannot be spent as a special"), G.UseSpecial(0, 1).IsEmpty());
    const auto& Deck = G.Deck[0];
    const int32 Gold = G.Gold[0];
    auto Prepare = [&](int32 Id)
    {
        const int32 Kind = G.HandConfig.Specials.IndexOfByPredicate([Id](const FSpecialCard& C) { return C.Id == Id; });
        if (Kind < 0) return false;
        G.SpecialPool = {Kind};
        H = {};
        H.Random.Initialize(18);
        H.NextToken = 10;
        H.Elapsed = 19;
        H.Slots[First] = {1, INDEX_NONE, 0, G.Tick, false, Kind};
        H.Slots[1] = {2, Deck[6], 4};
        H.Slots[2] = {3, Deck[7], 0};
        H.Slots[3] = {4, Deck[7], 5};
        return true;
    };
    if (!Prepare(2)) return false;
    H.Slots[4] = {5, Deck[0], 1};
    H.MineCards.Add(FHandCard{6, FHandCard::MineId});
    const int32 Camp = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Camp; });
    if (Camp < 0) return false;
    H.Slots[6] = {7, Deck[0], 1, G.Tick, true, Camp};
    H.Slots[First + 1] = {8, INDEX_NONE, 0, G.Tick, false, H.Slots[First].Special};
    const uint32 Before = G.StateHash();
    for (int32 Bad : {0, 1, 4, 5, 6, 7, 8, 9, HandRules::TowerToken(1)})
        TestTrue(TEXT("Missing or invalid target leaves all deals and RNG intact"),
            !G.UseSpecial(0, 1, Bad).IsEmpty() && G.StateHash() == Before && H.LastSpecial.Tick < 0);
    H.Slots[1].Token = 9;
    TestTrue(TEXT("A replacement in the same slot cannot inherit the target"),
        !G.UseSpecial(0, 1, 2).IsEmpty() && H.Find(1) && H.Find(9) && H.NextToken == 10);
    for (int32 Id : {1, 2, 3})
    {
        if (!Prepare(Id)) return false;
        if (Id == 3) TestTrue(TEXT("Group effects reject a target"), !G.UseSpecial(0, 1, 2).IsEmpty() && H.Find(1));
        if (!G.UseSpecial(0, 1, Id == 3 ? 0 : 3).IsEmpty()) return false;
        if (Id != 3) TestTrue(TEXT("Only the chosen zero-star troop changes"),
            H.Find(2) && H.Slots[2].Level == 1 && H.LastSpecial.Hits == 4 && H.Random.GetCurrentSeed() == 18);
        TestEqual(TEXT("Correct number of upgrades"), H.NextToken, Id == 3 ? 12 : 11);
        TestTrue(TEXT("Unchanged breakthrough and no extra card"), H.Slots[3].Token == 4 && H.Count() == 3);
        TestTrue(TEXT("Upgrade keeps timer and costs no gold"), H.Elapsed == 19 && G.Gold[0] == Gold);
        TestFalse(TEXT("Spent token rejected"), G.UseSpecial(0, 1).IsEmpty());
    }
    TestTrue(TEXT("All orange includes zero stars and can break through"),
        H.Slots[1].Advanced() && H.Slots[2].Level == 1 && H.LastSpecial.Hits == 6 && !H.Find(2));
    if (!Prepare(4) || !G.UseSpecial(0, 1).IsEmpty()) return false;
    TestTrue(TEXT("Summon grants a purple troop from this deck in a troop slot"),
        H.Count() == 4 && Deck.Contains(H.Slots[0].Card) && G.Cards[H.Slots[0].Card].Rank == 3);
    for (int32 Id : {5, 6, 8})
    {
        if (!Prepare(Id)) return false;
        H.Slots[4] = {5, Deck[Id == 6 ? 2 : 0], 2};
        if (Id != 6) H.Slots[5] = {6, Deck[1], 4};
        if (!G.UseSpecial(0, 1, Id == 6 ? 0 : 5).IsEmpty()) return false;
        if (Id != 6) TestTrue(TEXT("Other eligible troop is unchanged"), H.Find(6) && H.LastSpecial.Hits == 16);
        TestTrue(TEXT("Eligible rank converted or upgraded"), H.Slots[4].Token == 10 &&
            H.Slots[4].Level == (Id == 6 ? 3 : 2) && G.Cards[H.Slots[4].Card].Rank == (Id == 5 ? 3 : Id == 6 ? 2 : 4));
    }
    for (int32 Id : {1, 2, 3, 6})
    {
        if (!Prepare(Id)) return false;
        const int32 Unit = Deck[Id == 6 ? 2 : 6];
        H.Slots[1] = {2, Unit, HandRules::Breakthrough};
        H.Slots[2] = {3, Unit, 1};
        const bool Group = Id == 3 || Id == 6;
        if (!Group)
        {
            const uint32 BeforeTarget = G.StateHash();
            TestTrue(TEXT("Targeted star cards reject breakthrough without spending the special"),
                !G.UseSpecial(0, 1, 2).IsEmpty() && G.StateHash() == BeforeTarget);
        }
        TestTrue(TEXT("Star cards only upgrade unbroken troops of the matching rank"),
            G.UseSpecial(0, 1, Group ? 0 : 3).IsEmpty() && H.Find(2) && H.Slots[1].Advanced() &&
            H.Slots[2].Level == 2 && H.LastSpecial.Hits == (1 << 2));
    }
    for (int32 Id : {5, 8})
    {
        if (!Prepare(Id)) return false;
        H.Slots[4] = {5, Deck[0], HandRules::Breakthrough};
        H.Slots[5] = {6, Deck[2], HandRules::Breakthrough};
        const uint32 BeforeTarget = G.StateHash();
        TestTrue(TEXT("Reforges require a selection and reject advanced orange troops"),
            !G.UseSpecial(0, 1).IsEmpty() && !G.UseSpecial(0, 1, 4).IsEmpty() && G.StateHash() == BeforeTarget);
        if (Id == 8)
            TestTrue(TEXT("Midas still rejects advanced blue troops"),
                !G.UseSpecial(0, 1, 6).IsEmpty() && G.StateHash() == BeforeTarget);
        const auto& Result = H.Slots[4];
        TestTrue(TEXT("Reforge preserves breakthrough on the chosen green troop only"),
            G.UseSpecial(0, 1, 5).IsEmpty() && !H.Find(1) && Result.Token == 10 && Result.Advanced() &&
            Deck.Contains(Result.Card) && G.Cards[Result.Card].Rank == (Id == 5 ? 3 : 4) && H.Find(6) &&
            H.LastSpecial.Hits == (1 << 4));
    }
    if (!Prepare(5)) return false;
    H.Slots[1] = {2, Deck[2], HandRules::Breakthrough};
    TestTrue(TEXT("Purple reforge also accepts advanced blue troops"),
        G.UseSpecial(0, 1, 2).IsEmpty() && H.Slots[1].Advanced() && G.Cards[H.Slots[1].Card].Rank == 3);
    for (int32 Unit : Deck)
    {
        if (!Prepare(7)) return false;
        H.Slots[1] = {2, Unit, HandRules::Breakthrough};
        TestTrue(TEXT("Copy preserves the advanced original and creates an independent advanced troop of any rank"),
            G.UseSpecial(0, 1, 2).IsEmpty() && H.Slots[1].Token == 2 && H.Slots[1].Card == Unit && H.Slots[1].Advanced() &&
            H.Slots[0].Token == 10 && H.Slots[0].Card == Unit && H.Slots[0].Advanced() && H.Count() == 4);
    }
    if (!Prepare(7) || !G.UseSpecial(0, 1, 2).IsEmpty()) return false;
    TestTrue(TEXT("Copy has independent token and preserves its source"), H.Slots[0].Token == 10 &&
        H.Slots[1].Token == 2 && H.Slots[2].Token == 3 && H.Slots[0].Card == Deck[6] && H.Slots[0].Level == 4 &&
        H.Count() == 4 && H.Random.GetCurrentSeed() == 18);
    if (!Prepare(5)) return false;
    TestTrue(TEXT("Invalid target cannot discard, explicit no-target play can"),
        !G.UseSpecial(0, 1, 2).IsEmpty() && H.Find(1) && G.UseSpecial(0, 1).Contains(TEXT("丢弃")) && !H.Find(1));
    if (!Prepare(6)) return false;
    TestTrue(TEXT("No eligible target discards the special"), !G.UseSpecial(0, 1).IsEmpty() &&
        !H.Find(1) && !H.LastSpecial.Hits && H.NextToken == 10);
    if (!Prepare(4)) return false;
    G.Deck[0][4] = G.Deck[1][2];
    G.Deck[0][5] = G.Deck[1][3];
    auto LegacyDeck = Deck;
    LegacyDeck.Append({8, 9});
    TestTrue(TEXT("No purple in deck discards without borrowing an off-deck unit"),
        !G.ValidDeck(Deck) && G.ValidDeck(LegacyDeck, EReplayRules::Hand117Building57) &&
        !G.UseSpecial(0, 1).IsEmpty() && !H.Find(1) && H.Count() == 3 && !H.LastSpecial.Hits);
    TestEqual(TEXT("Enemy RNG unaffected"), G.Hands[1].Random.GetCurrentSeed(), RedSeed);
    if (!Prepare(1)) return false;
    G.Auto = true;
    G.Tick = 0;
    G.Step();
    TestTrue(TEXT("Auto targets the highest unbroken troop"), !H.Find(1) && H.Slots[1].Advanced() &&
        H.Find(3) && H.Random.GetCurrentSeed() == 18);
    if (!Prepare(7)) return false;
    G.Tick = 0;
    G.Step();
    TestTrue(TEXT("Auto copies the advanced troop ahead of a four-star troop"),
        H.Find(4) && H.Slots[0].Advanced() && H.Slots[0].Card == Deck[7] && H.LastSpecial.Source == 3);
    if (!Prepare(8)) return false;
    H.Slots[1] = {2, Deck[0], 4};
    H.Slots[2] = {3, Deck[1], HandRules::Breakthrough};
    G.Tick = 0;
    G.Step();
    TestTrue(TEXT("Auto prefers the advanced green troop for Midas"), !H.Find(1) && H.Find(2) &&
        H.Slots[2].Advanced() && G.Cards[H.Slots[2].Card].Rank == 4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZChestTest, "ZGame.Landscape.Hand.Chest",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZChestTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    auto& Rules = G.HandConfig;
    const int32 Chest = Rules.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Id == 14 && C.Effect == ESpecialEffect::Chest; });
    if (!TestTrue(TEXT("Enabled chest"), Chest >= 0)) return false;
    G.Start(G.MapFor(false), 312, true);
    G.RedAuto = false;
    G.SpecialPool = {Chest, 0, 3, 8, 10};
    const auto OriginalPool = G.SpecialPool;
    auto& H = G.Hands[0];
    H.MineCards.Reset();
    H.Slots[Rules.TroopCapacity] = {4, INDEX_NONE, 0, 0, false, Chest};
    H.NextToken = 5;
    H.Elapsed = 13;
    TestTrue(TEXT("No choice before battle"), G.ChestOptions(0, 4).IsEmpty() && !G.ChooseChest(0, 4, 0).IsEmpty());
    G.Tick = 0;
    const auto Before = G.StateHash();
    const auto Preview = G.ChestOptions(0, 4);
    if (!TestEqual(TEXT("Exactly three choices"), Preview.Num(), 3)) return false;
    TestTrue(TEXT("Preview and invalid commands spend nothing"), !G.UseSpecial(0, 4).IsEmpty() &&
        !G.ChooseChest(0, 4, -1).IsEmpty() && !G.ChooseChest(0, 4, 3).IsEmpty() &&
        !G.ChooseChest(0, 1, 0).IsEmpty() && !G.ChooseChest(1, 4, 0).IsEmpty() && Before == G.StateHash());
    const auto Same = [](const FHandCard& A, const FHandCard& B)
        { return A.Card == B.Card && A.Special == B.Special && A.Level == B.Level; };
    H.Random.GetUnsignedInt();
    const auto Reopened = G.ChestOptions(0, 4);
    for (int32 I = 0; I < 3; ++I)
        if (!TestTrue(TEXT("Opening again after a draw preserves kinds and stars"),
            Reopened.IsValidIndex(I) && Same(Preview[I], Reopened[I]))) return false;
    const auto Ready = H;
    const int32 Gold = G.Gold[0];
    for (int32 I = 0; I < 3; ++I)
    {
        H = Ready;
        const int32 At = Preview[I].IsSpecial() ? Rules.TroopCapacity : Rules.Opening;
        TestTrue(TEXT("Only the chosen card enters its own pool for free"),
            G.ChooseChest(0, 4, I).IsEmpty() && H.Count() == 4 && H.Slots[At].Token == 5 &&
            Same(H.Slots[At], Preview[I]) && H.Elapsed == 13 && H.LastSpecial.Hits == (1 << At) &&
            G.Gold[0] == Gold && G.SpecialPool == OriginalPool && !G.GMUsed);
        const auto After = G.StateHash();
        TestTrue(TEXT("No double claim"), !G.ChooseChest(0, 4, I).IsEmpty() && G.StateHash() == After);
    }
    H = Ready;
    G.Auto = true;
    G.Step();
    TestTrue(TEXT("Automatic play chooses a real option"), H.Find(5) && Same(*H.Find(5), Preview[0]));
    H = Ready;
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    Rules.MirrorChance = HandRules::Scale;
    TestTrue(TEXT("Mirror repeats the choice with an independent token"), G.ChooseChest(0, 4, 1).IsEmpty() &&
        H.Find(5) && H.Find(6) && Same(*H.Find(5), Preview[1]) && Same(*H.Find(6), Preview[1]));
    H = Ready;
    const int32 Pick = Preview.IndexOfByPredicate([](const FHandCard& C) { return C.IsTroop(); });
    if (Pick < 0) return false;
    for (int32 I = Rules.Opening; I < Rules.TroopCapacity; ++I) H.Slots[I] = {H.NextToken++, G.Deck[0][0]};
    TestTrue(TEXT("A full troop row queues only the guaranteed pick, never occupying the chest slot"),
        G.ChooseChest(0, 4, Pick).IsEmpty() && H.Count() == Rules.TroopCapacity && H.MirroredAt == INDEX_NONE &&
        H.Slots[Rules.TroopCapacity].Token < 0 && H.Gifts.Num() == 1 && Same(H.Gifts[0], Preview[Pick]));

    // Skew refill weights and force each progression tier to a different level.
    Rules.Specials[0].Weight = 1;
    Rules.Specials[3].Weight = HandRules::Scale;
    for (int32 Tier = 0; Tier < 5; ++Tier)
        for (int32 Level = 0; Level < 6; ++Level)
            Rules.StarOdds[Tier][Level] = Level == Tier + 1 ? HandRules::Scale : 0;
    constexpr int32 Trials = 48000;
    for (int32 Side : {0, 1})
    {
        auto& Hand = G.Hands[Side];
        Hand = Ready;
        TArray<int32> Counts;
        Counts.Init(0, G.Deck[Side].Num() + G.SpecialPool.Num() - 1);
        for (int32 Seed = 0; Seed < Trials; ++Seed)
        {
            Hand.Random.Initialize(Seed ^ (Side ? 0x76f74a27 : 0x42d5ac19));
            const auto Options = G.ChestOptions(Side, 4);
            if (Options.Num() != 3) return false;
            int32 Seen = 0;
            for (const auto& C : Options)
            {
                const int32 Index = C.IsTroop() ? G.Deck[Side].Find(C.Card) : G.SpecialPool.Find(C.Special) - 1;
                const int32 Kind = C.IsTroop() ? Index : G.Deck[Side].Num() + Index;
                if (Index < 0 || (Seen & (1 << Kind)) ||
                    (C.IsTroop() && C.Level != G.Cards[C.Card].DrawTier(Side)))
                {
                    AddError(TEXT("Duplicate, wrong tier or card outside this side's deck and four non-chest specials"));
                    return false;
                }
                Seen |= 1 << Kind;
                ++Counts[Kind];
            }
        }
        for (int32 Count : Counts)
            TestTrue(TEXT("Uniform inclusion rate within 1.25 percentage points"),
                FMath::Abs(Count - Trials * HandRules::ChestChoices / Counts.Num()) <= Trials / 80);
        Counts.Sort();
        UE_LOG(LogTemp, Display, TEXT("Chest side=%d trials=%d appearances per kind=%d..%d"),
               Side, Trials, Counts[0], Counts.Last());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFieldHandTest, "ZGame.Landscape.Hand.FieldCards",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFieldHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    G.Start(Map, 715, true);
    const int32 Bomb = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Bombard; });
    const int32 Ice = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Freeze; });
    if (!TestTrue(TEXT("Seven equally weighted entries and an independent 16s timer"), Bomb >= 0 && Ice >= 0 &&
        G.SpecialPool.Num() == 7 && G.SpecialWeight() == 7000 && G.HandConfig.SpecialInterval == 16 * BattleTime::Hz)) return false;
    G.RedAuto = false;
    G.Tick = 0;
    G.SpecialPool = {Bomb, Ice};
    G.HandConfig.Specials[Ice].Weight = 3000;
    TestTrue(TEXT("Only the current pool is normalized"), G.SpecialWeight() == 4000 &&
        G.SpecialAtRoll(1) == Bomb && G.SpecialAtRoll(1000) == Bomb &&
        G.SpecialAtRoll(1001) == Ice && G.SpecialAtRoll(4000) == Ice);
    auto& H = G.Hands[0];
    const int32 First = G.HandConfig.TroopCapacity;
    int32 Bombs = 0;
    for (int32 I = 0; I < 300; ++I)
    {
        H.Slots[0] = H.Slots[First] = {};
        H.Elapsed = G.DrawInterval(0) - 1;
        H.SpecialElapsed = G.HandConfig.SpecialInterval - 1;
        auto Expected = H.SpecialRandom;
        const int32 Kind = BattleRandom::Range(Expected, 1, 4000) <= 1000 ? Bomb : Ice;
        G.Step();
        TestEqual(TEXT("One weighted roll per special refill"), H.Slots[First].Special, Kind);
        TestTrue(TEXT("Both pools refill on the same frame"),
            H.Slots[0].IsTroop() && H.Slots[First].IsSpecial() && H.Slots[0].Token != H.Slots[First].Token);
        Bombs += Kind == Bomb;
    }
    TestTrue(TEXT("Exercised both weighted outcomes"), Bombs > 0 && Bombs < 300);
    auto Reset = [&](int32 Side = 0)
    {
        G.Start(Map, 715, true);
        G.RedAuto = false;
        G.Tick = 0;
        G.SpecialPool = {Bomb, Ice};
        G.Hands[Side].Slots[0] = {1, INDEX_NONE, 0, 0, false, Bomb};
        G.Hands[Side].Slots[1] = {2, INDEX_NONE, 0, 0, false, Ice};
        for (int32 C : G.Castle) G.Tiles[C].Cooldown = 100;
    };
    const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
    const int32 Near = G.Tiles[G.Castle[0]].Adjacent[1];
    const int32 Air = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Flying; });
    for (int32 Side : {0, 1})
    {
        Reset(Side);
        G.Tiles[Cell].Terrain = G.Tiles[Near].Terrain = 0;
        if (!G.GMSpawn(Side, Cell, G.Deck[0][0], false).IsEmpty() ||
            !G.GMSpawn(1 - Side, Cell, G.Deck[0][0], false).IsEmpty() ||
            !G.GMSpawn(1 - Side, Near, Air, false).IsEmpty()) return false;
        FMatchSession Match;
        Match.Begin(G, 715);
        if (!Match.Submit(G, Side, {EMatchOp::UseSpecial, 2}) || !Match.Step(G)) return false;
        TestTrue(TEXT("Only enemies freeze on the input frame, including flying troops"),
            !G.Army[0].Frost.Frozen(G.Tick) && G.Army[1].Frost.Frozen(G.Tick) && G.Army[2].Frost.Frozen(G.Tick));
        if (!G.GMSpawn(1 - Side, Near, G.Deck[0][0], false).IsEmpty()) return false;
        while (G.Tick < 3 * BattleTime::Hz && G.Winner == -2) G.Step();
        if (!TestEqual(TEXT("All four soldiers survive the freeze window"), G.Army.Num(), 4)) return false;
        TestTrue(TEXT("Allies and later enemy reinforcements never pause"),
            G.Army[0].Frost.PausedTicks == 0 && G.Army[3].Frost.PausedTicks == 0);
        for (int32 I : {1, 2})
            TestTrue(TEXT("Exactly 60 frozen steps"), G.Army[I].Frost.PausedTicks == 60 &&
                G.Army[I].Frost.Frozen(G.Tick) && !G.Army[I].Frost.Frozen(G.Tick + 1));
    }
    Reset();
    TestTrue(TEXT("No troops: freeze is discarded"), !G.UseSpecial(0, 2).IsEmpty() && !H.Find(2) && G.SnowEnd == INDEX_NONE);
    const int32 Gold = G.Gold[0];
    if (!G.UseSpecial(0, 1).IsEmpty() || !TestEqual(TEXT("Ten impacts"), G.Meteors.Num(), 10)) return false;
    TestTrue(TEXT("Consumed once for free"), G.Gold[0] == Gold && !H.Find(1) && !G.UseSpecial(0, 1).IsEmpty());
    while (G.Tick < G.Meteors.Last().Launch) G.Step();
    TSet<int32> Cells;
    for (const auto& Shot : G.Meteors)
    {
        Cells.Add(Shot.Cell);
        TestTrue(TEXT("Fixed damage, valid landing outside either keep"), Shot.BombDamage == 300 &&
            G.Tiles.IsValidIndex(Shot.Cell) && Shot.Cell != G.Castle[0] && Shot.Cell != G.Castle[1]);
    }
    TestTrue(TEXT("Without troops or towers, spread across the map"), Cells.Num() > 1);
    const auto& Ring = G.Tiles[G.Castle[1]].Adjacent;
    const int32 Mine = Ring[0], Tower = Ring[1], Camp = Ring[2];

    // A stack and a lone flyer each get one entry. Both towers stay eligible after the troops die.
    Reset();
    for (int32 At : {Cell, Near, Mine, Tower}) G.Tiles[At].Terrain = 0;
    for (int32 Side : {0, 1})
    {
        const int32 At = Side ? Tower : Mine;
        if (!G.GMBuild(Side, At, ESite::Tower, G.TowerRoot(1)).IsEmpty()) return false;
        G.Tiles[At].Cooldown = 100;
    }
    for (int32 I : {0, 1, 2})
    {
        if (!G.GMSpawn(I == 2, I == 2 ? Near : Cell, I == 2 ? Air : G.Deck[0][0], false).IsEmpty()) return false;
        G.Army.Last().HP = 1;
        G.Army.Last().Frost.Until = 100;
    }
    FMatchSession Match;
    Match.Begin(G, 715);
    auto Expected = H.Random;
    if (!Match.Submit(G, 0, {EMatchOp::UseSpecial, 1}) || !Match.Step(G) || G.Meteors.Num() != 10) return false;
    int32 TowerShots = 0;
    for (int32 I = 0; I < G.Meteors.Num(); ++I)
    {
        while (G.Tick < G.Meteors[I].Launch) G.Step();
        TArray<int32> Targets;
        for (const auto& U : G.Army) Targets.AddUnique(U.Cell);
        if (Targets.IsEmpty())
        {
            Targets = {Mine, Tower};
            ++TowerShots;
        }
        Targets.Sort();
        TestEqual(TEXT("At launch, roll once among distinct live troop cells, then towers"),
            G.Meteors[I].Cell, Targets[BattleRandom::Index(Expected, Targets.Num())]);
    }
    TestTrue(TEXT("The same volley switches to towers"), TowerShots > 0);

    Reset();
    if (!G.GMBuild(1, Tower, ESite::Tower, G.TowerRoot(1)).IsEmpty() ||
        !G.GMBuild(0, Mine, ESite::Mine).IsEmpty()) return false;
    G.Tiles[Tower].HP = 1;
    Expected = H.Random;
    if (!G.UseSpecial(0, 1).IsEmpty()) return false;
    while (G.Tick < G.Meteors.Last().Launch) G.Step();
    TArray<int32> MapCells;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        if (G.Tiles[I].Site != ESite::Castle) MapCells.Add(I);
    TestTrue(TEXT("The first hit destroyed the tower"), G.Tiles[Tower].Site == ESite::Empty);
    for (const auto& Shot : G.Meteors)
        if (Shot.Launch < G.Meteors[0].Contact)
        {
            BattleRandom::Index(Expected, 1);
            TestEqual(TEXT("In-flight shots stay on the tower"), Shot.Cell, Tower);
        }
        else
            TestEqual(TEXT("After tower destruction, mines have no priority"),
                Shot.Cell, MapCells[BattleRandom::Index(Expected, MapCells.Num())]);

    // Pin landings to test both the damage guard and occupants present only at impact time.
    Reset();
    if (!G.UseSpecial(0, 1).IsEmpty()) return false;
    G.Meteors[0].Cell = Cell;
    G.Meteors[1].Cell = G.Castle[0];
    G.Meteors[2].Cell = G.Castle[1];
    G.Meteors[3].Cell = Mine;
    G.Meteors[4].Cell = Tower;
    G.Meteors[5].Cell = Camp;
    G.Meteors[6].Cell = Mine;
    for (int32 At : {Mine, Tower, Camp}) G.Tiles[At].Terrain = 0;
    if (!G.GMBuild(0, Mine, ESite::Mine, 0).IsEmpty() ||
        !G.GMBuild(1, Tower, ESite::Tower, G.TowerRoot(1)).IsEmpty() ||
        !G.GMBuild(1, Camp, ESite::Camp, G.Deck[1][0]).IsEmpty()) return false;
    G.Tiles[Mine].HP = 550;
    G.Tiles[Tower].HP = G.Tiles[Camp].HP = 700;
    G.Tiles[Tower].Cooldown = 100;
    G.Tiles[Cell].Terrain = G.Tiles[Near].Terrain = 0;
    const FFixed CastleHP = G.Tiles[G.Castle[0]].HP;
    const FFixed OtherHP = G.Tiles[G.Castle[1]].HP;
    for (int32 I : {0, 1, 2, 3})
    {
        if (!G.GMSpawn(I % 2, I == 3 ? Near : Cell, G.Deck[0][0], false).IsEmpty()) return false;
        G.Army.Last().HP = 1000;
        G.Army.Last().Frost.Until = 200;
    }
    const int32 Contact = G.Meteors[0].Contact;
    while (G.Tick < Contact - 1) G.Step();
    TestFixedEqual(*this, TEXT("No damage in flight"), G.Army[0].HP, 1000.f);
    G.Step();
    TestTrue(TEXT("Only occupants of the landing cell, both sides and all slots"),
        G.Army[0].HP == 700 && G.Army[1].HP == 700 && G.Army[2].HP == 700 && G.Army[3].HP == 1000);
    const int32 LastHit = G.Meteors[5].Contact, Repeat = G.Meteors[6].Contact;
    while (G.Tick < LastHit) G.Step();
    TestTrue(TEXT("Friendly mine, enemy tower and camp all lose exactly 300"),
        G.Tiles[Mine].HP == 250 && G.Tiles[Tower].HP == 400 && G.Tiles[Camp].HP == 400);
    while (G.Tick < Repeat) G.Step();
    TestTrue(TEXT("Repeat destroys the mine and stops income"), G.Tiles[Mine].Site == ESite::Empty &&
        G.Tiles[Mine].Ruin && !G.Tiles[Mine].Income);
    const int32 FinalHit = G.Meteors.Last().Contact;
    G.Meteors.Last().Cell = Cell;
    while (G.Tick < FinalHit - 1 && G.Winner == -2) G.Step();
    if (!G.GMSpawn(0, Cell, G.Deck[0][0], false).IsEmpty()) return false;
    G.Army.Last().HP = 1000;
    G.Step();
    TestFixedEqual(*this, TEXT("The final meteor still damages friendly troops"), G.Army.Last().HP, 700.f);
    const int32 ClearAt = FinalHit + FMath::DivideAndRoundUp(FMeteorShot::BurstMs, BattleTime::Ms);
    while (G.Tick < ClearAt && G.Winner == -2) G.Step();
    TestTrue(TEXT("Both keeps protected, visual tails cleared"), G.Tiles[G.Castle[0]].HP == CastleHP &&
        G.Tiles[G.Castle[1]].HP == OtherHP && G.Meteors.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSpecialReplayTest, "ZGame.Landscape.Hand.SpecialReplay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSpecialReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    FMatchSession Record, Replay;
    constexpr int32 Seed = 826;
    for (auto* G : {&Live, &View})
    {
        auto& Rules = G->HandConfig;
        Rules.Specials.RemoveAll([](const FSpecialCard& C) { return C.Effect != ESpecialEffect::Copy; });
        if (Rules.Specials.IsEmpty()) return false;
        Rules.SpecialCount = 1;
        Rules.SpecialInterval = BattleTime::Hz;
        for (auto& Row : Rules.StarOdds)
        {
            for (int32& Chance : Row) Chance = 0;
            Row[HandRules::Breakthrough] = HandRules::Scale;
        }
    }
    Live.Start(Live.MapFor(false), Seed, true);
    Live.RedAuto = false;
    Record.Begin(Live, Seed);
    while (Live.Tick < Live.HandConfig.SpecialInterval)
        if (!Record.Step(Live)) return false;
    int32 Played[2] = {};
    for (int32 Side : {0, 1})
    {
        const auto& C = Live.Hands[Side].Slots[Live.HandConfig.TroopCapacity];
        Played[Side] = C.Token;
        const int32 Target = Live.Hands[Side].Slots[Side + 1].Token;
        if (!C.IsSpecial() || !Record.Submit(Live, Side, {EMatchOp::UseSpecial, C.Token, Target})) return false;
    }
    if (!Record.Step(Live)) return false;
    TestTrue(TEXT("Both sides spend the drawn token"),
        !Live.Hands[0].Find(Played[0]) && !Live.Hands[1].Find(Played[1]));
    for (int32 Side : {0, 1})
    {
        const auto& Hand = Live.Hands[Side];
        const auto& Copy = Hand.Slots[Live.HandConfig.Opening];
        const auto& Original = Hand.Slots[Side + 1];
        TestTrue(TEXT("Each side copies its chosen breakthrough troop"), Copy.IsTroop() && Copy.Card == Original.Card &&
            Copy.Advanced() && Original.Advanced() && Copy.Token != Original.Token && Hand.LastSpecial.Source == Side + 1);
    }
    while (Live.Winner == -2)
        if (!Record.Step(Live)) return false;
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Special-"), TEXT(".zrp"));
    FMatchTape Tape;
    const bool Loaded = Record.Tape.Save(Path) && Tape.Load(Path, View);
    IFileManager::Get().Delete(*Path);
    if (!Loaded || !Replay.Replay(View, MoveTemp(Tape))) return false;
    TestTrue(TEXT("Same shared pool restored"), View.SpecialPool == Live.SpecialPool);
    while (View.Winner == -2 && Replay.Step(View)) {}
    return TestTrue(TEXT("Recorded special commands and later draws replay identically"),
        Replay.Error.IsEmpty() && View.StateHash() == Live.StateHash());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampCardTest, "ZGame.Landscape.Hand.Camp",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampCardTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Camp; });
    if (!TestTrue(TEXT("Camp rule present"), Kit >= 0)) return false;
    auto& Rule = G.HandConfig.Specials[Kit];
    TestEqual(TEXT("Default green and blue"), Rule.TargetMask, 3);
    const int32 Zombie = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (!TestTrue(TEXT("Zombie available for both forms"), Zombie >= 0)) return false;
    auto Prepare = [&](int32 Side, int32 Level)
    {
        G.Start(Map, 410, true);
        G.Tick = 0;
        G.RedAuto = false;
        G.SpecialPool = {Kit};
        auto& H = G.Hands[Side];
        H = {};
        H.NextToken = 4;
        H.Slots[0] = {1, INDEX_NONE, 0, 0, false, Kit};
        H.Slots[1] = {2, Zombie, Level};
        H.Slots[2] = {3, G.Deck[0][4], 1};
        H.Elapsed = 13;
        return G.Tiles[G.Castle[Side]].Adjacent[0];
    };
    for (int32 Side : {0, 1})
    {
        auto& H = G.Hands[Side];
        const int32 At = Prepare(Side, Side ? 5 : 0);
        const int32 Unit = H.Slots[1].Card;
        const int32 Cost = G.HandCost(Side, 2);
        const int32 Gold = G.Gold[Side];
        TestTrue(TEXT("No purple merge or blind cast while eligible"), !G.MergeCards(Side, 1, 3).IsEmpty() &&
            !G.UseSpecial(Side, 1).IsEmpty() && H.Count() == 3 && H.NextToken == 4);
        TestTrue(TEXT("Either order is free, same star level and fresh token"),
            G.MergeCards(Side, Side ? 2 : 1, Side ? 1 : 2).IsEmpty() && H.Count() == 2 &&
            H.Find(4) && H.Find(4)->IsBuilding() && H.Find(4)->Card == Unit && H.Find(4)->Level == (Side ? 5 : 0) &&
            !H.Find(2) && !H.Find(1) && G.Gold[Side] == Gold && H.Elapsed == 13 && G.HandCost(Side, 4) == Cost);
        TestTrue(TEXT("A camp cannot be cast or merged with another troop type"), !G.UseSpecial(Side, 4).IsEmpty() &&
            !G.MergeCards(Side, 3, 4).IsEmpty() && !G.CanDrop(Side, 4, G.Castle[Side]) &&
            !G.CanDrop(Side, 4, G.Tiles[G.Castle[1 - Side]].Adjacent[0]));
        G.Gold[Side] = Cost - 1;
        TestTrue(TEXT("Unaffordable deployment retains card"), !G.PlayCard(Side, 4, At).IsEmpty() && H.Find(4));
        G.Gold[Side] = Gold;
        auto& Site = G.Tiles[At];
        Site.Count[1 - Side] = 1;
        TestFalse(TEXT("Occupied and reserved cells excluded"), G.CanDrop(Side, 4, At));
        Site.Count[1 - Side] = 0;
        if (!G.PlayCard(Side, 4, At).IsEmpty()) return false;
        TestTrue(TEXT("One charge and no instant spawn"), G.Gold[Side] == Gold - Cost && H.Elapsed == 13 &&
            !H.Find(4) && G.Army.IsEmpty() && Site.TemporaryCamp() && Site.Card == Unit && Site.Level == Side + 1 &&
            !G.Upgrade(Side, At).IsEmpty() && !G.GMUpgradeCamp(At).IsEmpty());
        // Keep test soldiers nearby and alive, including more than the permanent camp's cap.
        G.Cards[Unit].Speed = G.Cards[Unit].AdvancedSpec.Speed = 0;
        const auto& Spec = G.Cards[Unit].Spec(Site.CampForm());
        const int32 Interval = Spec.SpawnTicks();
        const int32 Build = G.CampBuildDuration(Site);
        const int32 Duration = (Side ? 14 : 17) * BattleTime::Hz;
        TestEqual(TEXT("Zombie and zombie king use separate lifetimes"), Spec.CampDuration, Duration);
        for (int32 Frame = 1; Frame <= Build; ++Frame)
        {
            G.Step();
            if (!TestTrue(TEXT("No spawns before camp construction completes"),
                G.Army.IsEmpty() && Site.TemporaryCamp() && G.CampBuilding(Site) == (Frame < Build)))
                return false;
        }
        for (int32 Frame = 1; Frame <= Duration + Interval; ++Frame)
        {
            G.Step();
            if (G.Army.Num() != FMath::Min(Frame, Duration) / Interval ||
                Site.TemporaryCamp() != (Frame < Duration))
            {
                AddError(FString::Printf(TEXT("Unexpected camp state at frame %d on side %d"), Frame, Side));
                return false;
            }
        }
        TestTrue(TEXT("Expiry signals a collapse without capture or ruins"), Site.CampExpired && Site.Side == Side &&
            Site.Site == ESite::Empty && !Site.Ruin && Site.CampRule == INDEX_NONE);
        for (const auto& U : G.Army)
            TestTrue(TEXT("Survivors keep exact stars and form"), U.Card == Unit && U.Home == INDEX_NONE &&
                U.HandStars == (Side ? 4 : 0) && U.Form == (Side ? EUnitForm::Advanced : EUnitForm::Base));
    }
    auto& H = G.Hands[0];
    Prepare(0, 0);
    const int32 Unit = H.Slots[1].Card;
    G.Gold[0] = 0;
    for (int32 Camp = 0; Camp <= 4; ++Camp)
        for (int32 Troop = 0; Troop <= 4; ++Troop)
            for (int32 To : {0, 1})
            {
                H.Slots[0] = {1, Unit, Camp, 0, false, Kit};
                H.Slots[1] = {2, Unit, Troop};
                const int32 Token = H.NextToken;
                const int32 Sum = G.HandConfig.MergeSum(Camp, Troop);
                const int32 Before = G.Gold[0];
                const int32 Refund = FMath::Max(0, Sum - G.HandConfig.MergeThreshold) * G.HandConfig.OverflowGoldPerStar;
                const auto& Result = H.Slots[To];
                TestTrue(TEXT("Either direction keeps the camp rule and upgrades in the destination slot"),
                    H.Slots[1 - To].CanMerge(Result) && G.MergeCards(0, 2 - To, 1 + To).IsEmpty() &&
                    H.Count() == 2 && !H.Find(1) && !H.Find(2) && Result.Token == Token && Result.FromMerge &&
                    Result.Special == Kit && Result.Card == Unit && Result.Level == G.HandConfig.MergeLevel(Sum) &&
                    H.Elapsed == 13 && Result.RefundGold == Refund && G.Gold[0] == Before + Refund);
            }

    const int32 At = Prepare(0, 1);
    // Keep the upgrade test sensitive to form even if the two table values later become equal.
    G.Cards[Unit].Spawn = .1f;
    G.Cards[Unit].AdvancedSpec.Spawn = .26f;
    H.Slots[2] = {3, Unit, 2};
    if (!G.MergeCards(0, 1, 2).IsEmpty()) return false;
    H.Slots[0] = {H.NextToken++, Unit, 1, 0, false, Kit};
    TestTrue(TEXT("Identical camps cannot consume each other"), !G.MergeCards(0, 5, 4).IsEmpty() && H.Count() == 3);
    H.Slots[0] = {H.NextToken++, Unit, HandRules::Breakthrough};
    TestTrue(TEXT("Breakthrough troops cannot upgrade a camp"), !G.MergeCards(0, 6, 4).IsEmpty() && H.Find(6));
    G.Auto = true;
    G.Step();
    G.Auto = false;
    TestTrue(TEXT("Auto upgrades before deployment"), H.Find(7) && H.Find(7)->Special == Kit &&
        H.Find(7)->Level == 3 && !H.Find(3) && !H.Find(4));
    H.Slots[2] = {H.NextToken++, Unit, 2};
    TestTrue(TEXT("A second upgrade can break through, stale tokens and further upgrades are rejected"),
        !G.MergeCards(0, 8, 4).IsEmpty() && G.MergeCards(0, 8, 7).IsEmpty() &&
        H.Find(9) && H.Find(9)->Advanced() && H.Find(9)->Special == Kit);
    H.Slots[2] = {H.NextToken++, Unit, 0};
    TestTrue(TEXT("An advanced camp is final"), !G.MergeCards(0, 10, 9).IsEmpty() && H.Find(10));
    if (!G.PlayCard(0, 9, At).IsEmpty()) return false;
    const int32 AdvBuild = G.CampBuildDuration(G.Tiles[At]);
    for (int32 I = 0; I < AdvBuild; ++I) G.Step();
    TestTrue(TEXT("No spawn during breakthrough camp construction"), !G.CampBuilding(G.Tiles[At]) && G.Army.IsEmpty());
    for (int32 I = 0; I < 5; ++I) G.Step();
    TestTrue(TEXT("Breaking through before deployment replaces the base interval"), G.Army.IsEmpty());
    G.Step();
    TestTrue(TEXT("Upgraded camp recruits on the first tick at or after 0.26 seconds"),
        G.Army.Num() == 1 && G.Army[0].Card == Unit && G.Army[0].HandStars == 4 &&
        G.Army[0].Form == EUnitForm::Advanced);

    Prepare(0, 3);
    Rule.TargetMask = 4;
    TestTrue(TEXT("Custom ranks replace the default filter"), !G.CanMakeBuilding(H.Slots[0], H.Slots[1]) &&
        G.CanMakeBuilding(H.Slots[2], H.Slots[0]));
    Rule.TargetMask = 3;
    H.Slots[1].Card = G.Deck[0][2];
    G.Cards[H.Slots[1].Card].Spawn = .25f;
    G.Cards[H.Slots[1].Card].CampDuration = 12;
    if (!G.MergeCards(0, 1, 2).IsEmpty() || !G.PlayCard(0, 4, At).IsEmpty()) return false;
    const int32 BlockedBuild = G.CampBuildDuration(G.Tiles[At]);
    for (int32 I = 0; I < BlockedBuild; ++I) G.Step();
    for (int32 N : G.Tiles[At].Adjacent)
        if (G.Tiles[N].Site == ESite::Empty) G.Tiles[N].Terrain = 102;
    for (int32 I = 0; I < 5; ++I) G.Step();
    TestTrue(TEXT("Blocked wave skipped"), G.Army.IsEmpty());
    for (int32 N : G.Tiles[At].Adjacent) G.Tiles[N].Terrain = 0;
    for (int32 I = 0; I < 7; ++I) G.Step();
    TestTrue(TEXT("One blue three-star unit on the second wave only"), G.Army.Num() == 1 &&
        G.Army[0].Card == G.Deck[0][2] && G.Army[0].HandStars == 3 && G.Tiles[At].Site == ESite::Empty);
    Prepare(0, 1);
    if (!G.MergeCards(0, 1, 2).IsEmpty() || !G.PlayCard(0, 4, At).IsEmpty()) return false;
    G.Tiles[At].HP = 0;
    for (int32 I = 0; I < 14; ++I) G.Step();
    TestTrue(TEXT("Destroyed camp stops and loses territory"), G.Army.IsEmpty() && G.Tiles[At].Ruin &&
        G.Tiles[At].Side == 1 && !G.Tiles[At].TemporaryCamp() && !G.Tiles[At].CampExpired);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampRanksTest, "ZGame.Landscape.Hand.CampRanks",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampRanksTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const TPair<int32, int32> Kits[] = {{11, 2}, {12, 3}, {13, 4}};
    for (const auto& KitRank : Kits)
    {
        const int32 Id = KitRank.Key, MaxRank = KitRank.Value;
        const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
            [Id](const FSpecialCard& C) { return C.Id == Id && C.Effect == ESpecialEffect::Camp; });
        if (!TestTrue(TEXT("Camp kit available"), Kit >= 0)) return false;
        TestEqual(TEXT("All ranks up to the kit limit"), G.HandConfig.Specials[Kit].TargetMask, (1 << MaxRank) - 1);
        TestEqual(TEXT("Only the legendary kit accepts summons"), G.HandConfig.Specials[Kit].AnyTroop, Id == 13);
        for (int32 Unit = 0; Unit < G.Cards.Num(); ++Unit)
            for (int32 Level = 0; Level <= HandRules::Breakthrough; ++Level)
            {
                G.Start(G.MapFor(false), 410, true);
                G.Tick = 0;
                G.RedAuto = false;
                auto& H = G.Hands[0];
                H.Slots[0] = {1, INDEX_NONE, 0, 0, false, Kit};
                H.Slots[1] = {2, Unit, Level};
                const bool Matches = G.Cards[Unit].Rank <= MaxRank;
                TestEqual(TEXT("Highlight eligible troops"), G.CanMakeBuilding(H.Slots[0], H.Slots[1]), Matches);
                TestEqual(TEXT("Highlight eligible kits"), G.CanMakeBuilding(H.Slots[1], H.Slots[0]), Matches);
                if (!Matches)
                {
                    const uint32 Before = G.StateHash();
                    TestTrue(TEXT("Wrong rank leaves both cards intact"),
                        !G.MergeCards(0, 1, 2).IsEmpty() && G.StateHash() == Before);
                    continue;
                }
                const bool Advanced = H.Slots[1].Advanced();
                const int32 Token = H.NextToken, At = G.Tiles[G.Castle[0]].Adjacent[0];
                if (!TestTrue(TEXT("Either order keeps troop, camp and level"),
                    G.MergeCards(0, Advanced ? 2 : 1, Advanced ? 1 : 2).IsEmpty() &&
                    H.Find(Token) && H.Find(Token)->Special == Kit && H.Find(Token)->Card == Unit &&
                    H.Find(Token)->Level == Level && G.PlayCard(0, Token, At).IsEmpty())) return false;
                const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
                const auto& Spec = G.Cards[Unit].Spec(Form);
                const int32 Interval = Spec.SpawnTicks();
                const int32 Rank = G.Cards[Unit].Rank;
                const int32 Waves = (Advanced && Spec.Id == 2002) || Rank == 4 ? 2 : Rank == 3 ? 3 : 5;
                TestEqual(TEXT("Lifetime follows troop rank and form regardless of kit"), Spec.CampDuration,
                    BattleTime::FromSeconds((Spec.Spawn * 100).Round() * Waves / 100. + 2));
                for (int32 Frame = 0; Frame < Interval; ++Frame) G.Step();
                TestTrue(TEXT("Camp recruits the matching troop, including a wave at expiry"),
                    G.Army.Num() == 1 && G.Army[0].Card == Unit && G.Army[0].Form == Form &&
                    G.Army[0].HandStars == FMath::Min(4, Level));
            }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampNeutralTest, "ZGame.Landscape.Hand.CampNeutral",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampNeutralTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto Special = [&](int32 Id)
    {
        return G.HandConfig.Specials.IndexOfByPredicate([Id](const FSpecialCard& C) { return C.Id == Id; });
    };
    const int32 Kit = Special(13), Summon = Special(41);
    if (Kit < 0 || Summon < 0) return false;
    const auto& Rule = G.HandConfig.Specials[Summon];
    const int32 Unit = G.PlayerCardCount + Rule.NeutralIndex;
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 410, true);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        G.SpecialPool = {Kit, Summon};
        G.Gold[Side] = 0;
        auto& H = G.Hands[Side];
        H = {};
        H.NextToken = 3;
        H.Slots[G.HandConfig.TroopCapacity] = {1, INDEX_NONE, 0, 0, false, Kit};
        H.Slots[G.HandConfig.TroopCapacity + 1] = {2, INDEX_NONE, 0, 0, false, Summon};
        for (int32 Id : {11, 12, 7})
        {
            H.Slots[G.HandConfig.TroopCapacity].Special = Special(Id);
            const uint32 Before = G.StateHash();
            TestTrue(TEXT("Other kits and copy never consume the summon"),
                !G.CanMakeBuilding(H.Slots[G.HandConfig.TroopCapacity + 1], H.Slots[G.HandConfig.TroopCapacity]) && !G.MergeCards(Side, 1, 2).IsEmpty() &&
                !G.MergeCards(Side, 2, 1).IsEmpty() && G.StateHash() == Before);
        }
        H.Slots[G.HandConfig.TroopCapacity].Special = Kit;
        for (int32 I = 0; I < G.HandConfig.Specials.Num(); ++I)
        {
            const FHandCard Other{2, INDEX_NONE, 0, 0, false, I};
            TestEqual(TEXT("Only a troop summon qualifies among special cards"),
                G.CanMakeBuilding(H.Slots[G.HandConfig.TroopCapacity], Other),
                G.HandConfig.Specials[I].Effect == ESpecialEffect::SummonNeutral);
        }
        const int32 To = Side ? 1 : 2;
        if (!TestTrue(TEXT("Either order makes one breakthrough camp in a free troop slot"),
            !G.UseSpecial(Side, 1).IsEmpty() && H.Count() == 2 &&
            G.MergeCards(Side, 3 - To, To).IsEmpty() && H.Count() == 1 && H.Index(3) == 0 &&
            H.Find(3)->Card == Unit && H.Find(3)->IsBuilding() && H.Find(3)->Advanced() &&
            G.Cards.IsValidIndex(Unit) && G.Cards[Unit].Id == 2011 && G.Army.IsEmpty() &&
            G.HandCost(Side, 3) == 0 && !G.MergeCards(Side, 1, 2).IsEmpty())) return false;
        const int32 Cell = G.Tiles[G.Castle[Side]].Adjacent[0];
        const auto& T = G.Tiles[Cell];
        if (!TestTrue(TEXT("Free placement, owned temporary camp, no player card"),
            !G.PlayCard(Side, 3, G.Castle[Side]).IsEmpty() && H.Find(3) &&
            G.PlayCard(Side, 3, Cell).IsEmpty() && !H.Find(3) && T.TemporaryCamp() && T.Side == Side &&
            T.Card == Unit && T.Level == 2 && T.HP > 0 && !G.IsPlayerCard(Unit))) return false;
        const auto& Spec = G.Cards[Unit].AdvancedSpec;
        const int32 Build = G.CampBuildDuration(T);
        const int32 Interval = Spec.SpawnTicks(), Life = Rule.Params[1] * BattleTime::Hz;
        for (int32 I = 1; I <= Build; ++I)
        {
            G.Step();
            if (!TestTrue(TEXT("Neutral camp waits for construction before summoning"),
                G.Army.IsEmpty() && T.TemporaryCamp() && G.CampBuilding(T) == (I < Build))) return false;
        }
        for (int32 I = 1; I <= 2 * Interval + Life; ++I)
        {
            G.Step();
            if (I == Interval - 1) TestTrue(TEXT("No early summon"), G.Army.IsEmpty());
            if (I == Interval || I == 2 * Interval)
            {
                if (!TestEqual(TEXT("Scheduled wave"), G.Army.Num(), I / Interval)) return false;
                auto& U = G.Army.Last();
                TestTrue(TEXT("Summon keeps its own slots, form, traits and lifetime"),
                    U.Side == NeutralSide && U.Card == Unit && U.HandStars == 4 && U.VoidBody &&
                    U.Form == EUnitForm::Advanced && U.Home == Cell && U.ExpiresAt == Build + I + Life &&
                    G.Tiles[U.Cell].Count[NeutralSide] > 0 && T.HP == T.MaxHP);
            }
            if (I == Spec.CampDuration)
                TestTrue(TEXT("Expiry detaches live summons"), T.Site == ESite::Empty && T.CampExpired &&
                    G.Army.Num() == 2 && G.Army[0].Home == INDEX_NONE && G.Army[1].Home == INDEX_NONE);
            if (I == Interval + Life) TestEqual(TEXT("First summon expires separately"), G.Army.Num(), 1);
        }
        TestTrue(TEXT("Camp reapers expire without striking either castle"), G.Army.IsEmpty() && G.Fallen.IsEmpty() &&
            G.Winner == -2 && G.Tiles[G.Castle[0]].HP == G.Tiles[G.Castle[0]].MaxHP &&
            G.Tiles[G.Castle[1]].HP == G.Tiles[G.Castle[1]].MaxHP);
    }
    // Automatic play must recognize the pair even when the summon occupies the earlier slot.
    for (int32 First : {Kit, Summon})
    {
        G.Start(G.MapFor(false), 410, true);
        G.Tick = 0;
        G.Auto = true;
        G.RedAuto = false;
        G.SpecialPool = {Kit, Summon};
        auto& H = G.Hands[0];
        H = {};
        H.Slots[0] = {1, INDEX_NONE, 0, 0, false, First};
        H.Slots[1] = {2, INDEX_NONE, 0, 0, false, First == Kit ? Summon : Kit};
        H.NextToken = 3;
        G.Step();
        TestTrue(TEXT("Auto merges instead of casting"), H.Count() == 1 && H.Find(3) &&
            H.Find(3)->IsBuilding() && H.Find(3)->Card == Unit && G.Army.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampCardReplayTest, "ZGame.Landscape.Hand.CampReplay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampCardReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    // Draw the refresh and legendary kit, then record creation, upgrade, deployment and refresh.
    for (FBattle* G : {&Live, &View})
    {
        auto& Rules = G->HandConfig;
        // Force matching commons independently of the number of rarity rolls.
        Rules.Rarity[RareRank - 1] = Rules.Rarity[EpicRank - 1] = 0;
        Rules.Specials.RemoveAll([](const FSpecialCard& C) { return C.Id != 13 && C.Id != 42; });
        if (Rules.Specials.Num() != 2) return false;
        Rules.SpecialCount = 2;
        Rules.SpecialInterval = BattleTime::Hz;
        // Force a 4 + 4 camp upgrade so replay must reproduce the refund in its frame hash.
        for (auto& Row : Rules.StarOdds)
        {
            for (auto& Chance : Row) Chance = 0;
            Row[4] = HandRules::Scale;
        }
    }
    Live.Deck[0] = {0, 2, 3, 4};
    if (!Live.ValidDeck(Live.Deck[0])) return false;
    constexpr int32 Seed = 344; // Two matching unbroken troops in the opening hand.
    Live.Start(Live.MapFor(false), Seed, true);
    Live.RedAuto = false;
    FMatchSession Record, Replay;
    Record.Begin(Live, Seed);
    while (Live.Tick < 3 * Live.HandConfig.SpecialInterval)
        if (!Record.Step(Live)) return false;
    const auto& Hand = Live.Hands[0];
    const int32 At = Live.Tiles[Live.Castle[0]].Adjacent[0];
    const int32 Refresh = Hand.Slots[Live.HandConfig.TroopCapacity].Token;
    if (!Record.Submit(Live, 0, {EMatchOp::MergeCards, Hand.NextToken - 1, Hand.Slots[0].Token}) ||
        !Record.Step(Live) || !Hand.Slots[0].IsBuilding() ||
        !Record.Submit(Live, 0, {EMatchOp::MergeCards, Hand.Slots[1].Token, Hand.Slots[0].Token}) ||
        !Record.Step(Live) || !Hand.Slots[0].IsBuilding() || !Hand.Slots[0].Advanced() ||
        Hand.Slots[0].RefundGold != Live.HandConfig.MergeRefund(Live.HandConfig.MergeSum(4, 4)) ||
        !Record.Submit(Live, 0, {EMatchOp::PlayCard, Hand.Slots[0].Token, At}) || !Record.Step(Live)) return false;
    const auto& Camp = Live.Tiles[At];
    if (!TestTrue(TEXT("Recorded placement built an advanced timed camp"),
        Camp.TemporaryCamp() && Camp.Level == 2)) return false;
    const auto& Spec = Live.Cards[Camp.Card].AdvancedSpec;
    while (Live.Tick < Live.CampEnd(Camp, Spec) - 1)
        if (!Record.Step(Live)) return false;
    if (!Record.Submit(Live, 0, {EMatchOp::UseSpecial, Refresh, 0}) || !Record.Step(Live)) return false;
    TestTrue(TEXT("Refresh on the original last tick precedes expiry"),
        Camp.TemporaryCamp() && !Hand.Find(Refresh) && Live.CampEnd(Camp, Spec) == Live.Tick + Spec.CampDuration);
    while (Live.Winner == -2)
        if (!Record.Step(Live)) return false;
    if (!Replay.Replay(View, MoveTemp(Record.Tape))) return false;
    while (View.Winner == -2 && Replay.Step(View)) {}
    return TestTrue(TEXT("Camp creation, recruits and removal replay frame by frame"),
        Replay.Error.IsEmpty() && View.StateHash() == Live.StateHash());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandHomeTest, "ZGame.Landscape.Hand.LostHome",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandHomeTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Tower = HandRules::TowerToken(1);
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 715, true, EReplayRules::Hand131Building68);
        G.RedAuto = false;
        G.Tick = 0;
        G.Gold[Side] = 1000;
        const int32 Enemy = 1 - Side;
        const auto& Ring = G.Tiles[G.Castle[Side]].Adjacent;
        const int32 Fight = Ring[0], Empty = Ring[1], Build = Ring[2];
        for (int32 Cell : {Fight, Empty, Build}) G.Capture(Cell, Enemy);
        auto& Hand = G.Hands[Side];
        Hand.TowerCredits[0] = 2;
        Hand.AddMine(G.Tick);
        const int32 Soldier = Hand.Slots[0].Token;
        TestFalse(TEXT("Lost land does not allow mining"), G.CanDrop(Side, Hand.MineCards[0].Token, Build));
        TestTrue(TEXT("A tower reclaims empty home land"), G.CanDrop(Side, Tower, Build) &&
            G.PlayCard(Side, Tower, Build).IsEmpty() && G.Tiles[Build].Side == Side &&
            G.Tiles[Build].Site == ESite::Tower);
        TestTrue(TEXT("A soldier reclaims empty home land"), G.CanDrop(Side, Soldier, Empty) &&
            G.PlayCard(Side, Soldier, Empty).IsEmpty() && G.Tiles[Empty].Side == Side && !Hand.Find(Soldier));

        if (!TestTrue(TEXT("Enemy reinforces captured land"),
            G.PlayCard(Enemy, G.Hands[Enemy].Slots[0].Token, Fight).IsEmpty())) return false;
        const int32 Reinforce = Hand.Slots[1].Token;
        TestFalse(TEXT("Cannot build over the occupying soldier"), G.CanDrop(Side, Tower, Fight));
        TestTrue(TEXT("Reinforcement joins combat without overriding capture"), G.CanDrop(Side, Reinforce, Fight) &&
            G.PlayCard(Side, Reinforce, Fight).IsEmpty() && G.Tiles[Fight].Side == Enemy &&
            G.Tiles[Fight].Count[Side] == 1 && G.Tiles[Fight].Count[Enemy] == 1);
        for (auto& U : G.Army)
            if (U.Side == Enemy) U.HP = 0;
        G.Step();
        TestEqual(TEXT("Control returns after the enemy is cleared"), G.Tiles[Fight].Side, Side);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSplitHandTest, "ZGame.Landscape.Hand.SplitPools",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSplitHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto& Rules = G.HandConfig;
    const int32 First = Rules.TroopCapacity;
    G.Start(G.MapFor(false), 715, true);
    G.RedAuto = false;
    auto& H = G.Hands[0];
    while (G.Tick < 0) G.Step();
    if (!TestTrue(TEXT("Separate capacities and a troop-only opening"),
        First == 10 && Rules.SpecialCapacity == 5 && Rules.TotalCapacity() == 15 && G.SpecialPool.Num() == 7 &&
        H.Count() == Rules.Opening && !H.PoolCount(Rules, true) && !H.Elapsed && !H.SpecialElapsed)) return false;
    // With no spending, both hands fill on the fifth special refill.
    FBattle Holding = G;
    for (int32 N = 1; N <= Rules.SpecialCapacity; ++N)
    {
        const int32 Due = N * Rules.SpecialInterval;
        while (Holding.Tick < Due - 1 && Holding.Winner == -2) Holding.Step();
        for (const auto& Side : Holding.Hands)
            TestEqual(TEXT("No early special"), Side.PoolCount(Rules, true), N - 1);
        Holding.Step();
        for (const auto& Side : Holding.Hands)
            TestTrue(TEXT("Each special gets its own slot on the configured refill frame"),
                Side.Slots[First + N - 1].ArrivalTick == Due && Side.Slots[First + N - 1].IsSpecial());
    }
    for (const auto& Side : Holding.Hands)
        TestTrue(TEXT("Both rows full at 80 seconds"), Holding.Tick == 80 * BattleTime::Hz &&
            Side.Count() == 15 && !Side.Elapsed && !Side.SpecialElapsed);
    FBattle Control = G;
    Control.SpecialPool.Reset();
    const int32 SpecialSeed = H.SpecialRandom.GetCurrentSeed();
    while (G.Tick < Rules.SpecialInterval - 1)
    {
        G.Step();
        Control.Step();
    }
    TestTrue(TEXT("No early specials or special RNG rolls"),
        !H.PoolCount(Rules, true) && H.SpecialRandom.GetCurrentSeed() == SpecialSeed);
    G.Step();
    Control.Step();
    TestTrue(TEXT("A special doesn't move the troop clock or RNG, disabled pools stay idle"),
        H.Slots[First].IsSpecial() && G.SpecialPool.Contains(H.Slots[First].Special) && !H.SpecialElapsed &&
        H.Random.GetCurrentSeed() == Control.Hands[0].Random.GetCurrentSeed() && H.Elapsed == Control.Hands[0].Elapsed &&
        !Control.Hands[0].SpecialElapsed && Control.Hands[0].SpecialRandom.GetCurrentSeed() == SpecialSeed);
    const uint32 Before = G.StateHash();
    ++H.SpecialElapsed;
    TestNotEqual(TEXT("Special progress is synchronized"), Before, G.StateHash());
    --H.SpecialElapsed;
    H.SpecialRandom.GetUnsignedInt();
    TestNotEqual(TEXT("Special RNG is synchronized"), Before, G.StateHash());

    const int32 Copy = Rules.Specials.IndexOfByPredicate([](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Copy; });
    const FHandCard Kit{INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, Copy};
    const FHandCard Soldier{INDEX_NONE, G.Deck[0][0], 2};
    if (Copy < 0) return false;
    for (int32 I = 1; I < Rules.SpecialCapacity - 1; ++I)
        if (!G.GMAddHandCard(Kit).IsEmpty()) return false;
    H.SpecialElapsed = 18;
    const int32 Progress = H.Elapsed;
    TestTrue(TEXT("Filling special slots stops only that clock"),
        G.GMAddHandCard(Kit).IsEmpty() && H.FreeSlot(Rules, true) < 0 && !H.SpecialElapsed &&
        H.Elapsed == Progress && !G.GMAddHandCard(Kit).IsEmpty());
    const int32 Previous = H.SpecialRandom.GetCurrentSeed();
    H.Elapsed = G.DrawInterval(0) - 1;
    const int32 At = H.FreeSlot(Rules);
    G.Step();
    TestTrue(TEXT("Troops replenish with full specials"),
        At >= 0 && H.Slots[At].IsTroop() && !H.SpecialElapsed && Previous == H.SpecialRandom.GetCurrentSeed());
    while (H.FreeSlot(Rules) >= 0)
        if (!G.GMAddHandCard(Soldier).IsEmpty()) return false;
    const uint32 Full = G.StateHash();
    TestTrue(TEXT("No free troop slot preserves the copy and its target"),
        !G.UseSpecial(0, H.Slots[First + 1].Token, H.Slots[0].Token).IsEmpty() && Full == G.StateHash());
    const int32 Last = Rules.TotalCapacity() - 1;
    TestTrue(TEXT("Last special slot is addressable"), H.Slots[Last].IsSpecial() &&
        H.Index(H.Slots[Last].Token) == Last && H.Count() == 15);
    H.Slots[Last] = {};
    const int32 TroopSeed = H.Random.GetCurrentSeed();
    for (int32 I = 1; I < Rules.SpecialInterval; ++I) G.Step();
    TestTrue(TEXT("No banked time after a special slot opens"), H.Slots[Last].Token < 0 &&
        H.SpecialElapsed == Rules.SpecialInterval - 1 && !H.Elapsed);
    G.Step();
    TestTrue(TEXT("Full troops allow a special refill without a troop roll"),
        H.Slots[Last].IsSpecial() && !H.SpecialElapsed && !H.Elapsed && TroopSeed == H.Random.GetCurrentSeed());
    H.Gifts = {Soldier, Kit};
    H.Slots[First] = {};
    G.Step();
    TestTrue(TEXT("The blocked troop prize cannot delay a special prize"),
        H.Gifts.Num() == 1 && H.Gifts[0].IsTroop() && H.Slots[First].Special == Copy && !H.SpecialElapsed);
    H.Slots[0] = {};
    G.Step();
    TestTrue(TEXT("A troop prize fills the next free troop slot"), H.Gifts.IsEmpty() &&
        H.Slots[0].Card == Soldier.Card && H.Slots[0].Level == Soldier.Level && !H.Elapsed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandTimingTest, "ZGame.Landscape.Hand.Timing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandTimingTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    G.Loadouts[1] = {{0, 1, 5, INDEX_NONE}}; // Only blue has reinforcement.
    G.Start(Map, 731, true);
    G.RedAuto = false;
    auto& Blue = G.Hands[0];
    auto& Red = G.Hands[1];
    constexpr int32 Second = BattleTime::Hz;
    constexpr int32 Bonus = Second / 2, Opening = 7 * Second - Bonus;
    constexpr int32 First = Opening - Second, Final = First - Second;
    auto AdvanceTo = [&](int32 Tick)
    {
        while (G.Tick < Tick && G.Winner == -2) G.Step();
        TestEqual(TEXT("Reached battle tick"), G.Tick, Tick);
    };
    AdvanceTo(30 * Second);
    TestEqual(TEXT("No speedup at 30 seconds"), G.DrawInterval(0), Opening);
    AdvanceTo(60 * Second - 1);
    TestEqual(TEXT("Opening interval through 59.95"), G.DrawInterval(0), Opening);
    TestEqual(TEXT("Opening interval without reinforcement"), G.DrawInterval(1), Opening + Bonus);
    const int32 Next = Blue.NextToken;
    Blue.Slots[0] = {};
    Blue.Elapsed = First + Second / 2;
    G.Step();
    TestTrue(TEXT("First speedup applies to both sides at 60 seconds"),
        G.DrawInterval(0) == First && G.DrawInterval(1) == First + Bonus);
    TestTrue(TEXT("An overdue draw resolves once on the speedup frame"),
        Blue.Slots[0].Token == Next && Blue.NextToken == Next + 1 && Blue.Elapsed == 0);
    AdvanceTo(90 * Second - 1);
    TestEqual(TEXT("First interval through 89.95"), G.DrawInterval(0), First);
    TestTrue(TEXT("Full hand has no banked time"), Red.FreeSlot(G.HandConfig) < 0 && !Red.Elapsed);
    Blue.Slots[0] = {};
    Blue.Elapsed = Second - 1;
    G.Step();
    TestTrue(TEXT("Second speedup at 90 seconds retains partial progress"),
        G.DrawInterval(0) == Final && G.DrawInterval(1) == Final + Bonus && Blue.Elapsed == Second);
    Red.Slots[0] = {};
    AdvanceTo(90 * Second + Final - Second - 1);
    TestEqual(TEXT("No early refill"), Blue.Slots[0].Token, INDEX_NONE);
    G.Step();
    TestEqual(TEXT("Partial draw credits one second of progress"), Blue.Slots[0].ArrivalTick, G.Tick);
    AdvanceTo(90 * Second + Final + Bonus);
    TestEqual(TEXT("Red waits a full interval after freeing a slot"), Red.Slots[0].ArrivalTick, G.Tick);
    AdvanceTo(150 * Second);
    TestEqual(TEXT("No third speedup"), G.DrawInterval(0), Final);
    G.Start(Map, 731, true);
    TestEqual(TEXT("New battle clears speedups"), G.DrawInterval(0), Opening);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZEquipmentTest, "ZGame.Landscape.Hand.Equipment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZEquipmentTest::RunTest(const FString&)
{
    using E = Equipment::EEffect;
    FBattle G;
    if (!G.Load(false)) return false;
    for (const auto Id : {E::DeathBook, E::Crown, E::Cloak, E::Ring})
    {
        const auto& Piece = G.EquipmentText[int32(Id)];
        TestTrue(FString::Printf(TEXT("%s has no exclusive label"), *Piece.Name),
                 Piece.BoundUnitIds.IsEmpty() && Piece.ExclusiveLabel.IsEmpty());
    }
    const auto& Seal = G.EquipmentText[int32(E::WaxSeal)];
    TestTrue(TEXT("Both ghost forms share one binding"), Seal.BoundUnitIds == TArray<int32>{2003} &&
             Seal.ExclusiveLabel == TEXT("鬼魂、怨灵专属"));
    for (const auto Id : {E::CourageSword, E::CourageBow, E::CourageSpear})
    {
        const auto& Courage = G.EquipmentText[int32(Id)];
        TestTrue(TEXT("Every courage piece shows the three bound troops in sheet order"),
                 Courage.BoundUnitIds == TArray<int32>{1001, 1003, 1002} &&
                 Courage.ExclusiveLabel == TEXT("步兵、弓兵、枪兵专属"));
    }
    const auto& Horn = G.EquipmentText[int32(E::Haste)];
    TestTrue(TEXT("A general set has no exclusive label"), Horn.BoundUnitIds.IsEmpty() && Horn.ExclusiveLabel.IsEmpty());
    const auto& Set = G.Loadouts[0];
    TestTrue(TEXT("Active and passive equipment start at rank one, empty slots have no rank"),
        Set.RankAt(0) == 1 && Set.RankAt(1) == 1 && Set.RankAt(2) == 1 && Set.RankAt(3) == 0);
    TestTrue(TEXT("Only exchange owned cards of the same type"), Set.CanReplace(0, 3) && Set.CanReplace(2, 5) &&
             !Set.CanReplace(1, 2) && !Set.CanReplace(0, 5) && !Set.CanReplace(1, 4));
    TestTrue(TEXT("Retired slot is unavailable without shifting Mirror"),
        !Set.CanReplace(1, 6) && Set.CanReplace(2, 7) && !Set.CanReplace(0, 6) && !Set.CanReplace(0, 7));
    for (int32 Id = 0; Id < Equipment::CardCount; ++Id)
    {
        const auto& Copy = G.EquipmentText[Id];
        TestEqual(TEXT("Only available cards receive labels"), !Copy.Name.IsEmpty(), Equipment::IsCard(Id));
        for (const auto& Rank : Copy.Ranks)
            TestTrue(TEXT("Equipment text resolves at all ranks"),
                !Rank.Active.Contains(TEXT("{")) && !Rank.Passive.Contains(TEXT("{")));
    }
    G.Loadouts[0] = {{3, 5, 2, INDEX_NONE}}; // Codex, shield, draw
    G.Loadouts[1] = {{4, 1, 5, INDEX_NONE}}; // Frost, income, shield
    G.Start(G.MapFor(false), 82, true);
    G.RedAuto = false;
    G.Tick = 0;
    auto& Castle = G.Tiles[G.Castle[0]];
    TestEqual(TEXT("Tax only on the equipped side"), G.Tiles[G.Castle[1]].Income - Castle.Income, G.HandConfig.CastleBonus);
    Castle.HP -= 100;
    TestTrue(TEXT("Active slot heals instead of blowing the horn"), G.Cast(0).IsEmpty() && Castle.HP == Castle.MaxHP &&
             !G.Haste && !G.Uses[0] && !G.Uses[2] && !G.Cast(1).IsEmpty());
    TestTrue(TEXT("Opponent's active slot slows blue"), G.Cast(0, 1).IsEmpty() && G.BlueSlow > 0 && !G.RedHaste);
    while (G.Tick < G.HandConfig.Interval - 1) G.Step();
    TestEqual(TEXT("No refill one frame early"), G.Hands[0].Count(), G.HandConfig.Opening);
    G.Step();
    TestEqual(TEXT("Exactly one card at the configured interval"), G.Hands[0].Count(), G.HandConfig.Opening + 1);
    TestEqual(TEXT("Only draw equipment accelerated the first refill"), G.Hands[0].Count(), G.Hands[1].Count() + 1);
    while (G.Tick < G.HandConfig.Interval + G.HandConfig.DrawBonus) G.Step();
    TestEqual(TEXT("Base refill without equipment"), G.Hands[1].Count(), G.HandConfig.Opening + 1);
    const int32 Bomber = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1005; });
    if (Bomber < 0) return false;
    const int32 Cell = Castle.Adjacent[0];
    G.Tiles[Cell].Terrain = 0;
    Castle.Cooldown = 100;
    if (!G.GMSpawn(1, Cell, Bomber, false).IsEmpty()) return false;
    G.Army.Last().HandStars = 1; // The red roster otherwise uses the four-star splash attack.
    const auto& Blast = G.Cards[Bomber].Bomber;
    for (int32 I = 0; I < BattleTime::Hz && G.Army.Last().Bomber.BlastAt < 0; ++I) G.Step();
    if (!TestEqual(TEXT("Start the castle windup after approaching"), G.Army.Last().Bomber.BlastAt, G.Tick + Blast.ImpactTicks))
        return false;
    for (int32 I = 0; I < Blast.ImpactTicks; ++I) G.Step();
    const FFixed BlastDamage = (G.Cards[Bomber].AttackPower(1) * Blast.AttackMul + Blast.FlatDamage) * 2.f * .85f;
    TestFixedEqual(*this, TEXT("Fortify reduces the siege blast on the castle"), Castle.MaxHP - Castle.HP, BlastDamage, .001f);
    TestFixedEqual(*this, TEXT("Bomber report records the reduced damage"), G.Reports[1][Bomber].Damage, BlastDamage, .001f);
    const FFixed BeforeGuard = Castle.HP;
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    if (Guard < 0 || !G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
    G.Cards[Guard].Crit = 0;
    G.Army.Last().HandStars = 1;
    G.Army.Last().Cooldown = 0;
    // The infantry also has to cross the gap before it can land its first hit.
    for (int32 I = 0; I < 2 * BattleTime::Hz && Castle.HP == BeforeGuard; ++I) G.Step();
    const FFixed Expected = G.Cards[Guard].AttackPower(1) * .85f;
    TestFixedEqual(*this, TEXT("Fortify reduces a basic attack on the castle"), BeforeGuard - Castle.HP, Expected, .001f);
    TestFixedEqual(*this, TEXT("Battle report records actual damage"), G.Reports[1][Guard].Damage, Expected, .001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZEquipmentRankTest, "ZGame.Landscape.Hand.EquipmentRank",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZEquipmentRankTest::RunTest(const FString&)
{
    using E = Equipment::EEffect;
    FBattle G;
    if (!G.Load(false)) return false;
    auto& Set = G.Loadouts[0];
    auto Start = [&]()
    {
        G.Start(G.MapFor(false), 1234, true);
        G.Tick = 0;
    };
    TestTrue(TEXT("Invalid slots, empty slots and invalid ranks leave the loadout unchanged"),
        !Set.SetRank(-1, 2) && !Set.SetRank(3, 2) && !Set.SetRank(0, 0) && !Set.SetRank(0, 6) && !Set.HasGMRanks());
    Set.Equip(3, int32(E::Purse));
    for (int32 Rank = 1; Rank <= Equipment::RankCount; ++Rank)
    {
        for (int32 Slot = 0; Slot < Equipment::EquippedCount; ++Slot) Set.SetRank(Slot, Rank);
        Start();
        TestTrue(TEXT("Only non-default ranks flag a GM match"), G.GMUsed == (Rank > 1));
        TestTrue(TEXT("Income, passive draw and opening purse scale on the selected side"),
            G.Tiles[G.Castle[0]].Income - G.Tiles[G.Castle[1]].Income == Rank - 1 &&
            G.DrawInterval(1) - G.DrawInterval(0) == (Rank - 1) * BattleTime::Hz / 2 &&
            G.Gold[0] - G.Gold[1] == 120 + 60 * (Rank - 1));
        TestTrue(TEXT("Tax short caption uses the equipped rank"),
            G.EquipmentText[int32(E::Income)].Summary(1, Rank) == FString::Printf(TEXT("主城+%d金/秒"), Rank));
        TestTrue(TEXT("The horn uses the caster's rank"), G.Cast(0).IsEmpty() && G.Cast(0, 1).IsEmpty() &&
            G.HornAttackRate(0) == 1 + FFixed::Percent(20 + (Rank - 1) * 5) && G.HornAttackRate(1) == 1.2);
    }
    TestTrue(TEXT("Moving a dual card keeps its rank and frees its passive slot"),
        Set.Equip(0, int32(E::Draw)) && Set.RankAt(0) == 5 && !Set.RankAt(2) && Set.Valid());
    Start();
    TestTrue(TEXT("Active reinforcement has a one-second cooldown and no passive reduction"),
        G.Cast(0).IsEmpty() && G.Ready[0] == BattleTime::Hz && G.DrawInterval(0) == G.HandConfig.Interval + G.HandConfig.DrawBonus);
    Set.Equip(0, int32(E::Frost));
    TestTrue(TEXT("A new item does not inherit a displaced item's rank"), Set.RankAt(0) == 1);
    Set.SetRank(0, 5);
    Start();
    TestTrue(TEXT("Frost scales duration independently of cooldown"),
        G.Cast(0).IsEmpty() && G.Slow == 9 * BattleTime::Hz && G.Ready[2] == 12 * BattleTime::Hz);
    Set.Equip(2, int32(E::Mirror));
    Set.SetRank(2, 5);
    Start();
    FRandomStream Expected = G.Hands[0].Random;
    for (int32 I = 0; I < 20; ++I)
        TestEqual(TEXT("Rank five mirror uses 70% and consumes one roll"), G.RollMirror(0),
            BattleRandom::Range(Expected, 1, HandRules::Scale) <= 7000);
    for (int32 Slot = 0; Slot < Equipment::EquippedCount; ++Slot) Set.SetRank(Slot, 1);
    Start();
    TestFalse(TEXT("Restoring the defaults clears GM on the next game"), G.GMUsed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZEquipmentCooldownTest, "ZGame.Landscape.Hand.EquipmentCooldown",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZEquipmentCooldownTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    using E = Equipment::EEffect;
    G.Loadouts[1].Ids[0] = int32(E::Frost);
    const int32 Map = G.MapFor(false);
    G.Start(Map, 901, true);
    for (int32 Side : {0, 1})
    {
        const auto& Loadout = G.Loadouts[Side];
        const int32 Slot = Loadout.Skill();
        const int32& Uses = (Side ? G.RedUses : G.Uses)[Slot];
        const int32& Ready = (Side ? G.RedReady : G.Ready)[Slot];
        const int32 Cooldown = BattleTime::FromSeconds(G.HandConfig.EquipmentRules[Loadout.Ids[0]].Params[3]);
        TestEqual(TEXT("Cooldown from the equipment table"), Cooldown, (Side ? 12 : 15) * BattleTime::Hz);
        for (int32 I = 0; I < 5; ++I)
        {
            G.Tick = I * Cooldown;
            TestTrue(TEXT("Cast on the ready frame with unlimited uses"),
                G.Cast(0, Side).IsEmpty() && Ready == G.Tick + Cooldown && Uses == INDEX_NONE);
            G.Tick = Ready - 1;
            TestTrue(TEXT("One frame early cannot cast or reset cooldown"),
                !G.Cast(0, Side).IsEmpty() && Ready == G.Tick + 1 && Uses == INDEX_NONE);
        }
    }
    FMatchSetup Previous;
    Previous.Capture(G, 901);
    Previous.ReplayRules = EReplayRules::Hand105;
    Previous.Deck[0].Append({2001, 2002});
    Previous.Deck[1].Append({1001, 1002});
    if (!Previous.Apply(G)) return false;
    G.Tick = 0;
    const int32 HornUses = int32(G.HandConfig.EquipmentRules[int32(E::Haste)].Params[3]);
    TestTrue(TEXT("Archived hand battles initialize and spend the old charges"),
        G.Uses[0] == HornUses && G.RedUses[2] == G.Skills[2]->GetIntegerField(TEXT("uses")) &&
        G.Cast(0).IsEmpty() && !G.Ready[0] && G.Uses[0] == HornUses - 1 &&
        G.Cast(0, 1).IsEmpty() && G.RedReady[2] > 0);
    G.Loadouts[0].Ids[0] = int32(E::Heal);
    G.Start(Map, 901, true);
    G.Tick = 0;
    TestTrue(TEXT("Healing codex retains its own charges and cooldown"),
        G.Uses[1] == 2 && G.Cast(0).IsEmpty() && G.Uses[1] == 1 && G.Ready[1] > 0 && !G.Cast(0).IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZEquipmentSetTest, "ZGame.Landscape.Hand.EquipmentSets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZEquipmentSetTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    using E = Equipment::EEffect;
    auto& Set = G.Loadouts[0];
    auto& H = G.Hands[0];
    const int32 Map = G.MapFor(false);
    auto Start = [&]()
    {
        G.Start(Map, 1234, true);
        G.RedAuto = false;
        G.Tick = 0;
    };
    TestFalse(TEXT("Passive only cannot occupy Q"), Set.Equip(0, int32(E::Income)));
    TestFalse(TEXT("Active only cannot occupy a passive"), Set.Equip(3, int32(E::DeathBook)));
    TestTrue(TEXT("Move reinforcement from passive to Q"), Set.Equip(0, int32(E::Draw)) &&
        Set.Valid() && Set.Ids[2] == INDEX_NONE && !Set.Has(E::Draw));
    Start();
    H.Elapsed = 12;
    TestEqual(TEXT("Active draw has no interval bonus"), G.DrawInterval(0), G.HandConfig.Interval + G.HandConfig.DrawBonus);
    TestTrue(TEXT("Immediate draw preserves progress and applies its own cooldown"),
        G.Cast(0).IsEmpty() && H.Count() == G.HandConfig.Opening + 1 && H.Elapsed == 12 &&
        G.Ready[0] == 5 * BattleTime::Hz && !G.Cast(0).IsEmpty());
    for (int32 I = H.Count(); I < G.HandConfig.TroopCapacity; ++I) G.DrawTroop(0);
    G.Tick = G.Ready[0];
    TestTrue(TEXT("Full hand does not spend cooldown"), !G.Cast(0).IsEmpty() && G.Ready[0] == G.Tick);
    TestTrue(TEXT("Move to third passive and restore horn"), Set.Equip(3, int32(E::Draw)) &&
        Set.Valid() && Set.Active() == E::Haste && Set.Has(E::Draw));
    Start();
    TestTrue(TEXT("Passive reduces interval only"), G.DrawInterval(0) == G.HandConfig.Interval &&
        G.Cast(0).IsEmpty() && H.Count() == G.HandConfig.Opening);
    Set = {{12, 1, 13, INDEX_NONE}};
    Start();
    TestTrue(TEXT("Purse grants gold on cast only"), G.Gold[0] == G.HandConfig.InitialGold && G.Cast(0).IsEmpty() &&
             G.Gold[0] == G.HandConfig.InitialGold + 30 && G.Ready[0] == 15 * BattleTime::Hz);
    const int32 Mine = G.Tiles[G.Castle[0]].Adjacent[0];
    G.Tiles[Mine].Terrain = 0;
    TestTrue(TEXT("Pick increases mine production"), G.GMBuild(0, Mine, ESite::Mine, 0).IsEmpty() &&
             G.Tiles[Mine].Income == G.Mines[0]->GetIntegerField(TEXT("goldPerSecond")) + 1);
    Set = {{0, 12, 16, 17}};
    Start();
    TestTrue(TEXT("Passive purse and complete Dawn bonus"), G.Gold[0] == G.HandConfig.InitialGold + 120 &&
        G.HasSet(0, Equipment::Dawn) && !G.HasSet(1, Equipment::Dawn) && G.Cast(0).IsEmpty() &&
        H.Count() == FMath::Min(G.HandConfig.TroopCapacity, G.HandConfig.Opening + G.HandConfig.DawnDraw) &&
        G.Haste == BattleTime::FromSeconds(G.HandConfig.EquipmentRules[int32(Equipment::EEffect::Haste)].Params[2]));
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Zombie = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (Guard < 0 || Zombie < 0) return false;
    Set = {{4, 14, 15, INDEX_NONE}};
    Start();
    const int32 Cell = G.Tiles[G.Castle[1]].Adjacent[0];
    G.Tiles[Cell].Terrain = 0;
    if (!G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
    TestTrue(TEXT("Frost Guard affects enemy troops and friendly castle"),
        G.Cast(0).IsEmpty() && G.Army.Last().Frost.Until == G.HandConfig.FrostGuardTicks &&
        G.Tiles[G.Castle[0]].HP > G.Tiles[G.Castle[1]].HP);
    for (int32 Stars : {-1, 0, 3})
    {
        Set = {{8, 9, 10, Stars < 0 ? INDEX_NONE : 11}};
        Start();
        TestTrue(TEXT("Death set checks all four members"), Set.Valid() && G.HasSet(0, Equipment::ZombieParty) == (Stars >= 0));
        TestTrue(TEXT("Race bonuses stay on undead"), G.HealthScale(0, 2) > 1 && G.HealthScale(0, 1) == 1 &&
            G.EquipmentMove(0, 2, 1) == 2 && (G.PowerScale(0, 2) > 1) == (Stars >= 0));
        H = {};
        if (Stars > 0)
        {
            H.Slots[0] = {1, Zombie, 1};
            H.Slots[1] = {2, Zombie, Stars};
        }
        G.Tiles[Cell].Terrain = 0;
        if (!G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
        G.Army.Last().HP = 50;
        TestTrue(TEXT("Death Book requires a target and reaches adjacent cells"), !G.Cast(0).IsEmpty() &&
            G.Cast(0, 0, G.Castle[1]).IsEmpty() && G.Army.Last().Infection.Active(0) && G.Army.Last().HP == 0);
        G.Step();
        TestTrue(TEXT("Only full set converts, using best currently held zombie or zero"),
            Stars < 0 ? G.Army.IsEmpty() : G.Army.Num() == 1 && G.Army[0].Side == 0 &&
            G.Army[0].Card == Zombie && G.Army[0].HandStars == Stars);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMirrorTest, "ZGame.Landscape.Hand.Mirror",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMirrorTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    auto& H = G.Hands[0];
    auto& Rules = G.HandConfig;
    const int32 Unit = G.Deck[0][0];
    auto Reset = [&]()
    {
        G.Start(G.MapFor(false), 118, true);
        G.RedAuto = false;
        G.Tick = 1;
        G.Gold[0] = 1000;
        H.MineCards.Reset();
        H.NextToken = 4;
        H.Slots[0] = {1, Unit, 5};
        Rules.MirrorChance = HandRules::Scale;
        return G.Tiles[G.Castle[0]].Adjacent[0];
    };
    const int32 Cell = Reset();
    const int32 RedSeed = G.Hands[1].Random.GetCurrentSeed();
    FRandomStream Expected = H.Random;
    const int32 Price = G.HandCost(0, 1);
    G.Gold[0] = Price - 1;
    TestTrue(TEXT("Failed plays and the unequipped side never roll"),
        !G.PlayCard(0, 1, Cell).IsEmpty() && H.Random.GetCurrentSeed() == Expected.GetCurrentSeed() &&
        !G.RollMirror(1) && G.Hands[1].Random.GetCurrentSeed() == RedSeed);
    G.Gold[0] = Price;
    BattleRandom::Range(Expected, 1, HandRules::Scale);
    TestTrue(TEXT("One roll, one price, one token, two matching advanced troops"),
        G.PlayCard(0, 1, Cell).IsEmpty() && G.Gold[0] == 0 && !H.Find(1) && H.Count() == 2 &&
        H.Random.GetCurrentSeed() == Expected.GetCurrentSeed() && G.Army.Num() == 2 &&
        G.Army[1].Card == Unit && G.Army[1].Cell == Cell && G.Army[1].Form == EUnitForm::Advanced &&
        G.Army[1].HandStars == 4 && H.MirroredAt == G.Tick);
    Reset();
    Rules.MirrorChance = 0;
    TestTrue(TEXT("Zero disables the repeat"), G.PlayCard(0, 1, Cell).IsEmpty() && G.Army.Num() == 1);
    Reset();
    Expected = H.Random;
    Rules.MirrorChance = BattleRandom::Range(Expected, 1, HandRules::Scale);
    TestTrue(TEXT("The last winning roll is included"), G.RollMirror(0));
    Rules.MirrorChance = BattleRandom::Range(Expected, 1, HandRules::Scale) - 1;
    TestFalse(TEXT("The next roll above the configured threshold loses"), G.RollMirror(0));
    Reset();
    G.Tiles[Cell].Count[0] = 4;
    TestTrue(TEXT("Mirror respects reservations and uses a legal neighbor"),
        G.PlayCard(0, 1, Cell).IsEmpty() && G.Tiles[Cell].Count[0] == 5 && G.Army.Num() == 2 &&
        G.Distance(G.Army.Last().Cell, Cell) == 1);
    Reset();
    H.AddMine(G.Tick);
    TestTrue(TEXT("Mirror spends one mine and no regular cards"), G.PlayCard(0, H.MineCards[0].Token, Cell).IsEmpty() &&
        !H.Mines() && H.Count() == 3 &&
        G.BuiltMines(0) == 2 && G.Gold[0] == 1000 - G.MineBuildPrice(0, 0));
    Reset();
    const int32 Tower = HandRules::TowerToken(1);
    H.TowerCredits[0] = H.TowerCredits[1] = 1;
    TestTrue(TEXT("Mirror cannot borrow a different kind's credit"), G.PlayCard(0, Tower, Cell).IsEmpty() &&
        G.TowerStatus(0, 1).KindCount == 1 && H.TowerCredits[1] == 1 && H.MirroredAt == INDEX_NONE);
    Reset();
    H.TowerCredits[0] = 2;
    TestTrue(TEXT("A mirrored tower spends a second matching credit but no extra gold"),
        G.PlayCard(0, Tower, Cell).IsEmpty() && !H.TowerCredits[0] && G.TowerStatus(0, 1).KindFull() &&
        G.Gold[0] == 1000 - G.HandCost(0, Tower));
    const int32 Copy = G.Tiles.IndexOfByPredicate([](const FTile& T)
        { return T.Site == ESite::Tower && !T.TowerState.SpentGold; });
    const int32 Balance = G.Gold[0];
    TestTrue(TEXT("The mirrored tower shares the construction time"),
        Copy >= 0 && G.TowerBuilding(G.Tiles[Copy]) && G.Tiles[Copy].BuiltTick == G.Tiles[Cell].BuiltTick);
    G.Tick += Rules.TowerBuildTicks;
    TestTrue(TEXT("The mirror has no resale value until upgraded"), Copy >= 0 && Copy != Cell &&
        G.TowerRefund(0, Copy) == 0 && G.Upgrade(0, Copy).IsEmpty() &&
        G.TowerRefund(0, Copy) == (Balance - G.Gold[0]) * 7 / 10);
    H.TowerCredits[1] = 2;
    const int32 Cannon = HandRules::TowerToken(2);
    const int32* Lot = G.Tiles[G.Castle[0]].Adjacent.FindByPredicate([&](int32 At) { return G.CanDrop(0, Cannon, At); });
    TestTrue(TEXT("Only one cannon fits under the total cap, even with two credits and guaranteed mirror"),
        Lot && G.PlayCard(0, Cannon, *Lot).IsEmpty() && G.TowerStatus(0, 2).KindCount == 1 &&
        G.TowerStatus(0).TotalFull() && H.TowerCredits[1] == 1);
    Reset();
    Rules.MineQuota.Limit = 2;
    H.AddMine(G.Tick);
    H.AddMine(G.Tick);
    TestTrue(TEXT("A mirror cannot displace another held mine"),
        G.PlayCard(0, H.MineCards[0].Token, Cell).IsEmpty() && H.Mines() == 1 && G.BuiltMines(0) == 1);
    auto Prepare = [&](int32 Id)
    {
        Reset();
        const int32 Kind = Rules.Specials.IndexOfByPredicate([Id](const FSpecialCard& C) { return C.Id == Id; });
        if (Kind < 0) return false;
        G.SpecialPool = {Kind};
        H.Slots[0] = {};
        H.Slots[Rules.TroopCapacity] = {1, INDEX_NONE, 0, G.Tick, false, Kind};
        H.Slots[1] = {2, Unit, 2};
        H.Slots[2] = {3, Unit, 1};
        return true;
    };
    if (!Prepare(11)) return false;
    const int32 Seed = H.Random.GetCurrentSeed();
    TestTrue(TEXT("Merging never rolls, but deploying a combined camp mirrors its stars"),
        G.MergeCards(0, 1, 2).IsEmpty() && H.Random.GetCurrentSeed() == Seed &&
        G.PlayCard(0, H.Slots[1].Token, Cell).IsEmpty() && G.Tiles[Cell].TemporaryCamp() &&
        G.Tiles[Cell].Adjacent.ContainsByPredicate([&](int32 I) { return G.Tiles[I].TemporaryCamp() &&
            G.Tiles[I].CampStars == 2 && G.Tiles[I].Card == Unit; }));
    if (!Prepare(1)) return false;
    TestTrue(TEXT("A targeted upgrade applies twice to the same slot"),
        G.UseSpecial(0, 1, 2).IsEmpty() && H.Slots[1].Level == 4 && H.Slots[2].Level == 1 && !H.Find(1));
    if (!Prepare(1)) return false;
    H.Slots[1].Level = 4;
    TestTrue(TEXT("A repeat cannot upgrade beyond breakthrough"),
        G.UseSpecial(0, 1, 2).IsEmpty() && H.Slots[1].Level == 5 && H.NextToken == 5);
    if (!Prepare(3)) return false;
    H.Slots[1] = {2, G.Deck[0][6], 4};
    H.Slots[2] = {3, G.Deck[0][7], 0};
    Expected = H.Random;
    BattleRandom::Range(Expected, 1, HandRules::Scale);
    TestTrue(TEXT("One roll for the entire group, skip newly advanced targets on the second pass"),
        G.UseSpecial(0, 1).IsEmpty() && H.Slots[1].Advanced() && H.Slots[2].Level == 2 &&
        H.NextToken == 7 && H.Random.GetCurrentSeed() == Expected.GetCurrentSeed());
    if (!Prepare(7)) return false;
    H.Slots[1].Level = HandRules::Breakthrough;
    TestTrue(TEXT("Mirrored copy keeps breakthrough on both copies and the original"),
        G.UseSpecial(0, 1, 2).IsEmpty() && H.Count() == 4 && H.Slots[0].Card == Unit && H.Slots[3].Card == Unit &&
        H.Slots[0].Advanced() && H.Slots[1].Advanced() && H.Slots[3].Advanced() &&
        H.Slots[0].Token != H.Slots[3].Token && H.Find(2) && !H.Find(1));
    for (int32 Free : {0, 1})
    {
        if (!Prepare(7)) return false;
        // Leave one space for the original copy, and optionally a second for Mirror.
        for (int32 I = 3; I < Rules.TroopCapacity - Free; ++I)
            H.Slots[I] = {H.NextToken++, Unit};
        H.Elapsed = Free * 17;
        TestTrue(TEXT("Only an empty slot can be filled and the full hand has no banked progress"),
            G.UseSpecial(0, 1, 2).IsEmpty() && H.Count() == Rules.TroopCapacity && !H.Elapsed &&
            (H.MirroredAt == G.Tick) == (Free == 1));
    }
    if (!Prepare(4)) return false;
    TestTrue(TEXT("Summon independently draws two results"),
        G.UseSpecial(0, 1).IsEmpty() && H.Count() == 4 && H.Slots[0].IsTroop() && H.Slots[3].IsTroop());
    for (int32 Level : {2, HandRules::Breakthrough})
    {
        if (!Prepare(8)) return false;
        H.Slots[1].Level = Level;
        TestTrue(TEXT("Mirrored Midas preserves stars or breakthrough on both results"),
            G.UseSpecial(0, 1, 2).IsEmpty() && H.Slots[0].Level == Level && H.Slots[1].Level == Level &&
            G.Cards[H.Slots[0].Card].Rank == 4 && G.Cards[H.Slots[1].Card].Rank == 4);
    }
    if (!Prepare(9)) return false;
    TestTrue(TEXT("Two volleys from one card"), G.UseSpecial(0, 1).IsEmpty() &&
        G.Meteors.Num() == Rules.Specials[G.SpecialPool[0]].Shots * 2 && !H.Find(1));
    if (!Prepare(10) || !G.GMSpawn(0, Cell, Unit, false).IsEmpty()) return false;
    TestTrue(TEXT("With only allies, discard without snow or a mirror roll"), !G.UseSpecial(0, 1).IsEmpty() &&
        !H.Find(1) && !G.Army[0].Frost.Frozen(G.Tick) && G.SnowEnd == INDEX_NONE &&
        H.Random.GetCurrentSeed() == Seed && H.MirroredAt == INDEX_NONE);
    if (!Prepare(10) || !G.GMSpawn(1, Cell, Unit, false).IsEmpty() ||
        !G.GMSpawn(0, Cell, Unit, false).IsEmpty()) return false;
    TestTrue(TEXT("Mirrored freeze extends only enemy frost"),
        G.UseSpecial(0, 1).IsEmpty() && G.Army[0].Frost.Until == G.Tick + Rules.Specials[G.SpecialPool[0]].FreezeTicks * 2 &&
        !G.Army[1].Frost.Frozen(G.Tick));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandReplayTest, "ZGame.Landscape.Hand.Replay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    FMatchSession Match, Replay;
    constexpr int32 Seed = 314;
    Live.Loadouts[0] = {{4, 5, 7, INDEX_NONE}};
    Live.Loadouts[1] = {{0, 13, 2, INDEX_NONE}};
    Live.Start(Live.MapFor(true), Seed, true);
    // Let the player fill their opening hand without the enemy occupying the test cells.
    Live.RedAuto = false;
    Match.Begin(Live, Seed);
    while (Live.Hands[0].FreeSlot(Live.HandConfig) >= 0 && Live.Winner == -2)
        if (!Match.Step(Live)) return false;
    auto& H = Live.Hands[0];
    int32 Expected = 0;
    const int32 Mine = H.Mines() ? H.MineCards[0].Token : INDEX_NONE;
    if (!TestTrue(TEXT("Sample includes a mine card"), Mine > 0)) return false;
    for (const auto& A : H.Slots)
        for (const auto& B : H.Slots)
            if (A.CanMerge(B) && Match.Tape.Inputs.IsEmpty())
            {
                Expected = FMath::Min(5, Live.HandConfig.MergeSum(A.Level, B.Level));
                Match.Submit(Live, 0, {EMatchOp::MergeCards, A.Token, B.Token});
            }
    if (!TestTrue(TEXT("Sample has a pair"), !Match.Tape.Inputs.IsEmpty()) || !Match.Step(Live)) return false;
    TestEqual(TEXT("Merge submitted"), H.PoolCount(Live.HandConfig, false), Live.HandConfig.TroopCapacity - 1);
    TestTrue(TEXT("Record equipped active"), Match.Submit(Live, 0, {EMatchOp::Cast, 0}));
    const auto& Ring = Live.Tiles[Live.Castle[0]].Adjacent;
    Match.Submit(Live, 0, {EMatchOp::PlayCard, H.NextToken - 1, Ring[0]});
    TestFalse(TEXT("Reject former permanent token"), Match.Submit(Live, 0, {EMatchOp::PlayCard, 0, Ring[1]}));
    Match.Submit(Live, 0, {EMatchOp::PlayCard, Mine, Ring[1]});
    Match.Submit(Live, 0, {EMatchOp::Auto, 1});
    Match.Submit(Live, 1, {EMatchOp::Auto, 1});
    Match.Step(Live);
    TestTrue(TEXT("Recorded mine order consumed its token"), Live.Tiles[Ring[1]].Site == ESite::Mine && !H.Find(Mine));
    TestTrue(TEXT("Merged soldier deployed"), Live.Army.ContainsByPredicate(
        [Expected](const FSoldier& U) { return U.Side == 0 && U.HandStars == FMath::Min(4, Expected) &&
            (U.Form == EUnitForm::Advanced) == (Expected == 5); }));
    while (Live.Winner == -2 && Live.Tick < BattleTime::Limit) Match.Step(Live);
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Hand-"), TEXT(".zrp"));
    FMatchTape Tape;
    const bool Loaded = Match.Tape.Save(Path) && Tape.Load(Path, View);
    IFileManager::Get().Delete(*Path);
    if (!Loaded || !Replay.Replay(View, MoveTemp(Tape))) return false;
    TestTrue(TEXT("Replay restores equipment"), View.Loadouts[0].Skill() == 2 &&
             View.Loadouts[0].Has(Equipment::EEffect::Fortify) && View.Loadouts[0].Has(Equipment::EEffect::Mirror) &&
             View.Loadouts[1].Has(Equipment::EEffect::Pick));
    while (View.Winner == -2 && Replay.Step(View)) {}
    TestTrue(TEXT("Hands, star rolls, AI and game result replay exactly"),
        View.HandMode && Replay.Error.IsEmpty() && View.StateHash() == Live.StateHash() && Live.Winner != -2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerHandTest, "ZGame.Landscape.Hand.Towers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerHandTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    auto& H = G.Hands[0];
    if (!TestTrue(TEXT("Default three towers"), G.ValidTowers(FTowerLoadout{}) && G.TowerRoutes.Num() >= 3))
        return false;
    TestFalse(TEXT("Duplicate tower kinds rejected"), G.ValidTowers(FTowerLoadout{{1, 1, 3}}));
    TestFalse(TEXT("Unknown tower kinds rejected"), G.ValidTowers(FTowerLoadout{{1, 2, 256}}));
    for (int32 Seed = 0; Seed < 24; ++Seed)
    {
        G.Start(Map, Seed, true);
        G.RedAuto = false;
        G.Tick = 0;
        for (int32 I = 0; I < G.DrawInterval(0); ++I) G.Step();
        for (const auto& C : H.Slots)
            if (C.Token > 0 && (!HandRules::Drawn(C.Token) ||
                (C.IsSpecial() ? !G.SpecialPool.Contains(C.Special) : !G.Deck[0].Contains(C.Card))))
                return false;
    }
    for (const auto& Route : G.TowerRoutes)
    {
        const int32 Kind = Route.Kind, Token = HandRules::TowerToken(Kind);
        G.Start(Map, 817, true);
        G.RedAuto = false;
        G.Tick = 0;
        const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
        auto& Tile = G.Tiles[At];
        const auto Original = Tile;
        H.TowerCredits[0] = 1;
        const uint32 Before = G.StateHash();
        TestFalse(TEXT("Permanent cards cannot be merged"), G.MergeCards(0, Token, Token).IsEmpty());
        TestFalse(TEXT("Tower with soldier rejected"), G.MergeCards(0, Token, H.Slots[0].Token).IsEmpty());
        TestEqual(TEXT("Rejected merges do not change state"), G.StateHash(), Before);
        G.TowerSets[0] = {{0, 0, 0}};
        TestFalse(TEXT("Unequipped tower blocked"), G.CanDrop(0, Token, At));
        G.TowerSets[0] = {{Kind, 0, 0}};
        TestTrue(TEXT("Can build on owned home land"), G.CanDrop(0, Token, At));
        // Reservations and recapturing territory apply to recorded hex battles.
        const auto LiveRules = G.ReplayRules;
        G.ReplayRules = EReplayRules::Hand131Building68;
        Tile.Count[1] = 1;
        TestFalse(TEXT("Enemy reservation blocks construction"), G.CanDrop(0, Token, At));
        Tile.Count[1] = 0;
        Tile.Count[0] = 1;
        TestFalse(TEXT("Friendly reservation blocks construction"), G.CanDrop(0, Token, At));
        Tile.Count[0] = 0;
        G.HandConfig.CapturedTowerKinds.Reset();
        Tile.Side = 1;
        TestTrue(TEXT("Every equipped kind can reclaim a lost home tile"), G.CanDrop(0, Token, At));
        Tile.InitialSide = 1;
        Tile.Side = 0;
        TestFalse(TEXT("Captured tile blocked by default"), G.CanDrop(0, Token, At));
        H.AddMine(G.Tick);
        TestTrue(TEXT("Mining rules are independent"), G.CanDrop(0, H.MineCards[0].Token, At));
        G.HandConfig.CapturedTowerKinds.Add(Kind == 1 ? 2 : 1);
        TestFalse(TEXT("Permission does not transfer to a different kind"), G.CanDrop(0, Token, At));
        G.HandConfig.CapturedTowerKinds.Add(Kind);
        TestTrue(TEXT("Per-kind opt-in on captured land"), G.CanDrop(0, Token, At));
        Tile.Side = 1;
        TestFalse(TEXT("Enemy-controlled land remains blocked"), G.CanDrop(0, Token, At));
        Tile.Side = 0;
        Tile.Terrain = 102;
        TestFalse(TEXT("Terrain remains blocked"), G.CanDrop(0, Token, At));
        G.ReplayRules = LiveRules;
        Tile = Original;
        const int32 Price = FMath::DivideAndRoundUp(G.Towers[Route.Base]->GetIntegerField(TEXT("price")) * 8, 10);
        TestEqual(TEXT("Every tower family receives the human build discount"), G.HandCost(0, Token), Price);
        G.Gold[0] = Price - 1;
        TestTrue(TEXT("No charge on insufficient funds"), !G.PlayCard(0, Token, At).IsEmpty() &&
            G.Gold[0] == Price - 1 && Tile.Site == ESite::Empty);
        G.Gold[0] = 50000;
        const auto OldHand = H;
        for (int32 Branch = 1; Branch <= Route.Branches.Num(); ++Branch)
        {
            Tile = Original;
            H.TowerCredits[0] = 1;
            const int32 Gold = G.Gold[0];
            TestTrue(TEXT("Reusable tower always builds level one"), G.PlayCard(0, Token, At).IsEmpty() &&
                G.Gold[0] == Gold - Price && Tile.Site == ESite::Tower && Tile.Tower == Route.Base && Tile.Level == 1);
            TestFalse(TEXT("No double build"), G.PlayCard(0, Token, At).IsEmpty());
            G.Tick += G.TowerBuildDuration(Tile);
            TestFalse(TEXT("Cannot skip to branch"), G.Upgrade(0, At, Branch).IsEmpty());
            for (int32 Step : {Route.Second, Route.Third, Route.Branches[Branch - 1]})
            {
                const int32 Coins = G.Gold[0];
                TestTrue(TEXT("Follow tower prerequisites and charge for each step"),
                    G.Upgrade(0, At, Tile.Level == 3 ? Branch : 0).IsEmpty() && Tile.Tower == Step &&
                    G.Gold[0] == Coins - G.Towers[Step]->GetIntegerField(TEXT("price")));
            }
            TestFalse(TEXT("Final branch locked"), G.Upgrade(0, At, Branch == 1 ? 2 : 1).IsEmpty());
            const int32 Paid = Gold - G.Gold[0];
            TestTrue(TEXT("Every final branch refunds 70 percent of its entire route"),
                G.TowerRefund(0, At) == Paid * 7 / 10 && G.SellTower(0, At, Tile.TowerState.SaleToken).IsEmpty() &&
                G.Gold[0] == Gold - Paid + Paid * 7 / 10 && Tile.Site == ESite::Empty);
        }
        TestTrue(TEXT("Towers never consume a draw slot or reset progress"), H.Count() == OldHand.Count() &&
            H.NextToken == OldHand.NextToken && H.Elapsed == OldHand.Elapsed &&
            H.Random.GetCurrentSeed() == OldHand.Random.GetCurrentSeed());
    }
    // A fourth family may be non-contiguous and its rows may be interleaved.
    const auto Source = G.TowerRoutes[0];
    const int32 Extra = 254;
    if (G.TowerRoot(Extra) < 0)
    {
        for (int32 I : {Source.Branches[1], Source.Second, Source.Base, Source.Third, Source.Branches[0]})
        {
            auto Row = MakeShared<FJsonObject>();
            Row->Values = G.Towers[I]->Values;
            const int32 Level = Row->GetIntegerField(TEXT("level"));
            Row->SetNumberField(TEXT("kind"), Extra);
            Row->SetNumberField(TEXT("id"), Extra * 100 + Level * 10 + Row->GetIntegerField(TEXT("branch")));
            Row->SetNumberField(TEXT("prereq"), Level == 1 ? 0 : Extra * 100 + (Level - 1) * 10);
            G.Towers.Add(Row);
        }
        TestTrue(TEXT("Extra tower routes can be selected"), G.LoadTowerRoutes() &&
            G.ValidTowers(FTowerLoadout{{Extra, 3, 1}}) && G.TowerRoutes.Num() >= 4);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerSaleTest, "ZGame.Landscape.TowerSale",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerSaleTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.CastleRaces[1] = ECastleRace::Undead; // Compare full-price hand and legacy tower sales.
    for (bool Hand : {false, true})
    {
        G.Start(G.MapFor(false), 817, Hand);
        G.Tick = 0;
        G.RedAuto = false;
        const int32 Side = Hand ? 1 : 0;
        const int32 Cell = G.Tiles[G.Castle[Side]].Adjacent[0];
        auto& T = G.Tiles[Cell];
        auto& Gold = G.Gold[Side];
        Gold = 1000;
        if (Hand) G.Hands[Side].TowerCredits[2] = 2;
        else T.Marker = 1;
        auto Build = [&]()
        {
            return Hand ? G.PlayCard(Side, HandRules::TowerToken(3), Cell) : G.Build(Side, Cell, G.TowerRoot(3));
        };
        if (!TestTrue(TEXT("Build the mage tower"), Build().IsEmpty())) return false;
        const int32 First = T.TowerState.SaleToken;
        TestTrue(TEXT("A sale requires a valid cell and quote in either mode"),
            FMatchInput{EMatchOp::SellTower, Cell, First}.AllowedInMode(Hand) &&
            !FMatchInput{EMatchOp::SellTower, Cell, 0}.Valid(G, G.Tiles.Num()) &&
            !FMatchInput{EMatchOp::SellTower, G.Tiles.Num(), First}.Valid(G, G.Tiles.Num()));
        G.Tick = -1;
        TestFalse(TEXT("No sale before battle"), G.SellTower(Side, Cell, First).IsEmpty());
        G.Tick = 0;
        G.Winner = Side;
        TestFalse(TEXT("No sale after victory"), G.SellTower(Side, Cell, First).IsEmpty());
        G.Winner = -2;
        const uint32 Built = G.StateHash();
        ++T.TowerState.SpentGold;
        TestNotEqual(TEXT("The cost basis is synchronized"), G.StateHash(), Built);
        --T.TowerState.SpentGold;
        TestTrue(TEXT("Only the owner may sell a live tower during battle"),
            !G.SellTower(1 - Side, Cell, First).IsEmpty() && !G.SellTower(Side, G.Castle[Side], First).IsEmpty() &&
            !G.SellTower(Side, INDEX_NONE, First).IsEmpty() && G.StateHash() == Built);
        T.HP = 0;
        TestFalse(TEXT("No sale after lethal damage"), G.SellTower(Side, Cell, First).IsEmpty());
        T.HP = 1;
        G.Tick += G.TowerBuildDuration(T);
        if (!G.Upgrade(Side, Cell).IsEmpty()) return false;
        // 125 + 65 refunds 133, whereas rounding each payment separately would lose one gold.
        const int32 Current = T.TowerState.SaleToken;
        TestTrue(TEXT("The new quote includes both payments and ignores damage"),
            !G.SellTower(Side, Cell, First).IsEmpty() && Gold == 810 && G.TowerRefund(Side, Cell) == 133);
        TestTrue(TEXT("Rejected sales produce no coins"), G.TowerSales.IsEmpty());
        if (!TestTrue(TEXT("Sell once, leave the land intact, keep the original build rules"),
            G.SellTower(Side, Cell, Current).IsEmpty() && Gold == 943 && T.Site == ESite::Empty && !T.Ruin &&
            T.Side == Side && !T.TowerState.SpentGold && T.BuiltTick == INDEX_NONE &&
            (Hand ? G.TowerStatus(Side, 3).Available == 1 && !G.TowerStatus(Side).TotalCount : T.Marker == 1))) return false;
        TestTrue(TEXT("Duplicate orders cannot sell a replacement even on the same tick"),
            !G.SellTower(Side, Cell, Current).IsEmpty() && Build().IsEmpty() &&
            !G.SellTower(Side, Cell, Current).IsEmpty() && T.Site == ESite::Tower && Gold == 818);
        TestTrue(TEXT("The sale survives rebuilding at the same cell without duplicating"),
            G.TowerSales.Num() == 1 && G.TowerSales[0].Cell == Cell && G.TowerSales[0].Side == Side &&
            G.TowerSales[0].Gold == 133 && G.TowerSales[0].StartMs == G.Tick * BattleTime::Ms);
        if (Hand) G.Hands[Side].Debt = 50;
        TestTrue(TEXT("An odd refund rounds down once and follows the usual loan repayment"),
            G.TowerRefund(Side, Cell) == 87 && G.SellTower(Side, Cell, T.TowerState.SaleToken).IsEmpty() &&
            (Hand ? Gold == 862 && G.Hands[Side].Debt == 7 : Gold == 905));
        TestTrue(TEXT("The number uses the credited amount after debt repayment"),
            G.TowerSales.Num() == 2 && G.TowerSales.Last().Gold == (Hand ? 44 : 87));
        TestTrue(TEXT("A free tower gives no coin burst"), G.GMBuild(Side, Cell, ESite::Tower, G.TowerRoot(3)).IsEmpty() &&
            G.SellTower(Side, Cell, T.TowerState.SaleToken).IsEmpty() && G.TowerSales.Num() == 2);
        for (int32 Ms = 0; Ms < FTowerSale::LifetimeMs; Ms += BattleTime::Ms) G.Step();
        TestTrue(TEXT("The sale animation expires on battle time"), G.TowerSales.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerLimitTest, "ZGame.Landscape.Hand.TowerLimits",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerLimitTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    G.Start(Map, 817, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.Gold[0] = G.Gold[1] = 50000;
    const int32 Arrow = HandRules::TowerToken(1), Cannon = HandRules::TowerToken(2);
    const auto& Ring = G.Tiles[G.Castle[0]].Adjacent;
    const int32 First = Ring[0], Second = Ring[1], Third = Ring[2];
    const int32 Opposite = G.Tiles[G.Castle[1]].Adjacent[0];
    const int32 Mage = HandRules::TowerToken(3);
    auto& Credits = G.Hands[0].TowerCredits;
    const int32 Interval = G.HandConfig.TowerQuota.Interval;
    TestTrue(TEXT("Each route starts empty and refreshes every ten seconds, with three towers in total"),
        !G.HandConfig.TowerQuota.Opening && Interval == 10 * BattleTime::Hz &&
        G.HandConfig.TowerQuota.Limit == 3 && !G.CanDrop(0, Arrow, First));
    for (const auto& Route : G.TowerRoutes)
        TestEqual(TEXT("Each configured route defaults to two towers"), G.TowerStatus(0, Route.Kind).KindLimit, 2);
    while (G.Tick < Interval - 1) G.Step();
    TestTrue(TEXT("Only GM can build before the first refill"),
        !G.PlayCard(0, Cannon, First).IsEmpty() && !G.GMUsed &&
        G.GMBuild(0, Ring[3], ESite::Tower, G.TowerRoot(1)).IsEmpty() && G.GMUsed &&
        !G.TowerStatus(0).TotalCount && !G.CanDrop(0, Arrow, First));
    G.Step();
    const uint32 Unspent = G.StateHash();
    for (int32& Balance : Credits)
    {
        --Balance;
        TestNotEqual(TEXT("Each individual balance participates in frame checks"), G.StateHash(), Unspent);
        ++Balance;
    }
    TestTrue(TEXT("Both sides can use their first arrow credit independently"),
        G.PlayCard(0, Arrow, First).IsEmpty() && G.PlayCard(1, Arrow, Opposite).IsEmpty() &&
        !G.CanDrop(0, Arrow, Second) && G.CanDrop(0, Cannon, Second) && G.CanDrop(0, Mage, Second));
    while (G.TowerBuilding(G.Tiles[First]) && G.Winner == -2) G.Step();
    TestTrue(TEXT("An upgraded branch still counts as one arrow tower"),
        G.Upgrade(0, First).IsEmpty() && G.Upgrade(0, First).IsEmpty() && G.Upgrade(0, First, 2).IsEmpty() &&
        G.TowerStatus(0, 1).KindCount == 1 && !G.TowerStatus(0, 2).KindCount);
    while (G.Tick < 3 * Interval) G.Step();
    TestTrue(TEXT("Credits stop accumulating independently at each route's cap"),
        Credits[0] == 1 && Credits[1] == 2 && Credits[2] == 2 && G.PlayCard(0, Arrow, Second).IsEmpty());
    const uint32 Two = G.StateHash();
    TestTrue(TEXT("Reject a third arrow without spending, leaving room for one cannon"),
        G.TowerStatus(0, 1).KindFull() && !G.CanDrop(0, Arrow, Third) &&
        G.PlayCard(0, Arrow, Third).Contains(TEXT("该塔种已达上限")) && G.StateHash() == Two &&
        G.TowerStatus(0, 2).Available == 1 && G.PlayCard(0, Cannon, Third).IsEmpty());
    G.HandConfig.CapturedTowerKinds.Add(1);
    G.HandConfig.CapturedTowerKinds.Add(3);
    const int32 Captured = G.Tiles[G.Castle[1]].Adjacent[1];
    G.Capture(Captured, 0);
    TestFalse(TEXT("Ordinary towers cannot use the portal's enemy deployment exception"), G.CanDrop(0, Mage, Captured));
    const uint32 Full = G.StateHash();
    TestTrue(TEXT("Two arrows plus one cannon block a fourth tower even on a free home tile"),
        G.TowerStatus(0).TotalFull() && G.TowerStatus(0, 2).UpgradeCell == INDEX_NONE &&
        !G.CanDrop(0, Mage, Ring[5]) && G.PlayCard(0, Mage, Ring[5]).Contains(TEXT("总上限")) &&
        G.StateHash() == Full);
    TestTrue(TEXT("GM towers and their upgrades do not occupy either cap"),
        G.GMBuild(0, Ring[4], ESite::Tower, G.TowerRoot(1)).IsEmpty() && G.Upgrade(0, Ring[4]).IsEmpty() &&
        G.TowerStatus(0, 1).KindCount == 2 && G.TowerStatus(0).TotalCount == 3);
    G.Tiles[First].HP = 0;
    G.Step();
    TestTrue(TEXT("Destruction frees total room, but does not refund an arrow credit"),
        G.Tiles[First].Ruin && G.TowerStatus(0, 1).KindCount == 1 && !G.CanDrop(0, Arrow, First) &&
        G.CanDrop(0, Mage, First) && !G.CanDrop(0, Mage, Captured));
    // Archived captured-land rules retain the same balances and limits.
    G.ReplayRules = EReplayRules::Hand131Building68;
    G.Capture(Captured, 0);
    TestTrue(TEXT("Only a credited tower can use captured land in old recordings"),
        !G.CanDrop(0, Arrow, Captured) && G.CanDrop(0, Mage, Captured));
    while (G.Tick < 4 * Interval) G.Step();
    TestTrue(TEXT("Captured land uses the same route balance and total"),
        Credits[0] == 1 && G.PlayCard(0, Arrow, Captured).IsEmpty() && !G.CanDrop(0, Mage, First));
    TestTrue(TEXT("Selling frees a place immediately for another kind with unused credits"),
        G.SellTower(0, Captured, G.Tiles[Captured].TowerState.SaleToken).IsEmpty() &&
        !G.CanDrop(0, Arrow, Captured) && G.PlayCard(0, Mage, Captured).IsEmpty() &&
        G.TowerStatus(0, 3).KindCount == 1 && G.TowerStatus(0).TotalFull());

    G.HandConfig.TowerQuota = {1, BattleTime::Hz, 2};
    G.HandConfig.TowerKindLimits[2] = 1;
    G.TowerSets[0] = {{2, 0, 1}};
    G.Start(Map, 818, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.Gold[0] = 50000;
    TestTrue(TEXT("A new match applies custom caps by kind even with reordered and empty slots"),
        !G.TowerStatus(0).TotalCount && G.TowerStatus(0, 1).Available == 1 &&
        G.PlayCard(0, Cannon, First).IsEmpty() && G.TowerStatus(0, 2).KindFull() &&
        !G.CanDrop(0, Cannon, Second) && G.PlayCard(0, Arrow, Second).IsEmpty() &&
        G.TowerStatus(0).TotalFull() && !G.TowerStatus(0, 1).KindFull());
    for (int32 I = 0; I < BattleTime::Hz; ++I) G.Step();
    TestTrue(TEXT("Each balance refreshes independently while the board is full"),
        !Credits[0] && Credits[2] == 1 && !G.CanDrop(0, Arrow, Third));

    G.TowerSets[0] = {{1, 0, 0}};
    G.HandConfig.TowerQuota.Limit = 3;
    G.Start(Map, 819, true);
    G.Auto = true;
    G.RedAuto = false;
    G.Gold[0] = 50000;
    G.Hands[0] = {};
    Credits[0] = 1;
    G.HandConfig.Interval = 20 * BattleTime::Hz;
    G.Tick = 0;
    if (!G.GMSpawn(0, First, G.Deck[0][0], false).IsEmpty()) return false;
    while (G.Tick < 10 * BattleTime::Hz + G.HandConfig.TowerBuildTicks && G.Winner == -2) G.Step();
    const auto Status = G.TowerStatus(0, 1);
    TestTrue(TEXT("Computer upgrades two towers and respects the kind limit with room for a third"),
             Status.KindFull() && !Status.TotalFull() && Status.KindCount == 2 && Status.UpgradeCell == INDEX_NONE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerConstructionTest, "ZGame.Landscape.Hand.TowerConstruction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerConstructionTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false), Mage = HandRules::TowerToken(3);
    const int32 Duration = G.HandConfig.TowerBuildTicks;
    TestEqual(TEXT("Default construction is five seconds"), Duration, 5 * BattleTime::Hz);
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.Tick = 0;
    const int32 Cell = G.Cols / 2 - 1;
    for (int32 Side : {0, 1})
    {
        G.Gold[Side] = 1000;
        G.Hands[Side].TowerCredits[2] = 1;
        if (!G.PlayCard(Side, Mage, Cell + Side).IsEmpty()) return false;
    }
    auto& Left = G.Tiles[Cell];
    const auto& Right = G.Tiles[Cell + 1];
    TestTrue(TEXT("Placement reserves the lot and credit immediately"),
        G.TowerBuildProgress(Left, 0) == 0 && G.TowerStatus(0, 3).KindCount == 1 &&
        !G.Hands[0].TowerCredits[2] && !G.CanDrop(0, Mage, Cell) && G.TowerStatus(0, 3).UpgradeCell < 0);
    while (G.Tick < Duration / 2) G.Step();
    TestEqual(TEXT("Halfway in simulation time"), G.TowerBuildProgress(Left, 0), .5f);
    while (G.Tick < Duration - 1) G.Step();
    const uint32 Before = G.StateHash();
    TestTrue(TEXT("No fire, aura or early upgrade on the last construction tick"),
        G.TowerBuilding(Left) && G.TowerAuraRadius(Left) < 0 && G.TowerCues.IsEmpty() &&
        Left.HP == Left.MaxHP && Right.HP == Right.MaxHP && !G.Upgrade(0, Cell).IsEmpty() && Before == G.StateHash());
    G.Step();
    TestTrue(TEXT("Both towers fire, enable auras and unlock upgrades on completion"),
        !G.TowerBuilding(Left) && G.TowerBuildProgress(Left, 0) == 1 && G.TowerAuraRadius(Left) >= 0 &&
        Left.HP < Left.MaxHP && Right.HP < Right.MaxHP && G.TowerStatus(0, 3).UpgradeCell == Cell &&
        G.Upgrade(0, Cell).IsEmpty());

    for (auto Rules : {EReplayRules::Current, EReplayRules::Hand115})
    {
        G.Start(Map, 47, true, Rules);
        G.Tick = 1;
        G.RedAuto = false;
        G.Gold[0] = 1000;
        G.Hands[0].TowerCredits[2] = 2;
        G.HandConfig.TowerBuildTicks = 3;
        if (!G.PlayCard(0, Mage, Cell).IsEmpty()) return false;
        if (Rules == EReplayRules::Hand115)
        {
            TestTrue(TEXT("Rule 115 retains instant construction and the current bow bonus"),
                !G.TowerBuilding(G.Tiles[Cell]) && !G.LegacyCourageBow() && G.Upgrade(0, Cell).IsEmpty());
            continue;
        }
        G.Step();
        G.Step();
        TestTrue(TEXT("A custom delay is independent of tower credit refresh"), G.TowerBuilding(G.Tiles[Cell]));
        G.Step();
        TestFalse(TEXT("Custom three-tick timer completes"), G.TowerBuilding(G.Tiles[Cell]));
        G.HandConfig.TowerBuildTicks = 0;
        TestTrue(TEXT("Zero disables construction"), G.PlayCard(0, Mage, Cell - 1).IsEmpty() &&
            !G.TowerBuilding(G.Tiles[Cell - 1]) && G.Upgrade(0, Cell - 1).IsEmpty());
    }
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.HandConfig.TowerBuildTicks = Duration;
    G.Gold[0] = 1000;
    G.Hands[0].TowerCredits[2] = 2;
    const int32 Cannon = G.NextTower(G.NextTower(G.TowerRoot(2), 0), 0);
    if (!G.GMBuild(1, Cell + 1, ESite::Tower, Cannon).IsEmpty() ||
        !G.PlayCard(0, Mage, Cell).IsEmpty()) return false;
    auto& Site = G.Tiles[Cell];
    G.Step();
    TestTrue(TEXT("Active towers can damage the construction site"), G.TowerBuilding(Site) && Site.HP < Site.MaxHP);
    while (G.Tick < Duration && Site.Site == ESite::Tower && G.Winner == -2) G.Step();
    TestTrue(TEXT("Enemy fire destroys the site before completion and frees the slot"),
        G.Tick < Duration && Site.Site == ESite::Empty && Site.Ruin && !G.TowerBuilding(Site) &&
        !G.TowerStatus(0).TotalCount && !G.TowerCues.ContainsByPredicate(
            [Cell](const FTowerCue& Cue) { return Cue.From == Cell; }));
    TestTrue(TEXT("Replacement starts at zero with its own health"),
        G.PlayCard(0, Mage, Cell).IsEmpty() && G.TowerBuildProgress(Site, 0) == 0 && Site.HP == Site.MaxHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerUnderAttackTest, "ZGame.Landscape.Hand.TowerUnderAttack",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerUnderAttackTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    for (int32 Side : {0, 1})
    for (int32 Id : {1001, 1003})
    {
        G.Start(G.MapFor(false), 47, true);
        G.RedAuto = false;
        G.Tick = 0;
        const int32 Cell = G.Cols / 2 - 1 + Side;
        const int32 From = Cell + (Side ? -1 : 1) * (Id == 1001 ? 1 : 2);
        const int32 Card = G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
        G.Gold[Side] = 1000;
        G.Hands[Side].TowerCredits[1] = 1;
        if (!G.PlayCard(Side, HandRules::TowerToken(2), Cell).IsEmpty() ||
            !G.GMSpawn(1 - Side, From, Card, false).IsEmpty()) return false;
        const auto& Site = G.Tiles[Cell];
        G.Army[0].HandStars = 0;
        const int32 End = Site.BuiltTick + G.HandConfig.TowerBuildTicks;
        while (G.Tick < End && Site.HP == Site.MaxHP && G.Winner == -2) G.Step();
        if (!TestTrue(TEXT("Melee and ranged units acquire the unfinished tower without a forced order"),
            G.TowerBuilding(Site) && Site.HP > 0 && Site.HP < Site.MaxHP && G.TowerCues.IsEmpty() &&
            G.Impacts.ContainsByPredicate([Cell, Card](const FImpact& Hit)
                { return Hit.Target == INDEX_NONE && Hit.To == Cell && Hit.SourceCard == Card && Hit.Amount > 0; })))
            return false;
        const FFixed Damaged = Site.HP;
        while (G.Tick < End && G.Winner == -2) G.Step();
        TestTrue(TEXT("Completion on schedule preserves damage and enables retaliation"),
            Site.Site == ESite::Tower && !G.TowerBuilding(Site) && Site.HP > 0 && Site.HP <= Damaged &&
            G.TowerCues.ContainsByPredicate([Cell, End](const FTowerCue& Cue)
                { return Cue.From == Cell && Cue.StartMs == End * BattleTime::Ms; }));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerHandReplayTest, "ZGame.Landscape.Hand.TowerReplay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerHandReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    if (!Live.Load(false) || !View.Load(false)) return false;
    FMatchSession Record, Replay;
    Live.TowerSets[0] = {{3, 2, 0}};
    Live.TowerSets[1] = {{0, 3, 1}};
    Live.TowerTargets[0].Add(3, FAIRef{2});
    Live.TowerTargets[1].Add(3, FAIRef{7, 25});
    Live.Start(Live.MapFor(false), 47, true);
    Live.RedAuto = false;
    Record.Begin(Live, 47);
    while (Live.Tick < 90 * BattleTime::Hz) Record.Step(Live);
    const int32 Root = Live.TowerRoot(3);
    const int32 Third = Live.NextTower(Live.NextTower(Root, 0), 0);
    // The two open border cells on the first row put both upgrades in firing range.
    const int32 Border = Live.Cols / 2 - 1;
    TestTrue(TEXT("A command can select the third mage branch"),
        FMatchInput{EMatchOp::Upgrade, Border, 3}.Valid(Live, Live.Tiles.Num()));
    for (int32 Side : {0, 1})
    {
        const int32 At = Border + Side;
        TestFalse(TEXT("No tower merges on the wire"), Record.Submit(Live, Side,
            {EMatchOp::MergeCards, HandRules::TowerToken(3), 1}));
        Record.Submit(Live, Side, {EMatchOp::PlayCard, HandRules::TowerToken(3), At});
    }
    for (int32 I = 0; I < Live.HandConfig.TowerBuildTicks; ++I)
        if (!Record.Step(Live)) return false;
    for (int32 Side : {0, 1})
    {
        const int32 At = Border + Side;
        Record.Submit(Live, Side, {EMatchOp::Upgrade, At, 0});
        Record.Submit(Live, Side, {EMatchOp::Upgrade, At, 0});
        Record.Submit(Live, Side, {EMatchOp::Upgrade, At, Side + 1});
    }
    Record.Step(Live);
    for (int32 Side : {0, 1})
    {
        const auto& T = Live.Tiles[Border + Side];
        TestTrue(TEXT("Both branches upgraded on the board"), T.Site == ESite::Tower && T.Level == 4 &&
            T.Tower == Live.NextTower(Third, Side + 1));
        TestTrue(TEXT("Upgraded towers exchange fire on the recorded frame"), T.HP > 0 && T.HP < T.MaxHP);
    }
    // A separate tower exercises the third upgrade command in the saved tape.
    while (Live.Tick < 160 * BattleTime::Hz && Live.Winner == -2) Record.Step(Live);
    const int32 Hole = Live.Tiles[Live.Castle[0]].Adjacent[0];
    if (!Record.Submit(Live, 0, {EMatchOp::PlayCard, HandRules::TowerToken(3), Hole})) return false;
    for (int32 I = 0; I < Live.HandConfig.TowerBuildTicks; ++I)
        if (!Record.Step(Live)) return false;
    for (int32 Branch : {0, 0, 3})
        if (!Record.Submit(Live, 0, {EMatchOp::Upgrade, Hole, Branch})) return false;
    Record.Step(Live);
    TestTrue(TEXT("Black hole is built in the recorded game"), Live.Tiles[Hole].Tower == Live.NextTower(Third, 3));
    const int32 BeforeSale = Live.Gold[0], Refund = Live.TowerRefund(0, Hole);
    TestTrue(TEXT("Recorded sale of the third branch"),
        Record.Submit(Live, 0, {EMatchOp::SellTower, Hole, Live.Tiles[Hole].TowerState.SaleToken}) &&
        Record.Step(Live) && Live.Tiles[Hole].Site == ESite::Empty && Live.Gold[0] == BeforeSale + Refund);
    while (Live.Winner == -2 && Live.Tick < BattleTime::Limit) Record.Step(Live);
    const FString Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("TowerHand-"), TEXT(".zrp"));
    FMatchTape Tape;
    const bool Loaded = Record.Tape.Save(Path) && Tape.Load(Path, View);
    IFileManager::Get().Delete(*Path);
    if (!Loaded || !Replay.Replay(View, MoveTemp(Tape))) return false;
    while (View.Winner == -2 && Replay.Step(View)) {}
    TestTrue(TEXT("Replay restores both target and parameter"), View.TowerTargets[0].FindRef(3) == FAIRef{2} &&
             View.TowerTargets[1].FindRef(3) == FAIRef{7, 25});
    TestTrue(TEXT("Full tower replay in sync"), Replay.Error.IsEmpty() && View.StateHash() == Live.StateHash());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCampConstructionTest, "ZGame.Landscape.Hand.CampConstruction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCampConstructionTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Map = G.MapFor(false);
    const int32 Duration = G.HandConfig.CampBuildTicks;
    TestEqual(TEXT("Default camp construction is five seconds"), Duration, 5 * BattleTime::Hz);
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Id == 13 && C.Effect == ESpecialEffect::Camp; });
    const int32 Mobilize = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::Mobilize; });
    const int32 Refresh = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::RefreshBuildings; });
    const int32 Move = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Id == 20 && C.Effect == ESpecialEffect::MoveSite; });
    const int32 Infantry = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    if (!TestTrue(TEXT("Required cards present"), Kit >= 0 && Mobilize >= 0 && Refresh >= 0 &&
        Move >= 0 && Infantry >= 0 && Archer >= 0)) return false;

    const auto& Spec = G.Cards[Infantry];
    const int32 SpawnTicks = Spec.SpawnTicks();
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.Gold[0] = 1000;
    G.SpecialPool = {Kit, Mobilize, Refresh, Move};
    G.Hands[0].Slots[0] = {1, Infantry, 2, 0, false, Kit};
    const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
    if (!G.PlayCard(0, 1, Cell).IsEmpty()) return false;
    auto& Site = G.Tiles[Cell];
    TestTrue(TEXT("Placement reserves the lot immediately and starts construction"),
        G.CampBuilding(Site) && G.SiteBuilding(Site) && G.SiteBuildProgress(Site, 0) == 0 &&
        G.CampStart(Site) == Duration && G.CampEnd(Site, Spec) == Duration + Spec.CampDuration &&
        G.Army.IsEmpty());
    while (G.Tick < Duration / 2) G.Step();
    TestEqual(TEXT("Halfway through camp construction"), G.SiteBuildProgress(Site, 0), .5f);
    while (G.Tick < Duration - 1) G.Step();
    G.Hands[0].Slots[0] = {10, INDEX_NONE, 0, G.Tick, false, Mobilize};
    G.Hands[0].Slots[1] = {11, INDEX_NONE, 0, G.Tick, false, Refresh};
    TestTrue(TEXT("No spawn and tactics ignore unfinished camps on the last build tick"),
        G.CampBuilding(Site) && G.Army.IsEmpty() && G.CampEnd(Site, Spec) == Duration + Spec.CampDuration &&
        !G.UseSpecial(0, 10).IsEmpty() && !G.UseSpecial(0, 11).IsEmpty());
    G.Step();
    TestTrue(TEXT("Construction finishes with full camp lifetime intact"),
        !G.CampBuilding(Site) && !G.SiteBuilding(Site) && G.SiteBuildProgress(Site, 0) == 1 &&
        G.CampEnd(Site, Spec) - G.Tick == Spec.CampDuration && G.Army.IsEmpty());
    while (G.Tick < Duration + SpawnTicks - 1) G.Step();
    TestTrue(TEXT("No spawn before the first post-build interval"), G.Army.IsEmpty());
    G.Step();
    TestEqual(TEXT("First unit spawns one interval after completion"), G.Army.Num(), 1);
    while (G.Tick < Duration + Spec.CampDuration - 1) G.Step();
    TestTrue(TEXT("Camp stays active on the last tick before expiry"), Site.TemporaryCamp());
    G.Step();
    TestTrue(TEXT("Camp expires exactly CampDuration after completion"),
        Site.Site == ESite::Empty && Site.CampExpired && !Site.Ruin);

    for (auto Rules : {EReplayRules::Current, EReplayRules::Hand126})
    {
        G.Start(Map, 47, true, Rules);
        G.Tick = 1;
        G.RedAuto = false;
        G.Gold[0] = 1000;
        G.HandConfig.CampBuildTicks = 3;
        G.Hands[0].Slots[0] = {1, Infantry, 2, 1, false, Kit};
        if (!G.PlayCard(0, 1, Cell).IsEmpty()) return false;
        if (Rules == EReplayRules::Hand126)
        {
            TestTrue(TEXT("Hand 126 retains instant camp construction"),
                !G.CampBuilding(G.Tiles[Cell]) && G.CampStart(G.Tiles[Cell]) == G.Tiles[Cell].BuiltTick);
            continue;
        }
        G.Step();
        G.Step();
        TestTrue(TEXT("Custom camp delay is still building after two ticks"), G.CampBuilding(G.Tiles[Cell]));
        G.Step();
        TestFalse(TEXT("Custom three-tick camp delay completes"), G.CampBuilding(G.Tiles[Cell]));
        G.HandConfig.CampBuildTicks = 0;
        G.Hands[0].Slots[0] = {2, Infantry, 2, G.Tick, false, Kit};
        const int32 OtherCell = G.Tiles[G.Castle[0]].Adjacent[1];
        TestTrue(TEXT("Zero disables camp construction"), G.PlayCard(0, 2, OtherCell).IsEmpty() &&
            !G.CampBuilding(G.Tiles[OtherCell]) && G.CampStart(G.Tiles[OtherCell]) == G.Tiles[OtherCell].BuiltTick);
    }

    // Undead castle camps remain instant.
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.CastleRaces[0] = ECastleRace::Undead;
    while (G.Tick < CastleTraits::CampInterval && G.Winner == -2) G.Step();
    const FTile* CastleCamp = G.Tiles.FindByPredicate([](const FTile& T) { return T.CastleCamp(); });
    TestTrue(TEXT("Undead castle camp has no construction delay"),
        CastleCamp && !G.CampBuildDuration(*CastleCamp) && !G.CampBuilding(*CastleCamp));

    // Mirror and relocation during construction.
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.Gold[0] = 1000;
    G.SpecialPool = {Kit, Move};
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    G.HandConfig.MirrorChance = HandRules::Scale;
    G.Hands[0].Slots[0] = {1, Infantry, 2, 0, false, Kit};
    const int32 Mid = G.Cols / 2 - 1;
    if (!G.PlayCard(0, 1, Mid).IsEmpty()) return false;
    const int32 Mirrored = G.Tiles.IndexOfByPredicate([&](const FTile& T)
        { return &T != &G.Tiles[Mid] && T.TemporaryCamp() && T.Side == 0; });
    TestTrue(TEXT("Mirrored camp shares the construction delay"),
        Mirrored >= 0 && G.CampBuilding(G.Tiles[Mirrored]) && G.Tiles[Mirrored].BuiltTick == G.Tiles[Mid].BuiltTick);
    G.Tick += Duration / 2;
    const float MidProgress = G.SiteBuildProgress(G.Tiles[Mid], 0);
    const int32 Dest = G.Tiles[G.Castle[0]].Adjacent.IndexOfByPredicate([&](int32 At)
        { return At != Mid && At != Mirrored && G.CanMoveSite(0, Mid, At); });
    const int32 MoveTo = Dest >= 0 ? G.Tiles[G.Castle[0]].Adjacent[Dest] : INDEX_NONE;
    G.Hands[0].Slots[0] = {2, INDEX_NONE, 0, G.Tick, false, Move};
    TestTrue(TEXT("Relocating a building camp preserves partial progress and clears the old hex"),
        MoveTo >= 0 && G.AimSpecial(0, 2, Mid, MoveTo).IsEmpty() && !G.CampBuilding(G.Tiles[Mid]) &&
        G.CampBuilding(G.Tiles[MoveTo]) && G.SiteBuildProgress(G.Tiles[MoveTo], 0) == MidProgress);

    // Enemy tower destroys a camp under construction.
    G.Start(Map, 47, true);
    G.RedAuto = false;
    G.Tick = 0;
    G.Gold[0] = 1000;
    const int32 Cannon = G.NextTower(G.NextTower(G.TowerRoot(2), 0), 0);
    G.Hands[0].Slots[0] = {1, Infantry, 2, 0, false, Kit};
    if (!G.GMBuild(1, Mid + 1, ESite::Tower, Cannon).IsEmpty() || !G.PlayCard(0, 1, Mid).IsEmpty()) return false;
    G.Step();
    TestTrue(TEXT("Enemy tower damages the camp during construction"),
        G.CampBuilding(G.Tiles[Mid]) && G.Tiles[Mid].HP < G.Tiles[Mid].MaxHP);
    G.Tiles[Mid].HP = 1;
    while (G.Tick < Duration && G.Tiles[Mid].Site == ESite::Camp && G.Winner == -2) G.Step();
    TestTrue(TEXT("Destroying the camp during construction leaves a ruin, captures the tile and spawns nothing"),
        G.Tick < Duration && G.Tiles[Mid].Site == ESite::Empty && G.Tiles[Mid].Ruin &&
        !G.Tiles[Mid].CampExpired && G.Tiles[Mid].Side == 1 && G.Army.IsEmpty());

    // Melee and ranged units target and damage the camp during construction.
    for (int32 UnitCard : {Infantry, Archer})
    {
        G.Start(Map, 47, true);
        G.RedAuto = false;
        G.Tick = 0;
        G.Gold[0] = 1000;
        const int32 From = Mid + (UnitCard == Infantry ? 1 : 2);
        G.Hands[0].Slots[0] = {1, Infantry, 2, 0, false, Kit};
        if (!G.PlayCard(0, 1, Mid).IsEmpty() || !G.GMSpawn(1, From, UnitCard, false).IsEmpty()) return false;
        G.Army[0].HandStars = 0;
        const int32 End = G.Tiles[Mid].BuiltTick + Duration;
        while (G.Tick < End && G.Tiles[Mid].HP == G.Tiles[Mid].MaxHP && G.Winner == -2) G.Step();
        if (!TestTrue(TEXT("Melee and ranged units damage the camp during construction"),
            G.CampBuilding(G.Tiles[Mid]) && G.Tiles[Mid].HP > 0 && G.Tiles[Mid].HP < G.Tiles[Mid].MaxHP &&
            G.Impacts.ContainsByPredicate([Mid, UnitCard](const FImpact& Hit)
                { return Hit.Target == INDEX_NONE && Hit.To == Mid && Hit.SourceCard == UnitCard && Hit.Amount > 0; })))
            return false;
    }
    return true;
}
#endif
