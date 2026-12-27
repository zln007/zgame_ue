#include "ZMarch.h"
#include "ZAIEditor.h"
#include "ZMatch.h"
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "Misc/FileHelper.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
using namespace ZGame;
int32 AICard(const FBattle& G, int32 Id)
{
    return G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
}
int32 AIDuel(FBattle& G, int32 Left, int32 Right, int32 Gap, EReplayRules Rules = EReplayRules::Current)
{
    G.Start(G.MapFor(false), 312, false, Rules);
    G.Tick = 1;
    G.Gold[1] = 0;
    const int32 Cell = G.Cols * (G.Rows / 2) + G.Cols / 2 - 1;
    for (auto& Tile : G.Tiles)
        Tile.Terrain = 0;
    G.GMSpawn(0, Cell, AICard(G, Left), false);
    G.GMSpawn(1, Cell + Gap, AICard(G, Right), false);
    return Cell;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAICommandsTest, "ZGame.Landscape.AI.Commands",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAICommandsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const FString Charge = TEXT("冲锋"), Rally = TEXT("集结");
    FAIEditor UI;
    FAIProgram P;
    P.Rules.Add({1, {2}, {1}, {}, {}, {{4}}});
    P.Rules.Add({2, {2}, {}, {{1,50}}, {}, {{4}}});
    P.Rules.Add({3, {2}, {}, {}, {FAIRef::NearestEnemyMine}, {{3}}});
    P.Rules.Add({4, {2}, {}, {}, {}, {{4}}});
    P.Rules.Add({5, {2}, {}, {}, {}, {{4}}});
    UI.Load(P, TEXT("指挥"));
    auto Edit = [&](EAIEdit Op, int32 Value) { UI.Edit(Op, Value, G.AI); };
    for (int32 I = 1; I < 5; ++I)
    {
        Edit(EAIEdit::Select, I);
        Edit(EAIEdit::Tab, int32(EAIBlock::Modifier));
        Edit(EAIEdit::Install, FAIRef::Command);
        TestTrue(TEXT("Choosing a command is non-destructive"), UI.Panel == EAIPanel::Commands &&
            !UI.Draft.Rules[I].Modifier.Id && UI.CommandOptions.Num() == (I == 1 ? 0 : 1));
        Edit(EAIEdit::BindCommand, UI.CommandOptions.AddUnique(I == 4 ? Rally : Charge));
    }
    Edit(EAIEdit::Install, 1);
    TestTrue(TEXT("Replacing a command clears the name"), UI.Draft.Rules[4].CommandName.IsEmpty());
    Edit(EAIEdit::Undo, 0);
    TestTrue(TEXT("Undo restores the binding"), UI.Draft.Rules[4].CommandName == Rally);
    Edit(EAIEdit::Clear, 0);
    TestTrue(TEXT("Removing a command returns the rule to the ordinary chain"),
        !UI.Draft.Rules[4].Modifier.Id && UI.Draft.Rules[4].CommandName.IsEmpty());
    Edit(EAIEdit::Undo, 0);
    auto Invalid = UI.Draft;
    Invalid.Rules[4].CommandName.Reset();
    TestFalse(TEXT("Reject an unnamed modifier"), G.AI.Validate(Invalid));
    TestFalse(TEXT("Reject whitespace"), FAIRule::ValidCommandName(TEXT("  ")));
    TestFalse(TEXT("Reject oversized labels"), FAIRule::ValidCommandName(TEXT("123456789")));
    UI.Library.Chips.Add({TEXT("unit-1001"), UI.Name, UI.Draft});
    UI.Library.Templates.Add({TEXT("template"), UI.Name, UI.Draft});
    UI.Library.Equipped.Add(1001, TEXT("unit-1001"));
    FAILibrary Saved;
    if (!TestTrue(TEXT("Save and reload AI commands"), Saved.Decode(G.AI, UI.Library.Encode(G.AI)))) return false;
    Saved.Apply(G);
    TestTrue(TEXT("Template and deployed plan retain names"),
        Saved.Templates[0].Program.Rules[1].CommandName == Charge && G.Programs[0][1001].Rules.Last().CommandName == Rally);
    const int32 Guard = AICard(G, 1001);
    if (!G.Deck[0].Contains(Guard)) G.Deck[0][0] = Guard;
    const int32 Other = G.Cards[G.Deck[0].Last() == Guard ? G.Deck[0][0] : G.Deck[0].Last()].Id;
    G.Programs[0].Add(Other, UI.Draft);
    AIDuel(G, 1001, 1003, 1);
    if (G.Army.Num() != 2 || !TestTrue(TEXT("One switch per name across troops"),
        G.Commands[0] == TArray<FString>{Charge, Rally} && G.Commands[1].IsEmpty())) return false;
    auto& Unit = G.Army[0];
    auto Decide = [&]() { FUnitBrain(G, Unit).Decide(); return Unit.AI.LastRule; };
    TestTrue(TEXT("Off by default, ordinary lock active"), Decide() == 1 && Unit.AI.Locked == 0);
    Unit.AI.NextDecision = G.Tick + 1;
    TestTrue(TEXT("Toggle invalidates cached plan"), G.ToggleCommand(0, 0) && Unit.AI.NextDecision == INDEX_NONE);
    TestTrue(TEXT("Skip failed health and missing mine, interrupt lock, do not lock command"),
        Decide() == 4 && Unit.AI.Locked == INDEX_NONE);
    Unit.HP = 1;
    TestEqual(TEXT("First matching rule wins next decision"), Decide(), 2);
    G.ToggleCommand(0, 1);
    TestEqual(TEXT("Two switches on preserve chain order"), Decide(), 2);
    G.ToggleCommand(0, 0);
    TestEqual(TEXT("Turning off one switch leaves the other on"), Decide(), 5);
    G.ToggleCommand(0, 1);
    G.ToggleCommand(0, 0);
    Unit.HP = G.MaxHP(Unit);
    G.Programs[0][1001].Rules[3].Conditions.Add({1, 10});
    TestEqual(TEXT("All active rules miss, resume ordinary chain"), Decide(), 1);
    TestTrue(TEXT("Failed command preserves lock"), Decide() == 1 && Unit.AI.Locked == 0);
    TestFalse(TEXT("No opponent switch"), G.ToggleCommand(1, 0));
    for (bool Hand : {false, true})
    {
        G.Start(G.MapFor(false), 312, Hand);
        G.RedAuto = false;
        TestTrue(TEXT("Restart resets all toggles"), G.ActiveCommands[0].IsEmpty());
        FMatchSession Match;
        Match.Begin(G, 312);
        TestFalse(TEXT("Ignore an unknown command"), Match.Submit(G, 0, {EMatchOp::ToggleCommand, 2}));
        if (!Match.Submit(G, 0, {EMatchOp::ToggleCommand, 1}) || !Match.Step(G)) return false;
        if (!Match.Submit(G, 0, {EMatchOp::ToggleCommand, 1}) || !Match.Step(G)) return false;
        // Playback requires its final frame to be a real match result.
        while (G.Winner == -2 && G.Tick < BattleTime::Limit)
            if (!Match.Step(G)) return false;
        const auto Path = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("Commands-"), TEXT(".zrp"));
        FMatchTape Tape;
        const bool Read = Match.Tape.Save(Path) && Tape.Load(Path, G);
        IFileManager::Get().Delete(*Path);
        if (!TestTrue(TEXT("Read command recording"), Read)) return false;
        FMatchSession Player;
        if (!TestTrue(TEXT("Restore commands from tape"), Player.Replay(G, MoveTemp(Tape)))) return false;
        TestTrue(TEXT("Replay starts off and reproduces switch and digest"),
            G.ActiveCommands[0].IsEmpty() && Player.Step(G) && G.ActiveCommands[0].Contains(Rally));
        TestTrue(TEXT("Replay reproduces deactivation"), Player.Step(G) && G.ActiveCommands[0].IsEmpty());
        while (G.Winner == -2 && G.Tick < BattleTime::Limit)
            if (!Player.Step(G)) return false;
        TestTrue(TEXT("All replay frames match"), Player.Error.IsEmpty() && G.Winner == Match.Tape.Winner);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIRallyTest, "ZGame.Landscape.AI.RallyCharge",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIRallyTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto& Preset = G.AI.Templates.FindChecked(1011);
    const FString Charge = TEXT("冲锋");
    if (!TestTrue(TEXT("Rally is ordinary, both charge orders share one switch"), Preset.Rules.Num() == 4 &&
        !Preset.Rules[0].Modifier.Id && !Preset.Rules[1].Modifier.Id &&
        Preset.Rules[2].CommandName == Charge && Preset.Rules[3].CommandName == Charge)) return false;
    FAILibrary Lib, Saved;
    Lib.Chips.Add({TEXT("unit-1001"), TEXT("集结·冲锋"), Preset});
    Lib.Equipped.Add(1001, TEXT("unit-1001"));
    if (!Saved.Decode(G.AI, Lib.Encode(G.AI))) return false;
    Saved.Apply(G);
    const int32 Infantry = AICard(G, 1001);
    if (!G.Deck[0].Contains(Infantry)) G.Deck[0][0] = Infantry;
    G.Programs[1].Add(1003).Rules.Add({1, {2}, {}, {}, {}, {{2,0}}});
    const int32 Post = AIDuel(G, 1001, 1003, 2);
    G.RedAuto = false;
    if (G.Army.Num() != 2 || G.Commands[0] != TArray<FString>{Charge}) return false;
    G.GMSpawn(1, Post + 3, AICard(G, 1003), false);
    if (G.Army.Num() != 3) return false;
    auto Decide = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
    const int32 Intruder = G.Army[1].Serial, Outside = G.Army[2].Serial;
    G.Army[1].HP = 1;
    TestTrue(TEXT("Two cells inclusive"), Decide().Target.Id == Intruder && G.Army[0].AI.RallyCell == Post);
    // Full battle ticks include attack recovery, cleanup, and occupancy updates on the return trip.
    for (int32 I = 0; I < BattleTime::Hz * 12 && G.Soldier(Intruder); ++I) G.Step();
    TestTrue(TEXT("Pursue and defeat the intruder"), !G.Soldier(Intruder) && G.Army[0].Cell != Post);
    TestTrue(TEXT("Do not chain onto a third-cell enemy"), Decide().Target.Cell == Post);
    for (int32 I = 0; I < BattleTime::Hz * 12 && G.Army[0].Cell != Post; ++I) G.Step();
    TestTrue(TEXT("Return and stay without a rally switch"), G.Army[0].Cell == Post && G.Army[0].Next < 0 &&
        Decide().Kind == EAIIntent::Hold && G.ActiveCommands[0].IsEmpty());
    TestTrue(TEXT("March to the enemy castle"), G.ToggleCommand(0, 0) && Decide().Target.Cell == G.Castle[1]);
    for (int32 I = 0; I < BattleTime::Hz * 12 && G.Army[0].Cell == Post; ++I) G.Step();
    TestTrue(TEXT("Engage the nearest passing soldier"), G.Army[0].Cell != Post && Decide().Target.Id == Outside);
    TestTrue(TEXT("Turning off charge replaces the cached march"), G.ToggleCommand(0, 0));
    G.Step();
    TestTrue(TEXT("Return to the original post"), G.Army[0].AI.Plan.Kind == EAIIntent::Move &&
        G.Army[0].AI.Plan.Target.Cell == Post);
    for (int32 I = 0; I < BattleTime::Hz * 12 && G.Army[0].Cell != Post; ++I) G.Step();
    TestTrue(TEXT("Stop charging and regroup"), G.Army[0].Cell == Post && Decide().Kind == EAIIntent::Hold);
    if (!G.GMSpawn(1, Post, AICard(G, 1003), false).IsEmpty()) return false;
    const int32 SameCell = G.Army.Last().Serial;
    TestTrue(TEXT("Rally defends its own cell"), Decide().Target.Id == SameCell);
    TestTrue(TEXT("Charge also prioritizes the closest enemy"), G.ToggleCommand(0, 0) &&
        Decide().Target.Id == SameCell && G.Army[0].AI.Current == 2);

    // An already enabled command must not change the rally point of newly deployed troops.
    AIDuel(G, 1001, 2001, 4);
    if (G.Army.Num() != 2 || !G.ToggleCommand(0, 0)) return false;
    auto& New = G.Army[0];
    TestTrue(TEXT("Charge from spawn"), FUnitBrain(G, New).Decide().Target.Cell == G.Castle[1] && New.AI.RallyCell == New.Cell);
    G.ToggleCommand(0, 0);
    auto& Rules = G.Programs[0][1001].Rules;
    Rules[2].Trigger = {5,1};
    Rules[3].CommandName = TEXT("前进");
    G.ActiveCommands[0].Add(TEXT("前进"));
    G.Tick += BattleTime::Hz;
    FUnitBrain(G, New).Decide();
    TestTrue(TEXT("A closed command never consumes a delayed trigger while another command runs"),
        New.AI.Fired == 0 && New.AI.Current == 3);
    G.ToggleCommand(0, 0);
    FUnitBrain(G, New).Decide();
    TestTrue(TEXT("Enable evaluates trigger, missing target falls through"), New.AI.Fired == (1u << 2) && New.AI.Current == 3);

    FAIProgram Edited = Preset;
    TestTrue(TEXT("Deleting a command can retain normal rules"), Edited.RemoveCommand(Charge, false) &&
        Edited.Rules.Num() == 4 && !Edited.Rules[2].Modifier.Id && Edited.Rules[3].CommandName.IsEmpty() && G.AI.Validate(Edited));
    Edited = Preset;
    TestTrue(TEXT("Delete both charge orders, retain rally"), Edited.RemoveCommand(Charge, true) &&
        Edited.Rules.Num() == 2 && G.AI.Validate(Edited) && Preset.Rules.Num() == 4);
    Edited.Rules = {Preset.Rules.Last()};
    TestTrue(TEXT("Deleting the last order leaves a valid standby"), Edited.RemoveCommand(Charge, true) &&
        Edited.Rules.Num() == 1 && Edited.Rules[0].Actions[0] == FAIRef{2,0} && G.AI.Validate(Edited));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIChargeInterceptTest, "ZGame.Landscape.AI.ChargeIntercept",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIChargeInterceptTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto& Preset = G.AI.Templates.FindChecked(1011);
    for (int32 Id : {1001, 1006})
    {
        const int32 Card = AICard(G, Id);
        G.Programs[0].Add(Id, Preset);
        if (!G.Deck[0].Contains(Card)) G.Deck[0][0] = Card;
        G.Programs[1].Add(1003).Rules.Add({1, {2}, {}, {}, {}, {{2,0}}});
        for (int32 Mode : {0, 1, 2, 3, 4})
        {
            G.Start(G.MapFor(false), 312, true);
            G.RedAuto = false;
            G.Tick = 1;
            for (auto& T : G.Tiles) T.Terrain = 0;
            // Keep the soldier that appears behind the column clear of the friendly castle's fire.
            const int32 From = G.Castle[1] - (Mode == 4 ? 8 : 10);
            if (!G.GMSpawn(0, From, Card, false).IsEmpty() || !G.ToggleCommand(0, 0)) return false;
            G.Step();
            if (!TestTrue(TEXT("Start toward the castle"), G.Army[0].AI.Current == 3 && G.Army[0].Next == From + 1))
                return false;
            int32 Enemy = From + 4;
            if (Mode == 1) Enemy += G.Cols * 2;
            if (Mode == 4)
            {
                // A new enemy appears while the previous castle order is already in motion.
                G.Step();
                G.Army[0].Progress = FFixed::Percent(50);
                Enemy = From - 2;
            }
            if (Mode == 2 || Mode == 3)
            {
                // Cross the cell center on a decision frame. A new soldier can enter before the next frame.
                G.Step();
                G.Army[0].Progress = FFixed::Percent(99);
                G.Step();
                if (!TestTrue(TEXT("Finish the first leg before contact"), G.Army[0].Cell == From + 1 && G.Army[0].Next < 0))
                    return false;
                Enemy = Mode == 2 ? From - 1 : From + 1 + 2 * G.Cols - 1;
                TestEqual(TEXT("Enemy appears at the edge of the interception radius"), G.Distance(G.Army[0].Cell, Enemy), 2);
            }
            if (!G.GMSpawn(1, Enemy, AICard(G, 1003), false).IsEmpty()) return false;
            const int32 Serial = G.Army[1].Serial;
            const int32 Source = G.Army[0].Serial;
            const auto Hit = [&]()
            {
                return G.Impacts.ContainsByPredicate([&](const FImpact& Impact)
                {
                    return Impact.Source == Source && Impact.Target == Serial && Impact.Amount > 0;
                });
            };
            const auto Label = FString::Printf(TEXT("unit %d approach %d"), Id, Mode);
            if (Mode >= 2)
            {
                G.Step();
                const auto& Attacker = G.Army[0];
                TestTrue(*FString::Printf(TEXT("Recheck before passing the target (%s)"), *Label),
                    Attacker.AI.Current == 2 && Attacker.AI.Selected.Id == Serial);
                if (Mode == 4)
                {
                    TestTrue(TEXT("Turn back without snapping or releasing the leg early"),
                        Attacker.Cell == From && Attacker.Next == From + 1 && Attacker.Progress > 0 &&
                        Attacker.Progress < FFixed::Percent(50) && G.Tiles[From+1].Count[0] == 1);
                    for (int32 I = 0; I < BattleTime::Hz * 3 && G.Army[0].Next >= 0; ++I) G.Step();
                    TestTrue(TEXT("Release only the abandoned reservation"), G.Army[0].Cell == From &&
                        G.Tiles[From].Count[0] == 1 && G.Tiles[From+1].Count[0] == 0);
                }
            }
            for (int32 I = 0; I < 12 * BattleTime::Hz && G.Soldier(Serial) && !Hit(); ++I)
                G.Step();
            const auto* U = G.Soldier(Source);
            TestTrue(*FString::Printf(TEXT("Charge hits the passing enemy (%s)"), *Label),
                U && U->AI.Current == 2 && U->AimCell == Enemy && U->AttackAge == 0 && Hit());
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAITowerTest, "ZGame.Landscape.AI.TowerTargets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAITowerTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto& Book = G.AI;
    TestTrue(TEXT("Only complete attackable selectors"), Book.ValidTowerTarget({6,50}) &&
        !Book.ValidTowerTarget({6}) && !Book.ValidTowerTarget({6,42}) && !Book.ValidTowerTarget({9,1}) &&
        !Book.ValidTowerTarget({FAIRef::NearestEnemyMine}) && !Book.ValidTowerTarget({FAIRef::EnemyCastle}) &&
        !Book.ValidTowerTarget({16}) && !Book.ValidTowerTarget({19}) && !Book.ValidTowerTarget({99}));
    FAILibrary Lib, Restored;
    TestTrue(TEXT("Legacy library has no override"), Restored.Decode(Book, Lib.Encode(Book)) && Restored.TowerTargets.IsEmpty());
    for (const auto& Form : G.Towers)
        TestEqual(TEXT("All tower forms target the nearest invader by default"),
                  Form->GetIntegerField(TEXT("seek")), FAIRef::NearestInvader);
    Lib.TowerTargets.Add(1, FAIRef{6,50});
    Lib.TowerTargets.Add(2, FAIRef{18});
    Lib.TowerTargets.Add(3, FAIRef{10});
    if (!Restored.Decode(Book, Lib.Encode(Book))) return false;
    Restored.Apply(G);
    TestTrue(TEXT("Round trip ignores missing parameters, does not equip a soldier or opponent"),
        G.TowerTargets[0].Num() == 2 && G.TowerTargets[0].FindRef(1) == FAIRef{6,50} &&
        G.TowerTargets[0].FindRef(2) == FAIRef{18} && G.Programs[0].IsEmpty() && G.TowerTargets[1].IsEmpty());

    const int32 Guard = AICard(G, 1001), Archer = AICard(G, 1003);
    auto Start = [&](bool Hand, int32 TowerKind, int32 Second) -> int32
    {
        G.Start(G.MapFor(false), 31, Hand);
        G.RedAuto = false;
        G.Tick = 0;
        G.Gold[0] = 2000;
        const int32 Cell = G.Cols / 2 - 1;
        if (!G.GMBuild(0, Cell, ESite::Tower, G.TowerRoot(TowerKind)).IsEmpty() ||
            !G.GMSpawn(1, Cell + 1, Guard, false).IsEmpty() ||
            !G.GMSpawn(1, Cell + 3, Second, false).IsEmpty()) return INDEX_NONE;
        for (auto& U : G.Army) U.Frost.Until = 100;
        return Cell;
    };
    for (bool Hand : {false, true})
    {
        const int32 Cell = Start(Hand, 1, Archer);
        if (Cell < 0) return false;
        auto& Tower = G.Tiles[Cell];
        auto Fire = [&](FAIRef Ref, int32 Expected)
        {
            if (Ref.Id) G.TowerTargets[0].Add(1, Ref);
            else G.TowerTargets[0].Remove(1);
            G.Army[0].HP = G.MaxHP(G.Army[0]);
            G.Army[1].HP = G.MaxHP(G.Army[1]) * .4f;
            Tower.Cooldown = 0;
            G.Impacts.Reset();
            const int32 Serial = G.Army[Expected].Serial;
            G.Step();
            return G.Impacts.Num() == 1 && G.Impacts[0].From == Cell && G.Impacts[0].Target == Serial;
        };
        TestTrue(TEXT("Default and filtered targets"), Fire({}, 0) && Fire({3}, 1) && Fire({4}, 0) &&
            Fire({6,50}, 1) && Fire({6,25}, 0) && Fire({10,2}, 1) && Fire({8}, 1) && Fire({18}, 1));
        G.Army[1].ShieldUntil = G.Tick + 2;
        TestTrue(TEXT("Unavailable preferred target falls back to default"), Fire({10,2}, 0));
        G.Army[1].ShieldUntil = 0;
        G.Army[1].Cell = Cell + 5;
        TestTrue(TEXT("Never reaches outside range"), Fire({8}, 0));
        G.Army[1].Cell = Cell + 3;
        TestTrue(TEXT("Keep first acquires by default"), Fire({2}, 0));
        Swap(G.Army[0].Cell, G.Army[1].Cell);
        TestTrue(TEXT("Lock follows unit, not cell"), Fire({2}, 0));
        G.Army[0].ShieldUntil = G.Tick + 2;
        TestTrue(TEXT("Lock reacquires a legal target"), Fire({2}, 1));
        G.Army[0].ShieldUntil = 0;
        TestTrue(TEXT("Keep cell retains the cell when units change places"), Fire({13}, 1));
        Swap(G.Army[0].Cell, G.Army[1].Cell);
        TestTrue(TEXT("Replacement soldier in selected cell"), Fire({13}, 0));
        if (!G.Upgrade(0, Cell, 0).IsEmpty() || !G.Upgrade(0, Cell, 0).IsEmpty() ||
            !G.Upgrade(0, Cell, 2).IsEmpty()) return false;
        Swap(G.Army[0].Cell, G.Army[1].Cell);
        // Keep the archer alive through both potential crits. The default must ignore the guard's higher HP.
        const float Bolt = G.Towers[Tower.Tower]->GetNumberField(TEXT("atk"));
        G.Army[0].HP = 3 * Bolt;
        G.Army[1].HP = 2 * Bolt;
        const int32 Locked = G.Army[1].Serial;
        Tower.Cooldown = 0;
        G.Impacts.Reset();
        G.Step();
        TestTrue(TEXT("Upgrade retains occupied-cell preference over branch default"), G.Impacts.Num() == 1 &&
            G.Impacts[0].Target == Locked);
        if (G.Army.Num() != 2) return false;
        G.Army[1].HP = 2 * Bolt;
        G.TowerTargets[0].Remove(1);
        Tower.Cooldown = 0;
        G.Impacts.Reset();
        G.Step();
        TestTrue(TEXT("Restoring the 142 default chooses the near invader over the higher HP guard"),
            G.Impacts.Num() == 1 && G.Impacts[0].Target == Locked);
        if (G.Army.Num() != 2) return false;
        const int32 Other = Cell + 4;
        if (!G.GMBuild(1, Other, ESite::Tower, G.TowerRoot(1)).IsEmpty()) return false;
        G.Tiles[Other].Cooldown = 5;
        G.TowerTargets[0].Add(1, FAIRef{FAIRef::NearestEnemyTower});
        Tower.Cooldown = 0;
        G.Impacts.Reset();
        G.Step();
        TestTrue(TEXT("A farther enemy tower can be selected over troops"), G.Impacts.Num() == 1 &&
            G.Impacts[0].To == Other && G.Tiles[Other].HP < G.Tiles[Other].MaxHP);
        TestTrue(TEXT("Troop-only target ignores a tower with more HP"), Fire({FAIRef::NearestEnemyUnit}, 1));
    }
    const int32 Border = Start(true, 1, AICard(G, 2001));
    if (Border < 0) return false;
    G.TowerTargets[0].Add(1, FAIRef{11, G.Cards[G.Army[1].Card].RaceId});
    const int32 Skeleton = G.Army[1].Serial;
    G.Step();
    TestTrue(TEXT("Race selector uses the same faction IDs as soldier AI"),
        G.Impacts.Num() == 1 && G.Impacts[0].Target == Skeleton);
    const int32 Cell = Start(true, 2, AICard(G, 1008));
    if (Cell < 0) return false;
    G.Army[1].Cell = Cell + 2;
    const FFixed AirHP = G.Army[1].HP;
    G.Step();
    TestTrue(TEXT("Ground-only cannon ignores flyers in selection and splash"), G.Impacts.Num() == 1 &&
        G.Impacts[0].Target == G.Army[0].Serial && G.Army[1].HP == AirHP);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIRaiseShieldTest, "ZGame.Landscape.AI.RaiseShield",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIRaiseShieldTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Infantry = AICard(G, 1001);
    if (Infantry < 0) return false;
    const auto& Card = G.Cards[Infantry];
    TestTrue(TEXT("Both forms expose the active trait, including a zero-star hand"),
        Card.Traits[0].Name == TEXT("举盾") && Card.CastMode(5, 0) == ECastMode::AI &&
        Card.AdvancedSpec.CastMode(5, 4) == ECastMode::AI && Card.CastMode(4, 4) == ECastMode::Unavailable);
    for (bool Advanced : {false, true})
    {
        G.Start(G.MapFor(false), 312, !Advanced);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = G.Tiles[Cell + 1].Terrain = 0;
        auto& Plan = G.Programs[0].Add(1001);
        const int32 Slot = Advanced ? 0 : 5;
        Plan.Rules.Add({1, {2}, {}, {{21, Slot}}, {}, {{1, Slot}}});
        Plan.Rules.Add({2, {2}, {}, {{13}}, {}, {{4}}});
        Plan.Rules.Add({3, {2}, {}, {}, {}, {{4}}});
        if (!G.AI.Validate(Plan) || !G.GMSpawn(0, Cell, Infantry, Advanced).IsEmpty()) return false;
        auto& U = G.Army[0];
        if (!Advanced) U.HandStars = 0;
        const auto& Spec = Card.Spec(U.Form);
        const FFixed Normal = G.MoveRate(U);
        U.SealUntil = 3;
        G.Step();
        TestTrue(TEXT("Seal blocks release without spending the cooldown"), !U.GuardReady && U.AI.LastRule == 3);
        G.Step();
        U.Next = Cell + 1;
        G.Step();
        const int32 Start = G.Tick;
        TestTrue(TEXT("Explicit and any-skill casts raise the shield while moving"),
            U.AI.Last == EAIIntent::Cast && U.SkillSlot == 5 && U.Guarding(Start) &&
            U.GuardUntil == Start + 5 * BattleTime::Hz && U.GuardReady == Start + 10 * BattleTime::Hz &&
            G.BuffIcons(U).Contains(G.Buffs.Find(109)) && U.Next == Cell + 1 && U.Progress > 0);
        TestFixedEqual(*this, TEXT("Movement cost"), G.MoveRate(U), .6f * Normal, .0001f);
        const int32 Clock = U.MotionMs(Start) + 1200;
        const auto Pose = Spec.Sample(U, true, .8f, Clock, 10000);
        TestTrue(TEXT("Raised walk loops and yields to stationary and attack poses"),
            Pose.Track >= 3 && Pose.Index >= 0 && Spec.Action(Pose.Track) == TEXT("skill/skill1") &&
            Spec.ActionTrack(U, false, Clock, 10000) == 0 && Spec.ActionTrack(U, false, Clock, 0) == 2);
        const uint32 Hash = G.StateHash();
        ++U.GuardReady;
        TestNotEqual(TEXT("Replays check per-soldier cooldowns"), G.StateHash(), Hash);
        --U.GuardReady;
        for (int32 I = 1; I < 5 * BattleTime::Hz; ++I) G.Step();
        TestTrue(TEXT("AI recognizes the gain through the last tick"), U.Guarding(G.Tick) && U.AI.LastRule == 2);
        G.Step();
        TestTrue(TEXT("Expiry restores walking while the cooldown continues"),
            !U.Guarding(G.Tick) && !U.SkillSlot && G.MoveRate(U) == Normal && !G.BuffIcons(U).Contains(G.Buffs.Find(109)));
        for (int32 I = 1; I < 5 * BattleTime::Hz; ++I) G.Step();
        TestFalse(TEXT("No early renewal"), U.Guarding(G.Tick));
        G.Step();
        TestTrue(TEXT("Can recast on the cooldown boundary"), G.Tick == Start + 10 * BattleTime::Hz && U.Guarding(G.Tick));
    }

    // A point-blank shot still uses the weapon's reach. Compare to an identical unguarded defender.
    for (int32 Enemy : {1003, 2001})
        for (bool Guard : {false, true})
        {
            AIDuel(G, 1001, Enemy, 0);
            G.RedAuto = false;
            if (Guard) G.Programs[0].Remove(1001); // Default warrior template, rule 1012.
            else G.Programs[0].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{2,5}}});
            auto& Attacker = G.Cards[G.Army[1].Card];
            Attacker.Crit = 0;
            const FFixed Before = G.Army[0].HP;
            const FFixed Power = Attacker.AttackPower(4) - G.Armor(G.Army[0]);
            G.Step();
            TestEqual(TEXT("Only release actions start the trait"), G.Army[0].Guarding(G.Tick), Guard);
            TestFixedEqual(*this, TEXT("Only ranged hits are halved after armor"), Before - G.Army[0].HP,
                      Power * (Guard && Enemy == 1003 ? .5f : 1.f), .001f);
        }

    // Keep the same shield through a building shot, a direct spell impact and its burn tick.
    G.Start(G.MapFor(false), 312);
    G.Auto = G.RedAuto = false;
    G.Tick = 0;
    G.Programs[0].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{1,5}, {4}}});
    auto& Castle = G.Tiles[G.Castle[1]];
    const int32 At = Castle.Adjacent[0], Mage = AICard(G, 1007);
    G.Tiles[At].Terrain = 0;
    Castle.Cooldown = 30;
    if (Mage < 0 || !G.GMSpawn(0, At, Infantry, false).IsEmpty()) return false;
    G.Step();
    auto& Guard = G.Army[0];
    const FFixed Armor = G.Armor(Guard);
    const FFixed HP = Guard.HP;
    Castle.Cooldown = 0;
    G.Step();
    const float Shot = G.Data->GetObjectField(TEXT("castle"))->GetNumberField(TEXT("atk"));
    TestFixedEqual(*this, TEXT("Castle shots respect raised shields"), HP - Guard.HP, (Shot - Armor) * .5f, .001f);
    Castle.Cooldown = 30;
    const auto& Fire = G.Cards[Mage].Fireball;
    Guard.Ward = {5, 5, 100};
    G.Fireballs.Add({{90, 1, Mage, G.Castle[1], EUnitForm::Base}, At, G.Tick, G.Tick + 1});
    const FFixed BeforeFire = Guard.HP;
    G.Step();
    TestFixedEqual(*this, TEXT("Ward absorbs before armor and guard"), BeforeFire - Guard.HP,
              (Fire.Damage - 5 - .8f * Armor) * .5f, .001f);
    const FFixed BeforeBurn = Guard.HP;
    for (int32 I = 0; I < BattleTime::Hz; ++I) G.Step();
    TestFixedEqual(*this, TEXT("Burn ignores the raised shield"), BeforeBurn - Guard.HP,
              FMath::Max(FFixed(1), Fire.Burn - .7f * Armor), .001f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIEngagementTest, "ZGame.Landscape.AI.Engagement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIEngagementTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    G.Programs[0].Add(1001).Rules.Add({1004, {2}, {}, {}, {9}, {{3}}}); // First order must be a melee approach.
    for (int32 Reverse : {0, 1})
    {
        const int32 C = AIDuel(G, 1001, 2001, 1);
        if (Reverse)
            G.Army.Swap(0, 1);
        auto& Mover = G.Army[0];
        auto& Defender = G.Army[1];
        G.Step();
        TestTrue(TEXT("Only the first melee soldier commits to a crossing"),
            Mover.Next == Defender.Cell && Defender.Next < 0 && Defender.AI.Last == EAIIntent::Attack &&
            Defender.AI.Selected.Id == Mover.Serial);
        const FFixed HP = Mover.HP;
        for (int32 I = 0; I < 20 && Mover.Next >= 0; ++I)
        {
            G.Step();
            TestTrue(TEXT("No premature hit or exchange of positions"),
                Defender.Cell == C + 1 - Reverse && Defender.Next < 0 && (Mover.Cell == Defender.Cell || Mover.HP == HP));
        }
        G.Step();
        TestTrue(TEXT("Infantry and skeleton trade blows at the same center"),
                 Mover.Cell == Defender.Cell && Mover.Next < 0 && Defender.Next < 0 &&
                 Mover.AttackAge == 0 && Defender.AttackAge <= .1f && Mover.HP < HP);
    }
    const int32 C = AIDuel(G, 1003, 2001, 3);
    G.Army[1].Next = C + 2;
    G.Army[1].Progress = .6f;
    G.Army[0].Next = C + 1;
    G.Army[0].Progress = .55f;
    FMarch View;
    TArray<FVector> Centers;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        Centers.Emplace(0., I * 112., 0.);
    G.Step();
    View.Advance(G, Centers);
    const auto& Archer = G.Army[0];
    TestTrue(TEXT("Stop and shoot on the approach, retaining the reservation"),
        Archer.HoldEdge && Archer.Progress == .55f && Archer.Next == C + 1 && G.Tiles[C + 1].Count[0] == 1 &&
        Archer.AttackAge == 0 && View[0].OnEdge() && !View[0].Moving() && View[0].Cycles == 0);
    const auto Foot = View[0].Foot(Centers, Archer, 1, false);
    for (int32 I = 0; I < 24 && G.Army.Num() == 2 && G.Army[1].AttackAge > 0; ++I)
    {
        G.Step();
        View.Advance(G, Centers);
        TestTrue(TEXT("Foot stays anchored while firing"), View[0].Foot(Centers, G.Army[0], 1, false).Equals(Foot));
    }
    TestTrue(TEXT("Melee can reach the nearer endpoint of a stopped archer"),
             G.Army.Num() == 2 && G.Army[1].Cell == C + 1 && G.Army[1].AttackAge == 0);
    G.Army.SetNum(1);
    for (int32 I = 0; I < 15 && G.Army[0].Progress == .55f; ++I)
        G.Step();
    TestTrue(TEXT("Resume the same edge after the target leaves"), !G.Army[0].HoldEdge && G.Army[0].Progress > .55f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIInterceptTest, "ZGame.Landscape.AI.MeleeIntercept",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIInterceptTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    G.Programs[0].Add(1001).Rules.Add({1004, {2}, {}, {}, {9}, {{3}}});
    const int32 C = AIDuel(G, 1001, 2004, 1, EReplayRules::Hand131Building68);
    // Two adjacent soldiers and a third cell that both can reach in one step.
    const int32* Common = G.Tiles[C].Adjacent.FindByPredicate([&](int32 N) { return G.Distance(C + 1, N) == 1; });
    if (!Common)
        return false;
    const int32 Meeting = *Common;

    // A flying target can reserve water. A ground pursuer must still use a legal cell.
    G.Army[1].Next = Meeting;
    G.Army[1].Progress = .25f;
    G.IndexArmy();
    auto Pursuit = [&]() { return FUnitBrain(G, G.Army[0]).Decide().Step; };
    auto& Landing = G.Tiles[Meeting];
    TestEqual(TEXT("Intercept on open ground"), Pursuit(), Meeting);
    Landing.Terrain = 102;
    TestEqual(TEXT("Ground pursuit avoids water"), Pursuit(), C + 1);
    Landing.Terrain = 0;
    Landing.Count[0] = 5;
    TestEqual(TEXT("No interception into a full cell"), Pursuit(), C + 1);
    Landing.Count[0] = 0;
    Landing.Site = ESite::Mine;
    TestEqual(TEXT("No interception on a building"), Pursuit(), C + 1);

    for (int32 Moving : {0, 1})
    {
        AIDuel(G, 1001, 2001, 1, EReplayRules::Hand131Building68);
        G.RedAuto = false;
        auto& Mover = G.Army[Moving];
        auto& Chaser = G.Army[1 - Moving];
        Mover.Next = Meeting;
        Mover.Progress = .25f;
        const FFixed MoverHP = Mover.HP, ChaserHP = Chaser.HP;
        G.Step();
        TestTrue(TEXT("Intercept a moving enemy instead of following its vacated cell"),
            Chaser.Next == Meeting && G.Tiles[Meeting].Count[0] == 1 && G.Tiles[Meeting].Count[1] == 1);
        for (int32 I = 0; I < 2 * BattleTime::Hz && (Mover.HP == MoverHP || Chaser.HP == ChaserHP); ++I)
        {
            if (Mover.Next >= 0 || Chaser.Next >= 0)
                TestTrue(TEXT("No melee hits in transit"), Mover.HP == MoverHP && Chaser.HP == ChaserHP);
            G.Step();
        }
        TestTrue(TEXT("Both soldiers strike at the shared center without circling"),
            Mover.Cell == Meeting && Chaser.Cell == Meeting && Mover.Next < 0 && Chaser.Next < 0 &&
            Mover.HP < MoverHP && Chaser.HP < ChaserHP);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAILowestHPInRadiusTest, "ZGame.Landscape.AI.LowestHPInRadius",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAILowestHPInRadiusTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    const auto& Preset = G.AI.Default(2);
    const FAIRef Selector{FAIRef::LowestHPInRadius, 5};
    if (!TestTrue(TEXT("Try skills, lock an existing target, acquire within five cells, then advance"),
        Preset.TemplateId == 1001 && G.AI.Titles.FindChecked(1001).Contains(TEXT("5格内血量最少")) &&
        Preset.Rules.Num() == 4 && Preset.Rules[0].Id == 1012 && Preset.Rules[1].Id == 1001 &&
        Preset.Rules[1].Modifier.Id == 1 && Preset.Rules[1].Conditions.Num() == 1 &&
        Preset.Rules[1].Conditions[0].Id == 29 && Preset.Rules[1].Target.Id == 2 &&
        Preset.Rules[2].Target == Selector && !Preset.Rules[2].Modifier.Id &&
        Preset.Rules[2].Conditions.IsEmpty() && Preset.Rules[3].Id == 1021)) return false;
    FAILibrary Plans, Saved;
    Plans.Chips.Add({TEXT("archer"), TEXT("追击"), Preset});
    Plans.Equipped.Add(1003, TEXT("archer"));
    if (!Saved.Decode(G.AI, Plans.Encode(G.AI))) return false;
    Saved.Apply(G);
    const int32 From = AIDuel(G, 1003, 2001, 1);
    for (int32 Gap : {5, 6})
        if (!G.GMSpawn(1, From + Gap, AICard(G, 2001), false).IsEmpty()) return false;
    if (G.Army.Num() != 4) return false;
    auto& U = G.Army[0];
    auto& Near = G.Army[1];
    auto& Edge = G.Army[2];
    auto& Outside = G.Army[3];
    Near.HP = 30;
    Edge.HP = 10;
    Outside.HP = 1;
    auto Decide = [&]() { return FUnitBrain(G, U).Decide(); };
    const auto Pursuit = Decide();
    TestTrue(TEXT("Approach the wounded soldier at five, ignoring the weaker soldier at six"),
        Pursuit.Kind == EAIIntent::Attack && Pursuit.Target.Id == Edge.Serial &&
        Pursuit.Step >= 0 && G.AttackRange(U) < 5 && U.AI.Current == 2 && U.AI.Locked == INDEX_NONE);
    Outside.Cell = From + 3;
    G.IndexArmy();
    TestTrue(TEXT("A weaker enemy entering range before the next decision cannot steal the target"),
        Decide().Target.Id == Edge.Serial && U.AI.Current == 1 && U.AI.Locked == 1);
    Edge.Cell = From + 7;
    G.IndexArmy();
    TestEqual(TEXT("The five-cell limit only applies to acquisition"), Decide().Target.Id, Edge.Serial);
    Edge.HP = 0;
    TestTrue(TEXT("After the locked target dies, acquire the weaker newcomer"),
        Decide().Target.Id == Outside.Serial && U.AI.Current == 2);
    Outside.Cell = From + 6;
    Edge.Cell = From + 5;
    Near.HP = Edge.HP = 10;
    G.IndexArmy();
    U.AI = {};
    TestEqual(TEXT("Equal remaining HP prefers the closer target"), Decide().Target.Id, Near.Serial);
    Near.HP = 0;
    auto& Mine = G.Tiles[From - 4];
    Mine.Site = ESite::Mine;
    Mine.Side = 1;
    Mine.HP = 7;
    Mine.MaxHP = 100;
    TestEqual(TEXT("Enemy buildings compete on remaining HP"), Decide().Target.Cell, From - 4);
    Mine.HP = 0;
    Edge.ShieldUntil = G.Tick + 2;
    const auto Advance = Decide();
    TestTrue(TEXT("With no valid target in range, advance without attacking the distant soldier"),
        Advance.Kind == EAIIntent::Move && Advance.Target.Cell == G.Castle[1]);
    Edge.ShieldUntil = 0;
    TestEqual(TEXT("Reacquire as soon as the target is vulnerable"), Decide().Target.Id, Edge.Serial);

    // A keep-target rule can win a fresh scan even without a persistent rule lock.
    auto& Rules = G.Programs[0].FindChecked(1003).Rules;
    Rules[1].Modifier = {};
    Outside.Cell = From + 3;
    G.IndexArmy();
    TestTrue(TEXT("Without persistence the keep-target rule still precedes acquisition"),
        Decide().Target.Id == Edge.Serial && U.AI.Current == 1 && U.AI.Locked == INDEX_NONE);
    Rules.RemoveAt(1);
    TestEqual(TEXT("Acquisition alone switches to the weaker newcomer"), Decide().Target.Id, Outside.Serial);

    // Isolate the modifier on the selector itself. Run across the intermediate frame
    // and the next decision so retaining a cached order alone cannot pass the test.
    for (bool Persistent : {false, true})
    {
        Rules[1].Modifier = Persistent ? FAIRef{1} : FAIRef{};
        const int32 Start = AIDuel(G, 1003, 2001, 5);
        if (G.Army.Num() != 2) return false;
        G.Army[1].HP = 10;
        const int32 First = G.Army[1].Serial;
        G.Step();
        if (!TestEqual(TEXT("Pick the original soldier at five cells"), G.Army[0].AI.Selected.Id, First))
            return false;
        if (!G.GMSpawn(1, Start + 3, AICard(G, 2001), false).IsEmpty() || G.Army.Num() != 3)
            return false;
        G.Army[2].HP = 1;
        const int32 Newcomer = G.Army[2].Serial;
        G.Step();
        TestEqual(TEXT("The intermediate frame keeps the original target"), G.Army[0].AI.Selected.Id, First);
        G.Step();
        const auto& AI = G.Army[0].AI;
        TestTrue(TEXT("The selector has run through another decision"), AI.Decisions >= 2 && AI.Current == 1);
        TestEqual(Persistent ? TEXT("Persistent selector stays on the original soldier") :
                               TEXT("Fresh selector switches to the one-HP soldier"),
                  AI.Selected.Id, Persistent ? First : Newcomer);
        AddInfo(FString::Printf(TEXT("Five-cell selector only: persistent=%d, original=%d, newcomer=%d, selected=%d"),
                                int32(Persistent), First, Newcomer, AI.Selected.Id));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIMarchRadiusTest, "ZGame.Landscape.AI.MarchRadius",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIMarchRadiusTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    for (int32 Id : {1002, 1003, 1004})
    {
        const bool Raid = Id == 1004;
        const auto& Preset = G.AI.Templates.FindChecked(Id);
        const FAIRef Selector{Raid ? FAIRef::NearestUnitInRadius : FAIRef::NearestInRadiusWithCastle, 3};
        if (!TestTrue(TEXT("March templates advertise and search three cells after skills"),
            G.AI.Titles.FindChecked(Id).Contains(TEXT("沿途攻击3格内")) && Preset.Rules.Num() >= 3 &&
            Preset.Rules[0].Id == 1012 && Preset.Rules[1].Target == Selector)) return false;

        FAIProgram Old;
        Old.Rules.Add({1,{2},{},{{21,0}},{},{{1,0}}});
        if (Raid)
        {
            Old.Rules.Add({2,{2},{},{},{FAIRef::NearestEnemyUnit},{{3}}});
            Old.Rules.Add({3,{2},{},{},{FAIRef::NearestEnemyMine},{{3}}});
        }
        else
            Old.Rules.Add({2,{2},{},{{25,1}},{},{{6,Id == 1002 ? 2 : 1}}});
        Old.Rules.Add({Old.Rules.Num()+1,{2},{},{},{9},{{3}}});
        FAILibrary Plans, Saved;
        const auto Title = FAIEditor::ShortAITitle(G.AI.Titles.FindChecked(Id));
        Plans.Chips.Add({TEXT("unit-1001"), Title, Old});
        Plans.Equipped.Add(1001, TEXT("unit-1001"));
        Plans.Templates.Add({TEXT("renamed"), TEXT("Custom"), Old});
        Old.Rules.Last().Target = {3};
        Plans.Templates.Add({TEXT("edited"), Title, Old});
        if (!Saved.Decode(G.AI, Plans.Encode(G.AI))) return false;
        Saved.Apply(G);
        TestTrue(TEXT("Only unchanged copies of the old system plan migrate"),
            G.Programs[0].FindChecked(1001).Rules[1].Target == Selector &&
            Saved.Templates[0].Program.Rules[1].Target != Selector &&
            Saved.Templates[1].Program.Rules.Last().Target == FAIRef{3});

        const int32 From = AIDuel(G, 1001, 2001, 4);
        if (!TestEqual(TEXT("Spawn both march participants"), G.Army.Num(), 2)) return false;
        auto& U = G.Army[0];
        auto& Enemy = G.Army[1];
        U.GuardReady = 100;
        auto Decide = [&]() { return FUnitBrain(G, U).Decide(); };
        const int32 Goal = Id == 1002 ? G.Castle[1] : From - (Raid ? 4 : 1);
        if (Id == 1003)
        {
            for (auto& T : G.Tiles) T.Side = 0;
            G.Tiles[Goal].Side = 1;
        }
        if (Raid)
        {
            auto& Mine = G.Tiles[Goal];
            Mine.Site = ESite::Mine;
            Mine.Side = 1;
            Mine.HP = Mine.MaxHP = 500;
        }
        auto& Range = G.Cards[U.Card].Range;
        const FFixed Original = Range;
        Range = 4;
        TestEqual(TEXT("A longer attack range does not divert the march at four cells"), Decide().Target.Cell, Goal);
        Range = Original;
        Enemy.Cell = From + 3;
        G.IndexArmy();
        const auto Pursuit = Decide();
        TestTrue(TEXT("Melee approaches a soldier three cells away before striking"),
            Pursuit.Target.Kind == EAITarget::Unit && Pursuit.Target.Id == Enemy.Serial && Pursuit.Step >= 0);
        auto& Tower = G.Tiles[From + G.Cols];
        Tower.Site = ESite::Tower;
        Tower.Side = 1;
        Tower.HP = Tower.MaxHP = 500;
        TestEqual(TEXT("Only a mine raid ignores a closer tower on the way"),
            Decide().Target.Cell, Raid ? Enemy.Cell : From + G.Cols);
        Tower.Site = ESite::Empty;
        for (int32 Gap : {2, 1, 0})
        {
            Enemy.Cell = From + Gap;
            G.IndexArmy();
            TestEqual(TEXT("Include closer enemies and shared cells"), Decide().Target.Cell, Enemy.Cell);
        }
        Enemy.HP = 0;
        TestEqual(TEXT("Resume the original objective after the engagement"), Decide().Target.Cell, Goal);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIMineRaidTest, "ZGame.Landscape.AI.MineRaid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIMineRaidTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    const int32 Rider = AICard(G, 1006), Archer = AICard(G, 1003);
    auto PlaceMine = [&](int32 Cell, int32 Side)
    {
        auto& T = G.Tiles[Cell];
        T.Site = ESite::Mine;
        T.Side = Side;
        T.HP = T.MaxHP = 500;
        T.BuiltTick = G.Tick;
    };
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 312, Side == 1);
        G.RedAuto = false;
        G.Tick = 1;
        const int32 Dir = Side ? -1 : 1, Castle = G.Castle[1 - Side], Mine = Castle + Dir;
        G.Tiles[Castle].Cooldown = 100;
        PlaceMine(Mine, 1 - Side);
        if (!G.GMSpawn(Side, Castle - Dir, Rider, false).IsEmpty())
            return false;
        G.Step();
        const auto& U = G.Army[0];
        TestTrue(TEXT("Cavalry selects the mine beyond the castle and starts a detour"),
            U.AI.Selected.Kind == EAITarget::Building && U.AI.Selected.Cell == Mine &&
            U.Next >= 0 && U.Next != Castle && U.Next != Mine);
        for (int32 I = 0; I < 3 * BattleTime::Hz && G.Tiles[Mine].HP == G.Tiles[Mine].MaxHP; ++I)
            G.Step();
        TestTrue(TEXT("The first building damaged is the mine, even beside the castle"),
            G.Tiles[Castle].HP == G.Tiles[Castle].MaxHP && G.Tiles[Mine].HP < G.Tiles[Mine].MaxHP &&
            G.Distance(U.Cell, Mine) == 1 && U.AimCell == Mine);
    }

    G.Start(G.MapFor(false), 312);
    G.Tick = 1;
    G.RedAuto = false;
    const int32 Castle = G.Castle[1], Mine = Castle + 1, Front = Castle - 1;
    G.Tiles[Castle].Cooldown = 100;
    PlaceMine(Mine, 1);
    // Saved plans keep their instructions, but not the system template or rule IDs.
    FAILibrary Plans, Saved;
    Plans.Chips.Add({TEXT("archer"), TEXT("Raid"), G.AI.Templates.FindChecked(1004)});
    Plans.Equipped.Add(1003, TEXT("archer"));
    if (!Saved.Decode(G.AI, Plans.Encode(G.AI)))
        return false;
    Saved.Apply(G);
    if (!G.GMSpawn(0, Front, Archer, false).IsEmpty())
        return false;
    G.Step();
    TestTrue(TEXT("Archer shoots the farther mine when both buildings are in range"),
        G.Tiles[Mine].HP < 500 && G.Tiles[Castle].HP == G.Tiles[Castle].MaxHP && G.Army[0].Next < 0);
    if (!G.GMSpawn(1, Front, AICard(G, 2001), false).IsEmpty())
        return false;
    auto Decide = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
    TestTrue(TEXT("A nearby defending soldier can intercept the raid"), Decide().Target.Kind == EAITarget::Unit);
    G.Army[1].HP = 0;
    TestEqual(TEXT("Resume the raid after the defender dies"), Decide().Target.Cell, Mine);
    G.Tiles[Mine].HP = 0;
    PlaceMine(Front - 1, 0);
    TestEqual(TEXT("Ignore destroyed and friendly mines and resume normal targeting"), Decide().Target.Cell, Castle);
    PlaceMine(Mine, 1);
    G.Programs[0].Add(1003, G.AI.Templates.FindChecked(1002));
    TestEqual(TEXT("The base assault template still attacks the nearer castle"), Decide().Target.Cell, Castle);

    G.Start(G.MapFor(false), 312);
    G.Tick = 1;
    if (!G.GMSpawn(0, Front, Rider, false).IsEmpty())
        return false;
    const int32 FarMine = Castle + 4 * G.Cols;
    PlaceMine(FarMine, 1);
    PlaceMine(Mine, 1);
    TestEqual(TEXT("Prefer the nearer of two reachable mines"), Decide().Target.Cell, Mine);
    for (int32 N : G.Tiles[Mine].Adjacent)
        G.Tiles[N].Count[0] = 5;
    TestEqual(TEXT("Skip a mine with all attack positions blocked"), Decide().Target.Cell, FarMine);
    G.Tiles[FarMine].HP = 0;
    TestEqual(TEXT("If no mine is reachable, the nearest target rule can still run"), Decide().Target.Cell, Castle);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIFocusTest, "ZGame.Landscape.AI.FocusedBuildings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIFocusTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    auto Place = [&](int32 Cell, int32 Side, ESite Site)
    {
        auto& T = G.Tiles[Cell];
        T.Site = Site;
        T.Side = Side;
        T.HP = T.MaxHP = 500;
        T.Cooldown = 100;
        T.BuiltTick = G.Tick;
    };
    for (const int32 Template : {1008, 1009})
    {
        const ESite Goal = Template == 1008 ? ESite::Mine : ESite::Tower;
        const ESite Other = Template == 1008 ? ESite::Tower : ESite::Mine;
        FAILibrary Plans, Saved;
        Plans.Chips.Add({TEXT("focus"), TEXT("Focus"), G.AI.Templates.FindChecked(Template)});
        Plans.Equipped.Add(1006, TEXT("focus"));
        if (!Saved.Decode(G.AI, Plans.Encode(G.AI)))
            return false;
        Saved.Apply(G);
        for (const int32 Side : {0, 1})
        {
            G.Start(G.MapFor(false), 312, Side == 1);
            G.RedAuto = false;
            G.Tick = 1;
            if (Side)
                G.Programs[1].Add(1006, G.AI.Templates.FindChecked(Template));
            G.Programs[1-Side].Add(2001).Rules.Add({1,{2},{},{},{},{{4}}});
            const int32 Dir = Side ? -1 : 1, Base = G.Castle[1-Side], From = Base-Dir, Dest = Base+Dir;
            G.Tiles[Base].Cooldown = 100;
            Place(From-Dir, 1-Side, Other);
            Place(From-G.Cols, Side, Goal);
            if (!G.GMSpawn(Side, From, AICard(G, 1006), false).IsEmpty() ||
                !G.GMSpawn(1-Side, From, AICard(G, 2001), false).IsEmpty())
                return false;
            auto Decide = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
            const auto Idle = Decide();
            TestTrue(TEXT("Ignore friendly objectives, wait for a mine or fall back without a tower"),
                Template == 1008 ? Idle.Kind == EAIIntent::Mute : Idle.Target.Kind == EAITarget::Unit);
            const FFixed SoldierHP = G.Army[1].HP;
            Place(Dest, 1-Side, Goal);
            G.Step();
            TestTrue(TEXT("Bypass a soldier and other buildings to reach the preferred building"),
                G.Army[0].PathGoal == Dest && G.Army[0].AI.Plan.Focused && G.Army[0].AI.Selected.Cell == Dest);
            for (int32 I = 0; I < 4 * BattleTime::Hz && G.Tiles[Dest].HP == 500; ++I)
                G.Step();
            TestTrue(TEXT("The selected building takes the first hit"),
                G.Tiles[Dest].HP < 500 && G.Tiles[From-Dir].HP == 500 && G.Army[1].HP == SoldierHP &&
                G.Tiles[Base].HP == G.Tiles[Base].MaxHP);
            G.Tiles[Dest].HP = 0;
            const auto After = Decide();
            TestTrue(TEXT("Losing the objective restores the fallback for that template"),
                Template == 1008 ? After.Kind == EAIIntent::Mute : !After.Focused && After.Kind == EAIIntent::Attack);
        }
    }
    for (int32 Id : {1005, 1007, 2005})
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 1;
        G.RedAuto = false;
        const int32 Cell = G.Castle[1] - 4;
        const int32 Card = AICard(G, Id);
        G.Cards[Card].Stars = 4;
        G.Programs[0].Add(Id, G.AI.Templates.FindChecked(1008));
        G.Programs[1].Add(2001).Rules.Add({1,{2},{},{},{},{{4}}});
        if (!G.GMSpawn(0, Cell, Card, false).IsEmpty() || !G.GMSpawn(1, Cell, AICard(G, 2001), false).IsEmpty())
            return false;
        const FFixed HP = G.Army[1].HP;
        G.Step();
        TestTrue(TEXT("No mine means no opportunistic casts or attacks"), !G.Army[0].Walking &&
            G.Army[0].Bomber.BlastAt < 0 && G.Army[0].CastingUntil == 0 && G.Army[1].HP == HP);
        Place(Cell + 3, 1, ESite::Mine);
        G.Step();
        G.Step();
        TestTrue(TEXT("No bomb, swarm or mage spell on a bystander while en route"),
            G.Army[0].PathGoal == Cell + 3 && G.Army[0].Bomber.BlastAt < 0 && G.Army[1].HP == HP && G.Army[0].AI.Plan.Focused);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIDefenseTest, "ZGame.Landscape.AI.HomeDefense",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIDefenseTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    FAILibrary Old, Saved;
    FAIProgram Previous;
    Previous.Rules = {{1,{2},{},{{21,0}},{},{{1,0}}}, {2,{2},{},{{25,1}},{},{{9,1}}}, {3,{2},{},{},{9},{{3}}}};
    const FString Name = TEXT("回防被入侵的己方格子");
    Old.Chips.Add({TEXT("unit-1001"), Name, Previous});
    Old.Equipped.Add(1001, TEXT("unit-1001"));
    Previous.Rules[1].Conditions[0].A = 2;
    Old.Chips.Add({TEXT("unit-1006"), Name, Previous});
    if (!Saved.Decode(G.AI, Old.Encode(G.AI)))
        return false;
    Saved.Apply(G);
    TestTrue(TEXT("Only the exact v1 preset is upgraded, preserving edited rules and bindings"),
        Saved.Chips[0].Program.Rules[0].Target.Id == FAIRef::NearestInvader &&
        Saved.Chips[1].Program.Rules.Num() == 3 && Saved.Chips[1].Program.Rules[1].Conditions[0].A == 2);
    for (int32 Side : {0, 1})
    {
        // Historical capture and cell reservation rules.
        G.Start(G.MapFor(false), 312, Side == 0, EReplayRules::Hand131Building68);
        G.Tick = 1;
        G.RedAuto = false;
        const int32 Dir = Side ? -1 : 1, Home = G.Castle[Side], Base = G.Castle[1-Side];
        const int32 Lost = Home + Dir, From = Home + 4 * Dir;
        G.Tiles[Home].Cooldown = G.Tiles[Base].Cooldown = 100;
        if (Side)
            G.Programs[1].Add(1001, G.AI.Templates.FindChecked(1006));
        G.Programs[1-Side].Add(2001).Rules.Add({1,{2},{},{},{},{{4}}});
        if (!G.GMSpawn(Side, From, AICard(G, 1001), false).IsEmpty())
            return false;
        auto Decide = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
        G.Step();
        TestTrue(TEXT("A safe home lets rule 1012 raise the shield first"), G.Army[0].Guarding(G.Tick));
        G.Step();
        TestEqual(TEXT("No invasion sends the defender to the enemy base"), Decide().Target.Cell, Base);
        // An unrelated building already in attack range used to veto rule 1008.
        auto& Decoy = G.Tiles[From + Dir];
        Decoy.Site = ESite::Mine;
        Decoy.Side = Decoy.InitialSide = 1 - Side;
        Decoy.HP = Decoy.MaxHP = 500;
        if (!G.GMSpawn(1-Side, Lost, AICard(G, 2001), false).IsEmpty())
            return false;
        TestEqual(TEXT("Unguarded home tile is already recolored"), G.Tiles[Lost].Side, 1-Side);
        G.Army[1].ShieldUntil = G.Tick + BattleTime::Hz;
        const auto Protected = Decide();
        TestTrue(TEXT("An invincible occupier still draws defenders without being targeted"),
            Protected.Kind == EAIIntent::Move && Protected.Target.Cell == Lost);
        G.Army[1].ShieldUntil = 0;
        G.Step();
        TestTrue(TEXT("Turn back despite the decoy, in hand and building modes"),
            G.Army[0].AI.Selected.Kind == EAITarget::Unit && G.Army[0].AI.Selected.Cell == Lost &&
            G.Army[0].Next == From - Dir && Decoy.HP == 500);
        // The first invader dies in battle and leaves another empty tile behind.
        const int32 Trail = Lost + G.Cols;
        G.Tiles[Trail].Side = 1 - Side;
        G.Army[1].HP = 1;
        for (int32 I = 0; I < 6 * BattleTime::Hz && G.Army.Num() > 1; ++I)
            G.Step();
        TestTrue(TEXT("Defeat the occupier and retake its tile"), G.Army.Num() == 1 && G.Tiles[Lost].Side == Side);
        const auto Recover = Decide();
        TestTrue(TEXT("The occupier is gone but its tile must still be reclaimed"),
            Recover.Kind == EAIIntent::Move && Recover.Target.Cell == Trail);
        for (int32 I = 0; I < 6 * BattleTime::Hz && G.Tiles[Trail].Side != Side; ++I)
            G.Step();
        TestEqual(TEXT("Actually reach and recolor the tile"), G.Tiles[Trail].Side, Side);
        TestEqual(TEXT("Once safe, switch back to the enemy base"), Decide().Target.Cell, Base);
        if (!G.GMSpawn(1-Side, Trail, AICard(G, 2001), false).IsEmpty())
            return false;
        TestTrue(TEXT("A contested home tile still triggers defense"),
            G.Tiles[Trail].Side == Side && Decide().Target.Kind == EAITarget::Unit);
        G.Army.Last().HP = 0;
        auto& Fort = G.Tiles[From];
        Fort.Site = ESite::Tower;
        Fort.HP = 1;
        Fort.Cooldown = 100;
        Fort.Side = 1-Side;
        TestEqual(TEXT("An enemy tower on home ground must be destroyed"), Decide().Target.Cell, From);
        for (int32 I = 0; I < 30 * BattleTime::Hz && G.Tiles[Base].HP == G.Tiles[Base].MaxHP; ++I)
            G.Step();
        TestTrue(TEXT("After liberating the last tile the defender reaches and damages the enemy base"),
            Fort.Side == Side && G.Tiles[Base].HP < G.Tiles[Base].MaxHP && Decoy.HP == 500);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIRadiusTest, "ZGame.Landscape.AI.RadiusAssault",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIRadiusTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    const auto& Preset = G.AI.Templates.FindChecked(1010);
    FAILibrary Plans, Saved;
    Plans.Chips.Add({TEXT("radius"), TEXT("Radius"), Preset});
    Plans.Equipped.Add(1001, TEXT("radius"));
    if (!Saved.Decode(G.AI, Plans.Encode(G.AI)))
        return false;
    Saved.Apply(G);
    G.Cards[AICard(G, 2003)].Stars = 3;
    G.Programs[0].Add(2003, Preset);
    AIDuel(G, 2003, 2001, 1);
    G.Step();
    TestTrue(TEXT("Cast seal before attacking a nearby target"), G.Army[0].AI.Last == EAIIntent::Cast &&
        G.Army[0].SealReady > G.Tick && G.Army[1].Sealed(G.Tick));
    auto GhostOrder = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
    const auto DuringCooldown = GhostOrder();
    TestTrue(TEXT("Attack the nearby enemy during cooldown"), DuringCooldown.Kind == EAIIntent::Attack &&
        DuringCooldown.Target.Id == G.Army[1].Serial && DuringCooldown.Target.Kind == EAITarget::Unit);
    G.Army[1].HP = 0;
    TestEqual(TEXT("March on the castle with no other targets during cooldown"), GhostOrder().Target.Cell, G.Castle[1]);

    for (int32 Side : {0, 1})
    {
        // Historical capture and cell reservation rules.
        G.Start(G.MapFor(false), 312, Side == 1, EReplayRules::Hand131Building68);
        G.Tick = 1;
        G.RedAuto = false;
        if (Side)
            G.Programs[1].Add(1001, Preset);
        G.Programs[1-Side].Add(2001).Rules.Add({1,{2},{},{},{},{{4}}});
        for (auto& Tile : G.Tiles)
            Tile.Terrain = 0;
        const int32 Dir = Side ? -1 : 1, Base = G.Castle[1-Side], From = Base - 6 * Dir;
        G.Tiles[Base].Cooldown = 100;
        const int32 Four = From - 4 * Dir, Five = From - 5 * Dir;
        if (!G.GMSpawn(Side, From, AICard(G, 1001), false).IsEmpty() ||
            !G.GMSpawn(1-Side, Five, AICard(G, 2001), false).IsEmpty())
            return false;
        G.Army[0].GuardReady = G.Tick + 10 * BattleTime::Hz; // Test radius selection during skill cooldown.
        auto Decide = [&]() { return FUnitBrain(G, G.Army[0]).Decide(); };
        auto& Enemy = G.Army[1];
        TestEqual(TEXT("A soldier five cells away does not divert the march"), Decide().Target.Cell, Base);
        for (int32 Cell : G.Tiles[Base].Adjacent)
            G.Tiles[Cell].Count[Side] = 5;
        TestEqual(TEXT("No fallback to unrelated targets while the castle is blocked"), Decide().Kind, EAIIntent::Mute);
        for (int32 Cell : G.Tiles[Base].Adjacent)
            G.Tiles[Cell].Count[Side] = 0;
        Enemy.Next = Four;
        Enemy.Progress = .8f;
        G.Army[0].Next = From - Dir;
        G.Army[0].Progress = .8f;
        TestTrue(TEXT("Use occupied cells even when the sprites are closer than four"),
            G.Reach(G.Army[0], Enemy) < 4 && Decide().Target.Cell == Base);
        Enemy.Next = G.Army[0].Next = INDEX_NONE;
        Enemy.Progress = G.Army[0].Progress = 0;
        Enemy.Cell = Four;
        auto& Mine = G.Tiles[From + 4 * Dir];
        Mine.Site = ESite::Mine;
        Mine.HP = Mine.MaxHP = 500;
        Mine.Side = 1-Side;
        TestEqual(TEXT("Troops win a four-cell tie"), Decide().Target.Kind, EAITarget::Unit);
        auto& NearerMine = G.Tiles[From + 2 * Dir];
        NearerMine.Site = ESite::Mine;
        NearerMine.HP = NearerMine.MaxHP = 500;
        NearerMine.Side = 1-Side;
        TestEqual(TEXT("A closer building outranks a farther soldier"), Decide().Target.Cell, From + 2 * Dir);
        NearerMine.Site = ESite::Empty;
        Enemy.ShieldUntil = G.Tick + 1;
        TestEqual(TEXT("Skip invincible soldiers"), Decide().Target.Cell, From + 4 * Dir);
        Enemy.ShieldUntil = 0;
        G.Tiles[Four].Count[Side] = 5;
        TestEqual(TEXT("Skip unreachable soldiers"), Decide().Target.Cell, From + 4 * Dir);
        G.Tiles[Four].Count[Side] = 0;
        Mine.Side = Side;
        Enemy.HP = 1;
        G.Step();
        TestTrue(TEXT("Melee turns back and approaches without hitting from four cells away"),
            G.Army.Num() == 2 && G.Army[0].Next == From - Dir && G.Army[1].HP == 1);
        for (int32 I = 0; I < 8 * BattleTime::Hz && G.Army.Num() == 2; ++I)
            G.Step();
        TestTrue(TEXT("Finish the engagement and switch back to the enemy castle"),
            G.Army.Num() == 1 && G.Army[0].Cell == Four && Decide().Target.Cell == Base);
        for (int32 I = 0; I < 20 * BattleTime::Hz && G.Tiles[Base].HP == G.Tiles[Base].MaxHP; ++I)
            G.Step();
        TestTrue(TEXT("Actually attack the enemy castle"), G.Tiles[Base].HP < G.Tiles[Base].MaxHP);
        const int32 Arrival = G.Army[0].Cell - 3 * Dir;
        if (!G.GMSpawn(1-Side, Arrival, AICard(G, 2001), false).IsEmpty())
            return false;
        TestEqual(TEXT("An arriving enemy takes priority even during the siege"), Decide().Target.Cell, Arrival);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAITargetIsTowerTest, "ZGame.Landscape.AI.TargetIsTower",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAITargetIsTowerTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    const int32 Cell = AIDuel(G, 1001, 2001, 1) + 1;
    if (G.Army.Num() != 2)
        return false;
    FAIProgram Plan;
    Plan.Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    Plan.Rules.Add({2, {2}, {}, {}, {FAIRef::NearestEnemyTower}, {{3}}});
    FAIEditor UI;
    UI.Load(Plan, TEXT("Tower check"));
    UI.Edit(EAIEdit::Group, 6, G.AI);
    UI.Query = TEXT("防御塔");
    const auto Results = UI.Sections(G.AI);
    TestTrue(TEXT("Both tower conditions appear under target selection"),
        Results.Num() == 1 && Results[0].Ids.Contains(FAIRef::TargetIsTower) &&
        Results[0].Ids.Contains(FAIRef::TargetIsNotTower));

    auto& Tile = G.Tiles[Cell];
    Tile.Side = 1;
    Tile.HP = Tile.MaxHP = 500;
    auto& Selected = G.Army[0].AI.Selected;
    auto Matches = [&]() { return FUnitBrain(G, G.Army[0]).Decide().Kind == EAIIntent::Hold; };
    for (int32 Id : {FAIRef::TargetIsTower, FAIRef::TargetIsNotTower})
    {
        UI.Choose(EAIBlock::Condition, 0);
        UI.Edit(EAIEdit::Install, Id, G.AI);
        if (!TestTrue(TEXT("No parameters required"), UI.Panel == EAIPanel::Blocks && G.AI.Validate(UI.Draft) &&
            UI.Draft.Rules[0].Complete && UI.Draft.Rules[0].Conditions.Num() == 1 &&
            UI.Draft.Rules[0].Conditions[0] == FAIRef{Id}))
            return false;
        G.Programs[0].Add(1001, UI.Draft);
        const bool WantTower = Id == FAIRef::TargetIsTower;
        Tile.Site = ESite::Tower;
        Tile.BuiltTick = G.Tick;
        Selected = {};
        TestTrue(TEXT("No selection falls through to the tower attack"), !Matches() &&
            Selected.Kind == EAITarget::Building && Selected.Cell == Cell);
        TestEqual(TEXT("Selected tower"), Matches(), WantTower);
        Selected = {EAITarget::Unit, G.Army[1].Serial, Cell, 1};
        TestEqual(TEXT("Soldier in the tower cell"), Matches(), !WantTower);
        Selected = {EAITarget::Unit, INDEX_NONE, Cell, 1};
        TestFalse(TEXT("Missing soldier"), Matches());
        Selected = {EAITarget::Cell, INDEX_NONE, Cell};
        TestFalse(TEXT("A cell alone satisfies neither condition"), Matches());
        Selected = {EAITarget::Building, Tile.BuiltTick, Cell};
        for (ESite Site : {ESite::Castle, ESite::Mine, ESite::Camp})
        {
            Tile.Site = Site;
            TestEqual(TEXT("Other buildings"), Matches(), !WantTower);
        }
        Tile.Site = ESite::Tower;
        Tile.HP = 0;
        TestFalse(TEXT("Destroyed tower"), Matches());
        Tile.HP = Tile.MaxHP;
        ++Tile.BuiltTick;
        TestFalse(TEXT("Rebuilding at the same cell invalidates the old selection"), Matches());
        TestEqual(TEXT("Reacquired replacement"), Matches(), WantTower);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAICorpseCountTest, "ZGame.Landscape.AI.CorpseCount",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAICorpseCountTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false))
        return false;
    const int32 Cell = AIDuel(G, 1001, 2001, 1);
    if (G.Army.Num() != 2)
        return false;
    FAIProgram Plan;
    Plan.Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    FAIEditor UI;
    UI.Load(Plan, TEXT("Corpse count"));
    UI.Edit(EAIEdit::Group, 4, G.AI);
    UI.Query = TEXT("尸体");
    const auto Results = UI.Sections(G.AI);
    TestTrue(TEXT("Both corpse comparisons appear under strategy"), Results.Num() == 1 &&
        Results[0].Ids.Contains(FAIRef::CorpsesAtLeast) && Results[0].Ids.Contains(FAIRef::CorpsesBelow));

    for (int32 Id : {FAIRef::CorpsesAtLeast, FAIRef::CorpsesBelow})
    {
        UI.Choose(EAIBlock::Condition, 0);
        UI.Edit(EAIEdit::Install, Id, G.AI);
        if (!TestTrue(TEXT("The count is required"), UI.Panel == EAIPanel::Params && !UI.Draft.Rules[0].Complete))
            return false;
        UI.Edit(EAIEdit::Value, 3, G.AI);
        if (!TestTrue(TEXT("A single threshold completes the rule"), G.AI.Validate(UI.Draft) &&
            UI.Draft.Rules[0].Complete && UI.Draft.Rules[0].Conditions.Num() == 1 &&
            UI.Draft.Rules[0].Conditions[0] == FAIRef{Id, 3}))
            return false;
        G.Programs[0].Add(1001, UI.Draft);
        auto Matches = [&]() { return FUnitBrain(G, G.Army[0]).Decide().Kind == EAIIntent::Hold; };
        const bool Below = Id == FAIRef::CorpsesBelow;
        G.Fallen.Reset();
        TestEqual(TEXT("Living units do not count"), Matches(), Below);
        const int32 Card = G.Army[0].Card;
        G.Fallen.Add({0, Card, Cell, INDEX_NONE, EUnitForm::Base});
        G.Fallen.Add({1, Card, Cell + 1, INDEX_NONE, EUnitForm::Base});
        G.Fallen.Add({1, Card, Cell + 2, INDEX_NONE, EUnitForm::Base});
        TestEqual(TEXT("Two cells away is outside the area"), Matches(), Below);
        G.Fallen.Add({1, Card, Cell + 1, INDEX_NONE, EUnitForm::Base, G.Army[1].Serial});
        TestEqual(TEXT("Equality counts both sides, stacked and reserved remains"), Matches(), !Below);
        G.Fallen.Add({0, Card, Cell - 1, INDEX_NONE, EUnitForm::Base});
        TestEqual(TEXT("Above the threshold"), Matches(), !Below);
        G.Fallen.RemoveAt(3, 2);
        TestEqual(TEXT("Consumed remains no longer count"), Matches(), Below);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIRulesTest, "ZGame.Landscape.AI.Rules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIRulesTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    TArray<uint8> Data;
    if (!FFileHelper::LoadFileToArray(Data, *(FPaths::ProjectContentDir() / TEXT("B/config/AiRules.bin"))))
        return false;
    Data.Last() ^= 1;
    TestTrue(TEXT("Reject bad CRC without losing templates"), !G.AI.Decode(Data) && G.AI.Templates.Num() == 11);
    const int32 Templates[] = {1002,1001,1004,1005,1007,1006,1003,1002,1005};
    for (int32 I = 0; I < 9; ++I)
        TestEqual(TEXT("Cocos career bindings"), G.AI.Default(I + 1).TemplateId, Templates[I]);
    const int32 C = AIDuel(G, 1003, 2001, 1);
    G.GMSpawn(1, C + 2, AICard(G, 2001), false);
    G.Army[2].HP = 30;
    G.Step();
    TestTrue(TEXT("Lowest life before nearest"), G.Army[0].AI.LastRule == 1026 &&
             G.Army[0].AI.Selected.Id == G.Army[2].Serial && G.Army[2].HP < 30);
    G.Army[1].HP = 5;
    G.Step();
    TestEqual(TEXT("No intervening policy scan"), G.Army[0].AI.Decisions, 1);
    G.Step();
    TestTrue(TEXT("The separate lock rule retains the selected target"), G.Army[0].AI.LastRule == 1001 && G.Army[0].AI.Locked == 1 &&
             G.Army[0].AI.Selected.Id == G.Army[2].Serial);
    G.Army.RemoveAt(2);
    G.Step();
    G.Step();
    TestTrue(TEXT("Target death runs the acquisition rule again"),
             G.Army[0].AI.Selected.Id == G.Army[1].Serial && G.Army[0].AI.LastRule == 1026 &&
             G.Army[0].AI.Locked == INDEX_NONE);
    const int32 Mage = AICard(G, 1007);
    G.Cards[Mage].Stars = 3;
    AIDuel(G, 1007, 2001, 7);
    G.GMSpawn(0, C + 1, AICard(G, 1001), false);
    G.GMSpawn(0, C + 3, AICard(G, 1001), false);
    G.Army[2].HP = 40;
    G.Step();
    TestTrue(TEXT("Template 1005 directs teleport to lowest HP rather than the farthest ally"),
        G.Army[0].AI.LastRule == 1007 && G.Army[0].Mage.Target == G.Army[2].Serial);

    auto& P = G.Programs[0].Add(1001);
    P.Rules.Add({42, {2}, {3,1}, {{7,2},{FAIRef::Or},{7,1},{FAIRef::And},{3,50}}, {9}, {{1,0},{4}}});
    P.Rules.Add({43, {2}, {}, {}, {}, {{5,5}}});
    if (!TestTrue(TEXT("Custom program validates"), G.AI.Validate(P)))
        return false;
    AIDuel(G, 1001, 2001, 1);
    G.Army[0].GuardReady = G.Tick + BattleTime::Hz;
    G.Step();
    TestTrue(TEXT("A cooling skill falls through to the second action, successful hold starts cooldown"),
             G.Army[0].AI.Last == EAIIntent::Hold && G.Army[0].AI.Cooldowns[0] == G.Tick + BattleTime::Hz);
    G.Step();
    G.Step();
    const auto& Move = G.Army[0].AI;
    TestTrue(TEXT("Next rule moves east in cooldown"), Move.LastRule == 43 &&
             Move.Last == EAIIntent::Move && Move.Plan.Target.Cell == C + 1);
    P.Rules[0].Conditions[0].A = INDEX_NONE;
    TestTrue(TEXT("Empty parameter is a draft"), G.AI.Validate(P) && !P.Rules[0].Complete);
    P.Rules[0].Conditions[0].A = 999;
    TestFalse(TEXT("Out of range option rejected"), G.AI.Validate(P));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIActiveSkillTest, "ZGame.Landscape.AI.ActiveSkills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIActiveSkillTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Setup = [&](int32 Id, int32 Stars, bool Advanced = false)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = G.Gold[1] = 0;
        G.Programs[0].Reset();
        G.Programs[0].Add(Id); // Override the job template, including rule 1012.
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        const int32 Index = AICard(G, Id);
        G.Cards[Index].Stars = Stars;
        G.Cards[Index].Advanced = false;
        if (!G.GMSpawn(0, Cell, Index, Advanced).IsEmpty() ||
            !G.GMSpawn(0, Cell + 1, AICard(G, 1001), false).IsEmpty() ||
            !G.GMSpawn(1, Cell, AICard(G, 2001), false).IsEmpty())
            return false;
        G.Army[1].HP = 10;
        G.Army[2].Cooldown = 100;
        return true;
    };
    auto Rule = [&](int32 Slot, int32 Trigger = 2) -> FAIRule&
    {
        auto& P = G.Programs[0].FindChecked(G.Cards[G.Army[0].Card].Id);
        return P.Rules.Add_GetRef({91, {Trigger}, {}, {}, {}, {{1, Slot}}});
    };
    struct FCase { int32 Id, Stars, Slot; };
    for (const FCase X : {FCase{1001,0,5}, {1004,4,4}, {1004,4,5}, {1004,4,6}, {1007,1,5}, {1007,3,3},
                          {1007,4,6}, {1008,1,1}, {1008,3,3}, {1008,3,5}, {1008,4,6}})
    {
        for (int32 Mode = 0; Mode < 4; ++Mode)
        {
            if (!Setup(X.Id, X.Stars, X.Slot == 6))
                return false;
            auto& U = G.Army[0];
            U.BlizzardReady = 100; // Exercise the other spells independently of blizzard.
            if (X.Id == 1008 && X.Slot == 5)
                G.Fallen.Add({0, AICard(G, 1001), U.Cell, INDEX_NONE, EUnitForm::Base});
            if (Mode == 1)
                Rule(X.Slot).Conditions.Add({1, 10}); // Healthy caster, condition fails.
            if (Mode == 2)
            {
                auto& Attack = Rule(X.Slot);
                Attack.Actions[0] = {3};
                Attack.Target = {9};
            }
            if (Mode == 3)
                Rule(X.Slot);
            if (!G.AI.Validate(G.Programs[0].FindChecked(X.Id)))
                return false;
            G.Step();
            TestTrue(FString::Printf(TEXT("Unit %d slot %d mode %d requires a matching release"), X.Id, X.Slot, Mode),
                     U.SkillSlot == (Mode == 3 ? X.Slot : 0) && (U.AI.Last == EAIIntent::Cast) == (Mode == 3));
        }
    }
    const auto& Angel = G.Cards[AICard(G, 1008)];
    TestTrue(TEXT("Editor and simulation share resurrection replacement and form locks"),
        Angel.CastMode(5, 3) == ECastMode::AI && Angel.CastMode(5, 4) == ECastMode::Unavailable &&
        Angel.CastMode(4, 4) == ECastMode::Automatic && Angel.CastMode(6, 4) == ECastMode::Unavailable &&
        Angel.AdvancedSpec.CastMode(6, 4) == ECastMode::AI);

    // Both "any" and a sustained action choose by unlock tier, even when a lower spell waited longer.
    if (!Setup(1007, 4, true)) return false;
    Rule(0).Modifier = {4, 4};
    auto Choose = [&]() { return FUnitBrain(G, G.Army[0]).Decide().Slot; };
    G.Tick = 10;
    auto& Caster = G.Army[0];
    Caster.Mage.MeteorReady = G.Tick;
    TestEqual(TEXT("Meteor wins on its ready tick"), Choose(), 6);
    Caster.Mage.MeteorReady = 100;
    TestEqual(TEXT("Repeated any chooses teleport over blizzard"), Choose(), 3);
    Caster.Mage.TeleportReady = 100;
    TestEqual(TEXT("Blizzard precedes the innate fireball"), Choose(), 1);
    Caster.BlizzardReady = 100;
    TestEqual(TEXT("Fireball remains available as the last choice"), Choose(), 5);

    if (!Setup(1007, 4, true)) return false;
    Rule(5);
    Rule(0);
    TestEqual(TEXT("A specific release before any stays first"), Choose(), 5);
    G.Army[0].Fireball.ReadyAt = 100;
    TestEqual(TEXT("An unavailable explicit action falls through to any"), Choose(), 6);

    if (!Setup(1007, 1)) return false;
    Rule(1).Conditions.Add({1, 10});
    Rule(0).Conditions.Add({21, 0});
    Rule(1);
    TestEqual(TEXT("Any skips blizzard reserved by a failed condition"), Choose(), 5);
    G.Army[0].Fireball.ReadyAt = 100;
    TestEqual(TEXT("A later explicit blizzard still works"), Choose(), 1);
    TestEqual(TEXT("An empty any falls through to the next rule"), G.Army[0].AI.Current, 2);
    G.ReplayRules = EReplayRules::Hand120Building59;
    TestEqual(TEXT("Older ranked replays still allow any to cast blizzard"), Choose(), 1);
    TestEqual(TEXT("The historical any rule wins"), G.Army[0].AI.Current, 1);

    // A manual blizzard above "any" must stay manual, even with a valid nearby target.
    for (bool Enabled : {false, true})
    {
        if (!Setup(1007, 1)) return false;
        auto& Blizzard = Rule(1);
        Blizzard.Modifier = {FAIRef::Command};
        Blizzard.CommandName = TEXT("暴风雪");
        Blizzard.Conditions.Add({28, 0, 1});
        Blizzard.Target = {3};
        if (Enabled) G.ActiveCommands[0].Add(Blizzard.CommandName);
        Rule(0).Conditions.Add({21, 0});
        G.Step();
        const auto& Mage = G.Army[0];
        TestEqual(TEXT("Only an enabled command starts blizzard, otherwise any casts fireball"),
                  Mage.SkillSlot, Enabled ? 1 : 5);
        TestEqual(TEXT("Only the explicit command spends the blizzard cooldown"), Mage.BlizzardReady > 0, Enabled);
    }

    if (!Setup(1007, 1)) return false;
    auto& CommandRule = Rule(1);
    CommandRule.Modifier = {FAIRef::Command};
    CommandRule.CommandName = TEXT("暴风雪");
    CommandRule.Conditions.Add({1, 10});
    Rule(0);
    TestEqual(TEXT("A disabled command reserves blizzard"), Choose(), 5);
    G.ReplayRules = EReplayRules::Hand124Building63;
    TestEqual(TEXT("A historical ordinary rule could use the closed command's skill"), Choose(), 1);
    G.ReplayRules = EReplayRules::Current;
    G.ActiveCommands[0].Add(TEXT("暴风雪"));
    TestEqual(TEXT("A failed command still reserves blizzard"), Choose(), 5);
    G.ActiveCommands[0].Reset();
    auto& Other = Rule(0);
    Other.Modifier = {FAIRef::Command};
    Other.CommandName = TEXT("支援");
    G.ActiveCommands[0].Add(Other.CommandName);
    TestEqual(TEXT("A different command's any also skips blizzard"), Choose(), 5);
    TestEqual(TEXT("The enabled command above the ordinary pass won"), G.Army[0].AI.Current, 2);
    G.Army[0].Fireball.ReadyAt = 100;
    Rule(1);
    TestEqual(TEXT("A later explicit cast still works across commands"), Choose(), 1);
    TestEqual(TEXT("All intervening any actions fall through"), G.Army[0].AI.Current, 3);
    G.ActiveCommands[0].Reset();

    if (!Setup(1007, 1)) return false;
    Rule(1);
    auto& AnyCommand = Rule(0);
    AnyCommand.Modifier = {FAIRef::Command};
    AnyCommand.CommandName = TEXT("支援");
    G.ActiveCommands[0].Add(AnyCommand.CommandName);
    TestEqual(TEXT("An earlier ordinary release reserves its slot even when the command runs first"), Choose(), 5);
    G.ActiveCommands[0].Reset();

    if (!Setup(1007, 4, true)) return false;
    auto& First = Rule(6);
    First.Actions.Add({1, 3});
    First.Conditions.Add({1, 10});
    Rule(1).Conditions.Add({1, 10});
    Rule(0).Modifier = {4, 2};
    TestEqual(TEXT("Any skips directed casts in every earlier rule and action"), Choose(), 5);
    G.Army[0].Fireball.ReadyAt = 100;
    TestEqual(TEXT("Repeated any waits when only reserved slots are ready"),
              FUnitBrain(G, G.Army[0]).Decide().Kind, EAIIntent::Hold);

    if (!Setup(1007, 1)) return false;
    Rule(1).Conditions.Add({1, 10});
    Rule(0);
    auto& Rules = G.Programs[0].FindChecked(1007).Rules;
    Rules.Swap(0, 1);
    TestEqual(TEXT("An explicit cast below any does not reserve its slot"), Choose(), 1);
    Rules.Swap(0, 1);
    Rules[0].Actions[0] = {2, 1};
    TestEqual(TEXT("A failed mute does not reserve a slot"), Choose(), 1);

    if (!Setup(1007, 4, true)) return false;
    auto& Targeted = Rule(0);
    Targeted.Target = {FAIRef::NearestEnemyUnit};
    Targeted.Modifier = {4, 2};
    G.Army[0].Mage.MeteorReady = 100;
    TestEqual(TEXT("Teleport cannot satisfy an enemy selector"), Choose(), 1);
    G.Army[0].BlizzardReady = 100;
    TestEqual(TEXT("The repeated action still needs a valid target for the new spell"), Choose(), 5);
    if (!Setup(1007, 4, true)) return false;
    G.ReplayRules = EReplayRules::Hand119Building58;
    Rule(0);
    G.Army[0].Mage.MeteorReady = 1;
    G.Tick = 2;
    TestEqual(TEXT("Earlier recordings keep longest-ready blizzard"), Choose(), 1);

    for (int32 Mode : {0, 1, 2})
    {
        if (!Setup(1008, 4, true)) return false;
        auto& CastRule = Rule(Mode == 1 ? 3 : 0);
        CastRule.Conditions.Add({21, 0});
        if (Mode == 2) CastRule.Target = {FAIRef::NearestEnemyUnit};
        Rule(1); // Must not preempt a successful first action.
        G.Fallen.Add({0, AICard(G, 1001), G.Army[0].Cell, INDEX_NONE, EUnitForm::Base});
        if (Mode == 0)
            TestEqual(TEXT("Sword outranks automatic mass revival"), Choose(), 6);
        G.Army[0].Angel.ReadyAt[6] = 100;
        G.Step();
        TestEqual(TEXT("Any yields to mass revival, a specified slot or enemy selector still directs light"),
            G.Army[0].SkillSlot, Mode == 0 ? 4 : 3);
    }

    for (int32 Slot : {0, 5})
    {
        if (!Setup(2007, 4)) return false;
        Rule(Slot);
        G.Army[0].HP = 10;
        G.Army[1].Cell = G.Army[0].Cell;
        G.Fallen.Add({0, AICard(G, 1001), G.Army[0].Cell, INDEX_NONE, EUnitForm::Base});
        G.Step();
        TestEqual(TEXT("Pact precedes fear and army unless army is explicitly requested"),
            G.Army[0].SkillSlot, Slot ? 5 : 4);
    }

    // Change only the in-memory exported flags, then use the production loaders.
    auto Row = [&](int32 Id)
    {
        for (const auto& V : G.Data->GetArrayField(TEXT("units")))
            if (V->AsObject()->GetIntegerField(TEXT("id")) == Id)
                return V->AsObject();
        return FRow{};
    };
    const auto Mage = Row(1007);
    auto& Storm = G.Cards[AICard(G, 1007)].Blizzard;
    for (bool Active : {false, true})
    {
        for (const auto& V : Mage->GetObjectField(TEXT("mage"))->GetArrayField(TEXT("slots")))
            if (V->AsObject()->GetIntegerField(TEXT("id")) == 3035)
                V->AsObject()->SetBoolField(TEXT("active"), Active);
        if (!Storm.Load(Mage))
            return false;
        for (int32 Slot : {-1, 5, Storm.Slot, 0})
        {
            if (!Setup(1007, Storm.Slot))
                return false;
            if (Slot >= 0)
                Rule(Slot);
            G.Step();
            const int32 Expected = Slot == 5 ? 5 : Active && Slot < 0 ? 0 : Storm.Slot;
            TestEqual(TEXT("Blizzard checks its flag and selected slot"), G.Army[0].SkillSlot, Expected);
            TestEqual(TEXT("Automatic blizzard stays outside the AI list"),
                      G.Army[0].AI.Last == EAIIntent::Cast, Slot == 5 || (Active && Slot >= 0));
        }
    }
    const auto Bomber = Row(1005);
    const auto Adv = Bomber->GetObjectField(TEXT("advStats"));
    auto& Card = G.Cards[AICard(G, 1005)];
    for (const auto& Config : {Bomber, Adv})
    {
        const auto Flags = Config->GetObjectField(TEXT("bomber"));
        Flags->SetBoolField(TEXT("blastActive"), true);
        Flags->SetBoolField(TEXT("blast4Active"), true);
        Flags->SetBoolField(TEXT("deathBlastActive"), Config == Adv);
    }
    if (!Card.Bomber.Load(Bomber) || !Card.AdvancedSpec.Bomber.Load(Adv))
        return false;
    for (int32 Stars : {1, 4})
        for (int32 Slot : {-1, 4, 5, 0})
        {
            if (!Setup(1005, Stars))
                return false;
            // GM placement spreads same-cell units beyond the blast trigger.
            G.Army[2].Feet = G.Army[0].Feet + FIntPoint(0, G.BodyRadius(G.Army[0]) + G.BodyRadius(G.Army[2]));
            if (Slot >= 0)
                Rule(Slot);
            G.Step();
            TestEqual(TEXT("Use the current star's blast only"), G.Army[0].Bomber.BlastAt >= 0,
                      Slot == 0 || Slot == (Stars == 4 ? 4 : 5));
        }
    for (int32 Trigger : {2, 3})
    {
        if (!Setup(1005, 4, true))
            return false;
        Rule(6, Trigger);
        G.Army[0].HP = 1;
        G.Army[0].Bomber.DecayAt = 1;
        G.Step();
        TestEqual(TEXT("Active death blast requires a death release, exactly once"), G.TerminalAttacks.Num(), int32(Trigger == 3));
    }
    auto& Rider = G.Cards[AICard(G, 1006)];
    const auto Cavalry = Row(1006);
    Cavalry->GetObjectField(TEXT("charge"))->SetBoolField(TEXT("active"), true);
    if (!Rider.LoadCavalry(Cavalry))
        return false;
    for (bool Directed : {false, true})
    {
        if (!Setup(1006, 1))
            return false;
        G.Army.SetNum(1); // Keep the route clear for the final charge step.
        auto& U = G.Army[0];
        U.PathGoal = G.Castle[1];
        U.ChargeTicks = Rider.ChargeMs / BattleTime::Ms - 1;
        if (Directed)
            Rule(5);
        G.Step();
        TestTrue(TEXT("Movement alone cannot activate a directed charge"),
                 U.Walking && Rider.Charged(U.ChargeTicks) == Directed && (U.SkillSlot == 5) == Directed);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAICopyRuleTest, "ZGame.Landscape.AI.CopyRule",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAICopyRuleTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Limit = FAIEditor::RuleLimit();
    AddInfo(FString::Printf(TEXT("AI rule limit = %d"), Limit));

    // Build a full chain via the editor. Only the last row can match a living unit.
    FAIEditor Chain;
    FAIProgram Initial;
    Initial.Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    Chain.Load(Initial, TEXT("待命"));
    for (int32 I = 1; I < Limit; ++I)
        Chain.Edit(I == 1 ? EAIEdit::Add : EAIEdit::CopyRule, I-1, G.AI);
    const int32 History = Chain.Undo.Num();
    Chain.Edit(EAIEdit::CopyRule, 0, G.AI);
    Chain.Edit(EAIEdit::Add, 0, G.AI);
    if (!TestTrue(TEXT("Add and copy share the configured limit and ignore overflow"),
        Chain.Draft.Rules.Num() == Limit && Chain.Rule == Limit-1 && Chain.Undo.Num() == History))
        return false;
    Chain.Edit(EAIEdit::MoveTo, (Limit-1) * FAIProgram::MaxRules, G.AI);
    TestEqual(TEXT("Move last rule to the front"), Chain.Rule, 0);
    if (Limit > 1) Chain.Edit(EAIEdit::Undo, 0, G.AI);
    for (int32 I = 0; I < Limit-1; ++I)
        Chain.Draft.Rules[I].Trigger = {3};
    Chain.Library.Chips.Add({TEXT("unit-1001"), Chain.Name, Chain.Draft});
    Chain.Library.Equipped.Add(1001, TEXT("unit-1001"));
    // A library authored with a higher setting remains readable.
    FAIProgram Longer;
    Longer.Rules.Init(Initial.Rules[0], FAIProgram::MaxRules);
    Chain.Library.Templates.Add({TEXT("t1"), Chain.Name, Longer});
    FAILibrary Saved;
    if (!TestTrue(TEXT("Reload the full plan and a longer template"), Saved.Decode(G.AI, Chain.Library.Encode(G.AI)) &&
        Saved.Templates.Num() == 1 && Saved.Templates[0].Program.Rules.Num() == FAIProgram::MaxRules &&
        Saved.Chips.Num() == 1 && Saved.Chips[0].Program.Rules.Num() == Limit))
        return false;
    Saved.Apply(G);
    AIDuel(G, 1001, 2001, 1);
    if (G.Army.Num() != 2) return false;
    FUnitBrain(G, G.Army[0]).Decide();
    TestEqual(TEXT("Battle reaches the last saved rule"), G.Army[0].AI.LastRule, Limit);

    if (Limit < 5) return true; // The following fixture needs room for two copies.
    FAIProgram Source;
    Source.Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    Source.Rules.Add({2, {5,2}, {FAIRef::Command}, {{1,50},{FAIRef::Or},{28,0,1}}, {6,25}, {{1,0},{3}}, true, TEXT("冲锋")});
    Source.Rules.Add({3, {2}, {}, {}, {10}, {{3}}, false});
    FAIEditor Copies;
    Copies.Load(Source, TEXT("冲锋"), INDEX_NONE, 1);
    auto Edit = [&](EAIEdit Op, int32 Value = 0) { Copies.Edit(Op, Value, G.AI); };
    const auto& Lines = Copies.Draft.Rules;
    Edit(EAIEdit::Fold);
    Edit(EAIEdit::CopyRule, INDEX_NONE);
    TestTrue(TEXT("Invalid copy leaves the draft alone"), Copies.Folded && !Copies.Dirty && Copies.Undo.IsEmpty());
    Edit(EAIEdit::CopyRule, 1);
    if (!TestTrue(TEXT("Copy the tapped row, expand its neighbor and detach from the template"),
        Lines.Num() == 4 && Copies.Rule == 2 && !Copies.Folded && Copies.Reveal && Copies.Dirty && Copies.TemplateIndex == INDEX_NONE))
        return false;
    const auto& From = Source.Rules[1];
    TestTrue(TEXT("Copy preserves command, parameters, joins, action order and the following rule"),
        Lines[2].Id == 3 && Lines[2].Complete && Lines[2].Trigger == From.Trigger && Lines[2].Modifier == From.Modifier &&
        Lines[2].CommandName == From.CommandName && Lines[2].Conditions == From.Conditions && Lines[2].Target == From.Target &&
        Lines[2].Actions == From.Actions && Lines[3].Id == 4 && Lines[3].Target == Source.Rules[2].Target);
    Edit(EAIEdit::Join, 1);
    TestTrue(TEXT("Editing the copy leaves the source intact"),
        Lines[1].Conditions == From.Conditions && Lines[2].Conditions[1].Id == FAIRef::And);
    Edit(EAIEdit::Undo);
    Edit(EAIEdit::Undo);
    TestTrue(TEXT("Undo copy restores selection and template"), Lines.Num() == 3 && Copies.Rule == 0 &&
        !Copies.Dirty && Copies.TemplateIndex == 1);
    Edit(EAIEdit::Redo);
    Edit(EAIEdit::CopyRule, 3);
    TestTrue(TEXT("Copying the last rule preserves missing parameters"),
        Lines.Num() == 5 && Copies.Rule == 4 && !Lines[4].Complete && Lines[4].Target == FAIRef{10});
    Copies.Library.Templates.Add({TEXT("t1"), Copies.Name, Copies.Draft});
    TestTrue(TEXT("Copied rules survive save and reload"), Saved.Decode(G.AI, Copies.Library.Encode(G.AI)) &&
        Saved.Templates.Num() == 1 && Saved.Templates[0].Program.Rules.Num() == 5 &&
        Saved.Templates[0].Program.Rules[2].CommandName == From.CommandName && !Saved.Templates[0].Program.Rules.Last().Complete);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIEditorTest, "ZGame.Landscape.AI.Editor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIEditorTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    FAIEditor UI;
    UI.Load(G.AI.Templates.FindChecked(1007), G.AI.Titles.FindChecked(1007));
    const auto Groups = UI.Sections(G.AI);
    TestTrue(TEXT("Seven condition sections from ZAIR, including AND and OR"), Groups.Num() == 7 &&
        Groups[0].Group == 1 && Groups[0].Ids.Num() == 6 && Groups[1].Group == 2 &&
        Groups[1].Ids.Num() == 4 && Groups.Last().Group == FAIRef::And && Groups.Last().Ids.Num() == 2);
    UI.Edit(EAIEdit::Group, 1, G.AI);
    UI.Query = TEXT("低于");
    const auto Filtered = UI.Sections(G.AI);
    TestTrue(TEXT("Only low-health instructions"), Filtered.Num() == 1 && Filtered[0].Ids.Num() == 2);
    UI.Edit(EAIEdit::Tab, int32(EAIBlock::Action), G.AI);
    UI.Edit(EAIEdit::Group, 2, G.AI);
    UI.Edit(EAIEdit::Subgroup, 102, G.AI);
    const auto Far = UI.Sections(G.AI);
    TestTrue(TEXT("Farthest actions and query reset"), UI.Query.IsEmpty() && Far.Num() == 1 && Far[0].Ids.Num() == 7);
    UI.Edit(EAIEdit::Tab, int32(EAIBlock::Condition), G.AI);
    TestEqual(TEXT("Adjacent conditions expand to AND"), UI.Draft.Rules[0].Conditions.Num(), 3);
    UI.Edit(EAIEdit::Join, 1, G.AI);
    UI.Edit(EAIEdit::Socket, 65, G.AI);
    UI.Edit(EAIEdit::Install, 4, G.AI);
    TestEqual(TEXT("System title survives editing"), UI.Name, G.AI.Titles.FindChecked(1007));
    UI.Library.Chips.Add({TEXT("c1"), TEXT("回防芯片"), UI.Draft});
    UI.Library.Equipped.Add(2001, TEXT("c1"));
    UI.Library.Sequence = 1;
    FAILibrary Saved;
    if (!TestTrue(TEXT("Read and validate editor JSON"), Saved.Decode(G.AI, UI.Library.Encode(G.AI))))
        return false;
    Saved.Apply(G);
    const int32 Card = AICard(G, 2001);
    TestTrue(TEXT("Per-side, per-career assignment"), G.ProgramFor(1, Card).TemplateId == 1002 &&
        G.ProgramFor(0, Card).Rules[0].Conditions[1].Id == FAIRef::Or && G.ProgramFor(0, Card).Rules[0].Actions.Num() == 2);
    TestFalse(TEXT("Bad save rejected"), Saved.Decode(G.AI, TEXT("{}")));
    FAIEditor Drafts;
    Drafts.Load(UI.Draft, TEXT("回防"), INDEX_NONE, 1);
    Drafts.Edit(EAIEdit::Add, 0, G.AI);
    Drafts.ForgetTemplate(0, true);
    Drafts.Restore(false);
    TestTrue(TEXT("Undo follows the original template after deleting an earlier entry"),
        Drafts.TemplateIndex == 0 && Drafts.Name == TEXT("回防"));
    Drafts.Restore(true);
    Drafts.ForgetTemplate(0, false);
    Drafts.Restore(false);
    TestTrue(TEXT("Undo keeps the name without selecting a replaced template"),
        Drafts.TemplateIndex == INDEX_NONE && Drafts.Name == TEXT("回防"));

    G.Start(G.MapFor(false), 312);
    const int32 Seed = G.Random.GetCurrentSeed();
    for (int32 I = 0; I < 11; ++I)
    {
        const int32 Pick = I == 0 ? Card : AICard(G, 1004);
        UI.Load(G.AI.Default(G.Cards[Pick].JobId), UI.Title(G, Pick));
        if (!TestTrue(*FString::Printf(TEXT("Sandbox preset %d"), I + 1), UI.Simulate(G, Pick, I)))
            return false;
        for (int32 Tick = 0; Tick < UI.Duration && !UI.Paused; ++Tick)
            UI.Advance();
        TestTrue(TEXT("Focus rule used"), UI.Matches.ContainsByPredicate([](int32 Count) { return Count > 0; }));
    }
    TestTrue(TEXT("Preview cannot modify the live battle"), G.Army.IsEmpty() && G.Tick == -BattleTime::Countdown &&
             G.Random.GetCurrentSeed() == Seed && G.ProgramFor(0, Card).Rules[0].Actions.Num() == 2);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIStateTest, "ZGame.Landscape.AI.State",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIStateTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 C = AIDuel(G, 1001, 2001, 1);
    auto& Program = G.Programs[0].Add(1001);
    Program.Rules.Add({1, {1}, {4, 2}, {}, {}, {{4}}});
    Program.Rules.Add({2, {5, 1}, {2, 1}, {}, {}, {{4}}});
    Program.Rules.Add({3, {2}, {}, {}, {}, {{2, 0}}});
    if (!G.AI.Validate(Program))
        return false;
    for (int32 I = 1; I <= 2 * BattleTime::Hz + 2; ++I)
    {
        G.Step();
        TestEqual(TEXT("AI cadence"), G.Army[0].AI.Decisions, (I + 1) / 2);
        TestEqual(TEXT("Birth, repeat, elapsed trigger and duration lock"),
            G.Army[0].AI.LastRule, I <= 4 ? 1 : I > BattleTime::Hz && I <= 2 * BattleTime::Hz ? 2 : 3);
    }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        G.Programs[Side].Add(Side ? 2001 : 1001).Rules.Add({4, {2}, {}, {}, {}, {{5,5}}});
        G.AI.Validate(G.Programs[Side].FindChecked(Side ? 2001 : 1001));
    }
    AIDuel(G, 1001, 2001, 4);
    G.Step();
    TestTrue(TEXT("Directional orders mirror for side one"), G.Army[0].Next == C + 1 && G.Army[1].Next == C + 3);
    G.Programs[1].Reset();
    auto& Blocked = G.Programs[0].Add(1001);
    Blocked.Rules.Add({5, {2}, {1}, {}, {9}, {{3},{4}}});
    AIDuel(G, 1001, 2001, 1);
    auto& Self = G.Army[0];
    auto Order = FUnitBrain(G,Self).Decide();
    TestTrue(TEXT("First socket reserves a reachable attack"), Order.Step == C + 1 && Self.AI.Locked == 0);
    G.Tiles[C+1].Count[0] = 5;
    Order = FUnitBrain(G,Self).Decide();
    TestTrue(TEXT("Blocked attack continues at the next action slot"),
             Self.AI.Action == 1 && Order.Kind == EAIIntent::Hold);
    G.Programs[0].Reset();
    AIDuel(G,1007,2001,1);
    auto& Death = G.Programs[0].Add(1007);
    Death.Rules.Add({6, {3}, {}, {{2}}, {9}, {{1,5}}});
    if (!G.AI.Validate(Death))
        return false;
    G.Army[0].HP = 1;
    G.Army[0].BlizzardReady = 100;
    G.Step();
    TestTrue(TEXT("Death rule cannot fire while alive"), G.Fireballs.IsEmpty());
    G.Army[0].HP = 0;
    G.Step();
    TestTrue(TEXT("Death cast keeps the original owner and target cell"),
        G.Fireballs.Num() == 1 && G.Fireballs[0].Owner.Serial == 0 && G.Fireballs[0].TargetCell == C + 1);
    G.Step();
    TestEqual(TEXT("No repeated death casts"), G.Fireballs.Num(), 1);
    return true;
}
#endif
