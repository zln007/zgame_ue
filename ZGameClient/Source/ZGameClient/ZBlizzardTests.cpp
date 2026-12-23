#include "ZBlizzardVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"
#include "ZBoardSurface.h"

using namespace ZGame;

namespace
{
bool BlizzardDuel(FBattle& G, bool Advanced)
{
    // Keep all seven cells on the dry eastern courtyard, clear of the river and ice terrain.
    const int32 Center = (G.Rows / 2 - 1) * G.Cols + G.Cols * 7 / 10;
    G.Auto = false;
    G.Gold[1] = G.Tick = 0;
    G.Army.Reset();
    auto Place = [&](int32 Id, int32 Cell)
    {
        const int32 Index = G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
        if (Index < 0 || !G.GMSpawn(Id != 1007, Cell, Index, Advanced && Id == 1007).IsEmpty())
            return false;
        auto& U = G.Army.Last();
        U.Cooldown = 30;
        if (Id != 1007)
            G.Cards[Index].Speed = 0;
        return U.Cell == Cell;
    };
    if (!Place(1007, Center - 2) || !Place(2002, Center))
        return false;
    // Keep the channel and its preview on a fixed timeline even when meteor is ready.
    const int32 Slot = G.Cards[G.Army[0].Card].Spec(G.Army[0].Form).Blizzard.Slot;
    G.Programs[0].Add(1007).Rules.Add({1, {2}, {}, {}, {}, {{1, Slot}, {4}}});
    for (const int32 N : G.Tiles[Center].Adjacent)
        if (G.Distance(N, Center - 2) == 3 && !Place(N == Center + 1 ? 2005 : 2001, N))
            return false;
    return G.Army.Num() == 5;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBlizzardCampTest, "ZGame.Landscape.BlizzardCamp",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBlizzardCampTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Mage = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1007; });
    const int32 Enemy = G.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2002; });
    if (Mage < 0 || Enemy < 0)
        return false;
    for (int32 Stars : {1, 2, 4})
    {
        G.Start(G.MapFor(false), 312);
        G.Gold[1] = G.Tick = 0;
        auto& Card = G.Cards[Mage];
        Card.Stars = Stars;
        Card.Advanced = Stars == 4;
        // Exercise both camp levels without GM form or cooldown overrides.
        const int32 Home = (G.Rows / 2 + 1) * G.Cols + G.Cols / 2 - 3;
        auto& Camp = G.Tiles[Home];
        Camp.Site = ESite::Camp;
        Camp.Side = 0;
        Camp.Card = Mage;
        Camp.HP = Camp.MaxHP = Card.BuildingHP;
        G.Gold[0] = Card.CampUpgradePrice;
        if (Card.Advanced && !G.Upgrade(0, Home).IsEmpty())
            return false;
        Camp.Timer = Card.Spec(Camp.CampForm()).Spawn;
        G.Army.Add_GetRef(FSoldier{1, Enemy, Home + 1, INDEX_NONE, G.Cards[Enemy].HP}).Serial = 9001;
        G.IndexArmy();
        G.Step();
        const auto* U = G.Army.FindByPredicate([=](const FSoldier& Unit) { return Unit.Home == Home; });
        if (!TestTrue(TEXT("Normal camp spawns its level's form"), U && !G.GMUsed &&
            U->Form == (Card.Advanced ? EUnitForm::Advanced : EUnitForm::Base)))
            return false;
        const int32 Serial = U->Serial, FirstCell = U->Next;
        if (!TestTrue(TEXT("Mage exits before channeling"), U->LeavingCamp && U->Cell == Home &&
            FirstCell != INDEX_NONE && G.Blizzards.IsEmpty())) return false;
        for (int32 Frame = 0; U && U->LeavingCamp && Frame < 3 * BattleTime::Hz; ++Frame)
        {
            G.Step();
            U = G.Soldier(Serial);
            if (!G.Blizzards.IsEmpty()) return false;
        }
        if (!TestTrue(TEXT("The mage reached its reserved tile"), U && !U->LeavingCamp && U->Cell == FirstCell))
            return false;
        for (int32 Frame = 0; Frame < BattleTime::DecisionPeriod && G.Blizzards.IsEmpty(); ++Frame)
            G.Step();
        U = G.Soldier(Serial);
        if (!U) return false;
        const auto& Spec = Card.Spec(U->Form);
        if (Card.Advanced)
        {
            if (!TestTrue(TEXT("A promoted camp mage opens with meteor before blizzard"),
                U->SkillSlot == FMageRules::Meteor && G.Blizzards.IsEmpty()))
                return false;
            for (int32 Frame = 0; Frame < Spec.Fireball.CastTicks + BattleTime::DecisionPeriod && G.Blizzards.IsEmpty(); ++Frame)
                G.Step();
            U = G.Soldier(Serial);
            if (!U) return false;
        }
        if (Stars < Spec.Blizzard.Slot)
        {
            TestTrue(TEXT("Blizzard locked below its slot"), G.Blizzards.IsEmpty() && U->BlizzardCell == INDEX_NONE);
            continue;
        }
        const auto Pose = Spec.Sample(*U, false, 0, U->MotionMs(G.Tick), 10000);
        TestTrue(TEXT("Unlocked camp mage channels Blizzard with a valid staff pose"),
                 G.Blizzards.Num() == 1 && G.Blizzards[0].Source == U->Serial && G.Fireballs.IsEmpty() &&
                 U->SkillSlot == Spec.Blizzard.Slot && Pose.Track >= 3 && Spec.Fireball.Staff.IsValidIndex(Pose.Index));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBlizzardTest, "ZGame.Landscape.Blizzard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBlizzardTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    auto Start = [&](bool Advanced)
    {
        G.Start(G.MapFor(false), 312);
        return BlizzardDuel(G, Advanced);
    };
    if (!Start(true))
        return false;
    const int32 Mage = G.Army[0].Card;
    const auto& S = G.Cards[Mage].AdvancedSpec.Blizzard;
    const FFixed HP = G.Army[1].HP;
    const int32 First = 1 + S.ReleaseTicks + BattleTime::Hz;
    const int32 End = First + BattleTime::Hz * (S.Waves - 1);
    auto Until = [&](int32 T) { while (G.Tick < T && G.Winner == -2) G.Step(); };
    Until(First - 1);
    if (!TestTrue(TEXT("Raised staff before damage"), G.Blizzards.Num() == 1 && G.Army[1].HP == HP &&
        G.Army[0].SkillSlot == S.Slot && G.Army[0].BlizzardCell == G.Army[1].Cell && G.MoveRate(G.Army[0]) == 0))
        return false;
    const auto& U = G.Army[0];
    const auto& Spec = G.Cards[Mage].AdvancedSpec;
    const auto Pose = Spec.Sample(U, false, 0, U.MotionMs(G.Tick), 10000);
    TestTrue(TEXT("Channel keeps the staff raised after the clip ends"), Pose.Track >= 3 && Pose.Index >= 0);
    const uint32 Seed = G.Random.GetCurrentSeed();
    TArray<FVector> Centers;
    for (int32 I = 0; I < G.Tiles.Num(); ++I)
        Centers.Add({double(I / G.Cols) * 98, double(I % G.Cols) * 112, 0});
    FSurface Ink, Light, Repeat, Glints;
    auto Sample = [&](FSurface& A, FSurface& B, int32 Ms, bool Mobile)
    {
        FBlizzardPaint{A, B, FVector::RightVector, FVector::UpVector, Mobile}.Draw(G, Centers, Ms);
    };
    Sample(Ink, Light, First * BattleTime::Ms - 170, false);
    Sample(Repeat, Glints, First * BattleTime::Ms - 170, false);
    TestTrue(TEXT("Pause and replay preserve both particle streams without consuming battle randomness"),
        !Ink.Indices.IsEmpty() && !Light.Indices.IsEmpty() && Ink.P == Repeat.P && Light.P == Glints.P &&
        Seed == uint32(G.Random.GetCurrentSeed()));
    FSurface MobileInk, MobileLight;
    Sample(MobileInk, MobileLight, First * BattleTime::Ms - 170, true);
    TestTrue(TEXT("Compact mode retains crystals and trims particles"),
        !MobileInk.P.IsEmpty() && !MobileLight.P.IsEmpty() && MobileInk.P.Num() < Ink.P.Num());
    G.Step();
    TestTrue(TEXT("First contact, chill and no duplicate projectile"), G.Army[1].HP == HP - S.Damage &&
        G.Army[2].Frost.Chilled(G.Tick) && G.AttackRate(G.Army[1]) == S.AttackMul && G.Fireballs.IsEmpty() &&
        G.Impacts.Num() == 4 && G.Impacts[0].Blizzard && G.Impacts[0].DelayMs == 0);
    const int32 Enemy = G.Army[2].Cell;
    G.Army[2].Cell = G.Army[0].Cell;
    G.Step();
    G.Army[2].Cell = Enemy;
    Until(First + 2 * BattleTime::Hz);
    TestTrue(TEXT("Three consecutive damaging contacts freeze. Leaving breaks the streak"),
             G.Army[1].Frost.Frozen(G.Tick) && !G.Army[2].Frost.Frozen(G.Tick));
    const int32 Thaw = G.Army[1].Frost.Until;
    Until(End);
    // The four-star target regenerates once between consecutive waves, including while frozen.
    const FFixed Gain = G.Cards[G.Army[1].Card].Zombie.Regeneration(4, HP);
    TestTrue(TEXT("Final wave releases the caster without refreezing the same streak"),
             G.Army[1].HP == HP - S.Waves * S.Damage + (S.Waves - 1) * Gain && G.Army[1].Frost.Until == Thaw &&
             G.Army[0].BlizzardCell == INDEX_NONE && G.Blizzards[0].Stopped == End);
    Until(End + BattleTime::FromTenths(6));
    TestTrue(TEXT("No lingering particles"), G.Blizzards.IsEmpty());
    if (!Start(true))
        return false;
    G.Step();
    G.Army[0].HP = 0;
    Until(First);
    TestTrue(TEXT("A fallen caster never lands a late hit"),
        G.Blizzards.IsEmpty() && G.Army[0].HP == HP && G.Impacts.IsEmpty());
    if (!Start(false))
        return false;
    const auto& BaseSpell = G.Cards[Mage].Blizzard;
    G.Cards[Mage].Stars = BaseSpell.Slot;
    G.Army[1].Ward = {100, 100, 100};
    Until(First);
    TestTrue(TEXT("Base form uses same gesture, ward prevents streak"),
        G.Army[0].SkillSlot == BaseSpell.Slot && G.Army[1].HP == HP && !G.Blizzards[0].Hits.Contains(G.Army[1].Serial));
    G.Army[0].Frost.Until = G.Tick + 50;
    G.Step();
    TestTrue(TEXT("Interrupted"), G.Army[0].BlizzardCell == INDEX_NONE && G.Blizzards[0].Stopped == G.Tick);
    Until(First + BattleTime::Hz + 1);
    TestTrue(TEXT("No second wave after interruption"), G.Blizzards.IsEmpty() && G.Army[1].Ward.Amount == 100 - BaseSpell.Damage);
    return true;
}

void AZBattleHUD::CheckBlizzardFX()
{
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal || !BlizzardDuel(Game, true))
        {
            TestStep = INDEX_NONE;
            UE_LOG(LogTemp, Error, TEXT("Blizzard preview requires a landscape battle"));
            return;
        }
        Speed = 0;
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZBlizzardHUD"));
        Table->bTopDown = FParse::Param(FCommandLine::Get(), TEXT("ZBlizzardTop"));
        Table->Zoom = Table->Scenic ? (Table->bTopDown ? 2.85f : 2.25f) : 1.f;
        const auto Mid = Table->Centers[Game.Army[1].Cell];
        Table->Pan = {Mid.Y - 41, Mid.X + (Table->bTopDown ? 45 : 92)};
        Game.Army[0].Fireball.ReadyAt = 100;
    }
    const int32 Frame = TestStep - 9;
    SamplePreview(Frame);
    if (Frame == 192)
    {
        const auto& Spell = Game.Cards.FindByPredicate([](const FCard& C) { return C.Id == 1007; })->AdvancedSpec.Blizzard;
        if (Game.Army.Num() < 2 || !Game.Blizzards.IsEmpty() ||
            Game.Army[1].HP != Game.Cards[Game.Army[1].Card].HP - Spell.Damage * Spell.Waves)
        {
            UE_LOG(LogTemp, Error, TEXT("Blizzard preview damage or cleanup failed"));
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("Blizzard preview OK, five waves, 192 frames"));
        }
        TestStep = INDEX_NONE;
        return;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Blizzard-%s-%03d.png"),
            !Table->Scenic ? TEXT("HUD") : Table->bTopDown ? TEXT("Top") : TEXT("Cast"), Frame), true, false);
    ++TestStep;
}
#endif
