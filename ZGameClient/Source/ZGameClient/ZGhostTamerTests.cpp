#include "ZBattle.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "ZGhostTamerVisual.h"
#include "ZBattleHUD.h"
#include "ZTable.h"
#include "UnrealClient.h"

using namespace ZGame;

void AZBattleHUD::CheckGhostTamerFX()
{
    if (FParse::Param(FCommandLine::Get(), TEXT("ZGhostTamerSouls")))
    {
        if (!TestStep)
        {
            const int32 Center = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
            const int32 Tamer = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
            const int32 Ghost = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2003; });
            Speed = 0;
            Accumulator = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Tick = 0;
            Game.Army.Reset();
            for (auto& Tile : Game.Tiles)
                Tile.Terrain = 0;
            if (Tamer < 0 || Ghost < 0 || !Game.GMSpawn(0, Center, Tamer, false).IsEmpty() ||
                !Game.GMSpawn(0, Center - 2, Ghost, false).IsEmpty() ||
                !Game.GMSpawn(1, Center + 2, Ghost, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer soul preview could not spawn the fixture"));
                TestStep = INDEX_NONE;
                return;
            }
            for (auto& U : Game.Army)
            {
                U.HandStars = 0;
                U.Cooldown = U.AI.NextDecision = 9999;
                U.HP = Game.MaxHP(U) * (U.Card == Tamer ? 100 : U.Side == 0 ? 9 : 10) / 100;
                U.RevealHealth(0);
            }
            Table->March.Reset();
            Table->Zoom = 1.9f;
            Table->Pan = {Table->Centers[Center].Y, Table->Centers[Center].X + 30};
        }
        const int32 Frame = TestStep++ - 12;
        if (Frame < 0) return;
        // Hold the enemy at exactly 10%, then cross the threshold. The ally stays at 9%.
        if (Frame == 15 && Game.Army.Num() == 3)
            Game.Army[2].HP = Game.MaxHP(Game.Army[2]) * 9 / 100;
        SamplePreview(Frame);
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GhostSouls-%03d.png"), Frame), true, false);
        if (Frame == 51)
        {
            if (Game.Army.Num() != 2 || Game.Army[0].GhostTamer.Souls != 1 || Game.Army[1].Side != 0)
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer soul preview expected one execution and a surviving ally"));
            }
            else
            {
                UE_LOG(LogTemp, Display, TEXT("GhostTamer soul preview complete: 1 soul, ally survived"));
            }
            TestStep = INDEX_NONE;
        }
        return;
    }

    if (FParse::Param(FCommandLine::Get(), TEXT("ZGhostTamerAttack")))
    {
        // Two normal duels at the same depth, with no counterattacks or active skills.
        const int32 OpeningTick = BattleTime::FromTenths(3);
        if (!TestStep)
        {
            const int32 Center = Game.Rows / 2 * Game.Cols + Game.Cols / 2;
            const int32 Tamer = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
            const int32 Guard = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
            if (Tamer == INDEX_NONE || Guard == INDEX_NONE)
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer attack preview missing duel cards"));
                TestStep = INDEX_NONE;
                return;
            }
            Speed = 0;
            Accumulator = 0;
            Game.Auto = Game.RedAuto = false;
            Game.GMUsed = true;
            Game.Tick = OpeningTick - 1;
            Game.Army.Reset();
            Game.Impacts.Reset();
            for (auto& Tile : Game.Tiles)
                Tile.Terrain = 0;
            for (int32 Cell : {Center - 1, Center + 1})
            {
                auto& Attacker = Game.Army.Add_GetRef(FSoldier{0, Tamer, Cell, -1, 300});
                Attacker.Serial = 100 + Game.Army.Num();
                Attacker.Form = Cell < Center ? EUnitForm::Base : EUnitForm::Advanced;
                Attacker.HandStars = 0;
                Attacker.GhostTamer.BlinkReady = Attacker.GhostTamer.DomainReady = 9999;
                auto& Target = Game.Army.Add_GetRef(FSoldier{1, Guard, Cell, -1, 300});
                Target.Serial = 100 + Game.Army.Num();
                Target.Cooldown = 9999;
            }
            // Keep both sparring pairs on the dagger line instead of scattering them at spawn.
            if (Game.RTS())
            {
                for (auto& Unit : Game.Army)
                {
                    const int32 Offset = Game.BodyRadius(Unit) + Game.GridScale * 3 / 100;
                    Unit.FeetCell = Unit.Cell;
                    Unit.Feet = Game.CenterXY(Unit.Cell) + FIntPoint(Unit.Side ? Offset : -Offset, 0);
                    Unit.PreviousFeet = Unit.Feet;
                }
            }
            Game.IndexArmy();
            Table->March.Reset();
            Table->Scenic = true;
            Table->Zoom = 2.4f;
            Table->Pan = {Table->Centers[Center].Y, Table->Centers[Center].X + 60};
        }

        const int32 Frame = TestStep++ - 12;
        if (Frame < 0)
            return;
        const int32 Ms = Frame * 20;
        while (Game.Tick < OpeningTick + Ms / BattleTime::Ms && Game.Winner == -2)
            Game.Step();
        Accumulator = (Ms % BattleTime::Ms) * .001f;
        if (Frame == 0 && (Game.Impacts.Num() != 2 || !Game.Teleports.IsEmpty() || !Game.GhostDomains.IsEmpty()))
            UE_LOG(LogTemp, Error, TEXT("GhostTamer preview expected two basic attacks at the opening tick"));
        if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
            FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GhostAttack-%03dms.png"), Ms), true, false);
        if (Ms >= 700)
            TestStep = INDEX_NONE;
        return;
    }

    if (FParse::Param(FCommandLine::Get(), TEXT("ZGhostTamerBlink")))
    {
        const int32 MidRow = Game.Rows / 2;
        const int32 MidCol = Game.Cols / 2;
        const int32 BaseFrom = (MidRow - 3) * Game.Cols + (MidCol - 1);
        const int32 BaseTo = BaseFrom + 2;
        const int32 AdvFrom = (MidRow + 3) * Game.Cols + (MidCol - 1);
        const int32 AdvTo = AdvFrom + 2;
        if (!TestStep)
        {
            Speed = 0;
            Accumulator = 0;
            Game.Auto = Game.RedAuto = false;
            Game.Tick = 0;
            Game.Programs[0].Reset();
            Game.Programs[1].Reset();
            Game.Army.Reset();
            Game.Fallen.Reset();
            Game.GhostDomains.Reset();
            Game.GhostAbsorbs.Reset();
            Game.Teleports.Reset();
            Game.Impacts.Reset();
            for (int32 Cell : Game.Castle)
                Game.Tiles[Cell].Cooldown = 30;
            for (auto& Tile : Game.Tiles)
                Tile.Terrain = 0;

            const int32 TamerIdx = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
            const int32 GuardIdx = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
            if (TamerIdx < 0 || GuardIdx < 0 ||
                !Game.Tiles.IsValidIndex(BaseFrom) || !Game.Tiles.IsValidIndex(BaseTo) ||
                !Game.Tiles.IsValidIndex(AdvFrom) || !Game.Tiles.IsValidIndex(AdvTo) ||
                Game.Distance(BaseFrom, BaseTo) != 2 || Game.Distance(AdvFrom, AdvTo) != 2)
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer blink preview failed to resolve valid cells"));
                TestStep = INDEX_NONE;
                return;
            }
            Game.Cards[TamerIdx].Stars = 4;
            Game.Cards[TamerIdx].Speed = Game.Cards[TamerIdx].AdvancedSpec.Speed = 0;
            Game.Cards[GuardIdx].Speed = 0;
            Game.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{1, 1}, {4}}});
            Game.Programs[1].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{4}}});

            if (!Game.GMSpawn(0, BaseFrom, TamerIdx, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer blink preview failed to spawn base GhostTamer"));
                TestStep = INDEX_NONE;
                return;
            }
            {
                auto& U = Game.Army.Last();
                U.HandStars = 4;
                U.Cooldown = 9999;
                U.AI.NextDecision = 1;
            }
            if (!Game.GMSpawn(1, BaseTo, GuardIdx, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer blink preview failed to spawn base target Guard"));
                TestStep = INDEX_NONE;
                return;
            }
            {
                auto& V = Game.Army.Last();
                V.HP = 2000;
                V.Cooldown = 9999;
            }
            if (!Game.GMSpawn(0, AdvFrom, TamerIdx, true).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer blink preview failed to spawn advanced GhostTamer"));
                TestStep = INDEX_NONE;
                return;
            }
            {
                auto& U = Game.Army.Last();
                U.HandStars = 4;
                U.Cooldown = 9999;
                U.AI.NextDecision = 1;
            }
            if (!Game.GMSpawn(1, AdvTo, GuardIdx, false).IsEmpty())
            {
                UE_LOG(LogTemp, Error, TEXT("GhostTamer blink preview failed to spawn advanced target Guard"));
                TestStep = INDEX_NONE;
                return;
            }
            {
                auto& V = Game.Army.Last();
                V.HP = 2000;
                V.Cooldown = 9999;
            }

            Table->March.Reset();
            Table->Scenic = true;
            Table->Zoom = 1.65f;
            const FVector Focus = (Table->Centers[BaseFrom] + Table->Centers[BaseTo] +
                                   Table->Centers[AdvFrom] + Table->Centers[AdvTo]) * .25;
            Table->Pan = {Focus.Y, Focus.X + 25};
        }

        const int32 Frame = TestStep++ - 12;
        if (Frame < 0)
            return;
        if (Frame == 0)
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(TEXT("GhostBlink-Pre.png"), true, false);
            return;
        }
        if (Frame <= 29)
        {
            const int32 Ms = (Frame - 1) * 20;
            const int32 TargetTick = 1 + Ms / BattleTime::Ms;
            while (Game.Tick < TargetTick && Game.Winner == -2)
                Game.Step();
            Accumulator = (Ms % BattleTime::Ms) * 0.001f;
            if (Frame == 1)
            {
                const auto HasBlink = [&](int32 From, int32 To)
                {
                    return Game.Teleports.ContainsByPredicate([&](const FTeleport& Warp)
                    {
                        return Warp.BlinkSlot >= 0 && Warp.From == From && Warp.To == To && Warp.Tick == 1;
                    });
                };
                if (Game.Teleports.Num() != 2 || !HasBlink(BaseFrom, BaseTo) || !HasBlink(AdvFrom, AdvTo))
                {
                    UE_LOG(LogTemp, Error, TEXT("GhostTamer blink expected base and advanced teleports at Tick 1"));
                }
                else
                {
                    UE_LOG(LogTemp, Display, TEXT("GhostTamer blink routes verified: base %d->%d, advanced %d->%d"),
                           BaseFrom, BaseTo, AdvFrom, AdvTo);
                }
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GhostBlink-%03dms.png"), Ms), true, false);
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("GhostTamer blink preview complete"));
        TestStep = INDEX_NONE;
        return;
    }

    const bool Sequence = FParse::Param(FCommandLine::Get(), TEXT("ZDomainSequence"));
    if (!TestStep)
    {
        const int32 Center = (Game.Rows / 2) * Game.Cols + Game.Cols / 2;
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Programs[0].Reset();
        Game.Programs[1].Reset();
        Game.Tick = 0;
        Game.Army.Reset();
        Game.Fallen.Reset();
        Game.GhostDomains.Reset();
        Game.GhostAbsorbs.Reset();
        for (int32 Cell : Game.Castle)
            Game.Tiles[Cell].Cooldown = 30;
        for (auto& Tile : Game.Tiles)
            Tile.Terrain = 0;

        const int32 TamerIdx = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2013; });
        const int32 GuardIdx = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
        const int32 ArcherIdx = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1003; });
        if (TamerIdx < 0 || GuardIdx < 0 || ArcherIdx < 0 ||
            !Game.GMSpawn(0, Center, TamerIdx, true).IsEmpty())
        {
            UE_LOG(LogTemp, Error, TEXT("GhostTamer preview failed to spawn 半神御鬼者"));
            TestStep = INDEX_NONE;
            return;
        }
        Game.Cards[TamerIdx].Stars = 4;
        Game.Cards[TamerIdx].Advanced = true;
        Game.Cards[TamerIdx].Speed = Game.Cards[TamerIdx].AdvancedSpec.Speed = 0;
        Game.Cards[GuardIdx].Speed = Game.Cards[GuardIdx].AdvancedSpec.Speed = 0;
        Game.Cards[ArcherIdx].Speed = Game.Cards[ArcherIdx].AdvancedSpec.Speed = 0;
        auto& Caster = Game.Army[0];
        Caster.HandStars = 4;
        Caster.Cooldown = 9999;
        Caster.GhostTamer.BlinkReady = 9999;
        Caster.GhostTamer.Souls = 3;
        Caster.GhostTamer.JobCounts[1] = 1; // Warrior (slow)
        Caster.GhostTamer.JobCounts[2] = 1; // Assassin (+1 domain radius -> 3)
        Caster.GhostTamer.JobCounts[5] = 1; // Healer (heal reduce)
        Caster.GhostTamer.RankCounts[3] = 1;
        Caster.GhostTamer.RankCounts[4] = 2;

        // Place nearby units inside the domain (offset away from the caster's center black hole).
        const int32 RightCell = Center + 2;
        const int32 LeftCell = Center - 2;
        const int32 BackCell = Center - Game.Cols + 1;
        if (Game.Tiles.IsValidIndex(RightCell) && Game.GMSpawn(1, RightCell, GuardIdx, false).IsEmpty())
            Game.Army.Last().Cooldown = 9999;
        if (Game.Tiles.IsValidIndex(LeftCell) && Game.GMSpawn(0, LeftCell, ArcherIdx, false).IsEmpty())
            Game.Army.Last().Cooldown = 9999;
        if (Game.Tiles.IsValidIndex(BackCell) && Game.GMSpawn(1, BackCell, ArcherIdx, false).IsEmpty())
            Game.Army.Last().Cooldown = 9999;

        const auto& AdvR = Game.Cards[TamerIdx].AdvancedSpec.GhostTamer;
        Game.GhostDomains.Add({Caster.Serial, Caster.Side, Caster.Cell, Game.GhostDomainRadius(Caster),
                               0, AdvR.DomainDuration, FFixed::Percent(10), FFixed::Percent(20), Caster.Slot});
        Caster.PlaySkill(FGhostTamerRules::Domain, 0);

        Table->March.Reset();
        Table->Scenic = true;
        Table->Zoom = Mobile ? 0.95f : 1.05f;
        const auto Mid = Table->Centers[Center];
        Table->Pan = {Mid.Y, Mid.X + 20};
    }

    const int32 Frame = TestStep++ - 12;
    SamplePreview(Frame);
    if (Frame == 80 && !Game.GhostDomains.IsEmpty())
    {
        // Trigger a fade-out snapshot cleanly right before exit (Hz=20 -> 5 ticks = 250 ms left < 460 ms fade).
        Game.GhostDomains[0].End = Game.Tick + 5;
    }
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")))
    {
        if (Sequence)
        {
            if (Frame <= 84 && (Frame % 2 == 0))
                FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("GhostDomainSeq-%03d.png"), Frame), true, false);
        }
        else if (Frame == 2 || Frame == 6 || Frame == 12 || Frame == 20 || Frame == 38 || Frame == 68 || Frame == 82)
        {
            const FString Name = Frame == 82
                ? TEXT("GhostDomain-Fade.png")
                : FString::Printf(TEXT("GhostDomain-%03d.png"), Frame);
            FScreenshotRequest::RequestScreenshot(Name, true, false);
        }
    }
    if (Frame >= 85)
    {
        UE_LOG(LogTemp, Display, TEXT("GhostTamer domain preview complete. Sequence %d"), Sequence);
        TestStep = INDEX_NONE;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZGhostTamerSkillsTest, "ZGame.Landscape.GhostTamer.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZGhostTamerSkillsTest::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Battle loads"), G.Load()))
        return false;

    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Tamer = Find(2013), Guard = Find(1001), Archer = Find(1003), Monk = Find(1004),
                Knight = Find(1006), Mage = Find(1007), Ghost = Find(2003), Angel = Find(1008),
                Skeleton = Find(2001), Vampire = Find(2005);
    if (!TestTrue(TEXT("All fixture cards exist"),
                  Tamer >= 0 && Guard >= 0 && Archer >= 0 && Monk >= 0 &&
                  Knight >= 0 && Mage >= 0 && Ghost >= 0 && Angel >= 0 && Skeleton >= 0 && Vampire >= 0))
        return false;

    auto& Card = G.Cards[Tamer];
    const auto& BaseR = Card.GhostTamer;
    const auto& AdvR = Card.AdvancedSpec.GhostTamer;

    // Config and cast modes.
    TestTrue(TEXT("Base GhostTamer rules loaded"),
             BaseR.Enabled() && !BaseR.HasDomain() && BaseR.AbsorbRadius == 1 &&
             BaseR.BlinkSlot == 1 && BaseR.BlinkActive && BaseR.BlinkRange == 3 &&
             BaseR.LifeSlot == 2 && BaseR.KillSlot == 3 && BaseR.EnhanceSlot == 4 &&
             BaseR.HPPercent == 10 && BaseR.DrainPercent == 1 && BaseR.ExecutePercent == 10 &&
             BaseR.BlinkPower == FFixed(1.2) && BaseR.BlinkCD == BattleTime::FromSeconds(6) &&
             BaseR.RegenPercent == 2 && BaseR.CDReducePercent == 10 &&
             BaseR.AttackPercent == 10 && BaseR.CritPercent == 10 && BaseR.AttackSpeedPercent == 10 &&
             BaseR.StarEnhance == 5 && BaseR.RankEnhance[0] == 10 && BaseR.RankEnhance[1] == 20 &&
             BaseR.RankEnhance[2] == 30 && BaseR.RankEnhance[3] == 40);
    TestTrue(TEXT("Advanced GhostTamer domain rules loaded"),
             AdvR.Enabled() && AdvR.HasDomain() && AdvR.DomainActive && AdvR.ExecutePercent == 10 &&
             AdvR.DomainBaseRadius == 2 && AdvR.DomainRangePerSoul == 1 &&
             AdvR.DomainSlowPercent == 10 && AdvR.DomainHealReducePercent == 20 &&
             AdvR.DomainCD == BattleTime::FromSeconds(30) &&
             AdvR.DomainDuration == BattleTime::FromSeconds(10));
    TestTrue(TEXT("UsesPromotion includes GhostTamer"), Card.UsesPromotion());
    TestEqual(TEXT("Blink unavailable at 0 stars"), Card.CastMode(1, 0), ECastMode::Unavailable);
    TestEqual(TEXT("Blink AI at 1 star"), Card.CastMode(1, 1), ECastMode::AI);
    TestEqual(TEXT("Domain unavailable on base"), Card.CastMode(6, 4), ECastMode::Unavailable);
    TestEqual(TEXT("Domain AI on advanced"), Card.AdvancedSpec.CastMode(6, 4), ECastMode::AI);
    TestEqual(TEXT("Passives unavailable as casts"), Card.CastMode(2, 4), ECastMode::Unavailable);
    {
        const auto& Stats = G.Data->GetArrayField(TEXT("units"))[Tamer]->AsObject()->GetObjectField(TEXT("advStats"));
        auto Old = MakeShared<FJsonObject>();
        Old->Values = Stats->GetObjectField(TEXT("ghostTamer"))->Values;
        Old->RemoveField(TEXT("executePercent"));
        Old->RemoveField(TEXT("domainRangePerSoul"));
        Old->SetNumberField(TEXT("domainRangePerCorpse"), 1);
        FRow Row = MakeShared<FJsonObject>();
        Row->SetObjectField(TEXT("ghostTamer"), Old);
        FGhostTamerRules Saved;
        TestTrue(TEXT("Legacy 3074 data only loads from an archive"),
            !Saved.Load(Row, true, false) && Saved.Load(Row, true, true) &&
            Saved.ExecutePercent == 0 && Saved.DomainRangePerSoul == 1);
    }

    int32 Center = 0;
    auto PickCellAtDistance = [&](int32 Origin, int32 Dist, int32 SkipCell = INDEX_NONE) -> int32
    {
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
        {
            if (I == SkipCell || G.Tiles[I].Site != ESite::Empty || G.Tiles[I].Terrain != 0)
                continue;
            if (G.Distance(Origin, I) == Dist)
                return I;
        }
        return INDEX_NONE;
    };
    auto Reset = [&](int32 Stars, bool Advanced = false, bool CustomProgram = true)
    {
        G.Start(G.MapFor(false), 2013);
        G.Tick = 0;
        G.RedAuto = G.Auto = false;
        Center = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& Tile : G.Tiles)
            Tile.Terrain = 0;
        for (int32 Side : {0, 1})
        {
            G.Tiles[G.Castle[Side]].Cooldown = 30;
            G.Programs[Side].Reset();
            G.Programs[Side].Add(1001).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            G.Programs[Side].Add(1003).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            G.Programs[Side].Add(1004).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            G.Programs[Side].Add(1006).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            G.Programs[Side].Add(1007).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
            G.Programs[Side].Add(2003).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
        }
        Card.Stars = Stars;
        Card.Advanced = Advanced;
        Card.Speed = Card.AdvancedSpec.Speed = 0;
        Card.Crit = Card.AdvancedSpec.Crit = 0;
        G.Cards[Guard].Speed = 0;
        G.Cards[Guard].Defense = 10;
        if (CustomProgram)
            G.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{4}}});
    };
    auto Spawn = [&](int32 CardIdx, int32 Side, int32 Cell, bool Advanced = false, int32 HandStars = 0) -> FSoldier&
    {
        TestTrue(TEXT("Fixture spawn"), G.GMSpawn(Side, Cell, CardIdx, Advanced).IsEmpty());
        auto& U = G.Army.Last();
        U.HandStars = HandStars;
        U.HP = G.MaxHP(U);
        U.Cooldown = 30;
        return U;
    };
    auto AddCorpse = [&](int32 CardIdx, int32 Side, int32 Cell, int32 HandStars = 0, EUnitForm Form = EUnitForm::Base, int32 ReservedBy = INDEX_NONE)
    {
        FFallenUnit F;
        F.Side = Side;
        F.Card = CardIdx;
        F.Cell = Cell;
        F.Home = INDEX_NONE;
        F.Form = Form;
        F.ReservedBy = ReservedBy;
        F.HandStars = HandStars;
        F.Serial = 9000 + G.Fallen.Num();
        G.Fallen.Add(F);
    };
    auto Advance = [&](int32 N) { for (int32 I = 0; I < N; ++I) G.Step(); };

    // 1) 3074: Absorb enemy & ally corpses within 2 hexes, ignore 3+ and reserved, scale HP proportionally, non-lethal drain.
    {
        Reset(0, false);
        auto& U = Spawn(Tamer, 0, Center, false, 0);
        const FFixed BaseMax = G.MaxHP(U);
        U.HP = BaseMax / 2; // 50% HP
        const int32 Dist1 = PickCellAtDistance(Center, 1);
        const int32 Dist2 = PickCellAtDistance(Center, 2);
        AddCorpse(Guard, 1, Center, 0);          // enemy, dist 0
        AddCorpse(Archer, 0, Dist1, 0);          // ally, dist 1
        AddCorpse(Guard, 1, Dist2, 0);           // out of range, dist 2
        AddCorpse(Guard, 1, Center, 0, EUnitForm::Base, 555); // reserved
        const uint32 BeforeHash = G.StateHash();
        G.Step();
        TestEqual(TEXT("3074 absorbs 2 unreserved corpses in range"), G.Army[0].GhostTamer.Souls, 2);
        TestEqual(TEXT("3074 leaves distant and reserved corpses"), G.Fallen.Num(), 2);
        TestEqual(TEXT("3074 spawns 2 absorb soul cues"), G.GhostAbsorbs.Num(), 2);
        const FFixed NewMax = G.MaxHP(G.Army[0]);
        TestFixedEqual(*this, TEXT("3074 +10% max HP per corpse"), NewMax, BaseMax * FFixed(1.2), .001f);
        TestFixedEqual(*this, TEXT("3074 scales current HP proportionally"), G.Army[0].HP, NewMax / 2, .001f);
        TestNotEqual(TEXT("StateHash tracks GhostTamer state"), G.StateHash(), BeforeHash);

        // Self-drain after 1 second ignores shield/ward and leaves at least 1 HP.
        G.Army[0].HP = 3;
        G.Army[0].Ward = {500, 500, 500};
        G.Army[0].ShieldUntil = 500;
        Advance(BattleTime::Hz - 1);
        TestEqual(TEXT("3074 drain waits until full 1 second"), G.Army[0].HP, FFixed(3));
        G.Step();
        TestEqual(TEXT("3074 drain ignores ward/shield and clamps to 1 HP"), G.Army[0].HP, FFixed(1));
        TestTrue(TEXT("3074 drain emits Decay impact"),
                 G.Impacts.ContainsByPredicate([&](const FImpact& E) { return E.Target == G.Army[0].Serial && E.Decay; }));
        TestEqual(TEXT("3074 never kills caster"), G.Army.Num(), 1);
    }

    // 2) 3074: Full HP stays full when absorbing; multiple tamers compete by distance then serial.
    {
        Reset(0, false);
        const int32 CellA = Center;
        const int32 CellB = PickCellAtDistance(Center, 1);
        const int32 CorpseCell = PickCellAtDistance(Center, 1, CellB);
        const int32 FirstSerial = Spawn(Tamer, 0, CellA).Serial;
        const int32 SecondSerial = Spawn(Tamer, 0, CellB).Serial;
        AddCorpse(Guard, 1, CorpseCell, 0);
        G.Step();
        const int32 WinnerSerial = G.Distance(CellB, CorpseCell) < G.Distance(CellA, CorpseCell)
            ? SecondSerial : FirstSerial;
        const FSoldier* W = G.Soldier(WinnerSerial);
        TestTrue(TEXT("Closer/smaller-serial tamer absorbs corpse"), W && W->GhostTamer.Souls == 1);
        TestTrue(TEXT("Full HP stays full after max HP increase"), W && W->HP == G.MaxHP(*W));
    }

    // 3074: equality is safe. Enemy-only execution ignores ward and physical immunity, but respects invincibility.
    {
        Reset(0);
        Spawn(Tamer, 0, Center);
        const int32 Edge = PickCellAtDistance(Center, 1);
        auto& Target = Spawn(Ghost, 1, Edge);
        const int32 Serial = Target.Serial;
        Target.HP = G.MaxHP(Target) / 10;
        Target.Ward = {500, 500, 500};
        Spawn(Ghost, 0, Center).HP = 1;
        Spawn(Vampire, 1, Center).HP = 1;
        Spawn(Guard, 1, Center).HP = 1;
        Spawn(Skeleton, 1, PickCellAtDistance(Center, 3)).HP = 1;
        auto& Invincible = Spawn(Skeleton, 1, Edge);
        Invincible.HP = 1;
        Invincible.ShieldUntil = 3;
        G.Step();
        TestEqual(TEXT("3074 spares allies, 10%, epic, living, distant and invincible targets"), G.Army.Num(), 7);
        if (G.Army.Num() != 7) return false;
        G.Army[1].HP -= FFixed::FromRaw(1);
        G.Step();
        TestTrue(TEXT("3074 executes a rare enemy on an adjacent tile without holy light or damage numbers"),
            !G.Soldier(Serial) && G.Kills[0] == 1 && G.Fallen.IsEmpty() &&
            G.Impacts.ContainsByPredicate([&](const FImpact& E) { return E.Target == Serial &&
                E.MageHit == EMageHit::GhostExecution && E.InstantDeath && !E.Smite && !E.HasDamageNumber(); }));
        TestTrue(TEXT("3074 one soul per execution, including job and rank"),
            G.GhostAbsorbs.Num() == 1 && G.Army[0].GhostTamer.Souls == 1 &&
            G.Army[0].GhostTamer.JobCounts[2] == 1 && G.Army[0].GhostTamer.RankCounts[2] == 1);
        G.Step();
        TestTrue(TEXT("3074 executes common undead when invincibility expires"),
            G.Kills[0] == 2 && G.Army[0].GhostTamer.Souls == 2 && G.Army[0].GhostTamer.JobCounts[1] == 1);
    }

    // A nonlethal blink brings the victim below the threshold during the step.
    {
        Reset(1, false, false);
        G.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{1, 1}, {4}}});
        Spawn(Tamer, 0, Center, false, 1);
        auto& T = Spawn(Skeleton, 1, PickCellAtDistance(Center, 2));
        T.HP = G.EffectiveAttack(G.Army[0]) * BaseR.BlinkPower - G.Armor(T) + 2;
        G.Step();
        TestTrue(TEXT("3075 followed by 3074 in the same step, only one kill and one soul"),
            G.Army.Num() == 1 && G.Kills[0] == 1 && G.Army[0].GhostTamer.Souls == 1 &&
            G.Impacts.ContainsByPredicate([](const FImpact& E) { return E.MageHit == EMageHit::GhostBlink; }) &&
            G.Impacts.ContainsByPredicate([](const FImpact& E) { return E.MageHit == EMageHit::GhostExecution; }));
    }

    // The same tamer can leave the death's radius before end-of-step cleanup.
    {
        Reset(1, false, false);
        G.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{1, 1}, {4}}});
        Spawn(Tamer, 0, Center, false, 1);
        Spawn(Ghost, 1, Center - 1).HP = 1;
        Spawn(Guard, 1, Center + 2);
        G.Step();
        TestTrue(TEXT("3074 uses position at death even if 3075 immediately blinks out of range"),
            G.Army[0].Cell == Center + 2 && G.Army[0].GhostTamer.Souls == 1 && G.GhostAbsorbs.Num() == 1);
    }

    // Ordinary allied and enemy deaths, including raised soldiers, feed every nearby tamer once.
    {
        Reset(4, true);
        Spawn(Tamer, 0, Center, true, 4);
        Spawn(Tamer, 0, Center);
        const int32 Edge = PickCellAtDistance(Center, 1);
        Spawn(Ghost, 0, Edge, false, 2).HP = 0;
        Spawn(Vampire, 1, Center).HP = 0;
        auto& Raised = Spawn(Mage, 1, Edge);
        Raised.RaisedAt = 0;
        Raised.HP = 0;
        Spawn(Skeleton, 0, PickCellAtDistance(Center, 3)).HP = 0;
        Spawn(Skeleton, 1, Center).ExpiresAt = 1;
        auto& Sacrifice = Spawn(Skeleton, 0, Center);
        Sacrifice.HP = 0;
        Sacrifice.Consumed = true;
        G.Step();
        const auto S = G.GhostTamerSummary(G.Army[0]);
        // Two-star rare ghost (30%), epic vampire (30%) and legendary mage (40%).
        TestTrue(TEXT("3074 actual deaths only, no tombstone or duplicate soul on raised death"),
            S.Souls == 3 && G.Army[1].GhostTamer.Souls == 3 && G.Fallen.IsEmpty() && G.GhostAbsorbs.Num() == 6);
        TestTrue(TEXT("3076-3079 use soul jobs, stars and ranks, including a raised mage"),
            S.EnhanceBonusPercent == 100 && S.DomainRadius == 4 && S.DomainSlowPercent == 10 &&
            S.HPBonusPercent == 60 && S.DrainPercent == 3 && S.AttackBonusPercent == 20 &&
            S.CritBonusPercent == 20 && S.CDReducePercent == 20);
        G.Step();
        TestEqual(TEXT("3074 does not recollect the same death"), G.Army[0].GhostTamer.Souls, 3);
    }

    {
        Reset(0);
        G.ReplayRules = EReplayRules::Hand130Building67;
        Spawn(Tamer, 0, Center);
        Spawn(Ghost, 1, Center).HP = 1;
        Spawn(Skeleton, 1, Center).HP = 0;
        AddCorpse(Guard, 1, Center);
        G.Step();
        TestTrue(TEXT("130/67 keeps corpse-only behavior"), G.Army.Num() == 2 && G.Army[0].GhostTamer.Souls == 1);
    }

    // 3) 3075: AI active blink within 3 tiles, ignores physical-immune & invincible, deals typed attack*1.2 minus armor.
    {
        Reset(1, false, false);
        G.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{1, 1}, {4}}});
        const int32 Dest = PickCellAtDistance(Center, 3);
        Spawn(Tamer, 0, Center, false, 1);
        Spawn(Ghost, 1, Dest, false, 0); // physical immune -> ignored
        G.Step();
        TestEqual(TEXT("3075 ignores physical immune ghost"), G.Army[0].Cell, Center);
        TestEqual(TEXT("3075 does not spend cooldown without valid target"), G.Army[0].GhostTamer.BlinkReady, 0);

        G.Army[1].HP = 0;
        G.Step(); // remove ghost
        Spawn(Guard, 1, Dest, false, 0);
        G.Army[1].HP = 500;
        G.Army[0].AI.NextDecision = INDEX_NONE;
        const FFixed Expected = G.EffectiveAttack(G.Army[0]) * BaseR.BlinkPower - G.Armor(G.Army[1]);
        G.Step();
        TestTrue(TEXT("3075 teleports to target and deals damage"),
                 G.Army[0].Cell == Dest &&
                 FixedNear(G.Army[1].HP, FFixed(500) - Expected, .01f) &&
                 G.Army[0].GhostTamer.BlinkReady == G.Tick + BaseR.BlinkCD &&
                 G.Teleports.ContainsByPredicate([&](const FTeleport& T) { return T.Target == G.Army[0].Serial && T.BlinkSlot >= 0; }) &&
                 G.Impacts.ContainsByPredicate([&](const FImpact& E) { return E.MageHit == EMageHit::GhostBlink; }));
    }

    // 4) 3076: Healer corpse regenerates 2%/s after drain (blocked by curse 110); Mage corpse reduces CD (capped at 80%).
    {
        Reset(2, false);
        auto& U = Spawn(Tamer, 0, Center, false, 2);
        AddCorpse(Monk, 1, Center, 0); // job 5
        AddCorpse(Mage, 1, Center, 0); // job 4
        G.Step(); // absorbs both (2 corpses -> drain 2%/s, regen 2%/s)
        const FFixed MaxLife = G.MaxHP(G.Army[0]);
        G.Army[0].HP = MaxLife / 2;
        Advance(BattleTime::Hz);
        TestFixedEqual(*this, TEXT("3076 healer regen offsets 3074 drain"), G.Army[0].HP, MaxLife / 2, .05f);

        // Curse 110 blocks 3076 regen while drain still runs.
        G.Army[0].NoHealUntil = G.Tick + 50;
        const FFixed BeforeCurse = G.Army[0].HP;
        Advance(BattleTime::Hz);
        TestTrue(TEXT("Curse 110 blocks 3076 regen while drain persists"), G.Army[0].HP < BeforeCurse);

        // Mage corpse reduces cooldown by 10%.
        TestEqual(TEXT("3076 mage corpse reduces cooldown by 10%"),
                  G.SkillCooldown(G.Army[0], BattleTime::FromSeconds(10), 1), BattleTime::FromSeconds(9));

        // 80% cap with 10 mage corpses.
        for (int32 I = 0; I < 9; ++I)
            AddCorpse(Mage, 1, Center, 0);
        G.Step();
        TestEqual(TEXT("3076 cooldown reduction caps at 80%"),
                  G.SkillCooldown(G.Army[0], BattleTime::FromSeconds(10), 1), BattleTime::FromSeconds(2));
    }

    // 5) 3077: Warrior +10% atk, Assassin +10% crit, Cavalry +10% atk speed (gated at 3 stars).
    {
        Reset(2, false);
        Spawn(Tamer, 0, Center, false, 2);
        const FFixed BaseAtk = G.EffectiveAttack(G.Army[0]);
        const FFixed BaseCrit = G.CritChance(G.Army[0]);
        const FFixed BaseRate = G.AttackRate(G.Army[0]);
        AddCorpse(Guard, 1, Center, 0);  // warrior
        AddCorpse(Archer, 1, Center, 0); // assassin
        AddCorpse(Knight, 1, Center, 0); // cavalry
        G.Step();
        TestFixedEqual(*this, TEXT("3077 locked at 2 stars (atk)"), G.EffectiveAttack(G.Army[0]), BaseAtk, .001f);
        TestFixedEqual(*this, TEXT("3077 locked at 2 stars (crit)"), G.CritChance(G.Army[0]), BaseCrit, .001f);
        TestFixedEqual(*this, TEXT("3077 locked at 2 stars (atk speed)"), G.AttackRate(G.Army[0]), BaseRate, .001f);

        G.Army[0].HandStars = 3;
        TestFixedEqual(*this, TEXT("3077 warrior +10% atk"), G.EffectiveAttack(G.Army[0]), BaseAtk * FFixed(1.1), .01f);
        TestFixedEqual(*this, TEXT("3077 assassin +10pp crit"), G.CritChance(G.Army[0]), BaseCrit + FFixed(0.1), .001f);
        TestFixedEqual(*this, TEXT("3077 cavalry +10% atk speed"), G.AttackRate(G.Army[0]), BaseRate * FFixed(1.1), .001f);
    }

    // 6) 3078: Unified enhancement across all corpses (stars*5% + rank 10/20/30/40%), scales positive buffs only, NOT drain.
    {
        Reset(4, false);
        Spawn(Tamer, 0, Center, false, 4);
        const FFixed RawHP = Card.MaxHP(4);
        const FFixed RawAtk = Card.AttackPower(4);
        const FFixed RawCrit = Card.CritChance(4);
        // 1 common 2-star warrior (10+10=20%) + 1 legendary 4-star angel/healer (40+20=60%) -> total +80% => mul 1.8
        AddCorpse(Guard, 1, Center, 2); // common rank 1, 2 stars
        AddCorpse(Angel, 1, Center, 4); // legend rank 4, 4 stars, job 5 healer
        G.Step();
        TestFixedEqual(*this, TEXT("3078 total enhance bonus = 80%"), G.Army[0].GhostTamer.EnhanceBonus, FFixed(0.8), .001f);
        // 2 corpses -> base +20% HP, enhanced *1.8 => +36% HP
        TestFixedEqual(*this, TEXT("3078 amplifies 3074 HP bonus"), G.MaxHP(G.Army[0]), RawHP * FFixed(1.36), .05f);
        // 1 warrior -> base +10% atk, enhanced *1.8 => +18% atk
        TestFixedEqual(*this, TEXT("3078 amplifies 3077 attack bonus"), G.EffectiveAttack(G.Army[0]), RawAtk * FFixed(1.18), .05f);
        TestFixedEqual(*this, TEXT("3078 leaves crit unchanged without assassin"), G.CritChance(G.Army[0]), RawCrit, .001f);
        // Verify drain is NOT amplified by 3078: 2 corpses * 1% = 2% of CurMax (while regen IS amplified: 2%*1.8 = 3.6%).
        // Start at 50% HP so net change over 1 second = +1.6% * CurMax.
        const FFixed CurMax = G.MaxHP(G.Army[0]);
        G.Army[0].HP = CurMax / 2;
        Advance(BattleTime::Hz);
        TestFixedEqual(*this, TEXT("3078 amplifies regen (3.6%) but NOT drain (2%)"),
                       G.Army[0].HP, CurMax / 2 + CurMax * FFixed(0.016), .08f);
    }

    // 7) 3079: Advanced domain radius, fixed anchor after caster moves/dies, infinite blink in domain, enemy slow & heal-reduce, leave clears, recast replaces.
    {
        Reset(4, true, false);
        const FFixed OldGuardHP = G.Cards[Guard].HP;
        G.Cards[Guard].HP = 1000;
        G.Programs[0].Add(2013).Rules.Add({1, {2}, {}, {}, {}, {{1, 6}, {1, 1}, {4}}});
        const int32 FarCell = PickCellAtDistance(Center, 4);
        Spawn(Tamer, 0, Center, true, 4);
        // Add: 2 assassin/mage corpses (radius 2 + 2 = 4), 2 warrior corpses (slow 20%), 2 healer corpses (heal reduce 40%).
        AddCorpse(Archer, 1, Center, 0);
        AddCorpse(Mage, 1, Center, 0);
        AddCorpse(Guard, 1, Center, 0);
        AddCorpse(Knight, 1, Center, 0);
        AddCorpse(Monk, 1, Center, 0);
        AddCorpse(Angel, 1, Center, 0);
        auto& Enemy = Spawn(Guard, 1, FarCell, false, 0);
        Enemy.HP = 100;
        const FFixed BaseEnemyMove = G.MoveRate(Enemy);
        const FFixed BaseEnemyRate = G.AttackRate(Enemy);
        G.Step(); // absorb corpses + cast domain (radius 4 covers FarCell!)
        TestEqual(TEXT("3079 expands radius by assassin+mage corpses"), G.GhostDomains.Num(), 1);
        TestEqual(TEXT("3079 radius = 2 + 2 = 4"), G.GhostDomains[0].Radius, 4);
        TestEqual(TEXT("3079 anchored at cast cell"), G.GhostDomains[0].Cell, Center);
        const int32 DomainEnd = G.GhostDomains[0].End;
        const int32 ExpectedCD = G.SkillCooldown(G.Army[0], AdvR.DomainCD, 6);
        TestEqual(TEXT("3079 cooldown reduced by mage corpse"), G.Army[0].GhostTamer.DomainReady, G.Tick + ExpectedCD);

        // Debuffs apply only to enemy inside domain.
        TestFixedEqual(*this, TEXT("3079 slows enemy move speed by 20%"), G.MoveRate(G.Army[1]), BaseEnemyMove * FFixed(0.8), .001f);
        TestFixedEqual(*this, TEXT("3079 slows enemy attack rate by 20%"), G.AttackRate(G.Army[1]), BaseEnemyRate * FFixed(0.8), .001f);
        const FFixed AllyBeforeHeal = G.Army[0].HP;
        G.Heal(G.Army[0], 50, false);
        TestFixedEqual(*this, TEXT("3079 does not reduce ally healing"), G.Army[0].HP, FMath::Min(G.MaxHP(G.Army[0]), AllyBeforeHeal + 50), .05f);
        const FFixed EnemyBeforeHeal = G.Army[1].HP;
        G.Heal(G.Army[1], 100, false);
        TestFixedEqual(*this, TEXT("3079 reduces enemy healing by 40%"), G.Army[1].HP, EnemyBeforeHeal + 60, .05f);

        // Commander heal spell also respects domain heal reduction.
        const FFixed EnemyBeforeCastHeal = G.Army[1].HP;
        const FFixed HealPct = G.Skills[1]->GetArrayField(TEXT("effects"))[0]->AsObject()->GetNumberField(TEXT("value"));
        const FFixed ExpectedCastHeal = G.MaxHP(G.Army[1]) * HealPct / 100 * FFixed(0.6);
        G.Cast(1, 1);
        TestFixedEqual(*this, TEXT("Commander heal respects 3079 heal reduction"),
                       G.Army[1].HP, EnemyBeforeCastHeal + ExpectedCastHeal, .1f);

        // 3075 blinks across the entire domain regardless of 3-tile limit!
        TestTrue(TEXT("3079 allows 3075 blink across 4 hexes"), G.GhostTamerBlinkTarget(G.Army[0], G.Army[1]));
        Advance(BattleTime::DecisionPeriod);
        TestEqual(TEXT("3075 actually blinked to dist 4 target inside domain"), G.Army[0].Cell, FarCell);
        G.Cards[Guard].HP = OldGuardHP;

        // Domain persists after caster dies.
        G.Army[0].HP = 0;
        G.Step();
        TestTrue(TEXT("3079 persists after caster death"), G.GhostDomains.Num() == 1 && G.GhostDomains[0].End == DomainEnd);

        // Domain expires on schedule and enemy recovers stats.
        while (G.Tick < DomainEnd) G.Step();
        TestTrue(TEXT("3079 expires cleanly"), G.GhostDomains.IsEmpty());
        TestFixedEqual(*this, TEXT("Enemy move speed restores after expiry"), G.MoveRate(G.Army[0]), BaseEnemyMove, .001f);
        TestFixedEqual(*this, TEXT("Enemy attack rate restores after expiry"), G.AttackRate(G.Army[0]), BaseEnemyRate, .001f);
    }

    // 8) Visual geometry smoke checks for GhostTamer FX including 3-stage 瞬杀 black spatial rift.
    {
        // Visibility timing: target spatial rift opens before body emerges, body ready by 180 ms strike impact.
        TestEqual(TEXT("BlinkVisibility default outside blink is 1"), FGhostTamerPaint::BlinkVisibility(-1), 1.f);
        TestEqual(TEXT("BlinkVisibility hidden at takeoff"), FGhostTamerPaint::BlinkVisibility(0), 0.f);
        TestEqual(TEXT("BlinkVisibility hidden when target rift starts opening"),
                  FGhostTamerPaint::BlinkVisibility(FGhostTamerPaint::BlinkArrivalMs), 0.f);
        TestEqual(TEXT("BlinkVisibility still hidden just before emergence"),
                  FGhostTamerPaint::BlinkVisibility(FGhostTamerPaint::BlinkEmergeMs - 1), 0.f);
        const float MidVis = FGhostTamerPaint::BlinkVisibility(FGhostTamerPaint::BlinkEmergeMs + 15);
        TestTrue(TEXT("BlinkVisibility smoothly emerges between EmergeMs and VisibleMs"), MidVis > 0.f && MidVis < 1.f);
        TestTrue(TEXT("BlinkVisibility > 0.5 by 180 ms impact so Thrust draws"),
                 FGhostTamerPaint::BlinkVisibility(180) > 0.5f);
        TestEqual(TEXT("BlinkVisibility full at VisibleMs"),
                  FGhostTamerPaint::BlinkVisibility(FGhostTamerPaint::BlinkVisibleMs), 1.f);
        TestEqual(TEXT("BlinkVisibility full at BlinkEndMs"),
                  FGhostTamerPaint::BlinkVisibility(FGhostTamerPaint::BlinkEndMs), 1.f);
        TestTrue(TEXT("BlinkEndMs fits inside 500 ms Teleport lifetime"), FGhostTamerPaint::BlinkEndMs < 500);

        auto HasNaN = [](const FSurface& S)
        {
            return S.P.ContainsByPredicate([](const FVector& V) { return V.ContainsNaN(); });
        };

        // Both forms use the advanced camp's rift. Its horizontal seal stays on the
        // footprint while the black silhouette and hot edges face the camera.
        for (const bool Arrival : {false, true})
        {
            const int32 Start = Arrival ? FGhostTamerPaint::BlinkArrivalMs : 0;
            const int32 End = Arrival ? FGhostTamerPaint::BlinkEndMs : FGhostTamerPaint::BlinkTakeoffMs;
            const FVector Foot(33, -16, 10), Root(36, -16, 10);
            for (int32 Ms : {-1, Start - 1, Start, Start + 15, Start + 75, Start + 115, End - 30, End - 1, End})
            {
                FSurface Ink, Glow, Floor;
                FGhostTamerPaint P{Ink, Glow, FVector::RightVector, FVector::UpVector, false, true};
                P.BlinkRift(Floor, Foot, Root, Ms, Arrival);
                const bool Active = Ms >= Start && Ms < End;
                TestEqual(TEXT("Blink seal has exact lifetime"), !Floor.Indices.IsEmpty(), Active);
                TestEqual(TEXT("Blink red rim and ground accents have exact lifetime"), !Glow.Indices.IsEmpty(), Active);
                TestFalse(TEXT("Finite blink geometry"), HasNaN(Ink) || HasNaN(Glow) || HasNaN(Floor));
                if (!Active)
                    TestTrue(TEXT("No black silhouette outside teleport window"), Ink.Indices.IsEmpty());
                if (Ms == Start + 75)
                {
                    TestTrue(TEXT("Screen-facing rift has an opaque black core"), Ink.Colors.ContainsByPredicate(
                        [](const FLinearColor& C) { return C.A > .98f && C.R < .01f && C.G < .01f && C.B < .01f; }));
                    TestTrue(TEXT("Hot red rim"), Glow.Colors.ContainsByPredicate(
                        [](const FLinearColor& C) { return C.R > .9f && C.G < .08f && C.A > .5f; }));
                    TestTrue(TEXT("Ground seal remains on the foot"), Floor.P.Num() && Floor.P[0].Equals(Foot + FVector::UpVector * 1.8));
                }
            }
        }

        auto SampleFX = [&](bool Mobile, bool Advanced)
        {
            FSurface Ink, Glow, Ground;
            FGhostTamerPaint P{Ink, Glow, FVector::RightVector, FVector::UpVector, Mobile, Advanced};
            P.AbsorbSoul({0, 0, 50}, {40, 0, 70}, 200, 4);
            P.BlinkRift(Ground, {0, 0, 50}, {0, 0, 50}, 100, false);
            P.BlinkRift(Ground, {40, 0, 50}, {40, 0, 50}, 145, true);
            P.BlinkSlash({40, 0, 70}, 80, 3);
            TestFalse(TEXT("SampleFX finite vertices"), HasNaN(Ink) || HasNaN(Glow) || HasNaN(Ground));
            return Ink.Indices.Num() + Glow.Indices.Num() + Ground.Indices.Num();
        };
        const int32 BaseDesk = SampleFX(false, false), BaseMob = SampleFX(true, false);
        const int32 AdvDesk = SampleFX(false, true), AdvMob = SampleFX(true, true);
        TestTrue(TEXT("GhostTamer skill VFX emit geometry and reduce on mobile (base)"), BaseDesk > 0 && BaseMob > 0 && BaseMob < BaseDesk);
        TestTrue(TEXT("GhostTamer skill VFX emit geometry and reduce on mobile (advanced)"), AdvDesk > 0 && AdvMob > 0 && AdvMob < AdvDesk);
        TestTrue(TEXT("Advanced GhostTamer spatial rift emits richer geometry than base"), AdvDesk > BaseDesk);

        TestNotNull(TEXT("M_GhostDomainFX material asset exists"),
                    LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/B/materials/M_GhostDomainFX.M_GhostDomainFX")));

        TArray<FVector> Centers;
        Centers.SetNumZeroed(G.Tiles.Num());
        for (int32 I = 0; I < G.Tiles.Num(); ++I)
        {
            const auto& C = G.Tiles[I].Cube;
            Centers[I] = FVector(C.Y * 60.f, (C.X + C.Y * .5f) * 70.f, 0.f);
        }
        FVector Corners[6];
        for (int32 K = 0; K < 6; ++K)
        {
            const float Angle = PI / 6.f + K * (PI / 3.f);
            Corners[K] = FVector(FMath::Sin(Angle) * 35.f, FMath::Cos(Angle) * 35.f, 0.f);
        }
        const FGhostDomain Domain{1, 0, G.Rows / 2 * G.Cols + G.Cols / 2, 2, 0, 200, FFixed(0.1), FFixed(0.2), 0};
        auto SampleDomainAt = [&](int32 NowMs, bool Mobile)
        {
            FSurface Ground, Glow, AirInk, DomainMesh;
            FGhostTamerPaint::DrawDomain(Ground, Glow, Centers, Corners, G, Domain, NowMs, Mobile, &AirInk, &DomainMesh);
            TestFalse(TEXT("DrawDomain finite vertices"),
                      HasNaN(Ground) || HasNaN(Glow) || HasNaN(AirInk) || HasNaN(DomainMesh));
            return TTuple<int32, int32, int32, int32>(Ground.Indices.Num(), Glow.Indices.Num(),
                                                      AirInk.Indices.Num(), DomainMesh.Indices.Num());
        };
        const auto PreD = SampleDomainAt(-10, false);
        const auto PostD = SampleDomainAt(Domain.End * BattleTime::Ms, false);
        TestTrue(TEXT("DrawDomain empty outside [Start, End)"),
                 PreD.Get<0>() == 0 && PreD.Get<1>() == 0 && PreD.Get<2>() == 0 && PreD.Get<3>() == 0 &&
                 PostD.Get<0>() == 0 && PostD.Get<1>() == 0 && PostD.Get<2>() == 0 && PostD.Get<3>() == 0);

        const auto EarlyD = SampleDomainAt(120, false);
        const auto MidExpD = SampleDomainAt(420, false);
        const auto DeskD = SampleDomainAt(1800, false);
        const auto FadeD = SampleDomainAt(9800, false);
        const auto MobD = SampleDomainAt(1800, true);
        TestTrue(TEXT("DrawDomain emits Ground/Glow/AirInk/DomainMesh in expand, sustain and fade phases"),
                 EarlyD.Get<0>() > 0 && EarlyD.Get<1>() > 0 && EarlyD.Get<3>() > 0 &&
                 MidExpD.Get<0>() > 0 && MidExpD.Get<1>() > 0 && MidExpD.Get<3>() > 0 &&
                 DeskD.Get<0>() > 0 && DeskD.Get<1>() > 0 && DeskD.Get<2>() > 0 && DeskD.Get<3>() > 0 &&
                 FadeD.Get<0>() > 0 && FadeD.Get<1>() > 0 && FadeD.Get<2>() > 0 && FadeD.Get<3>() > 0);
        TestTrue(TEXT("Early expansion emits fewer rim beams than sustained phase"),
                 EarlyD.Get<2>() < DeskD.Get<2>());
        TestTrue(TEXT("DrawDomain reduces geometry on mobile"),
                 MobD.Get<0>() > 0 && MobD.Get<1>() > 0 && MobD.Get<2>() > 0 && MobD.Get<3>() > 0 &&
                 (MobD.Get<0>() + MobD.Get<1>() + MobD.Get<2>()) <
                 (DeskD.Get<0>() + DeskD.Get<1>() + DeskD.Get<2>()));
    }

    // GhostTamerSummary aggregates total boosts accurately for non-tamer, base (<4★), and advanced/4★ units.
    {
        Reset(3, false);
        auto& Other = Spawn(Guard, 0, Center, false, 0);
        const auto NonGT = G.GhostTamerSummary(Other);
        TestTrue(TEXT("Non-GhostTamer summary is empty"), NonGT.Souls == 0 && !NonGT.HasDomain && !NonGT.Empowered);

        auto& BaseU = Spawn(Tamer, 0, Center, false, 3);
        BaseU.GhostTamer.Souls = 5;
        for (int32 J = 1; J <= 5; ++J)
            BaseU.GhostTamer.JobCounts[J] = 1;
        BaseU.GhostTamer.EnhanceBonus = FFixed::Percent(50);
        const auto BaseS = G.GhostTamerSummary(BaseU);
        TestTrue(TEXT("Base <4★ summary matches unenhanced totals"),
                 BaseS.Souls == 5 && !BaseS.Empowered && !BaseS.HasDomain && BaseS.EnhanceBonusPercent == 0 &&
                 BaseS.HPBonusPercent == 50 && BaseS.DrainPercent == 5 &&
                 BaseS.AttackBonusPercent == 10 && BaseS.CritBonusPercent == 10 &&
                 BaseS.AttackSpeedPercent == 10 && BaseS.RegenPercent == 2 && BaseS.CDReducePercent == 10);

        auto& AdvU = Spawn(Tamer, 0, Center, true, 4);
        AdvU.GhostTamer.Souls = 15;
        AdvU.GhostTamer.JobCounts[1] = 6; // slow capped at 90%
        AdvU.GhostTamer.JobCounts[2] = 1;
        AdvU.GhostTamer.JobCounts[3] = 4; // 10 * 20% = 200 -> cap 90
        AdvU.GhostTamer.JobCounts[4] = 8; // CD reduce capped at 80%
        AdvU.GhostTamer.JobCounts[5] = 6; // heal reduce 120 -> cap 100
        AdvU.GhostTamer.EnhanceBonus = FFixed::Percent(50); // EnhanceMul = 1.5
        const auto AdvS = G.GhostTamerSummary(AdvU);
        TestTrue(TEXT("Advanced 4★ summary applies enhance multiplier, leaves drain unscaled, and caps totals"),
                 AdvS.Souls == 15 && AdvS.Empowered && AdvS.HasDomain &&
                 AdvS.EnhanceBonusPercent == 50 && AdvS.HPBonusPercent == 225 && AdvS.DrainPercent == 15 &&
                 AdvS.AttackBonusPercent == 90 && AdvS.CritBonusPercent == 15 && AdvS.AttackSpeedPercent == 60 &&
                 AdvS.RegenPercent == 18 && AdvS.CDReducePercent == 80 &&
                 AdvS.DomainRadius == G.GhostDomainRadius(AdvU) &&
                 AdvS.DomainSlowPercent == 90 && AdvS.DomainHealReducePercent == 100);
    }
    return true;
}
#endif
