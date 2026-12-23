#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandFormStats, "ZGame.Landscape.Hand.FormStats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandFormStats::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    for (int32 I = 0; I < G.PlayerCardCount; ++I)
    {
        const auto& Base = G.Cards[I];
        const auto& Adv = Base.AdvancedSpec;
        // Compare the table rows before any skill, equipment or aura multipliers.
        TestTrue(*FString::Printf(TEXT("Career %d has distinct combat stats at breakthrough"), Base.Id),
            Base.HP != Adv.HP || Base.Attack != Adv.Attack || Base.Knowledge != Adv.Knowledge ||
            Base.Defense != Adv.Defense || Base.Crit != Adv.Crit || Base.Range != Adv.Range ||
            Base.Speed != Adv.Speed || Base.Interval != Adv.Interval);

        G.Start(G.MapFor(false), 312, true);
        G.Tick = 0;
        for (int32 Side : {0, 1})
        {
            auto& Hand = G.Hands[Side];
            const int32 Cell = G.Tiles[G.Castle[Side]].Adjacent[0];
            for (int32 Level : {4, HandRules::Breakthrough})
            {
                const int32 Token = Hand.NextToken++;
                Hand.Slots[0] = {Token, I, Level};
                G.Gold[Side] = G.HandConfig.Cost[Base.Rank - 1];
                if (!TestTrue(TEXT("Deploy at the same price"), G.PlayCard(Side, Token, Cell).IsEmpty() && !G.Gold[Side]))
                    return false;
                const auto& U = G.Army.Last();
                const bool Promoted = Level == HandRules::Breakthrough;
                const auto& Spec = Promoted ? Adv : Base.Spec(EUnitForm::Base);
                TestTrue(*FString::Printf(TEXT("Career %d, side %d, level %d uses its own form"), Base.Id, Side, Level),
                    U.Card == I && U.Stars(Base) == 4 && U.Form == (Promoted ? EUnitForm::Advanced : EUnitForm::Base) &&
                    FixedNear(U.HP, Spec.MaxHP(4)) && FixedNear(G.Armor(U), Spec.Armor(4)) &&
                    FixedNear(G.EffectiveAttack(U, FBattle::FAuras{}, false), Spec.AttackPower(4)));
            }
        }
    }
    return true;
}

// Opt-in batch. Keep wall clock, rendering, saved progression and deck ownership out of the comparison.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHandPacing, "ZGame.Balance.Pacing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHandPacing::RunTest(const FString&)
{
    int32 Count = 60, First = 1;
    FParse::Value(FCommandLine::Get(), TEXT("ZBalanceSeeds="), Count);
    FParse::Value(FCommandLine::Get(), TEXT("ZBalanceFirst="), First);
    if (Count <= 0 || Count > 10000 || First < 0 || First > MAX_int32 - Count) return false;
    FBattle G;
    if (!G.Load()) return false;
    // Opt-in comparisons use the same maps, seeds and loadouts without changing exported rules.
    auto& Rules = G.HandConfig;
    int32 BaseMs = (Rules.Interval + Rules.DrawBonus) * BattleTime::Ms;
    FParse::Value(FCommandLine::Get(), TEXT("ZBalanceBaseMs="), BaseMs);
    FParse::Value(FCommandLine::Get(), TEXT("ZBalanceTroops="), Rules.TroopCapacity);
    FParse::Value(FCommandLine::Get(), TEXT("ZBalanceSpecials="), Rules.SpecialCapacity);
    if (BaseMs <= 0 || BaseMs > 180000 || BaseMs % BattleTime::Ms ||
        Rules.TroopCapacity < FMath::Max(2, Rules.Opening) || Rules.TroopCapacity >= HandRules::MaxCards ||
        Rules.SpecialCapacity < 1 || Rules.SpecialCapacity > HandRules::MaxCards - Rules.TroopCapacity) return false;
    Rules.Interval = BaseMs / BattleTime::Ms - Rules.DrawBonus;
    if (Rules.Interval <= 2 * Rules.SpeedupStep) return false;
    int64 SideTicks = 0, TroopFull = 0, SpecialFull = 0;
    TArray<int32> Decks[] = {G.Deck[0], G.Deck[1]};
    for (int32 Side : {0, 1})
    {
        const FString Key = FString::Printf(TEXT("ZBalanceDeck%d="), Side);
        FString List;
        if (FParse::Value(FCommandLine::Get(), *Key, List))
        {
            TArray<FString> Parts;
            List.ParseIntoArray(Parts, TEXT("-"), false);
            Decks[Side].Reset();
            for (const FString& Part : Parts)
            {
                int32 Id = 0;
                if (!Part.IsNumeric() || !LexTryParseString(Id, *Part) || Part != FString::FromInt(Id))
                {
                    AddError(Key + TEXT("expected career IDs separated by hyphens"));
                    return false;
                }
                Decks[Side].Add(G.Cards.IndexOfByPredicate([Id](const FCard& Card) { return Card.Id == Id; }));
            }
            if (!TestTrue(*(Key + TEXT("legal battle deck")), G.ValidDeck(Decks[Side]))) return false;
        }
        AddInfo(Key + FString::JoinBy(Decks[Side], TEXT("-"), [&](int32 Index) { return FString::FromInt(G.Cards[Index].Id); }));
    }
    for (auto& Card : G.Cards)
    {
        Card.Stars = 4;
        Card.Advanced = false;
    }
    // Keep the individual times. The median of four matchup medians is not the overall median.
    TArray<int32> AllTimes;
    auto Report = [&](const FString& Label, TArray<int32>& Times)
    {
        Times.Sort();
        const int32 N = Times.Num();
        int64 Sum = 0;
        int32 Under45 = 0, Under60 = 0, Under90 = 0, Limit = 0, WithinThreeMinutes = 0;
        for (int32 Tick : Times)
        {
            Sum += Tick;
            if (Tick < 45 * BattleTime::Hz) ++Under45;
            if (Tick < 60 * BattleTime::Hz) ++Under60;
            if (Tick < 90 * BattleTime::Hz) ++Under90;
            if (Tick == BattleTime::Limit) ++Limit;
            if (Tick + BattleTime::Countdown <= 180 * BattleTime::Hz) ++WithinThreeMinutes;
        }
        AddInfo(FString::Printf(TEXT("%s, mean=%.2fs median=%.2fs p90=%.2fs under60=%d atLimit=%d under45=%d under90=%d within180WithCountdown=%d"),
            *Label, double(Sum) / N * BattleTime::Step, (Times[(N - 1) / 2] + Times[N / 2]) * .5 * BattleTime::Step,
            Times[FMath::DivideAndRoundUp(9 * N, 10) - 1] * BattleTime::Step,
            Under60, Limit, Under45, Under90, WithinThreeMinutes));
    };
    for (int32 Blue : {0, 1})
        for (int32 Red : {0, 1})
        {
            G.Deck[0] = Decks[Blue];
            G.Deck[1] = Decks[Red];
            TArray<int32> Times;
            int32 Wins[2] = {};
            for (int32 Map = 0; Map < G.Maps.Num(); ++Map)
                for (int32 Seed = First; Seed < First + Count; ++Seed)
                {
                    G.Start(Map, Seed, true);
                    G.Auto = G.RedAuto = true;
                    while (G.Winner == -2 && G.Tick < BattleTime::Limit)
                    {
                        G.Step();
                        if (G.Tick <= 0) continue;
                        for (const auto& Hand : G.Hands)
                        {
                            ++SideTicks;
                            TroopFull += Hand.FreeSlot(Rules) < 0;
                            SpecialFull += Hand.FreeSlot(Rules, true) < 0;
                        }
                    }
                    if (G.Winner < -1 || G.Winner > 1 || G.Tick <= 0) return false;
                    if (G.Winner >= 0) ++Wins[G.Winner];
                    Times.Add(G.Tick);
                }
            if (Times.IsEmpty()) return false;
            AllTimes.Append(Times);
            Report(FString::Printf(TEXT("Decks %d/%d, seeds %d..%d, n=%d, wins=%d/%d"),
                Blue, Red, First, First + Count - 1, Times.Num(), Wins[0], Wins[1]), Times);
        }
    AddInfo(FString::Printf(TEXT("Hand slots=%d+%d baseMs=%d full troop=%.3f%% special=%.3f%% of side ticks"),
        Rules.TroopCapacity, Rules.SpecialCapacity, BaseMs, 100. * TroopFull / SideTicks, 100. * SpecialFull / SideTicks));
    Report(FString::Printf(TEXT("All decks, seeds %d..%d, n=%d"), First, First + Count - 1, AllTimes.Num()), AllTimes);
    return true;
}
#endif
