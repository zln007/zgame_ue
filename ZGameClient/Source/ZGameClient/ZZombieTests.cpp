#include "ZInfectionVisual.h"
#include "ZZombieTurn.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

// The near soldier stands in a real 1039 aura. The second is one cell beyond it.
void AZBattleHUD::CheckInfectionFX()
{
    const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
    const bool Turn = FParse::Param(FCommandLine::Get(), TEXT("ZInfectionTurn"));
    const bool Bite = !Turn && FParse::Param(FCommandLine::Get(), TEXT("ZInfectionBite"));
    const bool Compare = !Turn && !Bite && FParse::Param(FCommandLine::Get(), TEXT("ZInfectionCompare"));
    if (!TestStep)
    {
        Speed = 0;
        Game.Auto = false;
        Game.RedAuto = false;
        if (Turn) Game.Loadouts[0] = {{8, 9, 10, 11}};
        Game.Gold[1] = Game.Tick = 0;
        Game.Army.Reset();
        for (int32 Castle : Game.Castle)
            Game.Tiles[Castle].Cooldown = 30;
        for (int32 D = -1; D <= (Turn ? 0 : 1); ++D)
        {
            const int32 Id = D < 0 ? 2002 : 1001;
            const int32 Card = Game.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
            const int32 Cell = Center + (Bite && D < 0 ? 0 : D);
            if (!Game.Horizontal || Card < 0 || !Game.GMSpawn(D >= 0, Cell, Card, D < 0 && !Bite).IsEmpty() ||
                Game.Army.Last().Cell != Cell)
            {
                UE_LOG(LogTemp, Error, TEXT("Infection preview requires an open area on map 101"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[Card].Speed = Game.Cards[Card].AdvancedSpec.Speed = 0;
            Game.Cards[Card].Stars = 4;
            Game.Army.Last().Cooldown = Bite && D < 0 ? 0 : 30;
        }
        if (Turn)
            Game.Army.Last().HP = 22; // Die on the second real infection pulse, at frame 60.
        Table->March.Reset();
        Table->Zoom = FParse::Param(FCommandLine::Get(), TEXT("ZInfectionWide")) ? 1.f :
                      Turn ? (Mobile ? 2.5f : 3.4f) : Mobile ? 2.1f : 2.5f;
        Table->Scenic = FParse::Param(FCommandLine::Get(), TEXT("ZScenic"));
        const FVector Mid = Table->Centers[Center];
        Table->Pan = Turn ? FVector2D(Mid.Y - 55, Mid.X + 55) : FVector2D(Mid.Y, Mid.X + 70);
    }
    const int32 N = TestStep++ - 6;
    if (Compare && N == 0)
        Game.Army[2].Poison = {1 + BattleTime::Hz, 5 * BattleTime::Hz};
    if (!Turn && !Bite && !Compare && N == 45)
    {
        Game.Army[0].HP = 0; // Stop refreshing. The infection must keep ticking on its own.
        Game.Deaths.Add({(Game.Tick + 1) * BattleTime::Ms, Game.Army[0]});
    }
    SamplePreview(N);
    if (Bite && N == 0)
    {
        Game.Army[0].Cooldown = 30;
        SelectedSoldier = Game.Army[1].Serial;
    }
    if (Bite && N == 45)
    {
        // Exercise a crowded status panel without interrupting the infection clock.
        Game.Army[1].Poison = {10 * BattleTime::Hz, 3 * BattleTime::Hz};
        Game.Army[1].Frost.ChillUntil = 3 * BattleTime::Hz;
        Game.Army[1].Ward = {40, 40, 3 * BattleTime::Hz};
    }
    if (N == 30 && (!Game.Army[1].Infection.Active(Game.Tick) || (!Turn && Game.Army[2].Infection.Active(Game.Tick))))
        UE_LOG(LogTemp, Error, TEXT("Plague aura range mismatch"));
    if (Turn && N == 60 && (Game.Army.Num() != 2 || Game.Army.Last().ConvertedAt != Game.Tick ||
        Game.Army.Last().Side != 0 || Game.Deaths.Num() != 1 || !Game.Fallen.IsEmpty()))
        UE_LOG(LogTemp, Error, TEXT("Expected one conversion on the second damage pulse"));
    if (N >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (N == 0 || N == 17 || N == 32 || N == 42 || N == 77 || N == 124 || N == 138 ||
         (Turn && N >= 60 && N <= 90 && N % 3 == 0) ||
         FParse::Param(FCommandLine::Get(), TEXT("ZInfectionSequence"))))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Infection%s-%s-%03d.png"),
            Turn ? TEXT("Turn") : Bite ? TEXT("Bite") : Compare ? TEXT("Compare") : TEXT(""),
            Mobile ? TEXT("Mobile") : TEXT("Desktop"), N), true, false);
    if (N == 140)
    {
        if (Turn ? (Game.Army.Num() != 2 || Game.Army.Last().Form != EUnitForm::Base || !Game.Deaths.IsEmpty())
                 : Compare ? (Game.Army.Num() != 3 || !Game.Army[1].Infection.Active(Game.Tick) ||
                       Game.Army[1].Poison.Active(Game.Tick) || Game.Army[2].Infection.Active(Game.Tick) ||
                       !Game.Army[2].Poison.Active(Game.Tick))
                 : Bite ? (Game.Army.Num() != 3 || Game.Army[1].Infection.Active(Game.Tick) || !Game.Army[1].Diseased(Game.Tick))
                 : (Game.Army.Num() != 2 || Game.Army[0].Infection.Active(Game.Tick) ||
                    !FixedNear(Game.Army[0].HP, Game.MaxHP(Game.Army[0]) - 4 *
                        Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 2002; })->Zombie.Damage(Game.MaxHP(Game.Army[0])), .001f) ||
                    Game.Army[1].HP != Game.MaxHP(Game.Army[1])))
            UE_LOG(LogTemp, Error, TEXT("Infection preview expiry or damage mismatch"));
        UE_LOG(LogTemp, Display, TEXT("Infection preview complete, compact %d"), Mobile);
        TestStep = INDEX_NONE;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZZombieTest, "ZGame.Landscape.ZombieSkills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZZombieTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Z = Find(2002), Man = Find(1001), Monk = Find(1004);
    if (Z < 0 || Man < 0 || Monk < 0)
        return false;
    for (auto& Side : G.Programs)
        Side.Add(1001); // Isolate on-hit status icons and immediate retaliation.
    int32 Cell;
    auto Reset = [&](int32 Stars, int32 PartySide = INDEX_NONE, bool Hand = true)
    {
        G.Loadouts[0] = G.Loadouts[1] = {};
        if (PartySide >= 0) G.Loadouts[PartySide] = {{8, 9, 10, 11}};
        G.Start(G.MapFor(false), 312, Hand);
        if (PartySide >= 0) G.Hands[PartySide] = {}; // No zombie card grants a zero-star conversion.
        G.RedAuto = false;
        G.Tick = G.Gold[1] = 0;
        Cell = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles)
            T.Terrain = 0;
        for (auto& C : G.Cards)
        {
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Crit = C.AdvancedSpec.Crit = 0;
        }
        G.Cards[Z].Stars = Stars;
        G.Cards[Z].Advanced = false;
    };
    auto Add = [&](int32 Card, int32 Side, int32 Offset = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("GM placement"), G.GMSpawn(Side, Cell + Offset, Card, Advanced).IsEmpty());
        auto& Unit = G.Army.Last();
        // Place the opposing pair in melee contact instead of relying on random spawn offsets.
        if (Offset == 0 && G.Army.Num() == 1) Unit.PreviousFeet = Unit.Feet = G.CenterXY(Unit.Cell);
        if (Offset == 0 && G.Army[0].Side != Side)
            Unit.PreviousFeet = Unit.Feet = G.Army[0].Feet + FIntPoint(G.BodyRadius(Unit) + G.BodyRadius(G.Army[0]), 0);
        Unit.Cooldown = 30;
        return G.Army.Last();
    };
    auto Through = [&](int32 Stop) { while (G.Tick < Stop && G.Winner == -2) G.Step(); };
    constexpr int32 Second = BattleTime::Hz;
    const auto& Rules = G.Cards[Z].Zombie;
    for (int32 Stars = 1; Stars <= 4; ++Stars)
    {
        Reset(Stars);
        Add(Z, 0).Cooldown = 0;
        Add(Man, 1).Cooldown = 0;
        const FFixed Life = G.MaxHP(G.Army[0]);
        const FFixed VictimLife = G.MaxHP(G.Army[1]);
        const FFixed AfterBite = VictimLife - FMath::Max(FFixed(1), G.EffectiveAttack(G.Army[0]) - G.Armor(G.Army[1]));
        const FFixed Pulse = Rules.Damage(VictimLife);
        const bool Disease = Stars >= Rules.DiseaseSlot;
        const FFixed Attack = G.EffectiveAttack(G.Army[1]) * (Disease ? Rules.AttackMul : 1);
        TestFixedEqual(*this, TEXT("1001 applies once"), G.Army[0].HP, Life, .001f);
        G.Step();
        const auto& Target = G.Army[1];
        TestFixedEqual(*this, TEXT("1004 and 1061 affect retaliation"), G.Army[0].HP, Life - FMath::Max(FFixed(1), Attack - G.Armor(G.Army[0])), .001f);
        TestTrue(TEXT("1021 at every star and 1061 from three stars"),
            Target.HP == AfterBite && Target.Infection.Until == 1 + Rules.InfectTicks && Target.Diseased(1) == Disease &&
            G.BuffIcons(Target).Contains(&G.Buffs[105]) && G.BuffIcons(Target).Contains(&G.Buffs[107]) == Disease);
        G.Army[0].HP = 190;
        G.Army[0].Cooldown = G.Army[1].Cooldown = 30;
        Through(Second);
        const FFixed Regen = Rules.Regeneration(Stars, Life);
        TestFixedEqual(*this, TEXT("1062 first full second"), G.Army[0].HP, FMath::Min(Life, 190.f + Regen), .001f);
        TestFixedEqual(*this, TEXT("No early pulse"), Target.HP, AfterBite);
        Through(1 + Second);
        TestFixedEqual(*this, TEXT("105 ignores armor"), Target.HP, AfterBite - Pulse, .001f);
        Through(1 + Rules.InfectTicks);
        TestFixedEqual(*this, TEXT("All ticks and no self-refresh"), Target.HP, AfterBite - Pulse * (Rules.InfectTicks / Second), .001f);
        TestTrue(TEXT("Separate expiration and healing cap"), !Target.Infection.Active(G.Tick) &&
            FixedNear(G.Army[0].HP, FMath::Min(Life, 190.f + Regen * (G.Tick / Second)), .001f) &&
            Target.Diseased(Rules.DiseaseTicks) == Disease && !Target.Diseased(1 + Rules.DiseaseTicks));
    }
    Reset(4);
    Add(Z, 0).Cooldown = 0;
    const FFixed Ward = G.Cards[Z].Attack + 6.f;
    Add(Man, 1).Ward = {Ward, Ward, 100};
    G.Step();
    TestTrue(TEXT("Full ward prevents both on-hit effects"), G.BuffIcons(G.Army[1]).IsEmpty() && G.Army[1].Ward.Amount == 6);
    Through(BattleTime::DecisionPeriod);
    G.Army[0].Cooldown = 0;
    G.Step();
    const int32 FirstPulse = G.Tick + Second;
    TestTrue(TEXT("Ward overflow triggers both"), G.Army[1].Infection.Active(G.Tick) && G.Army[1].Diseased(G.Tick));
    Through(BattleTime::FromTenths(6));
    G.Army[0].Cooldown = 0;
    G.Step();
    G.Army[0].Cooldown = 30;
    TestTrue(TEXT("Refresh keeps the original cadence"), G.Army[1].Infection.NextHit == FirstPulse &&
        G.Army[1].Infection.Until == G.Tick + Rules.InfectTicks && G.Army[1].DiseaseUntil == G.Tick + Rules.DiseaseTicks);
    G.Army[1].ShieldUntil = FirstPulse + 1;
    const FFixed Before = G.Army[1].HP;
    Through(FirstPulse);
    TestFixedEqual(*this, TEXT("Invincibility absorbs pulse"), G.Army[1].HP, Before);
    Through(FirstPulse + Second);
    TestFixedEqual(*this, TEXT("One pulse after shield"), G.Army[1].HP, Before - Rules.Damage(G.MaxHP(G.Army[1])), .001f);

    Reset(4);
    const auto& King = G.Cards[Z].AdvancedSpec;
    const FFixed KingLife = King.HP * 1.1f; // 1001 adds 10% to this form's own base HP.
    Add(Z, 0, 0, true).HP = King.HP;
    Add(Z, 0, 0, true);
    Add(Man, 1);
    Add(Man, 1, 1);
    Add(Man, 1, 2);
    Add(Man, 0, 1);
    Through(1 + Second);
    TestTrue(TEXT("1039 affects only enemies in the one-cell circular area"),
        G.Army[2].Infection.Active(G.Tick) && G.Army[3].Infection.Active(G.Tick) && !G.Army[3].Diseased(G.Tick) &&
        !G.Army[4].Infection.Active(G.Tick) && !G.Army[5].Infection.Active(G.Tick));
    const FFixed MaxHP = G.MaxHP(G.Army[3]);
    TestFixedEqual(*this, TEXT("Overlapping kings share one pulse"), G.Army[3].HP, MaxHP - Rules.Damage(MaxHP), .001f);
    TestFixedEqual(*this, TEXT("King regenerates from enhanced max HP"), G.Army[0].HP,
              FMath::Min(KingLife, King.HP + King.Zombie.Regeneration(4, KingLife)), .001f);
    G.Army[3].Cell = Cell + 2;
    G.ResetFoot(G.Army[3]);
    G.IndexArmy();
    Through(Second + G.Cards[Z].AdvancedSpec.Zombie.AuraTicks);
    TestTrue(TEXT("Configured aura tail"), G.Army[3].Infection.Active(G.Tick) && G.Army[3].Infection.AuraAt == 1 + Second);
    G.Step();
    TestTrue(TEXT("Independent aura expiration"), !G.Army[3].Infection.Active(G.Tick) && G.Army[2].Infection.Active(G.Tick));

    Reset(4, 1);
    G.Cards[Monk].Stars = 3;
    Add(Z, 1).Cooldown = 0;
    Add(Man, 0);
    Add(Monk, 0, 1);
    Through(1 + G.Cards[Monk].Monk.ReleaseTicks);
    TestTrue(TEXT("Holy heal cleanses only infection"), !G.Army[1].Infection.Active(G.Tick) &&
        G.Army[1].Diseased(G.Tick) && G.Army[1].HP == G.MaxHP(G.Army[1]) && G.BuffIcons(G.Army[1]).Num() == 1);
    G.Army[1].HP = 1;
    G.Army[1].Burn = {G.Tick + 1, G.Tick + 3};
    G.Step();
    TestTrue(TEXT("Disease after cleansing cannot trigger a conversion or consume remains"),
        G.Deaths.Num() == 1 && G.Deaths[0].ConvertedSerial == INDEX_NONE && G.Fallen.Num() == 1);

    for (int32 Side : {int32(INDEX_NONE), 1, 0})
    {
        // No card, victim's card, or a saved loadout in a building battle.
        Reset(4, Side, Side != 0);
        Add(Z, 0).Cooldown = 0;
        Add(Man, 1);
        // Leave one HP for the infection pulse. A lethal bite tests a different conversion path.
        G.Army[1].HP = FMath::Max(FFixed(1), G.EffectiveAttack(G.Army[0]) - G.Armor(G.Army[1])) + 1.f;
        G.Step();
        G.Army[0].Cooldown = 30;
        if (!TestTrue(TEXT("Only the infection pulse should be lethal"),
            G.Army.Num() == 2 && FixedNear(G.Army[1].HP, 1.f, .001f) && G.Army[1].Infection.Active(G.Tick)))
            return false;
        Through(1 + Second);
        TestTrue(TEXT("Only the infecting side's full set can convert"),
            G.Army.Num() == 1 && G.Kills[0] == 1 && G.Fallen.Num() == 1 &&
            G.Deaths.Num() == 1 && G.Deaths[0].ConvertedSerial == INDEX_NONE);
    }
    Reset(4, 0);
    Add(Z, 0).Cooldown = 0;
    Add(Man, 1);
    G.Step();
    G.Army[0].Cooldown = 30;
    Through(1 + 3 * Second);
    G.Army[1].HP = 1;
    G.Army[1].Burn = {G.Tick + 1, G.Tick + 3};
    G.Step();
    TestTrue(TEXT("Expired infection leaves an ordinary corpse"), G.Fallen.Num() == 1 && G.Army.Num() == 1);

    Reset(4, 1);
    Add(Z, 1, 0, true);
    Add(Man, 0, 1).HP = 32;
    G.Step();
    G.Army[0].HP = 0;
    Through(1 + 3 * Second);
    TestTrue(TEXT("Final tick after source death converts once and removes the corpse"),
        G.Army.Num() == 1 && G.Army[0].Card == Z && G.Army[0].Side == 1 && G.Army[0].Cell == Cell + 1 &&
        G.Army[0].Form == EUnitForm::Base && G.Army[0].Home == INDEX_NONE && G.Army[0].HandStars == 0 && G.Army[0].HP == G.MaxHP(G.Army[0]) &&
        !G.Army[0].Infection.Active(G.Tick) && G.Fallen.IsEmpty() && G.Kills[1] == 1 &&
        FixedNear(G.Reports[1][Z].Damage, 32.f));

    Reset(4, 0);
    for (int32 N = 0; N < 5; ++N)
        Add(Z, 0).Cooldown = 0;
    Add(Man, 1).HP = 1;
    G.Step();
    TestTrue(TEXT("Lethal bite converts in place even in a full tile"), G.Army.Num() == 6 &&
        G.Tiles[Cell].Count[0] == 6 && G.Army.Last().Card == Z && G.Army.Last().Home == INDEX_NONE &&
        G.Army.Last().Serial != 5 && G.Fallen.IsEmpty());
    TestTrue(TEXT("A killing bite waits for the visible impact to start conversion"),
        G.Deaths.Num() == 1 && G.Deaths[0].ConvertedSerial == G.Army.Last().Serial &&
        G.Deaths[0].ContactMs == G.Impacts[0].ContactMs());
    TestTrue(TEXT("RTS placement can also share this cell"), Add(Man, 0).Cell == Cell);

    Reset(4, 0);
    Add(Z, 0, 0, true);
    Add(Man, 1, 1).HP = 1;
    G.Step();
    G.Tiles[Cell + 1].Terrain = 102;
    Through(1 + Second);
    TestTrue(TEXT("A flooded death tile redirects the new ground unit to a legal neighbor"),
        G.Army.Num() == 2 && G.Army.Last().Card == Z && G.Distance(Cell + 1, G.Army.Last().Cell) == 1 &&
        G.Tiles[G.Army.Last().Cell].Terrain != 102 && G.Fallen.IsEmpty());

    Reset(4, 0);
    Add(Z, 0, 0, true);
    Add(Man, 1, 1).HP = 1;
    G.Step();
    G.Army[1].Burn = {2, 5};
    G.Step();
    TestTrue(TEXT("A terrain kill converts without awarding a kill"), G.Army.Num() == 2 &&
        G.Army.Last().Card == Z && G.Army.Last().Side == 0 && G.Kills[0] == 0 && G.Fallen.IsEmpty());

    // The set can convert both races even though neither normally leaves a corpse.
    const int32 OriginalRace = G.Cards[Man].RaceId;
    const bool OriginalCorpse = G.Cards[Man].LeavesCorpse;
    for (int32 Race : {2, 4})
    {
        Reset(4, 0);
        G.Cards[Man].RaceId = Race;
        G.Cards[Man].LeavesCorpse = false;
        Add(Z, 0, 0, true).HandStars = 3;
        Add(Man, 1, 1).HP = 1;
        Through(1 + Second);
        TestTrue(TEXT("Infection still kills either race"), G.Kills[0] == 1 && G.Fallen.IsEmpty());
        TestTrue(TEXT("Zombie Party converts both races at the held card's level, not the source's"), G.Army.Num() == 2 &&
            G.Army.Last().Side == 0 && G.Army.Last().Card == Z && G.Army.Last().HandStars == 0 &&
            G.Army.Last().Form == EUnitForm::Base && G.Deaths.Num() == 1 &&
            G.Deaths[0].ConvertedSerial == G.Army.Last().Serial);
    }
    G.Cards[Man].RaceId = OriginalRace;
    G.Cards[Man].LeavesCorpse = OriginalCorpse;
    Reset(4, 0);
    Add(Z, 0, 0, true);
    Add(Man, 1, 1).HP = 1;
    Add(Man, 1, 1).HP = 1;
    // Both bodies must intersect the circular plague aura, even after separating.
    for (int32 I : {1, 2})
    {
        auto& Victim = G.Army[I];
        Victim.PreviousFeet = Victim.Feet = G.CenterXY(Cell + 1) + FIntPoint(-1500, I == 1 ? -2200 : 2200);
    }
    Through(1 + Second);
    if (!TestTrue(TEXT("Each simultaneous transformation retains its own destination"),
        G.Deaths.Num() == 2 && G.Army.Num() == 3 && G.Deaths[0].Unit.Serial != G.Deaths[1].Unit.Serial &&
        G.Deaths[0].ConvertedSerial == G.Army[1].Serial && G.Deaths[1].ConvertedSerial == G.Army[2].Serial))
        return false;
    Through(G.Tick + FMath::DivideAndRoundUp(FUnitDeath::ConversionMs, BattleTime::Ms) - 1);
    TestEqual(TEXT("Conversions outlast ordinary fragments"), G.Deaths.Num(), 2);
    G.Step();
    TestTrue(TEXT("The effect expires without removing the new soldiers"), G.Deaths.IsEmpty() && G.Army.Num() == 3);
    Reset(4, INDEX_NONE, false);
    G.Cards[Z].Advanced = true;
    auto& Camp = G.Tiles[Cell];
    Camp.Site = ESite::Camp;
    Camp.Side = 0;
    Camp.Card = Z;
    Camp.HP = Camp.MaxHP = G.Cards[Z].BuildingHP;
    G.Deck[0] = G.Deck[1];
    G.Gold[0] = G.Cards[Z].CampUpgradePrice;
    if (!G.Upgrade(0, Cell).IsEmpty())
        return false;
    Camp.Timer = G.Cards[Z].AdvancedSpec.Spawn;
    G.Step();
    TestTrue(TEXT("A promoted camp uses the king stats and aura"), G.Army.Num() == 1 &&
        G.Army[0].Form == EUnitForm::Advanced && G.Army[0].Home == Cell &&
        FixedNear(G.Army[0].HP, KingLife, .001f) &&
        FixedNear(G.EffectiveAttack(G.Army[0]), King.Attack, .001f) && King.Zombie.AuraTicks > 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZZombieTurnTest, "ZGame.Landscape.ZombieTurn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZZombieTurnTest::RunTest(const FString&)
{
    const FVector X = FVector::RightVector, Y = FVector::UpVector;
    auto Sample = [&](int32 Ms, bool Compact = false)
    {
        FSurface Ink, Glow;
        FZombieTurn{Ink, Glow, X, Y, Compact}.Draw(X * 80 + Y * 50, FVector::ZeroVector, 47, Ms);
        TestFalse(TEXT("All particles are finite"), Ink.P.ContainsByPredicate([](FVector P) { return P.ContainsNaN(); }));
        return MoveTemp(Ink.P);
    };
    const auto Crown = Sample(333);
    TestTrue(TEXT("Cues start on contact and finish on battle time"),
        Sample(-1).IsEmpty() && !Crown.IsEmpty() && Sample(FUnitDeath::ConversionMs).IsEmpty());
    TestTrue(TEXT("Same clock repeats exactly and mobile trims spores"),
        Crown == Sample(333) && Crown != Sample(411) && Sample(333, true).Num() < Crown.Num());
    TestTrue(TEXT("The live pose emerges from the feet"), FZombieTurn::Reveal(-1) == 0 &&
        FZombieTurn::Reveal(250) == 0 && FZombieTurn::Reveal(390) > 0 &&
        FZombieTurn::Reveal(390) < FZombieTurn::Reveal(525) && FZombieTurn::Reveal(620) == 1);
    for (bool Flip : {false, true})
    {
        FUnitPicture Old{};
        Old.Frame = {0, {14, 31}, {101, 97}, {1. / 512, 1. / 512}};
        Old.PixelScale = .8;
        Old.Mirrored = Flip;
        FSurface Body, Mask;
        FZombieTurn::Dissolve(Body, Mask, Old, FVector::ZeroVector, X, Y, 1, 132, false);
        TestTrue(TEXT("Dissolve honors the real frame and facing"), !Body.P.IsEmpty() &&
            (Body.UV[0].X > Body.UV[2].X) == Flip &&
            !Body.UV.ContainsByPredicate([](FVector2D UV) { return UV.X < 14./512 || UV.X > 115./512 ||
                                                               UV.Y < 31./512 || UV.Y > 128./512; }));
        FSurface Rising, Edge;
        FZombieTurn::Emerge(Rising, Edge, Old.Frame, FVector::ZeroVector, X * 50, Y * 66, Flip,
                            FLinearColor::White, .5f);
        TestTrue(TEXT("The two reveal strips meet without seams and fade toward the head"),
            Rising.P.Num() == 8 && Rising.UV[0].Equals(Rising.UV[5]) &&
            Rising.P[0].Equals(Rising.P[5]) && Rising.Colors[4].A == 0 &&
            (Rising.UV[0].X > Rising.UV[2].X) == Flip);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZInfectionVisualTest, "ZGame.Landscape.InfectionVisual",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZInfectionVisualTest::RunTest(const FString&)
{
    FInfection Dot;
    Dot.Start = BattleTime::Hz;
    Dot.Until = 4 * BattleTime::Hz;
    auto Sample = [&](int32 Time, bool Mobile = false)
    {
        FSurface Ink, Glow;
        auto Effect = FInfectionVisual::Sample(Dot, Time);
        Effect.Draw(Ink, Glow, FVector::ZeroVector, FVector::RightVector, FVector::UpVector, 12, Mobile);
        return MoveTemp(Ink.P);
    };
    const auto Ink = Sample(1550);
    FSurface Skulls, Halos;
    FInfectionVisual::Sample(Dot, 1550).Draw(Skulls, Halos, FVector::ZeroVector,
        FVector::RightVector, FVector::UpVector, 12, false);
    TestTrue(TEXT("Lime skull and green halo"),
        Skulls.Colors.ContainsByPredicate([](const FLinearColor& C) { return C.G > .95f && C.R < .6f && C.B < .1f; }) &&
        Halos.Colors.ContainsByPredicate([](const FLinearColor& C) { return C.G > .95f && C.B < .1f; }));
    const auto OffGreen = [](const FLinearColor& C) { return C.A > 0 && (C.G <= C.R || C.G <= C.B); };
    TestFalse(TEXT("Skulls, trails, glows and flecks share the green palette"),
        Skulls.Colors.ContainsByPredicate(OffGreen) || Halos.Colors.ContainsByPredicate(OffGreen));
    const auto Tint = FInfectionVisual::Sample(Dot, 1550).Tint(FLinearColor::White, false);
    TestTrue(TEXT("Green pose, stable pause, moving spores and smaller mobile budget"),
        Tint.G > Tint.R && Tint.G > Tint.B && Tint.A == 1 && !Ink.IsEmpty() && Ink == Sample(1550) &&
        Ink != Sample(1750) && Sample(1550, true).Num() < Ink.Num());
    TestTrue(TEXT("No particles before infection or after expiry"), Sample(990).IsEmpty() && Sample(4000).IsEmpty());
    const FAtlasRect Rect{0, {8, 12}, {100, 130}, {1. / 512, 1. / 512}};
    auto Veins = [&](int32 Time, bool Flip)
    {
        FSurface Mask;
        FInfectionVisual::Sample(Dot, Time).Wash(Mask, Rect, FVector::ZeroVector, FVector::RightVector * 55,
                                                FVector::UpVector * 68, Flip, false);
        return Mask;
    };
    const auto Normal = Veins(1550, false), Mirrored = Veins(1550, true);
    TestTrue(TEXT("Veins brighten up the pose and never outlive infection"),
        Normal.P.Num() > 4 && Normal.Colors != Veins(1660, false).Colors && Veins(4000, false).P.IsEmpty());
    for (int32 I = 4; I < Normal.P.Num(); ++I)
    {
        const auto Pixel = Normal.UV[I] / Rect.Texel - Rect.Pixel;
        const FVector2D Local(Normal.P[I].Y / 55 + .5, 1 - Normal.P[I].Z / 68);
        const auto Expected = FVector2D(.5, .5) + Local * (Rect.Size - FVector2D(1, 1));
        if (!TestTrue(TEXT("Fissures use mirrored pose alpha inside the current atlas crop"),
            Pixel.X > 0 && Pixel.X < Rect.Size.X && Pixel.Y > 0 && Pixel.Y < Rect.Size.Y &&
            Pixel.Equals(Expected, .00001) && Normal.UV[I] == Mirrored.UV[I] &&
            Normal.P[I].Y == -Mirrored.P[I].Y))
            break;
    }
    Dot = {};
    TestTrue(TEXT("Cleanse restores original tint"), Sample(1550).IsEmpty() &&
        FInfectionVisual::Sample(Dot, 1550).Tint(FLinearColor::White, false) == FLinearColor::White);
    return true;
}
#endif
