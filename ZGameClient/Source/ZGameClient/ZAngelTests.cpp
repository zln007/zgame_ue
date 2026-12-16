#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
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
    TestEqual(TEXT("3042 enhanced spawn HP"), Add(1008, 0).HP, 624.f);
    TestEqual(TEXT("3042 enhanced armor"), Card.Armor(2), 3.6f, .0001f);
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
    Add(1001, 0, 3).HP = 1;
    Add(2001, 1);
    auto& Ally = G.Army[1];
    auto& Enemy = G.Army[3];
    Ally.Ward = {20, 20, 100};
    Through(6);
    TestTrue(TEXT("Shield locks lowest HP ratio within two cells, windup holds position"),
             G.Army[0].Angel.Target == Ally.Serial && G.Army[0].Angel.ReadyAt[1] == 101 &&
             G.Army[0].Next < 0 && !Ally.Invincible(6));
    G.Step();
    TestTrue(TEXT("116 has no sprite and does not replace 4-star monk ward"),
             Ally.Invincible(7) && Ally.ShieldUntil == 57 && G.BuffIcons(Ally).IsEmpty());
    Enemy.AI.Selected = {EAITarget::Unit, Ally.Serial, Cell, 1};
    Enemy.Cooldown = 0;
    Ally.Burn = {8, 80};
    G.Step();
    TestTrue(TEXT("Locked enemy switches while the shield also blocks terrain before ward absorption"),
             Ally.HP == 40 && Ally.Ward.Amount == 20 && G.Army[0].HP < 520 &&
             Enemy.AI.Selected.Id != Ally.Serial);
    Through(56);
    Ally.Burn = {57, 80};
    G.Step();
    TestTrue(TEXT("Five seconds later the next tick spends ward again"),
             !Ally.Invincible(57) && Ally.Ward.Amount < 20);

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
        Through(7);
        const int32 Slot = Stars == 4 ? 4 : 5;
        TestTrue(TEXT("Correct revive variant, slot and independent cooldown"),
                 G.Army.Num() == 1 && G.Army[0].SkillSlot == Slot && G.Army[0].Angel.ReadyAt[Slot] == 102);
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
    G.Army[0].Frost.Until = 20;
    Through(7);
    TestTrue(TEXT("Frozen release frees the reservation"), G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);
    Through(14);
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
    Through(7);
    TestTrue(TEXT("A full cell stays at five and the revived ally returns to a neighbor"),
             G.Army.Num() == 7 && G.Tiles[Cell + 1].Count[0] == 5 &&
             G.Distance(G.Army.Last().Cell, Cell + 1) == 1 && G.Army.Last().AI.Revived);

    Reset(3);
    Direct(3);
    Add(1008, 0);
    Add(1008, 0);
    Add(2002, 1, 1);
    Through(17);
    TestTrue(TEXT("Simultaneous light refreshes rather than doubling the tick"),
             G.HolyFields.Num() == 1 && G.Army[2].HP == 114);

    Reset(3);
    Direct(3);
    Add(1008, 0);
    Add(1001, 0, 1).HP = 20;
    Add(2002, 1, 1);
    Add(1001, 1, 1);
    Through(16);
    if (!TestTrue(TEXT("Light is delayed one full second after release"),
        G.HolyFields.Num() == 1 && G.Army[1].HP == 20 && G.Army[2].HP == 200 && G.Army[0].Angel.ReadyAt[3] == 161))
        return false;
    G.Step();
    TestTrue(TEXT("Holy 109 ignores armor and does not hit living enemies"),
             G.Army[1].HP == 106 && G.Army[2].HP == 114 && G.Army[3].HP == 160 && G.Reports[0][A].Damage == 86);
    G.Army[2].Cell = Cell + 2;
    G.Army[0].HP = 0;
    Through(27);
    TestTrue(TEXT("Field outlives caster and samples current occupants"), G.Army.Num() == 3 &&
             G.Army[0].HP == 160 && G.Army[1].HP == 114 && G.Army[0].Healed == 54);
    Through(86);
    G.Army[0].HP = 1;
    G.Step();
    TestTrue(TEXT("Eighth pulse then expiry"), G.Army[0].HP == 87 && G.HolyFields.IsEmpty());

    // Exercise the promoted spell book itself. A base angel passing the same
    // tests does not verify the exported advanced slots or their animation.
    Reset(4);
    Direct(1);
    Add(1008, 0, 0, true);
    Add(1001, 0, 1).HP = 20;
    Through(7);
    TestEqual(TEXT("Seraph enhanced HP"), G.Army[0].HP, 624.f);
    TestEqual(TEXT("Seraph enhanced armor"), Card.AdvancedSpec.Armor(4), 3.6f, .0001f);
    TestEqual(TEXT("Seraph shield expires after five seconds"), G.Army[1].ShieldUntil, 57);
    TestEqual(TEXT("Seraph shield gesture"), G.Army[0].SkillSlot, FAngelSpell::Shield);
    Reset(4);
    Direct(3);
    Add(1008, 0, 0, true);
    Add(1001, 0, 1).HP = 20;
    Add(2002, 1, 1);
    Through(17);
    TestTrue(TEXT("Seraph's field heals and damages on the same pulse"),
             G.Army[1].HP == 106 && G.Army[2].HP == 114);
    Reset(4);
    G.Programs[0].Add(1008, FAIProgram{});
    Add(1008, 0, 0, true);
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Advanced});
    G.Fallen.Add({0, Soldier, Cell + 1, INDEX_NONE, EUnitForm::Base});
    Through(7);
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
    Through(7);
    TestTrue(TEXT("Sword cooldown, duration and sprite from Buff 115"),
             G.Army[0].Angel.ReadyAt[6] == 301 && G.Army[0].Angel.SwordUntil == 207 &&
             G.BuffIcons(G.Army[0]).Contains(&G.Buffs[115]));
    G.Programs[0].Add(1008, FAIProgram{});
    G.Army[0].Cooldown = 0;
    Through(13);
    const float Total = (30 - 3 * .8f) + (45 - .8f) + 2;
    TestTrue(TEXT("Same-cell magic, 50 percent undead bonus, overkill, no allies or invincible victims"),
             G.Army.Num() == 5 && FMath::IsNearlyEqual(G.Army[1].HP, 132.4f, .001f) &&
             FMath::IsNearlyEqual(G.Army[2].HP, 155.8f, .001f) && G.Army[3].HP == 200 && G.Army[4].HP == 160);
    TestTrue(TEXT("Lifesteal is 20 percent of actual total damage"),
             FMath::IsNearlyEqual(G.Army[0].HP, 300 + Total * .2f, .001f) &&
             FMath::IsNearlyEqual(G.Reports[0][A].Damage, Total, .001f) &&
             G.Army[0].Angel.Sword(206) && !G.Army[0].Angel.Sword(207));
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
    auto Draw = [&](int32 K, int32 I, bool Flip, int32 Age)
    {
        Ink = {};
        Glow = {};
        Paint.Sword(FVector::ZeroVector, 1.f, Body, {K, I, K == 2}, Flip, State, Age);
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
    Draw(2, Hit, false, Body.ImpactMs);
    const int32 Peak = Ink.Indices.Num();
    Draw(2, Hit, false, Body.ImpactMs + 235);
    TestTrue(TEXT("Contact trail clears before recovery ends"), Peak > Ink.Indices.Num());
    Paint.NowMs = State.SwordUntil * 100;
    Draw(0, 0, false, 0);
    TestTrue(TEXT("No light after expiry"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
    Draw(2, Hit, false, Body.ImpactMs);
    TestTrue(TEXT("Basic swing retains blue edge without the buff"),
             Ink.Colors.ContainsByPredicate([](FLinearColor C) { return C.B > .9f && C.R < .2f; }));
    Draw(2, Body.Ends(2).Num() - 1, false, Body.Ends(2).Last() + 200);
    TestTrue(TEXT("Ready pose never repeats the swing"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
    State = {};
    State.Slot = FAngelSpell::Sword;
    Paint.NowMs = Body.Angel.ReleaseTicks * 100 - 100;
    Draw(3, 0, false, 0);
    TestTrue(TEXT("Sword cast draws its own charge"), !Glow.P.IsEmpty());
    Paint.NowMs += 100;
    Draw(3, 0, false, 0);
    TestTrue(TEXT("Interrupted cast never ignites"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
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
    if (Frame >= 0 && Frame % 3 == 0)
        Game.Step();
    Accumulator = FMath::Max(Frame, 0) % 3 / 30.f;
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
