#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "ZGhostVisual.h"

using namespace ZGame;

// Two adjacent cells, real AI and real impact timing. The second volley isolates the fire from the seal.
void AZBattleHUD::CheckGhostFX()
{
    const bool Advanced = FParse::Param(FCommandLine::Get(), TEXT("ZWraith"));
    if (!TestStep)
    {
        const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Tick = 0;
        Game.Army.Reset();
        for (int32 Cell : Game.Castle)
            Game.Tiles[Cell].Cooldown = 30;
        for (int32 Side : {0,1})
        {
            const int32 Id = Side ? 1001 : 2003;
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            const int32 Cell = Center - 1 + Side;
            Game.Tiles[Cell].Terrain = 0;
            if (Card < 0 || !Game.GMSpawn(Side, Cell, Card, Advanced && !Side).IsEmpty() ||
                Game.Army.Last().Cell != Cell)
            {
                UE_LOG(LogTemp, Error, TEXT("Ghost preview needs two open cells on map 101"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[Card].Stars = 4;
            Game.Cards[Card].Speed = Game.Cards[Card].AdvancedSpec.Speed = 0;
        }
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZGhostHUD"));
        Table->Zoom = Mobile ? 2.25f : 2.7f;
        const auto Mid = (Table->Centers[Center] + Table->Centers[Center-1]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    if (Frame == 54)
        Game.Army[0].Cooldown = 30;
    if (Frame == 69 && Advanced)
    {
        Game.Army[0].HP = 1;
        Game.Cast(2, 1);
    }
    SamplePreview(Frame);
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame == 7 || Frame == 13 || Frame == 19 || Frame == 26 || Frame == 43 || Frame == 73 || Frame == 79 ||
         Frame == 85 || Frame == 88 || Frame == 94 ||
         FParse::Param(FCommandLine::Get(), TEXT("ZGhostSequence"))))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Ghost%s-%03d.png"),
            Advanced ? TEXT("Advanced") : TEXT("Base"), Frame), true, false);
    if (Frame == 100)
    {
        if (Advanced && (Game.Army.Num() != 1 || Game.Army[0].PossessedAt < 0))
            UE_LOG(LogTemp, Error, TEXT("Ghost preview failed possession"));
        UE_LOG(LogTemp, Display, TEXT("Ghost preview complete. Advanced %d"), Advanced);
        TestStep = INDEX_NONE;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostVisualTest, "ZGame.Landscape.Ghost.Visual",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostVisualTest::RunTest(const FString&)
{
    // The death contact may be delayed. A seal on the same body must never start the possession pulse.
    const TArray<FSpiritLink> Links{{170, 4, 8, 0, 1, false}, {375, 7, 8, 2, 1, true}, {375, 7, 9, 2, 1, false}};
    auto Flash = [&](int32 Ms, int32 Target)
    {
        FSurface Ink, Glow;
        const FGhostPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, 375 + Ms, false};
        return FX.PossessionFlash(Target, Links);
    };
    TestTrue(TEXT("Purple flash is confined to the possessed soldier after arrival"),
        Flash(300, 8) == 0 && Flash(479, 8) == 0 && Flash(535, 8) == 1 &&
        Flash(535, 7) == 0 && Flash(535, 9) == 0);
    TestTrue(TEXT("The pulse fades completely before the link expires"),
        Flash(600, 8) > Flash(710, 8) && Flash(710, 8) > 0 && Flash(849, 8) == 0);
    // Every strip must connect to itself even when embers are interleaved in the glow batch.
    for (bool Mobile : {false, true})
        for (int32 Age : {-1, 48, 170, 340, 477, 565, 710, 849, 850})
        {
            FSurface Ink, Glow;
            const FGhostPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, Age, Mobile};
            FX.Link(FVector::ZeroVector, FVector(0, Mobile ? -160 : 160, -20), .78f, {0, 1, 2, 3, 4, true});
            if (!TestTrue(TEXT("Possession fades out on time"), Ink.P.IsEmpty() == (Age < 0 || Age >= 850)))
                return false;
            for (const auto* S : {&Ink, &Glow})
                if (S->P.Num() != S->Colors.Num() || S->P.ContainsByPredicate([](FVector P) { return P.ContainsNaN(); }) ||
                    S->Indices.ContainsByPredicate([&](int32 I) { return !S->P.IsValidIndex(I); }))
                    return false;
        }
    FBattle G;
    if (!G.Load())
        return false;
    const auto* Card = G.Cards.FindByPredicate([](const FCard& C) { return C.Id == 2003; });
    if (!Card)
        return false;
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        const auto& C = Card->Spec(Form);
        if (!TestEqual(TEXT("Every windup pose has a hand socket"), C.GhostSockets.Num(),
                       Form == EUnitForm::Advanced ? 7 : 6))
            return false;
        FImpact E{0, 0, 1, 12, false};
        E.Projectile = EAttackProjectile::GhostFire;
        E.SourceForm = Form;
        E.DelayMs = C.ImpactMs + E.FlightMs();
        E.SoulDrain = true;
        for (bool Flip : {false,true})
            for (int32 Ms : {0, C.ImpactMs, C.ImpactMs + 100, E.ContactMs(), E.ContactMs() + 450, E.ContactMs() + 700})
            {
                FSurface Ink, Glow;
                const FGhostPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, Ms, Flip};
                FX.Shot(FVector::ZeroVector, FVector(0, Flip ? -160 : 160, -20), 1, Flip, C, E, true);
                TestTrue(TEXT("Charge, fire, burst and drain have finite duration"),
                         Ink.P.IsEmpty() == (Ms == E.ContactMs() + 700) && Ink.P.Num() == Ink.Colors.Num());
                if (Ms == C.ImpactMs && !Ink.P.IsEmpty())
                    TestTrue(TEXT("Mirrored release is in front of the hands"), Ink.P[0].Y * (Flip ? -1 : 1) > 0);
            }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBasicAttackTest, "ZGame.Landscape.BasicAttack",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBasicAttackTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Ghost = Find(2003), Angel = Find(1008), Bird = Find(2004);
    if (Ghost < 0 || Angel < 0 || Bird < 0)
        return false;
    const auto& Sonic = G.Cards[Bird].StarSkills[3];
    TestTrue(TEXT("Attack tip and sonic link share the play rule"), Sonic.Links.Num() == 1 &&
             Sonic.Links[0].Title == G.MagicAttackTip.Name && Sonic.Links[0].Body == G.MagicAttackTip.Detail);
    G.Tick = 1;
    const FSoldier Target{1, Ghost, 0, INDEX_NONE, 100};
    for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        for (int32 Id : {1001, 1004, 1005, 1007, 1008, 2003, 2006})
        {
            const int32 Card = Find(Id);
            if (Card < 0) return false;
            FSoldier Unit{0, Card, 0, INDEX_NONE, 100};
            Unit.Form = Form;
            const auto Expected = Id == 1005 ? EDamageKind::Siege :
                Id == 1001 || Id == 1008 ? EDamageKind::Physical : EDamageKind::Magic;
            TestTrue(TEXT("Both forms inherit the table attack"), G.AttackKind(Unit) == Expected);
            TestEqual(TEXT("Typed targeting follows the attack"), G.CanAttack(Unit, Target), Expected != EDamageKind::Physical);
        }
        FSoldier Unit{0, Bird, 0, INDEX_NONE, 100};
        Unit.Form = Form;
        G.Cards[Bird].Stars = 4;
        for (int32 Stars : {0, 3, 4})
        {
            Unit.HandStars = Stars;
            TestEqual(TEXT("Only a four-star hand unlocks sonic"), G.CanAttack(Unit, Target), Stars == 4);
        }
    }
    FSoldier Seraph{0, Angel, 0, INDEX_NONE, 100};
    Seraph.Form = EUnitForm::Advanced;
    Seraph.Angel.SwordUntil = 2;
    TestTrue(TEXT("Active sword can hit ghosts"), G.CanAttack(Seraph, Target));
    G.Tick = Seraph.Angel.SwordUntil;
    TestFalse(TEXT("Sword expires on its end tick"), G.CanAttack(Seraph, Target));
    G.Cards[Angel].AdvancedSpec.AttackType = EDamageKind::Magic;
    TestTrue(TEXT("Expiry restores the configured type"), G.CanAttack(Seraph, Target));

    // Isolate type from the unit's skills. The current siege unit uses a blast instead of a swing.
    const int32 Guard = Find(1001);
    if (Guard < 0) return false;
    for (const auto Kind : {EDamageKind::Physical, EDamageKind::Magic, EDamageKind::Siege})
    {
        auto& C = G.Cards[Guard];
        C.AttackType = Kind;
        C.Crit = 0;
        C.Defense = 5;
        C.Attack = 40;
        for (bool Building : {false, true})
        {
            G.Start(G.MapFor(false), 312);
            G.Tick = 0;
            G.RedAuto = false;
            for (int32 Side : {0, 1})
            {
                G.Programs[Side].Add(1001, FAIProgram{});
                G.Tiles[G.Castle[Side]].Cooldown = 30;
            }
            const int32 Keep = G.Castle[1], Cell = G.Tiles[Keep].Adjacent[0];
            G.Tiles[Cell].Terrain = 0;
            if (!G.GMSpawn(0, Cell, Guard, false).IsEmpty()) return false;
            G.Army[0].HandStars = 0;
            if (!Building)
            {
                if (!G.GMSpawn(1, Cell, Guard, false).IsEmpty()) return false;
                G.Army[1].HandStars = 0;
                G.Army[1].Cooldown = 30;
            }
            const FFixed Power = G.EffectiveAttack(G.Army[0]);
            const FFixed Before = Building ? G.Tiles[Keep].HP : G.Army[1].HP;
            const FFixed Damage = Building
                ? Power * (Kind == EDamageKind::Siege ? 2.f : Kind == EDamageKind::Magic ? .5f : 1.f)
                : Kind == EDamageKind::Siege ? Power * .5f : Power - (Kind == EDamageKind::Magic ? 4.f : 5.f);
            G.Step();
            TestFixedEqual(*this, TEXT("Basic hit applies the target multiplier once"),
                      Before - (Building ? G.Tiles[Keep].HP : G.Army[1].HP), Damage, .001f);
            TestFixedEqual(*this, TEXT("Damage report agrees with HP loss"), G.Reports[0][Guard].Damage, Damage, .001f);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostSkillsTest, "ZGame.Landscape.Ghost.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostSkillsTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Spirit = Find(2003), Guard = Find(1001), Priest = Find(1004), Mage = Find(1007), Bomb = Find(1005), Oni = Find(2010);
    if (Spirit < 0 || Guard < 0 || Priest < 0 || Mage < 0 || Bomb < 0 || Oni < 0)
        return false;
    int32 At;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 723);
        G.Tick = 0;
        G.RedAuto = false;
        At = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        for (int32 S : {0, 1})
        {
            G.Programs[S].Reset();
            G.Tiles[G.Castle[S]].Cooldown = 30;
        }
        for (auto& C : G.Cards)
        {
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Crit = C.AdvancedSpec.Crit = 0;
        }
        G.Cards[Spirit].Stars = Stars;
        G.Cards[Spirit].Advanced = false;
    };
    auto Add = [&](int32 Card, int32 Side, int32 Offset = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("GM spawn on the requested tile"), G.GMSpawn(Side, At + Offset, Card, Advanced).IsEmpty() &&
                 G.Army.Last().Cell == At + Offset);
        G.Army.Last().Cooldown = 30;
        return G.Army.Last();
    };
    auto NextDecision = [&]()
    {
        const int32 Next = G.Tick + BattleTime::DecisionPeriod;
        while (G.Tick < Next && G.Winner == -2)
            G.Step();
    };
    for (bool Advanced : {false, true})
    {
        Reset(1);
        G.Programs[0].Add(2010); // No cast instruction.
        G.Programs[1].Add(2003);
        Add(Oni, 0, 0, Advanced).Cooldown = 0;
        Add(Spirit, 1);
        G.Step();
        TestTrue(TEXT("An uncast blade cannot hit a ghost"), !G.Army[0].Oni.BladeActive(G.Tick) && G.Impacts.IsEmpty());
        // Test the blade explicitly. A general would otherwise awaken before enchanting.
        G.Programs[0].FindChecked(2010).Rules.Add({1, {2}, {}, {}, {}, {{1, 5}, {3}}});
        G.Army[0].SealUntil = G.Tick + 2 * BattleTime::DecisionPeriod;
        NextDecision();
        TestFalse(TEXT("Seal blocks the blade cast"), G.Army[0].Oni.BladeActive(G.Tick));
        NextDecision();
        TestTrue(TEXT("Directed blade casts once after seal expires"), G.Army[0].Oni.BladeActive(G.Tick) &&
                 G.Army[0].AI.Last == EAIIntent::Cast && !G.Army[0].Oni.MaskReady && !G.Army[0].Oni.SplitReady);
        const FFixed BladeHit = FMath::Min(G.Army[1].HP, 2 * G.Cards[Oni].Spec(G.Army[0].Form).Attack);
        NextDecision();
        TestTrue(TEXT("Buff 114 converts the next attack and does not consume another turn"),
                 G.Impacts.Num() == 1 && G.Impacts[0].Amount == BladeHit);
    }
    constexpr int32 SealEnd = 1 + 6 * BattleTime::Hz, Ready = 1 + 10 * BattleTime::Hz;
    const FFixed SpiritLife = G.Cards[Spirit].HP * 1.1f;
    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        Reset(Stars);
        Add(Spirit, 0).Cooldown = 0;
        Add(Guard, 1, 1);
        G.Step();
        TestFixedEqual(*this, TEXT("Life boost applies once"), G.Army[0].HP, SpiritLife, .001f);
        if (Stars >= 3)
        {
            TestTrue(TEXT("Default AI casts seal before the basic attack"), G.Army[0].SealReady == Ready &&
                     G.Army[1].SealUntil == SealEnd && G.Army[0].AI.Last == EAIIntent::Cast && G.Impacts.IsEmpty());
            TestTrue(TEXT("118 uses the exported badge"), G.BuffIcons(G.Army[1]).Contains(G.Buffs.Find(118)));
            NextDecision();
        }
        if (!TestEqual(TEXT("Single projectile"), G.Impacts.Num(), 1))
            return false;
        const auto& E = G.Impacts.Last();
        TestTrue(TEXT("Basic hand releases at 195 ms"), E.Projectile == EAttackProjectile::GhostFire &&
                 E.LaunchMs() == E.Tick * BattleTime::Ms + 195 && !E.InFlight(E.ContactMs()));
        TestFixedEqual(*this, TEXT("Second star improves magic attack before 80% armor"), E.Amount,
                  G.Cards[Spirit].Attack * (Stars >= 2 ? 1.1f : 1.f) - .8f * G.Cards[Guard].Armor(4), .001f);
        TestTrue(TEXT("Drain only after unlock"), E.SoulDrain == (Stars == 4) &&
                 G.Army[0].SealReady == (Stars == 4 ? Ready - BattleTime::Hz : Stars == 3 ? Ready : 0));
    }
    Reset(4);
    Add(Spirit, 0, 0, true).Cooldown = 0;
    Add(Guard, 1, -1).Ward = {100,100,60};
    G.Step();
    NextDecision();
    TestTrue(TEXT("Full absorption never drains, advanced release at 225 ms"), G.Impacts.Num() == 1 &&
             G.Impacts[0].Amount == 0 && G.Army[0].SealReady == Ready &&
             G.Impacts[0].LaunchMs() == G.Tick * BattleTime::Ms + 225 &&
             G.Impacts[0].SourceForm == EUnitForm::Advanced);
    Reset(4);
    Add(Spirit, 0);
    Add(Guard, 1);
    Add(Guard, 1, 1).HP = 37;
    G.Programs[0].Add(2003).Rules.Add({73, {2}, {}, {{21,3}}, {3}, {{1,3}}});
    G.Step();
    TestTrue(TEXT("Explicit lowest life target overrides nearest"), !G.Army[1].Sealed(1) && G.Army[2].Sealed(1));
    G.Army[0].SealReady = 0;
    NextDecision();
    const int32 Refresh = SealEnd + BattleTime::DecisionPeriod;
    TestTrue(TEXT("Refresh, no stacking"), G.Army[2].SealUntil == Refresh && !G.Army[2].Sealed(Refresh));
    Reset(4);
    Add(Spirit, 0);
    Add(Guard, 1, 4);
    Add(Guard, 1).ShieldUntil = 10;
    G.Step();
    TestEqual(TEXT("No cooldown on an empty candidate set"), G.Army[0].SealReady, 0);
    G.Army[2].ShieldUntil = 0;
    G.Programs[0].Add(2003);
    NextDecision();
    TestFalse(TEXT("No autonomous cast with a custom empty program"), G.Army[2].Sealed(G.Tick));

    Reset(3);
    Add(Spirit, 0);
    Add(Mage, 1, 1).Cooldown = 0;
    G.Step();
    TestTrue(TEXT("Seal blocks the spell but permits a magical basic attack"), G.Army[1].Sealed(1) &&
             G.Army[1].BlizzardCell < 0 && G.Impacts.Num() == 1 && G.Impacts[0].Projectile == EAttackProjectile::MageOrb);
    TestFixedEqual(*this, TEXT("Typed nonphysical damage doubled"), G.Army[0].HP,
              SpiritLife - 2 * G.Cards[Mage].Attack, .001f);
    G.Army[1].SealUntil = 1 + BattleTime::DecisionPeriod;
    G.Army[1].Recovery = 0;
    NextDecision();
    TestTrue(TEXT("Spell can start on expiry tick"), G.Army[1].AI.Last == EAIIntent::Cast);
    Reset(3);
    Add(Spirit, 0);
    Add(Guard, 1);
    Add(Priest, 1, 1);
    G.Step();
    TestTrue(TEXT("Seal on a full life ally can trigger a cleansing heal"), G.Army[2].Monk.Slot == FMonkSpell::Heal);
    const int32 Release = 1 + G.Cards[Priest].Monk.ReleaseTicks;
    while (G.Tick < Release)
        G.Step();
    TestFalse(TEXT("Cleansing removes seal and badge"), G.Army[1].Sealed(G.Tick) ||
              G.BuffIcons(G.Army[1]).Contains(G.Buffs.Find(118)));

    Reset(1);
    Add(Spirit, 0).Ward = {20,20,100};
    Add(Guard, 0);
    G.Programs[1].Add(1001).Rules.Add({1004, {2}, {}, {}, {9}, {{3}}});
    Add(Guard, 1).Cooldown = 0;
    G.Army[1].Feet = G.Army[1].PreviousFeet = G.CenterXY(At);
    G.Army[2].Feet = G.Army[2].PreviousFeet = G.CenterXY(At) + FIntPoint(2*G.BodyRadius(G.Army[1]),0);
    G.Step();
    TestTrue(TEXT("Physical AI retargets past an immune enemy"), G.Army[0].Ward.Amount == 20 &&
             G.Impacts.Num() == 1 && G.Impacts[0].Target == G.Army[1].Serial);
    auto& Tower = G.Tiles[At + 1];
    Tower.Site = ESite::Tower;
    Tower.HP = 1000;
    Tower.Side = 1;
    Tower.Tower = G.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetNumberField(TEXT("splash")) > 0; });
    if (Tower.Tower < 0)
        return false;
    G.Step();
    TestTrue(TEXT("Physical splash bypasses ghost without spending ward"), G.Army[0].Ward.Amount == 20 &&
             G.Impacts.Num() == 2 && G.Impacts.Last().Target == G.Army[1].Serial);
    Tower.Cooldown = 0;
    Tower.Tower = G.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetIntegerField(TEXT("kind")) == 3; });
    if (Tower.Tower < 0)
        return false;
    G.Army[1].ShieldUntil = 10;
    G.Step();
    TestFixedEqual(*this, TEXT("Double before ward"), G.Army[0].HP,
              SpiritLife + 20 - 2 * float(G.Towers[Tower.Tower]->GetNumberField(TEXT("atk"))), .001f);

    for (bool Advanced : {false, true})
    {
        Reset(4);
        Add(Spirit, 0, 0, Advanced).HP = 1;
        Add(Mage, 1).Cooldown = 0;
        Add(Bomb, 1, 1);
        Add(Guard, 1, -1);
        auto& T = G.Army[2];
        T.Bomber.BlastAt = 5;
        T.Home = At - 2;
        T.Ward = {10, 10, 60};
        const FFixed Life = T.HP;
        G.Step();
        if (!TestEqual(TEXT("Only the ghost dies"), G.Army.Num(), 3))
            return false;
        const auto& Taken = G.Army[1];
        TestTrue(TEXT("Advanced only, skips rank 4, ties by serial"), G.Army[0].Side == 1 &&
                 G.Army[2].Side == 1 && Taken.Side == (Advanced ? 0 : 1));
        if (!Advanced)
            continue;
        TestTrue(TEXT("Possession transfers orders and camp quota, preserves stats"), Taken.PossessedAt == G.Tick &&
                 Taken.HP == Life && Taken.Ward.Amount == 10 && Taken.Home < 0 && Taken.Bomber.BlastAt < 0 &&
                 G.Tiles[At+1].Count[0] == 1 && G.Tiles[At+1].Count[1] == 0 && Taken.AI.Decisions == 0);
        Add(Spirit, 1, 1, true).HP = 0;
        G.Step();
        TestTrue(TEXT("Cannot possess the same soldier twice"), G.Army[1].Side == 0 && G.Army[1].PossessedAt == 1);
    }
    for (bool Custom : {false,true})
    {
        Reset(4);
        if (Custom)
            G.Programs[0].Add(2003).Rules.Add({1, {3}, {}, {}, {3}, {{1, FGhostRules::PossessSlot}}});
        Add(Spirit, 0, 0, true).HP = 0;
        Add(Guard, 1, 1);
        Add(Guard, 1, 3).HP = 10;
        Add(Guard, 1, 4).HP = 1;
        for (auto& V : G.Army) V.Feet = V.PreviousFeet = G.CenterXY(V.Cell);
        G.Step();
        TestTrue(TEXT("Possession defaults to nearest, death selector can pick lowest HP within three"),
            G.Army.Num() == 3 && G.Army[0].Side == int32(Custom) && G.Army[1].Side == int32(!Custom) &&
            G.Army[2].Side == 1 && G.SpiritLinks.Num() == 1);
    }
    FBattle Headless;
    if (!Headless.Load(false))
        return false;
    Reset(4);
    Headless.Start(Headless.MapFor(false),723);
    TestTrue(TEXT("Rules are present without art"), Headless.Cards[Spirit].AdvancedSpec.Ghost.PossessRank == 3);
    auto& U = Add(Spirit, 0);
    const uint32 Initial = G.StateHash();
    U.SealUntil = 20;
    TestNotEqual(TEXT("Seal enters deterministic state"), G.StateHash(), Initial);

    // Use the regular build, spawn and damage paths. A four-star card alone must not grant 1040.
    for (bool Promoted : {false, true})
    {
        Reset(4);
        G.Cards[Spirit].Advanced = Promoted;
        for (int32 Side : {0, 1})
        {
            const int32 Home = Side ? At + 2 : At - 2;
            const int32 Card = Side ? Guard : Spirit;
            G.Deck[Side] = {Card}; // Isolate the camp draw without overriding the spawned form.
            G.Tiles[Home].Side = Side;
            G.Tiles[Home].Marker = 2;
            if (!TestTrue(TEXT("Build a regular camp"), G.Build(Side, Home).IsEmpty() &&
                          G.Tiles[Home].CampForm() == EUnitForm::Base))
                return false;
            if (Side == 0 && Promoted)
            {
                G.Gold[0] = G.Cards[Card].CampUpgradePrice;
                if (!G.Upgrade(0, Home).IsEmpty())
                    return false;
            }
            G.Tiles[Home].Timer = G.Cards[Card].Spec(G.Tiles[Home].CampForm()).Spawn;
        }
        G.Step();
        if (!TestTrue(TEXT("Only an upgraded camp produces a wraith"), !G.GMUsed && G.Army.Num() == 2 &&
                      G.Army[0].Card == Spirit && G.Army[1].Card == Guard &&
                      G.Army[0].Form == (Promoted ? EUnitForm::Advanced : EUnitForm::Base)))
            return false;
        const int32 Source = G.Army[0].Serial, Target = G.Army[1].Serial;
        G.Army[0].HP = 1;
        if (!TestTrue(TEXT("Enemy frost spell kills the ghost"), G.Cast(2, 1).IsEmpty() && G.Army[0].HP <= 0))
            return false;
        G.Step();
        const auto* Link = G.SpiritLinks.FindByPredicate([](const FSpiritLink& L) { return L.Possession; });
        TestTrue(TEXT("Only a successful possession sends the soul mist to the converted soldier"),
                 G.Army.Num() == 1 && G.Army[0].Side == (Promoted ? 0 : 1) &&
                 (Promoted ? Link && Link->Source == Source && Link->Target == Target : !Link));
    }
    return true;
}
#endif
