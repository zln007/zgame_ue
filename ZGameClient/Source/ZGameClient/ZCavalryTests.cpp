#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCavalryTest, "ZGame.Landscape.Cavalry",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCavalryTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Load cavalry table"), G.Load()))
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Rider = Find(1006), Pike = Find(1002), Archer = Find(1003);
    if (Rider < 0 || Pike < 0 || Archer < 0)
        return false;
    auto& Card = G.Cards[Rider];
    auto Near = [](float A, float B) { return FMath::IsNearlyEqual(A, B, .001f); };
    int32 Cell = 0;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 2;
        G.Gold[1] = 0;
        Card.Stars = Stars;
        Card.Advanced = false;
        Card.Crit = Card.AdvancedSpec.Crit = 0;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& Tile : G.Tiles)
        {
            Tile.Terrain = 0;
            Tile.Cooldown = 100;
        }
    };
    auto Duel = [&](bool Advanced, int32 Enemy, bool Fortified = false)
    {
        if (!G.GMSpawn(0, Cell, Rider, Advanced).IsEmpty() || !G.GMSpawn(1, Cell, Enemy, Fortified).IsEmpty())
            return false;
        G.Army[1].HP = 1000;
        G.Army[1].Cooldown = 100;
        return true;
    };

    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        Reset(Stars);
        if (!Duel(false, Archer))
            return false;
        TestTrue(TEXT("Only the second star improves movement"), Near(G.MoveRate(G.Army[0]), Stars >= 2 ? 1.15f : 1.f));
        TestTrue(TEXT("Four stars alone do not promote the rider"), Card.BattleForm(0, EUnitForm::Standard) == EUnitForm::Base);
        G.Army[0].ChargeTicks = 10;
        G.Step();
        const float Power = 28 * 1.15f * (Stars == 4 ? 1.3f : 1.f);
        TestTrue(TEXT("Attack boost, assassin bonus and interruption of a short run"),
                 G.Army[0].ChargeTicks == 0 && Near(1000 - G.Army[1].HP, Power - G.Cards[Archer].Defense));

        Reset(Stars);
        if (!Duel(false, Rider))
            return false;
        G.Army[1].Cooldown = 0;
        G.Step();
        TestTrue(TEXT("Only star three upgrades armor, both sides use their own stars and neither is infantry"),
                 Near(300 - G.Army[0].HP, 32.2f - (Stars >= 3 ? 4.6f : 4.f)) &&
                 Near(1000 - G.Army[1].HP, 32.2f - 4.6f));
    }

    for (bool Royal : {false, true})
    {
        Reset(4);
        const auto& C = Card.Spec(Royal ? EUnitForm::Advanced : EUnitForm::Base);
        const int32 Ticks = BattleTime::FromTenths(Royal ? 20 : 25);
        const float Speed = Royal ? 3.f : 2.f, Damage = Royal ? 2.5f : 2.f;
        if (!G.GMSpawn(0, Cell - 8, Rider, Royal).IsEmpty())
            return false;
        int32 Moved = 0;
        for (int32 I = 0; I < 3 * BattleTime::Hz + 10 && Moved < Ticks; ++I)
        {
            const auto& U = G.Army[0];
            const int32 Start = U.Cell;
            const float Progress = U.Progress;
            G.Step();
            if (U.Cell != Start || U.Progress > Progress)
                ++Moved;
            if (!TestTrue(*FString::Printf(TEXT("Only moving ticks count across tiles: tick %d, moved %d, charge %d, next %d, slot %d"),
                                          G.Tick, Moved, U.ChargeTicks, U.Next, U.SkillSlot),
                          U.ChargeTicks == Moved && (U.SkillSlot == 5) == (Moved == Ticks)))
                return false;
        }
        TestTrue(TEXT("The form selects one charge, multiplied by the star-two speed"),
                 Moved == Ticks && C.ChargeMs == Ticks * BattleTime::Ms && Near(G.MoveRate(G.Army[0]), 1.15f * Speed));
        G.Army[0].Frost.Until = G.Tick + 2;
        G.Step();
        TestTrue(TEXT("Freeze clears a charged run but does not spend it"),
                 !G.Army[0].ChargeTicks && !G.Army[0].SkillSlot && !G.MoveRate(G.Army[0]));

        Reset(4);
        if (!Duel(Royal, Pike))
            return false;
        G.Army[0].ChargeTicks = Ticks;
        G.Step();
        const float Armor = G.Cards[Pike].Armor(4);
        TestTrue(TEXT("Warrior bonus and charge stack once, with the finisher's contact time"),
                 G.Army[0].ChargeTicks == INDEX_NONE && G.Army[0].ChargeFinish &&
                 Near(1000 - G.Army[1].HP, 32.2f * Damage * 1.3f - Armor) &&
                 G.Impacts.Num() == 1 && G.Impacts[0].DelayMs == 190);
        const float HP = G.Army[1].HP;
        for (int32 I = 0; I < BattleTime::FromTenths(15) && G.Army[1].HP == HP; ++I)
            G.Step();
        TestTrue(TEXT("Follow-up is an ordinary strike, keeping the job bonus"),
                 Near(HP - G.Army[1].HP, 32.2f * 1.3f - Armor) && !G.Impacts.IsEmpty() && G.Impacts.Last().DelayMs == C.ImpactMs);

        Reset(4);
        if (!Duel(Royal, Pike, true))
            return false;
        G.Army[0].ChargeTicks = Ticks;
        G.Step();
        TestTrue(TEXT("1030 spends the charge without a finisher or either bonus"),
                 G.Army[0].ChargeTicks == INDEX_NONE && !G.Army[0].ChargeFinish &&
                 Near(1000 - G.Army[1].HP, (32.2f - G.Cards[Pike].AdvancedSpec.Armor(4)) * .8f));

        Reset(4);
        if (!G.GMBuild(1, Cell + 1, ESite::Mine).IsEmpty() || !G.GMSpawn(0, Cell, Rider, Royal).IsEmpty())
            return false;
        G.Army[0].ChargeTicks = Ticks;
        const float Before = G.Tiles[Cell + 1].HP;
        G.Step();
        TestTrue(TEXT("Buildings take charge but no infantry bonus"), Near(Before - G.Tiles[Cell + 1].HP, 32.2f * Damage));
    }

    Reset(4);
    Card.Advanced = true;
    if (!G.GMBuild(0, Cell, ESite::Camp, Rider).IsEmpty())
        return false;
    G.Gold[0] = Card.CampUpgradePrice;
    if (!G.Upgrade(0, Cell).IsEmpty())
        return false;
    G.Tiles[Cell].Timer = Card.AdvancedSpec.Spawn;
    G.Step();
    TestTrue(TEXT("Promoted camp deploys a royal rider without promoting the opponent or explicit GM base form"),
             G.Army.Num() == 1 && G.Army[0].Form == EUnitForm::Advanced &&
             Card.BattleForm(1, EUnitForm::Standard) == EUnitForm::Base && Card.BattleForm(0, EUnitForm::Base) == EUnitForm::Base);
    return true;
}
#endif
