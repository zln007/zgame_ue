#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSkeletonTest, "ZGame.Landscape.Skeleton",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSkeletonTest::RunTest(const FString&)
{
    FUnitDeath Death{};
    Death.RecordedTick = 5;
    const int32 StartMs = Death.RecordedTick * BattleTime::Ms;
    Death.ContactMs = StartMs + 350;
    TestEqual(TEXT("Advance until impact"), Death.PendingMs(StartMs + 180), 180);
    TestEqual(TEXT("Shatter keeps the impact pose"), Death.PendingMs(StartMs + 420), 350);
    FBattle G;
    if (!TestTrue(TEXT("Load skeleton passives"), G.Load()))
        return false;
    const int32 Index = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2001; });
    if (Index < 0)
        return false;
    auto& Card = G.Cards[Index];
    Card.Crit = Card.AdvancedSpec.Crit = 0; // Exercise both sides' attack and armor without random crits.
    const FFixed BaseHit = Card.Attack * 1.1f;
    const FFixed WarriorHit = Card.AdvancedSpec.Attack * 1.3f;
    int32 Cell = 0;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 2;
        G.Gold[1] = 0;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        Card.Stars = Stars;
        Card.Advanced = false;
        for (auto& Tile : G.Tiles)
            Tile.Terrain = 0;
    };

    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        Reset(Stars);
        if (!G.GMSpawn(0, Cell, Index, false).IsEmpty() || !G.GMSpawn(1, Cell, Index, false).IsEmpty())
            return false;
        TestFixedEqual(*this, TEXT("1001 applies once on spawn"), G.Army[0].HP, 99.f);
        TestFixedEqual(*this, TEXT("Health cap includes 1001"), G.MaxHP(G.Army[0]), 99.f);
        G.Step();
        TestFixedEqual(*this, TEXT("1004 unlocks at two stars against a four-star enemy"),
                  G.Army[0].HP, 99.f - BaseHit + (Stars >= 2 ? 1.1f : 1.f), .001f);
        TestFixedEqual(*this, TEXT("1002 unlocks at three stars against boosted armor"),
                  G.Army[1].HP, 99.f - (Stars >= 3 ? BaseHit : Card.Attack) + 1.1f, .001f);

        Reset(Stars);
        if (!G.GMSpawn(0, Cell, Index, false).IsEmpty())
            return false;
        G.Army[0].Next = Cell + 1;
        G.Step();
        TestFixedEqual(*this, TEXT("1008 changes actual travel only at four stars"),
                  G.Army[0].Progress, (Stars == 4 ? 1.43f : 1.3f) * BattleTime::Seconds, .0001f);
    }

    Reset(4);
    Card.Advanced = true;
    auto& Camp = G.Tiles[Cell];
    Camp.Site = ESite::Camp;
    Camp.Side = 0;
    Camp.Card = Index;
    Camp.HP = Camp.MaxHP = Card.BuildingHP;
    G.Deck[0] = G.Deck[1];
    G.Gold[0] = Card.CampUpgradePrice;
    if (!G.Upgrade(0, Cell).IsEmpty())
        return false;
    Camp.Timer = Card.AdvancedSpec.Spawn;
    G.Step();
    if (!TestTrue(TEXT("Upgraded camp produces a skeleton warrior"),
                  G.Army.Num() == 1 && G.Army[0].Form == EUnitForm::Advanced))
        return false;
    const auto& Warrior = Card.Spec(G.Army[0].Form);
    TestFixedEqual(*this, TEXT("1020 stacks additively with 1001"), G.Army[0].HP, 117.f, .001f);
    TestFixedEqual(*this, TEXT("1020 stacks additively with 1002"), Warrior.AttackPower(4), WarriorHit, .001f);
    TestFixedEqual(*this, TEXT("1020 stacks additively with 1004"), Warrior.Armor(4), 1.3f, .001f);
    TestFixedEqual(*this, TEXT("1020 does not boost movement"), Warrior.Speed * Warrior.MoveScale(4), 1.43f, .001f);
    TestTrue(TEXT("Enemy camp and explicit base form do not inherit the breakthrough"),
             Card.BattleForm(1, EUnitForm::Standard) == EUnitForm::Base &&
             G.GMSpawn(0, Cell + 2, Index, false).IsEmpty() && G.Army.Last().HP == 99.f);

    Reset(1);
    if (!G.GMSpawn(0, Cell, Index, true).IsEmpty() || !G.GMSpawn(1, Cell, Index, false).IsEmpty())
        return false;
    G.Step();
    TestFixedEqual(*this, TEXT("Explicit warrior keeps enhanced armor with a one-star player card"),
              G.Army[0].HP, 117.f - BaseHit + 1.3f, .001f);
    TestFixedEqual(*this, TEXT("Explicit warrior uses promoted damage against base armor"),
              G.Army[1].HP, 99.f - WarriorHit + 1.1f, .001f);
    return true;
}
#endif
