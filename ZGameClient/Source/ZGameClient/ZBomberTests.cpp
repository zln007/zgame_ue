#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBomberTest, "ZGame.Landscape.Bomber",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FZBomberTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Load exported skills"), G.Load()))
        return false;
    const int32 Id = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1005; });
    const int32 Target = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    const int32 Knight = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
    if (Id < 0 || Target < 0 || Knight < 0)
        return false;
    auto& Card = G.Cards[Id];
    const auto& Adv = Card.AdvancedSpec;
    TestTrue(TEXT("The siege link matches the attack tooltip"), Card.Traits[0].Links.Num() == 1 &&
             Card.Traits[0].Links[0].Body == G.SiegeAttackTip.Detail);
    TestTrue(TEXT("1015 displays the attack formula"), Card.Traits[0].Detail.Contains(TEXT("攻击x2+50")));
    for (const auto* Spec : {&Card.Spec(EUnitForm::Base), &Adv})
    {
        const auto& Rules = Spec->Bomber;
        TestTrue(TEXT("Both forms load the siege formula and three-tick impact"),
                 Rules.Kind == EDamageKind::Siege && Rules.AttackMul == 2 && Rules.FlatDamage == 50 &&
                 Rules.UpgradeMul == 1.5f && Rules.ImpactTicks == BattleTime::FromTenths(3) && Spec->ImpactMs == 300);
    }
    TestTrue(TEXT("3052 is exclusive to Deathsworn"), !Card.Bomber.DeathBlast && !Card.Bomber.DecayFraction &&
             Adv.Bomber.DeathBlast && Adv.Bomber.DecayFraction == .18f);
    TestTrue(TEXT("1015 and 1053 are enabled independently"), Card.CanDamageBuildings(FBomberRules::Blast) &&
             Card.CanDamageBuildings(FBomberRules::Upgrade) && Adv.BuildingDamageMask == Card.BuildingDamageMask);
    Card.Crit = 1; // A guaranteed basic crit must have no bearing on spell damage.
    G.Cards[Target].Defense = 10;
    G.Cards[Target].Speed = 0;
    int32 Cell = INDEX_NONE;
    auto Reset = [&](int32 Stars, int32 Seed = 41)
    {
        G.Start(G.MapFor(false), Seed);
        G.Tick = 2;
        G.Gold[1] = 0;
        Card.Stars = Stars;
        Card.Advanced = false;
        for (auto& T : G.Tiles)
        {
            T.Terrain = 0;
            T.Cooldown = 100;
        }
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
    };
    auto Spawn = [&](int32 Side, int32 Where, int32 Index, bool Advanced = false) -> int32
    {
        if (!G.GMSpawn(Side, Where, Index, Advanced).IsEmpty() || G.Army.Last().Cell != Where)
        {
            AddError(TEXT("Could not place unit in test cell"));
            return INDEX_NONE;
        }
        auto& U = G.Army.Last();
        if (Index == Target)
        {
            U.HandStars = 0; // Isolate the fixed ten armor used by this fixture.
            U.HP = 500;
            U.Cooldown = 100;
        }
        return U.Serial;
    };
    auto Steps = [&](int32 N) { for (int32 I = 0; I < N; ++I) G.Step(); };
    auto HP = [&](int32 Serial) { const auto* U = G.Soldier(Serial); return U ? U->HP : -1.f; };

    for (int32 Stars : {1, 2, 3, 4})
    {
        Reset(Stars);
        const int32 Serial = Spawn(0, Cell, Id);
        const float Base = Stars >= 2 ? 1.15f : 1.f;
        TestTrue(TEXT("One star HP and two star speed"), HP(Serial) == 172.5f && G.MoveRate(G.Army[0]) == Base);
        Steps(2 * BattleTime::Hz - 1);
        if (!TestNotNull(TEXT("Running across cell boundaries"), G.Soldier(Serial)))
            return false;
        TestTrue(TEXT("No early charge"), G.Army[0].Cell != Cell && G.MoveRate(G.Army[0]) == Base);
        G.Step();
        TestTrue(TEXT("Three stars accelerate after two seconds"),
                 G.MoveRate(G.Army[0]) == Base * (Stars >= 3 ? 1.5f : 1.f));
        G.Army[0].Frost.Until = G.Tick + 2;
        G.Step();
        TestTrue(TEXT("Freeze breaks the run"), !G.Army[0].Bomber.RunTicks && G.MoveRate(G.Army[0]) == 0);
        G.Step();
        TestFixedEqual(*this, TEXT("Thaw starts a fresh run"), G.MoveRate(G.Army[0]), Base);
    }

    Reset(3);
    const auto Ring = G.Tiles[Cell].Adjacent;
    if (Ring.Num() < 4)
        return false;
    for (int32 N = 0; N < 3; ++N)
        if (!G.GMBuild(N == 2 ? 0 : 1, Ring[N], ESite::Mine).IsEmpty())
            return false;
    const FFixed MineHP = G.Tiles[Ring[0]].HP;
    const FFixed BaseBlast = Card.Attack * 2 + 50;
    const FFixed UpgradedBlast = BaseBlast * 1.5f;
    const FFixed AdvancedBlast = (Adv.Attack * 2 + 50) * 1.5f;
    const int32 Source = Spawn(0, Cell, Id);
    const int32 Friend = Spawn(0, Cell, Target);
    const int32 Outside = Spawn(1, Ring[3], Target);
    G.Step();
    TestTrue(TEXT("An adjacent building starts the windup without a basic attack"),
             G.Soldier(Source) && G.MovementLocked(G.Army[0]) && G.Impacts.IsEmpty());
    const int32 First = Spawn(1, Cell, Target), Second = Spawn(1, Cell, Target);
    Steps(Card.Bomber.ImpactTicks - 1);
    TestTrue(TEXT("No premature damage"), G.Impacts.IsEmpty() && HP(First) == 500);
    G.Step();
    TestTrue(TEXT("Siege halves soldier damage and ignores normal armor"),
             !G.Soldier(Source) && HP(First) == 500 - BaseBlast * .5f && HP(Second) == 500 - BaseBlast * .5f &&
             HP(Friend) == 500 && HP(Outside) == 500);
    TestTrue(TEXT("All adjacent enemy buildings only"), G.Tiles[Ring[0]].HP == MineHP - BaseBlast * 2 &&
             G.Tiles[Ring[1]].HP == MineHP - BaseBlast * 2 && G.Tiles[Ring[2]].HP == MineHP);
    TestTrue(TEXT("No ordinary crit, double delay, death shards or suicide credit"),
             G.Impacts.Num() == 4 && G.Deaths.IsEmpty() && G.Kills[1] == 0 && G.Reports[0][Id].Damage == BaseBlast * 5 &&
             !G.Impacts.ContainsByPredicate([&](const FImpact& E)
                 { return !E.Blast || E.Critical || E.ContactMs() != G.Tick * BattleTime::Ms || E.Source != Source; }));

    Reset(3);
    Card.AttackType = EDamageKind::Magic; // The skill tag alone determines the blast.
    Spawn(0, Cell, Id);
    const int32 Protected = Spawn(1, Cell, Target);
    G.Army.Last().Ward = {20, 20, 100};
    const int32 Immune = Spawn(1, Cell, Target);
    G.Army.Last().ShieldUntil = 100;
    Steps(1 + Card.Bomber.ImpactTicks);
    const FFixed AfterWard = BaseBlast * .5f - 20;
    TestTrue(TEXT("Siege scales before ward absorption, respects invincibility and reports only HP lost"),
             HP(Protected) == 500 - AfterWard && HP(Immune) == 500 && G.Reports[0][Id].Damage == AfterWard);
    Card.AttackType = EDamageKind::Siege;

    Reset(3);
    Spawn(0, Cell, Id);
    const int32 WeakenedTarget = Spawn(1, Cell, Target);
    Steps(Card.Bomber.ImpactTicks);
    G.Army[0].DiseaseMul = .5f;
    G.Army[0].DiseaseUntil = G.Tick + 2;
    G.Step();
    TestEqual(TEXT("A last-tick attack penalty leaves the flat 50 intact"), HP(WeakenedTarget), 500 - (Card.Attack + 50) * .5f);

    // The first explosion kills the aura source in the same batch as a 3052 death blast.
    Reset(4);
    Spawn(1, Cell, Id);
    G.Army.Last().Bomber.BlastAt = G.Tick + 1;
    Spawn(0, Cell, Id, true);
    G.Army.Last().HP = 1;
    G.Army.Last().Bomber.DecayAt = G.Tick + 1;
    const int32 AuraSource = Spawn(0, Cell, Knight);
    G.Army.Last().HP = 1;
    G.Army.Last().Frost.Until = G.Tick + 2;
    G.Army.Last().HandStars = 4;
    const int32 AuraTarget = Spawn(1, Cell, Target);
    G.Step();
    const FFixed AuraHit = (Adv.Attack * 1.3f * 2 + 50) * 1.5f * .5f;
    TestTrue(TEXT("Death blast retains the batch's +30% attack aura before the four-star bonus"),
             !G.Soldier(AuraSource) && G.TerminalAttacks.Num() == 2 && FixedNear(HP(AuraTarget), 500 - AuraHit, .001f));

    for (int32 Stars : {3, 4})
    {
        Reset(Stars);
        const int32 Keep = G.Castle[1];
        const int32 Near = G.Tiles[Keep].Adjacent[0];
        const FFixed Before = G.Tiles[Keep].HP;
        if (Stars == 4)
            G.Programs[0].Add(Card.Id).Rules.Add({1, {2}, {}, {}, {FAIRef::EnemyCastle}, {{FAIRef::FocusAttack}}});
        const int32 Bomber = Spawn(0, Near, Id);
        G.Step();
        TestTrue(TEXT("An enemy castle alone starts the normal or focused windup"),
            G.Army[0].AimCell == Keep && G.Army[0].Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks &&
            (Stars != 4 || G.Army[0].AI.Selected.Cell == Keep));
        Steps(Card.Bomber.ImpactTicks - 1);
        TestFixedEqual(*this, TEXT("Castle takes no damage during windup"), G.Tiles[Keep].HP, Before);
        G.Step();
        if (!TestEqual(TEXT("Detonate once on the castle"), G.TerminalAttacks.Num(), 1))
            return false;
        const FFixed Damage = Stars == 3 ? BaseBlast * 2 : UpgradedBlast * (G.TerminalAttacks[0].SplashCell == Keep ? 3 : 2);
        TestTrue(TEXT("Siege damage and any rolled splash count towards the castle hit"),
            !G.Soldier(Bomber) && G.Tiles[Keep].HP == Before - Damage && G.Reports[0][Id].Damage == Damage);
        G.Programs[0].Remove(Card.Id);

        Reset(Stars);
        const int32 Mask = Card.BuildingDamageMask;
        Card.BuildingDamageMask &= ~(1 << (Card.Bomber.LiveSlot(Stars) - 1));
        const int32* Mine = G.Tiles[Near].Adjacent.FindByPredicate([&](int32 N) { return N != Keep; });
        if (!Mine || !G.GMBuild(1, *Mine, ESite::Mine).IsEmpty())
            return false;
        Spawn(0, Near, Id);
        G.Step();
        TestEqual(TEXT("Disabled live slot ignores both buildings"), G.Army[0].Bomber.BlastAt, INDEX_NONE);
        Spawn(1, Near, Target);
        Steps(1 + Card.Bomber.ImpactTicks);
        TestTrue(TEXT("Disabled slot still damages soldiers but not buildings"),
            !G.TerminalAttacks.IsEmpty() && G.Tiles[*Mine].HP == MineHP && G.Tiles[Keep].HP == Before &&
            G.Reports[0][Id].Damage > 0);
        Card.BuildingDamageMask = Mask;
    }

    Reset(4);
    auto& Castle = G.Tiles[G.Castle[1]];
    Castle.HP = 40;
    Spawn(0, Castle.Adjacent[0], Id, true);
    G.Army[0].HP = 1;
    G.Army[0].Bomber.DecayAt = G.Tick + 1;
    G.Step();
    TestTrue(TEXT("A death blast can finish the castle and credits only the remaining HP"),
        G.TerminalAttacks.Num() == 1 && Castle.HP == 0 && G.Winner == 0 && G.Reports[0][Id].Damage == 40);

    int32 Previous = INDEX_NONE;
    for (int32 Repeat = 0; Repeat < 2; ++Repeat)
    {
        Reset(4);
        Spawn(0, Cell, Id);
        const int32 Center = Spawn(1, Cell, Target);
        for (int32 N : Ring)
            Spawn(1, N, Target);
        Steps(1 + Card.Bomber.ImpactTicks);
        if (!TestEqual(TEXT("One terminal event"), G.TerminalAttacks.Num(), 1))
            return false;
        const int32 Splash = G.TerminalAttacks[0].SplashCell;
        TestTrue(TEXT("Seeded single-neighbor roll"), Ring.Contains(Splash) && (!Repeat || Previous == Splash));
        Previous = Splash;
        TestTrue(TEXT("Four-star upgrade replaces the base hit"), HP(Center) == 500 - UpgradedBlast * .5f && G.Impacts.Num() == 2);
        for (const auto& U : G.Army)
            if (U.Cell != Cell)
                TestFixedEqual(*this, TEXT("Neighbor splash and siege multipliers stack once"),
                          U.HP, U.Cell == Splash ? 500 - UpgradedBlast * .25f : 500.f);
    }

    Reset(4);
    for (int32 N : Ring)
    {
        if (!G.GMBuild(1, N, ESite::Mine).IsEmpty())
            return false;
        G.Tiles[N].HP = G.Tiles[N].MaxHP = 1000; // Leave room for a direct hit and the rolled splash.
    }
    Spawn(0, Cell, Id, true);
    Steps(1 + Card.Bomber.ImpactTicks);
    if (!TestEqual(TEXT("Voluntary 3052 does not also trigger a death blast"), G.TerminalAttacks.Num(), 1))
        return false;
    for (int32 N : Ring)
        TestFixedEqual(*this, TEXT("The selected building receives the additional splash"),
                  G.Tiles[N].HP, 1000.f - AdvancedBlast * (N == G.TerminalAttacks[0].SplashCell ? 3.f : 2.f));

    for (bool Advanced : {false, true})
    {
        Reset(4);
        Spawn(0, Cell, Id, Advanced);
        const int32 Enemy = Spawn(1, Cell, Target);
        Steps(Card.Bomber.ImpactTicks);
        G.Army[0].HP = 1;
        G.Army[1].Cooldown = 0;
        G.Step();
        TestTrue(TEXT("Lethal hit on impact tick cancels 1015 but triggers 3052 exactly once"),
                 G.Kills[1] == 1 && G.TerminalAttacks.Num() == int32(Advanced) &&
                 HP(Enemy) == (Advanced ? 500.f - AdvancedBlast * .5f : 500.f) && G.Deaths.Num() == int32(!Advanced));
    }

    Reset(4);
    G.Tick = -BattleTime::FromTenths(5);
    const int32 Timed = Spawn(0, Cell, Id, true);
    G.Army[0].Frost.Until = 10 * BattleTime::Hz;
    G.Army[0].Ward = {500, 500, 100};
    Steps(BattleTime::Hz - G.Tick - 1);
    TestFixedEqual(*this, TEXT("Countdown is excluded from life loss"), HP(Timed), 172.5f);
    G.Step();
    TestTrue(TEXT("Every full second costs 18 percent of max HP even through a ward"),
             FixedNear(HP(Timed), 141.45f, .001f) && G.Army[0].Ward.Amount == 500);
    Steps(5 * BattleTime::Hz);
    TestTrue(TEXT("Decay causes one blast even without enemies"), !G.Soldier(Timed) && G.Kills[1] == 0 &&
             G.TerminalAttacks.Num() == 1 && Ring.Contains(G.TerminalAttacks[0].SplashCell) && G.Deaths.IsEmpty());

    Reset(4);
    Spawn(0, Cell, Id, true);
    Spawn(1, Cell, Id, true);
    G.Army[0].HP = G.Army[1].HP = 1;
    G.Army[0].Bomber.DecayAt = G.Tick + 1;
    G.Step();
    TestTrue(TEXT("Death blasts chain within one step without recursion or duplicate effects"),
             G.Army.IsEmpty() && G.TerminalAttacks.Num() == 2 && G.Kills[0] == 1 && G.Kills[1] == 0);

    Reset(4);
    Card.Advanced = true;
    if (!G.GMBuild(0, Cell, ESite::Camp, Id).IsEmpty())
        return false;
    auto& Camp = G.Tiles[Cell];
    G.Gold[0] = Card.CampUpgradePrice;
    if (!G.Upgrade(0, Cell).IsEmpty())
        return false;
    Camp.Timer = Card.AdvancedSpec.Spawn;
    G.Step();
    TestTrue(TEXT("Upgrading produces Deathsworn only for the intended camp"),
             G.Army.Num() == 1 && G.Army[0].Form == EUnitForm::Advanced && G.Army[0].Bomber.DecayAt == G.Tick + BattleTime::Hz &&
             Card.BattleForm(1, EUnitForm::Standard) == EUnitForm::Base &&
             Card.BattleForm(0, EUnitForm::Base) == EUnitForm::Base);
    return true;
}
#endif
