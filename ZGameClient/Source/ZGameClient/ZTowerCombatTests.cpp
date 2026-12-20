#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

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
            G.Hands[Side].TowerCredits = G.HandConfig.TowerQuota.Limit;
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
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 1, Wing);
    G.Step();
    G.Tiles[Base].Cooldown = 0;
    G.Step();
    auto& Hit = G.Army[0];
    Hit.CastingUntil = 0;
    Hit.HoldEdge = false;
    TestTrue(TEXT("141 uses range four and refreshes movement/attack slow without stacking"),
        G.Towers[G.Tiles[Base].Tower]->GetIntegerField(TEXT("range")) == 4 &&
        Hit.TowerDebuffs.SlowUntil == G.Tick + 3 * BattleTime::Hz &&
        FMath::IsNearlyEqual(G.MoveRate(Hit), .8f) && FMath::IsNearlyEqual(G.AttackRate(Hit), .8f));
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

    Base = Reset();
    if (!Build(Base, 1, 2)) return false;
    Unit(1, Base + 1, Rider);
    G.Tick = 10 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Sniper and shot independently mature from construction"), Count(3013) == 1 && Count(3014) == 1);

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
        const float BeforeBurn = Walker.HP;
        const float Pulse = FMath::Max(1.f, Fire.Power - .7f * G.Armor(Walker));
        while (G.Tick < First && G.Winner == -2) G.Step();
        TestEqual(TEXT("Entry uses its own clock"), Walker.HP, BeforeBurn);
        G.Step();
        TestTrue(TEXT("Standing inside never resets the pulse or stacks damage"),
            FMath::IsNearlyEqual(BeforeBurn - Walker.HP, Pulse, .001f) && Walker.SpellBurns.Num() == 1);
        while (G.Tick < Fire.End && G.Winner == -2) G.Step();
        TestTrue(TEXT("The floor goes out before the late entrant does"),
            G.MortarFires.IsEmpty() && G.Army[0].SpellBurns.IsEmpty() && Walker.SpellBurns.Num() == 1);
        G.Step();
        TestTrue(TEXT("The last pulse resolves and clears the icon"),
            Walker.SpellBurns.IsEmpty() && !G.BuffIcons(Walker).Contains(G.Buffs.Find(101)) &&
            FMath::IsNearlyEqual(BeforeBurn - Walker.HP, 3 * Pulse, .002f));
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
            const auto& Laser = G.Tiles[Base];
            const float Pulse = G.Towers[Laser.Tower]->GetNumberField(TEXT("atk")) *
                G.TowerStats[Laser.Tower].Skill(3024)->Param[1];
            const int32 Start = G.LaserDuration(Base);
            TestTrue(TEXT("Laser charges without a lock and faces the enemy edge"),
                Pulse == 300 && Start == 12 * BattleTime::Hz && G.LaserPhase(Base) == ETowerPhase::Charging &&
                G.LaserCovers(Base, G.LaserEndCell(Base)) && !G.LaserCovers(Base, Base - Dir) &&
                !G.LaserCovers(Base, Base + Dir + G.Cols));
            for (int32 N = 1; N < Start; ++N) G.Step();
            TestTrue(TEXT("No ordinary attacks while charging"), G.Impacts.IsEmpty() && G.LaserRemaining(Base) == 1);
            G.Step();
            TestTrue(TEXT("First pulse hits both armies, flyers and all non-castle buildings on the ray"),
                G.LaserPhase(Base) == ETowerPhase::Firing && G.Impacts.Num() == 9 &&
                Ally.HP == 5000 - Pulse && Hostile.HP == Ally.HP && Mine.HP == Ally.HP && Camp.HP == Ally.HP &&
                G.Army[0].HP == 3000 - Pulse + G.Armor(G.Army[0]) && G.Army[1].HP < 3000 &&
                G.Army[2].HP < 3000 && G.Army[5].HP < 3000 && G.Army[3].HP == 3000 && G.Army[4].HP == 3000);
            TestTrue(TEXT("The last column takes a full pulse without wrapping to the next row"),
                G.Army[6].HP == 3000 - Pulse + G.Armor(G.Army[6]) && !G.LaserCovers(Base, Edge + Dir));
            for (int32 N = 0; N < 5 * BattleTime::Hz; ++N) G.Step();
            TestTrue(TEXT("Five pulses, then rest five seconds"), G.LaserPhase(Base) == ETowerPhase::Cooling &&
                G.LaserRemaining(Base) == 5 * BattleTime::Hz && Ally.HP == 5000 - Pulse * 5 &&
                Hostile.HP == Ally.HP && Mine.HP == Ally.HP && Camp.HP == Ally.HP);
            for (int32 N = 0; N < 5 * BattleTime::Hz; ++N) G.Step();
            TestTrue(TEXT("A complete fresh charge follows cooldown"), G.LaserPhase(Base) == ETowerPhase::Charging &&
                G.LaserRemaining(Base) == Start && Ally.HP == 5000 - Pulse * 5);
            Ally.HP = Hostile.HP = Mine.HP = Camp.HP = 1;
            G.Army[0].HP = G.Army[1].HP = 1;
            G.Tick += Start - 1;
            G.Step();
            TestTrue(TEXT("Friendly fire gives no territory or kills to the enemy"),
                Ally.Site == ESite::Empty && Ally.Side == Side && Hostile.Site == ESite::Empty &&
                Camp.Site == ESite::Empty && Camp.Side == Side && Mine.Site == ESite::Empty && Mine.Side == Side &&
                Hostile.Side == Side && G.Kills[Side] == 1 && G.Kills[1-Side] == 0);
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
        TestTrue(TEXT("Both castles are immune and the beam hits structures beyond them"),
            G.LaserCovers(Source, G.Castle[0]) && G.LaserCovers(Source, G.Castle[1]) &&
            G.Tiles[G.Castle[0]].HP == G.Tiles[G.Castle[0]].MaxHP &&
            G.Tiles[G.Castle[1]].HP == G.Tiles[G.Castle[1]].MaxHP &&
            G.Impacts.Num() == 2 && Camp.HP == 700 && Mine.HP == 700);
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
        const float Normal = G.EffectiveAttack(G.Army[2]);
        TestEqual(TEXT("Overlapping magic towers grant +20% once"), G.EffectiveAttack(G.Army[0]), Normal * 1.2f, .001f);
        TestEqual(TEXT("The second hex is included"), G.EffectiveAttack(G.Army[1]), Normal * 1.2f, .001f);
        TestTrue(TEXT("Magic aura excludes distant, hostile and physical attackers and never reduces cooldowns"),
            !G.Auras(G.Army[2]).MagicAttack && !G.Auras(G.Army[3]).MagicAttack && !G.Auras(G.Army[4]).MagicAttack &&
            G.SkillCooldown(G.Army[0], 100) == 100 && G.SkillCooldown(G.Army[4], 100) == 100);
        auto& Ally = G.Army[4];
        const float Physical = G.EffectiveAttack(Ally);
        Ally.Angel.SwordUntil = G.Tick + 1;
        TestEqual(TEXT("Enchanted attack receives the aura"), G.EffectiveAttack(Ally), Physical * 1.2f, .001f);
        ++G.Tick;
        TestEqual(TEXT("Aura ends with the enchantment"), G.EffectiveAttack(Ally), Physical, .001f);
        G.Army[0].HandStars = 2;
        TestTrue(TEXT("Mage cooldown aura and tower attack aura work independently"),
            G.SkillCooldown(G.Army[1], 100) == 90 && FMath::IsNearlyEqual(G.EffectiveAttack(G.Army[1]), Normal * 1.2f));
        G.Tiles[Base].HP = 0;
        TestEqual(TEXT("Losing the last tower in range removes the bonus"), G.EffectiveAttack(G.Army[1]), Normal, .001f);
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
        const float Damage = Power - .8f * G.Armor(G.Army[1]);
        G.Step();
        TestTrue(TEXT("Disintegrate follows tower AI and deals four times attack as magic damage"),
            G.TowerCues.Num() == 1 && G.TowerCues[0].Skill == 3031 && G.TowerCues[0].Target == Chosen &&
            G.Army.Num() == 2 && G.Army[0].HP == 3000 && FMath::IsNearlyEqual(G.Army[1].HP, 3000 - Damage, .001f));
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
    const float FullDefense = G.Armor(G.Army[0]);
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
            G.TowerAuraRadius(Site) == 2 && G.Towers[Site.Tower]->GetIntegerField(TEXT("range")) == 2)) return false;
        const int32 Target = Base + 2, Due = Site.TowerState.ReadyAt[1];
        if (!Build(Base - 1, 1, 0, 1)) return false;
        auto& EnemyTower = G.Tiles[Base - 1];
        EnemyTower.Cooldown = 100;
        Unit(1, Target, Pike).Ward = {8000, 8000, Due + 500};
        Unit(1, Target, Wing);
        Unit(1, Target, Pike).ShieldUntil = Due + 500;
        Unit(0, Target, Mage);
        Unit(1, Target + 1, Pike);
        auto Moving = G.Army[0];
        Moving.CastingUntil = 0;
        for (int32 Offset : {0, 1, 2, 3})
        {
            Moving.Cell = Base + Offset;
            TestEqual(TEXT("Only movement slows, including the tower cell and second ring"),
                      G.MoveRate(Moving), Offset <= 2 ? .6f : 1.f, .001f);
            TestEqual(TEXT("Gravity does not slow attacks"), G.AttackRate(Moving), 1.f);
        }
        TestEqual(TEXT("Flying enemies in the outer ring are slowed"), G.TowerAuras(G.Army[1]).Gravity, .4f, .001f);
        TestEqual(TEXT("Invincible soldier ignores gravity"), G.TowerAuras(G.Army[2]).Gravity, 0.f);
        TestEqual(TEXT("Friendly soldier ignores gravity"), G.TowerAuras(G.Army[3]).Gravity, 0.f);
        TestEqual(TEXT("Friendly mage also receives the inherited +20% bonus"), G.TowerAuras(G.Army[3]).MagicAttack, .2f, .001f);
        {
            TGuardValue<float> ShortGravity(Stats.Skills[0].Param[0], 1.f);
            TestEqual(TEXT("Gravity uses its own radius"), G.TowerAuras(G.Army[1]).Gravity, 0.f);
            TestEqual(TEXT("Shorter gravity does not shrink the friendly aura"), G.TowerAuras(G.Army[3]).MagicAttack, .2f, .001f);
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
        TestEqual(TEXT("Magic aura persists while Black Hole recharges"), G.TowerAuras(G.Army[1]).MagicAttack, .2f, .001f);
        G.Tick = Due + Hole->Cooldown - 1;
        G.Step();
        TestTrue(TEXT("No target leaves the gate ready"), !Count(3071) && Site.TowerState.ReadyAt[1] == G.Tick);
        G.Army[0].ShieldUntil = 0;
        G.Step();
        TestTrue(TEXT("Ready gate fires when an enemy becomes eligible"), Count(3071) == 1 && G.Kills[0] == 3);
        if (!Build(Base + G.Cols, 3, 3)) return false;
        Moving.Cell = Base;
        TestEqual(TEXT("Overlapping gravity auras do not stack"), G.MoveRate(Moving), .6f, .001f);
        G.Tiles[Base].HP = G.Tiles[Base + G.Cols].HP = 0;
        TestEqual(TEXT("Gravity ends immediately after destruction"), G.MoveRate(Moving), 1.f, .001f);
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
        Unit(0, Base, Pike); // A soldier crossing the tower's own hex.
        Unit(0, Base + 1, Pike);
        Unit(0, Base + 2, Pike);
        Unit(0, Base + 3, Pike);
        Unit(1, Base + 1, Pike);
        const float Normal = G.Armor(G.Army[0]);
        if (!Build(Base, 4, 0) || !Build(Base - 1, 4, 2)) return false;
        TestEqual(TEXT("The defense aura has a two-hex radius"), G.TowerAuraRadius(G.Tiles[Base]), 2);
        for (int32 I : {0, 1, 2})
            TestEqual(TEXT("3060 grants defense once, including the source and outer ring"),
                      G.Armor(G.Army[I]), Normal * 1.2f, .001f);
        TestTrue(TEXT("Outside the aura and hostile soldiers keep their armor"),
                 G.Armor(G.Army[3]) == Normal && G.Armor(G.Army[4]) == Normal);
        auto Moving = G.Army[2];
        Moving.Next = Base + 3;
        TestEqual(TEXT("Reserving a destination does not change armor"), G.Armor(Moving), Normal * 1.2f, .001f);
        Moving.Cell = Moving.Next;
        Moving.Next = INDEX_NONE;
        TestEqual(TEXT("Moving beyond the second ring ends the aura"), G.Armor(Moving), Normal);
        Moving.Side = NeutralSide;
        Moving.Cell = Base;
        TestEqual(TEXT("Neutral troops receive no tower aura"), G.TowerAuras(Moving).Defense, 0.f);
        G.Tiles[Base].HP = 0;
        TestEqual(TEXT("Another tower still covers the first ring"), G.Armor(G.Army[1]), Normal * 1.2f, .001f);
        TestEqual(TEXT("No lingering defense after the last source falls"), G.Armor(G.Army[2]), Normal);
        TestEqual(TEXT("A destroyed tower has no range overlay"), G.TowerAuraRadius(G.Tiles[Base]), INDEX_NONE);
    }

    Base = Reset();
    if (!Build(Base, 4, 1) || !Build(Base + 3, 2, 0, 1)) return false;
    Unit(0, Base + 2, Pike);
    const float Shell = G.Towers[G.Tiles[Base + 3].Tower]->GetNumberField(TEXT("atk"));
    const float ProtectedArmor = G.Armor(G.Army[0]);
    G.Step();
    TestEqual(TEXT("Cannon damage uses the soldier's boosted defense"),
              3000.f - G.Army[0].HP, Shell - ProtectedArmor, .001f);

    Base = Reset();
    if (!Build(Base, 4, 1)) return false;
    Unit(0, Base + 1, Pike, 20).SealUntil = 500;
    Unit(0, Base + 1, Pike, 50);
    Unit(1, Base + 1, Pike);
    G.Tick = 15 * BattleTime::Hz - 1;
    G.Step();
    TestTrue(TEXT("Shield targets the weakest, heal and dispel cover the allied hex"),
        G.Army[0].Ward.Active(G.Tick) && !G.Army[1].Ward.Active(G.Tick) &&
        !G.Army[0].Sealed(G.Tick) && G.Army[0].HP == 60 && G.Army[1].HP == 90);
    if (G.Impacts.IsEmpty()) return false;
    const auto& Shot = G.Impacts.Last();
    const auto& Royal = G.Towers[G.Tiles[Base].Tower];
    const float Expected = Royal->GetNumberField(TEXT("atk")) * (Shot.Critical ? 1.5 : 1.) - G.Armor(G.Army[2]);
    TestEqual(TEXT("Engaging an ally no longer increases tower damage"), Shot.Amount, Expected, .001f);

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
    TestEqual(TEXT("Cavalry bonus and half armor on basic bolt"), G.Impacts.Last().Amount,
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
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 2, Pike);
    G.Step();
    TestTrue(TEXT("Six souls fan out to both targets"), Bone.TowerState.Souls == 0 && Count(3066) == 6 &&
        G.Army[0].HP < 3000 && G.Army[1].HP < 3000);

    Base = Reset();
    if (!Build(Base, 5, 2)) return false;
    auto& Bell = G.Tiles[Base];
    Bell.TowerState.Souls = 3;
    Unit(1, Base + 1, Pike);
    Unit(1, Base + 2, Pike);
    const float Original = G.MaxHP(G.Army[1]);
    G.Tick = 14 * BattleTime::Hz - 1;
    auto Twin = G;
    G.Step();
    Twin.Step();
    TestTrue(TEXT("Bell spends three souls, ages adjacent cells but fears only nearby soldiers"),
        Bell.TowerState.Souls == 0 && G.MaxHP(G.Army[1]) == Original * .75f &&
        G.Army[0].Fear.Active(G.Tick) && !G.Army[1].Fear.Active(G.Tick));
    TestEqual(TEXT("Skill and soul states are deterministic"), G.StateHash(), Twin.StateHash());
    Twin.Tiles[Base].TowerState.Souls++;
    TestNotEqual(TEXT("The hash detects a soul mismatch"), G.StateHash(), Twin.StateHash());
    return true;
}
}
#endif
