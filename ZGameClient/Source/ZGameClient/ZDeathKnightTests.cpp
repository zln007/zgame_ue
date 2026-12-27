#include "ZDeathKnightVisual.h"
#include "ZArmyBannerVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

void AZBattleHUD::CheckDeathKnightFX()
{
    const bool Advanced = FParse::Param(FCommandLine::Get(), TEXT("ZCommander"));
    const bool Group = FParse::Param(FCommandLine::Get(), TEXT("ZFearGroup"));
    const bool Banner = FParse::Param(FCommandLine::Get(), TEXT("ZUndeadBanner"));
    if (!TestStep)
    {
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Tick = 0;
        Game.Army.Reset();
        Game.Fallen.Reset();
        if (Banner)
        {
            using E = Equipment::EEffect;
            Game.Loadouts[0] = {{0, int32(E::SoulHelm), int32(E::BloodBlade), int32(E::NightBanner)}};
            if (!Game.HasSet(0, Equipment::UndeadCourt))
            {
                UE_LOG(LogTemp, Error, TEXT("Use -ZCheckHand for the Undead Court preview"));
                TestStep = INDEX_NONE;
                return;
            }
        }
        for (int32 Cell : Game.Castle) Game.Tiles[Cell].Cooldown = 30;
        for (auto& C : Game.Cards) C.Speed = C.AdvancedSpec.Speed = 0;
        const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        for (int32 Cell : {Center - 1, Center, Center + 1}) Game.Tiles[Cell].Terrain = 0;
        auto Find = [&](int32 Id) { return Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
        const int32 Knight = Find(2007), Guard = Find(1001);
        Game.Cards[Knight].Stars = 4;
        Game.Programs[0].Remove(2007);
        Game.Programs[1].Add(1001);
        if (!Game.GMSpawn(0, Center, Knight, Advanced).IsEmpty() ||
            !Game.GMSpawn(1, Center, Guard, false).IsEmpty() ||
            !Game.GMSpawn(0, Center, Find(2001), false).IsEmpty() ||
            !Game.GMSpawn(1, Center + 1, Guard, false).IsEmpty() ||
            (Group && !Game.GMSpawn(1, Center, Guard, false).IsEmpty()))
        {
            UE_LOG(LogTemp, Error, TEXT("Death knight preview needs open cells on map 101"));
            TestStep = INDEX_NONE;
            return;
        }
        for (auto& U : Game.Army) U.Cooldown = 30;
        Game.Army[0].HP = 180;
        if (Banner) Game.Army[0].Knight.FearReady = Game.Army[0].Knight.PactReady = 30 * BattleTime::Hz;
        Game.Army[1].Cooldown = 3.1f;
        Game.Army[2].HP = 64;
        Game.Army[3].HP = 1; // Let the revived archer demonstrate a real soul refund.
        Game.Fallen.Add_GetRef({1, Guard, Center - 1, INDEX_NONE, EUnitForm::Base}).ContactMs = -600;
        Game.Fallen.Add_GetRef({0, Find(1003), Center + 1, INDEX_NONE, EUnitForm::Base}).ContactMs = -500;
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZKnightHUD"));
        if (!Table->Scenic)
            SelectedSoldier = Game.Army[0].Serial;
        Table->Zoom = Mobile ? 1.8f : 2.15f;
        if (Banner) Table->Zoom = Table->Scenic ? 1.68f : 1.f;
        const auto Mid = Table->Centers[Center];
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    SamplePreview(Frame);
    if (Banner)
    {
        if (Frame == 70 || Frame == 355)
        {
            UE_LOG(LogTemp, Display, TEXT("Undead Court preview frame=%d banners=%d"), Frame, Game.ArmyBanners.Num());
            if (Game.ArmyBanners.IsEmpty() != (Frame == 355))
                UE_LOG(LogTemp, Error, TEXT("Unexpected banner lifetime in preview"));
        }
        if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (FParse::Param(FCommandLine::Get(), TEXT("ZKnightSequence")) || (Frame <= 65 && Frame % 5 == 0) ||
             Frame == 90 || Frame == 176 || Frame == 318 || Frame == 355))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("UndeadBanner-%03d.png"), Frame), true, false);
        if (Frame >= 356) TestStep = INDEX_NONE;
        return;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (FParse::Param(FCommandLine::Get(), TEXT("ZKnightSequence")) || Frame == 24 || Frame == 37 ||
         Frame == 49 || Frame == 82 || Frame == 98 || Frame == 122 || Frame == 140 || Frame == 158 || Frame == 173))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("DeathKnightFX-%s-%s-%03d.png"),
            Group ? TEXT("Group") : Advanced ? TEXT("Lord") : TEXT("Rider"), Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    if (Frame >= 180) TestStep = INDEX_NONE;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDeathKnightTest, "ZGame.Landscape.DeathKnight.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZDeathKnightTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Knight = Find(2007), Guard = Find(1001), Mage = Find(1007), Bone = Find(2001);
    if (Knight < 0 || Guard < 0 || Mage < 0 || Bone < 0) return false;
    const auto& C = G.Cards[Knight];
    const auto& R = C.Knight;
    constexpr int32 Second = BattleTime::Hz;
    TestTrue(TEXT("Both riders load 1026/1044, 3054/3056, 1071 and 1072"),
        R.ArmyCD == 35 * Second && R.Lifetime == 30 * Second && R.Refund == Second &&
        R.FearChance == .5f && R.FearTicks == 6 * Second && R.FearCD == 5 * Second &&
        R.DarkAura == .3f && R.Heal == .8f && R.Attack == .8f && R.PactTicks == 10 * Second &&
        R.PactCD == 10 * Second && C.AdvancedSpec.Knight.Invulnerable == 5 * Second);
    for (auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        const auto& Spec = C.Spec(Form);
        const auto& Rules = Spec.Knight;
        TestTrue(TEXT("Star skills in the card and the battle agree"),
            C.StarSkills[Rules.Fear - 1].Name == TEXT("恐惧领域") && C.StarSkills[Rules.Fear - 1].BaseCooldown == 5 &&
            C.StarSkills[Rules.Souls - 1].Name == TEXT("亡魂领域") && !C.StarSkills[Rules.Souls - 1].BaseCooldown &&
            C.StarSkills[Rules.Aura - 1].Name == TEXT("黑暗光环") && C.StarSkills[Rules.Pact - 1].Name == TEXT("死亡契约"));
        TestTrue(TEXT("Trait, star gates, and automatic pact"),
            Spec.CastMode(Rules.Army, 0) == ECastMode::AI && Spec.CastMode(Rules.Souls, 4) == ECastMode::Unavailable &&
            Spec.CastMode(Rules.Fear, Rules.Fear - 1) == ECastMode::Unavailable && Spec.CastMode(Rules.Fear, Rules.Fear) == ECastMode::AI &&
            Spec.CastMode(Rules.Pact, Rules.Pact - 1) == ECastMode::Unavailable && Spec.CastMode(Rules.Pact, Rules.Pact) == ECastMode::Automatic);
        for (int32 Slot : {Rules.Army, Rules.Fear, Rules.Pact})
            TestTrue(TEXT("Every cast has an animation"), Spec.SkillClips.ContainsByPredicate(
                [Slot](const FSkillClip& Clip) { return Clip.Slots.Contains(Slot); }));
    }
    int32 Cell = 0;
    auto Reset = [&](int32 Stars, int32 Slot)
    {
        G.Start(G.MapFor(false), 784);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles) T.Terrain = 0;
        for (int32 Side : {0,1})
        {
            G.Tiles[G.Castle[Side]].Cooldown = 90;
            G.Programs[Side].Reset();
            for (int32 Id : {1001,1007,2001,2007})
                G.Programs[Side].Add(Id).Rules.Add({11, {2}, {}, {}, {}, {{4}}});
        }
        for (auto& Card : G.Cards)
            Card.Speed = Card.AdvancedSpec.Speed = Card.Crit = Card.AdvancedSpec.Crit = 0;
        G.Cards[Knight].Stars = Stars;
        G.Cards[Mage].Stars = 2;
        if (Slot >= 0)
            G.Programs[0].Add(2007).Rules.Add({12, {2}, {}, {}, {16}, {{1,Slot}, {4}}});
    };
    auto Add = [&](int32 Index, int32 Side = 0, int32 D = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("Fixture placement"), G.GMSpawn(Side, Cell + D, Index, Advanced).IsEmpty() &&
            G.Army.Last().Cell == Cell + D);
        G.Army.Last().Cooldown = 60;
        return G.Army.Last();
    };
    auto Through = [&](int32 N) { while (G.Tick < N && G.Winner == -2) G.Step(); };
    auto Body = [&](int32 Side, int32 D, int32 Stars)
    {
        G.Fallen.Add({Side, Guard, Cell + D, INDEX_NONE, EUnitForm::Base, INDEX_NONE, INDEX_NONE, Stars});
    };

    Reset(4, -1);
    Add(Knight);
    Add(Guard, 1);
    Body(1, 0, 2);
    G.Step();
    TestTrue(TEXT("Neither active skill fires from a hold order"),
        !G.Army[0].SkillSlot && G.Fallen[0].ReservedBy < 0);

    Reset(1, 5);
    Add(Knight);
    Add(Knight);
    Body(0, 1, 3);
    G.Step();
    TestTrue(TEXT("Only one caster reserves the neighboring remains"), G.Army[0].SkillSlot == 5 &&
        G.Fallen[0].ReservedBy == G.Army[0].Serial && !G.Army[1].Knight.ArmyReady);
    G.Army[0].Frost.Until = 2 * Second;
    Through(1 + R.ReleaseTicks);
    TestTrue(TEXT("Freezing on release frees all reserved bodies"), G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);

    for (bool Promoted : {false, true})
    {
        for (int32 Stars : {R.Souls - 1, R.Souls})
        {
            Reset(4, -1);
            auto& Rider = Add(Knight, 0, 0, Promoted);
            Rider.HandStars = Stars;
            Rider.Knight.ArmyReady = 5 * Second;
            Add(Guard, 1, 1).HP = 0;
            G.Step();
            const bool Unlocked = Stars >= R.Souls;
            TestTrue(TEXT("Soul refund and trail start at the configured hand star"),
                G.Army[0].Knight.ArmyReady == 5 * Second - (Unlocked ? R.Refund : 0) &&
                G.SoulTrails.Num() == (Unlocked ? 1 : 0));
        }
        Reset(R.Souls, R.Army);
        Add(Knight, 0, 0, Promoted);
        Add(Mage, 0, -1);
        Add(Mage, 0, -1);
        Body(1, 0, 0);
        Body(0, 1, 2);
        Body(1, 2, 4);
        const auto& Rules = C.Spec(G.Army[0].Form).Knight;
        const int32 Release = 1 + Rules.ReleaseTicks;
        Through(Release - 1);
        TestTrue(TEXT("Two arcane auras reduce the 35s cooldown once at windup"),
            G.Army.Num() == 3 && G.Army[0].Knight.ArmyReady == 1 + 630 && G.Fallen[2].ReservedBy < 0);
        G.Step();
        if (!TestTrue(TEXT("Both sides rise in the seven-cell area only"), G.Army.Num() == 5 && G.Fallen.Num() == 1))
            return false;
        const int32 Raised = G.Army[3].Serial;
        TestTrue(TEXT("Raised soldiers keep original star level and fight as undead without a camp"),
            G.Army[3].Stars(G.Cards[Guard]) == 0 && G.Army[4].Stars(G.Cards[Guard]) == 2 &&
            G.Army[3].Side == 0 && G.Army[3].Home < 0 && G.Race(G.Army[3]) == 2 &&
            G.Army[4].AI.Revived && G.Army[4].HP == G.MaxHP(G.Army[4]) &&
            G.Army[3].Invincible(Release) == Promoted && !G.Army[3].Invincible(Release + 5 * Second));
        G.Army[4].HP = 0;
        G.Step();
        TestTrue(TEXT("Raised units leave no body but souls still refund a second"),
            G.Fallen.Num() == 1 && G.Army[0].Knight.ArmyReady == 1 + 630 - Second);
        Through(Release + 30 * Second);
        TestTrue(TEXT("Only the promoted army persists, expiry never counts as a kill or soul"),
            bool(G.Soldier(Raised)) == Promoted && !G.Kills[1] && G.Army[0].Knight.ArmyReady == 1 + 630 - Second);
    }

    Reset(1, 5);
    Add(Knight).SealUntil = 2;
    Body(1, 0, 1);
    G.Step();
    TestTrue(TEXT("Seal prevents starting an army"), !G.Army[0].Knight.ArmyReady && G.Fallen[0].ReservedBy < 0);
    Through(3);
    TestTrue(TEXT("Release may start after seal expires"), G.Fallen[0].ReservedBy == G.Army[0].Serial);
    G.Tiles[Cell].Terrain = 102;
    for (int32 Near : G.Tiles[Cell].Adjacent) G.Tiles[Near].Terrain = 102;
    Through(3 + R.ReleaseTicks);
    TestTrue(TEXT("A blocked landing preserves the body and frees its reservation"),
        G.Army.Num() == 1 && G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);

    Reset(R.Fear, R.Fear);
    Add(Knight);
    Add(Guard, 1);
    Add(Guard, 1);
    Add(Guard, 1).ShieldUntil = 80;
    Add(Guard, 1, 1);
    Through(1 + R.ReleaseTicks);
    TestTrue(TEXT("AI casts fear on its own slot and leaves souls without cooldown"),
        G.Army[0].SkillSlot == R.Fear && G.Army[0].Knight.ReadyAt(R, R.Fear) == 1 + R.FearCD &&
        !G.Army[0].Knight.ReadyAt(R, R.Souls));
    TestTrue(TEXT("One ground ring per locked cell regardless of victim count"),
        G.FearBursts.Num() == 1 && G.FearBursts[0].Cell == Cell && G.FearBursts[0].StartMs == G.Tick * BattleTime::Ms);
    TestTrue(TEXT("The skull effect starts separately on each affected enemy, excluding allies and immune units"),
        G.Army[1].Fear.StartMs == G.Tick * BattleTime::Ms && G.Army[2].Fear.StartMs == G.Army[1].Fear.StartMs &&
        G.Army[0].Fear.StartMs < 0 && G.Army[3].Fear.StartMs < 0 && G.Army[4].Fear.StartMs == G.Army[1].Fear.StartMs);
    TestTrue(TEXT("Fear affects enemy occupants only and does not change attack speed"),
        G.Army[0].Knight.FearReady == 1 + 5 * Second && !G.Army[0].Fear.Active(G.Tick) &&
        G.Army[1].Fear.Until == G.Tick + 6 * Second && G.Army[2].Fear.Chance == .5f &&
        !G.Army[3].Fear.Active(G.Tick) && G.Army[4].Fear.Active(G.Tick) && G.AttackRate(G.Army[1]) == 1);
    G.Programs[1].Add(1001).Rules.Add({13, {2}, {}, {}, {9}, {{3}}});
    G.Army[1].Fear.Chance = 1;
    G.Army[1].Cooldown = 0;
    const FFixed HP = G.Army[0].HP;
    G.Step();
    TestTrue(TEXT("A failed attack spends a swing, no damage or on-hit effect"),
        G.Army[1].Fear.MissedAt == G.Tick && G.Army[1].Cooldown > 0 && G.Army[0].HP == HP && G.Impacts.IsEmpty());
    G.Army[1].Fear.Until = G.Tick + 1;
    G.Army[1].Cooldown = 0;
    Through(G.Tick + 2);
    TestTrue(TEXT("Attack resumes when fear expires"), G.Army[0].HP < HP);
    Through(1 + R.ReleaseTicks + FFearBurst::LifetimeMs / BattleTime::Ms);
    TestTrue(TEXT("The hex effect finishes independently of buff 120"),
        G.FearBursts.IsEmpty() && G.Army[2].Fear.Active(G.Tick));

    for (bool Promoted : {false, true})
    {
        Reset(4, -1);
        Add(Knight, 0, 0, Promoted).HP = 100;
        Add(Guard, 1).HP = 1;
        Add(Guard, 0, 4);
        G.Step();
        TestTrue(TEXT("An enemy alone in reach cannot start Pact or spend its cooldown"),
            !G.Army[0].SkillSlot && G.Army[0].Knight.Victim == INDEX_NONE && !G.Army[0].Knight.PactReady);

        Reset(4, -1);
        G.Programs[0].Add(2007).Rules.Add({14, {2}, {}, {}, {FAIRef::NearestEnemyUnit}, {{3}}});
        Add(Knight, 0, 0, Promoted).HP = 100;
        const int32 Enemy = Add(Guard, 1).Serial;
        G.Army[1].HP = 1;
        const int32 Ally = Add(Guard, 0, 3).Serial;
        G.Army[2].HP = 50;
        G.Step();
        const int32 Release = 1 + C.Spec(G.Army[0].Form).Knight.ReleaseTicks;
        TestTrue(TEXT("Pact locks the ally even when the attack order selects a weaker enemy"),
            G.Army[0].AI.Selected.Id == Enemy && G.Army[0].SkillSlot == R.Pact && G.Army[0].Knight.Victim == Ally);
        Through(Release);
        TestTrue(TEXT("Only the friendly donor is consumed"),
            G.Soldier(Enemy) && G.Soldier(Enemy)->HP == 1 && !G.Soldier(Ally) && G.Army[0].HP == 140 &&
            G.SoulTrails.Num() == 1 && G.SoulTrails[0].Pact && G.SoulTrails[0].Donor == Ally);

        Reset(4, -1);
        Add(Knight, 0, 0, Promoted).HP = 100;
        Add(Guard).HP = 50;
        Add(Guard).HP = 80;
        G.Step();
        TestEqual(TEXT("Pact starts with the weaker ally"), G.Army[0].Knight.Victim, G.Army[1].Serial);
        G.Army[1].Side = 1;
        Through(Release);
        TestTrue(TEXT("A donor that changes sides cancels the transfer without retargeting"),
            G.Army.Num() == 3 && G.Army[1].HP == 50 && G.Army[2].HP == 80 && G.Army[0].HP == 100 &&
            G.Army[0].Knight.Pacts.IsEmpty() && G.SoulTrails.IsEmpty());
    }

    Reset(4, -1);
    Add(Knight).HP = 100;
    Add(Guard).HP = 10;
    Add(Bone).HP = 100;
    G.Army[2].RaisedAt = 0;
    G.Army[2].ExpiresAt = 600;
    Add(Mage, 0, 1);
    Add(Guard, 1, 1);
    Add(Guard, 0, 2);
    G.IndexArmy();
    const int32 Donor = G.Army[2].Serial;
    const FFixed FirstBonus = G.EffectiveAttack(G.Army[2]) * .8f;
    const FFixed Power = G.EffectiveAttack(G.Army[0]);
    TestTrue(TEXT("Dark aura boosts self and nearby allies only"),
        FixedNear(Power, C.Attack * 1.3f) && G.Auras(G.Army[1]).Dark == .3f &&
        G.Army[2].Raised() && G.Auras(G.Army[2]).Dark == .3f && G.Auras(G.Army[3]).Dark == .3f &&
        !G.Auras(G.Army[4]).Dark && !G.Auras(G.Army[5]).Dark);
    Through(1 + R.ReleaseTicks);
    if (!TestTrue(TEXT("Pact prefers a temporary soldier, heals and adds its attack once"),
        G.Army.Num() == 5 && G.Army[0].HP == 180 && G.Army[0].Knight.PactReady == 181 &&
        FixedNear(G.EffectiveAttack(G.Army[0]), Power + FirstBonus) && G.Fallen.IsEmpty() && !G.Kills[1]))
        return false;
    TestTrue(TEXT("Sacrifice keeps the victim serial and has its own healing cue"),
        G.SoulTrails.Num() == 1 && G.SoulTrails[0].Donor == Donor && G.Army[0].HealEffectAt == INDEX_NONE);
    Through(181 + BattleTime::DecisionPeriod - 1);
    if (!TestTrue(TEXT("Next AI decision starts the second pact"), G.Army[0].SkillSlot == R.Pact &&
        G.Army[0].Knight.Cell == Cell)) return false;
    Through(G.Army[0].CastingUntil - R.CastTicks + R.ReleaseTicks);
    TestTrue(TEXT("Arcane aura permits overlapping pact stacks"), G.Army[0].Knight.Pacts.Num() == 2 &&
        G.Army[0].HP == 188 && G.EffectiveAttack(G.Army[0]) > Power + FirstBonus);
    Through(1 + R.ReleaseTicks + R.PactTicks);
    if (!TestTrue(TEXT("Each stack expires independently"), G.Army[0].Knight.Pacts.Num() == 1)) return false;
    const uint32 Hash = G.StateHash();
    G.Army[0].Knight.Pacts[0].Attack += 1;
    TestNotEqual(TEXT("Pact state participates in deterministic playback"), G.StateHash(), Hash);

    Reset(R.Souls, R.Army);
    Add(Knight);
    Add(Mage, 0, 1);
    Add(Guard, 1, 1);
    Body(0, 1, 1);
    G.Step();
    G.Army[1].HP = 0;
    G.Army[2].HP = 0;
    G.Step();
    TestTrue(TEXT("Ally and enemy deaths refund separately without changing the cast duration"),
        G.Army[0].Knight.ArmyReady == 591 && G.Army[0].CastDuration[5] == 630 &&
        !G.ArcaneAura(G.Army[0]) && G.SkillCooldown(G.Army[0], R.ArmyCD) == 700 && G.SoulTrails.Num() == 2);
    TestEqual(TEXT("Soul collection leaves both new corpses and the reserved corpse"), G.Fallen.Num(), 3);
    Reset(0, -1);
    Add(Knight).Knight.ArmyReady = 10;
    Add(Guard, 1, 1).HP = 0;
    G.Step();
    TestTrue(TEXT("No passive souls or aura on zero-star troops"), G.Army[0].Knight.ArmyReady == 10 &&
        !G.Auras(G.Army[0]).Dark && G.SoulTrails.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZArmyBannerTest, "ZGame.Landscape.DeathKnight.UndeadBanner",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZArmyBannerTest::RunTest(const FString&)
{
    const FAtlasRect Sheet{0, {}, {256, 256}, {1./256, 1./256}};
    const auto Foot = FVector::ZeroVector;
    for (const bool Reduced : {false, true})
    {
        auto Sample = [&](int32 Age, bool Flip = false)
        {
            FSurface Ink, Glow;
            FArmyBannerVisual(Age, 10000 - Age).Standard(Ink, Glow, Sheet, Foot, FVector::UpVector, Flip, Reduced);
            return Ink;
        };
        const auto Start = Sample(90), Land = Sample(220), Hold = Sample(1200), Mirror = Sample(1200, true);
        const auto Wind = Sample(1500), Seek = Sample(1200);
        if (!TestTrue(TEXT("The standard descends and plants on the cast tile"),
            Start.P.Num() > 4 && Start.P[1].Z > 75 && Land.P[1].Z < 0 && Hold.P[1].Z < 0)) return false;
        TestTrue(TEXT("Moving hem, anchored spear and mirrored cloth"),
            Hold.P[1].Equals(Wind.P[1], .01) && !Hold.P.Last().Equals(Wind.P.Last(), .1) &&
            FMath::IsNearlyZero(Hold.P.Last().Y + Mirror.P.Last().Y, .01));
        for (int32 Age = 10; Age < 10000; Age += 20)
        {
            const auto Mesh = Sample(Age);
            // The rigid strip ends beyond the two clasps. Both strips share the same pair of vertices.
            if (Mesh.P.Num() < 6 || Mesh.Indices.Num() < 12 || Mesh.UV[2].X != .25 || Mesh.UV[3].X != .25 ||
                !FMath::IsNearlyEqual((Mesh.P[2] - Mesh.P[0]).Size(), 64 * .58, .001) ||
                Mesh.Indices[4] != 3 || Mesh.Indices[5] != 2 || Mesh.Indices[6] != 2 || Mesh.Indices[7] != 3)
            {
                AddError(FString::Printf(TEXT("Broken cloth attachment at %d ms"), Age));
                return false;
            }
        }
        TestTrue(TEXT("Seeking recreates the exact cloth and expiry clears it"),
            Hold.P == Seek.P && Hold.Colors == Seek.Colors && Sample(10000).P.IsEmpty());
    }
    const auto Ring = [&](int32 Age) { return FArmyBannerVisual(Age, 10000 - Age).Circle(Sheet, Foot, 448); };
    return TestTrue(TEXT("Seal spreads from impact, turns on the ground and disappears"),
        Ring(150).Alpha == 0 && Ring(300).X.Size() < Ring(600).X.Size() &&
        FMath::IsNearlyEqual(Ring(900).X.Size(), 448., .01) && Ring(900).X.Z == 0 && Ring(900).Y.Z == 0 &&
        !Ring(900).X.Equals(Ring(1500).X) && Ring(10000).Alpha == 0);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZDeathKnightArtTest, "ZGame.Landscape.DeathKnight.Effects",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZDeathKnightArtTest::RunTest(const FString&)
{
    for (bool Mobile : {false, true})
    {
        FSurface Ink, Glow;
        FDeathKnightPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, Mobile};
        const auto P = FVector::ZeroVector;
        FSurface Fog, Face;
        const FAtlasRect Mist{0, {}, {960,800}, {1./960,1./800}};
        const FAtlasRect Skull{0, {}, {256,256}, {1./256,1./256}};
        const FAtlasRect Runes{0, {}, {256,256}, {1./256,1./256}};
        FX.Soul(P, FX.X * 24, 800);
        FX.Rise(P, 950, false);
        FX.Field(P, FFearBurst::LifetimeMs);
        FX.FearMask(P, FFearBurst::LifetimeMs, INDEX_NONE, Fog, Mist, Face, Skull);
        FX.Sacrifice(P, P, 1160, Fog, Mist);
        TestTrue(TEXT("No residual mist or skull"), Fog.P.IsEmpty() && Face.P.IsEmpty());
        const auto Tint = FX.RaisedTint(2050, 4000);
        TestTrue(TEXT("Crimson bodies keep their depth, fade to zero at expiry"),
            Tint.A == 1 && Tint.R > Tint.G * 4 && Tint.R > Tint.B * 4 && FX.RaisedTint(30000, 0).A == 0);
        TestTrue(TEXT("No lingering effects after expiry"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
        for (bool Advanced : {false, true})
        {
            const int32 Before = Ink.P.Num();
            FX.Blade(P, FX.X * 88, FX.Y * 120, Advanced, Advanced ? 12 : 13, false, 0);
            TestTrue(TEXT("Both release poses have a sword tip"), Ink.P.Num() > Before);
            FX.Rise(P, 300, false);
            FX.Shroud(P, P, 3250, 19000, 5, Advanced ? 1200 : 0, Fog, Mist);
            FSurface Circle, Loop, Moving;
            FX.Aura(P, 710, Advanced, Circle, Runes);
            FX.Aura(P, 710 + FX.RunePeriodMs, Advanced, Loop, Runes);
            FX.Aura(P, 910, Advanced, Moving, Runes);
            TestEqual(TEXT("Only the aura source draws runes. Allies get one plain ring."),
                Circle.P.Num(), Advanced ? 44 : 4);
            TestTrue(TEXT("The ring is centred at the foot and repeats on the battle clock"),
                Circle.P == Loop.P && Circle.UV == Loop.UV && Circle.Colors == Loop.Colors &&
                (Circle.P[0] + Circle.P[2]).IsNearlyZero() && Circle.P[0] == Moving.P[0]);
            TestTrue(TEXT("The ally ring breathes in place while the source runes orbit"),
                Advanced ? Circle.P != Moving.P : Circle.P == Moving.P && Circle.Colors != Moving.Colors);
            FX.Soul(P, FX.X * 24, 330);
            FX.Sacrifice(P, Advanced ? FX.X * 24 : P, 370, Fog, Mist);
        }
        FX.Field(P, 660);
        TestTrue(TEXT("The ground ring has no skull"), Face.P.IsEmpty());
        for (const FVector Body : {P + FX.Y * 43, P + FX.X * 36 + FX.Y * 61})
        {
            const int32 First = Face.P.Num();
            FX.FearMask(Body, 660, 90, Fog, Mist, Face, Skull);
            if (!TestEqual(TEXT("One skull per affected body"), Face.P.Num() - First, 4)) return false;
            TestTrue(TEXT("Skull stays centred on the victim during a miss"),
                ((Face.P[First] + Face.P[First + 2]) * .5).Equals(Body, .001));
        }
        FSurface SoulInk, SoulGlow;
        const FDeathKnightPaint Drain{SoulInk, SoulGlow, FX.X, FX.Y, Mobile};
        Drain.Soul(P, FX.X * 37, 320);
        Drain.Sacrifice(P, FX.X * 37, 515, Fog, Mist);
        Drain.Pact(P, 900, 2);
        TestTrue(TEXT("Both drains use black edging and red light"),
            SoulInk.Colors.ContainsByPredicate([](const FLinearColor& C) { return C.A > .5f && C.R < .02f; }) &&
            !SoulGlow.Colors.IsEmpty() && !SoulGlow.Colors.ContainsByPredicate([](const FLinearColor& C)
                { return C.A > 0 && (C.G > C.R * .15f || C.B > C.R * .15f); }));
        FX.Pact(P, 900, 2);
        FX.Fear(P, 1200, 850, 40);
        for (const auto* Mesh : {&Ink, &Glow, &Fog, &Face})
            TestTrue(TEXT("Visible finite geometry on both rendering paths"),
                !Mesh->Indices.IsEmpty() && !Mesh->P.ContainsByPredicate([](const FVector& V) { return V.ContainsNaN(); }));
    }
    return true;
}

#endif
