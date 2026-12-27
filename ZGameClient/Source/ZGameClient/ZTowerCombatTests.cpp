#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

namespace ZGame
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZLaserHasteTest, "ZGame.Landscape.LaserHaste",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZLaserHasteTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Gun = G.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetIntegerField(TEXT("id")) == 242; });
    if (Gun == INDEX_NONE) return false;
    constexpr int32 Hz = BattleTime::Hz;
    for (bool Hand : {false, true})
    {
        const int32 Side = Hand ? 1 : 0;
        G.Start(G.MapFor(false), 312, Hand);
        G.RedAuto = G.Auto = false;
        G.Tick = 0;
        const int32 Cell = 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        if (!G.GMBuild(Side, Cell, ESite::Tower, Gun).IsEmpty() || !G.Cast(0, Side).IsEmpty()) return false;
        auto& State = G.Tiles[Cell].TowerState;
        auto Advance = [&](int32 Ticks) { for (int32 I = 0; I < Ticks; ++I) G.Step(); };
        Advance(4 * Hz);
        TestTrue(TEXT("Troop haste leaves the laser at normal speed"),
            G.HasteEnd(Side) > G.Tick && G.LaserRemaining(Cell) == 8 * Hz);
        const uint32 Before = G.StateHash();
        State.AttackSpeed = {50, G.Tick + 4 * Hz};
        TestNotEqual(TEXT("Building haste affects replay verification"), Before, G.StateHash());
        TestTrue(TEXT("Only future charging accelerates, including four fast seconds and two normal seconds"),
            FMath::IsNearlyEqual(G.LaserProgress(Cell), 4.f / 12) && G.LaserRemaining(Cell) == 6 * Hz);
        Advance(4 * Hz);
        TestTrue(TEXT("Expiry preserves the earned charge"),
            G.LaserRemaining(Cell) == 2 * Hz && FMath::IsNearlyEqual(G.LaserProgress(Cell), 10.f / 12));
        Advance(2 * Hz - 1);
        TestTrue(TEXT("No early shot"), G.LaserRemaining(Cell) == 1 && G.TowerCues.IsEmpty());
        G.Step();
        TestTrue(TEXT("First pulse at ten seconds"), G.LaserPhase(Cell) == ETowerPhase::Firing &&
            G.TowerCues.Num() == 1 && G.TowerCues[0].Skill == 3024);

        State.AttackSpeed = {50, G.Tick + 18 * Hz};
        Advance(5 * Hz);
        TestTrue(TEXT("Haste leaves the beam and rest at five seconds each"),
            G.LaserPhase(Cell) == ETowerPhase::Cooling && G.LaserRemaining(Cell) == 5 * Hz);
        Advance(5 * Hz);
        TestTrue(TEXT("No charge banked during the beam or rest"),
            G.LaserProgress(Cell) == 0 && G.LaserRemaining(Cell) == 8 * Hz);
        Advance(8 * Hz);
        TestTrue(TEXT("Eight seconds at 150% starts the next full beam"),
            G.LaserPhase(Cell) == ETowerPhase::Firing && G.LaserRemaining(Cell) == 5 * Hz);

        Advance(10 * Hz);
        State.AttackSpeed = {33, G.Tick + 12 * Hz};
        TestEqual(TEXT("Fractional charge rounds up only once"), G.LaserRemaining(Cell), 9 * Hz + 1);
        Advance(9 * Hz);
        TestTrue(TEXT("Sub-tick progress reaches the last charging frame"),
            G.LaserRemaining(Cell) == 1 && FMath::IsNearlyEqual(G.LaserProgress(Cell), .9975f));
        G.Step();
        TestTrue(TEXT("Excess charge is discarded on the first pulse"),
            G.LaserPhase(Cell) == ETowerPhase::Firing && G.LaserProgress(Cell) == 0);
        Advance(10 * Hz);
        TestTrue(TEXT("No fractional carry into a later unboosted cycle"),
            G.LaserProgress(Cell) == 0 && G.LaserRemaining(Cell) == 12 * Hz);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerSkillsTest, "ZGame.Landscape.TowerSkills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerSkillsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false; // Verify the configured 101 icon as well as damage.
    auto Card = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Pike = Card(1002), Wing = Card(2004), Rider = Card(1006);
    if (Pike < 0 || Wing < 0 || Rider < 0) return false;
    auto Reset = [&](bool Hand = false, bool Mobile = false)
    {
        G.Start(G.MapFor(Mobile), 236, Hand);
        G.RedAuto = G.Auto = false;
        G.Tick = 0;
        for (int32 Side : {0,1})
        {
            G.Gold[Side] = 50000;
        }
        for (auto& T : G.Tiles)
        {
            T.Terrain = 0;
            T.Cooldown = 1000;
        }
        return 2 * G.Cols + G.Cols / 2;
    };
    auto Build = [&](int32 Cell, int32 Kind, int32 Branch, int32 Side = 0)
    {
        if (!G.GMBuild(Side, Cell, ESite::Tower, G.TowerRoot(Kind)).IsEmpty()) return false;
        return !Branch || (G.Upgrade(Side, Cell).IsEmpty() && G.Upgrade(Side, Cell).IsEmpty() &&
                           G.Upgrade(Side, Cell, Branch).IsEmpty());
    };
    auto Unit = [&](int32 Side, int32 Cell, int32 CardIndex, float HP = 3000.f) -> FSoldier&
    {
        if (!G.GMSpawn(Side, Cell, CardIndex, false).IsEmpty())
        {
            AddError(TEXT("Could not place tower test soldier"));
            G.Army.Add({Side, CardIndex, Cell, INDEX_NONE, HP});
        }
        auto& U = G.Army.Last();
        U.HandStars = 0;
        U.HP = HP;
        U.CastingUntil = G.Tick + 5000;
        return U;
    };
    auto Count = [&](int32 Id)
    {
        int32 N = 0;
        for (const auto& Cue : G.TowerCues) if (Cue.Skill == Id) ++N;
        return N;
    };

    int32 Base = Reset();
    if (!Build(Base, 1, 1)) return false;
    Unit(1, Base + 3, Pike);
    Unit(1, Base + 3, Wing);
    G.Step();
    G.Tiles[Base].Cooldown = 0;
    G.Step();
    auto& Hit = G.Army[0];
    Hit.CastingUntil = 0;
    Hit.HoldEdge = false;
    TestTrue(TEXT("141 refreshes movement and attack slow at three hexes without stacking"),
        Hit.TowerDebuffs.SlowUntil == G.Tick + 3 * BattleTime::Hz &&
        FixedNear(G.MoveRate(Hit), .8f) && FixedNear(G.AttackRate(Hit), .8f));
    Hit.CastingUntil = 5000;
    G.Tick = 8 * BattleTime::Hz - 1;
    G.Step();
    constexpr int32 RootTicks = 3 * BattleTime::Hz;
    TestTrue(TEXT("Root lasts three seconds, keeps its eight-second cooldown and excludes flyers"),
        Count(3012) == 1 && Hit.TowerDebuffs.Rooted(G.Tick + RootTicks - 1) &&
        !Hit.TowerDebuffs.Rooted(G.Tick + RootTicks) && !G.Army[1].TowerDebuffs.Rooted(G.Tick) &&
        G.Tiles[Base].TowerState.ReadyAt[1] == G.Tick + 8 * BattleTime::Hz);
    const int32 RootStart = G.Tick;
    G.Tiles[Base].TowerState.ReadyAt[1] = G.Tick + 1;
    G.Step();
    TestTrue(TEXT("Reapplication extends the hold without restarting the root animation"),
        Hit.TowerDebuffs.RootStart == RootStart && Hit.TowerDebuffs.RootUntil == G.Tick + RootTicks);

    for (const auto& Form : G.Towers)
    {
        const int32 Id = Form->GetIntegerField(TEXT("id"));
        TestEqual(FString::Printf(TEXT("Base range for tower %d"), Id),
            Form->GetIntegerField(TEXT("range")), (Id == 142 || Id == 442) ? 4 : (Id == 610 || Id == 620) ? 2 : 3);
        TestEqual(TEXT("Only the sniper has a critical chance, including Headshot exactly once"),
            Form->GetIntegerField(TEXT("crit")), Id == 142 ? 30 : 0);
    }

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 1, 2)) return false;
        auto& Sniper = G.Tiles[Base];
        const auto& Stats = G.TowerStats[Sniper.Tower];
        const auto& Snipe = Stats.Skills[0];
        const auto& Headshot = Stats.Skills[1];
        const int32 Range = G.Towers[Sniper.Tower]->GetIntegerField(TEXT("range"));
        constexpr int32 Cooldown = 10 * BattleTime::Hz;
        TestTrue(TEXT("Sniper has separate ranges and a passive second skill"),
            Sniper.HP == 200 && Sniper.MaxHP == 200 && Range == 4 &&
            Snipe.Id == 3013 && Snipe.CastRange(Range) == 6 && Snipe.Param[0] == 3 && Snipe.Param[1] == 50 &&
            Snipe.Cooldown == Cooldown && Headshot.Id == 3014 && Headshot.Param[0] == 30 && Headshot.Cooldown == 0);
        Unit(1, Base + 7, Pike, 300);
        G.Tick = Cooldown - 1;
        G.Step();
        TestTrue(TEXT("A target seven hexes away leaves Snipe ready"),
            G.TowerCues.IsEmpty() && Sniper.TowerState.ReadyAt[0] == G.Tick);
        G.TowerTargets[0].Add(1, FAIRef{3}); // Lowest HP in range, neither nearest nor highest HP.
        Unit(1, Base + 5, Pike, 3000);
        const int32 Chosen = Unit(1, Base + 6, Rider, 1000).Serial;
        const FFixed ExpectedHit = 180.f - G.Armor(G.Army[2]);
        G.Random.Initialize(1);
        G.Step();
        TestTrue(TEXT("AI selects an epic at six for triple physical damage, outside basic attack range"),
            Count(3013) == 1 && !Count(0) && !Count(3014) && G.TowerCues[0].Target == Chosen &&
            G.Impacts.Num() == 1 && !G.Impacts[0].InstantDeath && G.Impacts[0].Amount == ExpectedHit &&
            Sniper.TowerState.ReadyAt[0] == G.Tick + Cooldown);
        G.TowerTargets[0].Remove(1);
        const int32 AtFour = Unit(1, Base + 4, Pike).Serial;
        G.Random.Initialize(1); // .257 falls inside the 30% passive bonus.
        G.Step();
        TestTrue(TEXT("Headshot enhances the normal shot at four without a second projectile"),
            Count(0) == 1 && !Count(3014) && G.Impacts.Num() == 2 &&
            G.Impacts.Last().Target == AtFour && G.Impacts.Last().Critical);
    }

    for (int32 Victim : {Pike, Wing})
        for (bool Execute : {false, true})
        {
            Base = Reset(true);
            if (!Build(Base, 1, 2)) return false;
            const int32 Serial = Unit(1, Base + 6, Victim, Execute ? 3000.f : 10.f).Serial;
            G.Tick = 10 * BattleTime::Hz - 1;
            G.Hands[0].FortuneEnd = G.Tick + 10;
            G.Random.Initialize(Execute ? 6 : 7); // .486 and .531 straddle the execution threshold.
            G.Step();
            TestTrue(TEXT("Only successful executions of common and rare targets replace damage with a timed skull"),
                G.Army.IsEmpty() && G.ReapedSouls.IsEmpty() && G.Impacts.Num() == 1 && Count(3013) == 1 &&
                G.Impacts[0].Target == Serial && G.Impacts[0].InstantDeath == Execute &&
                G.Impacts[0].HasDamageNumber() != Execute &&
                G.Impacts[0].ContactMs() == G.Tick * BattleTime::Ms + G.TowerCues[0].FlightMs());
        }

    Base = Reset();
    if (!Build(Base, 1, 0) || !G.Upgrade(0, Base).IsEmpty() || !G.Upgrade(0, Base).IsEmpty()) return false;
    G.Tiles[Base].HP = G.Tiles[Base].MaxHP * .1f;
    if (!G.Upgrade(0, Base, 2).IsEmpty()) return false;
    TestFixedEqual(*this, TEXT("A damaged archer tower retains its health fraction when upgrading to 142"),
        G.Tiles[Base].HP, 20);

    Base = Reset();
    if (!Build(Base, 1, 0) || !G.Upgrade(0, Base).IsEmpty() || !G.Upgrade(0, Base).IsEmpty()) return false;
    G.Tiles[Base].HP = FFixed::FromRaw(1);
    if (!G.Upgrade(0, Base, 2).IsEmpty()) return false;
    TestEqual(TEXT("A paid upgrade preserves the last unit of health"), G.Tiles[Base].HP.Raw(), int64(1));

    Base = Reset();
    if (!Build(Base, 2, 0)) return false;
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 1, Wing);
    Unit(1, Base + 2, Pike);
    Unit(0, Base + 1, Pike);
    G.Step();
    TestTrue(TEXT("3002 hits the whole selected ground hex once, no adjacent or friendly splash"),
        G.Impacts.Num() == 2 && G.Army[0].HP < 3000 && G.Army[1].HP < 3000 &&
        G.Army[2].HP == 3000 && G.Army[3].HP == 3000 && G.Army[4].HP == 3000 && Count(0) == 1);

    Base = Reset();
    if (!Build(Base, 2, 1)) return false;
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 2, Pike);
    G.Tick = 12 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Splash and six fragments retain physical damage without igniting in midair"),
        Count(3022) == 6 && G.Army[0].SpellBurns.IsEmpty() && G.Army[1].SpellBurns.IsEmpty() && G.Army[1].HP < 3000);
    TSet<int32> Landings;
    for (const auto& Cue : G.TowerCues)
        if (Cue.TowerId == 241) Landings.Add(Cue.To);
    for (int32 N = 0; N < FMortarFire::FlightTicks(3022); ++N) G.Step();
    TestEqual(TEXT("One patch per actual landing, including empty cells"), G.MortarFires.Num(), Landings.Num());
    for (const auto& F : G.MortarFires)
        TestTrue(TEXT("Fragment fire follows the rolled hex"), Landings.Contains(F.Cell) && F.Active(G.Tick));
    TestTrue(TEXT("Overlapping impacts do not multiply burns"), G.Army[0].SpellBurns.Num() == 1 &&
        G.Army[1].SpellBurns.Num() == int32(Landings.Contains(Base + 2)));
    if (!G.Army[0].SpellBurns.IsEmpty())
        TestEqual(TEXT("Fragment contact keeps the main shell's original pulse"),
            G.Army[0].SpellBurns[0].NextHit, 13 * BattleTime::Hz + FMortarFire::FlightTicks(0));

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 2, 1)) return false;
        const int32 Landing = Base + 1;
        Unit(1, Landing, Pike);
        Unit(1, Base + 2, Pike);
        Unit(1, Landing, Wing);
        Unit(0, Landing, Pike);
        G.Step();
        if (!TestEqual(TEXT("One main shell scheduled"), G.MortarFires.Num(), 1)) return false;
        const auto Fire = G.MortarFires[0];
        const uint32 Scheduled = G.StateHash();
        ++G.MortarFires[0].Cell;
        TestNotEqual(TEXT("Pending landings affect replay checksum"), G.StateHash(), Scheduled);
        G.MortarFires[0] = Fire;
        G.Tiles[Base].Site = ESite::Empty; // The projectile survives its source.
        while (G.Tick < Fire.Start - 1 && G.Winner == -2) G.Step();
        TestTrue(TEXT("No early debuff"), G.Army[0].SpellBurns.IsEmpty());
        G.Step();
        if (!TestTrue(TEXT("Landing ignites ground enemies, not splash neighbours, flyers or allies"),
            G.BuffIcons(G.Army[0]).Contains(G.Buffs.Find(101)) && G.Army[0].SpellBurns.Num() == 1 &&
            G.Army[1].SpellBurns.IsEmpty() && G.Army[2].SpellBurns.IsEmpty() && G.Army[3].SpellBurns.IsEmpty()))
            return false;
        const int32 First = Fire.Start + BattleTime::Hz;
        auto& Walker = G.Army[1];
        Walker.CastingUntil = 0;
        Walker.Next = Landing;
        Walker.LeavingCamp = true; // Finish this reserved leg regardless of nearby combat orders.
        Walker.Progress = .99f;
        G.Step();
        Walker.CastingUntil = 5000;
        if (!TestTrue(TEXT("Walking in later attaches a fresh full duration burn"),
            Walker.Cell == Landing && Walker.SpellBurns.Num() == 1 && Walker.SpellBurns[0].Until == Fire.End + 1 &&
            Walker.SpellBurns[0].NextHit == First + 1 && G.BuffIcons(Walker).Contains(G.Buffs.Find(101)))) return false;
        const FFixed BeforeBurn = Walker.HP;
        const FFixed Pulse = FMath::Max(FFixed(1), Fire.Power - .7f * G.Armor(Walker));
        while (G.Tick < First && G.Winner == -2) G.Step();
        TestFixedEqual(*this, TEXT("Entry uses its own clock"), Walker.HP, BeforeBurn);
        G.Step();
        TestTrue(TEXT("Standing inside never resets the pulse or stacks damage"),
            FixedNear(BeforeBurn - Walker.HP, Pulse, .001f) && Walker.SpellBurns.Num() == 1);
        while (G.Tick < Fire.End && G.Winner == -2) G.Step();
        TestTrue(TEXT("The floor goes out before the late entrant does"),
            G.MortarFires.IsEmpty() && G.Army[0].SpellBurns.IsEmpty() && Walker.SpellBurns.Num() == 1);
        G.Step();
        TestTrue(TEXT("The last pulse resolves and clears the icon"),
            Walker.SpellBurns.IsEmpty() && !G.BuffIcons(Walker).Contains(G.Buffs.Find(101)) &&
            FixedNear(BeforeBurn - Walker.HP, 3 * Pulse, .002f));
        TestTrue(TEXT("No ignition after the last ember"), Unit(1, Landing, Pike).SpellBurns.IsEmpty());
    }

    for (int32 Side : {0,1})
        for (bool Hand : {false,true})
        {
            Base = Reset(Hand, Side != 0);
            const int32 Dir = Side ? -1 : 1;
            if (!Build(Base, 2, 2, Side) || !Build(Base + Dir * 2, 1, 0, Side) ||
                !Build(Base + Dir * 3, 5, 0, 1 - Side) ||
                !G.GMBuild(1 - Side, Base + Dir * 4, ESite::Mine).IsEmpty() ||
                !G.GMBuild(Side, Base + Dir * 5, ESite::Camp, Pike).IsEmpty()) return false;
            auto& Ally = G.Tiles[Base + Dir * 2];
            auto& Hostile = G.Tiles[Base + Dir * 3];
            Ally.Cooldown = Hostile.Cooldown = 1000;
            Ally.HP = Hostile.HP = 5000;
            auto& Mine = G.Tiles[Base + Dir * 4];
            auto& Camp = G.Tiles[Base + Dir * 5];
            Mine.HP = Mine.MaxHP = Camp.HP = Camp.MaxHP = 5000;
            Camp.Timer = -1000; // Isolate beam pulses from reinforcements.
            Unit(Side, Base + Dir, Pike);
            Unit(1 - Side, Base + Dir, Pike);
            Unit(1 - Side, Base + Dir, Wing);
            Unit(1 - Side, Base - Dir, Pike);
            Unit(1 - Side, Base + Dir + G.Cols, Pike);
            Unit(Side, Base + Dir, Wing);
            const int32 Edge = Base / G.Cols * G.Cols + (Side ? 0 : G.Cols - 1);
            Unit(1 - Side, Edge, Pike);
            Unit(Side, Base + Dir, G.PlayerCardCount); // First neutral unit, in the mixed hex.
            const auto& Laser = G.Tiles[Base];
            const FFixed Pulse = G.Towers[Laser.Tower]->GetNumberField(TEXT("atk")) *
                G.TowerStats[Laser.Tower].Skill(3024)->Param[1];
            const int32 Start = G.LaserDuration(Base);
            TestTrue(TEXT("Laser charges without a lock and faces the enemy edge"),
                Pulse == 300 && Start == 12 * BattleTime::Hz && G.LaserPhase(Base) == ETowerPhase::Charging &&
                G.LaserCovers(Base, G.LaserEndCell(Base)) && !G.LaserCovers(Base, Base - Dir) &&
                !G.LaserCovers(Base, Base + Dir + G.Cols));
            for (int32 N = 1; N < Start; ++N) G.Step();
            TestTrue(TEXT("No ordinary attacks while charging"), G.Impacts.IsEmpty() && G.LaserRemaining(Base) == 1);
            G.Step();
            TestTrue(TEXT("First pulse hits enemy ground troops, flyers, tower and mine on the ray"),
                G.LaserPhase(Base) == ETowerPhase::Firing && G.Impacts.Num() == 5 &&
                Hostile.HP == 5000 - Pulse && Mine.HP == Hostile.HP &&
                G.Army[1].HP == 3000 - Pulse + G.Armor(G.Army[1]) && G.Army[2].HP < 3000 &&
                G.Army[3].HP == 3000 && G.Army[4].HP == 3000);
            TestTrue(TEXT("Friendly buildings, allies and neutral troops in the beam are unharmed"),
                Ally.HP == 5000 && Camp.HP == 5000 && G.Army[0].HP == 3000 && G.Army[5].HP == 3000 &&
                G.Army[7].Side == NeutralSide && G.Army[7].HP == 3000);
            TestTrue(TEXT("The last column takes a full pulse without wrapping to the next row"),
                G.Army[6].HP == 3000 - Pulse + G.Armor(G.Army[6]) && !G.LaserCovers(Base, Edge + Dir));
            for (int32 N = 0; N < 5 * BattleTime::Hz; ++N) G.Step();
            TestTrue(TEXT("Five pulses, then rest five seconds"), G.LaserPhase(Base) == ETowerPhase::Cooling &&
                G.LaserRemaining(Base) == 5 * BattleTime::Hz && Hostile.HP == 5000 - Pulse * 5 &&
                Mine.HP == Hostile.HP && Ally.HP == 5000 && Camp.HP == 5000 &&
                G.Army[0].HP == 3000 && G.Army[5].HP == 3000 && G.Army[7].HP == 3000);
            for (int32 N = 0; N < 5 * BattleTime::Hz; ++N) G.Step();
            TestTrue(TEXT("A complete fresh charge follows cooldown"), G.LaserPhase(Base) == ETowerPhase::Charging &&
                G.LaserRemaining(Base) == Start && Hostile.HP == 5000 - Pulse * 5);
            Ally.HP = Hostile.HP = Mine.HP = Camp.HP = 1;
            G.Army[0].HP = G.Army[1].HP = 1;
            G.Tick += Start - 1;
            G.Step();
            TestTrue(TEXT("Lethal pulses spare allies and clear hostile buildings without changing the fixed frontier"),
                Ally.Site == ESite::Tower && Ally.HP == 1 && Camp.Site == ESite::Camp && Camp.HP == 1 &&
                G.Army[0].HP == 1 && Hostile.Site == ESite::Empty && Mine.Site == ESite::Empty &&
                Mine.Side == Mine.InitialSide && Hostile.Side == Hostile.InitialSide && G.Kills[Side] == 1 && G.Kills[1-Side] == 0);
        }

    // Put both castles on the live beam path. Neither absorbs the shot.
    for (int32 Side : {0,1})
    {
        Reset();
        const int32 Dir = Side ? -1 : 1;
        const int32 Source = G.Castle[Side] - Dir, Behind = G.Castle[1-Side] + Dir;
        if (!Build(Source, 2, 2, Side) || !G.GMBuild(Side, Behind, ESite::Mine).IsEmpty() ||
            !G.GMBuild(1-Side, Behind + Dir, ESite::Camp, Pike).IsEmpty()) return false;
        auto& Mine = G.Tiles[Behind];
        auto& Camp = G.Tiles[Behind+Dir];
        Mine.HP = Camp.HP = 1000;
        G.Tick = G.LaserDuration(Source) - 1;
        G.Step();
        TestTrue(TEXT("The beam passes through both castles and a friendly mine to hit an enemy camp"),
            G.LaserCovers(Source, G.Castle[0]) && G.LaserCovers(Source, G.Castle[1]) &&
            G.Tiles[G.Castle[0]].HP == G.Tiles[G.Castle[0]].MaxHP &&
            G.Tiles[G.Castle[1]].HP == G.Tiles[G.Castle[1]].MaxHP &&
            G.Impacts.Num() == 1 && Camp.HP == 700 && Mine.HP == 1000);
    }

    const int32 Mage = Card(1007), Angel = Card(1008);
    if (Mage < 0 || Angel < 0) return false;
    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 3, 0) || !Build(Base - 1, 3, 1)) return false;
        Unit(0, Base + 1, Mage);
        Unit(0, Base + 2, Mage);
        Unit(0, Base + 3, Mage);
        Unit(1, Base + 1, Mage);
        Unit(0, Base + 1, Angel);
        const FFixed Normal = G.EffectiveAttack(G.Army[2]);
        TestFixedEqual(*this, TEXT("Overlapping magic towers grant +20% once"), G.EffectiveAttack(G.Army[0]), Normal * 1.2f, .001f);
        TestFixedEqual(*this, TEXT("Arcane Aura includes the second hex"), G.EffectiveAttack(G.Army[1]), Normal * 1.2f, .001f);
        TestTrue(TEXT("Magic aura excludes distant, hostile and physical attackers and never reduces cooldowns"),
            !G.Auras(G.Army[2]).MagicAttack && !G.Auras(G.Army[3]).MagicAttack && !G.Auras(G.Army[4]).MagicAttack &&
            G.SkillCooldown(G.Army[0], 100) == 100 && G.SkillCooldown(G.Army[4], 100) == 100);
        auto& Ally = G.Army[4];
        const FFixed Physical = G.EffectiveAttack(Ally);
        Ally.Angel.SwordUntil = G.Tick + 1;
        TestFixedEqual(*this, TEXT("Enchanted attack receives the aura"), G.EffectiveAttack(Ally), Physical * 1.2f, .001f);
        ++G.Tick;
        TestFixedEqual(*this, TEXT("Aura ends with the enchantment"), G.EffectiveAttack(Ally), Physical, .001f);
        G.Army[0].HandStars = 2;
        TestTrue(TEXT("Mage cooldown aura and tower attack aura work independently"),
            G.SkillCooldown(G.Army[1], 100) == 90 && FixedNear(G.EffectiveAttack(G.Army[1]), Normal * 1.2f));
        G.Tiles[Base].HP = 0;
        TestFixedEqual(*this, TEXT("Losing the last tower in range removes the bonus"), G.EffectiveAttack(G.Army[1]), Normal, .001f);
    }

    Base = Reset();
    if (!Build(Base, 3, 0) || !Build(Base - 1, 3, 1)) return false;
    Unit(0, Base + 1, Pike);
    Unit(0, Base + 2, Pike);
    Unit(0, Base + 3, Pike);
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 1, Pike);
    G.Tick = 14 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Disintegrate executes low ranks; a separate spell seals the survivors"),
        Count(3031) == 1 && Count(3032) == 1 && G.Army.Num() == 4 && G.Army.Last().Sealed(G.Tick));

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 3, 1) || !Build(Base - 1, 1, 0, 1)) return false;
        auto& Spire = G.Tiles[Base];
        auto& Other = G.Tiles[Base - 1];
        Spire.Cooldown = Other.Cooldown = 1000;
        Spire.TowerState.ReadyAt[1] = 1000; // Isolate the ray from Mana Seal.
        constexpr int32 Cooldown = 14 * BattleTime::Hz;
        G.Tick = Cooldown - 1;
        G.TowerTargets[0].Add(3, FAIRef{2});
        Spire.TowerFocus = {EAITarget::Building, Other.BuiltTick, Base - 1};
        G.Step();
        TestTrue(TEXT("Disintegrate waits for a soldier without losing the tower lock"),
            !Count(3031) && Spire.TowerState.ReadyAt[0] == Cooldown && Spire.TowerFocus.Cell == Base - 1);

        G.TowerTargets[0].Add(3, FAIRef{8}); // Farthest, even when a higher rank is closer.
        Unit(1, Base + 1, Mage);
        const int32 Chosen = Unit(1, Base + 2, Rider).Serial;
        const float Power = 4.f * G.Towers[Spire.Tower]->GetNumberField(TEXT("atk"));
        const FFixed Damage = Power - .8f * G.Armor(G.Army[1]);
        G.Step();
        TestTrue(TEXT("Disintegrate follows tower AI and deals four times attack as magic damage"),
            G.TowerCues.Num() == 1 && G.TowerCues[0].Skill == 3031 && G.TowerCues[0].Target == Chosen &&
            G.Army.Num() == 2 && G.Army[0].HP == 3000 && FixedNear(G.Army[1].HP, 3000 - Damage, .001f));
        TestEqual(TEXT("Ray cooldown begins on cast"), Spire.TowerState.ReadyAt[0], G.Tick + Cooldown);
        const int32 Rare = Unit(1, Base + 3, Wing).Serial;
        G.Tick += Cooldown - 1;
        G.Step();
        TestTrue(TEXT("The next ray selects the new farthest unit and executes a rare flier"),
            Count(3031) == 1 && G.TowerCues[0].Target == Rare && G.Army.Num() == 2);
        G.TowerTargets[0].Remove(3);
    }

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 3, 1)) return false;
        auto& Spire = G.Tiles[Base];
        Spire.Cooldown = 1000;
        Spire.TowerState.ReadyAt[0] = 1000;
        Unit(1, Base + 1, Pike);
        Unit(1, Base + 1, Wing);
        Unit(1, Base + 2, Pike);
        Unit(0, Base + 1, Pike);
        const int32 Cast = 9 * BattleTime::Hz, End = Cast + 5 * BattleTime::Hz;
        G.Tick = Cast - 2;
        G.Step();
        TestFalse(TEXT("No early seal"), G.Army[0].Sealed(G.Tick));
        G.Step();
        TestTrue(TEXT("Only enemies on the target hex are sealed, including fliers"),
            Count(3032) == 1 && G.Army[0].SealUntil == End && G.Army[1].SealUntil == End &&
            !G.Army[2].Sealed(G.Tick) && !G.Army[3].Sealed(G.Tick));
        TestEqual(TEXT("Seal recasts nine seconds after release"), Spire.TowerState.ReadyAt[1], 2 * Cast);
        G.Army[1].ClearSeal();
        TestTrue(TEXT("Cleansing removes the spire mark"), !G.Army[1].Sealed(G.Tick) && !G.Army[1].TowerDebuffs.SealFxUntil);
        G.Tick = End - 1;
        TestTrue(TEXT("Last tick of the seal"), G.Army[0].Sealed(G.Tick));
        G.Step();
        TestFalse(TEXT("Seal expires after five seconds"), G.Army[0].Sealed(G.Tick));
        G.Tick = 2 * Cast - 1;
        G.Step();
        TestTrue(TEXT("Second cast lands on time"), Count(3032) == 1 && G.Army[0].SealUntil == End + Cast);
    }

    Base = Reset();
    if (!Build(Base, 3, 2)) return false;
    Unit(1, Base + 1, Rider);
    const FFixed FullDefense = G.Armor(G.Army[0]);
    G.Tick = 12 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Hex and armor curse coexist"), G.Army[0].TowerDebuffs.Frog(G.Tick) &&
             G.Armor(G.Army[0]) == FullDefense * .5f);

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 3, 0)) return false;
        G.Tick = 20 * BattleTime::Hz; // Time spent as a basic tower must not pre-charge the black hole.
        if (!G.Upgrade(0, Base).IsEmpty() || !G.Upgrade(0, Base).IsEmpty() || !G.Upgrade(0, Base, 3).IsEmpty())
            return false;
        const auto& Site = G.Tiles[Base];
        auto& Stats = G.TowerStats[Site.Tower];
        const auto* Hole = Stats.Skill(3071);
        TestTrue(TEXT("Black hole tower inherits Arcane Aura and gains passive Gravity"),
                 Stats.Trait.Id == 3003 && Stats.Skills[0].Id == 3070 && !Stats.Skills[0].Cooldown &&
                 Stats.Skills[1].Id == 3071);
        if (!TestTrue(TEXT("343 is the third mage branch, with an independent cooldown"),
            Hole && Hole->Cooldown == 15 * BattleTime::Hz && Site.TowerState.ReadyAt[1] == G.Tick + Hole->Cooldown &&
            G.TowerAuraRadius(Site) == 2 && Stats.Skills[0].Param[0] == 2 &&
            G.Towers[Site.Tower]->GetIntegerField(TEXT("range")) == 3)) return false;
        const int32 Target = Base + 2, Due = Site.TowerState.ReadyAt[1];
        if (!Build(Base - 1, 1, 0, 1)) return false;
        auto& EnemyTower = G.Tiles[Base - 1];
        EnemyTower.Cooldown = 100;
        Unit(1, Target, Pike).Ward = {8000, 8000, Due + 500};
        Unit(1, Target, Wing);
        Unit(1, Target, Pike).ShieldUntil = Due + 2 * Hole->Cooldown + 1;
        Unit(0, Target, Mage);
        Unit(1, Target + 1, Pike);
        auto Moving = G.Army[0];
        Moving.CastingUntil = 0;
        for (int32 Offset : {0, 1, 2, 3, 4})
        {
            Moving.Cell = Base + Offset;
            TestFixedEqual(*this, TEXT("Gravity slows movement through the second ring only"),
                      G.MoveRate(Moving), Offset <= 2 ? .6f : 1.f, .001f);
            TestFixedEqual(*this, TEXT("Gravity does not slow attacks"), G.AttackRate(Moving), 1.f);
        }
        TestFixedEqual(*this, TEXT("Flying enemies are slowed"), G.TowerAuras(G.Army[1]).Gravity, .4f, .001f);
        TestFixedEqual(*this, TEXT("Invincible soldier ignores gravity"), G.TowerAuras(G.Army[2]).Gravity, 0.f);
        TestFixedEqual(*this, TEXT("Friendly soldier ignores gravity"), G.TowerAuras(G.Army[3]).Gravity, 0.f);
        TestFixedEqual(*this, TEXT("Friendly mage also receives the inherited +20% bonus"), G.TowerAuras(G.Army[3]).MagicAttack, .2f, .001f);
        {
            TGuardValue<FFixed> ShortGravity(Stats.Skills[0].Param[0], 1.f);
            TestFixedEqual(*this, TEXT("Gravity uses its own radius"), G.TowerAuras(G.Army[1]).Gravity, 0.f);
            TestFixedEqual(*this, TEXT("Shorter gravity does not shrink the friendly aura"), G.TowerAuras(G.Army[3]).MagicAttack, .2f, .001f);
        }
        G.Tick = Due - 2;
        G.Step();
        TestTrue(TEXT("No ordinary shot or early execution"), G.Army.Num() == 5 && G.Impacts.IsEmpty() &&
                 !Count(0) && !Count(3071) && EnemyTower.HP == EnemyTower.MaxHP);
        G.Step();
        TestTrue(TEXT("One gate consumes the ground and flying enemies on the chosen hex only"),
            Count(3071) == 1 && G.Army.Num() == 3 && G.Deaths.Num() == 2 && G.Kills[0] == 2 &&
            G.Army[0].Invincible(G.Tick) && G.Army[1].Side == 0 && G.Army[2].Cell == Target + 1 &&
            G.Deaths[0].Absorbed && G.Deaths[1].Absorbed && G.Teleports.IsEmpty());
        TestTrue(TEXT("Execution does not damage soldiers, wards or buildings"),
            G.Impacts.IsEmpty() && G.Reports[1][Pike].Taken == 0 && G.Reports[1][Wing].Taken == 0 &&
            EnemyTower.HP == EnemyTower.MaxHP && Site.TowerState.ReadyAt[1] == Due + Hole->Cooldown);
        TestFixedEqual(*this, TEXT("Magic aura persists while Black Hole recharges"), G.TowerAuras(G.Army[1]).MagicAttack, .2f, .001f);
        G.Tick = Due + Hole->Cooldown - 1;
        G.Step();
        TestTrue(TEXT("Black Hole reaches the third hex beyond both auras"),
            Count(3071) == 1 && G.TowerCues.Last().To == Base + 3 && G.Kills[0] == 3);
        Unit(1, Base + 4, Pike);
        G.Tick = Site.TowerState.ReadyAt[1] - 1;
        G.Step();
        TestTrue(TEXT("An enemy four hexes away leaves the gate ready"),
            !Count(3071) && Site.TowerState.ReadyAt[1] == G.Tick);
        G.Army[0].ShieldUntil = 0;
        G.Step();
        TestTrue(TEXT("Ready gate fires when an enemy becomes eligible"), Count(3071) == 1 && G.Kills[0] == 4);
        if (!Build(Base + G.Cols, 3, 3)) return false;
        Moving.Cell = Base;
        TestFixedEqual(*this, TEXT("Overlapping gravity auras do not stack"), G.MoveRate(Moving), .6f, .001f);
        G.Tiles[Base].HP = G.Tiles[Base + G.Cols].HP = 0;
        TestFixedEqual(*this, TEXT("Gravity ends immediately after destruction"), G.MoveRate(Moving), 1.f, .001f);
    }

    Base = Reset();
    const int32 Bat = Card(2005);
    if (Bat < 0 || !Build(Base, 3, 2)) return false;
    Unit(0, Base + 2, Pike);
    auto& Vampire = Unit(1, Base + 1, Bat);
    Vampire.HandStars = 4;
    Vampire.CastingUntil = 0;
    G.Tick = 12 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Polymorph also suppresses automatic spells while moving"),
        Vampire.TowerDebuffs.Frog(G.Tick) && Vampire.SwarmReady == 0 && !G.Army[0].Bats.Active(G.Tick));

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        Unit(0, Base + G.Cols, Pike); // Keep the physical foundation clear.
        Unit(0, Base + 1, Pike);
        Unit(0, Base + 2, Pike);
        Unit(0, Base + 3, Pike);
        Unit(1, Base + 1, Pike);
        const FFixed Normal = G.Armor(G.Army[0]);
        if (!Build(Base, 4, 0) || !Build(Base - 1, 4, 2)) return false;
        TestEqual(TEXT("The defense aura has a two-cell radius"), G.TowerAuraRadius(G.Tiles[Base]), 2);
        auto AtSource = G.Army[0];
        AtSource.Cell = Base;
        TestFixedEqual(*this, TEXT("3060 includes the source cell"), G.Armor(AtSource), Normal * 1.2f, .001f);
        for (int32 I : {0, 1, 2})
            TestFixedEqual(*this, TEXT("3060 grants defense once throughout both rings"),
                      G.Armor(G.Army[I]), Normal * 1.2f, .001f);
        TestTrue(TEXT("Outside the aura and hostile soldiers keep their armor"),
                 G.Armor(G.Army[3]) == Normal && G.Armor(G.Army[4]) == Normal);
        auto Moving = G.Army[2];
        Moving.Next = Base + 3;
        TestFixedEqual(*this, TEXT("Reserving a destination does not change armor"), G.Armor(Moving), Normal * 1.2f, .001f);
        Moving.Cell = Moving.Next;
        Moving.Next = INDEX_NONE;
        TestFixedEqual(*this, TEXT("Moving beyond the second ring ends the aura"), G.Armor(Moving), Normal);
        Moving.Side = NeutralSide;
        Moving.Cell = Base;
        TestFixedEqual(*this, TEXT("Neutral troops receive no tower aura"), G.TowerAuras(Moving).Defense, 0.f);
        G.Tiles[Base].HP = 0;
        TestFixedEqual(*this, TEXT("Another tower still covers the first ring"), G.Armor(G.Army[1]), Normal * 1.2f, .001f);
        TestFixedEqual(*this, TEXT("No lingering defense after the last source falls"), G.Armor(G.Army[2]), Normal);
        TestEqual(TEXT("A destroyed tower has no range overlay"), G.TowerAuraRadius(G.Tiles[Base]), INDEX_NONE);
    }

    Base = Reset();
    if (!Build(Base, 4, 1) || !Build(Base + 3, 2, 0, 1)) return false;
    Unit(0, Base + 2, Pike);
    const float Shell = G.Towers[G.Tiles[Base + 3].Tower]->GetNumberField(TEXT("atk"));
    const FFixed ProtectedArmor = G.Armor(G.Army[0]);
    G.Step();
    TestFixedEqual(*this, TEXT("Cannon damage uses the soldier's boosted defense"),
              3000.f - G.Army[0].HP, Shell - ProtectedArmor, .001f);

    for (bool Hand : {false, true})
    {
        Base = Reset(Hand);
        if (!Build(Base, 4, 1)) return false;
        const auto& Site = G.Tiles[Base];
        const float Attack = G.Towers[Site.Tower]->GetNumberField(TEXT("atk"));
        const float Support = 2.f * Attack;
        Unit(0, Base + 3, Pike, 20).SealUntil = 500;
        Unit(0, Base + 3, Pike, 50).SealUntil = 500;
        Unit(1, Base + 3, Pike).SealUntil = 500;
        Unit(0, Base + 2, Pike, 40).SealUntil = 500;
        Unit(0, Base + 4, Pike, 10).SealUntil = 500;

        G.Tick = 10 * BattleTime::Hz - 1;
        G.Step();
        const auto& Ward = G.Army[0].Ward;
        TestTrue(TEXT("Only the weakest ally within three hexes gets a five-second ward for twice attack"),
            Ward.Amount == Support && Ward.Maximum == Support && Ward.Until == G.Tick + 5 * BattleTime::Hz &&
            !G.Army[1].Ward.Active(G.Tick) && !G.Army[3].Ward.Active(G.Tick) && !G.Army[4].Ward.Active(G.Tick) &&
            Site.TowerState.ReadyAt[0] == G.Tick + 10 * BattleTime::Hz);
        if (G.Impacts.IsEmpty()) return false;
        const auto& Shot = G.Impacts.Last();
        const FFixed Expected = Attack * (Shot.Critical ? 1.5f : 1.f) - G.Armor(G.Army[2]);
        TestFixedEqual(*this, TEXT("Engaging an ally no longer increases tower damage"), Shot.Amount, Expected, .001f);

        constexpr int32 HealCooldown = 13 * BattleTime::Hz;
        G.Tick = HealCooldown - 2;
        G.Step();
        TestTrue(TEXT("No early heal or cleanse"), G.Army[0].HP == 20 && G.Army[0].Sealed(G.Tick));
        G.Step();
        TestTrue(TEXT("At thirteen seconds each ally in the target hex heals for twice attack and loses a seal"),
            G.Army[0].HP == 20 + Support && G.Army[1].HP == 50 + Support &&
            !G.Army[0].Sealed(G.Tick) && !G.Army[1].Sealed(G.Tick) &&
            Site.TowerState.ReadyAt[1] == G.Tick + HealCooldown);
        TestTrue(TEXT("Redemption skips the enemy and both neighboring hexes"),
            G.Army[2].Sealed(G.Tick) && G.Army[3].Sealed(G.Tick) && G.Army[4].Sealed(G.Tick) &&
            G.Army[3].HP == 40 && G.Army[4].HP == 10);
    }

    Base = Reset();
    if (!Build(Base, 4, 2)) return false;
    Unit(1, Base + 5, Rider);
    G.Step();
    TestTrue(TEXT("Crossbow cannot fire at five hexes"), G.Impacts.IsEmpty());
    const int32 AtFour = Unit(1, Base + 4, Rider).Serial;
    G.Step();
    TestTrue(TEXT("Crossbow fires at four hexes"), G.Impacts.Num() == 1 && G.Impacts[0].Target == AtFour);

    Base = Reset();
    if (!Build(Base, 4, 2)) return false;
    for (int32 N = 1; N <= 4; ++N) Unit(1, Base + N, Rider);
    G.Tick = 8 * BattleTime::Hz - 1;
    G.Step();
    // The first three riders lose health to 3064. The basic shot still aims at the nearest rider.
    if (!TestEqual(TEXT("Three pierce hits plus one basic shot"), G.Impacts.Num(), 4)) return false;
    TestTrue(TEXT("Piercing bolt caps at three, basic shot prefers nearest"), Count(3064) == 1 &&
        G.Impacts[0].Target == G.Army[0].Serial && G.Impacts[1].Target == G.Army[1].Serial &&
        G.Impacts[2].Target == G.Army[2].Serial && G.Impacts[3].Target == G.Army[0].Serial);
    const float Bolt = G.Towers[G.Tiles[Base].Tower]->GetNumberField(TEXT("atk"));
    TestFixedEqual(*this, TEXT("Cavalry bonus and half armor on basic bolt"), G.Impacts.Last().Amount,
        Bolt * 1.3f * (G.Impacts.Last().Critical ? 1.5f : 1.f) - G.Armor(G.Army[0]) * .5f, .001f);

    Base = Reset();
    if (!Build(Base, 5, 1)) return false;
    auto& Bone = G.Tiles[Base];
    Bone.HP -= 100;
    Unit(1, Base + 1, Pike, 1);
    Unit(0, Base + 1, Pike, 0);
    Unit(1, Base + 1, Pike, 0).ExpiresAt = 100;
    G.Step();
    TestTrue(TEXT("Soul collection excludes timed summons and does not consume corpses"),
        Bone.TowerState.Souls == 3 && G.Fallen.Num() == 3 && Bone.HP > Bone.MaxHP - 100);
    Bone.TowerState.Souls = 6;
    Bone.Cooldown = 10;
    G.Step();
    TestTrue(TEXT("No target preserves the full volley"), Bone.TowerState.Souls == 6 && !Count(3066));
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 2, Pike);
    G.TowerTargets[0].Add(5, FAIRef{8}); // Farthest, not the first soldier in Army.
    const int32 Focus = G.Army[1].Serial;
    const FFixed PerShot = 40.f * .3f - G.Armor(G.Army[1]) * .8f;
    G.Step();
    TestTrue(TEXT("All six soul bolts follow the AI choice and apply magic armor separately"),
        Bone.TowerState.Souls == 0 && Count(3066) == 6 && G.Army[0].HP == 3000 &&
        FixedNear(G.Army[1].HP, 3000 - 6 * PerShot, .002f) &&
        !G.TowerCues.ContainsByPredicate([&](const FTowerCue& Cue) { return Cue.Skill == 3066 && Cue.Target != Focus; }));
    Bone.TowerState.Souls = 6;
    G.Army[1].HP = 1;
    G.Step();
    TestTrue(TEXT("Lethal first bolt does not redirect the rest"), G.Army.Num() == 1 && G.Army[0].HP == 3000);
    G.TowerTargets[0].Remove(5);

    Base = Reset();
    if (!Build(Base, 5, 2)) return false;
    auto& Bell = G.Tiles[Base];
    const auto& BellStats = G.TowerStats[Bell.Tower];
    const auto& Age = BellStats.Skills[0];
    const auto& Wail = BellStats.Skills[1];
    TestTrue(TEXT("Both bell skills have clickable buff descriptions"),
        Age.Links.Num() == 2 && Age.Links[0].Buff && Age.Links[0].Title == G.Buffs[106].Name &&
        Age.Links[1].Shape == ESkillArea::Circle && !Age.Links[1].Self &&
        Age.Links[0].Body.Contains(TEXT("攻速")) && Wail.Links.Num() == 2 && Wail.Links[0].Buff &&
        Wail.Links[1].Shape == ESkillArea::Circle && Wail.Links[1].Self &&
        Wail.Links[0].Title == G.Buffs[120].Name && Wail.Links[0].Body.Contains(TEXT("50%")));
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 2, Wing);
    Unit(1, Base + 3, Pike);
    Unit(0, Base + 1, Pike);
    auto FearAt = [&](const FSoldier& U) { return G.TowerAuras(U).FearOn(U, G.Tick); };
    FSoldier Probe = G.Army[0];
    Probe.Cell = Base;
    TestTrue(TEXT("Passive fear covers own hex and two rings including flyers, with no soul cost"),
        !Wail.Cooldown && !Bell.TowerState.Souls && FearAt(Probe).FromAura() &&
        FearAt(G.Army[0]).Chance == .5f && FearAt(G.Army[1]).FromAura() &&
        !FearAt(G.Army[2]).Active(G.Tick) && !FearAt(G.Army[3]).Active(G.Tick));
    Probe.Cell = Base + 3;
    Probe.Next = Base + 2;
    TestFalse(TEXT("A reserved step is not an aura hit"), FearAt(Probe).Active(G.Tick));
    Probe.Cell = Base + 2;
    Probe.Next = INDEX_NONE;
    Probe.VoidBody = true;
    TestFalse(TEXT("Untargetable soldiers are immune to the bell"), FearAt(Probe).Active(G.Tick));
    Probe.VoidBody = false;
    Probe.Fear = {100, .5f, 0};
    TestTrue(TEXT("A knight's timed fear stays separate"), FearAt(Probe).Until == 100);
    Probe.Fear = {};
    TestTrue(TEXT("Cleansing timed fear leaves the aura intact"), FearAt(Probe).FromAura());
    Bell.TowerState.Souls = 3;
    const FFixed Original = G.MaxHP(G.Army[1]);
    G.Tick = 14 * BattleTime::Hz - 1;
    auto Twin = G;
    G.Step();
    Twin.Step();
    TestTrue(TEXT("Bell spends three souls on aging and has no timed fear cast"),
        Bell.TowerState.Souls == 0 && G.MaxHP(G.Army[1]) == Original * .75f &&
        G.AttackRate(G.Army[1]) == .75f && G.BuffIcons(G.Army[1]).Contains(G.Buffs.Find(106)) &&
        !Count(3069) && !G.Army[0].Fear.Active(G.Tick) && FearAt(G.Army[1]).FromAura());
    TestEqual(TEXT("Skill and soul states are deterministic"), G.StateHash(), Twin.StateHash());
    Twin.Tiles[Base].TowerState.Souls++;
    TestNotEqual(TEXT("The hash detects a soul mismatch"), G.StateHash(), Twin.StateHash());
    Bell.HP = 0;
    TestFalse(TEXT("Destroying the bell removes its fear immediately"), FearAt(G.Army[1]).Active(G.Tick));
    G.Tick += 5 * BattleTime::Hz;
    TestTrue(TEXT("Aging expires with both stat reductions and icon"),
        G.MaxHP(G.Army[1]) == Original && G.AttackRate(G.Army[1]) == 1 &&
        !G.BuffIcons(G.Army[1]).Contains(G.Buffs.Find(106)));

    Base = Reset();
    if (!Build(Base, 5, 2)) return false;
    G.Tiles[Base].Cooldown = 10;
    // Leave space for the second body's physical offset inside the fear aura.
    Unit(0, Base + 1, Pike);
    auto& Attacker = Unit(1, Base + 1, Pike);
    TestTrue(TEXT("The attacking body is inside the bell aura"), FearAt(Attacker).FromAura());
    Attacker.CastingUntil = 0;
    Attacker.Cooldown = 0;
    G.TowerStats[G.Tiles[Base].Tower].Skills[1].Buff[0] = 100;
    // Force a basic attack and allow the two bodies to reach melee contact.
    G.Programs[1].Add(G.Cards[Pike].Id).Rules.Add({13, {2}, {}, {}, {9}, {{3}}});
    for (int32 N = 0; N < BattleTime::Hz && Attacker.Cooldown <= 0; ++N) G.Step();
    TestEqual(TEXT("The first swing misses due to passive fear"), Attacker.Fear.MissedAt, G.Tick);
    TestTrue(TEXT("A passive fear miss spends the attack"), Attacker.Cooldown > 0);
    TestTrue(TEXT("Fear causes neither damage nor a spell cast"), G.Army[0].HP == 3000 && !Count(3069));
    G.Tiles[Base].HP = 0;
    Attacker.Cooldown = 0;
    G.Step();
    TestTrue(TEXT("The attacker can hit immediately when the last source is lost"), G.Army[0].HP < 3000);
    return true;
}
}
#endif
