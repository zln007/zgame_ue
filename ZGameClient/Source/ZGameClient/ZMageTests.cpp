#include "ZMageVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

namespace
{
int32 MageCenter(const FBattle& G, bool Reverse = false)
{
    const int32 Col = G.Cols * 7 / 10;
    // Mirror the formation too, otherwise the reverse caster lands on the enemy keep.
    return (G.Rows / 2 - 1) * G.Cols + (Reverse ? G.Cols - 1 - Col : Col);
}
int32 FindCard(const FBattle& G, int32 Id)
{
    return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; });
}
bool MageDuel(FBattle& G, bool Advanced, bool Pull, bool Orb, bool Reverse = false)
{
    const int32 Center = MageCenter(G, Reverse);
    G.Auto = false;
    G.Gold[1] = G.Tick = 0;
    G.Army.Reset();
    for (int32 Cell : G.Castle)
        G.Tiles[Cell].Cooldown = 30; // Keep castle bolts out of the close-up.
    auto Place = [&](int32 Id, int32 Cell, int32 Side)
    {
        const int32 Index = FindCard(G, Id);
        if (Index < 0)
            return false;
        G.Tiles[Cell].Terrain = 0;
        if (!G.GMSpawn(Side, Cell, Index, Advanced && Id == 1007).IsEmpty())
            return false;
        auto& U = G.Army.Last();
        U.Cooldown = Id == 1007 && Orb ? 0 : 30;
        if (Id == 1007)
        {
            G.Cards[Index].Stars = 3;
            if (Advanced && !Pull && !Orb)
                G.Cards[Index].AdvancedSpec.Speed = 0; // Stay at three cells while the released volley resolves.
            if (Orb)
                U.Mage.MeteorReady = U.BlizzardReady = U.Fireball.ReadyAt = 100;
        }
        else
        {
            G.Cards[Index].Speed = 0;
            U.HP = 3000; // Keep all target dummies visible for the entire volley.
        }
        return U.Cell == Cell;
    };
    const int32 Direction = Reverse ? -1 : 1;
    const int32 Origin = Center - Direction * (Orb ? 2 : 3);
    if (!Place(1007, Origin, Reverse))
        return false;
    if (Pull)
        return Place(1001, Center, Reverse);
    if (!Place(2002, Center, !Reverse))
        return false;
    if (Orb)
        return true;
    for (int32 N : G.Tiles[Center].Adjacent)
        if (G.Distance(N, Origin) == 4 && !Place(N == Center + Direction ? 2005 : 2001, N, !Reverse))
            return false;
    return G.Army.Num() >= 4;
}
}

void AZBattleHUD::CheckMageFX()
{
    const bool Pull = FParse::Param(FCommandLine::Get(), TEXT("ZMageTeleport"));
    const bool Orb = FParse::Param(FCommandLine::Get(), TEXT("ZMageOrb"));
    const bool Advanced = !FParse::Param(FCommandLine::Get(), TEXT("ZMageBase"));
    const bool Reverse = FParse::Param(FCommandLine::Get(), TEXT("ZMageReverse"));
    if (!TestStep)
    {
        if (!Preview || !InBattle || !Game.Horizontal || !MageDuel(Game, Advanced, Pull, Orb, Reverse))
        {
            UE_LOG(LogTemp, Error, TEXT("Mage preview could not initialise"));
            TestStep = INDEX_NONE;
            return;
        }
        Speed = 0;
        // Keep other spells out of the impact close-up once the first volley is in flight.
        if (Advanced && !Pull && !Orb)
            Game.Army[0].BlizzardReady = Game.Army[0].Fireball.ReadyAt = 10 * BattleTime::Hz;
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZMageHUD"));
        Table->Zoom = Table->Scenic ? (Orb ? 2.45f : 1.95f) : 1.f;
        const auto Mid = (Table->Centers[Game.Army[0].Cell] + Table->Centers[Game.Army[1].Cell]) * .5;
        Table->Pan = {Mid.Y + (Reverse ? -36 : 36), Mid.X + (Orb ? 47 : 92)};
    }
    const int32 Frame = TestStep - 13;
    SamplePreview(Frame);
    if (Frame == 0 || Frame == 18 || Frame == 33 || Frame == 96)
    {
        const auto& U = Game.Army[0];
        UE_LOG(LogTemp, Display, TEXT("Mage FX frame=%d slot=%d meteor=%d warp=%d marks=%d hits=%d"),
            Frame, U.SkillSlot, Game.Meteors.Num(), Game.Teleports.Num(), U.Mage.Marks(Game.Tick), Game.Impacts.Num());
        if ((Frame == 0 && (Orb ? Game.Impacts.IsEmpty() : U.SkillSlot != (Pull ? 3 : 6))) ||
            (Frame == 18 && !Orb && (Pull ? Game.Teleports.IsEmpty() : Game.Meteors.IsEmpty())))
            UE_LOG(LogTemp, Error, TEXT("Mage preview expected a real spell or basic attack"));
    }
    if (Frame >= (Orb ? 36 : Pull ? 51 : 129))
    {
        TestStep = INDEX_NONE;
        return;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Mage-%03d.png"), Frame), true, false);
    ++TestStep;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZSkillBuildingTest, "ZGame.Landscape.SkillBuildings",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZSkillBuildingTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Mage = FindCard(G, 1007), Guard = FindCard(G, 1001);
    if (Mage < 0 || Guard < 0)
        return false;
    auto& Body = G.Cards[Mage].AdvancedSpec;
    const auto& Rules = Body.Mage;
    TestTrue(TEXT("1056 is enabled only after promotion, other attack spells are unmarked"),
        Body.CanDamageBuildings(FMageRules::Meteor) && !G.Cards[Mage].CanDamageBuildings(FMageRules::Meteor) &&
        !Body.CanDamageBuildings(FFireballRules::Slot) && !Body.CanDamageBuildings(Body.Blizzard.Slot));
    auto Start = [&](EReplayRules Version = EReplayRules::Current)
    {
        G.Start(G.MapFor(false), 312, false, Version);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        G.Programs[0].Reset();
        for (auto& T : G.Tiles)
        {
            T.Terrain = 0;
            T.Cooldown = 100;
        }
        return G.Cols * (G.Rows / 2) + G.Cols / 2;
    };
    const int32 Contact = 1 + Body.Fireball.ReleaseTicks + Rules.Fall;
    for (const ESite Site : {ESite::Mine, ESite::Camp, ESite::Tower})
    {
        const int32 Cell = Start(), Target = Cell + 2;
        if (!G.GMBuild(1, Target, Site, Site == ESite::Camp ? Guard : 0).IsEmpty() ||
            !G.GMSpawn(0, Cell, Mage, true).IsEmpty())
            return false;
        // Exercise default, unit and cell selectors with no living enemy soldiers.
        if (Site != ESite::Mine)
            G.Programs[0].Add(1007).Rules.Add({1, {2}, {}, {{28, 6, 1}}, {Site == ESite::Camp ? 9 : 17}, {{1, 6}}});
        G.Tiles[Target].Cooldown = 100;
        const FFixed Before = G.Tiles[Target].HP;
        const int32 Serial = G.Army[0].Serial;
        G.Army[0].Cooldown = 100;
        G.Step();
        if (!TestTrue(TEXT("AI can cast on a building alone"), G.Army[0].Mage.Slot == FMageRules::Meteor &&
            G.Army[0].Mage.Cell == Target))
            return false;
        for (int32 I = 2; I < Contact; ++I)
            G.Step();
        TestFixedEqual(*this, TEXT("No damage before contact"), G.Tiles[Target].HP, Before);
        G.Step();
        const FFixed Lost = FMath::Min(Before, Rules.Damage);
        TestTrue(TEXT("First meteor deals one credited building hit"), G.Tiles[Target].HP == Before - Lost &&
            G.Reports[0][Mage].Damage == Lost && G.Impacts.ContainsByPredicate([&](const FImpact& E)
            { return E.Source == Serial && E.To == Target && E.Amount == Lost && E.MageHit == EMageHit::Meteor; }));
    }
    // A closer mine must not pull the guaranteed hit away from a soldier or tower.
    for (const int32 Selector : {0, 9, 17, FAIRef::NearestEnemyMine})
    {
        const int32 Origin = Start(), Mine = Origin + 1, Target = Origin + 3;
        if (!G.GMBuild(1, Mine, ESite::Mine).IsEmpty() || !G.GMSpawn(0, Origin, Mage, true).IsEmpty() ||
            !(Selector == 9 ? G.GMSpawn(1, Target, Guard, false) : G.GMBuild(1, Target, ESite::Tower)).IsEmpty())
            return false;
        G.Programs[0].Add(1007).Rules.Add({1, {2}, {}, {{28, 6, 2}}, {Selector}, {{1, 6}}});
        G.Step();
        TestTrue(TEXT("Count both targets, prefer combatants, respect an explicit mine order"),
            G.Army[0].Mage.Slot == FMageRules::Meteor &&
            G.Army[0].Mage.Cell == (Selector == FAIRef::NearestEnemyMine ? Mine : Target));
    }
    for (const auto Version : {EReplayRules::Current, EReplayRules::Hand138Building75, EReplayRules::Hand137Building74})
    {
        const int32 Center = Start(Version), Troops = Center + 1, Tower = Center - 1;
        if (!G.GMBuild(1, Center, ESite::Mine).IsEmpty() || !G.GMBuild(1, Tower, ESite::Tower).IsEmpty() ||
            !G.GMBuild(1, Center + G.Cols, ESite::Camp, Guard).IsEmpty() ||
            !G.GMSpawn(1, Troops, Guard, false).IsEmpty() || !G.GMSpawn(1, Troops, Guard, false).IsEmpty())
            return false;
        const FMageSource Caster{42, 0, Mage, Center - 2, EUnitForm::Advanced};
        // Sample the same board before any impacts can change the candidate cells.
        for (int32 I = 0; I < 16; ++I)
            G.Volleys.Add({Caster, Center, 1, Rules.Guaranteed});
        G.Step();
        if (!TestEqual(TEXT("One shot per volley"), G.Meteors.Num(), 16)) return false;
        if (Version != EReplayRules::Hand137Building74)
        {
            FRandomStream Expected(312 ^ 1056);
            for (const auto& Shot : G.Meteors)
                TestEqual(TEXT("One chance per occupied cell, no mine or camp"),
                    Shot.Cell, BattleRandom::Index(Expected, 2) ? Tower : Troops);
        }
        else
            TestTrue(TEXT("Older recordings still sample mines and camps alongside troops"),
                G.Meteors.ContainsByPredicate([&](const FMeteorShot& M)
                { return M.Cell == Center || M.Cell == Center + G.Cols; }));
    }
    const int32 Cell = Start();
    const int32 Castle = G.Castle[1], Friendly = Cell - 1, Enemy = Cell + 1;
    if (!G.GMBuild(0, Friendly, ESite::Mine).IsEmpty() || !G.GMBuild(1, Enemy, ESite::Mine).IsEmpty())
        return false;
    const FFixed MineHP = G.Tiles[Enemy].HP, KeepHP = G.Tiles[Castle].HP;
    const FMageSource Owner{42, 0, Mage, Cell, EUnitForm::Advanced};
    // A stale projectile may arrive after the cell has changed hands or the caster has died.
    for (int32 At : {Castle, Friendly, Cell})
        G.Meteors.Add({Owner, At, 0, 1});
    G.Fireballs.Add({Owner, Enemy, 0, 1});
    G.Volleys.Add({Owner, Cell, 1, Rules.Guaranteed});
    G.Step();
    const FFixed Splash = FMath::Min(MineHP, Rules.Damage);
    TestTrue(TEXT("An empty landing damages the adjacent enemy mine once but spares allies and castles"),
        G.Tiles[Castle].HP == KeepHP && G.Tiles[Friendly].HP == MineHP &&
        G.Tiles[Enemy].HP == MineHP - Splash && G.Reports[0][Mage].Damage == Splash);
    TestTrue(TEXT("After guaranteed hits, a neighboring enemy building is a valid landing"),
        G.Meteors.Last().Cell == Enemy);
    Body.BuildingDamageMask = 0;
    G.Meteors.Add({Owner, Enemy, 1, 2});
    G.Step();
    TestFixedEqual(*this, TEXT("Disabled meteor skips even a direct hit"), G.Tiles[Enemy].HP, MineHP - Splash);
    Body.BuildingDamageMask = 1 << (FFireballRules::Slot - 1);
    G.Tiles[Enemy].HP = 1;
    G.Fireballs.Add({Owner, Enemy, 2, 3});
    G.Step();
    TestTrue(TEXT("Enabling another spell uses the same destruction and overkill rules"),
        G.Tiles[Enemy].Site == ESite::Empty && G.Reports[0][Mage].Damage == Splash + 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMageTest, "ZGame.Landscape.Mage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMageTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Mage = FindCard(G, 1007), Guard = FindCard(G, 1001);
    if (Mage < 0 || Guard < 0)
        return false;
    G.Start(G.MapFor(false), 312);
    if (!TestTrue(TEXT("Reverse formation can cast from the opposite lane"), MageDuel(G,true,false,false,true)))
        return false;
    G.Step();
    TestTrue(TEXT("Enemy astrologer casts a meteor"), G.Army[0].Side == 1 && G.Army[0].Mage.Slot == 6);
    auto Start = [&](bool Advanced, bool Pull, bool Orb = false)
    {
        G.Start(G.MapFor(false), 312);
        return MageDuel(G, Advanced, Pull, Orb);
    };
    const auto Until = [&](int32 Limit) { while (G.Tick < Limit && G.Winner == -2) G.Step(); };
    if (!Start(true, false))
        return false;
    const auto& C = G.Cards[Mage].AdvancedSpec;
    const auto& Rules = C.Mage;
    const int32 First = 1 + C.Fireball.ReleaseTicks, Last = First + (Rules.Count - 1) * Rules.Spacing;
    const int32 Center = MageCenter(G);
    TestTrue(TEXT("Both forms have the right skill set"), C.SkillClips[0].Slots.Contains(6) &&
        C.SkillClips[0].Slots.Contains(3) && G.Cards[Mage].SkillClips[0].Slots.Contains(3) &&
        !G.Cards[Mage].Mage.Count && Rules.Count == 8 && Rules.Guaranteed == 1 && Rules.Range == 6 &&
        Rules.Damage == 5 * C.Knowledge && Rules.MeteorCD == 20 * BattleTime::Hz && Rules.TeleportCD == 10 * BattleTime::Hz);
    const int32 Serial = G.Army[0].Serial;
    Until(First - 1);
    TestTrue(TEXT("Meteor cast at distance 3 holds feet and cooldown starts on windup"),
        G.Army[0].Mage.Slot == 6 && G.Army[0].Mage.MeteorReady == 1 + 18 * BattleTime::Hz &&
        G.MovementLocked(G.Army[0]) && G.Meteors.IsEmpty() && !G.Army[0].Mage.Marks(G.Tick));
    G.Step();
    if (!TestTrue(TEXT("One volley, one mark, guaranteed centre"), G.Meteors.Num() == 1 &&
        G.Meteors[0].Cell == Center && G.Meteors[0].Contact == First + Rules.Fall &&
        G.Army[0].Mage.Marks(G.Tick) == 1 && G.BuffIcons(G.Army[0]).Num() == 1))
        return false;
    TestTrue(TEXT("Cooldown uses stacks already gained, not the one being cast"),
        G.SkillCooldown(G.Army[0], 100) == 81 && G.Army[0].Mage.MeteorReady == 1 + 18 * BattleTime::Hz);
    // Lock the cell. The first target leaves, two others enter, the caster dies.
    G.Army[0].HP = 0;
    G.Army[1].Cell = Center - 2;
    G.Army[2].Cell = Center;
    G.Army[3].Cell = G.Army[3].FeetCell = Center + 1;
    G.Army[3].Feet = G.Army[3].PreviousFeet = G.CenterXY(Center+1);
    G.Army[3].Ward = {60,60,100};
    Until(First + Rules.Fall);
    if (!TestTrue(TEXT("Each occupant is hit once, bypassing defence but respecting ward"),
        G.Impacts.Num() == 2 && G.Impacts[0].MageHit == EMageHit::Meteor &&
        G.Impacts[0].Source == Serial && G.Impacts[0].DelayMs == 0 &&
        G.Army[0].HP == 3000 && G.Army[1].HP == 3000 - Rules.Damage && G.Army[2].HP == 3060 - Rules.Damage))
        return false;
    int32 Count = 2;
    while (G.Tick < Last && G.Winner == -2)
    {
        G.Step();
        for (const auto& Shot : G.Meteors)
        {
            if (Shot.Launch != G.Tick)
                continue;
            TestTrue(TEXT("Each shot locks a valid tile and keeps authored spacing"),
                Shot.Launch == First + Count * Rules.Spacing && G.CellInCircle(Shot.Cell, Center, 3));
            ++Count;
        }
    }
    TestTrue(TEXT("Eight releases after caster removal, no extra mark or volley"), Count == Rules.Count &&
        G.Volleys.IsEmpty() && G.Reports[0][Mage].Damage >= 2 * Rules.Damage - 60);
    Until(Last + Rules.Fall + FMath::DivideAndRoundUp(FMeteorShot::BurstMs, BattleTime::Ms));
    TestTrue(TEXT("Every impact expires"), G.Meteors.IsEmpty());
    if (!Start(true, false))
        return false;
    Until(First-1);
    G.Army[0].Frost.Until = First + 3;
    Until(First+4);
    TestTrue(TEXT("Frozen on release cancels all eight shots and mark"),
             G.Meteors.IsEmpty() && G.Volleys.IsEmpty() && !G.Army[0].Mage.Marks(G.Tick));

    // Exercise the spell's native farthest-ally policy through untargeted cast 1012.
    // The mage's default 1007 instead specifies the lowest-HP target (covered by AI.Rules).
    G.Programs[0].Add(1007, G.AI.Templates.FindChecked(1002));
    for (const bool Advanced : {false,true})
    {
        if (!Start(Advanced,true))
            return false;
        const int32 At = G.Army[0].Cell, Target = G.Army[1].Serial;
        if (!G.GMSpawn(0,At+1,Guard,false).IsEmpty())
            return false;
        G.Step();
        TestTrue(TEXT("Farthest living ally chosen across map"), G.Army[0].Mage.Target == Target &&
            G.Army[0].Mage.Slot == 3 && G.Army[0].Mage.TeleportReady == 1 + 9 * BattleTime::Hz);
        Until(First-1);
        G.Army[1].Next = Center - 1;
        G.Army[1].Progress = .36f;
        G.Step();
        TestTrue(TEXT("Teleport atomically cancels the old reservation and records both anchors"),
            G.Teleports.Num() == 1 && G.Teleports[0].From == Center && G.Teleports[0].To == At &&
            G.Army[1].Cell == At && G.Army[1].Next == INDEX_NONE && !G.Army[1].Progress &&
            G.Tiles[Center-1].Count[0] == 0 && G.Tiles[At].Count[0] == 2 && G.Army[0].Mage.Marks(G.Tick) == int32(Advanced));
        TestTrue(TEXT("Aura on caster, same cell and adjacent friend"),
            G.ArcaneAura(G.Army[0]) == Rules.Aura && G.ArcaneAura(G.Army[1]) == Rules.Aura &&
            G.ArcaneAura(G.Army[2]) == Rules.Aura);
        G.Army[0].HP = 0;
        TestFalse(TEXT("A defeated source cannot give an aura"), G.ArcaneAura(G.Army[1]) > 0);
    }
    G.Programs[0].Remove(1007);
    if (!Start(true,true))
        return false;
    Until(First-1);
    const int32 At = G.Army[0].Cell;
    for (int32 I = 0; I < 4; ++I)
        if (!G.GMSpawn(0,At,Guard,false).IsEmpty())
            return false;
    G.Step();
    TestTrue(TEXT("RTS teleport keeps the caster tile when five allies still fit"), G.Teleports.Num() == 1 &&
        G.Army[1].Cell == At && G.Tiles[At].Count[0] == 6);
    if (!Start(true,true))
        return false;
    Until(First-1);
    G.Army[1].HP = 0;
    G.Step();
    TestTrue(TEXT("Missing ally does not retarget or stack"), G.Teleports.IsEmpty() && !G.Army[0].Mage.Marks(G.Tick));
    if (!Start(false,true))
        return false;
    G.Cards[Mage].Stars = 2;
    Until(First);
    TestTrue(TEXT("No teleport under three stars"), G.Teleports.IsEmpty() && !G.Army[0].Mage.TeleportReady);

    if (!Start(true,true))
        return false;
    G.Army[0].Mage.Stacks = Rules.MaxMarks;
    G.Army[0].Mage.Until = First + 1;
    Until(First);
    const auto& U = G.Army[0];
    TestTrue(TEXT("Five marks halve cooldown and refresh even at cap"), U.Mage.TeleportReady == 1 + 9 * BattleTime::Hz / 2 &&
        U.Mage.Marks(G.Tick) == 5 && U.Mage.Until == First + Rules.MarkTicks &&
        G.SkillCooldown(U, 30) == 14 && U.Mage.Marks(U.Mage.Until) == 0);

    for (bool Advanced : {false,true})
        for (bool WithTower : {false,true})
        {
            if (!Start(Advanced,false,true))
                return false;
            if (WithTower)
            {
                const int32 Cell = G.Army[0].Cell - 1;
                G.Tiles[Cell].Terrain = 0;
                if (!G.GMBuild(0, Cell, ESite::Tower, G.TowerRoot(3)).IsEmpty()) return false;
                G.Tiles[Cell].Cooldown = 30;
            }
            G.Step();
            if (!TestTrue(TEXT("One orb follows a normal attack"), G.Impacts.Num() == 1 &&
                G.Impacts[0].Projectile == EAttackProjectile::MageOrb && G.Impacts[0].SourceForm == G.Army[0].Form))
                return false;
            const auto& Shot = G.Impacts[0];
            TestTrue(TEXT("Orb windup and travel"), Shot.LaunchMs() == G.Tick * BattleTime::Ms + C.ImpactMs &&
                Shot.FlightMs() == 150 && !Shot.InFlight(Shot.ContactMs()));
            const FFixed Attack = G.Cards[Mage].Spec(G.Army[0].Form).Attack * (WithTower ? 1.2f : 1.f);
            TestFixedEqual(*this, TEXT("Only the tower aura boosts orb power before magic armor"), Shot.Amount,
                Attack * (Shot.Critical ? 1.5f : 1.f) - .8f * G.Cards[G.Army[1].Card].Armor(4), .001f);
        }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZMageCampTest, "ZGame.Landscape.MageCamp",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZMageCampTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load())
        return false;
    const int32 Mage = FindCard(G,1007), Ally = FindCard(G,1001), Enemy = FindCard(G,2002);
    const int32 Map = G.Maps.IndexOfByPredicate([](const FRow& Row){ return Row->GetIntegerField(TEXT("id")) == 103; });
    if (Mage < 0 || Ally < 0 || Enemy < 0 || Map < 0)
        return false;
    for (int32 Level : {1,2,3,4,5})
    {
        G.Start(Map,312);
        G.Gold[1] = G.Tick = 0;
        auto& Card = G.Cards[Mage];
        Card.Stars = FMath::Min(4, Level);
        Card.Advanced = Level == 5;
        // Exercise real camp production, with no GM form, spell cooldown or caster position overrides.
        const int32 Home = G.Rows / 2 * G.Cols + G.Cols / 2 - 3;
        auto& Camp = G.Tiles[Home];
        Camp.Site = ESite::Camp;
        Camp.Side = 0;
        Camp.Card = Mage;
        Camp.HP = Camp.MaxHP = Card.BuildingHP;
        G.Gold[0] = Card.CampUpgradePrice;
        if (Card.Advanced && !G.Upgrade(0, Home).IsEmpty())
            return false;
        Camp.Timer = Card.Spec(Camp.CampForm()).Spawn;
        G.Army.Add_GetRef(FSoldier{0, Ally, Home - 3, INDEX_NONE, 500}).Serial = 4001;
        G.Army.Add_GetRef(FSoldier{1, Enemy, Home + 1, INDEX_NONE, 15000}).Serial = 4002;
        G.Cards[Ally].Speed = G.Cards[Enemy].Speed = 0;
        G.Army[0].Cooldown = G.Army[1].Cooldown = 30;
        int32 Slots = 0, Peak = 0;
        for (int32 N = 0; N < 11 * BattleTime::Hz && G.Winner == -2; ++N)
        {
            G.Step();
            if (N == 0)
                Camp.Timer = -30; // Inspect only the first graduate.
            const auto* U = G.Army.FindByPredicate([=](const FSoldier& S) { return S.Home == Home; });
            if (!U)
                return false;
            Slots |= 1 << U->SkillSlot;
            Peak = FMath::Max(Peak, U->Mage.Marks(G.Tick));
            const bool AuraUnlocked = Card.Mage.AuraSlot > 0 && Level >= Card.Mage.AuraSlot;
            if (!TestTrue(TEXT("Aura unlocks at its own star level"), G.ArcaneAura(*U) == (AuraUnlocked ? Card.Mage.Aura : 0)))
                return false;
        }
        AddInfo(FString::Printf(TEXT("Camp level %d: slots mask %d, peak marks %d"), Level, Slots, Peak));
        TestTrue(TEXT("Camp fireball at every level"), !G.GMUsed && (Slots & (1 << 5)));
        TestEqual(TEXT("Blizzard unlock"), bool(Slots & (1 << Card.Blizzard.Slot)), Level >= Card.Blizzard.Slot);
        TestEqual(TEXT("Teleport unlock"), bool(Slots & (1 << Card.Mage.TeleportSlot)), Level >= Card.Mage.TeleportSlot);
        TestEqual(TEXT("Arcane mark unlock"), Peak > 0, Card.Mage.MarkSlot > 0 && Level >= Card.Mage.MarkSlot);
        TestEqual(TEXT("Meteor only after promotion"), bool(Slots & (1<<6)), Level == 5);
    }
    return true;
}
#endif
