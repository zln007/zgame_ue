#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "ZMonkVisual.h"

using namespace ZGame;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMonkVisualTest, "ZGame.Landscape.SupportVisual",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMonkVisualTest::RunTest(const FString&)
{
    const FWardDome Dome;
    TestTrue(TEXT("The wider dome clears the old shell"), Dome.Radius > 32 && Dome.Crown > 38);
    TestTrue(TEXT("The upper dome has a honeycomb"), Dome.Edges.Num() > 40);
    for (const auto& E : Dome.Edges)
        if (E.A.Y < 0 || E.B.Y < 0 || !Dome.Inside(E.A) || !Dome.Inside(E.B) || E.Normal.IsNearlyZero())
            return false;
    FSurface Ink, Glow;
    const FMonkPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector};
    FX.Ward(FVector::ZeroVector, 1, 0);
    FSurface Later, Halo, Repeat, RepeatHalo;
    FMonkPaint{Later, Halo, FX.X, FX.Y}.Ward(FVector::ZeroVector, 1, Dome.Period * .5f);
    FMonkPaint{Repeat, RepeatHalo, FX.X, FX.Y}.Ward(FVector::ZeroVector, 1, Dome.Period);
    TestTrue(TEXT("Only brightness changes with time"), Ink.P == Later.P && Ink.Colors != Later.Colors);
    TestTrue(TEXT("Honeycomb returns to its original colour after a complete cycle"),
             Ink.P == Repeat.P && Ink.Colors == Repeat.Colors);
    TestTrue(TEXT("The crown brightens before the shoulders"),
             Dome.Breath({-1, 0}, Dome.PhaseAt({0, Dome.Crown})) > Dome.Breath({-1, 0}, Dome.PhaseAt({30, 15})));
    for (const auto& Cell : Dome.Cells)
        TestTrue(TEXT("The lower half stays clear"), Cell.Center.Y - Dome.H > 0);
    if (Dome.Cells.IsEmpty() || Ink.Colors.Num() != Later.Colors.Num())
        return false;
    float PeakDelta = 0;
    for (int32 I = 0; I < Ink.Colors.Num(); ++I)
        PeakDelta = FMath::Max(PeakDelta, Later.Colors[I].A - Ink.Colors[I].A);
    TestTrue(TEXT("Grid contrast exceeds the subtle rim pulse"), PeakDelta > .4f);
    auto CrossHeight = [&](float T)
    {
        FSurface Body, Light;
        FMonkPaint{Body, Light, FX.X, FX.Y}.Heal(FVector::ZeroVector, T);
        return Light.P.IsEmpty() ? -1. : Light.P[0].Z;
    };
    TestTrue(TEXT("Healing rises from below the belt to the head"),
             CrossHeight(0) < 20 && CrossHeight(.5f) > 38 && CrossHeight(.9f) > 60);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMonkTest, "ZGame.Landscape.Monk",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMonkTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const auto Index = [&](int32 Id)
    {
        return G.Cards.IndexOfByPredicate([=](const FCard& Card) { return Card.Id == Id; });
    };
    const int32 M = Index(1004);
    if (!G.Cards.IsValidIndex(M))
        return false;
    auto& Card = G.Cards[M];
    int32 C = 0;
    auto Reset = [&](int32 Stars)
    {
        G.Start(G.MapFor(false), 312);
        G.Tick = 0;
        G.Gold[1] = 0;
        Card.Stars = Stars;
        Card.Advanced = false;
        C = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& Unit : G.Cards)
            Unit.Speed = Unit.AdvancedSpec.Speed = 0;
        for (auto& Tile : G.Tiles)
            Tile.Terrain = 0;
    };
    auto Add = [&](int32 Id, int32 Side, int32 D, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("Spawn"), G.GMSpawn(Side, C + D, Index(Id), Advanced).IsEmpty());
        auto& U = G.Army.Last();
        U.Cooldown = 30;
        if (D || Id == 1004) U.PreviousFeet = U.Feet = G.CenterXY(U.Cell);
        return U;
    };
    auto Through = [&](int32 End)
    {
        while (G.Tick < End && G.Winner == -2)
            G.Step();
    };
    Reset(1);
    TestTrue(TEXT("Base and advanced skills read independent compiled rules"),
             Card.Monk.Spells.Num() == 2 && Card.AdvancedSpec.Monk.Spells.Num() == 3 &&
             Card.Monk.CastTicks == BattleTime::FromTenths(12) && Card.Monk.ReleaseTicks == BattleTime::FromTenths(6));
    TestTrue(TEXT("Star-one health, no premature defense"),
             Add(1004, 0, 0).HP == 121 && Card.Armor(1) == 1 && Card.Armor(2) == 1.1f);
    G.Step();
    TestTrue(TEXT("No target consumes no cooldown"), !G.Army[0].Monk.Slot && !G.Army[0].Monk.Ready(5));

    Reset(1);
    Add(1004, 0, 0);
    Add(1001, 0, 0).HP = 140;
    Add(1001, 0, 1).HP = 50;
    Add(1001, 0, 2).HP = 1;
    Through(Card.Monk.ReleaseTicks);
    TestTrue(TEXT("Lowest ratio in range, held until release"),
             G.Army[0].Monk.Slot == 5 && G.Army[0].Monk.Ready(5) == 1 + 3 * BattleTime::Hz &&
             G.Army[0].Next == INDEX_NONE && G.Army[2].HP == 50);
    G.Step();
    TestTrue(TEXT("Exactly one 28 HP heal"), G.Army[2].HP == 78 && G.Army[1].HP == 140 && G.Army[3].HP == 1);
    TestEqual(TEXT("Monk heal records HealEffectAt"), G.Army[2].HealEffectAt, G.Tick);
    TestEqual(TEXT("Monk heal records HealAudioAt"), G.Army[2].HealAudioAt, G.Tick);
    Reset(1);
    Add(1004, 0, 0).HP -= 5;
    Through(1 + Card.Monk.ReleaseTicks);
    TestTrue(TEXT("Self heal is capped and the number is actual recovery"), G.Army[0].HP == 121 && G.Army[0].Healed == 5);

    for (int32 Stars : {2, 3})
    {
        Reset(Stars);
        Add(1004, 0, 0);
        auto& Ally = Add(1001, 0, 0);
        Ally.Poison = Ally.Burn = {100, 101};
        Ally.SpellBurns.Add({{}, 100, 101});
        Ally.Frost.ChillUntil = 20;
        Ally.Frost.Until = 20;
        Through(1 + Card.Monk.ReleaseTicks);
        TestTrue(TEXT("Only star three can cleanse a full-health ally, without healing text"),
                 Ally.Poison.Active(G.Tick) == (Stars < 3) && Ally.Burn.Active(G.Tick) == (Stars < 3) &&
                 Ally.Frost.Frozen(G.Tick) == (Stars < 3) && Ally.Frost.Chilled(G.Tick) == (Stars < 3) &&
                 Ally.SpellBurns.IsEmpty() == (Stars >= 3) && Ally.Healed == 0 && Ally.HP == G.MaxHP(Ally));
    }
    for (int32 Scenario : {0, 1, 2})
    {
        Reset(3);
        Add(1004, 0, 0);
        const int32 Ally = Add(1001, 0, 1).Serial;
        G.Army[1].HP = 54;
        Through(Card.Monk.ReleaseTicks);
        if (Scenario == 0)
            G.Army[0].Frost.Until = Card.Monk.ReleaseTicks + 2;
        else if (Scenario == 1)
            G.Army[0].HP = 0;
        else
            G.Army[1].Cell = C + 3;
        G.Step();
        TestTrue(TEXT("Freeze, caster death and range loss cancel release"), G.Soldier(Ally) && G.Soldier(Ally)->HP == 54);
    }

    Reset(4);
    Add(1004, 0, 0);
    Add(1001, 0, 1).HP = 80;
    Through(1 + Card.Monk.ReleaseTicks);
    TestTrue(TEXT("Heal takes priority over ward"), G.Army[1].HP == 108 && !G.Army[1].Ward.Active(G.Tick));
    Through(1 + Card.Monk.CastTicks + Card.Monk.ReleaseTicks);
    TestTrue(TEXT("Independent cooldowns and the shared staff gesture"),
             G.Army[0].Monk.Ready(4) == 1 + Card.Monk.CastTicks + 10 * BattleTime::Hz && G.Army[0].Monk.Ready(5) == 1 + 3 * BattleTime::Hz &&
             Card.ActionTrack(G.Army[0], false, G.Army[0].MotionMs(G.Tick), 10000) >= 3);
    const auto& Ward = G.Army[1].Ward;
    TestTrue(TEXT("Ward prefers another ally and expires at ten seconds"),
             Ward.Amount == 128 && Ward.Maximum == 128 && Ward.Active(G.Tick + 10 * BattleTime::Hz - 1) && !Ward.Active(G.Tick + 10 * BattleTime::Hz));
    TestTrue(TEXT("Monk ward records WardEffectAt"), G.Army[1].WardEffectAt.IsSet() && *G.Army[1].WardEffectAt == G.Tick);
    const FFixed BoneHit = G.Cards[Index(2001)].Attack * 1.1f;
    for (FFixed Absorb : {FFixed(5), BoneHit + 9})
    {
        Reset(2);
        Add(1004, 0, 0).Ward = {Absorb, Absorb, 100};
        Add(2001, 1, 0).Cooldown = 0;
        G.Cards[Index(2001)].Crit = 0;
        G.Step();
        const FFixed Lost = FMath::Max(0.f, BoneHit - Absorb - Card.Armor(2));
        TestTrue(TEXT("The skeleton spends ward before defense and reports only HP loss"),
                 FixedNear(G.Army[0].HP, Card.MaxHP(2) - Lost, .001f) &&
                 FixedNear(G.Army[0].Ward.Amount, FMath::Max(0.f, Absorb - BoneHit), .001f) &&
                 FixedNear(G.Reports[0][M].Taken, Lost, .001f));
    }
    Reset(1);
    auto& Protected = Add(1001, 0, 0);
    Protected.Ward = {50, 50, 100};
    Protected.Burn = {1, 10};
    G.Step();
    TestTrue(TEXT("Terrain damage spends ward too"), Protected.HP == G.MaxHP(Protected) && Protected.Ward.Amount == 30);

    Reset(4);
    Add(1004, 0, 0, true).Monk.Ready(4) = 100;
    Add(2001, 1, 1).Ward = {1000, 1000, 100};
    Add(2002, 1, 1);
    Add(2005, 1, 1).SwarmReady = 100; // Isolate the two smite impacts.
    Add(1001, 1, 1);
    Add(2001, 0, 1);
    Add(2001, 1, 2);
    Through(Card.Monk.ReleaseTicks);
    TestTrue(TEXT("Only the advanced form targets the nearest undead cell"),
             G.Army[0].Monk.Slot == 6 && G.Army[0].Monk.Ready(6) == 1 + 8 * BattleTime::Hz && G.Army.Num() == 7);
    const FFixed SmiteHP = G.Army[1].HP + G.Army[2].HP + G.Army[6].HP;
    G.Step();
    TestTrue(TEXT("Smite reaches adjacent undead, excluding elite, human and friendly targets"),
             !G.Soldier(1) && !G.Soldier(2) && G.Army.Num() == 4 && G.Kills[0] == 3 &&
             G.Reports[0][M].Damage == SmiteHP && G.Impacts.Num() == 3 && G.Impacts[0].Smite &&
             G.Impacts[0].Projectile == EAttackProjectile::None && G.Deaths.Num() == 3 && G.Deaths[0].ContactMs == G.Tick * BattleTime::Ms);
    Reset(4);
    Add(1004, 0, 0, true).Monk.Ready(4) = 100;
    Add(2001, 1, 2);
    Through(Card.Monk.ReleaseTicks);
    G.Army[1].Cell = C + 4;
    G.Step();
    TestTrue(TEXT("Empty target cell produces no impact"), G.Army.Num() == 2 && G.Impacts.IsEmpty());

    Reset(4);
    Card.Advanced = true;
    TestTrue(TEXT("Breakthrough is local to the player and explicit forms win"),
             Card.BattleForm(0, EUnitForm::Standard) == EUnitForm::Advanced &&
             Card.BattleForm(1, EUnitForm::Standard) == EUnitForm::Base &&
             Card.BattleForm(0, EUnitForm::Base) == EUnitForm::Base);
    if (!G.GMBuild(0, C, ESite::Camp, M).IsEmpty())
        return false;
    G.Gold[0] = Card.CampUpgradePrice;
    if (!G.Upgrade(0, C).IsEmpty())
        return false;
    G.Tiles[C].Timer = Card.AdvancedSpec.Spawn;
    G.Step();
    TestTrue(TEXT("An upgraded player camp produces a priest"),
             G.Army.Num() == 1 && G.Army[0].Form == EUnitForm::Advanced && G.Army[0].HP == 121);

    // Priest (advanced 1004) heal & ward record presentation timestamps
    Reset(4);
    Add(1004, 0, 0, true);
    Add(1001, 0, 1).HP = 80;
    const auto* PriestHeal = Card.AdvancedSpec.Monk.Spells.FindByPredicate(
        [](const FMonkSpell& S) { return S.Slot == FMonkSpell::Heal; });
    if (!TestNotNull(TEXT("Priest has heal spell"), PriestHeal)) return false;
    Through(1 + Card.AdvancedSpec.Monk.ReleaseTicks);
    TestTrue(TEXT("Priest heal records HealEffectAt"),
             G.Army[1].HP == 80 + PriestHeal->Amount && G.Army[1].HealEffectAt == G.Tick &&
             G.Army[1].HealAudioAt == G.Tick);
    Through(1 + Card.AdvancedSpec.Monk.CastTicks + Card.AdvancedSpec.Monk.ReleaseTicks);
    TestTrue(TEXT("Priest ward records WardEffectAt"),
             G.Army[1].Ward.Active(G.Tick) && G.Army[1].WardEffectAt.IsSet() && *G.Army[1].WardEffectAt == G.Tick);

    // Lifesteal heals keep visual cue (where authored) without playing heal audio
    Reset(4);
    auto& Vamp = Add(2005, 0, 0);
    Vamp.HP = 50;
    Vamp.Cooldown = 0;
    Add(1001, 1, 0);
    G.Step();
    TestTrue(TEXT("Vampire lifesteal sets neither HealEffectAt nor HealAudioAt"),
             Vamp.HP > 50 && Vamp.HealEffectAt == INDEX_NONE && Vamp.HealAudioAt == INDEX_NONE);

    Reset(4);
    auto& Seraph = Add(1008, 0, 0, true);
    Seraph.HP = 50;
    Seraph.Angel.SwordUntil = 100;
    for (int32& ReadyAt : Seraph.Angel.ReadyAt) ReadyAt = 100;
    Seraph.Cooldown = 0;
    Add(1001, 1, 0);
    G.Step();
    TestTrue(TEXT("Seraph holy sword lifesteal keeps HealEffectAt without HealAudioAt"),
             Seraph.HP > 50 && Seraph.HealEffectAt == G.Tick && Seraph.HealAudioAt == INDEX_NONE);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZWardMatchTest, "ZGame.Landscape.WardMatch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZWardMatchTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 M = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1004; });
    if (!G.Deck[0].Contains(M))
        return false;
    // Let normal construction, spawning, targeting and casting run without GM or preview events.
    for (const bool Advanced : {false, true})
    {
        G.Cards[M].Stars = 4;
        G.Cards[M].Advanced = Advanced;
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        const auto& Rules = G.Cards[M].Spec(Form).Monk;
        const auto* Spell = Rules.Spells.FindByPredicate([](const FMonkSpell& S) { return S.Slot == FMonkSpell::Ward; });
        if (!Spell)
            return false;
        bool Protected = false;
        for (const int32 Seed : {312, 456, 123})
        {
            G.Start(G.MapFor(false), Seed);
            G.Auto = true;
            bool Upgraded = false;
            while (G.Tick < 90 * BattleTime::Hz && G.Winner == -2)
            {
                G.Step();
                if (Advanced && !Upgraded)
                {
                    const int32 Home = G.Tiles.IndexOfByPredicate([M](const FTile& T)
                        { return T.Side == 0 && T.Site == ESite::Camp && T.Card == M; });
                    if (Home != INDEX_NONE)
                    {
                        // Save the regular income for the first monk camp, then resume construction.
                        G.Auto = false;
                        if (G.Gold[0] >= G.Cards[M].CampUpgradePrice)
                        {
                            if (!TestTrue(TEXT("Pay to upgrade the monk camp"), G.Upgrade(0, Home).IsEmpty()))
                                return false;
                            Upgraded = G.Auto = true;
                        }
                    }
                    continue;
                }
                // Earlier recruits can still cast and their wards outlive the casting animation.
                const auto* Caster = G.Army.FindByPredicate([&](const FSoldier& U)
                {
                    return U.Side == 0 && U.Card == M && U.Form == Form && U.Monk.Slot == FMonkSpell::Ward &&
                           U.Monk.Start + Rules.ReleaseTicks == G.Tick;
                });
                if (!Caster)
                    continue;
                const auto* Target = G.Army.FindByPredicate([&](const FSoldier& U)
                {
                    return U.Side == 0 && Caster->Monk.Targets.Contains(U.Serial) && U.Ward.Until == G.Tick + Spell->Duration;
                });
                if (!Target)
                    continue;
                if (!TestTrue(TEXT("Ward caster has a camp"), G.Tiles.IsValidIndex(Caster->Home)))
                    return false;
                const auto& Camp = G.Tiles[Caster->Home];
                TestTrue(TEXT("The caster belongs to an ordinary camp of the expected form"),
                         !G.GMUsed && Camp.Site == ESite::Camp && Camp.Card == M &&
                         Camp.CampForm() == Form);
                const auto& Ward = Target->Ward;
                // A shield can already have absorbed damage during its release tick.
                TestTrue(TEXT("The live effect and the bar share the same lifetime and remaining amount"),
                         Ward.Active(G.Tick) && Ward.Maximum == Spell->Amount &&
                         Ward.Fraction(G.Tick) == Ward.Amount / Ward.Maximum && Ward.Fraction(Ward.Until) == 0);
                UE_LOG(LogTemp, Display, TEXT("Ward match: advanced %d, seed %d, tick %d, camp %d, target cell %d, ward %g"),
                       Advanced, Seed, G.Tick, Caster->Home, Target->Cell, double(Ward.Amount));
                Protected = true;
                break;
            }
            if (Protected)
                break;
        }
        TestTrue(TEXT("Four-star camp soldiers automatically cast ward in battle"), Protected);
    }
    return true;
}

// Inspect the real cast sequence and target effects without writing the player's profile.
void AZBattleHUD::CheckMonkFX()
{
    const bool Drain = FParse::Param(FCommandLine::Get(), TEXT("ZWardDrain"));
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal)
        {
            TestStep = INDEX_NONE;
            UE_LOG(LogTemp, Error, TEXT("Monk preview requires landscape auto battle"));
            return;
        }
        Speed = 0;
        Game.Auto = false;
        Game.Gold[1] = Game.Tick = 0;
        Game.Army.Reset();
        Table->March.Reset();
        Table->Zoom = 1.7f;
        const int32 Cell = (Game.Rows / 2 + 1) * Game.Cols + Game.Cols / 2 - 1;
        const auto Mid = Table->Centers[Cell + 1];
        Table->Pan = {Mid.Y, Mid.X + 100};
        for (int32 Id : {1004, 1001, 2001, 2002})
        {
            const int32 Index = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            const int32 At = Cell + (Id == 1004 ? 0 : Id == 1001 ? 1 : 2);
            Game.Tiles[At].Terrain = 0;
            if (!Game.GMSpawn(Id >= 2000, At, Index, Id == 1004).IsEmpty())
            {
                TestStep = INDEX_NONE;
                UE_LOG(LogTemp, Error, TEXT("Monk preview spawn failed"));
                return;
            }
            Game.Army.Last().Cooldown = 30;
            if (Id != 1004)
                Game.Cards[Index].Speed = 0;
            else if (Drain)
                Game.Cards[Index].AdvancedSpec.Speed = 0; // Keep the priest out of the ward close-up after smite.
        }
        // Anchor the patient exactly one cell from the healer for the foot-radius preview.
        for (int32 I : {0, 1})
            Game.Army[I].Feet = Game.Army[I].PreviousFeet = Game.CenterXY(Game.Army[I].Cell);
        Game.Army[1].HP -= 28;
        Game.Army[1].Poison = {BattleTime::Hz, 3 * BattleTime::Hz};
        Game.Army[1].RevealHealth(0);
    }
    const int32 Frame = TestStep - 6;
    SamplePreview(Frame);
    if (Frame == 120)
    {
        const auto* Ward = Game.Army.IsEmpty() ? nullptr :
            Game.Cards[Game.Army[0].Card].Spec(Game.Army[0].Form).Monk.Spells.FindByPredicate(
                [](const FMonkSpell& Spell) { return Spell.Slot == FMonkSpell::Ward; });
        if (!Ward || Game.Army.Num() != 2 || Game.Kills[0] != 2 || Game.Army[1].HP != Game.MaxHP(Game.Army[1]) ||
            Game.Army[1].Healed != 28 || Game.Army[1].Ward.Amount != Ward->Amount)
        {
            UE_LOG(LogTemp, Error, TEXT("Monk cast sequence failed (units=%d kills=%d healed=%g ward=%g)"),
                Game.Army.Num(), Game.Kills[0], Game.Army.Num() > 1 ? double(Game.Army[1].Healed) : 0.,
                Game.Army.Num() > 1 ? double(Game.Army[1].Ward.Amount) : 0.);
            TestStep = INDEX_NONE;
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("Monk preview OK: heal 28, ward %g, smite 2"), double(Ward->Amount));
        if (!Drain)
        {
            TestStep = INDEX_NONE;
            return;
        }
    }
    // Optional HUD review: use the real absorption path after the ordinary HP timer has expired.
    if (Drain && Frame >= 120)
    {
        auto& Ally = Game.Army[1];
        const FFixed MaxWard = Ally.Ward.Maximum;
        if (Frame == 129 || Frame == 159 || Frame == 189)
            Ally.Ward.Absorb(Frame == 129 ? MaxWard / 2 : MaxWard / 4, Game.Tick);
        const FFixed Expected = Frame < 129 ? MaxWard : Frame < 159 ? MaxWard / 2 : Frame < 189 ? MaxWard / 4 : FFixed(0);
        if (Ally.HP != Game.MaxHP(Ally) || Ally.ShowHealth(Game.Tick) || Ally.Ward.Amount != Expected)
        {
            UE_LOG(LogTemp, Error, TEXT("Ward drain failed at frame %d"), Frame);
            TestStep = INDEX_NONE;
            return;
        }
        if (Frame == 210)
        {
            UE_LOG(LogTemp, Display, TEXT("Ward drain OK at full health"));
            TestStep = INDEX_NONE;
            return;
        }
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("MonkSkills-%s-%03d.png"),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    ++TestStep;
}
#endif
