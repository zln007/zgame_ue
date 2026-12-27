#include "ZCombatVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZSpearSweep.h"
#include "ZGhostTamerVisual.h"
#include "ZTable.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCombatVisualTest, "ZGame.Landscape.CombatVisual",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCombatVisualTest::RunTest(const FString&)
{
    FImpact Hit{2, 3, 4, 12, false, 8};
    Hit.DelayMs = 80;
    auto Reaction = [&](int32 Age)
    {
        FHitVisual V;
        V.Observe(Hit, Hit.ContactMs() + Age);
        return V;
    };
    TestTrue(TEXT("Windup holds the health bar and does not flash"),
             Reaction(-1).Pending == 12 && !Reaction(-1).Event && !Reaction(-1).Flash());
    TestTrue(TEXT("The clip holds for 35 ms, then the flash and recoil settle independently"),
             Reaction(0).Recoil() == 3 && Reaction(34).HoldMs() == 34 && Reaction(35).HoldMs() == 0 &&
             Reaction(94).Flash() > 0 && Reaction(95).Flash() == 0 && Reaction(140).Recoil() == 0);
    auto Volley = Reaction(90);
    auto Crit = Hit;
    Crit.DelayMs = 170;
    Crit.Critical = true;
    Volley.Observe(Crit, 270);
    TestTrue(TEXT("A simultaneous volley only starts once"), Volley.Critical && Volley.AgeMs == 90);
    Crit.Tick += BattleTime::FromTenths(1);
    Volley.Observe(Crit, 370);
    TestTrue(TEXT("Next strike restarts with a stronger kick"), Volley.AgeMs == 0 && Volley.Recoil() == 5);

    auto Burst = [](int32 Serial, int32 Age, bool Reduced = false, int32 RaceId = 1)
    {
        FSurface Ink, Glow;
        FDeathBurst::ForRace(RaceId).Draw(Ink, Glow, {0, 0, 80}, FVector::ForwardVector, FVector::UpVector,
                                           Serial, Age, Reduced);
        return Ink;
    };
    constexpr int32 BurstStart = FDeathBurst::StartMs;
    TestTrue(TEXT("The last pose gives way to particles exactly on the death cue"),
             Burst(17, BurstStart - 1).P.IsEmpty() && !Burst(17, BurstStart).P.IsEmpty() &&
             Burst(17, FUnitDeath::DurationMs).P.IsEmpty());
    const auto Full = Burst(17, BurstStart + 160);
    const auto Compact = Burst(17, BurstStart + 160, true);
    TestTrue(TEXT("Reduced effects still show a burst with fewer triangles"),
             !Compact.Indices.IsEmpty() && Compact.Indices.Num() < Full.Indices.Num());
    TestTrue(TEXT("Replay seeks reproduce the same burst, simultaneous deaths vary"),
             Full.P == Burst(17, BurstStart + 160).P && Full.P != Burst(18, BurstStart + 160).P);
    const auto Late = Burst(17, BurstStart + 380);
    TestTrue(TEXT("Particles spread above and to both sides of the airborne origin, then thin out"),
             Full.P.ContainsByPredicate([](FVector P) { return P.X < -20; }) &&
             Full.P.ContainsByPredicate([](FVector P) { return P.X > 20; }) &&
             Full.P.ContainsByPredicate([](FVector P) { return P.Z > 100; }) &&
             !Late.P.IsEmpty() && Late.P.Num() < Full.P.Num());

    FBattle G;
    if (!G.Load())
        return false;
    auto Duel = [&](int32 AttackId)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = BattleTime::FromTenths(3) - 1;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        const int32 A = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == AttackId; });
        const int32 B = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2001; });
        G.Army.Add_GetRef(FSoldier{0, A, Cell, -1, 100}).Serial = 91;
        G.Army.Add_GetRef(FSoldier{1, B, Cell, -1, 1}).Serial = 92;
        // Start the close-range duel in contact, not at two spread-out GM spawn points.
        G.Army[0].FeetCell = G.Army[1].FeetCell = Cell;
        G.Army[0].Feet = G.CenterXY(Cell);
        G.Army[1].Feet = G.Army[0].Feet + FIntPoint(G.BodyRadius(G.Army[0]) + G.BodyRadius(G.Army[1]), 0);
    };
    Duel(1001);
    G.Programs[0].Add(1001); // Sample the opening sword contact, without a preceding cast.
    G.Step();
    if (G.Impacts.Num() != 1 || G.Deaths.Num() != 1)
        return false;
    TestTrue(TEXT("Lethal hit removes the victim now, but the death flash waits for contact"),
             !G.Soldier(92) && G.Deaths[0].Unit.Serial == 92 && G.Impacts[0].Source == 91 &&
             G.Impacts[0].DelayMs == 80 && G.Deaths[0].ContactMs == 380);
    TestTrue(TEXT("Undead burst without leaving a grave"), G.Fallen.IsEmpty());
    const int32 Undead = G.Race(G.Deaths[0].Unit);
    for (bool Reduced : {false, true})
    {
        const auto Dark = Burst(17, BurstStart + 160, Reduced, Undead);
        const auto& Normal = Reduced ? Compact : Full;
        TestTrue(TEXT("Undead keep the same trajectories with purple droplets and near-black rims"),
                 Dark.P == Normal.P &&
                 Dark.Colors.ContainsByPredicate([](FLinearColor C) { return C.B > .5f && C.G < .1f && C.R > .2f; }) &&
                 Dark.Colors.ContainsByPredicate([](FLinearColor C) { return C.A > .8f && C.R < C.B && C.G < C.B && C.B < .03f; }) &&
                 Normal.Colors.ContainsByPredicate([](FLinearColor C) { return C.G > .8f && C.R < .2f; }));
    }
    for (int32 I = 0; I < BattleTime::FromTenths(8); ++I)
        G.Step();
    TestTrue(TEXT("Death expires independently of the damage number"), G.Deaths.IsEmpty() && !G.Impacts.IsEmpty());
    Duel(1003);
    G.Army[1].Card = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    G.Step();
    if (!TestTrue(TEXT("The grave waits for the lethal arrow"), G.Fallen.Num() == 1 && G.Fallen[0].Serial == 92 &&
                  G.Fallen[0].ContactMs == 700 && FGraveVisual::Sample(G.Fallen[0], 699).Opacity == 0))
        return false;
    if (!TestEqual(TEXT("One infantry casualty"), G.Deaths.Num(), 1))
        return false;
    {
        auto Death = G.Deaths[0];
        auto Sample = [&](int32 Ms, bool Mirror = false) { return FDeathMotion::Sample(Death, Ms, Mirror); };
        const auto Early = Sample(450), Contact = Sample(700), Kick = Sample(735), Reverse = Sample(735, true);
        const auto End = Sample(700 + BurstStart);
        TestTrue(TEXT("Infantry keeps animating in flight without anticipating the hit"),
            Early.ActionMs == 150 && Early.Kick.IsZero() && Contact.ActionMs == 400 && Contact.Tilt == 0);
        TestTrue(TEXT("The lethal pose leans back on either facing without advancing past contact"),
            Kick.ActionMs == Contact.ActionMs && Kick.Tilt > 0 && Kick.Tilt == -Reverse.Tilt &&
            Kick.Kick.X < 0 && Kick.Kick.X == -Reverse.Kick.X && Kick.Kick.Y > 0);
        TestTrue(TEXT("A standing casualty tips and drops before the particles replace it"),
            Kick.Tilt > .5f && Sample(770).Kick.Y < 0 && End.Tilt > .85f && End.Kick.Y < -10);
        const FVector2D Chest(0, 51);
        TestTrue(TEXT("The chest follows the kick, including when a draw skips straight to particles"),
            Kick.CropOffset(Chest, 51.f, 1.5f).Equals(Chest + Kick.Kick * 1.5f) &&
            Sample(990).Kick == End.Kick && End.ActionMs == Contact.ActionMs);
        const auto Left = Kick.CropOffset({-18, 70}, 51.f, 1.5f);
        const auto Right = Reverse.CropOffset({18, 70}, 51.f, 1.5f);
        TestTrue(TEXT("Asymmetric weapon crops tilt around the same torso"), Left.Equals({-Right.X, Right.Y}));
        // An arrow kills on the decision tick but lands 400 ms later. The old 150 ms
        // timeout used to switch a running victim to idle at a stationary foot.
        const TArray<FVector> Centers{{0, 0, 0}, {0, 112, 4}};
        FMarchPose Stride;
        Stride.From = Stride.Slot = Stride.Destination = 0;
        Stride.To = 1;
        Stride.Begin = .2f;
        Stride.End = .25f;
        Stride.Cycles = .13f;
        FVector Foot;
        float Phase = 0;
        auto Follow = [&](int32 Ms)
        {
            return Stride.FinishStride(Centers, Death.Unit, false, Sample(Ms).ActionMs, Foot, Phase);
        };
        TestTrue(TEXT("Delayed death starts at the previous stride boundary"),
            Follow(300) && Foot.Equals(Stride.Foot(Centers, Death.Unit, 1.f, false)) && Phase == Stride.RunPhase(1));
        const auto Start = Foot;
        TestTrue(TEXT("Keep the same speed and gait after 150 ms"),
            Follow(550) && FMath::IsNearlyEqual(Foot.Y - Start.Y, 28., .001) && Phase == Stride.RunPhase(6));
        TestTrue(TEXT("A skipped contact and a paused draw end at the same foot"),
            Follow(790) && FMath::IsNearlyEqual(Foot.Y - Start.Y, 44.8, .001) && Phase == Stride.RunPhase(9));
        const auto Landed = Foot;
        TestTrue(TEXT("No slide into the burst"), Follow(700) && Foot.Equals(Landed));
        Stride.Begin = .9f;
        Stride.End = .95f;
        TestTrue(TEXT("Long flights never take the victim past its reserved destination"),
            !Follow(700) && Foot.Equals(Centers[1] + FMarchPose::StandingOffset(Death.Unit.Side, 0), .001));
        Stride.Begin = .1f;
        Stride.End = .05f;
        TestTrue(TEXT("A retreat stops at the departure slot"),
            !Follow(700) && Foot.Equals(Centers[0] + FMarchPose::StandingOffset(Death.Unit.Side, 0), .001));
        Stride = FMarchPose{};
        Stride.From = Stride.Slot = 0;
        Stride.Melee.MoveTo({0, 28, 0}, 0, 80, 112);
        const auto Base = Centers[0] + FMarchPose::StandingOffset(Death.Unit.Side, 0);
        TestTrue(TEXT("A pending casualty finishes closing on a wall without starting a run cycle"),
            !Follow(350) && Foot.Y > Base.Y && Foot.Y < Base.Y + 28 &&
            !Follow(700) && Foot.Equals(Base + FVector(0, 28, 0)));
        Death.Unit.Frost.Until = Death.RecordedTick + 1;
        TestTrue(TEXT("Frozen bodies hold their last frame"), Sample(450).ActionMs == INDEX_NONE && !Sample(735).Tilt);
        Death.Unit.Frost.Until = INDEX_NONE;
        Death.Absorbed = true;
        TestTrue(TEXT("Gate absorption keeps its own path"), Sample(450).ActionMs == INDEX_NONE && Sample(735).Kick.IsZero());
    }
    while (G.Tick * BattleTime::Ms < 1400 && G.Winner == -2)
        G.Step();
    if (!TestTrue(TEXT("The grave survives particle cleanup"), G.Deaths.IsEmpty() && G.Fallen.Num() == 1))
        return false;
    const auto& Grave = G.Fallen[0];
    TestTrue(TEXT("The marker counts down for 20 battle seconds and fades over the last second"),
             FGraveVisual::Sample(Grave, 10700).Remaining == .5f && FGraveVisual::Sample(Grave, 19700).Opacity == 1 &&
             FGraveVisual::Sample(Grave, 20200).Opacity == .5f && FGraveVisual::Sample(Grave, 20700).Opacity == 0);
    const uint32 Before = G.StateHash();
    G.Fallen[0].ContactMs += 100;
    TestEqual(TEXT("Presentation timing cannot affect replay state"), G.StateHash(), Before);
    for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        Duel(1003);
        auto& Archer = G.Army[0];
        Archer.Form = Form;
        Archer.Cell = G.Tiles[Archer.Cell].Adjacent[0];
        G.Tiles[Archer.Cell].Terrain = 0;
        G.Step();
        if (G.Impacts.Num() != 1 || G.Deaths.Num() != 1)
            return false;
        const auto& Shot = G.Impacts[0];
        TestTrue(TEXT("Wood and iron arrows fly only from release to contact"),
                 Shot.Projectile == (Form == EUnitForm::Advanced ? EAttackProjectile::IronArrow : EAttackProjectile::WoodArrow) &&
                 !Shot.InFlight(499) && Shot.InFlight(500) && Shot.InFlight(699) &&
                 !Shot.InFlight(700) && G.Deaths[0].ContactMs == 700);
        auto Swing = Shot;
        Swing.Projectile = EAttackProjectile::None;
        Swing.PierceShot = false;
        Swing.DelayMs = 80;
        FHitVisual Mixed;
        Mixed.Observe(Swing, Shot.ContactMs());
        Mixed.Observe(Shot, Shot.ContactMs());
        TestTrue(TEXT("A same-tick swing cannot hide a later arrow hit"), Mixed.Event == &Shot && Mixed.AgeMs == 0);
    }
    // Same-cell shots still have a visible wake. Exercise both outcomes of the real 1031 roll.
    for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
        for (int32 Seed : {1, 3})
            for (bool Critical : {false, true})
            {
                Duel(1003);
                G.Random.Initialize(Seed);
                auto& Card = G.Cards[G.Army[0].Card];
                TestTrue(TEXT("Only the advanced form loads the configured 1031 chance"),
                         Card.PierceChance == 0 && Card.AdvancedSpec.PierceChance ==
                         float(G.Data->GetArrayField(TEXT("units"))[G.Army[0].Card]->AsObject()
                             ->GetObjectField(TEXT("advStats"))->GetNumberField(TEXT("pierceChance"))));
                G.Army[0].Form = Form;
                const int32 Stars = G.Army[0].Stars(Card);
                Card.AdvancedSpec.Crit = Card.Crit = Critical ? 1.f : -Card.Spec(Form).Multipliers(Stars).CritBonus;
                auto Roll = G.Random;
                Roll.GetUnsignedInt(); // Critical roll precedes the independent pierce roll.
                const bool Pierce = BattleRandom::Roll(Roll, Card.Spec(Form).PierceChance);
                G.Army[1].Cooldown = 10;
                G.Army[1].HP = 100;
                G.Cards[G.Army[1].Card].Defense = 8;
                G.Step();
                if (G.Impacts.Num() != 1)
                    return false;
                const auto& Shot = G.Impacts[0];
                const FFixed Raw = Card.Spec(Form).AttackPower(Stars) * (Critical ? 1.5f : 1.f);
                const FFixed Armor = G.Cards[G.Army[1].Card].Armor(4);
                TestTrue(TEXT("The same independent roll drives defense bypass and the visible shot"),
                         Shot.PierceShot == Pierce && Shot.Critical == Critical && Shot.Amount == Raw - (Pierce ? 0 : Armor) &&
                         G.Army[1].HP == 100 - Shot.Amount && G.Reports[0][G.Army[0].Card].Damage == Shot.Amount);
                const int32 HitMs = Shot.ContactMs();
                const auto FX = [&](int32 Ms) { return FPierceVisual::Sample(Shot, HitMs + Ms); };
                TestTrue(TEXT("Bow cue precedes release, then the wake and contact use the original flight clock"),
                         !FX(-350).Active() && (FX(-270).Bow > 0) == Pierce && !FX(-201).Trail &&
                         (FX(-200).Trail == 1) == Pierce && !FX(-1).Bow && !FX(-1).Burst &&
                         (FX(0).Burst == 1) == Pierce && !FX(120).Trail && (FX(250).Burst > 0) == Pierce &&
                         !FX(360).Active());
            }
    Duel(1003);
    G.Army[0].Form = EUnitForm::Advanced;
    G.Random.Initialize(1);
    auto& Mine = G.Tiles[G.Tiles[G.Army[0].Cell].Adjacent[0]];
    Mine.Site = ESite::Mine;
    Mine.Side = 1;
    Mine.HP = 100;
    G.Army.Pop();
    G.Step();
    TestTrue(TEXT("Attacking a building never triggers pierce"),
             G.Impacts.Num() == 1 && G.Impacts[0].Projectile == EAttackProjectile::IronArrow &&
             !G.Impacts[0].Melee && !G.Impacts[0].PierceShot);
    for (bool Critical : {false, true})
    {
        Duel(1008);
        G.Army.Pop();
        auto& Angel = G.Army[0];
        for (auto& Ready : Angel.Angel.ReadyAt)
            Ready = 100;
        G.Cards[Angel.Card].Crit = Critical ? 1.f : 0.f;
        // Stand at a shared side. The first square neighbour is diagonal.
        auto& Site = G.Tiles[Angel.Cell + 1];
        Angel.Feet = G.CenterXY(Angel.Cell) + FIntPoint(G.GridScale / 2 - G.BodyRadius(Angel), 0);
        Site.Site = ESite::Mine;
        Site.Side = 1;
        Site.HP = 100;
        G.Step();
        TestTrue(TEXT("Angel hits on adjacent buildings stay melee and still deal damage"),
                 G.Impacts.Num() == 1 && G.Impacts[0].Melee && G.Impacts[0].Critical == Critical &&
                 G.Impacts[0].From != G.Impacts[0].To && G.Impacts[0].Amount > 0 && Site.HP == 100 - G.Impacts[0].Amount);
    }
    for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        Duel(1004);
        G.Army[0].Form = Form;
        for (auto& Ready : G.Army[0].Monk.ReadyAt)
            Ready = 100; // Isolate basic fire from ward and the priest's execution.
        const auto& Body = G.Cards[G.Army[0].Card].Spec(Form);
        if (!Body.Frames[2].IsValidIndex(8))
            return false;
        const int32 Release = (G.Tick + 1) * BattleTime::Ms + Body.Frames[2][7]; // Beginning of attack pose 9.
        const int32 Contact = Release + 120;
        G.Step();
        if (G.Impacts.Num() != 1 || G.Deaths.Num() != 1)
            return false;
        const auto& Bolt = G.Impacts[0];
        TestTrue(TEXT("Both forms release a holy bolt from their own clip, even in the same cell"),
                 Bolt.Projectile == EAttackProjectile::HolyBolt && Bolt.SourceForm == Form && !Bolt.PierceShot &&
                 !Bolt.InFlight(Release - 1) && Bolt.InFlight(Release) && Bolt.InFlight(Contact - 1) &&
                 !Bolt.InFlight(Contact) && G.Deaths[0].ContactMs == Contact);
        TestTrue(TEXT("A lethal holy bolt flashes once on the victim for 160 ms"),
                 !HolyBoltBurst(Bolt, Contact - 1) && HolyBoltBurst(Bolt, Contact) == 1 &&
                 HolyBoltBurst(Bolt, Contact + 80) == .5f && !HolyBoltBurst(Bolt, Contact + 160));
        auto Miss = Bolt;
        Miss.Amount = 0;
        TestFalse(TEXT("No burst without damage"), HolyBoltBurst(Miss, Contact) > 0);

        Duel(1004);
        G.Army[0].Form = Form;
        for (auto& Ready : G.Army[0].Monk.ReadyAt)
            Ready = 100;
        G.Army.Pop();
        auto& Site = G.Tiles[G.Army[0].Cell + 1];
        Site.Site = ESite::Mine;
        Site.Side = 1;
        Site.HP = 100;
        G.Step();
        TestTrue(TEXT("Buildings receive the bolt with their own hit reaction"),
                 G.Impacts.Num() == 1 && G.Impacts[0].Projectile == EAttackProjectile::HolyBolt &&
                 G.Impacts[0].ContactMs() == Contact && !HolyBoltBurst(G.Impacts[0], Contact));
    }
    Duel(1007);
    G.Army[0].BlizzardReady = G.Army[0].Fireball.ReadyAt = 100; // Isolate the ordinary mage attack.
    G.Step();
    TestTrue(TEXT("Mage orb leaves on the attack socket frame and travels for 150 ms"),
             G.Impacts.Num() == 1 && G.Impacts[0].Projectile == EAttackProjectile::MageOrb &&
             G.Impacts[0].LaunchMs() == G.Tick * BattleTime::Ms + G.Cards[G.Army[0].Card].ImpactMs &&
             G.Impacts[0].FlightMs() == 150);
    for (const auto Form : {EUnitForm::Base, EUnitForm::Advanced})
    {
        for (bool Building : {false, true})
        {
            Duel(2006);
            auto& Caster = G.Army[0];
            Caster.Form = Form;
            Caster.Necromancer.CurseReady = Caster.Necromancer.BlastReady = Caster.Necromancer.KingReady = 100;
            const auto& Spec = G.Cards[Caster.Card].Spec(Form);
            if (Building)
            {
                G.Army.Pop();
                auto& Site = G.Tiles[G.Tiles[Caster.Cell].Adjacent[0]];
                Site.Site = ESite::Mine;
                Site.Side = 1;
                Site.HP = 100;
            }
            G.Step();
            if (!TestTrue(TEXT("Only one soul bolt per normal attack"), G.Impacts.Num() == 1))
                return false;
            const auto& Bolt = G.Impacts[0];
            const int32 Start = G.Tick * BattleTime::Ms;
            const int32 ReleaseIndex = Form == EUnitForm::Advanced ? 4 : 8;
            TestTrue(TEXT("Soul bolt leaves the palm or skull on its release pose and shatters at the target"),
                Bolt.Projectile == EAttackProjectile::SoulBolt && !Bolt.Melee && (Bolt.Target < 0) == Building &&
                Bolt.SourceForm == Form && Spec.Frames[2].IsValidIndex(ReleaseIndex) &&
                Spec.Frames[2][ReleaseIndex-1] == Spec.ImpactMs &&
                !Bolt.InFlight(Start + 319) && Bolt.InFlight(Start + 320) && Bolt.InFlight(Start + 519) &&
                !Bolt.InFlight(Start + 520) && Bolt.ContactMs() == Start + 520 &&
                (Building || (G.Deaths.Num() == 1 && G.Deaths[0].ContactMs == Bolt.ContactMs())));
        }
    }
    Duel(1005);
    G.Army[1].Cooldown = 10;
    const int32 Windup = G.Cards[G.Army[0].Card].Bomber.ImpactTicks;
    for (int32 I = 0; I <= Windup; ++I)
        G.Step();
    TestTrue(TEXT("Self destruction uses only its authored clip"),
             G.TerminalAttacks.Num() == 1 && G.Deaths.Num() == 1 && G.Deaths[0].Unit.Serial == 92 &&
             G.Deaths[0].ContactMs == G.Tick * BattleTime::Ms);
    TestTrue(TEXT("The bomber leaves a grave without an extra burst"),
             G.Fallen.Num() == 1 && G.Fallen[0].Serial == 91 && G.Fallen[0].ContactMs == G.Tick * BattleTime::Ms);
    Duel(1001);
    TestTrue(TEXT("Rematch clears death cues"), G.Deaths.IsEmpty() && G.TerminalAttacks.IsEmpty() && G.Fallen.IsEmpty());
    G.Tick = BattleTime::Hz - 1;
    G.Army.RemoveAt(0);
    G.Tiles[G.Army[0].Cell].Terrain = 103;
    G.Army[0].Burn = {BattleTime::Hz, MAX_int32};
    G.Step();
    if (G.Impacts.Num() != 1 || G.Deaths.Num() != 1)
        return false;
    FHitVisual Lava;
    Lava.Observe(G.Impacts[0], 1000);
    TestTrue(TEXT("Terrain can kill without starting a weapon impact"),
             !Lava.Event && !Lava.Flash() && G.Deaths[0].ContactMs == 1000);

    Duel(1001);
    const FSoldier Human = G.Army[0];
    G.Army.Reset();
    G.Tick = BattleTime::Hz - 1;
    for (int32 I = 0; I <= FUnitDeath::Limit; ++I)
    {
        auto& U = G.Army.Add_GetRef(Human);
        U.Serial = I;
        U.Cell = Human.Cell + I / 5;
        U.HP = 1;
        U.Burn = {BattleTime::Hz, MAX_int32};
        G.Tiles[U.Cell].Terrain = 103;
    }
    G.Step();
    TestTrue(TEXT("Mass casualties retain every grave even when the oldest burst is culled"),
             G.Deaths.Num() == FUnitDeath::Limit && G.Fallen.Num() == FUnitDeath::Limit + 1 &&
             G.Fallen[0].Serial == 0 && G.Fallen[0].ContactMs == 1000 && G.Fallen[1].Slot != G.Fallen[0].Slot);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSpearSweepTest, "ZGame.Landscape.Hand.CourageSpear",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSpearSweepTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    const int32 Pike = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1002; });
    const int32 Victim = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    for (int32 Side : {0, 1})
    {
        G.Start(G.MapFor(false), 312, true);
        G.Auto = G.RedAuto = false;
        G.Tick = 10;
        const auto Form = Side ? EUnitForm::Advanced : EUnitForm::Base;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        G.Loadouts[Side] = {};
        auto AddVictim = [&]()
        {
            if (!G.GMSpawn(1 - Side, Cell, Victim, false).IsEmpty() || G.Army.Last().Cell != Cell) return false;
            G.Army.Last().Cooldown = 30;
            G.Army.Last().HandStars = 0;
            return true;
        };
        if (!G.GMSpawn(Side, Cell, Pike, Side == 1).IsEmpty() || !AddVictim()) return false;
        G.Army[1].HP = 5000;
        auto Attack = [&]()
        {
            G.Impacts.Reset();
            auto& U = G.Army[0];
            U.Cooldown = U.Recovery = 0;
            U.AI.NextDecision = INDEX_NONE;
            G.Step();
        };
        for (int32 I = 0; I < 3; ++I)
        {
            Attack();
            TestTrue(TEXT("Ordinary spear attack"), G.Impacts.Num() == 1 && !G.Impacts[0].SpearSweep);
        }
        G.Loadouts[Side].Ids[3] = int32(Equipment::EEffect::CourageSpear);
        for (int32 I = 1; I <= 6; ++I)
        {
            if (I == 6)
            {
                if (!AddVictim() || !AddVictim()) return false;
                G.Army.Last().HP = 1;
            }
            Attack();
            if (!TestTrue(TEXT("One sweep every third swing, even with a lone target"),
                G.Impacts.Num() == (I == 6 ? 3 : 1) && G.Impacts[0].SpearSweep == (I % 3 == 0)))
                return false;
        }
        const auto& Hit = G.Impacts[0];
        TestTrue(TEXT("The sweep and lethal splash share the primary contact"),
            Hit.DelayMs > 0 && Hit.DelayMs == G.Cards[Pike].Spec(Form).ImpactMs &&
            !G.Impacts[1].SpearSweep && !G.Impacts[2].SpearSweep &&
            G.Impacts[1].ContactMs() == Hit.ContactMs() && G.Impacts[2].ContactMs() == Hit.ContactMs() &&
            G.Deaths.Num() == 1 && G.Deaths[0].ContactMs == Hit.ContactMs());
    }
    for (bool Reduced : {false, true})
        for (int32 Ms : {-1, 0, 90, 200, FSpearSweep::DurationMs})
        {
            FSurface Ink, Glow;
            FSpearSweep::Draw(Ink, Glow, FVector::ZeroVector, FVector::RightVector, FVector::UpVector, Ms, Reduced);
            const bool Visible = Ms >= 0 && Ms < FSpearSweep::DurationMs;
            TestTrue(TEXT("Trail only visible during follow-through"),
                !Ink.Indices.IsEmpty() == Visible && !Glow.Indices.IsEmpty() == Visible);
        }
    return true;
}

// Fixed, unsaved preview of two real exchanges. Includes mirrored and airborne victims.
void AZBattleHUD::CheckCombatFX()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("ZSpearSweep")))
    {
        if (!TestStep)
        {
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Tick = 0;
            Game.Army.Reset();
            Game.IndexArmy();
            for (int32 Castle : Game.Castle) Game.Tiles[Castle].Cooldown = 30;
            Table->March.Reset();
            Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZSpearHUD"));
            Table->Zoom = Table->Scenic ? (Mobile ? 3.f : 3.7f) : 1.f;
            const int32 Mid = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols / 2;
            Table->Pan = {Table->Centers[Mid].Y, Table->Centers[Mid].X + 20};
            for (int32 Side : {0, 1})
            {
                const int32 Cell = Mid + (Side ? 1 : -1);
                Game.Loadouts[Side] = {{0, 1, 2, int32(Equipment::EEffect::CourageSpear)}};
                Game.Tiles[Cell].Terrain = 0;
                for (int32 Id : {1002, 1001, 2001})
                {
                    const int32 Card = Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
                    const bool Pike = Id == 1002;
                    if (!Game.GMSpawn(Pike ? Side : 1 - Side, Cell, Card, Pike && Side).IsEmpty() ||
                        Game.Army.Last().Cell != Cell)
                    {
                        UE_LOG(LogTemp, Error, TEXT("Spear sweep preview needs two open cells on map 101"));
                        TestStep = INDEX_NONE;
                        return;
                    }
                    auto& U = Game.Army.Last();
                    U.HandStars = 0;
                    U.AI.Born = -BattleTime::Hz;
                    U.Cooldown = Pike ? 0 : 30;
                    if (Pike) U.Gear.SpearHits = 2;
                }
            }
        }
        const int32 Frame = TestStep++ - 12;
        SamplePreview(Frame);
        if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("SpearSweep-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
        if (Frame == 20) TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZMelee")))
    {
        // Deliberately leave both duelists in rear slots after their front ranks depart.
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2;
        if (!TestStep)
        {
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.GMUsed = true;
            Game.Tick = 2;
            Game.Army.Reset();
            Table->March.Reset();
            Table->Scenic = true;
            Table->Zoom = 2.4f;
            Table->Pan = {Table->Centers[Cell].Y - 48, Table->Centers[Cell].X + 110};
            for (int32 C = Cell - 2; C <= Cell + 1; ++C)
                Game.Tiles[C].Terrain = 0;
            auto& Tower = Game.Tiles[Cell - 1];
            Tower.Site = ESite::Tower;
            Tower.Tower = Game.Towers.IndexOfByPredicate([](const FRow& R) { return R->GetIntegerField(TEXT("id")) == 120; });
            Tower.Side = 1;
            Tower.Level = 2;
            Tower.HP = Tower.MaxHP = 750;
            Tower.Cooldown = 30;
            auto Add = [&](int32 Id, int32 Side, int32 At)
            {
                const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
                auto& U = Game.Army.Add_GetRef(FSoldier{Side, Card, At, -1, 200});
                U.Serial = 100 + Game.Army.Num();
                U.HandStars = 1;
            };
            Add(1001, 0, Cell + 1);
            Add(1001, 1, Cell + 1);
            Add(2010, 0, Cell - 2);
            Game.Army.Last().Form = EUnitForm::Advanced;
            Game.Army.Last().Oni.BladeUntil = Game.Tick + Game.Cards[Game.Army.Last().Card].Oni.BladeDuration;
            Add(1001, 0, Cell + 1);
            Add(2001, 1, Cell + 1);
            Game.IndexArmy();
        }
        if (TestStep == 1)
        {
            Game.Army.RemoveAt(0, 2);
            Game.IndexArmy();
            ++Game.Tick;
        }
        const int32 N = TestStep - 6;
        SamplePreview(N, 3);
        if (N == 17 || N == 55)
        {
            const auto& M = Table->March;
            // Validate the actual planted feet and the blade in the current atlas.
            // A longer weapon reaches the same wall with a shorter approach.
            auto FootY = [&](int32 I) { return M[I].Foot(Table->Centers, Game.Army[I], 1.f, false).Y; };
            const auto& Attacker = Game.Army[0];
            const auto& Body = Game.Cards[Attacker.Card].Spec(Attacker.Form);
            const auto Frame = Body.Sample(Attacker, false, 0, Attacker.MotionMs(M[0].Melee.StrikeTick, Body.ImpactMs), Body.ImpactMs);
            const auto* Blade = Table->BattleFrame(Body.FrameKey(Frame.Track, Frame.Index));
            const double BladeReach = Blade ? FMath::Min(58., Blade->Offset.Get(Body.Origin(Frame.Track)).X +
                Blade->Size.X * .5 / Blade->Density) * M[0].Size() * Table->UnitPercent / 100. : 0.;
            const double WallGap = Table->Centers[Cell - 1].Y + M[0].Melee.Wall.X - FootY(0) - BladeReach;
            const double Duel = FootY(2) - FootY(1);
            UE_LOG(LogTemp, Display, TEXT("Melee preview frame %d: blade gap %.1f, duel spacing %.1f"), N, WallGap, Duel);
            if (!Blade || M[0].Melee.Cell != Cell - 1 || FMath::Abs(WallGap) > 6 || Duel < 35 || Duel > 58)
                UE_LOG(LogTemp, Error, TEXT("Melee preview missed contact"));
        }
        if ((N == 0 || N == 5 || N == 10 || N == 12 || N == 17 || N == 30 || N == 50 || N == 55) &&
            FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Melee-%s-%02d.png"),
                Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
        TestStep = N < 56 ? TestStep + 1 : INDEX_NONE;
        return;
    }
    const bool Graves = FParse::Param(FCommandLine::Get(), TEXT("ZGraves"));
    const bool Pierce = FParse::Param(FCommandLine::Get(), TEXT("ZPierce"));
    const bool Holy = FParse::Param(FCommandLine::Get(), TEXT("ZHolyBolt"));
    const bool Soul = FParse::Param(FCommandLine::Get(), TEXT("ZSoulBolt"));
    const bool PlayScale = (Pierce && FParse::Param(FCommandLine::Get(), TEXT("ZPierceHUD"))) ||
                           (Holy && FParse::Param(FCommandLine::Get(), TEXT("ZHolyBoltHUD"))) ||
                           (Soul && FParse::Param(FCommandLine::Get(), TEXT("ZSoulBoltHUD")));
    const bool Arrows = Pierce || FParse::Param(FCommandLine::Get(), TEXT("ZArrows"));
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal)
        {
            TestStep = INDEX_NONE;
            UE_LOG(LogTemp, Error, TEXT("Combat preview requires a landscape battle"));
            return;
        }
        Speed = 0;
        Game.Auto = false;
        Game.Gold[1] = 0;
        Game.Army.Reset();
        Game.Tick = 2;
        Table->March.Reset();
        Table->Scenic = !PlayScale;
        Table->Zoom = PlayScale ? 1.f : (Pierce || Soul) ? 1.45f : (Arrows || Holy) ? 1.7f : 3.f;
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2 - 1;
        const auto Mid = (Table->Centers[Cell] + Table->Centers[Cell + 2]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 105};
        for (int32 Id : {1001, 2001, 2005, 2004})
        {
            const int32 I = Game.Army.Num();
            if (Graves && I == 1)
                Id = 1001; // Human on the left, undead on the right.
            int32 At = Cell + 2 * (I / 2);
            if (Holy || Soul)
            {
                // Base form on the left (one hex), advanced form on the right (two hexes).
                if (I == 0 || I == 2)
                {
                    Id = Soul ? 2006 : 1004;
                    At += I == 0 ? -1 : 2;
                }
            }
            else if (Arrows)
            {
                // Both archers fire towards the central duel, one from each side.
                At = Cell + 1;
                if (Pierce)
                    At += I < 2 ? -1 : 1;
                if (I == 0 || I == 2)
                {
                    Id = 1003;
                    At += I == 0 ? -2 : 2;
                }
            }
            Game.Tiles[At].Terrain = 0;
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            auto& U = Game.Army.Add_GetRef(FSoldier{I == 1 || I == 2, Card, At, -1, Game.Cards[Card].HP});
            U.Serial = I;
            U.Cooldown = 30;
            if (Holy)
                for (auto& Ready : U.Monk.ReadyAt)
                    Ready = 100;
            if (Soul)
            {
                U.AI.Born = -BattleTime::Hz; // Show the palm without new-spawn badges.
                U.Necromancer.RaiseReady = U.Necromancer.CurseReady = U.Necromancer.BlastReady = U.Necromancer.KingReady = 100;
            }
            if ((Pierce || Holy || Soul) && (I == 1 || I == 3))
            {
                // Separate moving ground and air targets so the two contacts are readable.
                U.Next = At + (U.Side ? -1 : 1);
                Game.Tiles[U.Next].Terrain = 0;
                Game.Cards[Card].Speed = Holy || Soul ? .2f : .45f;
            }
            if (((Arrows || Holy || Soul) && I == 2) || (Pierce && I == 0) ||
                (Soul && I == 0 && FParse::Param(FCommandLine::Get(), TEXT("ZSoulLord"))))
            {
                Game.GMUsed = true;
                U.Form = EUnitForm::Advanced;
                if (Arrows && !Pierce)
                {
                    Game.Cards[Card].AdvancedSpec.Crit = 1;
                    Game.Cards[Card].AdvancedSpec.PierceChance = 0;
                }
            }
            else
                Game.Cards[Card].Crit = I == 2 ? 1 : 0;
        }
        Game.IndexArmy();
    }
    const int32 N = TestStep - 6;
    if (N == 9 || N == 39)
    {
        // Fixed seeds keep both live 50% rolls: left only, then both sides.
        if (Pierce)
            Game.Random.Initialize(N == 9 ? 2 : 1);
        Game.Army[0].Cooldown = Game.Army[2].Cooldown = 0;
        if (N == 39)
            Game.Army[1].HP = Game.Army[3].HP = 1;
    }
    // Sample once the survivor walks past, then halfway through the timer, during fade and after expiry.
    constexpr int32 GraveFrames[] = {90, 345, 630, 660};
    const int32 End = Graves ? 72 + UE_ARRAY_COUNT(GraveFrames) : 72;
    const int32 Frame = N >= 72 && N < End ? GraveFrames[N - 72] : N;
    SamplePreview(Frame);
    if ((Holy || Soul) && (N == 9 || N == 39))
    {
        const auto& Shots = Game.Impacts;
        const auto Bolt = Soul ? EAttackProjectile::SoulBolt : EAttackProjectile::HolyBolt;
        if (Shots.Num() < 2 || Shots.Last(1).Projectile != Bolt ||
            Shots.Last().Projectile != Bolt || Shots.Last(1).Target != 1 || Shots.Last().Target != 3)
        {
            UE_LOG(LogTemp, Error, TEXT("Bolt preview: unexpected volley at frame %d"), N);
            TestStep = INDEX_NONE;
            return;
        }
    }
    if (Pierce && (N == 9 || N == 39))
    {
        const auto& Shots = Game.Impacts;
        if (Shots.Num() < 2 || !Shots.Last(1).PierceShot || Shots.Last().PierceShot != (N == 39))
        {
            UE_LOG(LogTemp, Error, TEXT("Pierce preview: unexpected volley at frame %d"), N);
            TestStep = INDEX_NONE;
            return;
        }
        if (N == 9)
            Game.Army[0].Cooldown = Game.Army[2].Cooldown = 30;
    }
    if (N == 40 && (Game.Deaths.Num() != 2 || Table->Units.Num() != 2))
    {
        UE_LOG(LogTemp, Error, TEXT("Combat preview: death or pick cleanup failed"));
        TestStep = INDEX_NONE;
        return;
    }
    if (Graves && N == 71 && (!Table->BattleFrame(TEXT("textures/unit_grave")) ||
        Game.Fallen.Num() != 1 || Game.Fallen[0].Serial != 1 || Table->Units.Num() != 2))
    {
        UE_LOG(LogTemp, Error, TEXT("Combat preview: missing grave or stale picking target"));
        TestStep = INDEX_NONE;
        return;
    }
    if (N == End)
    {
        UE_LOG(LogTemp, Display, TEXT("Combat preview OK: %d frames, compact %d"), End, Mobile);
        TestStep = INDEX_NONE;
        return;
    }
    if (N >= 0 && (!Graves || N >= 32) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%s-%03d.png"),
            Graves ? TEXT("Graves") :
            Soul ? (PlayScale ? TEXT("SoulBoltHUD") : TEXT("SoulBolt")) :
            Holy ? (PlayScale ? TEXT("HolyBoltHUD") : TEXT("HolyBolt")) :
                PlayScale ? TEXT("Pierce2HUD") : Pierce ? TEXT("Pierce2") : Arrows ? TEXT("Arrows") : TEXT("Combat"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    ++TestStep;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostTamerTest, "ZGame.Landscape.GhostTamer.Attack",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostTamerTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Battle loads with ghost tamer"), G.Load()))
        return false;
    const int32 Idx = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
    if (!TestTrue(TEXT("Unit 2013 exists in player cards"), Idx != INDEX_NONE))
        return false;
    const auto& Card = G.Cards[Idx];
    TestEqual(TEXT("Base dir"), Card.Dir, FString(TEXT("ghost_tamer")));
    TestEqual(TEXT("Advanced dir"), Card.AdvancedSpec.Dir, FString(TEXT("ghost_tamer_v2")));
    TestEqual(TEXT("Base idle frames"), Card.Frames[0].Num(), 18);
    TestEqual(TEXT("Base run frames"), Card.Frames[1].Num(), 8);
    TestEqual(TEXT("Base attack frames"), Card.Frames[2].Num(), 14);
    TestEqual(TEXT("Base impact ms"), Card.ImpactMs, 180);
    TestEqual(TEXT("Adv idle frames"), Card.AdvancedSpec.Frames[0].Num(), 18);
    TestEqual(TEXT("Adv run frames"), Card.AdvancedSpec.Frames[1].Num(), 8);
    TestEqual(TEXT("Adv attack frames"), Card.AdvancedSpec.Frames[2].Num(), 14);
    TestEqual(TEXT("Adv impact ms"), Card.AdvancedSpec.ImpactMs, 180);
    TestEqual(TEXT("Recovery ticks"), Card.RecoveryTicks(EUnitForm::Base), BattleTime::FromTenths(7));
    TestEqual(TEXT("Adv recovery ticks"), Card.RecoveryTicks(EUnitForm::Advanced), BattleTime::FromTenths(7));

    for (bool Advanced : {false, true})
    {
        for (bool Mobile : {false, true})
        {
            FSurface Ink, Glow;
            const FGhostTamerPaint Dagger{Ink, Glow, FVector::ForwardVector, FVector::UpVector, Mobile, Advanced};
            Dagger.Thrust(FVector::ZeroVector, 120, 180);
            Dagger.Thrust(FVector::ZeroVector, 180 + FGhostTamerPaint::ThrustDurationMs, 180);
            TestTrue(TEXT("Basic attack has no windup flash or lingering effects"), Ink.P.IsEmpty() && Glow.P.IsEmpty());

            auto BrightPoint = [](FLinearColor C) { return C.A > .5f && C.G > .5f && C.B > .5f; };
            Dagger.Thrust(FVector::ZeroVector, 160, 180);
            TestTrue(TEXT("Red stroke extends before the contact point lights up"),
                     !Glow.P.IsEmpty() && !Glow.Colors.ContainsByPredicate(BrightPoint));
            TestTrue(TEXT("The glow is thicker than the stroke before the contact halo appears"),
                     FBox(Ink.P).GetSize().Z > 4 && FBox(Glow.P).GetSize().Z > 6);

            Ink = {};
            Glow = {};
            Dagger.Thrust(FVector::ZeroVector, 180, 180);
            const FBox Bounds(Ink.P);
            const FBox LightBounds(Glow.P);
            const FVector Contact(38.3, 0, Advanced ? 24. : 23.5);
            TestTrue(TEXT("Crimson stroke with a single contact flare"),
                     !Ink.Indices.IsEmpty() && !Glow.Indices.IsEmpty() &&
                     Bounds.GetSize().X > 25 && Bounds.GetSize().X < 40 && LightBounds.GetSize().Z < 28 &&
                     !Ink.Colors.ContainsByPredicate([](FLinearColor C) { return C.R < .1f || C.G > .05f || C.B > .05f; }));
            TestTrue(TEXT("The main glint crosses the contact from lower left to upper right"),
                     Glow.P.ContainsByPredicate([&](FVector P) { return P.X < Contact.X - 8 && P.Z < Contact.Z - 8; }) &&
                     Glow.P.ContainsByPredicate([&](FVector P) { return P.X > Contact.X + 8 && P.Z > Contact.Z + 8; }));
            const auto HasContact = [&]()
            {
                const int32 Point = Glow.Colors.IndexOfByPredicate(BrightPoint);
                return Glow.Colors.FilterByPredicate(BrightPoint).Num() == 1 && Glow.P[Point].Equals(Contact, .1);
            };
            TestTrue(TEXT("One bright point at the dagger contact"), HasContact());
            Ink = {};
            Glow = {};
            Dagger.Thrust(FVector::ZeroVector, 220, 180);
            const FBox Through(Ink.P);
            TestTrue(TEXT("The tip passes through while the bright point stays put"),
                     Through.Max.X > Bounds.Max.X + 18 && Through.GetSize().X > 50 && HasContact());
            Ink = {};
            Glow = {};
            Dagger.Thrust(FVector::ZeroVector, 290, 180);
            TestTrue(TEXT("The tail clears forward without the tip retracting through the target"),
                     FBox(Ink.P).Min.X > Through.Min.X && FBox(Ink.P).Max.X >= Through.Max.X - .1 &&
                     !Glow.Colors.ContainsByPredicate(BrightPoint));
        }
    }

    auto SampleBlinkThrust = [](int32 AgeMs, bool Mobile, bool Advanced)
    {
        FSurface Ink, Glow;
        FGhostTamerPaint{Ink, Glow, FVector::ForwardVector, FVector::UpVector, Mobile, Advanced}
            .BlinkThrust({0, 0, 80}, AgeMs, 180, 7);
        return Ink.Indices.Num() + Glow.Indices.Num();
    };
    TestEqual(TEXT("Blink thrust silent before windup"), SampleBlinkThrust(FGhostTamerPaint::BlinkWindupStartMs - 1, false, false), 0);
    TestTrue(TEXT("Blink thrust emits windup geometry"), SampleBlinkThrust(120, false, false) > 0);
    const int32 BasePeak = SampleBlinkThrust(210, false, false);
    const int32 AdvPeak = SampleBlinkThrust(210, false, true);
    const int32 MobilePeak = SampleBlinkThrust(210, true, false);
    TestTrue(TEXT("Blink thrust emits flash geometry on contact"), BasePeak > 0);
    TestTrue(TEXT("Advanced blink thrust adds extra detail"), AdvPeak > BasePeak);
    TestTrue(TEXT("Mobile blink thrust reduces triangles"), MobilePeak > 0 && MobilePeak < BasePeak);
    TestEqual(TEXT("Blink thrust expires cleanly"), SampleBlinkThrust(180 + FGhostTamerPaint::BlinkThrustDurationMs, false, false), 0);

    auto SampleBurst = [](int32 AgeMs, bool Mobile, bool Advanced)
    {
        FSurface Ink, Glow;
        FGhostTamerPaint{Ink, Glow, FVector::ForwardVector, FVector::UpVector, Mobile, Advanced}
            .Burst({0, 0, 80}, AgeMs, 11);
        return Ink;
    };
    TestTrue(TEXT("Burst silent before contact"), SampleBurst(-1, false, false).Indices.IsEmpty());
    const auto BurstBase = SampleBurst(40, false, false);
    const auto BurstRepeat = SampleBurst(40, false, false);
    const auto BurstMobile = SampleBurst(40, true, false);
    TestTrue(TEXT("Burst deterministic crimson+obsidian geometry"),
             !BurstBase.Indices.IsEmpty() && BurstBase.P == BurstRepeat.P &&
             BurstBase.Colors.ContainsByPredicate([](FLinearColor C) { return C.R > .5f && C.G < .15f; }) &&
             BurstBase.Colors.ContainsByPredicate([](FLinearColor C) { return C.R < .05f && C.G < .05f && C.B < .05f; }));
    TestTrue(TEXT("Mobile burst reduces triangles"),
             !BurstMobile.Indices.IsEmpty() && BurstMobile.Indices.Num() < BurstBase.Indices.Num());
    TestTrue(TEXT("Burst expires cleanly"), SampleBurst(FGhostTamerPaint::BurstDurationMs, false, false).Indices.IsEmpty());

    G.Start(G.MapFor(false), 312);
    G.Tick = BattleTime::FromTenths(3) - 1;
    const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
    G.Tiles[Cell].Terrain = 0;
    const int32 Target = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
    G.Army.Add_GetRef(FSoldier{0, Idx, Cell, -1, 300}).Serial = 101;
    G.Army.Add_GetRef(FSoldier{1, Target, Cell, -1, 300}).Serial = 102;
    // Start in contact and isolate the basic strike from the opening blink.
    G.Army[0].FeetCell = G.Army[1].FeetCell = Cell;
    G.Army[0].Feet = G.CenterXY(Cell);
    G.Army[1].Feet = G.Army[0].Feet + FIntPoint(G.BodyRadius(G.Army[0]) + G.BodyRadius(G.Army[1]), 0);
    G.Programs[0].Add(2013);
    G.Step();
    const bool HasImpact = G.Impacts.ContainsByPredicate([&](const FImpact& E)
    {
        return E.Source == 101 && E.SourceCard == Idx && E.Melee && E.DelayMs == 180;
    });
    TestTrue(TEXT("Duel produces melee impact at 180 ms from unit 2013"), HasImpact);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostTamerCorpseFXTest, "ZGame.Landscape.GhostTamer.CorpseFX",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostTamerCorpseFXTest::RunTest(const FString&)
{
    auto SampleAbsorb = [](int32 AgeMs, bool Mobile, bool Advanced)
    {
        FSurface Ink, Glow;
        FGhostTamerPaint{Ink, Glow, FVector::ForwardVector, FVector::UpVector, Mobile, Advanced}
            .AbsorbSoul({0, 0, 40}, {50, 0, 60}, AgeMs, 4);
        return Ink.Indices.Num() + Glow.Indices.Num();
    };
    TestEqual(TEXT("AbsorbSoul silent before start"), SampleAbsorb(-1, false, false), 0);
    TestTrue(TEXT("AbsorbSoul emits rupture phase"), SampleAbsorb(80, false, false) > 0);
    const int32 FlightDesktop = SampleAbsorb(300, false, false);
    const int32 FlightMobile = SampleAbsorb(300, true, false);
    TestTrue(TEXT("AbsorbSoul emits flight ribbon"), FlightDesktop > 0);
    TestTrue(TEXT("AbsorbSoul reduces mobile flight triangles"), FlightMobile > 0 && FlightMobile < FlightDesktop);
    TestTrue(TEXT("AbsorbSoul emits arrival pulse"), SampleAbsorb(520, false, true) > 0);
    TestEqual(TEXT("AbsorbSoul expires cleanly"), SampleAbsorb(FGhostTamerPaint::AbsorbDurationMs, false, false), 0);

    auto SampleAura = [](int32 Souls, bool Mobile, bool Advanced, bool Empowered = false, const int32* RankCounts = nullptr)
    {
        FSurface Ink, Glow;
        FGhostTamerPaint{Ink, Glow, FVector::ForwardVector, FVector::UpVector, Mobile, Advanced}
            .SoulAura({0, 0, 40}, {0, 0, 64}, Souls, 1200, 7, Empowered, RankCounts);
        return TPair<FSurface, FSurface>(MoveTemp(Ink), MoveTemp(Glow));
    };
    TestEqual(TEXT("SoulAura empty with zero souls"), SampleAura(0, false, false).Key.Indices.Num() + SampleAura(0, false, false).Value.Indices.Num(), 0);
    const auto One = SampleAura(1, false, false);
    const auto Four = SampleAura(4, false, false);
    const auto FourAdv = SampleAura(4, false, true);
    const auto FourMob = SampleAura(4, true, false);
    const int32 OneN = One.Key.Indices.Num() + One.Value.Indices.Num();
    const int32 FourN = Four.Key.Indices.Num() + Four.Value.Indices.Num();
    const int32 FourAdvN = FourAdv.Key.Indices.Num() + FourAdv.Value.Indices.Num();
    const int32 FourMobN = FourMob.Key.Indices.Num() + FourMob.Value.Indices.Num();
    TestTrue(TEXT("SoulAura grows with held souls"), OneN > 0 && FourN > OneN);
    TestTrue(TEXT("SoulAura mobile reduces triangles"), FourMobN > 0 && FourMobN < FourN);
    TestTrue(TEXT("SoulAura advanced emits geometry"), FourAdvN > 0);

    // 4-star enlarged flames & rank colors + multi-color ground halo
    const int32 AllFourRanks[6] = {0, 1, 1, 1, 1, 0};
    const auto UnempoweredAll = SampleAura(4, false, false, false, AllFourRanks);
    const auto EmpoweredAll = SampleAura(4, false, false, true, AllFourRanks);
    const auto EmpoweredMob = SampleAura(4, true, false, true, AllFourRanks);
    auto SpanXZ = [](const FSurface& S) -> FVector2D
    {
        double MinX = 1e9, MaxX = -1e9, MinZ = 1e9, MaxZ = -1e9;
        for (const FVector& P : S.P)
        {
            MinX = FMath::Min(MinX, P.X);
            MaxX = FMath::Max(MaxX, P.X);
            MinZ = FMath::Min(MinZ, P.Z);
            MaxZ = FMath::Max(MaxZ, P.Z);
        }
        return FVector2D(MaxX - MinX, MaxZ - MinZ);
    };
    const FVector2D SmallSpan = SpanXZ(UnempoweredAll.Key);
    const FVector2D LargeSpan = SpanXZ(EmpoweredAll.Key);
    TestTrue(TEXT("4-star SoulAura visibly enlarges horizontal and vertical extent"),
             LargeSpan.X > SmallSpan.X && LargeSpan.Y > SmallSpan.Y);

    auto HasColor = [](const TPair<FSurface, FSurface>& Pair, auto Pred)
    {
        return Pair.Key.Colors.ContainsByPredicate(Pred) || Pair.Value.Colors.ContainsByPredicate(Pred);
    };
    auto IsGreen = [](FLinearColor C) { return C.G > .5f && C.R < .3f && C.B < .3f; };
    auto IsBlue = [](FLinearColor C) { return C.B > .7f && C.R < .25f; };
    auto IsPurple = [](FLinearColor C) { return C.R > .3f && C.B > .7f && C.G < .25f; };
    auto IsGold = [](FLinearColor C) { return C.R > .75f && C.G > .35f && C.B < .2f; };
    TestTrue(TEXT("4-star SoulAura emits Green/Blue/Purple/Gold rank colors"),
             HasColor(EmpoweredAll, IsGreen) && HasColor(EmpoweredAll, IsBlue) &&
             HasColor(EmpoweredAll, IsPurple) && HasColor(EmpoweredAll, IsGold));

    const int32 ThreeRanks[6] = {0, 1, 0, 1, 1, 0};
    const auto HaloLowStar = SampleAura(3, false, false, false, ThreeRanks);
    TestTrue(TEXT("Below 4 stars SoulAura stays crimson without rank colors"),
             !HasColor(HaloLowStar, IsGreen) && !HasColor(HaloLowStar, IsBlue) &&
             !HasColor(HaloLowStar, IsPurple) && !HasColor(HaloLowStar, IsGold) &&
             HasColor(HaloLowStar, [](FLinearColor C) { return C.R > .5f && C.G < .15f; }));
    const int32 EmpDeskN = EmpoweredAll.Key.Indices.Num() + EmpoweredAll.Value.Indices.Num();
    const int32 EmpMobN = EmpoweredMob.Key.Indices.Num() + EmpoweredMob.Value.Indices.Num();
    TestTrue(TEXT("4-star SoulAura mobile reduces triangles"), EmpMobN > 0 && EmpMobN < EmpDeskN);
    TestTrue(TEXT("GhostWisp feathers outer edges to zero alpha"),
             EmpoweredAll.Key.Colors.ContainsByPredicate([](FLinearColor C) { return C.A <= .05f; }));
    TestTrue(TEXT("GhostWisp includes sinister dark hollow core vertices"),
             EmpoweredAll.Key.Colors.ContainsByPredicate([](FLinearColor C)
             { return C.R < .05f && C.G < .05f && C.B < .05f && C.A > .2f; }));

    // Live FBattle::AbsorbGhostCorpses tracks RankCounts by absorbed card rank.
    FBattle G;
    if (!TestTrue(TEXT("Battle loads for rank tracking"), G.Load()))
        return false;
    const int32 TamerIdx = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
    const int32 Rank1Idx = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Rank == 1 && C.LeavesCorpse; });
    const int32 HighRankIdx = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Rank >= 3 && C.Rank <= 5 && C.LeavesCorpse; });
    if (TestTrue(TEXT("Fixture cards exist for rank tracking"),
                 TamerIdx != INDEX_NONE && Rank1Idx != INDEX_NONE && HighRankIdx != INDEX_NONE))
    {
        G.Start(G.MapFor(false), 2013);
        G.Tick = 0;
        G.RedAuto = G.Auto = false;
        const int32 Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        G.Tiles[Cell].Terrain = 0;
        TestTrue(TEXT("Spawn GhostTamer"), G.GMSpawn(0, Cell, TamerIdx, false).IsEmpty());
        for (int32 CardIdx : {Rank1Idx, HighRankIdx})
        {
            FFallenUnit F;
            F.Side = 1;
            F.Card = CardIdx;
            F.Cell = Cell;
            F.Home = INDEX_NONE;
            F.Serial = 9500 + G.Fallen.Num();
            G.Fallen.Add(F);
        }
        G.Step();
        const auto& GT = G.Army[0].GhostTamer;
        TestEqual(TEXT("Live absorb counts souls"), GT.Souls, 2);
        TestEqual(TEXT("Live absorb tracks rank 1"), GT.RankCounts[1], 1);
        TestEqual(TEXT("Live absorb tracks high rank"), GT.RankCounts[G.Cards[HighRankIdx].Rank], 1);
    }
    return true;
}
#endif
