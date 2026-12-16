#include "ZMarch.h"
#include "ZAIEditor.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
using namespace ZGame;
int32 AICard(const FBattle& G, int32 Id)
{
    return G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
}
int32 AIDuel(FBattle& G, int32 Left, int32 Right, int32 Gap)
{
    G.Start(G.MapFor(false), 312);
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAIEngagementTest, "ZGame.Landscape.AI.Engagement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAIEngagementTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    for (int32 Reverse : {0, 1})
    {
        const int32 C = AIDuel(G, 1001, 2001, 1);
        if (Reverse)
            G.Army.Swap(0, 1);
        auto& Mover = G.Army[0];
        auto& Defender = G.Army[1];
        G.Step();
        TestTrue(TEXT("Only the first melee soldier commits to a crossing"),
            Mover.Next == Defender.Cell && Defender.Next < 0 && Defender.AI.LastRule == 1004);
        const float HP = Mover.HP;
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
    TestTrue(TEXT("Reject bad CRC without losing templates"), !G.AI.Decode(Data) && G.AI.Templates.Num() == 7);
    const int32 Templates[] = {1002,1001,1004,1005,1007,1006,1003,1002,1005};
    for (int32 I = 0; I < 9; ++I)
        TestEqual(TEXT("Cocos career bindings"), G.AI.Default(I + 1).TemplateId, Templates[I]);
    const int32 C = AIDuel(G, 1003, 2001, 1);
    G.GMSpawn(1, C + 2, AICard(G, 2001), false);
    G.Army[2].HP = 30;
    G.Step();
    TestTrue(TEXT("Lowest life before nearest"), G.Army[0].AI.LastRule == 1002 &&
             G.Army[0].AI.Selected.Id == G.Army[2].Serial && G.Army[2].HP < 30);
    G.Army[1].HP = 5;
    G.Step();
    TestEqual(TEXT("No intervening policy scan"), G.Army[0].AI.Decisions, 1);
    G.Step();
    TestTrue(TEXT("Selection survives cooldown"), G.Army[0].AI.LastRule == 1001 && G.Army[0].AI.Locked >= 0);
    G.Army.RemoveAt(2);
    G.Step();
    G.Step();
    TestTrue(TEXT("Target death releases lock"), G.Army[0].AI.Selected.Id == G.Army[1].Serial && G.Army[0].AI.Locked < 0);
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
    G.Step();
    TestTrue(TEXT("No skill falls through to second action, successful hold starts cooldown"),
             G.Army[0].AI.Last == EAIIntent::Hold && G.Army[0].AI.Cooldowns[0] == G.Tick + BattleTime::Hz);
    G.Step();
    G.Step();
    TestTrue(TEXT("Next rule runs in cooldown"), G.Army[0].AI.LastRule == 43 && G.Army[0].Next == C + 1);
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
    for (const FCase X : {FCase{1004,4,4}, {1004,4,5}, {1004,4,6}, {1007,1,5}, {1007,3,3},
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
        auto& U = G.Army[0];
        U.Next = U.Cell + 1;
        ++G.Tiles[U.Next].Count[0];
        U.ChargeTicks = Rider.ChargeMs / BattleTime::Ms - 1;
        if (Directed)
            Rule(5);
        G.Step();
        TestTrue(TEXT("Movement alone cannot activate a directed charge"),
                 U.Progress > 0 && Rider.Charged(U.ChargeTicks) == Directed && (U.SkillSlot == 5) == Directed);
    }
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
