#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "ZAngelVisual.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAngelTest, "ZGame.Landscape.Angel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAngelTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 A = Find(1008), Soldier = Find(1001);
    if (A < 0 || Soldier < 0)
        return false;
    auto& Card = G.Cards[A];
    int32 Cell = 0;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 312);
        G.Programs[0].Reset();
        G.Programs[1].Reset();
        G.Gold[1] = G.Tick = 0;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        Card.Stars = Stars;
        Card.Advanced = false;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        for (auto& C : G.Cards)
        {
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Crit = C.AdvancedSpec.Crit = 0;
        }
    };
    auto Direct = [&](int32 Slot, int32 Target = 0)
    {
        auto& P = G.Programs[0].Add(1008);
        P.Rules.Add({91, {2}, {}, {}, {Target}, {{1, Slot}}});
        P.Rules.Add({92, {2}, {}, {}, {}, {{4}}});
    };
    auto Add = [&](int32 Id, int32 Side, int32 D = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("Spawn unit"), G.GMSpawn(Side, Cell + D, Find(Id), Advanced).IsEmpty());
        G.Army.Last().Cooldown = 30;
        return G.Army.Last();
    };
    auto Through = [&](int32 Tick)
    {
        while (G.Tick < Tick && G.Winner == -2)
            G.Step();
    };
    Reset(1);
    TestTrue(TEXT("1018 at one star, no premature 3042 or 3041"),
             Add(1008, 0).HP == 520 && Card.Armor(1) == 3 && Card.Angel.Spells.Num() == 4);
    Reset(2);
    TestFixedEqual(*this, TEXT("3042 enhanced spawn HP"), Add(1008, 0).HP, 624.f);
    TestFixedEqual(*this, TEXT("3042 enhanced armor"), Card.Armor(2), 3.6f, .0001f);
    Reset(4);
    TestTrue(TEXT("Only breakthrough grants the sword"),
             Card.AdvancedSpec.Angel.Spells.Num() == 5 && Card.BattleForm(0, EUnitForm::Standard) == EUnitForm::Base);
    Card.Advanced = true;
    TestTrue(TEXT("Promotion selects the right spell book for each side"),
             Card.BattleForm(0, EUnitForm::Standard) == EUnitForm::Advanced &&
             Card.BattleForm(1, EUnitForm::Standard) == EUnitForm::Base);

    Reset(1);
    Add(1008, 0);
    Add(1001, 0).HP = 40;
    Add(1001, 0, 4).HP = 1;
    Add(2001, 1);
    auto& Ally = G.Army[1];
    auto& Enemy = G.Army[3];
    Enemy.PreviousFeet = Enemy.Feet = G.CenterXY(Cell);
    for (int32 I : {0, 1})
    {
        auto& Friend = G.Army[I];
        Friend.PreviousFeet = Friend.Feet = Enemy.Feet + FIntPoint((I ? -1 : 1) * (G.BodyRadius(Friend) + G.BodyRadius(Enemy)), 0);
    }
    const int32 Release = 1 + Card.Angel.ReleaseTicks;
    const int32 ShieldEnd = Release + 5 * BattleTime::Hz;
    Ally.Ward = {20, 20, ShieldEnd + 10};
    Through(Release - 1);
    TestTrue(TEXT("Shield locks lowest HP ratio within three cells, windup holds position"),
             G.Army[0].Angel.Target == Ally.Serial && G.Army[0].Angel.ReadyAt[1] == 1 + 10 * BattleTime::Hz &&
             G.Army[0].Next < 0 && !Ally.Invincible(G.Tick));
    G.Step();
    TestTrue(TEXT("116 coexists with infantry guard and monk ward, only guard has a sprite"),
             Ally.Invincible(G.Tick) && Ally.ShieldUntil == ShieldEnd && Ally.Ward.Active(G.Tick) &&
             Ally.Guarding(G.Tick) && G.BuffIcons(Ally).Num() == 1 && G.BuffIcons(Ally).Contains(G.Buffs.Find(109)));
    Enemy.AI.Selected = {EAITarget::Unit, Ally.Serial, Cell, 1};
    Enemy.Cooldown = 0;
    Ally.Burn = {Release + 1, ShieldEnd + 10};
    Through(Release + BattleTime::DecisionPeriod);
    TestTrue(TEXT("Locked enemy switches while the shield also blocks terrain before ward absorption"),
             Ally.HP == 40 && Ally.Ward.Amount == 20 && G.Army[0].HP < 520 &&
             Enemy.AI.Selected.Id != Ally.Serial);
    Through(ShieldEnd - 1);
    Ally.Burn = {ShieldEnd, ShieldEnd + 10};
    G.Step();
    TestTrue(TEXT("Five seconds later the next tick spends ward again"),
             !Ally.Invincible(G.Tick) && Ally.Ward.Amount < 20);

    for (int32 Stars : {1, 3, 4})
    {
        Reset(Stars);
        Add(1001, 0, 1, true).HP = 0;
        Add(1001, 0, 1).HP = 0;
        Add(2001, 0, 1).HP = 0;
        G.Step();
        TestTrue(TEXT("Only corpses enabled by faction enter the pool"), G.Fallen.Num() == 2);
        if (Stars == 4)
            G.Programs[0].Add(1008, FAIProgram{}); // 1036 is automatic even without a cast instruction.
        else
            Direct(5, 15); // Empty cell is targetable even without a live body to select.
        Add(1008, 0);
        Through(Release);
        const int32 Slot = Stars == 4 ? 4 : 5;
        const auto* Revive = Card.Angel.Spells.FindByPredicate([Slot](const FAngelSpell& Spell) { return Spell.Slot == Slot; });
        TestTrue(TEXT("Correct revive variant, slot and independent cooldown"),
                 Revive && G.Army.Num() == 1 && G.Army[0].SkillSlot == Slot &&
                 G.Army[0].Angel.ReadyAt[Slot] == 2 + Revive->Cooldown);
        G.Step();
        if (!TestTrue(TEXT("1018 returns one, 1036 returns every eligible ally"),
                      G.Army.Num() == (Stars == 4 ? 3 : 2) && G.Fallen.Num() == (Stars == 4 ? 0 : 1)))
            return false;
        TestTrue(TEXT("Resurrection restores the original form, full HP, cell and AI event"),
                 G.Army[1].Form == EUnitForm::Advanced && G.Army[1].AI.Revived &&
                 G.Army[1].HP == G.MaxHP(G.Army[1]) && G.Army[1].Cell == Cell + 1 && G.Revivals.Num() == 1);
    }

    Reset(1);
    Direct(5);
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Base});
    Add(1008, 0);
    Add(1008, 0);
    G.Step();
    TestTrue(TEXT("Two angels cannot spend the same corpse"),
             G.Army[0].Angel.Slot == 5 && G.Army[1].Angel.ReadyAt[5] == 0);
    G.Army[0].Frost.Until = 2 * BattleTime::Hz;
    Through(Release);
    TestTrue(TEXT("Frozen release frees the reservation"), G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);
    Through(2 * Release + 1);
    TestTrue(TEXT("Second caster can now revive"), G.Army.Num() == 3 && G.Fallen.IsEmpty());

    Reset(4);
    G.Programs[0].Add(1008, FAIProgram{});
    Add(1008, 0);
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Base});
    G.Step();
    G.Army[0].HP = 0;
    G.Step();
    TestTrue(TEXT("A dead caster frees its reservation and leaves its own corpse"),
             G.Fallen.Num() == 2 && G.Fallen[0].ReservedBy < 0 && G.Army.IsEmpty());

    Reset(4);
    G.Programs[0].Add(1008, FAIProgram{});
    Add(1008, 0);
    for (int32 I = 0; I < 5; ++I)
        Add(1001, 0, 1);
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Base});
    Through(Release);
    TestTrue(TEXT("A sixth unit can revive at the original position on the free movement grid"),
             G.Army.Num() == 7 && G.Tiles[Cell + 1].Count[0] == 6 &&
             G.Army.Last().Cell == Cell + 1 && G.Army.Last().AI.Revived);

    Reset(3);
    Direct(3);
    Add(1008, 0);
    Add(1008, 0);
    Add(2002, 1, 1);
    const FFixed AngelLightHit = FMath::Max(FFixed(1), FFixed(86) - G.Armor(G.Army[2]));
    Through(Release + BattleTime::Hz);
    TestTrue(TEXT("Simultaneous light refreshes rather than doubling the tick"),
             G.HolyFields.Num() == 1 && G.Army[2].HP == 220 - AngelLightHit);

    Reset(3);
    Direct(3);
    Add(1008, 0);
    Add(1001, 0, 1).HP = 20;
    Add(2002, 1, 1);
    Add(1001, 1, 1);
    Through(Release + BattleTime::Hz - 1);
    if (!TestTrue(TEXT("Light is delayed one full second after release"),
        G.HolyFields.Num() == 1 && G.Army[1].HP == 20 && G.Army[2].HP == 220 && G.Army[0].Angel.ReadyAt[3] == 1 + 16 * BattleTime::Hz))
        return false;
    G.Step();
    TestTrue(TEXT("Unenchanted holy light uses physical armor and does not hit living enemies"),
             G.Army[1].HP == 106 && G.Army[2].HP == 220 - AngelLightHit && G.Army[3].HP == G.MaxHP(G.Army[3]) &&
             G.Reports[0][A].Damage == AngelLightHit);
    G.Army[2].Cell = Cell + 3;
    G.Army[0].HP = 0;
    Through(Release + 2 * BattleTime::Hz);
    TestTrue(TEXT("Field outlives caster and samples current occupants"), G.Army.Num() == 3 &&
             G.Army[0].HP == G.MaxHP(G.Army[0]) && G.Army[1].HP == 220 - AngelLightHit + 16 &&
             G.Army[0].Healed == G.MaxHP(G.Army[0]) - 106);
    Through(Release + 8 * BattleTime::Hz - 1);
    G.Army[0].HP = 1;
    G.Step();
    TestTrue(TEXT("Eighth pulse then expiry"), G.Army[0].HP == 87 && G.HolyFields.IsEmpty());

    // Exercise the promoted spell book itself. A base angel passing the same
    // tests does not verify the exported advanced slots or their animation.
    Reset(4);
    Direct(1);
    Add(1008, 0, 0, true);
    Add(1001, 0, 1).HP = 20;
    Through(Release);
    TestFixedEqual(*this, TEXT("Seraph enhanced HP"), G.Army[0].HP, 624.f);
    TestFixedEqual(*this, TEXT("Seraph enhanced armor"), Card.AdvancedSpec.Armor(4), 3.6f, .0001f);
    TestEqual(TEXT("Seraph shield expires after five seconds"), G.Army[1].ShieldUntil, ShieldEnd);
    TestEqual(TEXT("Seraph shield gesture"), G.Army[0].SkillSlot, FAngelSpell::Shield);
    Reset(4);
    Direct(3);
    Add(1008, 0, 0, true);
    Add(1001, 0, 1).HP = 20;
    Add(2002, 1, 1);
    const FFixed UndeadHP = G.Army[2].HP;
    const float SeraphPulse = 50.f + Card.AdvancedSpec.Knowledge;
    const FFixed SeraphLightHit = FMath::Max(FFixed(1), FFixed(SeraphPulse) - G.Armor(G.Army[2]));
    Through(Release + BattleTime::Hz);
    TestTrue(TEXT("Seraph's field heals and damages with physical armor on the same pulse"),
             G.Army[1].HP == 20 + SeraphPulse && G.Army[2].HP == UndeadHP - SeraphLightHit);

    // Unenchanted light is blocked by physical-immune ghost; holy sword locks magic for the field's full life.
    {
        Reset(3);
        Direct(3);
        Add(1008, 0);
        Add(2003, 1, 1);
        const FFixed GhostHP = G.Army[1].HP;
        Through(Release + BattleTime::Hz);
        TestFixedEqual(*this, TEXT("Unenchanted holy light cannot damage physical-immune ghost"), G.Army[1].HP, GhostHP);

        Reset(4);
        Direct(3);
        auto& Seraph = Add(1008, 0, 0, true);
        Seraph.Angel.SwordUntil = Release + BattleTime::Hz + 5;
        auto& Z = Add(2002, 1, 1);
        Z.HP = 1000;
        const FFixed ZArmor = G.Armor(Z);
        auto& Ghost = Add(2003, 1, 1);
        Ghost.HP = 1000;
        const FFixed MagicHit = FMath::Max(FFixed(1), FFixed(SeraphPulse) - FFixed::Percent(80) * ZArmor);
        const FFixed GhostHit = FFixed(SeraphPulse) * 2;
        Through(Release + BattleTime::Hz);
        TestFixedEqual(*this, TEXT("Enchanted holy light subtracts 0.8x armor"), 1000.f - G.Army[1].HP, MagicHit, .001f);
        TestFixedEqual(*this, TEXT("Enchanted holy light deals 2x to ghost"), 1000.f - G.Army[2].HP, GhostHit, .001f);
        // Sword expires before pulse 2, and Seraph dies before pulse 3; field stays locked to magic.
        Through(Release + 2 * BattleTime::Hz);
        TestFalse(TEXT("Holy sword expired before second pulse"), G.Army[0].Angel.Sword(G.Tick));
        TestFixedEqual(*this, TEXT("Second pulse retains locked magic defense"), 1000.f - G.Army[1].HP, 2 * MagicHit, .001f);
        TestFixedEqual(*this, TEXT("Second pulse retains locked 2x ghost hit"), 1000.f - G.Army[2].HP, 2 * GhostHit, .001f);
        G.Army[0].HP = 0;
        Through(Release + 3 * BattleTime::Hz);
        TestFixedEqual(*this, TEXT("Third pulse after caster death stays magic"), 1000.f - G.Army[0].HP, 3 * MagicHit, .001f);
        TestFixedEqual(*this, TEXT("Third pulse against ghost after caster death stays magic"), 1000.f - G.Army[1].HP, 3 * GhostHit, .001f);
    }
    Reset(4);
    G.Programs[0].Add(1008, FAIProgram{});
    Add(1008, 0, 0, true);
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Advanced});
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Base});
    Through(Release);
    TestTrue(TEXT("Seraph automatically replaces single revive with mass revive"),
             G.Army[0].SkillSlot == FAngelSpell::Mass && G.Army.Num() == 3 && G.Fallen.IsEmpty());

    Reset(4);
    Direct(6);
    Add(1008, 0, 0, true).HP = 300;
    Add(1001, 1);
    Add(2002, 1);
    Add(1001, 1).HP = 2;
    Add(2002, 1).ShieldUntil = 100;
    Add(1001, 0);
    Through(Release);
    TestTrue(TEXT("Sword cooldown, duration and sprite from Buff 115"),
             G.Army[0].Angel.ReadyAt[6] == 1 + 30 * BattleTime::Hz && G.Army[0].Angel.SwordUntil == Release + 20 * BattleTime::Hz &&
             G.BuffIcons(G.Army[0]).Contains(&G.Buffs[115]));
    G.Programs[0].Add(1008, FAIProgram{});
    G.Army[0].Cooldown = 0;
    Through(1 + Card.Angel.CastTicks);
    const auto& Sword = Card.AdvancedSpec.Angel;
    const FFixed Power = Card.AdvancedSpec.AttackPower(4);
    const FFixed UndeadHit = Power * Sword.UndeadMul - G.Armor(G.Army[2]) * .8f;
    const FFixed LivingHit = Power - G.Armor(G.Army[1]) * .8f;
    const FFixed Total = LivingHit + UndeadHit + 2;
    TestTrue(TEXT("Same-cell magic, undead bonus, overkill, no allies or invincible victims"),
             G.Army.Num() == 5 && FixedNear(G.Army[1].HP, G.MaxHP(G.Army[1]) - LivingHit, .001f) &&
             FixedNear(G.Army[2].HP, 220 - UndeadHit, .001f) && G.Army[3].HP == 220 && G.Army[4].HP == G.MaxHP(G.Army[4]));
    TestTrue(TEXT("Lifesteal uses the configured fraction of actual total damage"),
             FixedNear(G.Army[0].HP, 300 + Total * Sword.Lifesteal, .001f) &&
             FixedNear(G.Reports[0][A].Damage, Total, .001f) &&
             G.Army[0].Angel.Sword(Release + 20 * BattleTime::Hz - 1) && !G.Army[0].Angel.Sword(Release + 20 * BattleTime::Hz));
    TestTrue(TEXT("Field art enters, loops, exits, never overruns the atlas"),
             FAngelPaint::FieldFrame(0,8000) == 0 && FAngelPaint::FieldFrame(2000,6000) == 8 &&
             FAngelPaint::FieldFrame(7600,400) == 40 && FAngelPaint::FieldFrame(7999,1) == 47 &&
             FAngelPaint::FieldFrame(8000,0) == INDEX_NONE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAngelFieldTest, "ZGame.Landscape.AngelField",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAngelFieldTest::RunTest(const FString&)
{
    TMap<FString, FArtRegion> Art;
    FArtRegion Sheet;
    Sheet.Pixel = {13, 59};
    Sheet.Size = {1024, 864};
    Sheet.Texel = {1. / 2048, 1. / 1024};
    Art.Add(TEXT("fx/angel_holy_light/ground"), Sheet);
    Art.Add(TEXT("fx/angel_holy_light/air"), Sheet).Page = 1;
    const FVector Center(140, -52, 2);
    for (double Pitch : {16.5, 42.})
    {
        const FVector Look = FRotator(-Pitch, 0, 0).Vector(), Right = FVector::RightVector;
        for (int32 I = 0; I < 48; ++I)
        {
            const int32 Age = I < 40 ? I * 50 : 8000 - (48 - I) * 50;
            FSurface Ink, Glow;
            TArray<FSurface> Pages;
            Pages.SetNum(2);
            const FAngelPaint Paint{Ink, Glow, Pages, Art, Right, Look.Cross(Right), Look, Age};
            Paint.Field(Center, Age, 8000 - Age);
            const auto& Ring = Pages[0];
            const FVector2D Origin = Sheet.Pixel + FVector2D(I % 8 * 128 + 64, I / 8 * 144 + 104);
            bool Flat = !Ring.Indices.IsEmpty();
            for (int32 K = 0; K < Ring.P.Num(); ++K)
            {
                const FVector2D Pixel = Ring.UV[K] / Sheet.Texel - Origin;
                Flat &= Ring.P[K].Equals(Center + FVector(-Pixel.Y * 52 / 28.6, Pixel.X, 0));
            }
            if (!TestTrue(TEXT("Both arcs follow the same floor projection"), Flat) ||
                !TestTrue(TEXT("The light curtain stays upright"),
                          Pages[1].P.ContainsByPredicate([&](FVector P) { return P.Z > Center.Z + 70; })))
                return false;
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZAngelShieldTest, "ZGame.Landscape.AngelShield",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZAngelShieldTest::RunTest(const FString&)
{
    TMap<FString, FArtRegion> Art;
    auto& Sheet = Art.Add(TEXT("battleunits/angel/effect/holy_shield_source"));
    Sheet.Pixel = {10, 7};
    Sheet.Size = {192, 192};
    Sheet.Texel = {1. / 2048, 1. / 1024};
    const FVector Ground(60, -25, 5);
    for (double Pitch : {16.5, 42.})
    {
        const FVector Look = FRotator(-Pitch, 0, 0).Vector(), Right = FVector::RightVector;
        const FVector Up = Look.Cross(Right), Eye = Ground - Look * 800;
        for (float Lift : {0.f, 22.f})
        {
            FSurface Ink, Glow;
            TArray<FSurface> Pages;
            Pages.SetNum(1);
            FAngelPaint{Ink, Glow, Pages, Art, Right, Up, Look, 500}.Shield(Ground, Eye, 1, Lift, 1000);
            const auto& Mesh = Pages[0];
            if (!TestEqual(TEXT("Dome and seal share their edges"), Mesh.P.Num(), 8))
                return false;
            const FVector Center = (Mesh.P[4] + Mesh.P[5]) * .5;
            TestTrue(TEXT("Seal stays on the projected ground pivot"), (Center - Ground).Cross(Look).IsNearlyZero(.001));
            TestEqual(TEXT("Crown follows hover"), (Mesh.P[0] - Center).Dot(Up), 108. * .87 + Lift, .001);
            TestEqual(TEXT("Front rim clears the floor"), Mesh.P[6].Z, Ground.Z, .001);
            TestEqual(TEXT("Seal samples its authored origin"),
                      (Mesh.UV[4].Y / Sheet.Texel.Y - Sheet.Pixel.Y - .5) / (Sheet.Size.Y - 1), 185. / 256., .0001);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSeraphSwordFXTest, "ZGame.Landscape.SeraphSwordFX",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSeraphSwordFXTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto* Card = G.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1008; });
    if (!Card)
        return false;
    const auto& Body = Card->AdvancedSpec;
    FSurface Ink, Glow;
    TArray<FSurface> Pages;
    TMap<FString, FArtRegion> Art;
    FAngelPaint Paint{Ink, Glow, Pages, Art, FVector::RightVector, FVector::UpVector, FVector::ForwardVector, 1240};
    FAngelCast State;
    State.SwordUntil = 207;
    const FVector Eye(-1200, 0, 360);
    auto Draw = [&](int32 K, int32 I, bool Flip, int32 Age)
    {
        Ink = {};
        Glow = {};
        Paint.Sword(FVector::ZeroVector, FVector::ZeroVector, Eye, 1.f, Body, {K, I, K == 2}, Flip, State, Age);
    };
    for (int32 K = 0; K < 3 + Body.SkillClips.Num(); ++K)
        for (int32 I = 0; I < Body.Ends(K).Num(); ++I)
        {
            const int32 Age = I ? Body.Ends(K)[I - 1] : 0;
            Draw(K, I, false, Age);
            if (!TestTrue(TEXT("Every registered pose has a lit blade"), !Ink.P.IsEmpty() && !Glow.P.IsEmpty()))
                return false;
            const auto Normal = Ink.P;
            Draw(K, I, true, Age);
            if (Ink.P.Num() != Normal.Num())
                return false;
            for (int32 N = 0; N < Normal.Num(); ++N)
                if (!Ink.P[N].Equals(FVector(Normal[N].X, -Normal[N].Y, Normal[N].Z), .001))
                {
                    AddError(TEXT("Blade did not mirror with the pose"));
                    return false;
                }
        }
    const int32 Hit = Body.Ends(2).IndexOfByKey(Body.ImpactMs) + 1;
    if (!TestTrue(TEXT("Hit has a raised pose"), Hit > 0 && Body.Ends(2).IsValidIndex(Hit)))
        return false;
    // Offset the terrain from the sprite. The lower horn follows the ground,
    // while the upper horn must stay directly above it throughout the push.
    const FVector Tile(0, 0, -6);
    auto GroundSpread = [&](int32 Age)
    {
        Ink = {};
        Glow = {};
        Paint.Sword(FVector::ZeroVector, Tile, Eye, 1.f, Body, {2, Hit, true}, false, State, Age);
        double Back = 0, Near = 0;
        for (const FVector& P : Glow.P)
            if (FMath::IsNearlyEqual(P.Z, Tile.Z, .001))
            {
                Back = FMath::Max(Back, P.X);
                Near = FMath::Max(Near, -P.X);
            }
        return FMath::Min(Back, Near);
    };
    TestEqual(TEXT("No floor pulse during windup"), GroundSpread(Body.ImpactMs - 1), 0.);
    double Launch = 0;
    for (int32 Since : {0, 90, 235})
    {
        const double Spread = GroundSpread(Body.ImpactMs + Since);
        TestTrue(TEXT("Only a small contact light spreads in ground depth"), Spread > 0 && Spread < 24);
        // Undo the edge's depth bias by projecting back onto its vertical plane.
        FVector Top = Tile;
        for (const FVector& P : Ink.P)
        {
            const FVector Q = Eye + (P - Eye) * (Eye.X / (Eye.X - P.X));
            if (Q.Z > Top.Z)
                Top = Q;
        }
        TestTrue(TEXT("Crescent stands upright to the height of the unit"), Top.Z > Tile.Z + 70);
        TestTrue(TEXT("Lower horn touches the tile directly below the upper horn"),
                 Glow.P.ContainsByPredicate([&](const FVector& P)
                 {
                     return P.Equals(FVector(Tile.X, Top.Y, Tile.Z), .1);
                 }));
        if (Since == 0)
            Launch = Top.Y;
        else
            TestTrue(TEXT("Lower horn slides only a short distance"), Top.Y > Launch && Top.Y <= Launch + 26.01);
    }
    TestEqual(TEXT("Wave clears before recovery"), GroundSpread(Body.ImpactMs + 280), 0.);
    Draw(2, Hit, false, Body.ImpactMs);
    const int32 Peak = Ink.Indices.Num();
    auto Blue = [](FLinearColor C) { return C.A > 0 && C.B > C.R; };
    auto Gold = [](FLinearColor C) { return C.A > .9f && C.R > .9f && C.G > .6f && C.B < .5f; };
    TestTrue(TEXT("Holy Sword colors the full arc and sparks gold"),
             Ink.Colors.ContainsByPredicate(Gold) && !Ink.Colors.ContainsByPredicate(Blue) &&
             !Glow.Colors.ContainsByPredicate(Blue));
    // Sample the moving front independently of the stationary impact ring.
    auto Front = [&](int32 Since, bool Mirrored)
    {
        const int32 Age = Body.ImpactMs + Since;
        const int32 Index = Body.Ends(2).IndexOfByPredicate([Age](int32 End) { return End > Age; });
        Draw(2, Index, Mirrored, Age);
        double Reach = 0;
        for (const FVector& P : Ink.P)
            Reach = FMath::Max(Reach, Mirrored ? -P.Y : P.Y);
        return Reach;
    };
    const double Origin = Front(0, false), Mid = Front(110, false), Late = Front(250, false);
    TestTrue(TEXT("Short sweep reaches the target and stays near it"),
             Mid > Origin + 12 && Late > Mid && Late <= Origin + 36);
    TestEqual(TEXT("Mirrored wave travels the same distance"), Front(110, true), Mid, .001);
    TestEqual(TEXT("Holding the same clock reproduces the same front"), Front(110, false), Mid, .001);
    TestTrue(TEXT("Wave clears during recovery"), Front(280, false) < Origin && Peak > Ink.Indices.Num());
    Paint.NowMs = State.SwordUntil * BattleTime::Ms - 1;
    Draw(2, Hit, true, Body.ImpactMs);
    TestTrue(TEXT("The last millisecond of the buff still has a gold arc"),
             Ink.Colors.ContainsByPredicate(Gold) && !Ink.Colors.ContainsByPredicate(Blue));
    Paint.NowMs = State.SwordUntil * BattleTime::Ms;
    TestEqual(TEXT("Ordinary blue slash has no gold ground wave"), GroundSpread(Body.ImpactMs), 0.);
    Draw(0, 0, false, 0);
    TestTrue(TEXT("No light after expiry"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
    Draw(2, Hit, false, Body.ImpactMs);
    TestTrue(TEXT("Basic swing returns to blue on expiry"),
             Ink.Colors.ContainsByPredicate(Blue) && !Ink.Colors.ContainsByPredicate(Gold));
    Draw(2, Body.Ends(2).Num() - 1, false, Body.Ends(2).Last() + 200);
    TestTrue(TEXT("Ready pose never repeats the swing"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
    State = {};
    State.Slot = FAngelSpell::Sword;
    Paint.NowMs = Body.Angel.ReleaseTicks * BattleTime::Ms - 100;
    Draw(3, 0, false, 0);
    TestTrue(TEXT("Sword cast draws its own charge"), !Glow.P.IsEmpty());
    Paint.NowMs += 100;
    Draw(3, 0, false, 0);
    TestTrue(TEXT("Interrupted cast never ignites"), Ink.P.IsEmpty() && Glow.P.IsEmpty());

    // Pull the enchanted crescent and blue swing in front of both castles and front-rank units
    // while keeping screen projection invariant and blade-in-hand glow at the body depth.
    State = {};
    State.SwordUntil = 207;
    const FVector CellCenter(0, 0, 0);
    const FVector TargetCenter(-98, 56, 0);
    const FVector SameRowCastle = CellCenter + FVector(-32, 0, 1);
    const FVector DiagCastle = TargetCenter + FVector(-32, 0, 1);
    const FVector FrontRankUnit = CellCenter + FVector(-62, 0, 2);
    const float BodyScale = .66f;
    for (double Pitch : {16.5, 42.})
    {
        const FVector Look = FRotator(-Pitch, 0, 0).Vector(), Right = FVector::RightVector;
        const FVector Up = Look.Cross(Right), ViewEye = CellCenter - Look * 1200;
        const FVector RawGround = CellCenter + FVector(0, 0, 2);
        const FVector HandAnchor = RawGround - Look * 4;
        const double WaveFrontDepth = FMath::Min((CellCenter - ViewEye).Dot(Look) - 66.,
                                                 (TargetCenter - ViewEye).Dot(Look) - 66.);
        const double WaveK = FMath::Clamp(WaveFrontDepth / FMath::Max(1., (RawGround - ViewEye).Dot(Look)), .1, 1.);
        const FVector PulledGround = ViewEye + (RawGround - ViewEye) * WaveK;

        FSurface BaseInk, BaseGlow, PulledInk, PulledGlow;
        TArray<FSurface> EmptyPages;
        // Capture blade-in-hand vertex counts by sampling before contact.
        FAngelPaint{BaseInk, BaseGlow, EmptyPages, Art, Right, Up, Look, 1240}.Sword(
            HandAnchor, RawGround, ViewEye, BodyScale, Body, {2, Hit, true}, false, State, Body.ImpactMs - 1);
        const int32 HandInk = BaseInk.P.Num(), HandGlow = BaseGlow.P.Num();

        // Since = 235 isolates the upright crescent, Front star, and Lower horn without the ground pulse ring.
        const int32 WaveAge = Body.ImpactMs + 235;
        BaseInk = {}; BaseGlow = {};
        FAngelPaint{BaseInk, BaseGlow, EmptyPages, Art, Right, Up, Look, 1240}.Sword(
            HandAnchor, RawGround, ViewEye, BodyScale, Body, {2, Hit, true}, false, State, WaveAge);
        FAngelPaint{PulledInk, PulledGlow, EmptyPages, Art, Right, Up, Look, 1240}.Sword(
            HandAnchor, PulledGround, ViewEye, BodyScale, Body, {2, Hit, true}, false, State, WaveAge, BodyScale * WaveK);

        if (!TestEqual(TEXT("Pulled ink vertex count matches"), PulledInk.P.Num(), BaseInk.P.Num()) ||
            !TestEqual(TEXT("Pulled glow vertex count matches"), PulledGlow.P.Num(), BaseGlow.P.Num()) ||
            !TestTrue(TEXT("Has both blade-in-hand and crescent vertices"), HandInk > 0 && PulledInk.P.Num() > HandInk &&
                      HandGlow > 0 && PulledGlow.P.Num() > HandGlow))
            return false;

        for (int32 I = 0; I < HandInk; ++I)
            if (!TestTrue(TEXT("Blade-in-hand ink stays anchored"), PulledInk.P[I].Equals(BaseInk.P[I], .001)))
                return false;
        for (int32 I = 0; I < HandGlow; ++I)
            if (!TestTrue(TEXT("Blade-in-hand glow stays anchored"), PulledGlow.P[I].Equals(BaseGlow.P[I], .001)))
                return false;

        const double LimitDepth = FMath::Min(FMath::Min((SameRowCastle - ViewEye).Dot(Look),
                                                        (DiagCastle - ViewEye).Dot(Look)),
                                             (FrontRankUnit - ViewEye).Dot(Look));
        auto VerifyWave = [&](const FSurface& Base, const FSurface& Pulled, int32 Start, const TCHAR* Label)
        {
            for (int32 I = Start; I < Base.P.Num(); ++I)
            {
                const FVector RayA = (Base.P[I] - ViewEye).GetSafeNormal();
                const FVector RayB = (Pulled.P[I] - ViewEye).GetSafeNormal();
                if (!TestTrue(Label, RayA.Equals(RayB, 1e-4)))
                    return false;
                if (!TestTrue(TEXT("Crescent clears castles and front-rank units"),
                              (Pulled.P[I] - ViewEye).Dot(Look) < LimitDepth))
                    return false;
            }
            return true;
        };
        if (!VerifyWave(BaseInk, PulledInk, HandInk, TEXT("Pulled crescent ink preserves screen ray")) ||
            !VerifyWave(BaseGlow, PulledGlow, HandGlow, TEXT("Pulled crescent glow preserves screen ray")))
            return false;
    }
    return true;
}

// Use the ordinary skill selection, clocks and rendering. The camera and starting lineup are staged.
void AZBattleHUD::CheckAngelFX()
{
    const bool SwordOnly = FParse::Param(FCommandLine::Get(), TEXT("ZSwordOnly"));
    const bool FieldOnly = !SwordOnly && FParse::Param(FCommandLine::Get(), TEXT("ZFieldOnly"));
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal)
        {
            TestStep = INDEX_NONE;
            UE_LOG(LogTemp, Error, TEXT("Angel preview needs a landscape battle"));
            return;
        }
        Speed = 0;
        Game.Auto = false;
        Game.Gold[1] = Game.Tick = 0;
        Game.Army.Reset();
        Table->March.Reset();
        Table->Scenic = true;
        Table->Zoom = 2.1f;
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + 6;
        const auto Mid = Table->Centers[Cell];
        Table->Pan = {Mid.Y - 54, Mid.X + 100};
        auto Find = [&](int32 Id) { return Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
        for (int32 D = -2; D <= 2; ++D)
            Game.Tiles[Cell + D].Side = 0;
        for (int32 Id : {1001, 1008, 2010})
        {
            auto& C = Game.Cards[Find(Id)];
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Stars = 4;
        }
        auto Spawn = [&](int32 Id, int32 D, bool Advanced = false)
        {
            if (!Game.GMSpawn(Id >= 2000, Cell + D, Find(Id), Advanced).IsEmpty())
                return false;
            auto& U = Game.Army.Last();
            U.Cooldown = Advanced ? 0 : 30;
            if (Id == 1001 || Advanced)
                U.HP *= .6f;
            return true;
        };
        if (FieldOnly)
        {
            // Keep both arcs visible without a unit covering the centre of the seal.
            Table->Pan = {Mid.Y, Mid.X};
            Game.HolyFields.Add({{INDEX_NONE, 0, Find(1008), Cell, EUnitForm::Base}, Cell, 1, 81});
        }
        else if (SwordOnly)
        {
            Game.Programs[0].Add(1008).Rules.Add({91, {2}, {}, {}, {}, {{1, FAngelSpell::Sword}}});
            if (!Spawn(1008, 0, true) || !Spawn(2010, 0))
            {
                UE_LOG(LogTemp, Error, TEXT("Seraph preview spawn failed"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Army[0].HP = Game.MaxHP(Game.Army[0]);
            Game.Army[0].Cooldown = 1.8f;
        }
        else
        {
            if (!Spawn(1008, -2) || !Spawn(1001, -1) || !Spawn(1008, 1, true) || !Spawn(2010, 1))
            {
                TestStep = INDEX_NONE;
                UE_LOG(LogTemp, Error, TEXT("Angel preview spawn failed"));
                return;
            }
            Game.Fallen.Add({0, Find(1001), Cell, INDEX_NONE, EUnitForm::Base});
            Game.Fallen.Add({0, Find(1001), Cell, INDEX_NONE, EUnitForm::Base});
        }
    }
    const int32 Frame = TestStep - 6;
    SamplePreview(Frame);
    if (SwordOnly)
    {
        if (Frame >= 0 && Frame < 96 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Sword-%03d.png"), Frame), true, false);
        if (Frame == 96)
        {
            if (Game.Army.Num() == 2 && Game.Army[0].Angel.Sword(Game.Tick) &&
                Game.Army[1].HP < Game.MaxHP(Game.Army[1]))
            {
                UE_LOG(LogTemp, Display, TEXT("Seraph sword preview OK"));
            }
            else
            {
                UE_LOG(LogTemp, Error, TEXT("Seraph sword cast or impact missing"));
            }
            TestStep = INDEX_NONE;
            return;
        }
        ++TestStep;
        return;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Frame % 15 == 0 || Frame == 58 || Frame == 114 || Frame == 117 || Frame == 144 || Frame == 147 || Frame == 174 || Frame == 177))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("AngelFX-%s-%03d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    if (Frame == 190)
    {
        if (Game.HolyFields.IsEmpty() || (!FieldOnly && (Game.Army.Num() < 5 || !Game.Fallen.IsEmpty() ||
            !Game.Army[2].Angel.Sword(Game.Tick))))
        {
            UE_LOG(LogTemp, Error, TEXT("Angel preview cast sequence failed"));
        }
        else
            UE_LOG(LogTemp, Display, TEXT("Angel preview OK"));
        TestStep = INDEX_NONE;
        return;
    }
    ++TestStep;
}
#endif
