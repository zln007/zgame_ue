#include "ZTowerVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ImageUtils.h"
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZTowerVisualTest, "ZGame.Landscape.TowerVisual",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZTowerVisualTest::RunTest(const FString&)
{
    const FVector X(0, 1, 0), Y(0, 0, 1), Foot(0, 0, 0), Target(0, 235, 30);
    auto Check = [](const FSurface& S)
    {
        return S.P.Num() == S.Colors.Num() &&
            !S.P.ContainsByPredicate([](const FVector& P) { return P.ContainsNaN(); }) &&
            !S.Colors.ContainsByPredicate([](const FLinearColor& C)
                { return !FMath::IsFinite(C.R) || !FMath::IsFinite(C.G) || !FMath::IsFinite(C.B) || !FMath::IsFinite(C.A); }) &&
            !S.Indices.ContainsByPredicate([&](int32 I) { return !S.P.IsValidIndex(I); });
    };
    // Both teams use the same foundation. The hammer and its trails must stay below the bar.
    const FAtlasRect TowerArtRect{0, {12, 12}, {256, 256}, {1. / 512, 1. / 512}};
    for (bool Flip : {false, true})
    {
        double Built = 0;
        int32 Strikes = 0;
        double LastImpact = 0;
        bool Flash = false;
        for (int32 Frame = 0; Frame <= 5 * 60; ++Frame)
        {
            FSurface Ink, Glow, Wall, Dust;
            const FTowerPaint Paint{Ink, Glow, X, Y, Flip};
            const float Age = Frame / 60.f;
            const auto Part = Paint.Construction(Wall, TowerArtRect, Dust, TowerArtRect, Foot, FVector::ForwardVector,
                                                 100, 88, Flip, FLinearColor::White, Age / 5, Age);
            if (!TestTrue(TEXT("Tower rises continuously with a fixed foot and a clear progress bar"),
                Check(Ink) && Check(Glow) && Check(Wall) && Check(Dust) && !Dust.P.IsEmpty() &&
                (Wall.P.Num() == 4 || (Wall.P.Num() == 8 && Wall.P[0].Equals(Wall.P[5]))) &&
                Wall.P[1].Z == 0 && FMath::IsNearlyEqual(Wall.P.Last(3).Z, 100. * (Part.Size.Y - 1) / 255., .001) &&
                Part.Size.Y >= Built && !Ink.P.ContainsByPredicate([](FVector P) { return P.Z > 100; }))) return false;
            if (!Flash && !Glow.P.IsEmpty())
            {
                const double At = Glow.P[0].Y;
                TestTrue(TEXT("Each strike switches sides"), Strikes == 0 || At * LastImpact < 0);
                TestTrue(TEXT("Dust fans from the hammer while the roof is still covered"), Wall.P.Num() == 4 || Strikes == 14);
                LastImpact = At;
                ++Strikes;
            }
            Flash = !Glow.P.IsEmpty();
            Built = Part.Size.Y;
        }
        TestEqual(TEXT("Five groups of three strikes in five seconds"), Strikes, 15);
        TestEqual(TEXT("Full facade before the dust clears"), Built, TowerArtRect.Size.Y);
    }
    FTile Site;
    Site.BuiltTick = 1;
    Site.Side = 0;
    TArray<FTowerCue> Shots{{100, 142, 0, 7, 9}, {175, 142, 3013, 6, 9}, {200, 142, 3013, 7, 9, INDEX_NONE, 1}};
    auto PoseAt = [&](int32 Now) { return FSniperPose::Sample(Shots, 7, Site, Now); };
    const auto Kick = PoseAt(183);
    const auto Tip = Kick.Transform(FSniperPose::Muzzle);
    TestTrue(TEXT("Only this sniper moves after release"), PoseAt(99).Age == INDEX_NONE &&
        Kick.Age == 83 && Tip.X < FSniperPose::Muzzle.X - 7 && Tip.Y < FSniperPose::Muzzle.Y - 7 && PoseAt(200).Skill == 0);
    {
        // Split the real registered PNG, including the padding and stride used by an atlas.
        using Pose = FSniperPose;
        FImage Plate;
        const FString Path = FPaths::ProjectContentDir() / TEXT("B") / (FString(Pose::TowerPath) + TEXT(".png"));
        if (!TestTrue(TEXT("Registered royal sniper plate"), FImageUtils::LoadImage(*Path, Plate) &&
                      Plate.SizeX == 256 && Plate.SizeY == 256)) return false;
        Plate.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        auto* Base = Plate.AsBGRA8().GetData();
        TArray<FColor> Gunner;
        Gunner.SetNumZeroed(256 * Pose::Height);
        for (int32 Row = 0; Row < Pose::Height; ++Row)
            FMemory::Memcpy(Gunner.GetData() + Row * 256, Base + Row * 256 + Pose::Left, Pose::Width * sizeof(FColor));
        Pose::Split(Gunner.GetData(), 256, true);
        Pose::Split(Base, 256, false);
        const auto Moves = [&](int32 Col, int32 Row)
        {
            return Base[Row * 256 + Col].A == 0 && Gunner[Row * 256 + Col - Pose::Left].A >= 128;
        };
        TestTrue(TEXT("The plume, lens, muzzle and glove leave the static layer"),
                 Moves(60, 38) && Moves(int32(Pose::Lens.X), int32(Pose::Lens.Y)) &&
                 Moves(int32(Pose::Muzzle.X), int32(Pose::Muzzle.Y)) && Moves(162, 75));
        TestTrue(TEXT("All three merlons remain in front of the guard"),
                 Base[82 * 256 + 70].A >= 128 && Base[83 * 256 + 122].A >= 128 && Base[82 * 256 + 176].A >= 128);
    }
    TestTrue(TEXT("The rifle settles before the smoke clears"),
        PoseAt(460).Transform(FSniperPose::Muzzle) == FSniperPose::Muzzle && PoseAt(620).Age == INDEX_NONE);
    Shots.Add({260, 142, 3013, 7, 9});
    TestTrue(TEXT("Skill interrupts recovery and replay can seek back"),
        PoseAt(320).Skill == 3013 && PoseAt(320).Kick > Kick.Kick && PoseAt(183).Transform(FSniperPose::Muzzle) == Tip);
    for (bool Mirror : {false, true})
        for (int32 Time : {99, 145, 181, 295, 456, 652, 780})
        {
            FSurface Ink, Glow, Guard;
            FTowerPaint{Ink, Glow, X, Y, Mirror}.Sniper(PoseAt(Time), Guard,
                {0, {0,0}, {FSniperPose::Width, FSniperPose::Height}, {1./2048, 1./2048}},
                Foot, FVector::ForwardVector, 256, Mirror, FLinearColor::White);
            TestTrue(TEXT("Sniper layer and particles are finite"), Check(Guard) && Guard.P.Num() == 4 &&
                Check(Ink) && Check(Glow) && (Time == 99 || Time == 780) == (Ink.P.IsEmpty() && Glow.P.IsEmpty()));
        }
    Site.BuiltTick = 6;
    TestEqual(TEXT("Rebuilt sniper ignores previous shots"), PoseAt(320).Age, INDEX_NONE);
    for (int32 Kind = 1; Kind <= 5; ++Kind)
        for (int32 Form : {10, 20, 30, 41, 42})
        {
            const int32 Id = Kind * 100 + Form;
            const auto Blue = FTowerPaint::Socket(Id, 0, Foot, X, Y, 100);
            const auto Red = FTowerPaint::Socket(Id, 1, Foot, X, Y, 100);
            TestTrue(TEXT("Opposing sockets line up with the mirrored tower"), Blue.Y == -Red.Y &&
                Blue.Z == Red.Z && Blue.Z > 20 && Blue.Z < 100);
            const FTowerCue Cue{100, Id, 0, 0, 1};
            if (Id == 242)
            {
                TestEqual(TEXT("Laser has no projectile delay"), Cue.FlightMs(), 0);
                continue;
            }
            const int32 Impact = Cue.StartMs + Cue.FlightMs();
            for (int32 Time : {99, 100, Impact - 1, Impact, Impact + 120, 1200})
            {
                FSurface Ink, Glow;
                FTowerPaint{Ink, Glow, X, Y, false}.Shot(Cue, Time, Blue, Target, 0);
                const bool Visible = Time >= 100 && Time < 1200;
                TestTrue(TEXT("Shot, impact and fade"), Check(Ink) && Check(Glow) &&
                    Visible == (!Ink.P.IsEmpty() || !Glow.P.IsEmpty()));
            }
        }
    for (bool Mobile : {false, true})
    {
        auto Lights = [&](int32 Id, float Time, bool Red = false, float Opacity = 1.f)
        {
            FSurface Ink, Glow;
            FTowerPaint{Ink, Glow, Red ? -X : X, Y, Mobile}.Ambient(Id, Foot, 91, Time, Opacity, {}, .5f);
            return Glow;
        };
        for (int32 Id : {141, 142, 241, 242, 341, 342, 343, 441, 442, 541, 542})
        {
            const auto First = Lights(Id, 1.f), Held = Lights(Id, 1.f), Next = Lights(Id, 1.3f);
            TestTrue(TEXT("Tower lights animate, hold on pause and fade with the building"),
                !First.P.IsEmpty() && First.P == Held.P && First.Colors == Held.Colors &&
                (First.P != Next.P || First.Colors != Next.Colors) && Lights(Id, 1.f, false, 0).P.IsEmpty());
            for (int32 Frame = 0; Frame < 120; ++Frame)
            {
                const auto Blue = Lights(Id, Frame / 30.f), Red = Lights(Id, Frame / 30.f, true);
                if (!Check(Blue) || !Check(Red) || Blue.Colors != Red.Colors || Blue.P.Num() != Red.P.Num())
                    return false;
                for (int32 I = 0; I < Blue.P.Num(); ++I)
                {
                    const auto& P = Blue.P[I];
                    if (!P.Equals(Red.P[I] * FVector(1, -1, 1)) || FMath::Abs(P.Y) > 128 || P.Z > 48 || P.Z < -248)
                    {
                        AddError(FString::Printf(TEXT("Tower %d light outside mirrored footprint at frame %d: %s"),
                            Id, Frame, *P.ToString()));
                        return false;
                    }
                }
            }
        }
        for (int32 Id : {110, 120, 130, 230, 330, 410, 420, 430, 510, 520, 530})
            TestTrue(TEXT("Other tower forms have no extra lighting"), Lights(Id, 1.f).P.IsEmpty());
        double PreviousShell = 0, PreviousWave = 0;
        for (int32 Id : {210, 220, 230, 241})
        {
            const FTowerCue Cue{0, Id, 0, 1, 2};
            const int32 Flight = Cue.FlightMs();
            FSurface Ink, Glow, Smoke, Wave;
            FTowerPaint{Ink, Glow, X, Y, Mobile}.Shot(Cue, Flight - 1, Foot, Target, 0);
            FTowerPaint{Smoke, Wave, X, Y, Mobile}.Shot(Cue, Flight + 160, Foot, Target, 0);
            // The leading edge excludes the tail. Only the ground wave extends in depth.
            double Shell = 0, Near = 0, Far = 0;
            for (const auto& P : Ink.P) Shell = FMath::Max(Shell, P.Y - Target.Y);
            for (const auto& P : Wave.P)
            {
                Near = FMath::Min(Near, P.X - Target.X);
                Far = FMath::Max(Far, P.X - Target.X);
            }
            TestTrue(TEXT("Each upgrade enlarges the shell and its ground wave"),
                Shell > PreviousShell && Far > PreviousWave && Check(Ink) && Check(Wave));
            TestTrue(TEXT("Wave expands equally on either side of the point of contact"),
                Wave.P.Contains(Target) && FMath::IsNearlyEqual(-Near, Far, .001));
            PreviousShell = Shell;
            PreviousWave = Far;
        }
        const FMortarFire Fire{2, 0, 4, 7, 67, 10};
        for (int32 Time : {349, 350, 620, 3120, 3350})
        {
            FSurface Ink, Glow, SameInk, SameGlow;
            FTowerPaint{Ink, Glow, X, Y, Mobile}.MortarGround(Fire, Foot, 112, Time);
            FTowerPaint{SameInk, SameGlow, X, Y, Mobile}.MortarGround(Fire, Foot, 112, Time);
            const bool Burning = Time >= 350 && Time < 3350;
            TestTrue(TEXT("Ground fire matches contact and expiry, including after seeks"),
                Check(Ink) && Check(Glow) && Burning == !Ink.P.IsEmpty() && Burning == !Glow.P.IsEmpty() &&
                Ink.P == SameInk.P && Glow.P == SameGlow.P && Glow.Colors == SameGlow.Colors);
        }
        for (int32 Mask = 0; Mask < 8; ++Mask)
        {
            FBattle::FAuras Auras;
            if (Mask & 1) Auras.MagicAttack = .2f;
            if (Mask & 2) Auras.Defense = .2f;
            if (Mask & 4) Auras.Gravity = .4f;
            FSurface Ink, Glow, Still, Sparks;
            const FVector Depth = FVector::ForwardVector * 2.8;
            FTowerPaint{Ink, Glow, X, Y, Mobile}.UnitAuras(Target, Depth, Auras, 19, 1370);
            FTowerPaint{Still, Sparks, X, Y, Mobile}.UnitAuras(Target, Depth, Auras, 19, 1370);
            TestTrue(TEXT("Tower aura rims match active effects and stay at the recipient's feet"),
                Check(Ink) && Check(Glow) && Ink.P.IsEmpty() == !Mask && Glow.P.IsEmpty() == !Mask &&
                !Ink.P.ContainsByPredicate([&](FVector P) { return (P - Target).Size() > 42; }));
            TestTrue(TEXT("Tower auras stay still on pause and replay seek"),
                Ink.P == Still.P && Ink.Colors == Still.Colors && Glow.P == Sparks.P && Glow.Colors == Sparks.Colors);
        }
        for (const auto Phase : {ETowerPhase::Charging, ETowerPhase::Firing, ETowerPhase::Cooling})
        {
            FSurface Ink, Glow, Wake;
            FTowerPaint{Ink, Glow, X, Y, Mobile, &Wake}.Laser(Foot, Target, Phase, .55f, 1337);
            const bool ReachesEdge = Glow.P.ContainsByPredicate([](FVector P) { return P.Y > 200; });
            TestTrue(TEXT("Only the firing phase reaches the last cell"), Check(Ink) && Check(Glow) &&
                ReachesEdge == (Phase == ETowerPhase::Firing) && (Phase == ETowerPhase::Cooling) == Glow.P.IsEmpty());
            TestTrue(TEXT("Refraction covers one strip only during firing"),
                Check(Wake) && Wake.P.Num() == (Phase == ETowerPhase::Firing ? 4 : 0));
            if (Phase == ETowerPhase::Charging)
                TestTrue(TEXT("Charging uses additive light without solid shards"), Ink.P.IsEmpty() && !Glow.P.IsEmpty());
            if (Phase == ETowerPhase::Firing)
            {
                TestTrue(TEXT("The white core has a saturated blue border"),
                    Glow.Colors.Contains(FLinearColor::White) && Ink.Colors.ContainsByPredicate(
                        [](FLinearColor C) { return C.B > .9f && C.R < .05f && C.G < .3f; }));
                const FVector Across = (Y * X.Dot(Target) - X * Y.Dot(Target)).GetSafeNormal();
                double Radius = 0;
                const FVector Forward = Target.GetSafeNormal();
                float LensAlpha = 0.f;
                bool HasFade = false;
                for (int32 I = 0; I < Ink.P.Num(); ++I)
                {
                    const double Along = Ink.P[I].Dot(Forward);
                    const float Alpha = Ink.Colors[I].A;
                    if (Along < .01) LensAlpha = FMath::Max(LensAlpha, Alpha);
                    if (Along > 0 && Along < 12 && Alpha > 0 && Alpha < .5f) HasFade = true;
                    Radius = FMath::Max(Radius, FMath::Abs(Ink.P[I].Dot(Across)));
                }
                TestTrue(TEXT("The blue border fades in from the lens without an opaque cut"), LensAlpha == 0 && HasFade);
                TestTrue(TEXT("Blue edges span roughly 52 world units"), Radius >= 24 && Radius <= 28);
            }
            if (Phase != ETowerPhase::Cooling)
            {
                FSurface Still, Sparks;
                FTowerPaint{Still, Sparks, X, Y, Mobile}.Laser(Foot, Target, Phase, .55f, 1337);
                TestTrue(TEXT("Photons stay still on pause or replay at the same tick"),
                         Still.P == Ink.P && Sparks.P == Glow.P);
            }
        }
        // 3012 is anchored at each victim, even partway through a step. No extra cast at the cell centre.
        FSurface Roots, Sap;
        const FTowerPaint Bind{Roots, Sap, X, Y, Mobile};
        Bind.Shot({0, 141, 3012, 1, 1}, 60, Foot, Target, 0);
        TestTrue(TEXT("Root cast has no detached flash"), Roots.P.IsEmpty() && Sap.P.IsEmpty());
        FSoldier Walker{1, 0, 1, INDEX_NONE, 100};
        Walker.Serial = 101;
        auto& State = Walker.TowerDebuffs;
        State.RootStart = BattleTime::Hz;
        State.RootUntil = State.RootStart + 3 * BattleTime::Hz;
        const int32 ExpiryMs = State.RootUntil * BattleTime::Ms;
        for (int32 Time : {1000, 1033, 1170, 1400, 2460, 3000, ExpiryMs - 90, ExpiryMs - 1, ExpiryMs})
        {
            FSurface Wood, Light;
            FTowerPaint{Wood, Light, X, Y, Mobile}.Conditions(Target, Walker, Time / BattleTime::Ms, Time);
            TestTrue(TEXT("Roots grow and clear at the simulation deadline"), Check(Wood) && Check(Light) &&
                Wood.P.IsEmpty() == (Time >= ExpiryMs) && Light.P.IsEmpty() == (Time >= ExpiryMs));
            TestFalse(TEXT("Roots stay at the moving soldier's feet"),
                Wood.P.ContainsByPredicate([&](FVector P) { return (P - Target).Size() > 55; }));
            if (Time == 1400)
            {
                Bind.Conditions(Target, Walker, 28, Time);
                TestTrue(TEXT("Paused roots and sap motes are deterministic"), Roots.P == Wood.P && Sap.P == Light.P);
            }
        }
        for (int32 Direction : {-1, 1})
        {
            const FTowerCue Bolt{100, 341, 0, 1, 2};
            const FVector Start = FTowerPaint::Socket(341, Direction < 0, Foot, X, Y, 135);
            const FVector End = X * (235 * Direction) + Y * 30;
            const FVector FlightAxis = (End - Start).GetSafeNormal();
            for (int32 Age : {32, 117, 180, Bolt.FlightMs() - 1})
            {
                FSurface Ink, Light;
                FTowerPaint{Ink, Light, X, Y, Mobile}.Shot(Bolt, Bolt.StartMs + Age, Start, End, 0);
                const FVector ShotTip = FMath::Lerp(Start, End, double(Age) / Bolt.FlightMs());
                TestTrue(TEXT("Spire pulse flies straight from the crystal to the target"),
                    Check(Ink) && Check(Light) && !Light.P.IsEmpty() &&
                    Ink.P.ContainsByPredicate([&](FVector P) { return P.Equals(ShotTip, .001); }));
                if (Age >= 135) // The muzzle flash has faded.
                {
                    TestTrue(TEXT("The pulse stays short and separates from the muzzle"),
                        !Ink.P.ContainsByPredicate([&](FVector P) { return (ShotTip - P).Dot(FlightAxis) > 40.; }) &&
                        Ink.P.ContainsByPredicate([&](FVector P) { return (ShotTip - P).Dot(FlightAxis) > 28.; }));
                }
            }
            FSurface Beam, Bloom;
            FTowerPaint{Beam, Bloom, X, Y, Mobile}.Shot({0, 341, 3031, 1, 2}, 160, Foot, X * (235 * Direction), 0);
            TestTrue(TEXT("Ray starts at a luminous point on either side, even after the launch flash"),
                Check(Beam) && Check(Bloom) && Bloom.P.Contains(Foot) &&
                Beam.P.ContainsByPredicate([](FVector P) { return P.Size() < .25; }) &&
                !Beam.P.ContainsByPredicate([](FVector P) { return FMath::Abs(P.Y) < 1 && FMath::Abs(P.Z) > .25; }));
        }
        const FVector Tile[6] = {{65,0,0}, {32,56,0}, {-32,56,0}, {-65,0,0}, {-32,-56,0}, {32,-56,0}};
        FSurface Seal, Shine;
        FTowerPaint{Seal, Shine, X, Y, Mobile}.ManaSeal(Target, Tile, 240);
        TestTrue(TEXT("Seal geometry is finite"), Check(Seal) && Check(Shine));
        for (const auto& Corner : Tile)
            TestTrue(TEXT("Seal reaches each corner of the targeted hex"),
                Seal.P.ContainsByPredicate([&](FVector P) { return (P - Target - Corner).Size2D() < 2; }));
        FSoldier Victim{1, 0, 1, INDEX_NONE, 100};
        Victim.TowerDebuffs.SealFxUntil = Victim.SealUntil = 5 * BattleTime::Hz;
        for (int32 Time : {1300, 4800, 5000})
        {
            FSurface Marks, Light;
            const FTowerPaint FX{Marks, Light, X, Y, Mobile};
            FX.ManaSeal(Foot, Tile, Time);
            TestTrue(TEXT("The ground pulse ends before the status"), Marks.P.IsEmpty() && Light.P.IsEmpty());
            FX.Conditions(Target, Victim, Time / BattleTime::Ms, Time);
            TestTrue(TEXT("The lingering mark stays on the moving victim until expiry"),
                (Time < 5000) == !Marks.P.IsEmpty() && !Marks.P.ContainsByPredicate(
                    [&](FVector P) { return (P - Target).Size() > 35; }));
        }
        Victim.TowerDebuffs.AgeUntil = 10 * BattleTime::Hz;
        for (int32 Time : {6100, 7800, 9900, 10000})
        {
            FSurface Sand, Light;
            FTowerPaint{Sand, Light, X, Y, Mobile}.Conditions(Target, Victim, Time / BattleTime::Ms, Time);
            TestTrue(TEXT("Age dial and sand follow the victim and expire together"),
                Check(Sand) && Check(Light) && (Time < 10000) == !Sand.P.IsEmpty() &&
                (Time < 10000) == !Light.P.IsEmpty() &&
                !Sand.P.ContainsByPredicate([&](FVector P) { return (P - Target).Size() > 45; }));
        }
        for (const auto Pair : {FIntPoint(142, 3013), FIntPoint(241, 3022),
             FIntPoint(341, 3031), FIntPoint(342, 3034), FIntPoint(441, 3061), FIntPoint(441, 3062),
             FIntPoint(442, 3064), FIntPoint(541, 3065), FIntPoint(541, 3066), FIntPoint(542, 3068)})
        {
            FSurface Ink, Glow;
            const FTowerCue Cue{0, Pair.X, Pair.Y, 1, 1};
            // A piercing shot directly along the camera axis must also have a valid tangent.
            FTowerPaint{Ink, Glow, X, Y, Mobile}.Shot(Cue, FMath::Max(60, Cue.FlightMs() / 2), Target, Target, 2);
            TestTrue(TEXT("Co-located spell geometry stays finite"), Check(Ink) && Check(Glow) && !Glow.P.IsEmpty());
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZCannonLandingTest, "ZGame.Landscape.CannonLanding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZCannonLandingTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load()) return false;
    G.Start(G.MapFor(false), 312);
    const TArray<FVector> Cells{{0, 0, 0}, {0, 112, 0}};
    auto& Unit = G.Army.Add_GetRef(FSoldier{1, 0, 1, INDEX_NONE, 100});
    Unit.Serial = 101;
    Unit.Next = 0;
    Unit.Progress = .4f;
    G.IndexArmy();
    const FTowerCue Shot{0, 220, 0, 0, 1, Unit.Serial};
    const FTowerCue Mortar{0, 241, 0, 0, 1, Unit.Serial};
    G.TowerCues.Add(Shot);
    G.TowerCues.Add(Mortar);
    FMarch View;
    G.Tick = Shot.FlightMs() / BattleTime::Ms;
    View.Advance(G, Cells);
    const float Alpha = (Shot.FlightMs() % BattleTime::Ms) / float(BattleTime::Ms);
    const auto Contact = View[0].Foot(Cells, Unit, Alpha, false);
    TestTrue(TEXT("The shell meets a moving target between ticks"),
        View.CannonLanding(Shot) && View.CannonLanding(Shot)->Equals(Contact));
    ++G.Tick;
    Unit.Progress += .05f;
    View.Advance(G, Cells);
    TestTrue(TEXT("The shockwave stays behind when the soldier moves"),
        !View[0].Foot(Cells, Unit, 1, false).Equals(Contact) &&
        View.CannonLanding(Shot) && View.CannonLanding(Shot)->Equals(Contact));
    TestTrue(TEXT("The mortar samples the foot when its fire starts"),
        View.CannonLanding(Mortar) && View.CannonLanding(Mortar)->Equals(View[0].Foot(Cells, Unit, 0, false)));
    G.Army.Reset();
    ++G.Tick;
    View.Advance(G, Cells);
    TestTrue(TEXT("Losing the target cannot move a lingering wave"),
        View.CannonLanding(Shot) && View.CannonLanding(Shot)->Equals(Contact));
    View.Reset();
    TestNull(TEXT("A new match clears the contact point"), View.CannonLanding(Shot));
    return true;
}

// Five short, unsaved exchanges. Top lane shows the three base forms. Both mutually
// exclusive final branches fire across the lower lane, including the red laser facing left.
void AZBattleHUD::CheckTowerFX()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("ZPortalProof")))
    {
        const int32 Mid = (Game.Rows/2)*Game.Cols + Game.Cols/2;
        if (!TestStep)
        {
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Army.Reset();
            Game.IndexArmy();
            Game.Tick = 300;
            Game.Gold[0] = 1000;
            Selected = INDEX_NONE;
            SpecialPoolShownAt = -1;
            const auto* Route = Game.TowerRoutes.FindByPredicate([](const FTowerRoute& R) { return R.Kind == 6; });
            if (!Route || !Game.HandMode) { UE_LOG(LogTemp, Error, TEXT("PortalProof requires hand mode and portals")); TestStep = -1; return; }
            int32 At = Mid - 4;
            for (int32 Form : {Route->Base, Route->Second, Route->Third, Route->Branches[0], Route->Branches[1]})
            {
                Game.Tiles[At].Terrain = 0;
                const auto Error = Game.GMBuild(0, At, ESite::Tower, Form);
                if (!Error.IsEmpty()) UE_LOG(LogTemp, Error, TEXT("PortalProof: %s"), *Error);
                At += 2;
            }
            Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZTowerHUD"));
            Table->Zoom = !Table->Scenic ? 1.f :
                FParse::Param(FCommandLine::Get(), TEXT("ZPortalSequence")) ? 1.03f : 1.23f;
            Table->Pan = {Table->Centers[Mid].Y, Table->Centers[Mid].X - 36};
            if (!Table->Scenic)
            {
                auto& Hand = Game.Hands[0];
                Hand.Slots[0] = {Hand.NextToken++, 0};
                Hand.Slots[1] = {Hand.NextToken++, 1};
                CommandMenuOpen = true;
                PortalCommand(Mid + 2);
                for (int32 I : {0, 1}) PortalTarget({{}, {}, EZAction::HandCard, Hand.Slots[I].Token});
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZPortalIdle")))
        {
            const int32 Frame = TestStep++ - 14;
            if (Frame < 0) return;
            SamplePreview(Frame, 300);
            if (Frame < 96)
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("PortalIdle-%03d.png"), Frame), true, false);
            // The same atlas section must accept plain quads on the first frame without a vortex.
            if (Frame == 98)
                for (int32 I=-4; I<=4; I+=2) Game.Tiles[Mid+I].ClearSite();
            if (Frame == 102)
            {
                UE_LOG(LogTemp, Display, TEXT("PortalProof: 96 idle frames and portal removal complete"));
                TestStep = INDEX_NONE;
            }
            return;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZPortalSequence")))
        {
            const int32 Frame = TestStep++ - 14;
            if (Frame < 0) return;
            const int32 Source = Mid - 3 + 3*Game.Cols, Dest = Mid + 4 + 3*Game.Cols;
            auto Check = [](const FString& Error)
            {
                if (!Error.IsEmpty()) UE_LOG(LogTemp, Error, TEXT("PortalProof: %s"), *Error);
            };
            if (!Frame)
            {
                Game.Tiles[Source].Terrain = Game.Tiles[Dest].Terrain = 0;
                Check(Game.GMBuild(0, Source, ESite::Tower, Game.TowerRoot(1)));
            }
            SamplePreview(Frame, 300);
            auto& Hand = Game.Hands[0];
            if (Frame == 30 || Frame == 43 || Frame == 56 || Frame == 69)
            {
                const int32 Cell = Frame == 30 || Frame == 69 ? Mid-4 : Frame == 43 ? Mid-2 : Mid;
                Hand.Slots[0] = {Hand.NextToken++, 0};
                Check(Game.PlayCard(0, Hand.Slots[0].Token, Cell));
            }
            if (Frame == 86)
            {
                for (int32 I=0; I<4; ++I) Hand.Slots[I] = {Hand.NextToken++, I%2};
                Check(Game.PortalBatch(0, Game.Tiles[Mid+2].TowerState.SaleToken, 15, Hand.NextToken, Game.Tick));
            }
            if (Frame == 124)
                Check(Game.BeaconMove(0, Game.Tiles[Mid+4].TowerState.SaleToken,
                                      Game.Tiles[Source].TowerState.SaleToken, Dest, Game.Tick));
            if (!(Frame % 2))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("PortalFX-%03d.png"),Frame/2), true, false);
            if (Frame >= 164)
            {
                UE_LOG(LogTemp, Display, TEXT("PortalProof: animation captured, troops=%d"), Game.Army.Num());
                TestStep = INDEX_NONE;
            }
            return;
        }
        if (++TestStep == 38)
        {
            FScreenshotRequest::RequestScreenshot(Table->Scenic ? TEXT("PortalForms.png") :
                Mobile ? TEXT("PortalMobile.png") : TEXT("PortalMenu.png"), true, false);
            UE_LOG(LogTemp, Display, TEXT("PortalProof: requested five forms"));
            if (Table->Scenic) TestStep = INDEX_NONE;
        }
        else if (TestStep == 42)
        {
            PortalCommand(Mid + 2);
            Match->ApplyTestInputs(Game);
            if (Game.Army.Num() != 2 || Game.PortalSlots(0, Mid + 2) != 2)
                UE_LOG(LogTemp, Error, TEXT("PortalProof: batch confirmation did not deliver two troops"));
        }
        else if (TestStep == 58)
        {
            FScreenshotRequest::RequestScreenshot(Mobile ? TEXT("PortalMobileDrop.png") : TEXT("PortalDrop.png"), true, false);
        }
        else if (TestStep == 62)
        {
            CommandMenuOpen = true;
            PortalCommand(Mid + 4);
            PortalTarget({{}, {}, EZAction::Select, Mid - 4});
        }
        else if (TestStep == 78)
        {
            FScreenshotRequest::RequestScreenshot(Mobile ? TEXT("PortalMobileBeacon.png") : TEXT("PortalBeacon.png"), true, false);
        }
        else if (TestStep == 82)
        {
            const int32 To = Game.Tiles.IndexOfByPredicate([&](const FTile& Tile)
            {
                return Game.BeaconTarget(0, Mid + 4, Mid - 4, int32(&Tile - Game.Tiles.GetData()), Game.Tick);
            });
            if (To >= 0) PortalTarget({{}, {}, EZAction::Select, To});
            Match->ApplyTestInputs(Game);
            if (To < 0 || Game.Tiles[Mid - 4].Site != ESite::Empty || Game.PortalSlots(0, Mid + 4) != 2)
            {
                UE_LOG(LogTemp, Error, TEXT("PortalProof: tower relocation failed"));
            }
            else
            {
                UE_LOG(LogTemp, Display, TEXT("PortalProof: batch and beacon orders resolved"));
            }
            TestStep = INDEX_NONE;
        }
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZTowerBuildSequence")))
    {
        const int32 Cell = Game.Castle[0] + 3;
        const int32 StartTick = Game.HandConfig.TowerQuota.Interval;
        const bool UnderAttack = FParse::Param(FCommandLine::Get(), TEXT("ZTowerUnderAttack"));
        if (!TestStep)
        {
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Tick = StartTick;
            Game.Gold[0] = 1000;
            Game.Hands[0].TowerCredits[0] = 1;
            if (!Game.PlayCard(0, HandRules::TowerToken(1), Cell).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Tower construction preview needs an open site and the arrow tower"));
                TestStep = INDEX_NONE;
                return;
            }
            if (UnderAttack)
            {
                const bool Breach = FParse::Param(FCommandLine::Get(), TEXT("ZTowerBreach"));
                for (int32 Gap = Breach ? 1 : 2; Gap <= 2; ++Gap)
                {
                    const int32 Id = Gap == 1 ? 1001 : 1003;
                    const int32 Card = Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
                    if (!Game.GMSpawn(1, Cell + Gap, Card, false).IsEmpty())
                    {
                        UE_LOG(LogTemp, Error, TEXT("Cannot deploy opponent %d"), Id);
                        TestStep = INDEX_NONE;
                        return;
                    }
                    Game.Army.Last().HandStars = 0;
                }
            }
            SpecialPoolShownAt = -1;
            Selected = INDEX_NONE;
        }
        const int32 Frame = TestStep++ - 10;
        if (Frame < 0) return;
        SamplePreview(Frame, StartTick);
        const int32 AfterBuild = Frame - Game.HandConfig.TowerBuildTicks * 30 / BattleTime::Hz;
        const bool UpgradeSequence = FParse::Param(FCommandLine::Get(), TEXT("ZTowerUpgradeSequence"));
        if (UpgradeSequence && (AfterBuild == 18 || AfterBuild == 36 || AfterBuild == 54))
        {
            const FString Error = Game.Upgrade(0, Cell, AfterBuild == 54 ? 1 : 0);
            if (!Error.IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Tower upgrade preview failed: %s"), *Error);
                TestStep = INDEX_NONE;
                return;
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%s-%03d.png"),
                UnderAttack ? TEXT("TowerAttack") : TEXT("TowerHammer"), Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
        if (AfterBuild >= (UpgradeSequence ? 72 : 18)) TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZTowerLights")))
    {
        constexpr int32 Opening = 6 * BattleTime::Hz;
        const int32 Side = FParse::Param(FCommandLine::Get(), TEXT("ZRedTowers")) ? 1 : 0;
        if (!TestStep)
        {
            if (!Preview || !InBattle || Game.MapId != 101)
            {
                UE_LOG(LogTemp, Error, TEXT("Tower lights preview requires map 101"));
                TestStep = INDEX_NONE;
                return;
            }
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Army.Reset();
            Game.IndexArmy();
            Game.Tick = Opening;
            SpecialPoolShownAt = -1;
            Selected = INDEX_NONE;
            const bool Close = !FParse::Param(FCommandLine::Get(), TEXT("ZTowerHUD"));
            const bool Top = FParse::Param(FCommandLine::Get(), TEXT("ZTowerTop"));
            if (Close)
            {
                // Plain paving isolates the particles in the unsaved close-up. HUD checks use live terrain.
                for (auto& Tile : Game.Tiles) Tile.Terrain = 0;
                if (!Table->Setup(Game, Mobile))
                {
                    UE_LOG(LogTemp, Error, TEXT("Cannot set up the tower lights preview"));
                    TestStep = INDEX_NONE;
                    return;
                }
            }
            // Keep the branches on one team to isolate the idle effects from attack flashes.
            const bool Sentry = FParse::Param(FCommandLine::Get(), TEXT("ZSentryLights"));
            const bool Bone = FParse::Param(FCommandLine::Get(), TEXT("ZBoneLights"));
            const bool Pair = Bone || Sentry;
            const int32 Back = 4 * Game.Cols + 5, Front = (Top ? 8 : Close ? 10 : 9) * Game.Cols + 6;
            constexpr int32 Standard[] = {141, 142, 241, 242, 341, 342, 343};
            constexpr int32 Sentries[] = {441, 442};
            constexpr int32 Undead[] = {541, 542};
            const auto Ids = Bone ? MakeArrayView(Undead) : Sentry ? MakeArrayView(Sentries) : MakeArrayView(Standard);
            const int32 Center = 7 * Game.Cols + 8;
            for (int32 I = 0; I < Ids.Num(); ++I)
            {
                const int32 Cell = Pair ? Center - 1 + 2 * I : I < 4 ? Back + 2 * I : Front + 2 * (I - 4);
                const int32 Option = Game.Towers.IndexOfByPredicate([&](const FRow& R)
                    { return R->GetIntegerField(TEXT("id")) == Ids[I]; });
                const FString Error = Game.GMBuild(Side, Cell, ESite::Tower, Option);
                if (!Error.IsEmpty())
                {
                    UE_LOG(LogTemp, Error, TEXT("Cannot preview tower %d: %s"), Ids[I], *Error);
                    TestStep = INDEX_NONE;
                    return;
                }
            }
            Table->Scenic = Close;
            Table->bTopDown = Top;
            Table->Zoom = Close ? (Pair ? 2.45f : 1.72f) : 1.f;
            const FVector Focus = Pair ? Table->Centers[Center] : (Table->Centers[Back + 3] + Table->Centers[Front + 2]) * .5;
            Table->Pan = {Focus.Y, Focus.X + (Top ? 38 : Close ? -36 : 0)};
        }
        const int32 Frame = TestStep++ - 15;
        if (Frame < 0) return;
        SamplePreview(Frame, Opening);
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (Frame == 38 || (Table->Scenic && !FParse::Param(FCommandLine::Get(), TEXT("ZTowerProof")))))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("TowerLights-%s-%s-%03d.png"),
                Side ? TEXT("Red") : TEXT("Blue"), Table->bTopDown ? TEXT("Top") :
                Table->Scenic ? TEXT("Close") : TEXT("HUD"), Frame), true, false);
        if (Frame == 119) TestStep = INDEX_NONE;
        return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("ZBlackHoleSequence")))
    {
        const int32 Target = 6 * Game.Cols + 7, Tower = Target - 2;
        constexpr int32 Opening = 30 * BattleTime::Hz;
        if (!TestStep)
        {
            const auto* Route = Game.TowerRoutes.FindByPredicate([](const FTowerRoute& R) { return R.Kind == 3; });
            if (!Preview || !InBattle || Game.MapId != 101 || !Route || !Route->Branches.IsValidIndex(2))
            {
                UE_LOG(LogTemp, Error, TEXT("Black hole preview requires map 101 and the third magic branch"));
                TestStep = INDEX_NONE;
                return;
            }
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Army.Reset();
            Game.IndexArmy();
            Game.Tick = Opening;
            SpecialPoolShownAt = -1;
            for (int32 Cell : Game.Castle) Game.Tiles[Cell].Cooldown = 100;
            if (!Game.GMBuild(0, Tower, ESite::Tower, Route->Third).IsEmpty() ||
                !Game.GMBuild(0, Tower - 1, ESite::Mine).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot build the black hole preview"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Gold[0] = 500;
            Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZTowerHUD"));
            Table->Zoom = Table->Scenic ? 1.7f : 1.f;
            Table->bTopDown = FParse::Param(FCommandLine::Get(), TEXT("ZTowerTop"));
            const auto Focus = (Table->Centers[Tower] + Table->Centers[Target]) * .5;
            Table->Pan = {Focus.Y, Focus.X};
            Selected = Tower;
        }
        if (TestStep == 9)
        {
            const bool Offered = Hits.ContainsByPredicate([](const FZHit& Hit)
                { return Hit.Action == EZAction::Improve && Hit.Index == 3; });
            if ((!Table->Scenic && !Offered) || !Game.Upgrade(0, Tower, 3).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Black hole branch unavailable, offered=%d"), Offered);
                TestStep = INDEX_NONE;
                return;
            }
            for (int32 Id : {1001, 2004, 1002, 1006})
            {
                const int32 Card = Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
                if (Card < 0 || !Game.GMSpawn(1, Id == 1006 ? Target + 1 : Target, Card, false).IsEmpty())
                {
                    UE_LOG(LogTemp, Error, TEXT("Cannot place a black hole target"));
                    TestStep = INDEX_NONE;
                    return;
                }
                Game.Army.Last().CastingUntil = Opening + 10000;
            }
            Selected = INDEX_NONE;
        }
        if (TestStep >= 9)
        {
            const int32 Start = Opening + Game.TowerStats[Game.Tiles[Tower].Tower].Skill(3071)->Cooldown - BattleTime::Hz;
            SamplePreview(TestStep - 9, Start);
        }
        if (TestStep == 40)
            UE_LOG(LogTemp, Display, TEXT("Black hole preview: survivors=%d deaths=%d gates=%d"),
                Game.Army.Num(), Game.Deaths.Num(), Game.TowerCues.Num());
        if (TestStep == 63) Selected = Tower;
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) && (TestStep == 7 || TestStep >= 27))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BlackHoleTower-%s-%03d.png"),
                Table->bTopDown ? TEXT("Top") : Table->Scenic ? TEXT("Close") : Mobile ? TEXT("Mobile") : TEXT("HUD"), TestStep), true, false);
        if (++TestStep == 67) TestStep = INDEX_NONE;
        return;
    }
    // Isolate one shot at a fixed zoom for comparing charge, beam width and wake across revisions.
    if (FParse::Param(FCommandLine::Get(), TEXT("ZLaserSequence")))
    {
        constexpr int32 StartTick = 6 * BattleTime::Hz;
        const int32 CenterCell = 8 * Game.Cols + 10;
        const bool Wide = FParse::Param(FCommandLine::Get(), TEXT("ZLaserWide"));
        const int32 Gun = Wide ? 8 * Game.Cols + 1 : CenterCell - 3;
        if (!TestStep)
        {
            if (!Preview || !InBattle || Game.MapId != 101 || Game.Cols < 16 || Game.Rows < 10)
            {
                UE_LOG(LogTemp, Error, TEXT("Laser capture needs the preview arena on map 101"));
                TestStep = INDEX_NONE;
                return;
            }
            Speed = 0;
            Game.Auto = Game.RedAuto = false;
            Game.GMUsed = true;
            Game.Tick = StartTick;
            Game.Army.Reset();
            Game.Impacts.Reset();
            Game.TowerCues.Reset();
            Game.MortarFires.Reset();
            Game.Deaths.Reset();
            Game.Fallen.Reset();
            Table->March.Reset();
            Table->Scenic = Wide && FParse::Param(FCommandLine::Get(), TEXT("ZScenic"));
            if (Wide) Table->ResetView(true);
            else
            {
                Table->Zoom = 1.39f;
                Table->Pan = {Table->Centers[CenterCell].Y, Table->Centers[CenterCell].X};
            }
            for (int32 Cell : Game.Castle) Game.Tiles[Cell].Cooldown = 100;
            auto PlaceTower = [&](int32 Cell, int32 Side, int32 Id, int32 HP)
            {
                auto& Site = Game.Tiles[Cell];
                Site.Site = ESite::Tower;
                Site.Side = Side;
                Site.Tower = Game.Towers.IndexOfByPredicate([&](const FRow& R) { return R->GetIntegerField(TEXT("id")) == Id; });
                Site.Level = Id % 100 / 10;
                Site.HP = Site.MaxHP = HP;
                Site.BuiltTick = StartTick - 4 * BattleTime::Hz;
                Site.Cooldown = 100;
                Site.TowerState = {};
            };
            PlaceTower(Gun, 0, 242, 313);
            PlaceTower(CenterCell + 3, 1, 530, 1410);
            Game.Tiles[Gun].TowerState.LaserStart = StartTick;
            if (FParse::Param(FCommandLine::Get(), TEXT("ZLaserHaste")))
                Game.Tiles[Gun].TowerState.AttackSpeed = {50, StartTick + 8 * BattleTime::Hz};
            if (Wide)
            {
                // Fire in both directions with the full map and the space beyond its edges visible.
                const int32 Mirror = 4 * Game.Cols + Game.Cols - 2;
                PlaceTower(Mirror, 1, 242, 313);
                Game.Tiles[Mirror].TowerState.LaserStart = StartTick;
            }
            // Stationary targets with staggered health make successive hit effects visible.
            auto PlaceTarget = [&](int32 Delta, int32 Side, int32 Id, int32 HP)
            {
                const int32 Card = Game.Cards.IndexOfByPredicate([&](const FCard& C) { return C.Id == Id; });
                if (!Game.Cards.IsValidIndex(Card))
                {
                    UE_LOG(LogTemp, Error, TEXT("Missing laser preview target %d"), Id);
                    return;
                }
                Game.Cards[Card].Speed = 0;
                Game.Cards[Card].HP = HP;
                auto& Unit = Game.Army.Add_GetRef(FSoldier{Side, Card, CenterCell + Delta, INDEX_NONE, float(HP)});
                Unit.Serial = 100 + Game.Army.Num();
                Unit.HandStars = 0;
                Unit.Cooldown = 100;
                Unit.CastingUntil = StartTick + 1000;
            };
            PlaceTarget(-1, 0, 1002, 1040);
            PlaceTarget(0, 1, 2001, 528);
            PlaceTarget(1, 1, 2004, 805);
            PlaceTarget(2, 1, 1001, 1280);
            Game.IndexArmy();
            Selected = Wide ? INDEX_NONE : Gun;
        }
        const int32 Index = TestStep++ - 12; // Allow the camera and textures to settle.
        if (Index < 0) return;
        static constexpr int32 Samples[] = {3, 90, 180, 300, 340, 354, 365, 382, 405, 456, 493, 529, 598, 655};
        const bool Proof = FParse::Param(FCommandLine::Get(), TEXT("ZLaserProof"));
        const int32 At = Proof ? Samples[Index] : Index;
        SamplePreview(At, StartTick);
        if (Proof || At % 30 == 0)
            UE_LOG(LogTemp, Display, TEXT("LaserFrame %d phase %d ticksLeft %d units %d building %.0f"),
                At, int32(Game.LaserPhase(Gun)), Game.LaserRemaining(Gun), Game.Army.Num(), double(Game.Tiles[CenterCell + 3].HP));
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%04d.png"),
                Wide ? TEXT("LaserWide") : Proof ? TEXT("PhotonCheck") : TEXT("PhotonLaser"), At), true, false);
        if (Index + 1 >= (Proof ? int32(UE_ARRAY_COUNT(Samples)) : 660)) TestStep = INDEX_NONE;
        return;
    }
    const bool SniperSequence = FParse::Param(FCommandLine::Get(), TEXT("ZSniperSequence"));
    const bool ThornSequence = FParse::Param(FCommandLine::Get(), TEXT("ZThornSequence"));
    const bool MortarSequence = FParse::Param(FCommandLine::Get(), TEXT("ZMortarSequence"));
    const bool CannonSequence = FParse::Param(FCommandLine::Get(), TEXT("ZCannonSequence"));
    const bool Shells = MortarSequence || CannonSequence;
    const bool ArcaneSequence = FParse::Param(FCommandLine::Get(), TEXT("ZArcaneSequence"));
    const bool AuraSequence = FParse::Param(FCommandLine::Get(), TEXT("ZTowerAuras"));
    const bool BellSequence = FParse::Param(FCommandLine::Get(), TEXT("ZBellSequence"));
    const int32 Frames = BellSequence ? 186 : ArcaneSequence ? 240 : ThornSequence || MortarSequence ? 150 : SniperSequence ? 102 : 38;
    const int32 Kind = BellSequence ? 5 : ArcaneSequence || AuraSequence ? 3 : Shells ? 2 : 1 + TestStep / Frames, Frame = TestStep % Frames;
    const bool HUD = FParse::Param(FCommandLine::Get(), TEXT("ZTowerHUD"));
    const int32 Opening = (HUD ? 1 + Kind * 15 : 14 + Kind * 2) * BattleTime::Hz;
    const int32 Middle = (Game.Rows / 2) * Game.Cols + Game.Cols / 2;
    // Keep both lanes on original paving on the desktop and mobile arenas.
    const int32 Near = Middle + (Game.Rows >= 14 ? 2 : 1) * Game.Cols;
    const int32 Far = Middle - (Game.Rows >= 14 ? 3 : 2) * Game.Cols;
    if (!Frame)
    {
        if (!Preview || !InBattle || !Game.Horizontal || Game.Cols < 9 || Game.Rows < 6 || Game.TowerRoot(Kind) < 0)
        {
            UE_LOG(LogTemp, Error, TEXT("Tower preview needs the horizontal arena and tower route %d"), Kind);
            TestStep = INDEX_NONE;
            return;
        }
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.GMUsed = true;
        Game.Tick = Opening;
        Game.Army.Reset();
        Game.Impacts.Reset();
        Game.TowerCues.Reset();
        Game.MortarFires.Reset();
        Game.Deaths.Reset();
        Game.Fallen.Reset();
        Table->March.Reset();
        Table->Scenic = !HUD;
        Table->Zoom = HUD ? 1.f : 1.65f;
        Table->bTopDown = HUD && FParse::Param(FCommandLine::Get(), TEXT("ZTowerTop"));
        Table->Pan = {Table->Centers[Middle].Y, Table->Centers[Middle].X + 60};
        for (int32 Cell : Game.Castle) Game.Tiles[Cell].Cooldown = 30;
        const auto* Cannon = Game.TowerStats.FindByPredicate([](const FTowerStats& Stats) { return Stats.Skill(3023) != nullptr; });
        const int32 ChargeTicks = Cannon ? Cannon->Skill(3023)->Ticks(0) : 0;
        // The HUD preview samples the real charge at 18 intervals, then switches to 30 fps.
        // Keep the soldiers and the other towers idle until just before the first pulse.
        const int32 PreRoll = HUD && Kind == 2 && !Shells ? FMath::Max(0, ChargeTicks - 12) : 0;
        Game.Tick -= PreRoll;
        auto Place = [&](int32 Cell, int32 Side, int32 Form)
        {
            auto& Site = Game.Tiles[Cell];
            const int32 Id = Kind * 100 + Form;
            Site.Site = ESite::Tower;
            Site.Side = Side;
            Site.Tower = Game.Towers.IndexOfByPredicate([&](const FRow& R) { return R->GetIntegerField(TEXT("id")) == Id; });
            Site.Level = Form / 10;
            Site.HP = Site.MaxHP = 800;
            Site.BuiltTick = Game.Tick - 5 * BattleTime::Hz;
            Site.Cooldown = .45f + PreRoll * BattleTime::Step;
            Site.TowerFocus = {};
            Site.TowerState = {};
            auto& State = Site.TowerState;
            State.ReadyAt[0] = State.ReadyAt[1] = Opening + 17;
            if (SniperSequence && Id == 142)
            {
                // Separate Snipe from normal shots. Headshot has no release or cooldown.
                Site.HP = Site.MaxHP = Game.Towers[Site.Tower]->GetNumberField(TEXT("hp"));
                State.ReadyAt[0] = Opening + 24;
                State.ReadyAt[1] = 0;
            }
            if (Kind == 5) State.Souls = Form == 41 ? 6 : 3;
            if (Id == 242)
            {
                const auto* Charge = Game.TowerStats[Site.Tower].Skill(3023);
                if (Charge) State.LaserStart = Opening + 12 - Charge->Ticks(0);
            }
        };
        const int32 Card = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
        if (Card == INDEX_NONE)
        {
            UE_LOG(LogTemp, Error, TEXT("Missing infantry in tower preview"));
            TestStep = INDEX_NONE;
            return;
        }
        if (AuraSequence)
        {
            // The middle mage receives both auras at the edge of the sentry's defense radius.
            const int32 Lane = Near - (Game.Cols >= 18 ? 5 : 0);
            Place(Lane - 2, 0, 43);
            Game.Tiles[Lane - 2].TowerState.ReadyAt[1] = Opening + 100;
            if (!Game.GMBuild(0, Lane + 2, ESite::Tower, Game.TowerRoot(4)).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot place the aura preview sentry"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Tiles[Lane + 2].Cooldown = 30;
            for (int32 Offset : {-3, -1, 0, 1, 3})
            {
                const int32 Id = Offset == -3 ? 2004 : Offset <= 0 ? 1007 : Offset == 1 ? 1001 : 1008;
                const int32 Index = Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; });
                if (!Game.GMSpawn(Offset == -3, Lane + Offset, Index, false).IsEmpty() ||
                    Game.Army.Last().Cell != Lane + Offset)
                {
                    UE_LOG(LogTemp, Error, TEXT("Cannot place aura preview unit %d"), Id);
                    TestStep = INDEX_NONE;
                    return;
                }
                auto& U = Game.Army.Last();
                U.HandStars = 0;
                U.CastingUntil = Opening + 100;
            }
            const auto Center = Table->Centers[Lane];
            Table->Pan = {Center.Y, Center.X};
            Table->Zoom = HUD ? 1.f : 1.48f;
            Table->bTopDown = FParse::Param(FCommandLine::Get(), TEXT("ZTowerTop"));
        }
        else if (BellSequence)
        {
            const int32 Bell = Near - Game.Cols - (Game.Cols >= 18 ? 6 : 3), Victim = Bell + 2;
            Place(Bell, 0, 42);
            auto& Site = Game.Tiles[Bell];
            Site.HP = Site.MaxHP = Game.Towers[Site.Tower]->GetNumberField(TEXT("hp"));
            Site.Cooldown = 30;
            Site.TowerState.ReadyAt[0] = Opening + 10;
            if (!Game.GMSpawn(1, Victim, Card, false).IsEmpty() || Game.Army.Last().Cell != Victim)
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot place the bell preview target"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Army.Last().CastingUntil = Opening + Frames;
            const auto Center = (Table->Centers[Bell] + Table->Centers[Victim]) * .5;
            Table->Zoom = HUD ? 1.35f : 2.27f;
            Table->Pan = {Center.Y, Center.X + 7};
            if (HUD) Selected = Bell;
        }
        else if (ArcaneSequence)
        {
            // Stagger both opening casts so the prism, the cell pulse and the five-second mark are visible.
            const int32 Gun = Near - Game.Cols - (Game.Cols >= 18 ? 6 : 3), Victim = Gun + 3;
            Place(Gun, 0, 41);
            auto& Site = Game.Tiles[Gun];
            Site.HP = Site.MaxHP = Game.Towers[Site.Tower]->GetNumberField(TEXT("hp"));
            Site.Cooldown = 7.2f; // Show one basic shot just after the seal expires.
            Site.TowerState.ReadyAt[0] = Opening + 12;
            Site.TowerState.ReadyAt[1] = Opening + 40;
            const int32 Knight = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2007; });
            if (Knight < 0 || !Game.GMSpawn(1, Victim, Knight, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("Cannot place the arcane spire preview target"));
                TestStep = INDEX_NONE;
                return;
            }
            // Isolate the seal from the knight's own violet aura.
            auto& Unit = Game.Army.Last();
            Unit.HandStars = 0;
            Unit.HP = Game.MaxHP(Unit);
            Unit.CastingUntil = Opening + Frames;
            const auto Center = FMath::Lerp(Table->Centers[Gun], Table->Centers[Victim], .516);
            Table->Zoom = HUD ? 1.f : 2.27f;
            Table->Pan = {Center.Y, Center.X + 7};
            if (HUD) Selected = Gun;
        }
        else if (CannonSequence)
        {
            // Four simultaneous primary shots, with no laser or cluster obscuring contact.
            Table->Zoom = HUD ? 1.f : 1.25f;
            for (int32 I = 0; I < 4; ++I)
            {
                const int32 Side = I % 2, Lane = I < 2 ? Far : Near;
                const int32 Sign = Side ? 1 : -1, Gun = Lane + Sign * 4;
                Place(Gun, Side, I == 3 ? 41 : (I + 1) * 10);
                Game.Tiles[Gun].TowerState.ReadyAt[1] = Opening + 100;
                auto& U = Game.Army.Add_GetRef(FSoldier{1 - Side, Card, Lane + Sign, INDEX_NONE, 1400});
                U.Serial = 101 + I;
                U.CastingUntil = Opening + 100;
            }
        }
        else if (MortarSequence)
        {
            // One round, then march a second enemy into the actual impact cell after contact.
            const int32 Landing = Middle + Game.Cols + 3, Gun = Landing - 3;
            Place(Gun, 0, 41);
            Game.Tiles[Gun].TowerState.ReadyAt[1] = Opening + 12 * BattleTime::Hz;
            for (int32 Offset : {0, 1})
            {
                auto& U = Game.Army.Add_GetRef(FSoldier{1, Card, Landing + Offset, INDEX_NONE, 1800});
                U.Serial = 101 + Offset;
                U.HandStars = 0;
                U.Cooldown = 30;
                U.CastingUntil = Opening + (Offset ? 24 : 18);
                // Reserve the direct crossing. The normal movement code resolves the arrival.
                if (Offset) U.Next = Landing;
            }
            const auto Center = FMath::Lerp(Table->Centers[Gun], Table->Centers[Landing], .57);
            Table->Zoom = HUD ? 1.f : 1.65f;
            Table->Pan = {Center.Y, Center.X};
            if (HUD) Selected = Gun;
        }
        else if (ThornSequence)
        {
            // An approaching soldier must stop and resume under the real 3012 timer.
            // Keep normal attacks on cooldown so the lower 3011 slow ring cannot mask release.
            const int32 ThornCell = Middle + Game.Cols + 2;
            if (Game.Cols < 13)
            {
                UE_LOG(LogTemp, Error, TEXT("Thorn capture requires a wide arena"));
                TestStep = INDEX_NONE;
                return;
            }
            Place(ThornCell, 0, 41);
            auto& Site = Game.Tiles[ThornCell];
            Site.Cooldown = 30;
            int32 CastTick = BattleTime::Hz;
            FParse::Value(FCommandLine::Get(), TEXT("ZThornCastTick="), CastTick);
            Site.TowerState.ReadyAt[1] = Opening + CastTick;
            auto& Target = Game.Army.Add_GetRef(FSoldier{1, Card, ThornCell + 3, INDEX_NONE, float(Game.Cards[Card].HP)});
            Target.Serial = 101;
            Target.HandStars = 0;
            const auto Center = FMath::Lerp(Table->Centers[ThornCell], Table->Centers[ThornCell + 3], .45);
            Table->Zoom = 2.f;
            Table->Pan = {Center.Y, Center.X};
            if (HUD) Selected = ThornCell;
        }
        else
        {
            Place(Far - 3, 0, 10);
            Place(Far - 2, 0, 20);
            Place(Far + 2, 1, 30);
            Place(Near - 2, 0, 41);
            Place(Near + 2, 1, 42);
            if (HUD)
            {
                Selected = Near + 2;
                if (Kind == 1)
                    Game.GMBuild(0, Far-4, ESite::Camp, Card);
            }
            Game.Cards[Card].Speed = 0;
            Game.Cards[Card].HP = 1400;
            for (int32 Lane : {Near, Far})
                for (int32 Side : {0, 1})
                {
                    const int32 At = Lane + (Side ? 0 : 1);
                    auto& Unit = Game.Army.Add_GetRef(FSoldier{Side, Card, At, INDEX_NONE, 1400});
                    Unit.Serial = Kind * 100 + Game.Army.Num();
                    Unit.Cooldown = 30;
                    if (Kind == 4 && !Side && Lane == Near) Unit.HP = 550; // Both healing and the ward can trigger.
                    if (Kind == 5 && Side && Lane == Far) Unit.HP = 1; // Visualize a soul leaving a real casualty.
                }
        }
        Game.IndexArmy();
    }
    if (HUD && Kind == 2 && !Shells && Frame < 18)
    {
        const int32 Start = Game.Tiles[Near+2].TowerState.LaserStart;
        SamplePreview(0, Start + (Opening + 12 - Start) * Frame / 18);
    }
    else SamplePreview(Frame, Opening);
    if (BellSequence)
    {
        if (HUD && Frame == 5) UnitDetails.Move(UnitDetails.MaxOffset);
        if (HUD && (Frame == 100 || Frame == 130))
        {
            const int32 Key = Frame == 100 ? 3068 : 3069;
            const auto* Word = Hits.FindByPredicate([&](const FZHit& H)
                { return H.Action == EZAction::Tip && H.Index == Key && H.InlineLink == 0; });
            const auto Hit = Word ? HitAt((Word->Min + Word->Max) * .5) : FZHit{};
            if (Hit.Action != EZAction::Tip || Hit.Index != Key || Hit.InlineLink != 0)
            {
                UE_LOG(LogTemp, Error, TEXT("Bell preview has no visible link for %d"), Key);
            }
            else Activate(Hit.Action, Hit.Index, Hit.InlineLink);
        }
        if (HUD && (Frame == 110 || Frame == 140))
        {
            if (!Tip || !Hits.ContainsByPredicate([](const FZHit& H) { return H.Action == EZAction::TipBack; }))
                UE_LOG(LogTemp, Error, TEXT("Bell preview failed to open a buff tooltip"));
            Activate(EZAction::TipBack);
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (Frame == 7 || Frame == 26 || Frame == 54 || Frame == 105 || Frame == 135 || Frame == 175 ||
             FParse::Param(FCommandLine::Get(), TEXT("ZBellFrames"))))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Bell-%03d.png"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    if (AuraSequence)
    {
        if ((Frame == 12 || Frame == 23 || Frame == 36) && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("TowerAuras-%02d.png"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    if (CannonSequence)
    {
        if (Frame == 23 && Game.TowerCues.Num() != 4)
            UE_LOG(LogTemp, Error, TEXT("Expected four shots in cannon preview, got %d"), Game.TowerCues.Num());
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (Frame == 19 || Frame == 23 || Frame == 24 || Frame == 26 || Frame == 30 || Frame == 35))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Cannon%s-%02d.png"),
                HUD ? (Table->bTopDown ? TEXT("Top") : TEXT("HUD")) : TEXT("FX"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    if (ArcaneSequence)
    {
        const bool Proof = Frame == 21 || Frame == 26 || Frame == 62 || Frame == 68 || Frame == 79 ||
                           Frame == 107 || Frame == 150 || Frame == 209 || Frame == 210 ||
                           Frame == 218 || Frame == 220 || Frame == 222 || Frame == 225;
        if (Proof && Game.Army.Num() == 1)
            UE_LOG(LogTemp, Display, TEXT("Arcane frame=%d tick=%d sealed=%d"), Frame, Game.Tick - Opening,
                int32(Game.Army[0].Sealed(Game.Tick)));
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (Proof || (!HUD && !FParse::Param(FCommandLine::Get(), TEXT("ZArcaneProof")))))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Arcane-%03d.png"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    if (MortarSequence)
    {
        if (!Game.TowerCues.IsEmpty()) Game.Tiles[Middle + Game.Cols].Cooldown = 30;
        if (Frame % 6 == 0 && Game.Army.Num() >= 2)
            UE_LOG(LogTemp, Display, TEXT("Mortar frame=%d tick=%d fires=%d cells=%d,%d burns=%d,%d hp=%.1f,%.1f"),
                Frame, Game.Tick - Opening, Game.MortarFires.Num(), Game.Army[0].Cell, Game.Army[1].Cell,
                Game.Army[0].SpellBurns.Num(), Game.Army[1].SpellBurns.Num(), double(Game.Army[0].HP), double(Game.Army[1].HP));
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
            (!HUD || Frame == 19 || Frame == 36 || Frame == 69 || Frame == 121))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Mortar-%03d.png"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    if (ThornSequence)
    {
        if (Game.Army.Num() != 1)
        {
            UE_LOG(LogTemp, Error, TEXT("Expected one infantry target in the thorn preview"));
            TestStep = INDEX_NONE;
            return;
        }
        const auto& Target = Game.Army[0];
        if (Frame % 3 == 0)
            UE_LOG(LogTemp, Display, TEXT("Thorn frame=%d tick=%d cell=%d progress=%.3f rooted=%d"),
                Frame, Game.Tick - Opening, Target.Cell, double(Target.Progress), int32(Target.TowerDebuffs.Rooted(Game.Tick)));
        if (Frame == Frames - 1 && Target.TowerDebuffs.RootUntil <= Opening)
            UE_LOG(LogTemp, Error, TEXT("Thorn preview missed its target"));
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Thorn-%03d.png"), Frame), true, false);
        if (++TestStep == Frames) TestStep = INDEX_NONE;
        return;
    }
    // Inspect the friendly upgrade prompt as well as the enemy's final form for both aura routes.
    if (HUD && (Kind == 3 || Kind == 4) && Frame == 28)
        Activate(EZAction::Select, Far - 3);
    if (Frame == 21 && (!Game.TowerCues.Num() || (Kind == 2 && Game.LaserPhase(Near + 2) != ETowerPhase::Firing)))
        UE_LOG(LogTemp, Error, TEXT("Tower preview no volley for family %d"), Kind);
    if ((SniperSequence || Frame == 9 || Frame == 15 || Frame == 18 || Frame == 23 || Frame == 31 || Frame == 37) &&
         FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Tower%s-%d-%02d.png"),
            HUD ? (Table->bTopDown ? TEXT("Top") : TEXT("HUD")) : TEXT("FX"), Kind, Frame), true, false);
    if (++TestStep == Frames * (SniperSequence ? 1 : 5)) TestStep = INDEX_NONE;
}
#endif
