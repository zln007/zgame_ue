#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "ZOniVisual.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZOniTest, "ZGame.Landscape.Oni.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZOniTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Oni = Find(2010), Guard = Find(1001);
    if (Oni < 0 || Guard < 0)
        return false;
    auto& Card = G.Cards[Oni];
    const auto& MaskRules = Card.AdvancedSpec.Oni;
    const auto& Row = G.Data->GetArrayField(TEXT("units"))[Oni]->AsObject();
    const auto& Awakening = Row->GetObjectField(TEXT("advStats"))->GetObjectField(TEXT("awakening"));
    const auto& Buff = Awakening->GetObjectField(TEXT("awaken"));
    const float DamageFraction = Buff->GetNumberField(TEXT("damagePercent")) / 100.;
    const int32 MaskTicks = BattleTime::FromSeconds(Awakening->GetNumberField(TEXT("duration")));
    const double MaskCooldown = Awakening->GetNumberField(TEXT("cooldown"));
    const int32 MaskCD = BattleTime::FromSeconds(MaskCooldown);
    const auto& BaseRules = Card.Oni;
    const int32 SplitTicks = BaseRules.CloneDuration;
    TestTrue(TEXT("3045 and 3050 use the same timers for rules and card display"),
        BaseRules.BladeCD == BattleTime::FromSeconds(Card.Traits[0].BaseCooldown) &&
        Card.Traits[1].BaseCooldown == float(MaskCooldown) && MaskRules.MaskRadius == Buff->GetIntegerField(TEXT("radius")) &&
        MaskRules.MaskDuration == MaskTicks && MaskRules.MaskCD == MaskCD);
    for (const auto& Value : Row->GetArrayField(TEXT("skills")))
    {
        const auto& Skill = Value->AsObject();
        const int32 Duration = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("duration")));
        const int32 CD = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("cooldown")));
        for (const auto* Rules : {&Card.Oni, &Card.AdvancedSpec.Oni})
        {
            switch (Skill->GetIntegerField(TEXT("id")))
            {
            case 3045:
            {
                const auto& Fire = Skill->GetObjectField(TEXT("yomiBlade"));
                TestTrue(TEXT("Blade lifetime and cooldown"), Rules->BladeDuration == Duration && Rules->BladeCD == CD);
                TestTrue(TEXT("Both forms load the flame lifetime and attack multipliers"),
                    Rules->YomiDuration == BattleTime::FromSeconds(Fire->GetNumberField(TEXT("yomiSeconds"))) &&
                    Rules->AttackPerStack == float(Fire->GetNumberField(TEXT("attackPerStack"))) &&
                    Rules->BlastAttackMul == float(Fire->GetNumberField(TEXT("blastAttackMul"))));
                break;
            }
            case 3047:
                TestTrue(TEXT("Blink range, damage and cooldown"), Rules->BlinkRange == Skill->GetIntegerField(TEXT("range")) &&
                    Rules->BlinkPower == float(Skill->GetNumberField(TEXT("attackMul"))) && Rules->BlinkCD == CD);
                break;
            case 3049:
                TestTrue(TEXT("Clone attack, lifetime and cooldown"), Rules->CloneDuration == Duration && Rules->SplitCD == CD &&
                    Rules->CloneAttack == float(Skill->GetObjectField(TEXT("oniClone"))->GetNumberField(TEXT("attackPercent")) / 100.));
                break;
            }
        }
    }
    TestTrue(TEXT("Both forms use the sheet, only the general has 3050"),
        BaseRules.CurseTicks == BattleTime::FromSeconds(Row->GetNumberField(TEXT("curseSeconds"))) &&
        BaseRules.Chance == float(Row->GetObjectField(TEXT("ghostCleave"))->GetNumberField(TEXT("chance"))) &&
        Card.CastMode(6, 4) == ECastMode::Unavailable && Card.AdvancedSpec.CastMode(6, 4) == ECastMode::AI &&
        Card.CastMode(2, 1) == ECastMode::Unavailable && Card.CastMode(4, 3) == ECastMode::Unavailable &&
        Card.CastMode(1, 4) == ECastMode::Unavailable && Card.CastMode(3, 4) == ECastMode::Unavailable);
    int32 At;
    auto Spawn = [&](int32 C, int32 Side, int32 D = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("Fixture landing"), G.GMSpawn(Side, At + D, C, Advanced).IsEmpty() && G.Army.Last().Cell == At + D);
        auto& Unit = G.Army.Last();
        if (C == Guard)
        {
            Unit.HandStars = 0; // Use the same unmodified armor for friendly and hostile targets.
            Unit.HP = G.MaxHP(Unit);
        }
        Unit.Cooldown = 30;
        return Unit;
    };
    auto Reset = [&](int32 Stars, int32 Slot, bool Advanced = false)
    {
        G.Start(G.MapFor(false), 119);
        G.Tick = 0;
        G.RedAuto = G.Auto = false;
        At = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& Tile : G.Tiles)
            Tile.Terrain = 0;
        for (int32 Side : {0,1})
        {
            G.Tiles[G.Castle[Side]].Cooldown = 30;
            G.Programs[Side].Reset();
            G.Programs[Side].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
        }
        Card.Stars = Stars;
        Card.Speed = Card.AdvancedSpec.Speed = Card.Crit = Card.AdvancedSpec.Crit = 0;
        G.Cards[Guard].Defense = 10;
        G.Cards[Guard].Speed = 0;
        G.Programs[0].Add(2010).Rules.Add({1, {2}, {}, {}, {}, {{1, Slot}, {3}}});
        Spawn(Oni, 0, 0, Advanced);
    };
    auto Advance = [&](int32 N) { for (int32 I = 0; I < N; ++I) G.Step(); };
    auto Swing = [&](int32 Attacker = 0)
    {
        auto& U = G.Army[Attacker];
        U.AI.NextDecision = G.Tick + 1;
        U.Cooldown = U.Recovery = 0;
        G.Step();
    };
    for (bool Advanced : {false, true})
    {
        Reset(1, FOniRules::Blade, Advanced);
        G.Step();
        auto& U = G.Army[0];
        const auto& R = Card.Spec(U.Form).Oni;
        const int32 Until = 1 + R.BladeDuration, Ready = 1 + R.BladeCD;
        TestTrue(TEXT("Cast starts enchantment and cooldown together"),
            U.Oni.BladeUntil == Until && U.Oni.BladeReady == Ready && U.CastDuration[R.Blade] == R.BladeCD &&
            G.AttackKind(U) == EDamageKind::Magic);
        const uint32 Hash = G.StateHash();
        ++U.Oni.BladeUntil;
        TestNotEqual(TEXT("Blade expiry participates in replay"), G.StateHash(), Hash);
        --U.Oni.BladeUntil;
        ++U.Oni.BladeReady;
        TestNotEqual(TEXT("Blade readiness participates in replay"), G.StateHash(), Hash);
        --U.Oni.BladeReady;
        Advance(Until - G.Tick - 1);
        TestTrue(TEXT("AI does not refresh an active blade"), G.Army[0].Oni.BladeUntil == Until &&
            G.Army[0].Oni.BladeActive(G.Tick));
        G.Step();
        TestTrue(TEXT("The attack returns to physical at expiry while the skill is cooling down"),
            !G.Army[0].Oni.BladeActive(G.Tick) && G.AttackKind(G.Army[0]) == EDamageKind::Physical &&
            G.Army[0].Oni.BladeReady == Ready);
        Advance(Ready - G.Tick - 1);
        TestFalse(TEXT("No early recast"), G.Army[0].Oni.BladeActive(G.Tick));
        G.Step();
        TestTrue(TEXT("An AI order can enchant again on the ready tick"),
            G.Army[0].Oni.BladeUntil == Ready + R.BladeDuration && G.Army[0].Oni.BladeReady == Ready + R.BladeCD);
    }
    Reset(1, FOniRules::Blade, true);
    Spawn(Guard, 1).HP = 5000;
    G.Step();
    G.Army[0].Oni.BladeUntil = G.Tick + 2;
    Swing();
    const auto& Body = Card.AdvancedSpec;
    auto SwingAction = [&]()
    {
        const auto& U = G.Army[0];
        const auto Pose = Body.Sample(U, false, 0, U.MotionMs(G.Tick), Body.ImpactMs);
        TestTrue(TEXT("Both strikes land at 310 ms"), Pose.Strike && Pose.Index == 6 && Body.ImpactMs == 310);
        return Body.Action(Pose.Track);
    };
    Advance(6);
    TestFalse(TEXT("Blade expired during windup"), G.Army[0].Oni.BladeActive(G.Tick));
    TestEqual(TEXT("Finish the enchanted swing"), SwingAction(), FString(TEXT("attack")));
    Swing();
    Advance(6);
    TestEqual(TEXT("Next swing uses bare steel"), SwingAction(), FString(TEXT("attack2")));

    Reset(1, FOniRules::Blade);
    Spawn(Guard, 1).HP = 5000;
    G.Step();
    G.Army[0].Oni.BladeUntil = G.Tick + 2;
    Swing();
    const int32 BurnUntil = G.Army[1].Yomi.Until;
    TestTrue(TEXT("The last enchanted strike applies fire"), G.Impacts.Last().EnchantedBlade &&
        BurnUntil == G.Tick + Card.Oni.YomiDuration);
    Swing();
    TestTrue(TEXT("A physical strike cannot refresh fire or cleave after expiry"),
        !G.Impacts.Last().EnchantedBlade && !G.Army[0].Oni.Cleaved && G.Army[1].Yomi.Stacks == 1 &&
        G.Army[1].Yomi.Until == BurnUntil);
    for (int32 Stars : {2, 3})
    {
        Reset(Stars, 5);
        Spawn(Guard, 1).HP = 100;
        G.Step();
        const auto& Caster = G.Army[0];
        TestTrue(TEXT("3045 starts the base form's upright blade gesture"),
            Caster.SkillSlot == FOniRules::Blade &&
            Card.Sample(Caster, false, 0, Caster.MotionMs(G.Tick), 10000).Track == 3);
        TestEqual(TEXT("Starting a stride replaces the planted stance without losing the enchantment"),
            Card.Sample(Caster, true, .3f, Caster.MotionMs(G.Tick) + 100, 10000).Track, 1);
        Swing();
        TestTrue(TEXT("An immediate follow-up hit takes priority over the ritual"),
            Card.Sample(Caster, false, 0, Caster.MotionMs(G.Tick), 0).Strike);
        const auto& T = G.Army[1];
        const FFixed AfterHit = 100.f - (Card.Attack - .8f * G.Armor(T));
        TestTrue(TEXT("Magic strike, one stack and star-gated curse"),
            T.HP == AfterHit && T.Yomi.Stacks == 1 && T.BlocksHeal(G.Tick) == (Stars == 3) &&
            G.BuffIcons(T).Contains(G.Buffs.Find(110)) == (Stars == 3) &&
            G.BuffIcons(T).Contains(G.Buffs.Find(111)));
        const int32 Contact = G.Impacts.Last().ContactMs();
        TestTrue(TEXT("Buff badges start on visible contact"),
            !G.BuffIcons(T, Contact - 1).Contains(G.Buffs.Find(111)) &&
            !G.BuffIcons(T, Contact - 1).Contains(G.Buffs.Find(110)) &&
            G.BuffIcons(T, Contact).Contains(G.Buffs.Find(111)));
        TestTrue(TEXT("Army healing respects curse"), G.Cast(1, 1).IsEmpty() && (Stars == 3 ? T.HP == AfterHit : T.HP > AfterHit));
    }

    Reset(3, 2);
    const int32 Distance = FMath::Min(BaseRules.BlinkRange, 3);
    Spawn(Guard, 1, Distance).HP = 500;
    G.Step();
    TestTrue(TEXT("Unenchanted blink scales attack before defense and applies only curse"),
        G.Army[0].Cell == At + Distance && !G.Army[1].Yomi.Stacks &&
        FixedNear(G.Army[1].HP, 500.f - (Card.AttackPower(3) * BaseRules.BlinkPower - G.Armor(G.Army[1])), .001f) &&
        G.Army[1].NoHealUntil == G.Tick + BaseRules.CurseTicks && G.Impacts.Last().MageHit == EMageHit::BlinkSlash);
    Advance(BaseRules.CurseTicks - 1);
    TestTrue(TEXT("Independent 110 lasts until its configured expiry"), G.Army[1].BlocksHeal(G.Tick));
    G.Step();
    TestFalse(TEXT("Healing is allowed at the expiry boundary"), G.Army[1].BlocksHeal(G.Tick));
    Reset(3, 2);
    Spawn(Guard, 1, Distance).Ward = {500,500,500};
    G.Step();
    TestFalse(TEXT("A fully absorbed slash cannot apply curse"), G.Army[1].BlocksHeal(G.Tick));

    Reset(3, 5);
    Spawn(Guard, 1).HP = 5000;
    G.Step();
    Swing();
    const int32 FirstPulse = G.Tick + BattleTime::Hz;
    Advance(9);
    Swing();
    TestTrue(TEXT("Reapplying flame resets the lifetime but keeps the next pulse"),
        G.Army[1].Yomi.Until == G.Tick + BaseRules.YomiDuration && G.Army[1].Yomi.Next == FirstPulse);
    Advance(FirstPulse - G.Tick);
    const FFixed MagicArmor = G.Armor(G.Army[1]) * .8f;
    const FFixed Slash = Card.AttackPower(3) - MagicArmor;
    const FFixed Pulse = Card.AttackPower(3) * BaseRules.AttackPerStack;
    const FFixed TwoStackPulse = FMath::Max(FFixed(1), 2 * Pulse - MagicArmor);
    const FFixed OneStackPulse = FMath::Max(FFixed(1), Pulse - MagicArmor);
    const FFixed AfterPulse = 5000.f - 2 * Slash - TwoStackPulse;
    TestFixedEqual(*this, TEXT("Refresh retains the original pulse clock and subtracts magic armor"), G.Army[1].HP, AfterPulse, .001f);
    for (int32 Stack = 2; Stack < BaseRules.MaxStacks; ++Stack)
        Swing();
    const FFixed Blast = BaseRules.MaxStacks * Card.AttackPower(3) * BaseRules.BlastAttackMul - MagicArmor;
    const FFixed AfterBlast = AfterPulse - (BaseRules.MaxStacks - 2) * Slash - Blast;
    TestTrue(TEXT("Full stacks clear only fire, retaining the independent curse"),
        FixedNear(G.Army[1].HP, AfterBlast, .002f) && G.Army[1].Yomi.Stacks == 0 && G.Army[1].BlocksHeal(G.Tick) &&
        G.Impacts.Last().MageHit == EMageHit::YomiBlast && FixedNear(G.Impacts.Last().Amount, Blast, .001f) &&
        G.Impacts.Last().ContactMs() == G.Impacts.Last(1).ContactMs());
    Swing();
    G.Army[0].HP = 0;
    Advance(BaseRules.YomiDuration - 1);
    TestTrue(TEXT("Fire is active right up to its last tick"), G.Army.Num() == 1 && G.Army[0].Yomi.Active(G.Tick));
    G.Step();
    const int32 Pulses = BaseRules.YomiDuration / BattleTime::Hz;
    TestTrue(TEXT("Fire survives owner removal and expires on schedule"), G.Army.Num() == 1 &&
        FixedNear(G.Army[0].HP, AfterBlast - Slash - Pulses * OneStackPulse, .002f) && !G.Army[0].Yomi.Stacks &&
        G.Army[0].NoHealUntil == G.Tick - BaseRules.YomiDuration % BattleTime::Hz + BaseRules.CurseTicks);

    // Living Oni loses Yomi Blade while Yomi Fire is still burning: fire stays locked to magic (0.8x armor, 2x ghost).
    {
        TGuardValue<FFixed> ForceCleave(Card.Oni.Chance, 1);
        Reset(3, 5);
        Spawn(Guard, 1).HP = 5000;
        const int32 Ghost = Find(2003);
        if (Ghost < 0) return false;
        Spawn(Ghost, 1).HP = 5000;
        G.Step();
        Swing();
        const int32 FireTick = G.Tick + BattleTime::Hz;
        G.Army[0].Oni.BladeUntil = G.Tick + 1;
        Advance(FireTick - G.Tick);
        TestFalse(TEXT("Blade expired before pulse"), G.Army[0].Oni.BladeActive(G.Tick));
        const FFixed ExpectedGuard = 5000.f - Slash - OneStackPulse;
        const FFixed ExpectedGhost = 5000.f - Card.AttackPower(3) * 2 - Pulse * 2;
        TestFixedEqual(*this, TEXT("Yomi fire stays magic after blade expiry on guard"), G.Army[1].HP, ExpectedGuard, .001f);
        TestFixedEqual(*this, TEXT("Yomi fire stays magic after blade expiry on ghost"), G.Army[2].HP, ExpectedGhost, .001f);
    }

    Reset(1, 5);
    Card.Oni.Chance = 1;
    for (int32 I = 0; I < 3; ++I)
        Spawn(Guard, 1).HP = 500;
    Spawn(Guard, 1, 1).HP = 500;
    G.Army[3].Ward = {100, 100, 500};
    G.Step();
    Swing();
    const FFixed AfterCleave = 500.f - (Card.Attack - MagicArmor);
    TestTrue(TEXT("Cleave hits every local enemy exactly once, wards prevent stacks"),
        G.Army[0].Oni.Cleaved && G.Army[1].HP == AfterCleave && G.Army[2].HP == AfterCleave &&
        G.Army[3].HP == 500 && !G.Army[3].Yomi.Stacks &&
        G.Army[4].HP == 500 && G.Army[1].Yomi.Stacks == 1 && G.Army[2].Yomi.Stacks == 1);

    Card.Oni.Chance = 0;
    Swing();
    TestFalse(TEXT("The next ordinary swing drops the cleave trail"), G.Army[0].Oni.Cleaved);

    Reset(2, 2);
    Spawn(Guard, 1, 2).HP = 500;
    G.Army[0].Oni.Cleaved = true;
    G.Army[0].Oni.BladeUntil = G.Tick + Card.Oni.BladeDuration;
    G.Army[0].Next = At + 1;
    G.Army[0].Progress = .4f;
    TArray<FVector> Centers;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        Centers.Emplace(0, I * 112, 0);
    FMarch View;
    View.Advance(G, Centers);
    const FVector Takeoff = View[0].Foot(Centers, G.Army[0], 1, false);
    G.Step();
    View.Advance(G, Centers);
    TestTrue(TEXT("Blink departs from the moving pose and records both ends before releasing the route"),
        G.Teleports.Num() == 1 && G.Teleports[0].From == At && G.Teleports[0].Next == At + 1 &&
        G.Teleports[0].To == At + 2 && G.Teleports[0].Progress == .4f && View[0].BlinkTick == G.Tick &&
        Takeoff.Equals(View[0].BlinkFrom) && View[0].From == At + 2);
    TestTrue(TEXT("Blink reindexes, releases the old reservation and makes a single magic slash"),
        !G.Army[0].Oni.Cleaved && G.Army[0].Cell == At + 2 && G.Army[0].Next == INDEX_NONE && G.Army[0].Progress == 0 &&
        G.Tiles[At + 2].Side == 1 && !G.Tiles[At].Count[0] && !G.Tiles[At + 1].Count[0] &&
        FixedNear(G.Army[1].HP, 500.f - (Card.AttackPower(2) * BaseRules.BlinkPower - MagicArmor), .001f) &&
        G.Army[1].Yomi.Stacks == 1 && G.Army[0].Oni.BlinkReady == G.Tick + BaseRules.BlinkCD);
    TestFixedEqual(*this, TEXT("Blink's strike multiplier does not scale the flame"), G.Army[1].Yomi.Damage,
        Card.AttackPower(2) * BaseRules.AttackPerStack, .001f);
    G.Step();
    View.Advance(G, Centers);
    TestTrue(TEXT("The departure point holds after landing"), View[0].BlinkFrom.Equals(Takeoff));
    View.Reset();
    View.Advance(G, Centers);
    TestTrue(TEXT("Skipped release reconstructs an in-flight departure"), View[0].BlinkTick == 1 &&
        View[0].BlinkFrom.Y > Centers[At].Y && View[0].BlinkFrom.Y < Centers[At + 1].Y);
    G.Teleports[0].BlinkSlot = INDEX_NONE;
    View.Reset();
    View.Advance(G, Centers);
    TestTrue(TEXT("A mage portal never shows the blink effect"), View[0].BlinkTick == INDEX_NONE);
    Advance(BattleTime::FromTenths(5));
    TestTrue(TEXT("The warp event expires"), G.Teleports.IsEmpty());
    Reset(2, 2);
    Spawn(Guard, 1, 2);
    for (int32 I = 0; I < 5; ++I)
        Spawn(Guard, 0, 2);
    G.Step();
    TestTrue(TEXT("Full landing rejected without cooldown or effects"),
        G.Army[0].Cell == At && !G.Army[0].Oni.BlinkReady && G.Teleports.IsEmpty());

    Reset(4, 0, true);
    G.Army[0].Oni.BladeReady = G.Army[0].Oni.BlinkReady = G.Army[0].Oni.SplitReady = 100;
    if (!TestEqual(TEXT("Test cell has six neighbours"), G.Tiles[At].Adjacent.Num(), 6))
        return false;
    // Keep indices stable even for a table that deals 100% of maximum health.
    const FFixed InitialHP = G.Cards[Guard].MaxHP(0) + (DamageFraction >= 1 ? 1.f : 0.f);
    for (int32 I = 0; I < 6; ++I)
        Spawn(Guard, I % 2, G.Tiles[At].Adjacent[I] - At).HP = InitialHP;
    Spawn(Guard, 1, 1).ShieldUntil = 80;
    Spawn(Guard, 1, 2);
    G.Step();
    const int32 Neighbours = MaskRules.MaskRadius ? 6 : 0;
    TestTrue(TEXT("Default awakening respects the configured radius, one hit per eligible neighbour"),
        G.Army[0].Oni.Stacks(G.Tick) == Neighbours && G.Impacts.Num() == Neighbours && G.Army[0].HP == G.MaxHP(G.Army[0]) &&
        G.Army[7].HP == G.MaxHP(G.Army[7]) && G.Army[8].HP == G.MaxHP(G.Army[8]));
    auto MaskDamage = [&](const FSoldier& Target) { return FMath::Max(FFixed(1), G.MaxHP(Target) * DamageFraction - G.Armor(Target)); };
    for (int32 I = 1; I <= 6; ++I)
        TestFixedEqual(*this, TEXT("Both sides take the configured fraction of max HP minus physical armor"), G.Army[I].HP,
            InitialHP - (MaskRules.MaskRadius ? MaskDamage(G.Army[I]) : 0.f), .001f);

    // Awakening switches between physical (skips ghost, 1.0x armor) and magic (hits ghost 2x, 0.8x armor) with Blade.
    // Legacy Hand127Building65 replay retains untyped awakening and yomi fire damage.
    {
        const int32 Ghost = Find(2003);
        if (Ghost < 0) return false;
        Reset(4, FOniRules::Mask, true);
        Spawn(Guard, 1).HP = 500;
        Spawn(Ghost, 1).HP = 500;
        const FFixed ZArmor = G.Armor(G.Army[1]);
        const FFixed PhysExpected = FMath::Max(FFixed(1), G.MaxHP(G.Army[1]) * DamageFraction - ZArmor);
        G.Step();
        TestFixedEqual(*this, TEXT("Unenchanted awakening uses physical armor"), 500.f - G.Army[1].HP, PhysExpected, .001f);
        TestFixedEqual(*this, TEXT("Unenchanted awakening skips physical-immune ghost"), G.Army[2].HP, 500.f);
        TestEqual(TEXT("Skipped ghost does not count as an awakening hit"), G.Army[0].Oni.Stacks(G.Tick), 1);

        Reset(4, FOniRules::Mask, true);
        G.Army[0].Oni.BladeUntil = 100;
        Spawn(Guard, 1).HP = 500;
        Spawn(Ghost, 1).HP = 500;
        const FFixed MagicExpected = FMath::Max(FFixed(1), G.MaxHP(G.Army[1]) * DamageFraction - FFixed::Percent(80) * ZArmor);
        const FFixed GhostExpected = G.MaxHP(G.Army[2]) * DamageFraction * 2;
        G.Step();
        TestFixedEqual(*this, TEXT("Enchanted awakening uses magic armor"), 500.f - G.Army[1].HP, MagicExpected, .001f);
        TestFixedEqual(*this, TEXT("Enchanted awakening deals 2x non-physical damage to ghost"), 500.f - G.Army[2].HP, GhostExpected, .001f);
        TestEqual(TEXT("Enchanted awakening counts ghost as a hit"), G.Army[0].Oni.Stacks(G.Tick), 2);

        Reset(4, FOniRules::Mask, true);
        G.ReplayRules = EReplayRules::Hand127Building65;
        G.Army[0].Oni.BladeUntil = 100;
        Spawn(Guard, 1).HP = 500;
        Spawn(Ghost, 1).HP = 500;
        G.Step();
        TestFixedEqual(*this, TEXT("Hand127 replay retains untyped awakening on guard"), 500.f - G.Army[1].HP, G.MaxHP(G.Army[1]) * DamageFraction, .001f);
        TestFixedEqual(*this, TEXT("Hand127 replay retains untyped awakening on ghost"), 500.f - G.Army[2].HP, G.MaxHP(G.Army[2]) * DamageFraction, .001f);
        Advance(BattleTime::Hz);
        TestFixedEqual(*this, TEXT("Hand127 replay retains untyped yomi fire pulse"),
            500.f - G.MaxHP(G.Army[1]) * DamageFraction - G.Army[1].Yomi.Damage, G.Army[1].HP, .001f);
    }

    Reset(4, 6, true);
    Spawn(Guard, 1, 1).ShieldUntil = 80;
    Spawn(Guard, 1, 2);
    G.Step();
    TestTrue(TEXT("No valid targets leaves awakening ready"), !G.Army[0].Oni.MaskReady && G.Impacts.IsEmpty());

    Reset(4, 6, true);
    G.Army[0].HP = 200;
    const FFixed BaseAttack = G.EffectiveAttack(G.Army[0]);
    Spawn(Guard, 0).HP = InitialHP;
    // Keep the enemy alive for the follow-up and distinguish current HP from max HP.
    Spawn(Guard, 1).HP = 500;
    Spawn(Guard, 1).Ward = {500, 500, 500};
    Spawn(Guard, 1, 2);
    const FFixed HP = G.MaxHP(G.Army[1]);
    G.Step();
    auto& General = G.Army[0];
    constexpr int32 Contacts = 3;
    const int32 Ready = G.Tick + MaskCD;
    TestTrue(TEXT("Awakening excludes self and distant tiles, counts shield contact"),
        General.Oni.Stacks(G.Tick) == Contacts && General.Oni.MaskReady == Ready && General.Oni.MaskUntil == G.Tick + MaskTicks &&
        General.HP == 200 && !General.Oni.BladeActive(G.Tick) && G.Army[3].HP == HP && G.Army[4].HP == HP &&
        G.BuffIcons(General).Contains(G.Buffs.Find(112)));
    TestFixedEqual(*this, TEXT("Awakening damages allies"), G.Army[1].HP, InitialHP - MaskDamage(G.Army[1]), .001f);
    TestFixedEqual(*this, TEXT("Awakening uses enemy max HP"), G.Army[2].HP, 500.f - MaskDamage(G.Army[2]), .001f);
    const FFixed BoostedAttack = BaseAttack * (1 + Contacts * MaskRules.AttackBonus);
    TestFixedEqual(*this, TEXT("Mask raises attack per target"), G.EffectiveAttack(General), BoostedAttack, .001f);
    TestFixedEqual(*this, TEXT("Mask leaves attack speed alone"), G.AttackRate(General), 1.f);
    TestFixedEqual(*this, TEXT("Move speed per target"), G.MoveRate(General), 1 + Contacts * MaskRules.Move, .001f);
    General.Oni.BladeUntil = G.Tick + MaskRules.BladeDuration;
    Card.AdvancedSpec.Oni.Chance = 1;
    const FFixed BeforeHit = G.Army[2].HP;
    Swing();
    const FFixed Lost = BeforeHit - G.Army[2].HP;
    TestTrue(TEXT("Drain only actual HP and extend enemy flame"), Lost > 0 &&
        FixedNear(General.HP, 200.f + Lost * Contacts * MaskRules.Drain, .001f) &&
        G.Army[2].Yomi.Until == G.Tick + MaskRules.YomiDuration + Contacts * MaskRules.ExtraTicks && !G.Army[3].Yomi.Stacks);
    TestFixedEqual(*this, TEXT("Cleave snapshots the mask-boosted attack"), G.Army[2].Yomi.Damage,
        BoostedAttack * MaskRules.AttackPerStack, .001f);
    // A second swing can lock movement on the expiry tick. Measure the buff without attack recovery.
    General.Cooldown = 30;
    General.AI.NextDecision = General.Oni.MaskUntil + 1;
    Advance(General.Oni.MaskUntil - G.Tick - 1);
    TestFixedEqual(*this, TEXT("Attack remains boosted one tick before mask expiry"), G.EffectiveAttack(G.Army[0]), BoostedAttack, .001f);
    G.Step();
    const auto& AfterMask = G.Army[0];
    TestTrue(TEXT("Mask expires independently of cooldown"), !AfterMask.Oni.Stacks(G.Tick) && AfterMask.Oni.MaskReady == Ready);
    TestFixedEqual(*this, TEXT("Mask expiry restores base attack"), G.EffectiveAttack(AfterMask), BaseAttack, .001f);
    TestFixedEqual(*this, TEXT("Mask expiry restores move speed"), G.MoveRate(AfterMask), 1.f, .001f);

    Reset(4, 2, true);
    G.Army[0].Oni.Hits = 2;
    G.Army[0].Oni.MaskUntil = 100;
    Spawn(Guard, 1, 2).HP = 500;
    G.Step();
    TestFixedEqual(*this, TEXT("Blink scales the mask-boosted attack before armor"), G.Army[1].HP,
        500.f - (BaseAttack * (1 + 2 * MaskRules.AttackBonus) * MaskRules.BlinkPower - 10), .001f);

    Reset(4, 4, true);
    G.Army[0].HP = 349;
    G.Army[0].Oni.BladeUntil = 12;
    G.Army[0].Oni.BladeReady = 112;
    G.Army[0].CastDuration[FOniRules::Blade] = Card.Oni.BladeCD;
    G.Army[0].Oni.Hits = 2;
    G.Army[0].Oni.MaskUntil = 100;
    G.Army[0].Ward = {100, 100, 100};
    Advance(8);
    if (!TestEqual(TEXT("Only one pair, never recursively summoned"), G.Army.Num(), 3))
        return false;
    for (int32 I : {1,2})
    {
        const auto& V = G.Army[I];
        TestTrue(TEXT("Copies current HP, blade and form, excludes ward, mask, armor and camp quota"),
            V.Oni.Owner == G.Army[0].Serial && V.Form == EUnitForm::Advanced && V.HP == 349 && V.Oni.BladeActive(G.Tick) &&
            V.AttackMul(G.Tick) == MaskRules.CloneAttack && !G.Armor(V) && !V.Ward.Amount && !V.Oni.Hits && V.Home == INDEX_NONE &&
            V.Oni.CloneUntil == 1 + SplitTicks && V.Oni.BladeUntil == 12 && V.Oni.BladeReady == 112 &&
            V.CastDuration[FOniRules::Blade] == Card.Oni.BladeCD);
    }
    G.Army[0].SealUntil = SplitTicks + 3;
    Advance(SplitTicks - G.Tick);
    if (!TestEqual(TEXT("Both clones still present one tick before expiry"), G.Army.Num(), 3))
        return false;
    G.Army[1].Next = At + 1;
    G.Step();
    TestTrue(TEXT("Expiration releases both slots without death triggers, kills or remains"),
        G.Army.Num() == 1 && G.Tiles[At].Count[0] == 1 && !G.Tiles[At + 1].Count[0] &&
        G.Deaths.IsEmpty() && G.Fallen.IsEmpty() && !G.Kills[1]);

    Reset(4, FOniRules::Split);
    G.Army[0].Oni.BladeUntil = BaseRules.BladeDuration;
    Card.Crit = 1;
    G.Step();
    if (!TestEqual(TEXT("Enchanted pair spawns"), G.Army.Num(), 3))
        return false;
    Spawn(Guard, 1).HP = 5000;
    Swing(1);
    const FFixed ClonePower = Card.AttackPower(4) * BaseRules.CloneAttack;
    TestTrue(TEXT("A clone's critical strike applies its own reduced attack without the critical multiplier"),
        G.Army[3].Yomi.Owner.Serial == G.Army[1].Serial && G.Army[3].Yomi.Stacks == 1 &&
        FixedNear(G.Army[3].Yomi.Damage, ClonePower * BaseRules.AttackPerStack, .001f));
    G.Army[3].Yomi.Stacks = BaseRules.MaxStacks - 1;
    Swing(1);
    TestTrue(TEXT("The blast uses the clone's attack before magic defense, excluding the critical multiplier"),
        !G.Impacts.IsEmpty() && G.Impacts.Last().MageHit == EMageHit::YomiBlast && FixedNear(G.Impacts.Last().Amount,
            ClonePower * BaseRules.MaxStacks * BaseRules.BlastAttackMul - MagicArmor, .001f));

    Reset(4, 4);
    G.Step();
    if (!TestEqual(TEXT("Base form spawns the pair"), G.Army.Num(), 3))
        return false;
    G.Army[1].HP = G.Army[2].HP = 0;
    Advance(BaseRules.SplitCD - G.Tick);
    TestTrue(TEXT("Losing both copies early does not reset cooldown"),
        G.Army.Num() == 1 && G.Army[0].Oni.SplitReady == 1 + BaseRules.SplitCD);
    G.Army[0].AI.NextDecision = G.Tick + 1;
    G.Step();
    TestTrue(TEXT("Can split again at the exact cooldown boundary"),
        G.Army.Num() == 3 && G.Army[0].Oni.SplitReady == G.Tick + BaseRules.SplitCD);

    Reset(4, 4);
    for (int32 I = 0; I < 3; ++I)
        Spawn(Guard, 0);
    for (int32 N : G.Tiles[At].Adjacent)
        G.Tiles[N].Terrain = 102;
    G.Step();
    TestTrue(TEXT("A single free slot creates no half pair and spends no cooldown"),
        G.Army.Num() == 4 && G.Army[0].Oni.SplitReady == 0);
    G.Tiles[At + 1].Terrain = 0;
    Advance(BattleTime::DecisionPeriod);
    TestTrue(TEXT("The pair can spill into an adjacent open cell"), G.Army.Num() == 6 &&
             G.Tiles[At].Count[0] == 5 && G.Tiles[At + 1].Count[0] == 1);

    Reset(4, 0, true);
    Spawn(Guard, 1, 2).HP = 2000;
    G.Programs[0].Reset();
    G.Step();
    TestTrue(TEXT("Out of awakening range, four-star split precedes blink and blade"),
        G.Army.Num() == 4 && G.Army[0].Oni.SplitReady > 0 && !G.Army[0].Oni.BlinkReady &&
        !G.Army[0].Oni.BladeReady && !G.Army[0].Oni.MaskReady);
    Advance(BattleTime::DecisionPeriod);
    TestTrue(TEXT("Two-star blink precedes the innate enchantment"),
        G.Army[0].Cell == At + 2 && G.Army[0].Oni.BlinkReady > 0 && !G.Army[0].Oni.BladeReady);

    Reset(4, 0, true);
    Spawn(Guard, 1).HP = 2000;
    G.Step();
    TestTrue(TEXT("Awakening precedes split when an enemy is in range"),
        G.Army[0].Oni.MaskReady > 0 && !G.Army[0].Oni.SplitReady && G.Army.Num() == 2);

    Reset(4, 0, true);
    G.ReplayRules = EReplayRules::Hand119Building58;
    Spawn(Guard, 1, 2).HP = 2000;
    G.Programs[0].Reset();
    Advance(3);
    TestTrue(TEXT("Earlier recordings enchant before blink"), G.Army[0].Oni.BladeActive(G.Tick) && G.Army[0].Cell == At + 2 &&
             G.Army[1].Yomi.Stacks == 1);
    Advance(16);
    TestTrue(TEXT("Earlier recordings awaken and split after landing"), G.Army[0].Oni.Stacks(G.Tick) == 1 &&
             G.Army.Num() == 4 && G.Army[2].Oni.BladeActive(G.Tick) && !G.Army[2].Oni.Hits);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZOniArtTest, "ZGame.Landscape.Oni.Blade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZOniArtTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto* Card = G.Cards.FindByPredicate([](const FCard& C) { return C.Id == 2010; });
    if (!Card)
        return false;
    if (!TestTrue(TEXT("Each form has an independent blade gesture"),
        Card->SkillClips.Num() == 1 && Card->AdvancedSpec.SkillClips.Num() == 1 &&
        Card->AdvancedSpec.SkillClips[0].Action == TEXT("skill/skill5") &&
        Card->AdvancedSpec.SkillClips[0].ReleaseMs == 240 && Card->AdvancedSpec.SteelOffset.IsSet() &&
        Card->SkillClips[0].Action == TEXT("skill/skill5") && Card->SkillClips[0].Ends.IsValidIndex(6) &&
        Card->SkillClips[0].ReleaseMs == Card->SkillClips[0].Ends[5]))
        return false;
    int32 Count = 0;
    FSoldier Enchanted;
    Enchanted.Oni.BladeUntil = Card->Oni.BladeDuration;
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        const auto& C = Card->Spec(Form);
        for (int32 K = 0; K < C.TrackCount(); ++K)
            for (int32 I = 0; I < C.Ends(K).Num(); ++I)
            {
                const FUnitFrame Frame{K, I, K == 2 || K == C.SteelTrack()};
                const auto* Blade = FOniBlade::Find(C, Frame);
                if (!TestTrue(*FString::Printf(TEXT("%s/%s/%d has a blade"), *C.Dir, *C.Action(K), I + 1),
                    Blade && (Blade->Tip - Blade->Guard).Size() > 20))
                    return false;
                FSurface Ink, Glow;
                FOniPaint{Ink, Glow, FVector::RightVector, FVector::UpVector, false}.Blade(
                    FVector::ZeroVector, 2.f, C, Frame, Enchanted, true, 4300, C.Ends(K)[I] - 1);
                if (!TestTrue(TEXT("Both passes draw finite vertices"), Ink.P.Num() > 0 && Glow.P.Num() > 0 &&
                    !Ink.P.ContainsByPredicate([](const FVector& P) { return P.ContainsNaN(); })))
                    return false;
                ++Count;
            }
    }
    for (bool Compact : {false, true})
    {
        for (int32 Ms : {-1, 0, 48, 100, 148})
        {
            TArray<FVector> Right;
            for (int32 Sign : {1,-1})
            {
                FSurface Ink, Glow;
                const int32 Age = Card->ImpactMs + Ms;
                const FSoldier Plain{};
                const auto Frame = Card->Sample(Plain, false, 0, Age, Age);
                FOniPaint{Ink, Glow, FVector::RightVector * Sign, FVector::UpVector, Compact}.Blade(
                    FVector::ZeroVector, 2.5f, *Card, Frame, Plain, false, Age, Age);
                TestEqual(TEXT("Unenchanted fan only appears at contact"), !Ink.P.IsEmpty() && !Glow.P.IsEmpty(),
                          Ms >= 0 && Ms < 148);
                Ink.P.Append(Glow.P);
                if (Sign > 0)
                    Right = MoveTemp(Ink.P);
                else
                {
                    if (Right.Num() != Ink.P.Num()) return false;
                    for (int32 I = 0; I < Right.Num(); ++I)
                        if (!FVector(Right[I].X, -Right[I].Y, Right[I].Z).Equals(Ink.P[I], .001))
                            return false;
                }
            }
        }
        auto Aura = [Compact](int32 Ms, int32 Left)
        {
            FSurface Ink, Glow;
            FOniPaint{Ink, Glow, FVector::RightVector, FVector::UpVector, Compact}.Aura(FVector::ZeroVector, Ms, Left);
            Ink.P.Append(Glow.P);
            return MoveTemp(Ink.P);
        };
        const auto First = Aura(1370, 7000);
        TestTrue(TEXT("Mask aura loops for the full buff and leaves no particles on expiry"),
            !First.IsEmpty() && First == Aura(1370 + FOniPaint::AuraPeriodMs, 5800) &&
            First != Aura(1570, 6800) && Aura(10000, 0).IsEmpty());
        FSurface MarkInk, MarkGlow;
        const FOniPaint Marks{MarkInk, MarkGlow, FVector::RightVector, FVector::UpVector, Compact};
        Marks.Cuts(FVector::ZeroVector, -1);
        Marks.Split(FVector::ZeroVector, 540, false);
        const FAtlasRect FireSheet{0, {0,0}, {1728,640}, {1./1728,1./640}};
        FSurface FireLayer;
        Marks.Fire(FVector::ZeroVector, 50, 0, 1, FireLayer, FireSheet);
        TestTrue(TEXT("No fire sprite with no stacks"), FireLayer.P.IsEmpty());
        Marks.Soul(FVector::ZeroVector, FVector::UpVector, 520, 1);
        TestTrue(TEXT("Off-window effects do not draw"), MarkInk.P.IsEmpty() && MarkGlow.P.IsEmpty());
        Marks.Cuts(FVector::ZeroVector, 110);
        Marks.Split(FVector::ZeroVector, 160, true);
        Marks.Fire(FVector::ZeroVector, 1000, 1, 1, FireLayer, FireSheet);
        Marks.Fire(FVector::ZeroVector, 1000 + FOniPaint::AuraPeriodMs, 4, 1, FireLayer, FireSheet);
        TestTrue(TEXT("Stacking grows the flames without resetting their animation"),
            FireLayer.P.Num() == 8 && FireLayer.P[4].Z > FireLayer.P[0].Z && FireLayer.UV[4] == FireLayer.UV[0]);
        Marks.Soul(FVector::ZeroVector, FVector::UpVector, 200, 1);
        TestTrue(TEXT("Oni spell passes have finite vertices"), !MarkInk.P.IsEmpty() && !MarkGlow.P.IsEmpty() &&
            !MarkInk.P.ContainsByPredicate([](const FVector& P) { return P.ContainsNaN(); }));
        for (int32 Ms : {-1, 0, 34, 55, 95, 125, 189, 250, 310, 400})
        {
            FSurface Ink, Glow;
            const FOniPaint Fx{Ink, Glow, FVector::RightVector, FVector::UpVector, Compact};
            Fx.Depart(FVector::ZeroVector, Ms);
            TestEqual(TEXT("Takeoff window"), !Ink.P.IsEmpty(), Ms >= 0 && Ms < FOniPaint::TakeoffMs);
            const int32 Before = Ink.P.Num();
            Fx.Arrive(FVector::ZeroVector, Ms);
            TestEqual(TEXT("Landing window"), Ink.P.Num() > Before, Ms >= FOniPaint::ArrivalMs && Ms < FOniPaint::EndMs);
            TestFalse(TEXT("Finite blink geometry"), Ink.P.ContainsByPredicate([](const FVector& V) { return V.ContainsNaN(); }));
        }
        TestTrue(TEXT("Body is back before the earliest strike"), FOniPaint::BlinkVisibility(-1) == 1 &&
                 FOniPaint::BlinkVisibility(0) == 0 && FOniPaint::BlinkVisibility(189) == 1);
        auto Sweep = [Compact](int32 Ms, int32 Sign)
        {
            FSurface SweepInk, SweepGlow;
            FOniPaint{SweepInk, SweepGlow, FVector::RightVector * Sign, FVector::UpVector, Compact}.Cleave(FVector::ZeroVector, Ms);
            SweepInk.P.Append(SweepGlow.P);
            return MoveTemp(SweepInk.P);
        };
        for (int32 Ms : {-82, -60, -42, -1, 280})
            TestTrue(TEXT("No crescent, flare or embers before contact or after recovery"),
                     Sweep(Ms, 1).IsEmpty() && Sweep(Ms, -1).IsEmpty());
        for (int32 Ms : {0, 16, 45, 125, 210, 242})
        {
            const auto A = Sweep(Ms, 1), B = Sweep(Ms, -1);
            if (!TestTrue(TEXT("Sweep draws for both teams"), !A.IsEmpty() && A.Num() == B.Num()))
                return false;
            double Reach = 0;
            for (int32 I = 0; I < A.Num(); ++I)
            {
                if (A[I].ContainsNaN() || !FVector(A[I].X, -A[I].Y, A[I].Z).Equals(B[I], .001))
                {
                    AddError(TEXT("Invalid or asymmetric cleave"));
                    return false;
                }
                Reach = FMath::Max(Reach, A[I].Y);
            }
            if (Ms == 0)
                TestTrue(TEXT("The edge crosses the opposing rank at contact"), Reach > 56 && Reach < 88);
        }
    }
    return TestEqual(TEXT("All registered guard, run, attack and ritual frames"), Count, 117);
}

namespace
{
// Separate the six skills, the five-stack explosion and the mirrored advanced swing.
// Use real orders and registered clips. All staging changes are confined to this preview match.
enum class EOniDemo { Blade, Slash, Blink, Curse, Split, Mask, Blast, General };
constexpr const TCHAR* OniClips[] = {TEXT("3045"), TEXT("3046"), TEXT("3047"), TEXT("3048"),
    TEXT("3049"), TEXT("3050"), TEXT("Blast"), TEXT("General")};

void StageOniBlast(const FBattle& G, const FSoldier& Caster, FSoldier& Target)
{
    const auto& R = G.Cards[Caster.Card].Spec(Caster.Form).Oni;
    Target.Yomi = {{Caster.Serial, Caster.Side, Caster.Card, Caster.Cell, Caster.Form},
                   R.MaxStacks - 1, G.Tick + BattleTime::Hz, G.Tick + R.YomiDuration,
                   G.EffectiveAttack(Caster) * R.AttackPerStack, 0};
}

bool StageOni(FBattle& G, AZTable& Board, EOniDemo Demo, bool MirrorBlink)
{
    const bool Reverse = Demo == EOniDemo::General || MirrorBlink;
    const bool Cleave = Demo == EOniDemo::Slash || Demo == EOniDemo::General;
    const bool Blink = Demo == EOniDemo::Blink;
    const bool Curse = Demo == EOniDemo::Curse;
    const bool Split = Demo == EOniDemo::Split;
    const bool Mask = Demo == EOniDemo::Mask;
    const bool Blast = Demo == EOniDemo::Blast;
    const int32 Side = Reverse ? 1 : 0;
    const int32 At = (G.Rows / 2 + 1) * G.Cols + G.Cols / 2 - 4;
    const int32 End = At + (Blink ? 2 : Curse || Mask ? 1 : 0);
    const int32 StartCell = MirrorBlink ? End : At;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Oni = Find(2010), Guard = Find(1001);
    if (Oni < 0 || Guard < 0 || !Board.Centers.IsValidIndex(End))
        return false;
    Board.March.Reset();
    Board.Scenic = !Curse && !Mask && !Blast;
    Board.Zoom = Blink ? 1.55f : Curse ? 2.f : (Mask || Blast) ? 2.25f : 2.7f;
    const FVector Mid = (Board.Centers[At] + Board.Centers[End]) * .5;
    Board.Pan = {Mid.Y - (Split || Demo == EOniDemo::Blade ? 27 : 0), Mid.X + 55};
    G.Tick = 0;
    G.Auto = G.RedAuto = false;
    for (int32 S : {0, 1})
    {
        G.Tiles[G.Castle[S]].Cooldown = 30;
        G.Programs[S].Reset();
        G.Programs[S].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    }
    G.Cards[Oni].Stars = 4;
    G.Cards[Oni].Oni.Chance = G.Cards[Oni].AdvancedSpec.Oni.Chance = Cleave ? 1.f : 0.f;
    G.Cards[Oni].Crit = G.Cards[Oni].AdvancedSpec.Crit = 0;
    const int32 Slot = Blink ? FOniRules::Blink : Split ? FOniRules::Split : Mask ? FOniRules::Mask : FOniRules::Blade;
    const bool Strike = Cleave || Curse || Blast;
    G.Programs[Side].Add(2010).Rules.Add({1, {2}, {}, {}, {}, {{1, Slot}, {Strike ? 3 : 4}}});
    if (!G.GMSpawn(Side, StartCell, Oni, Reverse || Mask).IsEmpty())
        return false;
    auto& Caster = G.Army[0];
    Caster.Cooldown = Strike ? .7f : 30.f;
    if (Demo != EOniDemo::Blade && !Mask)
        Caster.Oni.BladeUntil = G.Tick + G.Cards[Oni].Oni.BladeDuration;
    Caster.AI.NextDecision = 15;
    if (Demo == EOniDemo::Blade || Split)
        return true;
    const int32 Targets = Cleave ? 3 : Curse || Mask ? 2 : 1;
    for (int32 I = 0; I < Targets; ++I)
    {
        const int32 Cell = (Blink && !MirrorBlink) || ((Curse || Mask) && I) ? End : At;
        if (!G.GMSpawn(Mask && I ? Side : 1 - Side, Cell, Guard, false).IsEmpty())
            return false;
        auto& V = G.Army.Last();
        V.Cooldown = 30;
        if (Blink) V.HP = 500;
        if (Curse)
        {
            V.HP = I ? 96.f : 122.f;
            V.RevealHealth(0);
        }
        if (Blast)
        {
            V.HP = 5000;
            StageOniBlast(G, G.Army[0], V);
        }
    }
    return true;
}

bool VerifyOni(const FBattle& G, EOniDemo Demo)
{
    if (G.Army.IsEmpty())
        return false;
    const auto& U = G.Army[0];
    switch (Demo)
    {
    case EOniDemo::Blade: return U.Oni.BladeActive(G.Tick);
    case EOniDemo::Slash:
    case EOniDemo::General:
        return U.Oni.Cleaved && G.Army.Num() == 4 && G.Army[1].Yomi.Stacks == 1 &&
            G.Army[2].Yomi.Stacks == 1 && G.Army[3].Yomi.Stacks == 1;
    case EOniDemo::Blink: return G.Army.Num() == 2 && U.Cell == G.Army[1].Cell &&
        U.Oni.BlinkReady > G.Tick && G.Army[1].Yomi.Stacks == 1 && !U.Oni.Cleaved;
    case EOniDemo::Curse: return G.Army.Num() == 3 && G.Army[1].BlocksHeal(G.Tick);
    case EOniDemo::Split: return G.Army.Num() == 3 && G.Army[1].Oni.Owner == U.Serial && G.Army[2].Oni.Owner == U.Serial;
    case EOniDemo::Mask: return U.Oni.Stacks(G.Tick) == 2;
    case EOniDemo::Blast: return G.Impacts.ContainsByPredicate([](const FImpact& E) { return E.MageHit == EMageHit::YomiBlast; });
    }
    return false;
}
}

void AZBattleHUD::CheckOniFX()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("ZOniSmoke")))
    {
        // Condense the preview only: kill one clone with a real hit and let the other time out.
        const int32 Frame = TestStep++ - 6;
        if (Frame == -6)
        {
            Speed = Accumulator = 0;
            Game.Start(MapIndex, 312);
            if (!StageOni(Game, *Table, EOniDemo::Split, false))
            {
                UE_LOG(LogTemp, Error, TEXT("Oni smoke preview spawn failed"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[Game.Army[0].Card].Oni.CloneDuration = 2 * BattleTime::Hz;
        }
        SamplePreview(Frame);
        if (Frame == 48 && Game.Army.Num() == 3)
        {
            Game.Army[1].HP = 1;
            Game.Cast(2, 1);
        }
        if ((Frame == 50 && (Game.Army.Num() != 2 || Game.Deaths.Num() != 1 || !Game.Deaths[0].Unit.Oni.Clone())) ||
            (Frame == 83 && (Game.Army.Num() != 1 || !Game.Deaths.IsEmpty() || Game.Kills[1] != 1)))
        {
            UE_LOG(LogTemp, Error, TEXT("Oni smoke preview invalid removal at frame %d"), Frame);
            TestStep = INDEX_NONE;
            return;
        }
        if (Frame >= 0 && Frame < 111 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("OniSmoke-%03d.png"), Frame), true, false);
        if (Frame == 111)
        {
            UE_LOG(LogTemp, Display, TEXT("Oni smoke preview OK"));
            TestStep = INDEX_NONE;
        }
        return;
    }
    const bool BlinkOnly = FParse::Param(FCommandLine::Get(), TEXT("ZOniBlink"));
    const bool MaskOnly = FParse::Param(FCommandLine::Get(), TEXT("ZOniMask"));
    const bool FireOnly = FParse::Param(FCommandLine::Get(), TEXT("ZOniFire"));
    if (BlinkOnly || MaskOnly || FireOnly || FParse::Param(FCommandLine::Get(), TEXT("ZOniReel")))
    {
        const int32 Count = FireOnly ? 210 : MaskOnly ? 336 : 60, Warmup = 6;
        const bool MirrorBlink = BlinkOnly && FParse::Param(FCommandLine::Get(), TEXT("ZOniGeneral"));
        const int32 Clip = FireOnly ? int32(EOniDemo::Blast) : MaskOnly ? int32(EOniDemo::Mask) :
            BlinkOnly ? int32(EOniDemo::Blink) : TestStep / (Count + Warmup);
        const int32 Frame = TestStep % (Count + Warmup) - Warmup;
        const auto Demo = EOniDemo(Clip);
        if (Frame == -Warmup)
        {
            Speed = Accumulator = 0;
            Game.Start(MapIndex, 312);
            if (!StageOni(Game, *Table, Demo, MirrorBlink))
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot stage Oni %s"), OniClips[Clip]);
                TestStep = INDEX_NONE;
                return;
            }
            if (FireOnly)
            {
                // Let five actual hits build the fire instead of staging the last hit.
                Game.Army[1].Yomi = {};
                Game.Cards[Game.Army[1].Card].HP = Game.Army[1].HP;
                Table->Zoom = Mobile ? 1.f : 2.75f;
            }
            if (BlinkOnly || MaskOnly)
            {
                Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZOniHUD"));
                Table->Zoom = Table->Scenic ? 2.25f : 1.f;
            }
        }
        SamplePreview(Frame);
        if (FireOnly && Frame >= 0 && Frame % 12 == 0 && Game.Army.Num() == 2)
        {
            const int32 Ms = Game.Tick * BattleTime::Ms + FMath::RoundToInt(Accumulator * 1000);
            UE_LOG(LogTemp, Display, TEXT("Fire frame %d stacks %d"), Frame, Game.Army[1].VisibleMarks(Game.Tick, Ms).Stacks);
        }
        if ((FireOnly ? Frame == 192 : Frame == 39) && !VerifyOni(Game, Demo))
        {
            UE_LOG(LogTemp, Error, TEXT("Missing Oni effect %s"), OniClips[Clip]);
            TestStep = INDEX_NONE;
            return;
        }
        if (Frame == 39 && Demo == EOniDemo::Curse)
        {
            const FFixed Before = Game.Army[1].HP, Control = Game.Army[2].HP;
            if (!Game.Cast(1, 1).IsEmpty() || Game.Army[1].HP != Before || Game.Army[2].HP <= Control)
            {
                UE_LOG(LogTemp, Error, TEXT("Oni curse comparison failed"));
                TestStep = INDEX_NONE;
                return;
            }
            UE_LOG(LogTemp, Display, TEXT("Oni healing: cursed %.1f -> %.1f, control %.1f -> %.1f"),
                   double(Before), double(Game.Army[1].HP), double(Control), double(Game.Army[2].HP));
        }
        if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        {
            const auto* Label = FireOnly ? (Mobile ? TEXT("FireMobile") : TEXT("Fire")) :
                MaskOnly ? TEXT("MaskLoop") : !BlinkOnly ? OniClips[Clip] : Mobile ? TEXT("BlinkMobile") :
                MirrorBlink ? TEXT("BlinkGeneral") : TEXT("Blink");
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("OniSkill-%s-%03d.png"), Label, Frame), true, false);
        }
        if (Frame == Count - 1)
            UE_LOG(LogTemp, Display, TEXT("Oni capture OK %s"), OniClips[Clip]);
        if (++TestStep == (BlinkOnly || MaskOnly || FireOnly ? 1 : UE_ARRAY_COUNT(OniClips)) * (Count + Warmup))
            TestStep = INDEX_NONE;
        return;
    }
    const bool Walk = FParse::Param(FCommandLine::Get(), TEXT("ZOniRun"));
    const bool Poses = FParse::Param(FCommandLine::Get(), TEXT("ZOniPoses"));
    const bool Pair = FParse::Param(FCommandLine::Get(), TEXT("ZYomiPair"));
    const bool Plain = Poses && FParse::Param(FCommandLine::Get(), TEXT("ZOniSteel"));
    const bool Blast = FParse::Param(FCommandLine::Get(), TEXT("ZOniBlast"));
    const bool Slash = FParse::Param(FCommandLine::Get(), TEXT("ZOniSlash"));
    const bool Reverse = FParse::Param(FCommandLine::Get(), TEXT("ZOniGeneral"));
    if (!TestStep)
    {
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Tick = 0;
        Game.Army.Reset();
        Table->March.Reset();
        const int32 At = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2 - 4;
        const auto Mid = Poses ? (Table->Centers[At] + Table->Centers[At + 1]) * .5 : Table->Centers[At];
        Table->Pan = {Mid.Y, Mid.X + 55};
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZOniHUD"));
        Table->Zoom = Table->Scenic ? (Walk ? 1.7f : 2.7f) : 1.f;
        for (int32 Cell : Game.Castle)
            Game.Tiles[Cell].Cooldown = 30;
        const int32 Index = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2010; });
        if (Slash)
        {
            // Force only the preview's proc. One caster against three stationary targets on one tile.
            const int32 Guard = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
            Game.Cards[Index].Oni.Chance = Game.Cards[Index].AdvancedSpec.Oni.Chance = 1;
            Game.Programs[Reverse].Add(2010).Rules.Add({1, {2}, {}, {}, {}, {{1, 5}, {3}}});
            Game.Programs[!Reverse].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            for (int32 I = 0; I < 4; ++I)
            {
                if (!Game.GMSpawn(I ? !Reverse : Reverse, At, I ? Guard : Index, !I && Reverse).IsEmpty())
                {
                    UE_LOG(LogTemp, Error, TEXT("Oni cleave preview spawn failed"));
                    TestStep = INDEX_NONE;
                    return;
                }
                Game.Army.Last().Cooldown = I ? 30 : .7f;
                if (I)
                    Game.Army.Last().HP = 500;
            }
        }
        else for (int32 Side : {0,1})
        {
            if (Pair && Side)
                Game.Programs[Side].Add(2010).Rules.Add({1, {2}, {}, {}, {}, {{3}}});
            else
                Game.Programs[Side].Add(2010).Rules.Add({1, {2}, {}, {}, {}, {{1, 5}, {3}}});
            const int32 Cell = At + (Walk ? (Side ? 2 : -2) : Poses ? Side : 0);
            Game.Tiles[Cell].Terrain = 0;
            if (!Game.GMSpawn(Side, Cell, Index, Pair || (Side == 1 && !Plain)).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Oni preview spawn failed"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Army.Last().Cooldown = .95f;
            if (Blast && Side)
            {
                StageOniBlast(Game, Game.Army[0], Game.Army[1]);
                StageOniBlast(Game, Game.Army[1], Game.Army[0]);
            }
            if (Poses)
                Game.Army.Last().Oni.BladeUntil = Plain || (Pair && Side) ? 0 : Game.Tick + Game.Cards[Index].Oni.BladeDuration;
            if (Blast || Walk)
                Game.Army.Last().HP = 5000;
        }
    }
    const int32 Frame = TestStep++ - 10;
    if (Walk && Frame > 0 && Game.Army.Num() == 2)
        for (int32 I : {0,1})
        {
            const auto& U = Game.Army[I];
            const auto& Pose = Table->March[I];
            if (Pose.Moving())
            {
                const auto& C = Game.Cards[U.Card].Spec(U.Form);
                const float Phase = Pose.RunPhase(Accumulator * BattleTime::Hz);
                const auto Cel = C.Sample(U, true, Phase, U.MotionMs(Game.Tick), U.AttackAge * 1000);
                if (Cel.Track == 1)
                    UE_LOG(LogTemp, Display, TEXT("Oni stride %d side %d cel %d"), Frame - 1, I, Cel.Index + 1);
            }
        }
    if (Poses && Frame >= 0)
    {
        // Step through every guard and swing pose, including cels shorter than one 30 fps capture.
        Game.Tick = 24 + FMath::Min(Frame, 6) * 7 + FMath::Max(0, Frame - 6);
        Accumulator = 0;
        for (auto& U : Game.Army)
        {
            const auto& Clip = Game.Cards[U.Card].Spec(U.Form).Frames[2];
            U.Oni.EnchantedSwing = U.Oni.BladeActive(Game.Tick);
            const int32 I = Frame - 6;
            U.AttackAge = Clip.IsValidIndex(I) ? ((I ? Clip[I-1] : 0) + Clip[I]) * .0005f : 10.f;
        }
    }
    else if (!Poses)
        SamplePreview(Frame);
    if (Slash && Frame == 32 && (Game.Army.Num() != 4 || !Game.Army[0].Oni.Cleaved ||
        Game.Army[1].Yomi.Stacks != 1 || Game.Army[2].Yomi.Stacks != 1 || Game.Army[3].Yomi.Stacks != 1))
    {
        UE_LOG(LogTemp, Error, TEXT("Oni cleave preview expected one strike per opponent"));
        TestStep = INDEX_NONE;
        return;
    }
    const int32 End = Poses ? 21 : Slash ? 54 : 90;
    if (Frame >= 0 && Frame < End && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Oni%s-%s-%03d.png"),
            Slash ? (Reverse ? TEXT("GeneralSlash") : TEXT("Slash")) :
            Pair ? (Poses ? TEXT("PairPose") : Walk ? TEXT("PairRun") : TEXT("Pair")) :
            Plain ? TEXT("Steel") : Poses ? TEXT("Pose") : Walk ? TEXT("Run") : Blast ? TEXT("Blast") : TEXT("Blade"), Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    if (Frame == End)
    {
        if (!Slash && (Game.Army.Num() != 2 || Game.Army[0].Oni.BladeActive(Game.Tick) == Plain || Game.Army[1].Oni.BladeActive(Game.Tick) == (Plain || Pair) ||
            (!Walk && !Poses && Game.Impacts.IsEmpty())))
        {
            UE_LOG(LogTemp, Error, TEXT("Oni cast or contact missing"));
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("Oni preview OK"));
        }
        TestStep = INDEX_NONE;
    }
}
#endif
