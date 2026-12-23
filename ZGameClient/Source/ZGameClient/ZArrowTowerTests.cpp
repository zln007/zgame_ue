#include "ZMatch.h"
#include "ZCourtyard.h"
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"

#if WITH_DEV_AUTOMATION_TESTS
using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArrowTowerTest, "ZGame.Landscape.Hand.ArrowTower.Rules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArrowTowerTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Id == 44 && C.Effect == ESpecialEffect::ArrowTower; });
    auto Card = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Archer = Card(1003), Ghost = Card(2003), Warrior = Card(1001);
    if (Kit < 0 || Archer < 0 || Ghost < 0 || Warrior < 0) return false;
    const auto& Rule = G.HandConfig.Specials[Kit];
    G.HandConfig.MirrorChance = 0;
    const FHandCard Special{1, INDEX_NONE, 0, 0, false, Kit};
    TestTrue(TEXT("Only ranged assassins qualify at their current level before the tower bonus"),
        Rule.BuildingKit() && Rule.Params[0] == 1 && Rule.SelectsTroop() &&
        !G.CanMakeBuilding(Special, {2, FHandCard::MineId}) && !G.CanMakeBuilding(Special, Special));
    for (int32 I = 0; I < G.PlayerCardCount; ++I)
        for (int32 Level = 0; Level <= HandRules::Breakthrough; ++Level)
        {
            const FHandCard Troop{2, I, Level};
            const bool Eligible = I == Archer || I == Ghost || (G.Cards[I].Id == 2004 && Level >= 4);
            TestEqual(*FString::Printf(TEXT("Current roster ID %d level %d, both merge directions"), G.Cards[I].Id, Level),
                G.CanMakeBuilding(Special, Troop) && G.CanMakeBuilding(Troop, Special), Eligible);
            TestEqual(TEXT("Highlight uses the same eligibility"), G.CanTargetTroop(Rule, Troop), Eligible);
        }

    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(Side != 0), 512, true);
        G.RedAuto = G.Auto = false;
        G.Tick = 0;
        G.SpecialPool = {Kit};
        G.Gold[Side] = 500;
        auto& Hand = G.Hands[Side];
        Hand = {};
        Hand.NextToken = 4;
        Hand.Slots[G.HandConfig.TroopCapacity] = Special;
        Hand.Slots[1] = {2, Warrior, 0};
        const int32 Unit = Side ? Ghost : Archer;
        const int32 Level = Side ? 0 : HandRules::Breakthrough;
        G.Programs[Side].Add(G.Cards[Unit].Id, FAIProgram{});
        Hand.FortuneEnd = 100; // Guarantee the sniper’s pierce without changing its attack value.
        Hand.Slots[2] = {3, Unit, Level};
        const uint32 Before = G.StateHash();
        TestTrue(TEXT("Wrong target or unmerged play consumes nothing"),
            !G.MergeCards(Side, 1, 2).IsEmpty() && !G.UseSpecial(Side, 1, 3).IsEmpty() &&
            !G.UseSpecial(Side, 1).IsEmpty() && G.StateHash() == Before);
        if (!TestTrue(TEXT("One new token, free fusion in either direction"),
            G.MergeCards(Side, Side ? 3 : 1, Side ? 1 : 3).IsEmpty() && Hand.Index(4) == 2 &&
            G.IsArrowTower(*Hand.Find(4)) && Hand.Find(4)->Level == Level && Hand.Find(4)->Card == Unit &&
            !Hand.Find(1) && !Hand.Find(3) && G.Gold[Side] == 500)) return false;

        const int32 At = G.Cols * 2 + G.Cols / 2;
        for (auto& Tile : G.Tiles) { Tile.Cooldown = 1000; Tile.Terrain = 0; }
        auto& T = G.Tiles[At];
        T.Side = Side;
        T.Count[1 - Side] = 1;
        const int32 Cost = G.HandCost(Side, 4);
        TestTrue(TEXT("Reservations block building"), !G.PlayCard(Side, 4, At).IsEmpty() && Hand.Find(4) && G.Gold[Side] == 500);
        T.Count[1 - Side] = 0;
        G.Gold[Side] = Cost - 1;
        TestTrue(TEXT("No loss on insufficient funds"), !G.PlayCard(Side, 4, At).IsEmpty() && Hand.Find(4));
        G.Gold[Side] = 500;
        if (!TestTrue(TEXT("Only the special tower is deployed, even at zero regular credits"),
            G.PlayCard(Side, 4, At).IsEmpty() && !Hand.Find(4) && G.Gold[Side] == 500 - Cost &&
            T.Garrisoned() && T.HP == G.HandConfig.GuardHP && AbbeySite(G, T) == GuardTowerArt &&
            G.Army.Num() == 1 && G.TowerGuard(T) == &G.Army[0] && !Hand.TowerCredits[0] &&
            !G.TowerStatus(Side).TotalCount && !G.Upgrade(Side, At).IsEmpty() && !G.CanMoveSite(Side, At, INDEX_NONE))) return false;
        const int32 Serial = G.Army[0].Serial;
        TestTrue(TEXT("The garrisoned card cannot be sold as a regular tower"),
            G.TowerRefund(Side, At) == INDEX_NONE && !G.SellTower(Side, At, T.TowerState.SaleToken).IsEmpty());
        TestTrue(TEXT("Tower life and armor replace troop stats, no recall or movement"),
            G.MaxHP(G.Army[0]) == T.MaxHP && G.Army[0].HP == T.HP && G.Armor(G.Army[0]) == G.HandConfig.GuardDefense &&
            !G.MoveRate(G.Army[0]) && !G.CanAimUnit(Side, ESpecialEffect::Recall, G.Army[0]));
        const uint32 Built = G.StateHash();
        ++G.Army[0].TowerBonus;
        TestNotEqual(TEXT("Guard participates in the frame digest"), Built, G.StateHash());
        --G.Army[0].TowerBonus;
        const auto Form = Side ? EUnitForm::Base : EUnitForm::Advanced;
        const auto& Body = G.Cards[Unit].Spec(Form);
        const int32 Reach = int32(Body.AttackRange(FMath::Min(Level, 4))) + Rule.Params[0];
        TestFixedEqual(*this, TEXT("Range uses the current form of the ranged assassin"), G.AttackRange(G.Army[0]), Reach);
        auto Target = [&](int32 Distance)
        {
            for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
            {
                if (G.Tiles[Cell].Site != ESite::Empty || G.Distance(At, Cell) != Distance) continue;
                if (!G.GMSpawn(1 - Side, Cell, Warrior, false).IsEmpty()) return false;
                G.Army.Last().CastingUntil = 500;
                return true;
            }
            return false;
        };
        if (!Target(Reach + 1)) return false;
        G.Step();
        TestTrue(TEXT("Out of range waits without moving"), G.Impacts.IsEmpty() && G.Army[0].Next == INDEX_NONE);
        if (!Target(Reach)) return false;
        for (int32 N = 0; N < 5 && G.Impacts.IsEmpty(); ++N) G.Step();
        if (!TestTrue(TEXT("One soldier strike at the extended boundary, no independent tower fire"),
            G.TowerCues.IsEmpty() && G.Impacts.Num() == 1 && G.Impacts[0].Source == Serial &&
            G.Impacts[0].Target == G.Army[2].Serial && G.Army[0].Next < 0 && G.Army[0].Cell == At &&
            FixedNear(G.Army[0].Cooldown, Body.Interval) && G.Reports[Side][Unit].Damage > 0)) return false;
        const auto& Hit = G.Impacts.Last();
        if (!Side) TestTrue(TEXT("Sniper pierce and soldier damage survive garrisoning"),
            Hit.PierceShot && FixedNear(Hit.Amount, G.EffectiveAttack(G.Army[0], false, &G.Army[2]) *
                (Hit.Critical ? 1.5f : 1.f)));
        const int32 Other = T.Adjacent[0];
        if (!G.GMBuild(1 - Side, Other, ESite::Tower, G.TowerRoot(1)).IsEmpty()) return false;
        G.Step();
        const float Damage = G.Towers[G.Tiles[Other].Tower]->GetNumberField(TEXT("atk")) - G.HandConfig.GuardDefense;
        TestTrue(TEXT("Only the tower is targeted, its armor is applied exactly once"),
            FixedNear(T.MaxHP - T.HP, Damage) && T.HP == G.Army[0].HP && G.Reports[Side][Unit].Taken == 0);
        G.Tiles[Other].Cooldown = 0;
        T.HP = 1;
        G.Step();
        if (!TestTrue(TEXT("Enemy tower destroys the platform and releases just one defender"),
            T.Site == ESite::Empty && !T.Garrisoned() && T.Ruin && T.Side == Side && T.Count[Side] == 1 &&
            G.Army.Num() == 3 && !G.Kills[1 - Side] && G.RecentLosses[Side].IsEmpty())) return false;
        const auto& U = G.Army[0];
        TestTrue(TEXT("Same identity, form and stars, full life, no range or movement override"),
            !U.OnTower() && U.Serial == Serial && U.Card == Unit && U.Side == Side && U.Cell == At && U.Form == Form &&
            U.HandStars == FMath::Min(4, Level) && U.HP == G.MaxHP(U) && G.AttackRange(U) == Reach - Rule.Params[0]);
        G.Tiles[Other].Cooldown = 1000;
        for (int32 N = 0; N < 44 && G.Impacts.Num() <= 3 && G.Army[0].Next < 0; ++N) G.Step();
        TestTrue(TEXT("The soldier resumes combat"), G.Army.Num() == 3 && G.Army[0].Serial == Serial &&
            (G.Army[0].Next >= 0 || G.Army[0].Cooldown > 0));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerEquipmentTest, "ZGame.Landscape.Hand.ArrowTower.Equipment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerEquipmentTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    using E = Equipment::EEffect;
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::ArrowTower; });
    const int32 Ghost = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2003; });
    if (Kit < 0 || Ghost < 0) return false;
    const int32 Map = G.MapFor(false);
    for (int32 Side : {0, 1})
    {
        G.Loadouts[Side] = {{int32(Side ? E::Heal : E::Haste), int32(E::Blade), int32(E::Ring), int32(E::Crown)}};
        G.Start(Map, 312, true);
        G.Auto = G.RedAuto = false;
        G.Tick = 0;
        G.Gold[Side] = 500;
        const int32 At = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (int32 Cell : {At, At + 1, At - 1})
        {
            G.Tiles[Cell].Side = Side;
            G.Tiles[Cell].Terrain = 0;
        }
        auto& Hand = G.Hands[Side];
        Hand = {};
        Hand.Slots[0] = {1, Ghost, 0, 0, true, Kit};
        Hand.Slots[1] = {2, Ghost, 0};
        Hand.NextToken = 3;
        if (!G.PlayCard(Side, 1, At).IsEmpty() || !G.PlayCard(Side, 2, At + 1).IsEmpty() ||
            !G.GMBuild(Side, At - 1, ESite::Tower, G.TowerRoot(5)).IsEmpty()) return false;
        const int32 Vampire = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2005; });
        if (Vampire < 0 || !G.GMSpawn(Side, At + 1, Vampire, false).IsEmpty()) return false;
        G.Army.Last().HandStars = 3;
        G.Army.Last().CastingUntil = 500;
        auto& Guard = G.Army[0];
        auto& Ground = G.Army[1];
        auto& Platform = G.Tiles[At];
        auto& Bone = G.Tiles[At - 1];
        const auto& Body = G.Cards[Ghost].Spec(Guard.Form);
        const FFixed Attack = Body.AttackPower(0) * (1 + (G.Passive(Side, E::Blade) + G.Passive(Side, E::Ring)) / 100.f);
        TestFixedEqual(*this, TEXT("The guard receives both troop and undead attack affixes exactly once"), G.EffectiveAttack(Guard), Attack);
        TestFixedEqual(*this, TEXT("The same ghost has the same attack on foot"), G.EffectiveAttack(Ground), Attack);
        TestTrue(TEXT("Only the ghost on foot can gain lifesteal"),
            G.Auras(Ground).Blood > 0 && G.Auras(Guard).Blood == 0);
        TestTrue(TEXT("The crown only boosts troop health. Tower defenses and immobility stay intact"),
            G.MaxHP(Ground) > Body.MaxHP(0) && G.MaxHP(Guard) == G.HandConfig.GuardHP &&
            G.Armor(Guard) == G.HandConfig.GuardDefense && !G.MoveRate(Guard) &&
            Bone.MaxHP == G.Towers[Bone.Tower]->GetNumberField(TEXT("hp")));
        if (Side == 0)
        {
            TestTrue(TEXT("Horn speeds up the guard's attack but cannot move the guard"), G.Cast(0, Side).IsEmpty() &&
                G.AttackRate(Guard) > 1.f && G.AttackRate(Guard) == G.AttackRate(Ground) && !G.MoveRate(Guard));
            Platform.HP = 0;
            G.Step();
            TestTrue(TEXT("Dismount restores troop health and keeps the active attack bonuses"),
                !Guard.OnTower() && G.EffectiveAttack(Guard) == G.EffectiveAttack(Ground) &&
                Guard.HP == G.MaxHP(Ground) && G.AttackRate(Guard) == G.AttackRate(Ground));
        }
        else
        {
            Guard.HP = Platform.HP = Bone.HP = Ground.HP = G.Tiles[G.Castle[Side]].HP = 1;
            TestTrue(TEXT("Codex heals troops and castle but neither tower nor its guard"),
                G.Cast(0, Side).IsEmpty() && Ground.HP > 1 && G.Tiles[G.Castle[Side]].HP > 1 &&
                Guard.HP == 1 && Platform.HP == 1 && Bone.HP == 1);
            Ground.HP = 1;
            G.Tick = BattleTime::Hz - 1;
            G.HandZones.Add({ESpecialEffect::Totem, Side, At, 0, BattleTime::Hz, 10});
            G.Step();
            TestTrue(TEXT("Area healing cannot repair the platform through its occupant"),
                Ground.HP > 1 && Guard.HP == 1 && Platform.HP == 1);
            const int32 Rally = G.HandConfig.Specials.IndexOfByPredicate(
                [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::LastStand; });
            if (Rally < 0) return false;
            G.SpecialPool = {Kit, Rally};
            Hand.Slots[0] = {3, INDEX_NONE, 0, 0, false, Rally};
            Hand.NextToken = 4;
            if (!TestTrue(TEXT("Cast Last Stand on the injured guard and ground unit"), G.UseSpecial(Side, 3).IsEmpty()))
                return false;
            TestTrue(TEXT("A mixed buff gives the guard attack speed but no defensive effect"),
                G.AttackRate(Guard) > 1.f && G.AttackRate(Guard) == G.AttackRate(Ground) &&
                !Guard.Shielded(G.Tick) && Ground.Shielded(G.Tick));
        }
    }
    G.Start(Map, 312, false);
    G.Tick = 0;
    const int32 Cell = G.Tiles[G.Castle[0]].Adjacent[0];
    G.Tiles[Cell].Terrain = 0;
    if (!G.GMBuild(0, Cell, ESite::Tower, G.TowerRoot(1)).IsEmpty()) return false;
    G.Tiles[Cell].HP = 1;
    return TestTrue(TEXT("The build-mode commander still heals towers"), G.Cast(1).IsEmpty() && G.Tiles[Cell].HP > 1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGuardSpellTest, "ZGame.Landscape.Hand.ArrowTower.Spell",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGuardSpellTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 312, true);
    G.Auto = G.RedAuto = false;
    G.Tick = 0;
    G.HandConfig.MirrorChance = 0;
    G.HandConfig.GuardHP = 237;
    G.HandConfig.GuardDefense = 12;
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::ArrowTower; });
    const int32 Ghost = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2003; });
    const int32 Zombie = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    const int32 Mage = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1007; });
    if (Kit < 0 || Ghost < 0 || Zombie < 0 || Mage < 0) return false;
    const int32 At = G.Rows / 2 * G.Cols + G.Cols / 2;
    G.Tiles[At].Side = 0;
    G.Tiles[At - 1].Terrain = G.Tiles[At].Terrain = G.Tiles[At + 2].Terrain = 0;
    auto& Hand = G.Hands[0];
    Hand = {};
    Hand.Slots[0] = {1, Ghost, 3};
    Hand.Slots[1] = {2, INDEX_NONE, 0, 0, false, Kit};
    Hand.NextToken = 3;
    if (!G.MergeCards(0, 2, 1).IsEmpty() || !G.PlayCard(0, 3, At).IsEmpty() ||
        !G.GMSpawn(1, At + 2, Zombie, false).IsEmpty() || !G.GMSpawn(0, At - 1, Mage, true).IsEmpty()) return false;
    G.Army[1].CastingUntil = G.Army[2].CastingUntil = 500;
    G.Army[2].HandStars = 4;
    G.Step();
    const auto& U = G.Army[0];
    const int32 Ready = U.SealReady;
    TestTrue(TEXT("An adjacent mage's aura shortens the garrisoned ghost's seal cooldown"),
        G.ArcaneAura(U) > 0 && Ready < 1 + G.Cards[Ghost].Ghost.Cooldown);
    TestTrue(TEXT("Stationed ghost uses troop AI to seal from the extended range with tower defensive stats"),
        U.OnTower() && U.Cell == At && U.Next < 0 && U.HP == 237 && G.Armor(U) == 12 &&
        G.Army[1].Sealed(G.Tick) && Ready == 1 + G.SkillCooldown(U, G.Cards[Ghost].Ghost.Cooldown) &&
        G.TowerCues.IsEmpty());
    const int32 Decisions = U.AI.Decisions;
    G.Tiles[At].HP = 0;
    G.Step();
    return TestTrue(TEXT("Losing the tower keeps the ghost's skill cooldown and the target's seal"),
        !U.OnTower() && U.AI.Decisions == Decisions && U.HP == G.MaxHP(U) && U.SealReady == Ready &&
        G.Army[1].Sealed(G.Tick));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArrowReplayTest, "ZGame.Landscape.Hand.ArrowTower.Replay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArrowReplayTest::RunTest(const FString&)
{
    FBattle Live, View;
    for (auto* Game : {&Live, &View})
    {
        if (!Game->Load(false)) return false;
        auto& Rules = Game->HandConfig;
        Rules.Specials.RemoveAll([](const FSpecialCard& C) { return C.Effect != ESpecialEffect::ArrowTower; });
        if (Rules.Specials.Num() != 1) return false;
        Rules.SpecialCount = 1;
        Rules.SpecialInterval = 10 * BattleTime::Hz;
        Rules.GuardHP = 10;
        Rules.TowerBuildTicks = 0; // This fixture pairs the guard with an immediately firing opponent.
    }
    int32 Seed = 0;
    const auto& H = Live.Hands[0];
    int32 Troop = INDEX_NONE;
    while (Troop < 0 && ++Seed < 100)
    {
        Live.Start(Live.MapFor(false), Seed, true);
        for (const auto& C : H.Slots)
            if (Live.CanTargetTroop(Live.HandConfig.Specials[0], C)) { Troop = C.Token; break; }
    }
    if (Troop < 0) return false;
    Live.Auto = Live.RedAuto = false;
    FMatchSession Record, Replay;
    Record.Begin(Live, Seed);
    while (Live.Tick < 10 * BattleTime::Hz)
        if (!Record.Step(Live)) return false;
    const int32 Kit = H.Slots[Live.HandConfig.TroopCapacity].Token;
    const int32 At = Live.Cols / 2 - 1;
    if (!Record.Submit(Live, 0, {EMatchOp::MergeCards, Kit, Troop}) || !Record.Step(Live) ||
        !Record.Submit(Live, 0, {EMatchOp::PlayCard, H.NextToken - 1, At}) || !Record.Step(Live)) return false;
    if (!TestTrue(TEXT("Recorded fusion starts with a stationed soldier"), Live.Tiles[At].Garrisoned())) return false;
    if (!Record.Submit(Live, 1, {EMatchOp::PlayCard, HandRules::TowerToken(1), At + 1}) || !Record.Step(Live)) return false;
    TestTrue(TEXT("Destruction and dismount share the recorded frame"),
        !Live.Tiles[At].Garrisoned() && Live.Army.Num() == 1 && !Live.Army[0].OnTower());
    while (Live.Winner == -2 && Live.Tick < BattleTime::Limit)
        if (!Record.Step(Live)) return false;
    if (!Replay.Replay(View, MoveTemp(Record.Tape))) return false;
    while (View.Winner == -2 && Replay.Step(View)) {}
    return TestTrue(TEXT("Guard, tower damage and released soldier replay identically"),
        Replay.Error.IsEmpty() && View.StateHash() == Live.StateHash());
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArrowEligibilityTest, "ZGame.Landscape.Hand.ArrowTower.Eligibility",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArrowEligibilityTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    G.Start(G.MapFor(false), 173, true);
    G.Tick = 0;
    G.Auto = G.RedAuto = false;
    const int32 Kit = G.HandConfig.Specials.IndexOfByPredicate(
        [](const FSpecialCard& C) { return C.Effect == ESpecialEffect::ArrowTower; });
    const auto Card = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    if (Kit < 0 || Card(1003) < 0) return false;
    auto& H = G.Hands[0];
    H = {};
    H.Slots[0] = {1, INDEX_NONE, 0, 0, false, Kit};
    H.NextToken = 3;
    const int32 At = G.Tiles[G.Castle[0]].Adjacent[0];
    // Reject melee assassins as well as ranged non-assassins. Promotion must not bypass either requirement.
    for (int32 Id : {2010, 1005, 1007, 1004, 2006, 2004})
    {
        const int32 Index = Card(Id);
        if (Index < 0) return false;
        for (int32 Level : {0, 3, 4, HandRules::Breakthrough})
        {
            if (Id == 2004 && Level >= 4) continue; // Sonic attack turns this assassin into a ranged unit.
            H.Slots[1] = {2, Index, Level};
            const FHandCard Invalid{2, Index, Level, 0, true, Kit};
            const uint32 Before = G.StateHash();
            TestTrue(TEXT("Invalid merges in either direction and prebuilt grants consume nothing"),
                !G.MergeCards(0, 1, 2).IsEmpty() && !G.MergeCards(0, 2, 1).IsEmpty() &&
                !G.GMAddHandCard(Invalid).IsEmpty() && G.StateHash() == Before);
            H.Slots[1] = Invalid;
            TestTrue(TEXT("An invalid combined card cannot deploy"), !G.CanDrop(0, 2, At) &&
                !G.PlayCard(0, 2, At).IsEmpty() && H.Find(2) && G.Army.IsEmpty());
        }
    }
    H.Slots[1] = {2, Card(2010), HandRules::Breakthrough};
    H.Slots[2] = {3, Card(1007), HandRules::Breakthrough};
    H.Slots[3] = {4, Card(1003), 0};
    H.NextToken = 5;
    G.Auto = true;
    G.Step();
    return TestTrue(TEXT("Computer ignores ineligible higher-star cards and combines the archer"),
        H.Find(2) && H.Find(3) && H.Find(5) && G.IsArrowTower(*H.Find(5)) && H.Find(5)->Card == Card(1003));
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArrowImmunityTest, "ZGame.Landscape.Hand.ArrowTower.Immunity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArrowImmunityTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(true)) return false; // Buff display data is needed to verify the surviving positive effect.
    const auto Kit = [&](ESpecialEffect Effect) {
        return G.HandConfig.Specials.IndexOfByPredicate([=](const FSpecialCard& C) { return C.Effect == Effect; });
    };
    const int32 Tower = Kit(ESpecialEffect::ArrowTower), Freeze = Kit(ESpecialEffect::Freeze), Puppet = Kit(ESpecialEffect::Decoy);
    const int32 Archer = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
    const int32 Zombie = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (Tower < 0 || Freeze < 0 || Puppet < 0 || Archer < 0 || Zombie < 0) return false;
    G.HandConfig.MirrorChance = 0;
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 173, true);
        G.Auto = G.RedAuto = false;
        G.Tick = 0;
        G.SpecialPool = {Tower, Freeze, Puppet};
        const int32 At = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[At].Side = Side;
        for (int32 I : {At - 1, At, At + 1, At + 2}) G.Tiles[I].Terrain = 0;
        auto& Hand = G.Hands[Side];
        Hand = {};
        Hand.Slots[0] = {1, Archer, 0, 0, true, Tower};
        Hand.NextToken = 2;
        Hand.FortuneEnd = 100;
        auto& Enemy = G.Hands[1 - Side];
        Enemy = {};
        Enemy.Slots[0] = {1, INDEX_NONE, 0, 0, false, Freeze};
        Enemy.Slots[1] = {2, INDEX_NONE, 0, 0, false, Puppet};
        Enemy.Slots[2] = {3, INDEX_NONE, 0, 0, false, Freeze};
        Enemy.NextToken = 4;

        // Two allied archers in the same plague aura. Only the one on the ground should be affected.
        if (!G.PlayCard(Side, 1, At).IsEmpty() || !G.GMSpawn(1 - Side, At + 1, Zombie, true).IsEmpty() ||
            !G.GMSpawn(Side, At + 2, Archer, false).IsEmpty()) return false;
        G.Army[1].CastingUntil = 100;
        if (!G.UseSpecial(1 - Side, 1).IsEmpty() || !G.AimSpecial(1 - Side, 2, At - 1).IsEmpty()) return false;
        G.Step();
        const auto& Guard = G.Army[0];
        const auto& Ground = G.Army[2];
        TestTrue(TEXT("Control archer receives plague and freeze"),
            Ground.Infection.Active(G.Tick) && Ground.Frost.Frozen(G.Tick));
        TestTrue(TEXT("Neither status attaches to the guard or pauses its action"),
            Guard.OnTower() && !Guard.Infection.Active(G.Tick) && !Guard.Frost.Frozen(G.Tick) && !Guard.Frost.PausedTicks);
        const auto Icons = G.BuffIcons(Guard);
        TestTrue(TEXT("The positive Fortune buff remains visible"), Icons.Num() == 1 && Icons.Contains(G.Buffs.Find(121)));
        TestTrue(TEXT("Taunt cannot redirect a guard away from a real enemy"),
            Guard.AimCell == At + 1 && Guard.Cooldown > 0 && G.Army[1].HP < G.MaxHP(G.Army[1]));
        G.Tiles[At].HP = 0;
        G.Step();
        if (!TestTrue(TEXT("Release has no pending freeze or infection"),
            !Guard.OnTower() && !Guard.Frost.Frozen(G.Tick) && !Guard.Infection.Active(G.Tick))) return false;
        G.Step();
        TestTrue(TEXT("The same puppet and aura can affect the soldier after dismount"),
            Guard.AimCell == At - 1 && Guard.Infection.Active(G.Tick));
        TestTrue(TEXT("A new freeze can hit the released soldier"),
            G.UseSpecial(1 - Side, 3).IsEmpty() && Guard.Frost.Frozen(G.Tick));
    }
    return true;
}
#endif
