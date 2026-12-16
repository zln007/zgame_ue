#include "ZCombatVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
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

    FDeathShard S;
    TestTrue(TEXT("Stagger and expiration"), !S.Sample(17, 0, {76, 76}, false, 84) &&
             S.Sample(17, 0, {76, 76}, false, 85) && !S.Sample(17, 2, {76, 76}, true, 112) &&
             !S.Sample(17, 5, {76, 76}, true, 608));
    for (bool Flip : {false, true})
        for (const auto Pixels : {FIntPoint(76, 76), FIntPoint(129, 83), FIntPoint(228, 228)})
        {
            TBitArray<> Used(false, Pixels.X * Pixels.Y);
            for (int32 I = 0; I < 6; ++I)
            {
                if (!S.Sample(17, I, Pixels, Flip, 205))
                    return false;
                const auto& R = S.Crop;
                for (int32 Y = R.Min.Y; Y < R.Max.Y; ++Y)
                    for (int32 X = R.Min.X; X < R.Max.X; ++X)
                    {
                        const int32 Idx = Y * Pixels.X + X;
                        if (!Used.IsValidIndex(Idx) || Used[Idx])
                            return false;
                        Used[Idx] = true;
                    }
                TestTrue(TEXT("Each piece darkens and fades on its own arc"),
                         S.Opacity == 1 && S.Travel.Y > 0 && S.Sample(17, I, Pixels, Flip, 500) &&
                         S.Opacity < 1 && S.Brightness < .8f);
            }
            TestFalse(TEXT("Six real UV regions cover the full last pose"), Used.Contains(false));
        }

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
    };
    Duel(1001);
    G.Step();
    if (G.Impacts.Num() != 1 || G.Deaths.Num() != 1)
        return false;
    TestTrue(TEXT("Lethal hit removes the victim now, but shatters on the contact frame"),
             !G.Soldier(92) && G.Deaths[0].Unit.Serial == 92 && G.Impacts[0].Source == 91 &&
             G.Impacts[0].DelayMs == 80 && G.Deaths[0].ContactMs == 380);
    for (int32 I = 0; I < BattleTime::FromTenths(8); ++I)
        G.Step();
    TestTrue(TEXT("Death expires independently of the damage number"), G.Deaths.IsEmpty() && !G.Impacts.IsEmpty());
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
                         Card.PierceChance == 0 && Card.AdvancedSpec.PierceChance == .5f);
                G.Army[0].Form = Form;
                Card.AdvancedSpec.Crit = Card.Crit = Critical ? 1 : 0;
                G.Army[1].Cooldown = 10;
                G.Army[1].HP = 100;
                G.Cards[G.Army[1].Card].Defense = 8;
                G.Step();
                if (G.Impacts.Num() != 1)
                    return false;
                const auto& Shot = G.Impacts[0];
                const bool Pierce = Form == EUnitForm::Advanced && Seed == 1;
                const float Raw = Card.Spec(Form).Attack * (Critical ? 1.5f : 1.f);
                const float Armor = G.Cards[G.Army[1].Card].Armor(4);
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
        auto& Site = G.Tiles[G.Tiles[Angel.Cell].Adjacent[0]];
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
        auto& Site = G.Tiles[G.Tiles[G.Army[0].Cell].Adjacent[0]];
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
    Duel(1005);
    G.Army[1].Cooldown = 10;
    const int32 Windup = G.Cards[G.Army[0].Card].Bomber.ImpactTicks;
    for (int32 I = 0; I <= Windup; ++I)
        G.Step();
    TestTrue(TEXT("Self destruction uses only its authored clip"),
             G.TerminalAttacks.Num() == 1 && G.Deaths.Num() == 1 && G.Deaths[0].Unit.Serial == 92 &&
             G.Deaths[0].ContactMs == G.Tick * BattleTime::Ms);
    Duel(1001);
    TestTrue(TEXT("Rematch clears death cues"), G.Deaths.IsEmpty() && G.TerminalAttacks.IsEmpty());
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
    return true;
}

// Fixed, unsaved preview of two real exchanges. Includes mirrored and airborne victims.
void AZBattleHUD::CheckCombatFX()
{
    const bool Pierce = FParse::Param(FCommandLine::Get(), TEXT("ZPierce"));
    const bool Holy = FParse::Param(FCommandLine::Get(), TEXT("ZHolyBolt"));
    const bool PlayScale = (Pierce && FParse::Param(FCommandLine::Get(), TEXT("ZPierceHUD"))) ||
                           (Holy && FParse::Param(FCommandLine::Get(), TEXT("ZHolyBoltHUD")));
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
        Table->Zoom = PlayScale ? 1.f : Pierce ? 1.45f : (Arrows || Holy) ? 1.7f : 3.f;
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2 - 1;
        const auto Mid = (Table->Centers[Cell] + Table->Centers[Cell + 2]) * .5;
        Table->Pan = {Mid.Y, Mid.X + 105};
        for (int32 Id : {1001, 2001, 2005, 2004})
        {
            const int32 I = Game.Army.Num();
            int32 At = Cell + 2 * (I / 2);
            if (Holy)
            {
                // Monk on the left (one hex), priest on the right (two hexes).
                if (I == 0 || I == 2)
                {
                    Id = 1004;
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
            if ((Pierce || Holy) && (I == 1 || I == 3))
            {
                // Separate moving ground and air targets so the two contacts are readable.
                U.Next = At + (U.Side ? -1 : 1);
                Game.Tiles[U.Next].Terrain = 0;
                Game.Cards[Card].Speed = Holy ? .2f : .45f;
            }
            if (((Arrows || Holy) && I == 2) || (Pierce && I == 0))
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
    SamplePreview(N);
    if (Holy && (N == 9 || N == 39))
    {
        const auto& Shots = Game.Impacts;
        if (Shots.Num() < 2 || Shots.Last(1).Projectile != EAttackProjectile::HolyBolt ||
            Shots.Last().Projectile != EAttackProjectile::HolyBolt || Shots.Last(1).Target != 1 || Shots.Last().Target != 3)
        {
            UE_LOG(LogTemp, Error, TEXT("Holy bolt preview: unexpected volley at frame %d"), N);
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
    if (N == 72)
    {
        UE_LOG(LogTemp, Display, TEXT("Combat preview OK: 72 frames, compact %d"), Mobile);
        TestStep = INDEX_NONE;
        return;
    }
    if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%s-%03d.png"),
            Holy ? (PlayScale ? TEXT("HolyBoltHUD") : TEXT("HolyBolt")) :
                PlayScale ? TEXT("Pierce2HUD") : Pierce ? TEXT("Pierce2") : Arrows ? TEXT("Arrows") : TEXT("Combat"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
    ++TestStep;
}
#endif
