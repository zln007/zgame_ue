#include "ZMatch.h"
#include "ZHomeGate.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;
namespace
{
struct FTacticBattle : FBattle
{
    int32 Reset(int32 Id)
    {
        Start(MapFor(false), 441, true);
        RedAuto = false;
        Tick = 1;
        Hands[0] = {};
        Hands[1] = {};
        const int32 Index = HandConfig.Specials.IndexOfByPredicate([Id](const FSpecialCard& Rule) { return Rule.Id == Id; });
        SpecialPool = {Index, 0, 8, 4, 9};
        Hands[0].Slots[0] = {1, INDEX_NONE, 0, 0, false, Index};
        Hands[0].NextToken = 2;
        Hands[0].Elapsed = 11;
        return Tiles[Castle[0]].Adjacent[0];
    }
    void AddTroop(int32 Slot, int32 Level)
    {
        auto& H = Hands[0];
        H.Slots[Slot] = {H.NextToken++, Deck[0][Slot - 1], Level};
    }
    bool Ready(bool WithArt = false)
    {
        if (!Load(WithArt)) return false;
        for (int32 Id = 15; Id <= 43; ++Id)
            if (!HandConfig.Specials.ContainsByPredicate([&](const FSpecialCard& R) { return R.Id == Id && R.Tactic(); }))
                return false;
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTacticCards, "ZGame.Landscape.Hand.Tactics.Cards",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTacticCards::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    auto& H = G.Hands[0];
    auto& S = H.Slots;
    const int32 Gold = G.HandConfig.InitialGold;
    G.Reset(15);
    G.AddTroop(1, 4);
    G.AddTroop(2, 0);
    const auto Before = G.StateHash();
    TestTrue(TEXT("Paired choices reject duplicate and stale tokens"), !G.AimSpecial(0, 1, 2, 2).IsEmpty() &&
        !G.AimSpecial(0, 1, 2, 7).IsEmpty() && G.StateHash() == Before);
    const auto Order = FMatchInput::Pair(1, 2, 3);
    TestTrue(TEXT("Swap keeps kinds, replaces both tokens"), Order.Valid(G, G.Tiles.Num()) &&
        G.AimSpecial(0, 1, Order.FirstTarget(), Order.SecondTarget()).IsEmpty() &&
        !H.Find(2) && !H.Find(3) && S[1].Level == 0 && S[2].Level == 4 && S[1].Card == G.Deck[0][0]);
    G.Reset(16);
    G.AddTroop(1, 4);
    TestTrue(TEXT("Alchemy changes kind then breaks through"), G.UseSpecial(0, 1, 2).IsEmpty() &&
        S[1].Advanced() && G.Deck[0].Contains(S[1].Card) && S[1].Card != G.Deck[0][0]);
    G.Reset(17);
    G.AddTroop(1, 3);
    const int32 Price = G.HandCost(0, 2);
    TestTrue(TEXT("Sell for cost plus star value"), G.UseSpecial(0, 1, 2).IsEmpty() &&
        !H.Count() && G.Gold[0] == Gold + Price + 15);
    G.Reset(18);
    G.AddTroop(1, 2);
    H.AddMine(G.Tick);
    TestTrue(TEXT("Discard preserves the mine stack and sells only the troop"), G.UseSpecial(0, 1).IsEmpty() &&
        G.Gold[0] == Gold + 15 && H.Count() == 3 && H.Mines() == 1 && S[0].IsTroop() && S[2].IsTroop());
    G.Reset(21);
    const auto Options = G.ChestOptions(0, 1);
    if (Options.Num() != 3) return false;
    auto Same = [](const FHandCard& A, const FHandCard& B)
        { return A.Card == B.Card && A.Level == B.Level && A.Special == B.Special; };
    TestTrue(TEXT("Market keeps two, sends exactly the remaining preview to the opponent"),
        G.ChooseChest(0, 1, 1).IsEmpty() && H.Count() == 2 && G.Hands[1].Count() == 1 &&
        Same(S[0], Options[0]) && Same(S[1], Options[2]) && Same(G.Hands[1].Slots[0], Options[1]) &&
        !G.ChooseChest(0, 1, 2).IsEmpty());
    G.Reset(21);
    auto& Opponent = G.Hands[1];
    for (int32 I = 0; I < G.HandConfig.Capacity; ++I)
    {
        Opponent.Slots[I] = {Opponent.NextToken++, G.Deck[1][0]};
        if (I > 0) S[I] = {H.NextToken++, G.Deck[0][0]};
    }
    TestTrue(TEXT("Market keeps full hands intact and defers both guaranteed cards"),
        G.ChooseChest(0, 1, 1).IsEmpty() && H.Gifts.Num() == 1 && Opponent.Gifts.Num() == 1 &&
        Opponent.Count() == G.HandConfig.Capacity && H.Count() == G.HandConfig.Capacity);
    H.Slots[2] = Opponent.Slots[2] = {};
    G.Step();
    TestTrue(TEXT("Rewards use the first free slots before normal draws"),
        H.Gifts.IsEmpty() && Opponent.Gifts.IsEmpty() && Same(Opponent.Slots[2], Options[1]) &&
        Same(S[2], Options[2]) && H.Elapsed == 0 && Opponent.Elapsed == 0);
    G.Reset(22);
    H.AddMine(G.Tick);
    TestTrue(TEXT("Last card gives four troops even when holding a mine"),
        G.UseSpecial(0, 1).IsEmpty() && H.Count() == 4 && H.Mines() == 1 && H.Elapsed == 11);
    G.Reset(22);
    G.AddTroop(1, 3);
    TestTrue(TEXT("Otherwise just one troop"), G.UseSpecial(0, 1).IsEmpty() && H.Count() == 2);
    G.Reset(23);
    G.AddTroop(1, 2);
    TestTrue(TEXT("Dice up two or down one"), G.UseSpecial(0, 1, 2).IsEmpty() && (S[1].Level == 1 || S[1].Level == 4));
    G.Reset(24);
    G.AddTroop(1, 5);
    G.AddTroop(2, 0);
    TestTrue(TEXT("Shuffle keeps all levels and issues fresh deals"), G.UseSpecial(0, 1).IsEmpty() &&
        S[1].Advanced() && S[2].Level == 0 && !H.Find(2) && !H.Find(3) && G.Deck[0].Contains(S[1].Card));
    G.Reset(25);
    G.AddTroop(1, 3);
    G.AddTroop(2, 4);
    G.AddTroop(3, 3);
    TestTrue(TEXT("Sacrifice redistributes all three stars without overflowing"),
        G.UseSpecial(0, 1, 2).IsEmpty() && H.Count() == 2 && S[2].Advanced() && S[3].Advanced());
    G.Reset(26);
    G.AddTroop(1, 4);
    TestTrue(TEXT("Wild fragment uses merge overflow"), G.UseSpecial(0, 1, 2).IsEmpty() &&
        S[1].Advanced() && G.Gold[0] == Gold + G.HandConfig.OverflowGoldPerStar);
    G.Reset(27);
    TestTrue(TEXT("Loan principal, fractional carry, exact debt cutoff"), G.UseSpecial(0, 1).IsEmpty() &&
        G.Gold[0] == Gold + 80 && G.CreditGold(0, 3) == 2 && G.CreditGold(0, 3) == 1 && H.Debt == 97 &&
        G.CreditGold(0, 201) == 104 && H.Debt == 0 && G.CreditGold(0, 5) == 5);
    const int32 Mine = G.Reset(28);
    if (!G.GMBuild(0, Mine, ESite::Mine).IsEmpty() || !G.UseSpecial(0, 1).IsEmpty()) return false;
    auto& T = G.Tiles[Mine];
    T.Timer = FTile::IncomeTicks - 1;
    G.Step();
    TestEqual(TEXT("Double mine income"), T.PaidGold, 2 * T.Income);
    G.Tick = H.GoldRushEnd - 1;
    T.Timer = FTile::IncomeTicks - 1;
    G.Step();
    TestEqual(TEXT("Income returns to normal on expiry"), T.PaidGold, T.Income);
    const int32 At = G.Reset(29);
    for (int32 I = 1; I <= 3; ++I) G.AddTroop(I, 1);
    G.Gold[0] = 0;
    TestTrue(TEXT("Only successful deployments consume the two free plays"),
        G.UseSpecial(0, 1).IsEmpty() && !G.PlayCard(0, 2, -1).IsEmpty() && H.FreeCount == 2 &&
        G.PlayCard(0, 2, At).IsEmpty() && G.PlayCard(0, 3, At).IsEmpty() && !G.PlayCard(0, 4, At).IsEmpty());
    G.Reset(34);
    const auto Start = H;
    int32 Outcomes = 0;
    for (int32 Seed = 0; Seed < 200; ++Seed)
    {
        H = Start;
        H.Random.Initialize(Seed);
        G.Gold[0] = Gold;
        if (!G.UseSpecial(0, 1).IsEmpty()) return false;
        if (H.WheelSpins.Num() != 1 || H.WheelSpins[0].Results.Num() != 1) return false;
        const auto& Result = H.WheelSpins[0].Results[0];
        const int32 Reveal = H.WheelSpins[0].RevealTick(0);
        if (!TestTrue(TEXT("Only show wheel cards and count after the pointer settles"),
                Result.Cards.Num() == H.Count() + H.Mines() && !H.Count(Reveal - 1) && !H.Mines(Reveal - 1) &&
                H.Count(Reveal) == H.Count() && H.Mines(Reveal) == H.Mines())) return false;
        for (int32 I = 0; I < Result.Cards.Num(); ++I)
        {
            const auto& Deal = Result.Cards[I].IsMine() ? H.MineCards[I] : S[I];
            if (!TestTrue(TEXT("The exact awarded face and arrival effect share one reveal tick"),
                Same(Result.Cards[I], Deal) && Deal.ArrivalTick == Reveal)) return false;
        }
        const bool Matches =
            (Result.Prize == EWheelPrize::Gold && G.Gold[0] == Gold + 100 && Result.Value == 100) ||
            (Result.Prize == EWheelPrize::Breakthrough && H.Count() == 1 && S[0].Advanced() && Result.Value == S[0].Card) ||
            (Result.Prize == EWheelPrize::Specials && H.Count() == 2 && S[0].IsSpecial() && S[1].IsSpecial() && Result.Value == 2) ||
            (Result.Prize == EWheelPrize::Mines && H.Mines() == 3 && Result.Value == H.Mines());
        if (!TestTrue(TEXT("Every wheel stop agrees with the granted prize"), Matches)) return false;
        Outcomes |= 1 << int32(Result.Prize);
    }
    TestEqual(TEXT("Wheel has four rewards"), Outcomes, 15);
    G.Reset(36);
    S[1] = {H.NextToken++, INDEX_NONE, 0, 0, false, 0};
    G.AddTroop(2, 1);
    TestTrue(TEXT("Double survives invalid inputs and repeats one successful special"),
        G.UseSpecial(0, 1).IsEmpty() && !G.UseSpecial(0, 2, 9).IsEmpty() && H.Doubles == 1 &&
        G.UseSpecial(0, 2, 3).IsEmpty() && S[2].Level == 3 && H.Doubles == 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZWheelTest, "ZGame.Landscape.Hand.Tactics.Wheel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZWheelTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    G.Reset(34);
    auto& H = G.Hands[0];
    H.Random.Initialize(0);
    H.Debt = 60;
    H.Slots[1] = H.Slots[0];
    H.Slots[1].Token = H.NextToken++;
    FRandomStream Expected = H.Random;
    Expected.RandHelper(4);
    if (!G.UseSpecial(0, 1).IsEmpty() || H.WheelSpins.Num() != 1) return false;
    const auto& Spin = H.WheelSpins[0];
    TestTrue(TEXT("Gold popup accounts for debt without rolling again"),
        Spin.Source == 0 && Spin.Results.Num() == 1 && Spin.Results[0].Prize == EWheelPrize::Gold &&
        Spin.Results[0].Value == 50 && H.Random.GetCurrentSeed() == Expected.GetCurrentSeed());
    const uint32 Hash = G.StateHash();
    auto Saved = MoveTemp(H.WheelSpins);
    TestEqual(TEXT("Animation is not part of simulation hashes"), G.StateHash(), Hash);
    H.WheelSpins = MoveTemp(Saved);
    H.Doubles = 1;
    G.HandConfig.MirrorChance = HandRules::Scale;
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    if (!G.UseSpecial(0, 2).IsEmpty() || H.WheelSpins.Num() != 2) return false;
    TestTrue(TEXT("Repeated cast waits while double and mirror share the next reveal"),
        H.WheelSpins[1].Source == 1 && H.WheelSpins[1].Results.Num() == 3 &&
        H.WheelSpins[1].Start == G.Tick + FWheelSpin::Duration);
    for (int32 Lane = 0; Lane < H.WheelSpins[1].Results.Num(); ++Lane)
        for (const auto& Card : H.WheelSpins[1].Results[Lane].Cards)
            TestEqual(TEXT("Queued bonus cards wait for their own lane"), Card.ArrivalTick, H.WheelSpins[1].RevealTick(Lane));
    TestTrue(TEXT("Spent deal doesn't queue another spin"), !G.UseSpecial(0, 2).IsEmpty() && H.WheelSpins.Num() == 2);
    for (int32 N = 0; N < FWheelSpin::Duration; ++N) G.Step();
    TestTrue(TEXT("Second spin takes over"), H.WheelSpins.Num() == 1 && H.WheelSpins[0].Start == G.Tick);
    for (int32 N = 0; N < FWheelSpin::Duration; ++N) G.Step();
    TestTrue(TEXT("Spin queue drained"), H.WheelSpins.IsEmpty());

    G.Loadouts[0] = {};
    G.Reset(34);
    G.HandConfig.MineQuota.Limit = 2;
    H.Random.Initialize(13); // The reward crosses the regular cap, even with a full hand.
    H.AddMine(G.Tick);
    for (int32 I = 1; I < G.HandConfig.Capacity; ++I) H.Slots[I] = {H.NextToken++, G.Deck[0][0], 1};
    if (!G.UseSpecial(0, 1).IsEmpty() || !H.Gifts.IsEmpty() || H.WheelSpins.IsEmpty()) return false;
    const int32 Reveal = H.WheelSpins[0].RevealTick(0);
    TestTrue(TEXT("Wheel mines neither displace cards nor reveal the bonus early"),
        H.WheelSpins[0].Results[0].Cards.Num() == 3 && H.Mines() == 4 && H.Mines(Reveal - 1) == 1 &&
        H.FreeSlot() == 0 && H.Count() == G.HandConfig.Capacity - 1);
    H.Slots[0] = {H.NextToken++, G.Deck[0][0]};
    while (G.Tick < Reveal) G.Step();
    TestTrue(TEXT("All bonus mines reveal together without consuming regular slots"),
        H.Count() == G.HandConfig.Capacity && H.Mines(G.Tick) == 4 && H.MineCards.Last().ArrivalTick == G.Tick);

    G.Reset(34);
    const auto& Ring = G.Tiles[G.Castle[0]].Adjacent;
    G.Gold[0] = 1000;
    for (int32 I = 0; I < 2; ++I)
    {
        H.AddMine(G.Tick);
        if (!G.PlayCard(0, H.MineCards[0].Token, Ring[I]).IsEmpty()) return false;
    }
    H.Random.Initialize(13);
    const int32 BeforeGold = G.Gold[0];
    if (!TestTrue(TEXT("At two live mines the wheel still awards three mine cards, never gold"),
        G.UseSpecial(0, 1).IsEmpty() && H.Mines() == 3 && G.Gold[0] == BeforeGold &&
        H.WheelSpins.Num() == 1 && H.WheelSpins[0].Results.Num() == 1 &&
        H.WheelSpins[0].Results[0].Prize == EWheelPrize::Mines && H.WheelSpins[0].Results[0].Value == 3)) return false;
    while (G.Tick < H.MineCards[0].ArrivalTick) G.Step();
    const int32 BuildGold = G.Gold[0];
    for (int32 I = 2; I < 5; ++I)
    {
        const int32 Token = H.MineCards[0].Token;
        if (!TestTrue(TEXT("Each bonus mine uses its own token and the normal third-tier price"),
            G.CanDrop(0, Token, Ring[I]) && G.HandCost(0, Token) == 100 &&
            G.PlayCard(0, Token, Ring[I]).IsEmpty() && !H.Find(Token) && G.BuiltMines(0) == I + 1 &&
            G.Gold[0] == BuildGold - 100 * (I - 1)))
            return false;
    }
    const int32 Interval = G.HandConfig.MineQuota.Interval;
    while (G.Tick < Interval) G.Step();
    TestTrue(TEXT("Five live mines block regular supply and GM grants"), !H.Mines() &&
        !G.GMAddHandCard({INDEX_NONE, FHandCard::MineId}).IsEmpty() && !G.GMBuild(0, Ring[5], ESite::Mine).IsEmpty());
    for (int32 I = 0; I < 3; ++I) G.Tiles[Ring[I]].HP = 0;
    while (G.Tick < 2 * Interval) G.Step();
    TestTrue(TEXT("At the regular cap supply remains paused"), G.BuiltMines(0) == 2 && !H.Mines());
    G.Tiles[Ring[3]].HP = 0;
    while (G.Tick < 3 * Interval - 1) G.Step();
    TestTrue(TEXT("No banked grants for the lost bonus mines"), G.BuiltMines(0) == 1 && !H.Mines());
    G.Step();
    return TestTrue(TEXT("Regular supply resumes by one on the next boundary"), H.Mines() == 1 && !G.MineRoom(0));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTacticField, "ZGame.Landscape.Hand.Tactics.Field",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTacticField::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    auto& H = G.Hands[0];
    const int32 Friend = G.Deck[0][0], Enemy = G.Deck[1][0];
    int32 At = G.Reset(19);
    if (!G.GMSpawn(1, At, Enemy, true).IsEmpty()) return false;
    const int32 Foe = G.Army.Last().Serial;
    TestTrue(TEXT("Learn by serial, including serial zero"), G.AimSpecial(0, 1, Foe).IsEmpty() &&
        H.Slots[0].Card == Enemy && H.Slots[0].Level == 2 && G.Army.Num() == 1);
    At = G.Reset(20);
    const int32 To = G.Tiles[G.Castle[0]].Adjacent[1];
    if (!G.GMBuild(0, At, ESite::Mine).IsEmpty()) return false;
    G.Tiles[At].Timer = 13;
    G.Tiles[At].HP = 98;
    G.Tiles[At].Level = 2;
    const uint32 Before = G.StateHash();
    TestTrue(TEXT("Cannot move the castle or replace it"), !G.AimSpecial(0, 1, G.Castle[0], To).IsEmpty() &&
        !G.AimSpecial(0, 1, At, G.Castle[0]).IsEmpty() && G.StateHash() == Before);
    TestTrue(TEXT("Move preserves building state but not the old location"), G.AimSpecial(0, 1, At, To).IsEmpty() &&
        G.Tiles[To].Level == 2 && G.Tiles[To].HP == 98 && G.Tiles[To].Timer == 13 &&
        G.Tiles[To].Site == ESite::Mine && G.Tiles[At].Site == ESite::Empty);
    At = G.Reset(20);
    H.TowerCredits[0] = 1;
    G.Gold[0] = 1000;
    if (!G.PlayCard(0, HandRules::TowerToken(1), At).IsEmpty() || !G.Upgrade(0, At).IsEmpty()) return false;
    const int32 Sale = G.Tiles[At].TowerState.SaleToken, Refund = (1000 - G.Gold[0]) * 7 / 10;
    TestTrue(TEXT("Relocation moves the entire investment to the new hex"),
        G.AimSpecial(0, 1, At, To).IsEmpty() && !G.SellTower(0, At, Sale).IsEmpty() &&
        G.TowerStatus(0, 1).KindCount == 1 && G.TowerRefund(0, To) == Refund &&
        G.SellTower(0, To, Sale).IsEmpty() && !H.TowerCredits[0]);
    At = G.Reset(30);
    if (!G.GMSpawn(0, At, Friend, true).IsEmpty()) return false;
    G.Army[0].HP = 1;
    TestTrue(TEXT("Recall keeps breakthrough, clears occupancy and bypasses death"),
        G.AimSpecial(0, 1, G.Army[0].Serial).IsEmpty() && G.Army.IsEmpty() && !G.Tiles[At].Count[0] &&
        G.Fallen.IsEmpty() && H.Slots[0].Advanced() && G.PlayCard(0, 2, At).IsEmpty() &&
        G.Army[0].HP == G.MaxHP(G.Army[0]));
    At = G.Reset(31);
    if (!G.GMSpawn(1, At, Enemy, false).IsEmpty() || !G.GMSpawn(0, At, Friend, false).IsEmpty()) return false;
    TestTrue(TEXT("Gust moves the enemy one legal step toward home only"), G.AimSpecial(0, 1, At).IsEmpty() &&
        G.Distance(At, G.Army[0].Cell) == 1 && G.Army[1].Cell == At &&
        G.Distance(At, G.Castle[1]) > G.Distance(G.Army[0].Cell, G.Castle[1]));
    At = G.Reset(32);
    if (!G.GMSpawn(1, At, Enemy, false).IsEmpty()) return false;
    const int32* Empty = G.Tiles[At].Adjacent.FindByPredicate([&](int32 I) {
        return !G.Tiles[I].Terrain && G.Tiles[I].Site == ESite::Empty; });
    if (!Empty || G.AimSpecial(0, 1, At).IsEmpty() || !G.AimSpecial(0, 1, *Empty).IsEmpty()) return false;
    G.Step();
    TestTrue(TEXT("A nearby enemy spends its attack on the puppet"),
        G.Army[0].AimCell == *Empty && G.Army[0].Cooldown > 0 && G.HandZones.Num() == 1);
    At = G.Reset(33);
    if (!G.GMSpawn(0, At, Friend, false).IsEmpty() || !G.GMSpawn(0, At, Friend, false).IsEmpty()) return false;
    G.Army[0].HP *= .29f;
    G.Army[1].HP *= .3f;
    TestTrue(TEXT("Strict low health boundary, shield and haste"), G.UseSpecial(0, 1).IsEmpty() &&
        G.Army[0].Invincible(G.Tick) && !G.Army[1].Invincible(G.Tick) && G.AttackRate(G.Army[0]) == 1.5f);
    G.Tick += 3 * BattleTime::Hz;
    TestTrue(TEXT("Rally ends after three seconds"), !G.Army[0].Invincible(G.Tick) && G.AttackRate(G.Army[0]) == 1.f);
    At = G.Reset(35);
    for (int32 I = 0; I < 4; ++I)
        if (!G.GMSpawn(0, At, I == 0 ? Friend : Enemy, false).IsEmpty()) return false;
    for (auto& U : G.Army) U.HP = 0;
    G.Step();
    if (!G.UseSpecial(0, 1).IsEmpty() || !TestEqual(TEXT("Only the three latest casualties"), G.Army.Num(), 3)) return false;
    for (auto& U : G.Army)
    {
        TestTrue(TEXT("Undead also return with half health and an eight second timer"),
            U.Card == Enemy && U.HP == G.MaxHP(U) / 2 && U.ExpiresAt == G.Tick + 8 * BattleTime::Hz);
        U.CastingUntil = U.ExpiresAt;
    }
    for (int32 N = 0; N < 8 * BattleTime::Hz; ++N) G.Step();
    TestTrue(TEXT("Timed returns disappear without new losses"), G.Army.IsEmpty() && G.RecentLosses[0].IsEmpty());
    At = G.Reset(37);
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate([](const FSpecialCard& R) { return R.Id == 11; });
    H.Slots[1] = {H.NextToken++, Friend, 2, 0, false, Kit};
    TestTrue(TEXT("Two immediate bonus waves, normal camp timing unchanged"),
        G.PlayCard(0, 2, At).IsEmpty() && G.UseSpecial(0, 1).IsEmpty() && G.Army.Num() == 2 &&
        G.Tiles[At].BuiltTick == G.Tick && G.Army[0].HandStars == 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZFortuneTest, "ZGame.Landscape.Hand.Tactics.Fortune",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZFortuneTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready(true)) return false;
    const auto* Badge = G.Buffs.Find(121);
    if (!TestTrue(TEXT("Fortune has a head icon"), Badge && Badge->Sprite == TEXT("badges/common/buff_121"))) return false;
    auto HasIcon = [&](int32 I) { return G.BuffIcons(G.Army[I]).Contains(Badge); };
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Archer = Find(1003), Guard = Find(1001), Oni = Find(2010), Knight = Find(2007);
    const int32 Reaper = G.NeutralUnits.IndexOfByPredicate([](const FCard& C) { return C.Id == 2011; });
    if (Archer < 0 || Guard < 0 || Oni < 0 || Knight < 0 || Reaper < 0) return false;
    constexpr int32 Duration = 10 * BattleTime::Hz;
    auto Reset = [&]()
    {
        G.Reset(43);
        for (int32 Castle : G.Castle) G.Tiles[Castle].Cooldown = 30;
        for (auto& Programs : G.Programs) Programs.Reset();
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        return Cell;
    };
    for (int32 Side : {0, 1})
    {
        const int32 Cell = Reset();
        if (Side) Swap(G.Hands[0], G.Hands[1]);
        auto& Hand = G.Hands[Side];
        if (!G.GMSpawn(Side, Cell, Archer, true).IsEmpty()) return false;
        const uint32 Before = G.StateHash();
        TestTrue(TEXT("No targeting or premature buff"), !HasIcon(0) && !G.UseSpecial(Side, 1, 2).IsEmpty() &&
            Before == G.StateHash());
        const int32 Gold = G.Gold[Side];
        if (!TestTrue(TEXT("Free cast lasts ten seconds for the caster's side and neutrals"),
            G.UseSpecial(Side, 1).IsEmpty() && !Hand.Find(1) && Hand.Elapsed == 11 && G.Gold[Side] == Gold &&
            HasIcon(0) && G.FortuneTicks(Side) == Duration && !G.FortuneTicks(1 - Side) &&
            G.FortuneTicks(NeutralSide) == Duration)) return false;
        const uint32 Hash = G.StateHash();
        ++Hand.FortuneEnd;
        TestTrue(TEXT("Duration enters replay checks"), Hash != G.StateHash());
        --Hand.FortuneEnd;
        if (!G.GMSpawn(1 - Side, Cell, Guard, false).IsEmpty()) return false;
        G.Army[1].CastingUntil = Hand.FortuneEnd + 5;
        G.Army[1].HP = 2000;
        G.Army[0].HandStars = 0;
        G.Cards[Archer].AdvancedSpec.Crit = 0;
        auto Swing = [&]()
        {
            G.Army[0].Cooldown = G.Army[0].Recovery = 0;
            G.Army[0].AI.NextDecision = G.Tick + 1;
            G.Random.Initialize(3); // The ordinary second draw misses 50% pierce.
            G.Step();
        };
        G.Tick = Hand.FortuneEnd - 2;
        Swing();
        if (!TestTrue(TEXT("Only pierce is guaranteed on the last active tick"),
            G.Impacts.Num() == 1 && G.Impacts.Last().PierceShot && !G.Impacts.Last().Critical &&
            HasIcon(0) && !HasIcon(1))) return false;
        const int32 Seed = G.Random.GetCurrentSeed();
        Swing();
        TestTrue(TEXT("Exact cutoff restores normal rolls, with the same stream position"),
            G.Impacts.Num() == 2 && !G.Impacts.Last().PierceShot && G.Random.GetCurrentSeed() == Seed && !HasIcon(0));
    }

    int32 Cell = Reset();
    if (!G.UseSpecial(0, 1).IsEmpty() || !G.GMSpawn(1, Cell, G.PlayerCardCount + Reaper, true).IsEmpty() ||
        !G.GMSpawn(0, Cell, Guard, false).IsEmpty() || !G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
    TestTrue(TEXT("New allies and a neutral summoned by the opponent both inherit the icon"),
        HasIcon(0) && HasIcon(1) && !HasIcon(2));
    G.Random.Initialize(3);
    G.Step();
    TestTrue(TEXT("The neutral reaper executes both sides"), G.Army.Num() == 1 && G.ReapedSouls.Num() == 2 &&
        G.ReapedSouls[0].InstantDeath && G.ReapedSouls[1].InstantDeath);
    G.Hands[1].Slots[0] = {1, INDEX_NONE, 0, G.Tick, false, G.SpecialPool[0]};
    if (!G.UseSpecial(1, 1).IsEmpty()) return false;
    G.Tick = G.Hands[0].FortuneEnd;
    TestTrue(TEXT("Neutral effect lasts until the later expiry without stacking icons"),
        !G.FortuneTicks(0) && G.FortuneTicks(NeutralSide) == 1 && G.BuffIcons(G.Army[0]).Num() == 1 && HasIcon(0));
    ++G.Tick;
    TestFalse(TEXT("Last expiry removes the neutral icon"), HasIcon(0));

    Cell = Reset();
    if (!G.UseSpecial(0, 1).IsEmpty() || !G.GMSpawn(0, Cell, Oni, false).IsEmpty() ||
        !G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
    G.Army[0].HandStars = FOniRules::Cleave;
    G.Army[1].CastingUntil = 100;
    G.Random.Initialize(3);
    G.Step();
    TestFalse(TEXT("Fortune cannot grant blade enchantment"), G.Army[0].Oni.Cleaved);
    G.Army[0].Oni.BladeUntil = 100;
    G.Army[0].Cooldown = G.Army[0].Recovery = 0;
    G.Army[0].AI.NextDecision = G.Tick + 1;
    G.Random.Initialize(3);
    G.Step();
    TestTrue(TEXT("Enchanted cleave succeeds"), G.Army[0].Oni.Cleaved);

    Cell = Reset();
    const auto& Rules = G.Cards[Knight].Knight;
    G.Programs[0].Add(2007).Rules.Add({12, {2}, {}, {}, {16}, {{1, Rules.Fear}, {4}}});
    if (!G.GMSpawn(0, Cell, Knight, false).IsEmpty() || !G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
    G.Army[0].HandStars = Rules.Fear;
    G.Army[1].CastingUntil = G.Tick + Rules.ReleaseTicks + 2;
    for (int32 I = 0; I <= Rules.ReleaseTicks; ++I) G.Step();
    if (!TestTrue(TEXT("Fear remembers the casting side"), G.Army[1].Fear.SourceSide == 0 &&
        G.Army[1].Fear.Active(G.Tick) && G.UseSpecial(0, 1).IsEmpty())) return false;
    // Force an attack rather than leaving the guard free to raise its shield.
    G.Programs[1].Add(1001).Rules.Add({13, {2}, {}, {}, {9}, {{3}}});
    G.Army[1].Fear.Chance = .001f;
    G.Random.Initialize(3);
    G.Step();
    TestTrue(TEXT("A pre-existing fear rolls for its caster"),
        G.Army[1].Fear.MissedAt == G.Tick && G.Army[1].Cooldown > 0 && !HasIcon(1));
    G.Hands[0].FortuneEnd = G.Tick;
    G.Hands[1].Slots[0] = {1, INDEX_NONE, 0, G.Tick, false, G.SpecialPool[0]};
    if (!G.UseSpecial(1, 1).IsEmpty()) return false;
    G.Army[1].Cooldown = 0;
    G.Army[1].AI.NextDecision = G.Tick + 1;
    G.Random.Initialize(3);
    const float HP = G.Army[0].HP;
    G.Step();
    TestTrue(TEXT("The victim's own buff cannot empower hostile fear"),
        G.Army[1].Fear.Active(G.Tick) && HasIcon(1) && G.Army[0].HP < HP);

    Reset();
    auto& Hand = G.Hands[0];
    TestTrue(TEXT("Fresh match clears timers"), !G.FortuneTicks(0) && !G.FortuneTicks(NeutralSide));
    Hand.Doubles = 1;
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    G.HandConfig.MirrorChance = HandRules::Scale;
    TestTrue(TEXT("Double and mirror extend duration"), G.UseSpecial(0, 1).IsEmpty() &&
        G.FortuneTicks(0) == 3 * Duration && !Hand.Doubles && Hand.MirroredAt == G.Tick);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZRefreshBuildingsTest, "ZGame.Landscape.Hand.Tactics.RefreshBuildings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZRefreshBuildingsTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate([](const FSpecialCard& R) { return R.Id == 13; });
    const int32 Card = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (Kit < 0 || Card < 0) return false;
    auto Deploy = [&](int32 Side, int32 At, int32 Level)
    {
        auto& H = G.Hands[Side];
        H.Slots[1] = {H.NextToken++, Card, Level, G.Tick, false, Kit};
        return G.PlayCard(Side, H.Slots[1].Token, At).IsEmpty();
    };
    for (int32 Side : {0, 1})
    {
        G.Reset(42);
        if (Side) Swap(G.Hands[0], G.Hands[1]);
        auto& H = G.Hands[Side];
        const auto& Near = G.Tiles[G.Castle[Side]].Adjacent;
        const int32 Enemy = G.Tiles[G.Castle[1 - Side]].Adjacent[0];
        if (!Deploy(Side, Near[0], 2) || !Deploy(Side, Near[1], HandRules::Breakthrough) ||
            !Deploy(1 - Side, Enemy, 2)) return false;
        auto& Base = G.Tiles[Near[0]];
        auto& Advanced = G.Tiles[Near[1]];
        const auto& Spec = G.Cards[Card];
        const int32 Built = G.Tick;
        Base.HP = 17;
        G.Tick += Spec.SpawnTicks() - 1;
        const int32 Gold = G.Gold[Side];
        if (!TestTrue(TEXT("One free cast restores both forms to their own full duration"),
            G.UseSpecial(Side, 1).IsEmpty() && !H.Find(1) && H.Elapsed == 11 && G.Gold[Side] == Gold &&
            Base.CampEnd(Spec) == G.Tick + Spec.CampDuration && Base.BuiltTick == Built && Base.HP == 17 &&
            Advanced.CampEnd(Spec.AdvancedSpec) == G.Tick + Spec.AdvancedSpec.CampDuration &&
            Advanced.Level == 2 && Base.CampStars == 2 && G.Tiles[Enemy].CampRefreshedUntil == INDEX_NONE &&
            G.Tiles[G.Castle[Side]].CampRefreshedUntil == INDEX_NONE && G.Army.IsEmpty())) return false;
        const auto Hash = G.StateHash();
        ++Base.CampRefreshedUntil;
        TestTrue(TEXT("Refresh deadline participates in replay checks"), Hash != G.StateHash());
        --Base.CampRefreshedUntil;
        G.Step();
        TestTrue(TEXT("The original wave is still due on the next tick"),
            G.Army.ContainsByPredicate([&](const FSoldier& U) { return U.Home == Near[0] && U.HandStars == 2; }));
    }

    const int32 At = G.Reset(42);
    auto& H = G.Hands[0];
    if (!Deploy(0, At, 2)) return false;
    auto& Camp = G.Tiles[At];
    const auto& Spec = G.Cards[Card];
    G.Auto = true;
    G.Tick = BattleTime::Hz;
    G.Step();
    TestTrue(TEXT("Auto holds the card for the final spawn interval"), H.Find(1) != nullptr);
    G.Tick = (Camp.CampEnd(Spec) - 1) / BattleTime::Hz * BattleTime::Hz - BattleTime::Hz;
    G.Step();
    G.Auto = false;
    TestTrue(TEXT("Auto refreshes before expiry"), !H.Find(1) && Camp.CampEnd(Spec) == G.Tick + Spec.CampDuration);
    const int32 End = Camp.CampEnd(Spec);
    G.Tick = End - 1;
    G.Step();
    TestTrue(TEXT("Refreshed camp expires and clears its deadline"),
        Camp.CampExpired && Camp.Site == ESite::Empty && Camp.CampRefreshedUntil == INDEX_NONE);

    G.Reset(42);
    if (!Deploy(0, At, 2)) return false;
    H.Doubles = 1;
    G.Loadouts[0] = {{0, INDEX_NONE, 7, INDEX_NONE}};
    G.HandConfig.MirrorChance = HandRules::Scale;
    G.Tick += 3;
    TestTrue(TEXT("Double and mirror each add a full duration"), G.UseSpecial(0, 1).IsEmpty() &&
        !H.Doubles && H.MirroredAt == G.Tick && G.Tiles[At].CampEnd(Spec) == G.Tick + 3 * Spec.CampDuration);
    const int32 Move = G.HandConfig.Specials.IndexOfByPredicate([](const FSpecialCard& R) { return R.Id == 20; });
    const int32 To = G.Tiles[G.Castle[0]].Adjacent[1];
    G.SpecialPool.Add(Move);
    H.Slots[0] = {H.NextToken++, INDEX_NONE, 0, G.Tick, false, Move};
    TestTrue(TEXT("Relocating a refreshed camp moves the deadline with it"), Move >= 0 &&
        G.AimSpecial(0, H.Slots[0].Token, At, To).IsEmpty() && G.Tiles[At].CampRefreshedUntil == INDEX_NONE &&
        G.Tiles[To].CampEnd(Spec) == G.Tick + 3 * Spec.CampDuration);
    G.Reset(42);
    H.Doubles = 1;
    const auto Seed = H.Random.GetCurrentSeed();
    TestTrue(TEXT("No timed building discards without spending a double or rolling mirror"),
        !G.UseSpecial(0, 1).IsEmpty() && !H.Find(1) && H.Doubles == 1 && Seed == H.Random.GetCurrentSeed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHomeGateTest, "ZGame.Landscape.Hand.Tactics.HomeGates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHomeGateTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    TestNotNull(TEXT("The hand portal material is installed"),
        LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_SpaceGate.M_SpaceGate")));
    for (bool Arrival : {false, true})
    {
        // The exit reaches full size before takeoff and shrinks sooner than the entrance.
        const float Peak = HomeGate::Radius(Arrival ? .42f : .56f, Arrival);
        TestEqual(Arrival ? TEXT("Exit radius at takeoff") : TEXT("Entrance radius"), Peak, Arrival ? 82.f : 94.f);
        TestTrue(TEXT("Each sphere grows from a point, then contracts and closes"),
            HomeGate::Radius(0, Arrival) == 0 && HomeGate::Radius(.2f, Arrival) < Peak &&
            HomeGate::Radius(.8f, Arrival) < Peak && HomeGate::Radius(1, Arrival) == 0);
    }
    const int32 Ground = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Flyer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Flying; });
    if (Ground < 0 || Flyer < 0) return false;
    for (int32 Side : {0, 1})
    for (int32 Id : {39, 40})
    {
        G.Reset(Id);
        if (Side) Swap(G.Hands[0], G.Hands[1]);
        auto& Hand = G.Hands[Side];
        const int32 Team = Id == 40 ? Side : 1 - Side;
        const int32 Home = G.Castle[Team], Center = G.Castle[1 - Team];
        const int32 Near = G.Tiles[Center].Adjacent[0];
        int32 Far = INDEX_NONE;
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
            if (G.Distance(Near, I) == 2 && G.Tiles[I].CanStand(Team, false)) { Far = I; break; }
        if (Far < 0 || !G.GMSpawn(1 - Team, Near, Ground, false).IsEmpty() ||
            !G.GMSpawn(Team, Far, Ground, false).IsEmpty()) return false;
        Hand.Doubles = 1;
        const auto Before = G.StateHash();
        TestTrue(TEXT("No eligible soldiers preserves token, random state and double"), !G.AimSpecial(Side, 1, Near).IsEmpty()
            && !G.AimSpecial(Side, 1, G.Tiles.Num()).IsEmpty() && G.StateHash() == Before && G.Teleports.IsEmpty());
        const int32* Next = G.Tiles[Near].Adjacent.FindByPredicate([&](int32 I)
            { return G.Tiles[I].CanStand(Team, false); });
        if (!Next) return false;
        const int32 Adj = *Next;
        if (!G.GMSpawn(Team, Near, Ground, true).IsEmpty() || !G.GMSpawn(Team, Adj, Flyer, false).IsEmpty()) return false;
        auto& U = G.Army[2];
        U.Next = Adj;
        U.Progress = .47f;
        U.HoldEdge = true;
        U.HP = 17;
        U.NoHealUntil = 99;
        G.IndexArmy();
        TestTrue(TEXT("Both sides can target the center and six neighbors"), G.AimSpecial(Side, 1, Near).IsEmpty()
            && !Hand.Find(1) && Hand.Doubles == 0 && Hand.Count() == 1 && Hand.Slots[0].Special == G.SpecialPool[0]
            && G.Army[0].Cell == Near && G.Army[1].Cell == Far && G.Distance(U.Cell, Home) == 1
            && G.Distance(G.Army[3].Cell, Home) == 1 && G.Army[3].Cell != U.Cell);
        TestTrue(TEXT("Moving and flying units keep health, form and effects, releasing both reservations"),
            U.Form == EUnitForm::Advanced && U.HP == 17 && U.NoHealUntil == 99 && U.Next == INDEX_NONE &&
            !U.HoldEdge && U.Progress == 0 && G.Tiles[Near].Count[Team] == 0 && G.Tiles[Adj].Count[Team] == 0 &&
            G.Tiles[U.Cell].Occupants.Contains(2) && G.Tiles[U.Cell].Count[Team] == 1);
        TestTrue(TEXT("Gate records the departure leg, entrance, polarity and actual destination"),
            G.Teleports.Num() == 2 && G.Teleports[0].White == (Id == 40) && G.Teleports[0].From == Near &&
            G.Teleports[0].GateHome == Home && G.Teleports[1].GateHome == Home &&
            G.Teleports[0].Gate == Near && G.Teleports[0].Next == Adj && G.Teleports[0].Progress == .47f &&
            G.Teleports[0].To == U.Cell && G.Teleports[1].To == G.Army[3].Cell);
        for (int32 I = 0; I < FTeleport::GateMs / BattleTime::Ms; ++I) G.Step();
        TestTrue(TEXT("No lingering gates"), G.Teleports.IsEmpty());
    }
    const int32 At = G.Reset(39);
    const int32 Home = G.Castle[1];
    const auto& Ring = G.Tiles[Home].Adjacent;
    for (int32 I : Ring) G.Tiles[I].Site = ESite::Mine;
    G.Tiles[Ring[0]].Site = G.Tiles[Ring[1]].Site = ESite::Empty;
    G.Tiles[Ring[1]].Terrain = 102;
    for (int32 I = 0; I < 4; ++I)
        if (!G.GMSpawn(1, Ring[0], Ground, false).IsEmpty()) return false;
    for (int32 Card : {Ground, Ground, Flyer})
        if (!G.GMSpawn(1, At, Card, false).IsEmpty()) return false;
    TestTrue(TEXT("Overflow avoids buildings, full cells and ground-inaccessible water"),
        G.AimSpecial(0, 1, At).IsEmpty() && G.Tiles[Ring[0]].Count[1] == 5 && G.Army[4].Cell == Ring[0] &&
        G.Distance(G.Army[5].Cell, Home) == 2 && G.Army[6].Cell == Ring[1]);
    for (int32 Id : {39, 40})
    {
        G.Reset(Id);
        const int32 Team = Id == 40 ? 0 : 1;
        const int32 Cell = G.Tiles[G.Castle[1 - Team]].Adjacent[0];
        if (!G.GMSpawn(Team, Cell, Ground, false).IsEmpty() || !G.GMSpawn(1 - Team, Cell, Ground, false).IsEmpty())
            return false;
        G.Army[0].HP *= .25f;
        G.Tick = 0;
        G.Auto = true;
        G.Step();
        TestTrue(TEXT("Automatic play returns only the intended army"), G.Teleports.Num() == 1 &&
            G.Distance(G.Army[0].Cell, G.Castle[Team]) == 1 && G.Army[1].Cell == Cell && !G.Hands[0].Find(1));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTotemTest, "ZGame.Landscape.Hand.Tactics.HealingTotem",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTotemTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    const int32 Center = G.Reset(38), Unit = G.Deck[0][0];
    int32 Near = INDEX_NONE, Far = INDEX_NONE;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
    {
        if (G.Tiles[I].Terrain || G.Tiles[I].Site != ESite::Empty) continue;
        if (G.Distance(Center, I) == 1) Near = I;
        if (G.Distance(Center, I) == 2) Far = I;
    }
    for (int32 Cell : {Center, Near, Far, Near, Near, Center})
        if (!G.GMSpawn(G.Army.Num() == 3 ? 1 : 0, Cell, Unit, false).IsEmpty()) return false;
    for (auto& U : G.Army)
    {
        U.HP = G.MaxHP(U) * .2f;
        U.CastingUntil = 200;
    }
    // The enemy is within the blue castle's range. Keep the test free of unrelated damage.
    for (int32 Cell : G.Castle) G.Tiles[Cell].Cooldown = 10;
    G.Army[4].NoHealUntil = G.Tick + 2 * BattleTime::Hz + 1;
    G.Army[5].HP = G.MaxHP(G.Army[5]) - 1;
    const uint32 Hash = G.StateHash();
    TestTrue(TEXT("Invalid cell is inert"), !G.AimSpecial(0, 1, G.Tiles.Num()).IsEmpty() && Hash == G.StateHash());
    if (!G.AimSpecial(0, 1, Center).IsEmpty()) return false;
    const auto HasHP = [&](int32 I, float Fraction) {
        return FMath::IsNearlyEqual(G.Army[I].HP, G.MaxHP(G.Army[I]) * Fraction, .001f); };
    for (int32 N = 1; N <= 6 * BattleTime::Hz; ++N)
    {
        G.Step();
        const int32 Pulses = FMath::Min(5, N / BattleTime::Hz);
        if (G.Army.Num() != 6 || !HasHP(0, .2f + .1f * Pulses) || !HasHP(1, .2f + .1f * Pulses) || !HasHP(2, .2f) ||
            !HasHP(3, .2f) || !HasHP(4, .2f + .1f * FMath::Max(0, Pulses - 2)) ||
            (Pulses && !HasHP(5, 1.f)) || G.HandZones.Num() != int32(N < 5 * BattleTime::Hz))
        {
            AddError(FString::Printf(TEXT("Totem tick %d, zones=%d, units=%d"), N, G.HandZones.Num(), G.Army.Num()));
            for (const auto& U : G.Army)
                AddError(FString::Printf(TEXT("unit %d side=%d dist=%d HP=%g/%g"),
                    U.Serial, U.Side, G.Distance(U.Cell, Center), U.HP, G.MaxHP(U)));
            return false;
        }
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZNeutralSummonTest, "ZGame.Landscape.Hand.Tactics.Neutral",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZNeutralSummonTest::RunTest(const FString&)
{
    FTacticBattle G;
    if (!G.Ready()) return false;
    for (int32 Side : {0, 1})
    {
        G.Reset(41);
        if (Side) Swap(G.Hands[0], G.Hands[1]);
        const auto& Rule = G.HandConfig.Specials[G.SpecialPool[0]];
        const int32 Cell = G.Tiles[G.Castle[Side]].Adjacent[0];
        const int32 Card = G.PlayerCardCount + Rule.NeutralIndex;
        if (!TestTrue(TEXT("Only the neutral catalogue resolves the special target"),
            Rule.TargetsCell() && Rule.Params[0] == 2011 && Rule.Params[1] == 20 &&
            !G.Cards.IsValidIndex(Card) && G.CanSummonNeutral(Side, Rule, Cell))) return false;
        auto& Hand = G.Hands[Side];
        const auto Before = G.StateHash();
        TestTrue(TEXT("No immediate cast, building or enemy placement"),
            !G.UseSpecial(Side, 1).IsEmpty() && !G.AimSpecial(Side, 1, G.Castle[Side]).IsEmpty() &&
            !G.AimSpecial(Side, 1, G.Tiles[G.Castle[1 - Side]].Adjacent[0]).IsEmpty() && G.StateHash() == Before);
        const int32 Gold = G.Gold[Side];
        G.Tiles[Cell].Side = 1 - Side;
        if (!TestTrue(TEXT("One free summon, no GM, no capture"), G.AimSpecial(Side, 1, Cell).IsEmpty() &&
            !Hand.Find(1) && G.Gold[Side] == Gold && !G.GMUsed && G.Army.Num() == 1 &&
            G.Tiles[Cell].Side == 1 - Side && G.Tiles[Cell].Count[NeutralSide] == 1)) return false;
        auto& U = G.Army[0];
        const int32 Lifetime = Rule.Params[1] * BattleTime::Hz;
        const int32 End = G.Tick + Lifetime;
        TestTrue(TEXT("Four stars, both traits and no team ownership"),
            U.Card == Card && U.Side == NeutralSide && U.Form == EUnitForm::Advanced && U.HandStars == 4 &&
            G.Cards[Card].ReapSoul && U.VoidBody && U.Invincible(G.Tick) && !U.Shielded(G.Tick) &&
            U.ExpiresAt == End && !G.CanAimUnit(Side, ESpecialEffect::Recall, U) &&
            !G.CanAimUnit(1 - Side, ESpecialEffect::Learn, U) && !G.GMAddHandCard({INDEX_NONE, Card, 1}).IsEmpty());
        const float HP = U.HP;
        U.CastingUntil = End + 5;
        G.Meteors.Add({{INDEX_NONE, Side, INDEX_NONE, INDEX_NONE, EUnitForm::Standard}, Cell, G.Tick, G.Tick + 1, 2000000});
        for (int32 Step = 1; Step < Lifetime; ++Step) G.Step();
        if (!TestTrue(TEXT("Still alive after bombardment one tick before expiry"),
            G.Tick == End - 1 && G.Army.Num() == 1 && G.Army[0].HP == HP && G.Tiles[Cell].Side == 1 - Side))
            return false;
        const int32 Next = G.Tiles[Cell].Adjacent.Last();
        G.Army[0].Next = Next;
        G.IndexArmy();
        G.Step();
        TestTrue(TEXT("At expiry release both reservations without death, corpse, kill or shatter"),
            G.Tick == End && G.Army.IsEmpty() && !G.Tiles[Cell].Occupied() && !G.Tiles[Next].Occupied() && G.Deaths.IsEmpty() &&
            G.Fallen.IsEmpty() && G.RecentLosses[0].IsEmpty() && G.RecentLosses[1].IsEmpty() && !G.Kills[0] && !G.Kills[1]);

        G.Reset(41);
        const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
        if (!G.AimSpecial(0, 1, At).IsEmpty() || !G.GMSpawn(Side, At, G.Deck[0][0], false).IsEmpty()) return false;
        // Force the execution branch here. ReapedSoul covers separate 50% rolls in a mixed group.
        G.Cards[Card].ReapChance = 1.f;
        G.Army.Last().HP = 2000000;
        TestTrue(TEXT("Can hunt either side, cannot be targeted in return"),
            G.CanAttack(G.Army[0], G.Army[1]) && !G.CanAttack(G.Army[1], G.Army[0]));
        G.Step();
        TestTrue(TEXT("Nearest soldier dies regardless of cast side, no team kill credit"),
            G.Army.Num() == 1 && G.Army[0].Side == NeutralSide && !G.Kills[0] && !G.Kills[1]);
        G.Reset(41);
        if (Side) Swap(G.Hands[0], G.Hands[1]);
        const int32 Near = G.Tiles[G.Castle[Side]].Adjacent[0];
        if (!G.AimSpecial(Side, 1, Near).IsEmpty()) return false;
        auto Neighbors = G.Tiles[Near].Adjacent;
        Neighbors.Remove(G.Castle[Side]);
        if (!TestTrue(TEXT("Surround the reaper with buildings of both sides"), Neighbors.Num() >= 4 &&
            G.GMBuild(Side, Neighbors[0], ESite::Mine).IsEmpty() &&
            G.GMBuild(1 - Side, Neighbors[1], ESite::Tower, G.TowerRoot(1)).IsEmpty() &&
            G.GMBuild(1 - Side, Neighbors[2], ESite::Camp, G.Deck[Side][0]).IsEmpty())) return false;
        for (int32 I = 0; I < BattleTime::Hz; ++I) G.Step();
        if (!TestTrue(TEXT("No attack, pursuit or cooldown against castles, mines, towers or camps"),
            G.Winner == -2 && G.Impacts.IsEmpty() && G.ReapedSouls.IsEmpty() && G.Army.Num() == 1 &&
            G.Army[0].Cell == Near && G.Army[0].Next < 0 && G.Army[0].Cooldown == 0 &&
            G.Army[0].AI.Plan.Target.Kind == EAITarget::None &&
            !G.Tiles.ContainsByPredicate([](const FTile& T) { return T.Site != ESite::Empty && T.HP != T.MaxHP; })))
            return false;
        // A stale building order must not bypass the new target filter between AI decisions.
        auto& Brain = G.Army[0].AI;
        Brain.Plan = {EAIIntent::Attack, {EAITarget::Building, G.Tiles[Neighbors[0]].BuiltTick, Neighbors[0]}};
        Brain.NextDecision = G.Tick + 2;
        G.Step();
        TestTrue(TEXT("Cached building order is rejected"), G.Impacts.IsEmpty() && G.Army[0].Cooldown == 0);
        const int32 Radius = G.Cards[Card].ReapRadius;
        if (!TestEqual(TEXT("Harvest radius from skill parameter 2"), Radius, 8)) return false;
        auto OpenAt = [&](int32 Distance) -> int32
        {
            for (int32 I = 0; I < G.Tiles.Num(); ++I)
                if (G.Distance(Near, I) == Distance && !G.Tiles[I].Terrain && G.Tiles[I].Site == ESite::Empty)
                    return I;
            return INDEX_NONE;
        };
        const int32 Far = OpenAt(Radius + 1), Edge = OpenAt(Radius);
        if (!G.GMSpawn(1 - Side, Far, G.Deck[Side][0], false).IsEmpty()) return false;
        G.Army.Last().CastingUntil = G.Tick + 10;
        G.Step();
        TestTrue(TEXT("No pursuit on the ninth ring"), G.Army[0].Next < 0 &&
            G.Army[0].AI.Plan.Target.Kind == EAITarget::None && !G.CanAttack(G.Army[0], G.Army[1]));
        if (!G.GMSpawn(Side, Edge, G.Deck[Side][0], false).IsEmpty()) return false;
        G.Army.Last().CastingUntil = G.Tick + 10;
        const int32 Soldier = G.Army.Last().Serial;
        for (int32 I = 0; I < BattleTime::DecisionPeriod; ++I) G.Step();
        TestTrue(TEXT("Pursue the eighth ring past buildings without swinging at range"),
            G.Army[0].AI.Plan.Target.Kind == EAITarget::Unit && G.Army[0].AI.Plan.Target.Id == Soldier &&
            G.Army[0].Next >= 0 && G.Army[0].Cooldown == 0 && G.ReapedSouls.IsEmpty());
        G.Army.Last().Cell = Far;
        TestFalse(TEXT("Stop tracking a soldier that leaves the radius"), G.CanAttack(G.Army[0], G.Army.Last()));
        G.Step();
        TestEqual(TEXT("No aim at the stale target"), G.Army[0].AimCell, INDEX_NONE);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTacticReplayTest, "ZGame.Landscape.Hand.Tactics.Replay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTacticReplayTest::RunTest(const FString&)
{
    for (int32 Id : {15, 21, 38, 39, 40, 41, 43})
    {
        FBattle G;
        if (!G.Load(false)) return false;
        auto& Rules = G.HandConfig;
        Rules.Specials.RemoveAll([&](const FSpecialCard& Card) { return Card.Id != Id; });
        if (Rules.Specials.Num() != 1) return false;
        Rules.SpecialCount = 1;
        Rules.SpecialChance = HandRules::Scale;
        for (auto& Row : Rules.StarOdds)
        {
            Row[2] += Row[5];
            Row[5] = 0;
        }
        G.Start(G.MapFor(false), 643, true);
        G.RedAuto = false;
        FMatchSession Live, Replay;
        Live.Begin(G, 643);
        while (G.Tick < G.DrawInterval(0))
            if (!Live.Step(G)) return false;
        int32 At[2] = {G.Castle[0], G.Castle[1]};
        if (Id == 41)
            for (int32 Side : {0, 1})
                At[Side] = G.Tiles[G.Castle[Side]].Adjacent[0];
        if (Id == 39 || Id == 40)
            for (int32 Side : {0, 1})
            {
                for (int32 I = 0; I < G.Tiles.Num(); ++I)
                    if (G.CanDrop(Side, 1, I) && G.Distance(G.Castle[Side], I) > 2) { At[Side] = I; break; }
                if (!Live.Submit(G, Side, {EMatchOp::PlayCard, 1, At[Side]})) return false;
            }
        int32 Played[2] = {};
        for (int32 Side : {0, 1})
        {
            const int32 Token = G.Hands[Side].Slots[Rules.Opening].Token;
            Played[Side] = Token;
            const auto Command = Id == 15 ? FMatchInput::Pair(Token, 1, 2) :
                Id == 21 ? FMatchInput{EMatchOp::ChooseChest, Token, Side} :
                Id == 43 ? FMatchInput{EMatchOp::UseSpecial, Token} :
                           FMatchInput{EMatchOp::AimSpecial, Token, At[Id == 39 ? 1 - Side : Side]};
            if (!Live.Submit(G, Side, Command)) return false;
        }
        if (!Live.Step(G) || G.Hands[0].Find(Played[0]) || G.Hands[1].Find(Played[1])) return false;
        if (Id == 38 && G.HandZones.Num() != 2) return false;
        if (Id == 41 && (G.Army.Num() != 2 || G.GMUsed)) return false;
        if (Id == 43 && (!G.FortuneTicks(0) || !G.FortuneTicks(1))) return false;
        if ((Id == 39 || Id == 40) && G.Teleports.Num() != 2) return false;
        while (G.Winner == -2)
            if (!Live.Step(G)) return false;
        const auto Final = G.StateHash();
        const auto Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Tactics-"), TEXT(".zrp"));
        FMatchTape Tape;
        const bool Loaded = Live.Tape.Save(Path) && Tape.Load(Path, G);
        IFileManager::Get().Delete(*Path);
        if (!Loaded || !Replay.Replay(G, MoveTemp(Tape))) return false;
        while (G.Winner == -2 && Replay.Step(G)) {}
        if (!TestTrue(TEXT("Both sides replay their independent choices to the last tick"),
                      Replay.Error.IsEmpty() && G.StateHash() == Final)) return false;
    }
    return true;
}
#endif
