#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZHumanPassivesTest, "ZGame.Landscape.HumanPassives",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZHumanPassivesTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    for (int32 Id : {1001, 1002, 1003})
    {
        const int32 Index = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
        if (Index < 0) return false;
        const auto& Card = G.Cards[Index];
        const auto& Row = G.Data->GetArrayField(TEXT("units"))[Index]->AsObject();
        for (bool Advanced : {false, true})
        {
            const auto& Spec = Card.Spec(Advanced ? EUnitForm::Advanced : EUnitForm::Base);
            const auto& Levels = (Advanced ? Row->GetObjectField(TEXT("advStats")) : Row)->GetArrayField(TEXT("starStats"));
            for (int32 Stars = 0; Stars <= 4; ++Stars)
            {
                const auto& Level = Levels[Stars]->AsObject();
                const FFixed Attack = Spec.Attack * Level->GetNumberField(TEXT("atk"));
                const int32 Job = Level->GetIntegerField(TEXT("targetJob"));
                TestFixedEqual(*this, TEXT("Passive health"), Spec.MaxHP(Stars), float(Spec.HP * Level->GetNumberField(TEXT("hp"))), .001f);
                TestFixedEqual(*this, TEXT("Passive defense"), Spec.Armor(Stars), float(Spec.Defense * Level->GetNumberField(TEXT("def"))), .001f);
                TestFixedEqual(*this, TEXT("Passive move"), Spec.MoveScale(Stars), float(Level->GetNumberField(TEXT("speed"))), .001f);
                TestFixedEqual(*this, TEXT("No job bonus against buildings"), Spec.AttackPower(Stars), Attack, .001f);
                TestFixedEqual(*this, TEXT("Only the selected job gets the multiplier"), Spec.AttackPower(Stars, false, Job),
                          float(Attack * Level->GetNumberField(TEXT("jobMul"))), .001f);
                TestFixedEqual(*this, TEXT("Crit adds percentage points"), Spec.CritChance(Stars),
                          float(Spec.Crit + Level->GetNumberField(TEXT("critBonus"))), .001f);
                TestFixedEqual(*this, TEXT("Attack reach includes range skill"), Spec.AttackRange(Stars),
                          float(Spec.Range + Level->GetNumberField(TEXT("rangeBonus"))), .001f);
                TestFixedEqual(*this, TEXT("Cavalry mitigation matches export"), Spec.Multipliers(Stars).CavalryTaken,
                          float(Level->GetNumberField(TEXT("cavalryTaken"))), .001f);
                if (Id == 1002)
                {
                    TestFixedEqual(*this, TEXT("Pikeman no longer has 1001 HP boost"), Spec.MaxHP(Stars), Spec.HP, .001f);
                    TestFixedEqual(*this, TEXT("3073 unlocks at three stars"), Spec.Multipliers(Stars).CavalryTaken,
                                   Stars >= 3 ? FFixed::Percent(60) : FFixed(1), .001f);
                }
            }
        }
    }

    // Exercise both heavy forms against an ordinary attacker, independently of charge immunity.
    const int32 Guard = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    for (int32 Id : {1001, 1002})
    {
        const int32 Target = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
        G.Start(G.MapFor(false), 312);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        G.Programs[0].Add(1001, FAIProgram{}); // Make a normal strike instead of raising the shield.
        G.Programs[1].Add(Id, FAIProgram{});
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        G.Cards[Guard].Crit = 0;
        if (!G.GMSpawn(0, Cell, Guard, false).IsEmpty() || !G.GMSpawn(1, Cell, Target, true).IsEmpty()) return false;
        G.Army[1].Cooldown = 30;
        const FFixed Before = G.Army[1].HP;
        const FFixed Raw = G.EffectiveAttack(G.Army[0]) - G.Armor(G.Army[1]);
        const FFixed Taken = G.Cards[Target].AdvancedSpec.Multipliers(4).PhysicalTaken;
        G.Step();
        TestFixedEqual(*this, TEXT("Physical mitigation applies after armor"), Before - G.Army[1].HP, FMath::Max(FFixed(1), Raw * Taken), .001f);
    }

    // 3073 reduces all damage from cavalry (job 3: 1006, 2007) at 3*+ and stacks multiplicatively with 1030.
    // 1030 (advanced pikeman only) blocks both cavalry charge and 1054 even via EffectiveAttack directly.
    const int32 Pike = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1002; });
    const int32 Rider = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1006; });
    const int32 Knight = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
    if (Pike < 0 || Rider < 0 || Knight < 0) return false;
    G.Cards[Rider].Stars = 4;
    G.Cards[Rider].Crit = G.Cards[Rider].AdvancedSpec.Crit = 0;
    G.Cards[Knight].Crit = G.Cards[Knight].AdvancedSpec.Crit = 0;
    const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
    auto SetupDuel = [&](int32 AttackerCard, int32 PikeStars, bool AdvancedPike)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        G.Programs[0].Add(G.Cards[AttackerCard].Id, FAIProgram{});
        G.Programs[1].Add(1002, FAIProgram{});
        for (auto& Tile : G.Tiles) Tile.Terrain = 0;
        G.Tiles[G.Castle[0]].Cooldown = G.Tiles[G.Castle[1]].Cooldown = 100;
        G.Cards[Pike].Stars = PikeStars;
        if (!G.GMSpawn(0, Cell, AttackerCard, false).IsEmpty() || !G.GMSpawn(1, Cell, Pike, AdvancedPike).IsEmpty())
            return false;
        G.Army[1].HandStars = PikeStars;
        G.Army[1].Cooldown = 30;
        return true;
    };
    for (int32 AttackerCard : {Rider, Knight})
    {
        for (int32 PikeStars : {2, 3})
            for (bool AdvancedPike : {false, true})
            {
                if (!SetupDuel(AttackerCard, PikeStars, AdvancedPike)) return false;
                const auto& Spec = G.Cards[Pike].Spec(AdvancedPike ? EUnitForm::Advanced : EUnitForm::Base);
                const auto Mul = Spec.Multipliers(PikeStars);
                const FFixed ExpectedAttack = G.EffectiveAttack(G.Army[0], false, &G.Army[1]);
                if (AttackerCard == Rider)
                {
                    const FFixed BasePower = G.Cards[Rider].AttackPower(4);
                    TestFixedEqual(*this, TEXT("EffectiveAttack blocks 1054 and charge only against 1030"),
                                   ExpectedAttack, BasePower * (AdvancedPike ? FFixed(1) : G.Cards[Rider].Cavalry.InfantryStrikeMul), .001f);
                    TestFixedEqual(*this, TEXT("EffectiveAttack blocks charge bonus only against 1030"),
                                   G.EffectiveAttack(G.Army[0], true, &G.Army[1]),
                                   BasePower * (AdvancedPike ? FFixed(1) : G.Cards[Rider].Cavalry.ChargeAttackMul * G.Cards[Rider].Cavalry.InfantryStrikeMul), .001f);
                }
                const FFixed Before = G.Army[1].HP;
                const FFixed AfterArmor = ExpectedAttack - G.Armor(G.Army[1]);
                const FFixed Expected = FMath::Max(FFixed(1), AfterArmor * Mul.PhysicalTaken * Mul.CavalryTaken);
                G.Step();
                TestFixedEqual(*this, TEXT("3073 stacks multiplicatively with 1030 against job-3 attackers"),
                               Before - G.Army[1].HP, Expected, .001f);
            }
    }
    // Non-cavalry attacker (1001, job 1) must not trigger 3073.
    if (!SetupDuel(Guard, 3, false)) return false;
    {
        const FFixed Before = G.Army[1].HP;
        const FFixed Expected = FMath::Max(FFixed(1), G.EffectiveAttack(G.Army[0], false, &G.Army[1]) - G.Armor(G.Army[1]));
        G.Step();
        TestFixedEqual(*this, TEXT("3073 does not reduce damage from non-cavalry"), Before - G.Army[1].HP, Expected, .001f);
    }
    // Damage floor of 1 holds when 3073 reduces damage below 1.
    const FFixed SavedDef = G.Cards[Pike].Defense;
    G.Cards[Pike].Defense = 100;
    if (!SetupDuel(Rider, 3, false))
    {
        G.Cards[Pike].Defense = SavedDef;
        return false;
    }
    {
        const FFixed Before = G.Army[1].HP;
        G.Step();
        G.Cards[Pike].Defense = SavedDef;
        TestFixedEqual(*this, TEXT("Damage floor holds with 3073"), Before - G.Army[1].HP, FFixed(1), .001f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerPassivesTest, "ZGame.Landscape.TowerPassives",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerPassivesTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    for (int32 Kind : {1, 3})
        for (bool Bonus : {false, true})
        {
            G.Start(G.MapFor(false), 312);
            G.Tick = 0;
            G.Auto = G.RedAuto = false;
            for (auto& Tile : G.Tiles) Tile.Terrain = 0;
            const int32 Cell = G.Cols / 2 - 1;
            const int32 Tower = G.TowerRoot(Kind);
            const auto& Row = G.Towers[Tower];
            const int32 Id = Kind == 1 ? 2004 : 1001;
            const int32 Victim = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            if (Victim < 0 || !G.GMBuild(0, Cell, ESite::Tower, Tower).IsEmpty() ||
                !G.GMSpawn(1, Cell + 1, Victim, false).IsEmpty()) return false;
            auto& U = G.Army[0];
            U.HandStars = 0;
            U.Cooldown = 30;
            // 3001 targets job 7. Compare the actual flying assassin with a job-7 control.
            if (Kind == 1 && Bonus)
                G.Cards[Victim].JobId = 7;
            if (Kind == 3)
                G.Cards[Victim].Defense = Bonus ? 5.f : 2.f;
            G.Tiles[Cell].Cooldown = 0;
            const float Power = Row->GetNumberField(TEXT("atk")) * (Kind == 1 && Bonus ? Row->GetNumberField(TEXT("bonusMul")) : 1.);
            const FFixed Defense = G.Armor(U) * (Kind == 3 ? .8f : 1.f);
            const FFixed Before = U.HP;
            G.Step();
            if (G.Impacts.IsEmpty()) return false;
            const FFixed Hit = FMath::Max(FFixed(1), Power * (G.Impacts[0].Critical ? 1.5f : 1.f) - Defense);
            TestFixedEqual(*this, TEXT("Only arrows retain the job multiplier. Insight no longer increases damage against armor."),
                      Before - G.Army[0].HP, Hit, .001f);
        }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCavalryTest, "ZGame.Landscape.Cavalry",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZCavalryTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Load cavalry table"), G.Load()))
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Rider = Find(1006), Pike = Find(1002), Archer = Find(1003), Gargoyle = Find(2004);
    if (Rider < 0 || Pike < 0 || Archer < 0 || Gargoyle < 0)
        return false;
    auto& Card = G.Cards[Rider];
    auto Near = [](FFixed A, FFixed B) { return FixedNear(A, B, .001f); };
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
    auto Duel = [&](bool Advanced, int32 Enemy, bool EnemyAdvanced = false)
    {
        if (!G.GMSpawn(0, Cell, Rider, Advanced).IsEmpty() || !G.GMSpawn(1, Cell, Enemy, EnemyAdvanced).IsEmpty())
            return false;
        G.Army[1].HP = 1000;
        G.Army[1].Cooldown = 100;
        return true;
    };

    const FFixed RiderPower = Card.Attack * 1.15f;
    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        Reset(Stars);
        if (!Duel(false, Archer))
            return false;
        TestTrue(TEXT("Only the second star improves movement"), Near(G.MoveRate(G.Army[0]), Stars >= 2 ? 1.15f : 1.f));
        TestTrue(TEXT("Four stars alone do not promote the rider"), Card.BattleForm(0, EUnitForm::Standard) == EUnitForm::Base);
        G.Army[0].ChargeTicks = 10;
        G.Step();
        const FFixed Power = RiderPower * (Stars == 4 ? 1.3f : 1.f);
        TestTrue(TEXT("Attack boost, assassin bonus and interruption of a short run"),
                 G.Army[0].ChargeTicks == 0 && Near(1000 - G.Army[1].HP, Power - G.Cards[Archer].Defense));

        Reset(Stars);
        if (!Duel(false, Rider))
            return false;
        G.Army[1].Cooldown = 0;
        G.Step();
        TestTrue(TEXT("Only star three upgrades armor, both sides use their own stars and neither is infantry"),
                 Near(300 - G.Army[0].HP, RiderPower - (Stars >= 3 ? 4.6f : 4.f)) &&
                 Near(1000 - G.Army[1].HP, RiderPower - 4.6f));
    }

    for (bool Royal : {false, true})
    {
        Reset(4);
        const auto& C = Card.Spec(Royal ? EUnitForm::Advanced : EUnitForm::Base);
        const FFixed Power = C.Attack * 1.15f;
        const int32 Ticks = BattleTime::FromTenths(Royal ? 20 : 25);
        const float Speed = Royal ? 3.f : 2.f, Damage = Royal ? 2.5f : 2.f;
        TestFixedEqual(*this, TEXT("1054 excludes flying warriors"), C.AttackPower(4, false, 1, true), Power);
        for (bool Obsidian : {false, true})
            for (bool Charge : {false, true})
            {
                Reset(4);
                if (!Duel(Royal, Gargoyle, Obsidian)) return false;
                G.Army[0].ChargeTicks = Charge ? Ticks : 0;
                const FFixed Defense = G.Armor(G.Army[1]);
                G.Step();
                TestFixedEqual(*this, TEXT("1054 excludes flying assassins but preserves charge"),
                               1000 - G.Army[1].HP, Power * (Charge ? Damage : 1.f) - Defense);
            }

        Reset(4);
        if (!Duel(Royal, Gargoyle)) return false;
        G.Army[1].StoneStart = G.Tick;
        G.Army[1].StoneUntil = G.Tick + BattleTime::Hz;
        G.Step();
        TestFixedEqual(*this, TEXT("Stone form changes armor without changing movement type"),
                       1000 - G.Army[1].HP, Power - G.Armor(G.Army[1]));

        Reset(4);
        if (!G.GMSpawn(0, Cell - 8, Rider, Royal).IsEmpty())
            return false;
        int32 Moved = 0;
        for (int32 I = 0; I < 3 * BattleTime::Hz + 10 && Moved < Ticks; ++I)
        {
            const auto& U = G.Army[0];
            const int32 Start = U.Cell;
            const FFixed Progress = U.Progress;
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
        const FFixed Armor = G.Cards[Pike].Armor(4);
        const FFixed PikeTaken = G.Cards[Pike].Multipliers(4).CavalryTaken;
        TestTrue(TEXT("Warrior bonus and charge stack once, reduced by 3073, with the finisher's contact time"),
                 G.Army[0].ChargeTicks == INDEX_NONE && G.Army[0].ChargeFinish &&
                 Near(1000 - G.Army[1].HP, (Power * Damage * 1.3f - Armor) * PikeTaken) &&
                 G.Impacts.Num() == 1 && G.Impacts[0].DelayMs == 190);
        const FFixed HP = G.Army[1].HP;
        for (int32 I = 0; I < BattleTime::FromTenths(15) && G.Army[1].HP == HP; ++I)
            G.Step();
        TestTrue(TEXT("Follow-up is an ordinary strike, keeping the job bonus and 3073"),
                 Near(HP - G.Army[1].HP, (Power * 1.3f - Armor) * PikeTaken) && !G.Impacts.IsEmpty() && G.Impacts.Last().DelayMs == C.ImpactMs);

        Reset(4);
        if (!Duel(Royal, Pike, true))
            return false;
        G.Army[0].ChargeTicks = Ticks;
        G.Step();
        const auto AdvMul = G.Cards[Pike].AdvancedSpec.Multipliers(4);
        const FFixed AdvExpected = (Power - G.Cards[Pike].AdvancedSpec.Armor(4)) * AdvMul.PhysicalTaken * AdvMul.CavalryTaken;
        TestTrue(TEXT("1030 spends the charge without a finisher or either bonus, stacking with 3073"),
                 G.Army[0].ChargeTicks == INDEX_NONE && !G.Army[0].ChargeFinish &&
                 Near(1000 - G.Army[1].HP, AdvExpected));
        const FFixed AdvHP = G.Army[1].HP;
        for (int32 I = 0; I < BattleTime::FromTenths(15) && G.Army[1].HP == AdvHP; ++I)
            G.Step();
        TestTrue(TEXT("1030 also blocks 1054 on ordinary follow-up attacks, stacking with 3073"),
                 Near(AdvHP - G.Army[1].HP, AdvExpected) && !G.Impacts.IsEmpty() && G.Impacts.Last().DelayMs == C.ImpactMs);

        Reset(4);
        if (!G.GMBuild(1, Cell + 1, ESite::Mine).IsEmpty() || !G.GMSpawn(0, Cell, Rider, Royal).IsEmpty())
            return false;
        G.Army[0].ChargeTicks = Ticks;
        const FFixed Before = G.Tiles[Cell + 1].HP;
        G.Step();
        TestTrue(TEXT("Buildings take charge but no infantry bonus"), Near(Before - G.Tiles[Cell + 1].HP, Power * Damage));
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
