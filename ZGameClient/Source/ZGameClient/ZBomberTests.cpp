#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "ZMarch.h"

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
    TestTrue(TEXT("The siege link matches the attack tooltip"), Card.Traits[0].Links.Num() == 2 &&
             Card.Traits[0].Links[1].Shape == ESkillArea::Square &&
             Card.Traits[0].Links[0].Body == G.SiegeAttackTip.Detail);
    TestTrue(TEXT("1015 displays the attack formula"), Card.Traits[0].Detail.Contains(TEXT("攻击x2+50")));
    for (const auto* Spec : {&Card.Spec(EUnitForm::Base), &Adv})
    {
        const auto& Rules = Spec->Bomber;
        TestTrue(TEXT("Both forms load the siege formula and three-tick impact"),
                 Rules.Kind == EDamageKind::Siege && Rules.AttackMul == 2 && Rules.FlatDamage == 50 &&
                 Rules.UpgradeMul == 1.5f && Rules.ImpactTicks == BattleTime::FromTenths(3) && Spec->ImpactMs == 300);
        TestEqual(TEXT("Impact starts on frame 6"), FBomberVisual::BurstFrame(*Spec, 0, false), 5);
        TestEqual(TEXT("Splash never duplicates the bomber"), FBomberVisual::BurstFrame(*Spec, 0, true),
                  Spec == &Adv ? 5 : 7);
        for (bool FX : {false, true})
        {
            TestEqual(TEXT("No early burst"), FBomberVisual::BurstFrame(*Spec, -1, FX), INDEX_NONE);
            TestEqual(TEXT("No frozen tail"), FBomberVisual::BurstFrame(*Spec, Spec->Frames[2].Last() - 300, FX), INDEX_NONE);
        }
    }
    TestTrue(TEXT("3052 is exclusive to Deathsworn"), !Card.Bomber.DeathBlast && !Card.Bomber.DecayFraction &&
             Adv.Bomber.DeathBlast && Adv.Bomber.DecayFraction == .18f);
    TestTrue(TEXT("1015 and 1053 are enabled independently"), Card.CanDamageBuildings(FBomberRules::Blast) &&
             Card.CanDamageBuildings(FBomberRules::Upgrade) && Adv.BuildingDamageMask == Card.BuildingDamageMask);
    Card.Crit = 1; // A guaranteed basic crit must have no bearing on spell damage.
    G.Cards[Target].Defense = 10;
    G.Cards[Target].Speed = 0;
    int32 Cell = INDEX_NONE;
    EReplayRules Scenario = EReplayRules::Current;
    auto Reset = [&](int32 Stars, int32 Seed = 41)
    {
        G.Start(G.MapFor(false), Seed, false, Scenario);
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
            // GM placement spreads units farther than contact. These fixtures
            // start the windup on the next tick, with no approach time.
            if (G.RTS() && Side == 1 && G.Army.Num() == 2 && G.Army[0].Card == Id && G.Army[0].Cell == Where)
                U.Feet = U.PreviousFeet = G.Army[0].Feet + FIntPoint(0, G.BodyRadius(G.Army[0]) + G.BodyRadius(U));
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
    Spawn(0, Cell, Id);
    G.Army[0].Bomber.RunTicks = Card.Bomber.ChargeTicks;
    G.Army[0].TowerDebuffs.RootUntil = G.Tick + 2;
    G.Step();
    TestEqual(TEXT("Forced stop loses the accumulated sprint"), G.Army[0].Bomber.RunTicks, 0);
    G.Step();
    TestTrue(TEXT("No stored speed on release"), G.Army[0].Bomber.RunTicks == 1 && G.MoveRate(G.Army[0]) == Card.Bomber.MoveMul);
    // Compare a clear step with the same step after a larger ally pushed us.
    Reset(3);
    Spawn(0, Cell, Id);
    {
        auto& Runner = G.Army[0];
        const int32 Goal = Cell + 2;
        const FIntPoint Origin = Runner.Feet;
        auto Travel = [&]()
        {
            G.WalkTo(Runner, {EAIIntent::Move, {EAITarget::Cell, -1, Goal}}, Goal);
            return Runner.Feet.X - Origin.X;
        };
        const int32 Budget = Travel();
        Runner.PreviousFeet = Origin;
        Runner.Feet = Origin + FIntPoint(400, 0);
        Runner.Walking = true;
        Runner.Bomber.RunTicks = 0;
        TestTrue(TEXT("Ally nudge shares one movement budget"), Budget > 400 && Travel() == Budget);
    }
    const int32 Charge = Card.Bomber.ChargeTicks;
    TestTrue(TEXT("Trail builds up only before an eligible charge"),
             FBomberVisual::Trail(Card.Bomber, 2, Charge, 1) == 0 &&
             FBomberVisual::Trail(Card.Bomber, 3, Charge - 6, 1) == 0 &&
             FBomberVisual::Trail(Card.Bomber, 3, Charge - 3, 1) == .5f &&
             FBomberVisual::Trail(Card.Bomber, 3, Charge, 1) == 1);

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
    // Touch the north mine. The north-west mine is in the damage area only.
    G.Army[0].Feet = G.Army[0].PreviousFeet = G.CenterXY(Cell) - FIntPoint(0, G.GridScale / 2 - G.BodyRadius(G.Army[0]));
    const int32 Friend = Spawn(0, Cell, Target);
    const int32 Outside = Spawn(1, Ring[3], Target);
    G.Step();
    TestTrue(TEXT("Only the touching mine starts the windup, even if another is scanned first"),
             G.Soldier(Source) && G.Army[0].AimCell == Cell - G.Cols && G.MovementLocked(G.Army[0]) && G.Impacts.IsEmpty());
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

    // The last fraction of a stride is inside ordinary melee reach. A rooted
    // bomber must wait there and take that step after the root expires.
    for (bool Advanced : {false, true})
    {
        Reset(4);
        const int32 Mine = Cell + 1;
        if (!G.GMBuild(1, Mine, ESite::Mine).IsEmpty()) return false;
        Spawn(0, Cell, Id, Advanced);
        auto& U = G.Army[0];
        const FIntPoint Edge = G.CenterXY(Cell) + FIntPoint(G.GridScale / 2 - G.BodyRadius(U), 0);
        U.Feet = U.PreviousFeet = Edge - FIntPoint(400, 0);
        U.TowerDebuffs.RootUntil = G.Tick + 2;
        G.Step();
        TestTrue(TEXT("No windup while stuck short of the wall"), U.Bomber.BlastAt < 0 && U.Feet != Edge);
        G.Step();
        TestTrue(TEXT("Finish the last stride before winding up"), U.Bomber.BlastAt < 0 && U.Feet == Edge);
        G.Step();
        TestTrue(TEXT("Both forms plant at the wall for the full windup"),
                 U.Feet == Edge && U.AimCell == Mine && U.Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks);
        Steps(Card.Bomber.ImpactTicks);
        TestTrue(TEXT("One explosion at the planted foot"),
                 G.TerminalAttacks.Num() == 1 && G.TerminalAttacks[0].Unit.Feet == Edge && G.Tiles[Mine].HP < MineHP);
    }

    // A diagonal radius rounded to (707,707) falls inside the foundation.
    // The last step must approach from outside instead of waiting for a detour.
    Reset(3);
    const int32 CornerMine = Cell + G.Cols + 1;
    if (!G.GMBuild(1, CornerMine, ESite::Mine).IsEmpty()) return false;
    Spawn(0, Cell, Id);
    G.Army[0].Feet = G.CenterXY(Cell) + FIntPoint(4000, 4000);
    G.Step();
    TestTrue(TEXT("Close the diagonal gap without entering the wall"),
             G.Army[0].Walking && G.Army[0].Bomber.BlastAt < 0 && G.FreeFoot(G.Army[0].Feet, G.BodyRadius(G.Army[0]), false, 0));
    G.Step();
    TestTrue(TEXT("No stall on the last step into a corner"),
             G.Army[0].AimCell == CornerMine && G.Army[0].Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks);

    Scenario = EReplayRules::Hand138Building75;
    Reset(3);
    if (!G.GMBuild(1, Cell + 1, ESite::Mine).IsEmpty()) return false;
    Spawn(0, Cell, Id);
    G.Step();
    TestTrue(TEXT("Archived adjacency starts a blast without moving"),
             G.Army[0].Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks && G.Army[0].Feet == G.CenterXY(Cell));
    Scenario = EReplayRules::Current;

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
        TestTrue(TEXT("An adjacent castle is still out of reach"), G.Army[0].Walking && G.Army[0].Bomber.BlastAt < 0);
        for (int32 I = 0; I < BattleTime::Hz && G.Army[0].Bomber.BlastAt < 0; ++I) G.Step();
        const FIntPoint Foot = G.FeetXY(G.Army[0]);
        const FIntPoint D = Foot - G.CenterXY(Keep);
        const int32 Gap = GroundLength(FMath::Max(0, FMath::Abs(D.X) - G.GridScale / 2),
                                       FMath::Max(0, FMath::Abs(D.Y) - G.GridScale / 2)) - G.BodyRadius(G.Army[0]);
        TestTrue(TEXT("Automatic and focused attacks reach the castle corner without clipping"), Gap >= 0 && Gap <= 1);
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
            !G.Soldier(Bomber) && G.TerminalAttacks[0].Unit.Feet == Foot &&
            G.Tiles[Keep].HP == Before - Damage && G.Reports[0][Id].Damage == Damage);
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

    // The random neighbour (including building splash) belongs to the archived rules.
    Scenario = EReplayRules::Hand136Building73;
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

    Scenario = EReplayRules::Current;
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
             G.TerminalAttacks.Num() == 1 && G.TerminalAttacks[0].SplashCell == INDEX_NONE && G.Deaths.IsEmpty());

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

    // Straddling a square boundary used to trigger an empty blast. Also
    // test a victim in both targeting circles and one in a square corner.
    for (auto Rules : {EReplayRules::Current, EReplayRules::Hand136Building73})
    {
        Scenario = Rules;
        bool CoveredSplash = false;
        for (int32 Seed = 1; Seed <= 64 && !CoveredSplash; ++Seed)
        {
            Reset(4, Seed);
            Spawn(0, Cell, Id);
            const int32 Across = Spawn(1, Cell + 1, Target);
            const int32 Border = Spawn(1, Cell, Target);
            const int32 Corner = Spawn(1, Cell, Target);
            const int32 OutsideContact = Spawn(1, Cell + 1, Target);
            const auto Origin = G.CenterXY(Cell);
            G.Army[0].Feet = Origin + FIntPoint(4000, 0);
            G.Army[1].Feet = Origin + FIntPoint(6800, 0);
            G.Army[2].Feet = Origin + FIntPoint(-4500, 0);
            G.Army[3].Feet = Origin + FIntPoint(-4900, -4900);
            G.Army[4].Feet = Origin + FIntPoint(10500, 0);
            TArray<FVector> Centers;
            Centers.SetNumZeroed(G.Tiles.Num());
            FMarch View;
            G.Step();
            if (!TestTrue(TEXT("Cross-border contact triggers windup"), G.Army[0].Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks))
                return false;
            const FVector Foot = G.Horizontal ? FVector(0, 44.8, 2) : FVector(-44.8, 0, 2);
            for (int32 K = 0; K < Card.Bomber.ImpactTicks; ++K)
            {
                View.Advance(G, Centers);
                TestTrue(TEXT("No lunge or recoil of the planted foot"), View[0].Foot(Centers, G.Army[0], .5f, false).Equals(Foot, .001));
                G.Step();
            }
            if (!TestEqual(TEXT("One cross-border explosion"), G.TerminalAttacks.Num(), 1)) return false;
            const auto& Event = G.TerminalAttacks[0];
            TestTrue(TEXT("No last picture needed after removal"),
                FMarchPose::FreePoint(G, Centers, Event.Unit.Cell, G.FeetXY(Event.Unit)).Equals(Foot, .001));
            if (G.RevisedSkillAreas())
                TestEqual(TEXT("Area splash has no second explosion point"), Event.SplashCell, INDEX_NONE);
            CoveredSplash = G.RevisedSkillAreas() || Event.SplashCell == Cell + 1;
            for (int32 Victim : {Across, Border, Corner})
                TestFixedEqual(*this, TEXT("Contact and square victims take one main hit"), HP(Victim), 500 - UpgradedBlast * .5f);
            TestFixedEqual(*this, TEXT("Only splash reaches the distant neighbor"), HP(OutsideContact),
                           CoveredSplash ? 500 - UpgradedBlast * .25f : 500);
        }
        TestTrue(TEXT("Covered splash on the contact tile"), CoveredSplash);
    }

    // The ranged edge reservation exists only in the last hex-grid rules.
    Scenario = EReplayRules::Hand131Building68;
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    if (!TestTrue(TEXT("Found archer card"), Archer >= 0))
        return false;
    auto SetupHeldArcher = [&](int32 Edge)
    {
        const int32 Serial = Spawn(1, Cell, Archer);
        auto& U = G.Army.Last();
        U.HandStars = 0;
        U.HP = 500;
        U.Cooldown = 100;
        U.Next = Edge;
        U.Progress = .55f;
        U.HoldEdge = true;
        return Serial;
    };
    Reset(3);
    const int32 Edge = G.Tiles[Cell].Adjacent[0];

    bool SawOriginSplash = false;
    for (int32 Stars : {3, 4})
    {
        const int32 MaxSeeds = Stars == 4 ? 32 : 1;
        for (int32 Seed = 100; Seed < 100 + MaxSeeds; ++Seed)
        {
            Reset(Stars, Seed);
            const int32 HeldArcher = SetupHeldArcher(Edge);
            const int32 AtOrigin = Spawn(0, Cell, Id);
            G.IndexArmy();
            if (Seed == 100)
            {
                G.Step();
                TestTrue(TEXT("Bomber advances toward the held archer's engage cell instead of detonating at origin"),
                         G.Soldier(AtOrigin) && G.Soldier(AtOrigin)->Bomber.BlastAt == INDEX_NONE &&
                         G.Soldier(AtOrigin)->Next == Edge);
            }

            Reset(Stars, Seed);
            const int32 HeldSerial = SetupHeldArcher(Edge);
            const int32 BomberSerial = Spawn(0, Edge, Id);
            G.IndexArmy();
            G.Step();
            if (!TestTrue(TEXT("Bomber at engage cell starts windup aimed at held archer"),
                          G.Soldier(BomberSerial) && G.Soldier(BomberSerial)->AimCell == Cell &&
                          G.Soldier(BomberSerial)->Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks))
                return false;
            Steps(Card.Bomber.ImpactTicks);
            if (!TestEqual(TEXT("Bomber detonates once on held archer"), G.TerminalAttacks.Num(), 1))
                return false;
            const FFixed Expected = (Stars == 3 ? BaseBlast : UpgradedBlast) * .5f;
            if (Stars == 4 && G.TerminalAttacks[0].SplashCell == Cell)
                SawOriginSplash = true;
            TestTrue(TEXT("Held archer takes exactly one primary blast hit without duplicate splash"),
                     !G.Soldier(BomberSerial) && FixedNear(HP(HeldSerial), 500 - Expected, .001f));
            if (SawOriginSplash)
                break;
        }
    }
    TestTrue(TEXT("Covered a four-star splash rolling the held archer's departure cell"), SawOriginSplash);

    // Focused bomber targeting a held archer must detonate at its engage cell.
    Reset(4);
    G.Programs[0].Add(Card.Id).Rules.Add({1, {2}, {}, {}, {FAIRef::NearestEnemyUnit}, {{FAIRef::FocusAttack}}});
    const int32 FocusedArcher = SetupHeldArcher(Edge);
    const int32 FocusedBomber = Spawn(0, Edge, Id);
    G.Step();
    TestTrue(TEXT("Focused bomber starts windup on held archer at engage cell"),
             G.Soldier(FocusedBomber) && G.Soldier(FocusedBomber)->Bomber.BlastAt == G.Tick + Card.Bomber.ImpactTicks &&
             G.Soldier(FocusedBomber)->AimCell == Cell &&
             G.Soldier(FocusedBomber)->AI.Selected.Id == FocusedArcher);
    Steps(Card.Bomber.ImpactTicks);
    TestTrue(TEXT("Focused bomber damages held archer on detonation"),
             !G.Soldier(FocusedBomber) && G.TerminalAttacks.Num() == 1 &&
             FixedNear(HP(FocusedArcher), 500 - UpgradedBlast * .5f, .001f));
    G.Programs[0].Remove(Card.Id);

    // Deathsworn 3052 death blast at engage cell hits a held archer.
    Reset(4);
    const int32 DecayArcher = SetupHeldArcher(Edge);
    Spawn(0, Edge, Id, true);
    G.Army.Last().HP = 1;
    G.Army.Last().Bomber.DecayAt = G.Tick + 1;
    G.Step();
    TestTrue(TEXT("Deathsworn death blast hits held archer at its engage cell"),
             G.TerminalAttacks.Num() == 1 && FixedNear(HP(DecayArcher), 500 - AdvancedBlast * .5f, .001f));
    return true;
}
#endif
