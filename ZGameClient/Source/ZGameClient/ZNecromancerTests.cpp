#include "ZNecromancerVisual.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ZBattleFixedTest.h"
#include "UnrealClient.h"
#include "ZBattleHUD.h"

using namespace ZGame;

void AZBattleHUD::CheckNecromancerFX()
{
    const bool Base = FParse::Param(FCommandLine::Get(), TEXT("ZBaseNecromancer"));
    if (!TestStep)
    {
        Speed = 0;
        Game.Auto = Game.RedAuto = false;
        Game.Tick = 0;
        Game.Army.Reset();
        Game.Fallen.Reset();
        for (int32 Cell : Game.Castle)
            Game.Tiles[Cell].Cooldown = 30;
        for (auto& C : Game.Cards)
            C.Speed = C.AdvancedSpec.Speed = 0;
        const int32 Center = (Game.Rows / 2 - 1) * Game.Cols + Game.Cols * 7 / 10;
        const int32 Caster = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 2006; });
        const int32 Guard = Game.Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == 1001; });
        for (int32 Cell : {Center - 1, Center, Center + 1})
            Game.Tiles[Cell].Terrain = 0;
        Game.Programs[0].Remove(2006);
        if (Game.Cards.IsValidIndex(Caster))
            Game.Cards[Caster].Stars = 4; // The building-mode troop list and soldier read the same preview rank.
        if (!Game.GMSpawn(0, Center - 1, Caster, !Base).IsEmpty() ||
            (Base && !Game.GMSpawn(1, Center, Guard, false).IsEmpty()) ||
            !Game.GMSpawn(1, Center + 1, Guard, false).IsEmpty())
        {
            UE_LOG(LogTemp, Error, TEXT("Necromancer preview needs open cells on map 101"));
            TestStep = INDEX_NONE;
            return;
        }
        for (auto& U : Game.Army)
            U.Cooldown = 30;
        if (!Base)
        {
            auto& F = Game.Fallen.Add_GetRef({1, Guard, Center, INDEX_NONE, EUnitForm::Base});
            F.ContactMs = -450;
        }
        Table->March.Reset();
        Table->Scenic = !FParse::Param(FCommandLine::Get(), TEXT("ZNecromancerHUD"));
        Table->Zoom = Mobile ? 1.85f : 2.35f;
        const auto Mid = Table->Centers[Center];
        Table->Pan = {Mid.Y, Mid.X + 55};
    }
    const int32 Frame = TestStep++ - 12;
    SamplePreview(Frame);
    const bool Sequence = FParse::Param(FCommandLine::Get(), TEXT("ZNecromancerSequence"));
    if (Frame >= 0 && FParse::Param(FCommandLine::Get(), TEXT("ZCaptureUI")) &&
        (Sequence || Frame == 10 || Frame == 23 || Frame == 41 || Frame == 49 || Frame == 57 ||
         Frame == 81 || Frame == 85 || Frame == 98 || Frame == 115 || Frame == 128))
        FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s-%s-%03d.png"),
            Base ? TEXT("NecromancerBase") : TEXT("NecromancerSkills"), Mobile ? TEXT("Mobile") : TEXT("Desktop"), Frame), true, false);
    if (Frame == 135)
        TestStep = INDEX_NONE;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZNecromancerSkills, "ZGame.Landscape.Necromancer.Skills",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZNecromancerSkills::RunTest(const FString&)
{
    FBattle G;
    if (!TestTrue(TEXT("Load necromancer skills"), G.Load()))
        return false;
    auto Find = [&](int32 Id) { return G.Cards.IndexOfByPredicate([=](const FCard& C) { return C.Id == Id; }); };
    const int32 Mage = Find(2006), Skeleton = Find(2001), Zombie = Find(2002), Guard = Find(1001);
    if (Mage < 0 || Skeleton < 0 || Zombie < 0 || Guard < 0)
        return false;
    int32 At = 0;
    auto Reset = [&](int32 Stars, bool Hand = false)
    {
        G.Start(G.MapFor(false), 912, Hand);
        G.Tick = 0;
        G.Auto = G.RedAuto = false;
        At = G.Rows / 2 * G.Cols + G.Cols / 2;
        for (auto& T : G.Tiles) T.Terrain = 0;
        for (int32 Side : {0, 1})
        {
            G.Programs[Side].Reset();
            G.Programs[Side].Add(1001); // Isolate curse armor and poison icons from the guard buff.
            G.Tiles[G.Castle[Side]].Cooldown = 30;
        }
        for (auto& C : G.Cards)
        {
            C.Speed = C.AdvancedSpec.Speed = 0;
            C.Crit = C.AdvancedSpec.Crit = 0;
        }
        G.Cards[Mage].Stars = Stars;
        G.Cards[Skeleton].Stars = 2;
        G.Cards[Skeleton].Advanced = false;
    };
    auto Add = [&](int32 Card, int32 Side = 0, int32 Offset = 0, bool Advanced = false) -> FSoldier&
    {
        TestTrue(TEXT("Spawn at test location"), G.GMSpawn(Side, At + Offset, Card, Advanced).IsEmpty() &&
                 G.Army.Last().Cell == At + Offset);
        G.Army.Last().Cooldown = 30;
        return G.Army.Last();
    };
    auto StepTo = [&](int32 Tick)
    {
        while (G.Tick < Tick && G.Winner == -2)
            G.Step();
    };
    auto Remains = [&](int32 Offset, int32 Side = 1)
    {
        G.Fallen.Add({Side, Guard, At + Offset, INDEX_NONE, EUnitForm::Base});
    };
    const auto& C = G.Cards[Mage];
    const auto& Rules = C.Necromancer;
    const int32 Release = 1 + Rules.ReleaseTicks;
    const auto& Lord = C.AdvancedSpec;
    TestEqual(TEXT("Lord uses its own actions"), Lord.Dir, FString(TEXT("necromancer_v2")));
    for (int32 Slot : {3, 4, 5, 6})
    {
        FSoldier Casting{};
        Casting.PlaySkill(Slot, 0);
        const int32 Time = Casting.MotionMs(Rules.ReleaseTicks);
        const auto Gesture = Lord.Sample(Casting, false, 0, Time, 10000);
        TestTrue(TEXT("Raised staff and floating book reach the release pose together"),
            Gesture.Track >= 3 && Gesture.Index == 9 && !Gesture.Strike &&
            Lord.Sample(Casting, false, 0, Time - 1, 10000).Index == 8 &&
            Lord.Ends(Gesture.Track).Last() == Rules.CastTicks * BattleTime::Ms);
    }
    TestEqual(TEXT("Zero star HP"), C.MaxHP(0), C.HP);
    TestFixedEqual(*this, TEXT("First star HP"), C.MaxHP(1), C.HP * 1.15f, .001f);
    TestFixedEqual(*this, TEXT("Knowledge still locked"), C.KnowledgeAt(1), float(C.Knowledge));
    TestFixedEqual(*this, TEXT("Second star knowledge"), C.KnowledgeAt(2), C.Knowledge * 1.15f, .001f);
    TestFixedEqual(*this, TEXT("Promoted knowledge once"), Lord.KnowledgeAt(4), Lord.Knowledge * 1.15f, .001f);
    TestFixedEqual(*this, TEXT("Promoted HP once"), Lord.MaxHP(4), Lord.HP * 1.15f, .001f);

    // Exercise all four cast timers below with the complete undead trio in the deck.
    G.Deck[0] = {Skeleton, Zombie, Mage};
    G.CompleteDeck(G.Deck[0]);
    for (bool Hand : {false, true})
    {
        Reset(4, Hand);
        for (int32 Id : {Skeleton, Zombie, Mage})
        {
            const auto& U = Add(Id);
            const auto& Card = G.Cards[Id];
            const int32 Stars = U.Stars(Card);
            TestEqual(TEXT("Deck does not change spawn health"), U.HP, Card.MaxHP(Stars));
            TestEqual(TEXT("Deck does not change attack"), G.EffectiveAttack(U), Card.AttackPower(Stars));
            TestEqual(TEXT("Deck does not change defense"), G.Armor(U), Card.Armor(Stars));
        }
    }
    Reset(2);
    Add(Mage);
    Remains(3);
    Remains(4);
    Add(Mage);
    G.Step();
    TestTrue(TEXT("AI reserves one in-range enemy corpse, even without living targets"),
        G.Army[0].SkillSlot == 5 && G.Fallen[0].ReservedBy == G.Army[0].Serial &&
        G.Army[1].SkillSlot == 0 && G.Fallen[1].ReservedBy < 0 && G.Army[0].Necromancer.RaiseReady == 41);
    const auto Frame = C.Sample(G.Army[0], false, 0, G.Army[0].SkillStartMs + Rules.ReleaseTicks * BattleTime::Ms, 10000);
    const int32 Clip = C.SkillClips.IndexOfByPredicate([](const FSkillClip& S) { return S.Slots.Contains(5); });
    TestTrue(TEXT("Staff gesture at release, without triggering a second basic hit"),
        Frame.Track == (Clip < 0 ? 2 : Clip + 3) && Frame.Index > 0 && !Frame.Strike);
    StepTo(Release);
    if (!TestTrue(TEXT("One body consumed exactly once"), G.Fallen.Num() == 1 && G.Army.Num() == 3))
        return false;
    const auto& New = G.Army.Last();
    TestTrue(TEXT("Allied skeleton follows own roster, outside camp quota"),
        New.Side == 0 && New.Card == Skeleton && New.Cell == At + 3 && New.Home < 0 &&
        New.Form == EUnitForm::Base && New.Stars(G.Cards[Skeleton]) == 2 && New.AI.Revived && New.SummonedAt == Release);

    Reset(2);
    G.Programs[0].Add(2006); // Custom AI without a release action.
    Add(Mage);
    Remains(0, 0);
    StepTo(Release);
    TestTrue(TEXT("No implicit cast"), G.Fallen.Num() == 1 && G.Army[0].Necromancer.RaiseReady == 0);
    Reset(2);
    Add(Mage);
    Remains(0);
    Remains(2);
    Add(Guard, 1, 2).HP = 10;
    G.Programs[0].Add(2006).Rules.Add({73, {2}, {}, {{21,5}}, {3}, {{1,5}}});
    StepTo(Release);
    TestTrue(TEXT("AI unit selection directs raise to its cell, not the nearest remains"),
        G.Army.Last().Card == Skeleton && G.Army.Last().Cell == At + 2 && G.Fallen.Num() == 1 && G.Fallen[0].Cell == At);
    Reset(2);
    Add(Mage).SealUntil = 30;
    Remains(1);
    G.Step();
    TestTrue(TEXT("Seal blocks AI release"), G.Fallen[0].ReservedBy < 0);
    Reset(2);
    Add(Mage);
    Remains(1, 0);
    G.Step();
    G.Army[0].Frost.Until = Release + 1;
    StepTo(Release);
    TestTrue(TEXT("Frozen release frees reservation"), G.Army.Num() == 1 && G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);
    Reset(2);
    Add(Mage);
    Remains(1);
    G.Step();
    G.Army[0].HP = 0;
    G.Step();
    TestTrue(TEXT("Death frees reservation"), G.Army.IsEmpty() && G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);

    for (int32 Tier : {0, 3, HandRules::Breakthrough})
    {
        Reset(2, true);
        G.Hands[0] = {};
        G.Hands[0].Slots[0] = {1, Skeleton, 0};
        G.Hands[0].Slots[1] = {2, Skeleton, Tier};
        Add(Mage).HandStars = 0;
        Remains(0, 0);
        StepTo(Release);
        const auto& S = G.Army.Last();
        TestTrue(TEXT("Highest held troop tier, no hand card consumed"), G.Army.Num() == 2 && S.Card == Skeleton &&
            S.HandStars == FMath::Min(4, Tier) && (S.Form == EUnitForm::Advanced) == (Tier == 5) &&
            G.Hands[0].Slots[1].Token == 2);
    }
    Reset(2);
    Add(Mage);
    Remains(0);
    G.Step();
    for (int32 Cell : G.Tiles[At].Adjacent) G.Tiles[Cell].Terrain = 102;
    G.Tiles[At].Terrain = 102;
    StepTo(Release);
    TestTrue(TEXT("Blocked landing preserves remains"), G.Army.Num() == 1 && G.Fallen.Num() == 1 && G.Fallen[0].ReservedBy < 0);
    Reset(2);
    Add(Mage);
    Remains(1);
    for (int32 I = 0; I < 5; ++I) Add(Skeleton, 0, 1);
    StepTo(Release);
    TestTrue(TEXT("Free movement allows a sixth skeleton on this tile"), G.Army.Num() == 7 && G.Army.Last().Cell == At + 1);

    Reset(2);
    Add(Mage);
    Add(Guard, 1, 1);
    StepTo(Release);
    TestTrue(TEXT("No curse below three stars"), !G.Army[1].Curse.Active(G.Tick) && G.Army.Num() == 2);
    Reset(3);
    Add(Mage);
    Add(Guard, 1, 2);
    Add(Guard, 1, 2);
    Add(Guard, 0, 2);
    Add(Guard, 1, 2).ShieldUntil = 30;
    Add(Guard, 1, 3);
    StepTo(Release);
    TestTrue(TEXT("Curse includes adjacent enemies while excluding allies and holy shield"),
        G.Army[1].Curse.Active(G.Tick) && G.Army[2].Curse.Active(G.Tick) && !G.Army[3].Curse.Active(G.Tick) &&
        !G.Army[4].Curse.Active(G.Tick) && G.Army[5].Curse.Active(G.Tick));
    const FFixed Full = G.Cards[Guard].Armor(4);
    TestFixedEqual(*this, TEXT("20 percent defense loss"), G.Armor(G.Army[1]), Full * .8f, .001f);
    TestEqual(TEXT("Curse ready in ten seconds from cast"), G.Army[0].Necromancer.CurseReady, 201);
    TestEqual(TEXT("Curse lasts ten seconds from contact"), G.Army[1].Curse.Until, Release + 200);
    G.Army[0].Necromancer.CurseReady = 1000;
    G.Army[0].Cooldown = 0;
    const FFixed Before = G.Army[1].HP;
    StepTo(25);
    TestFixedEqual(*this, TEXT("Magic hit uses reduced armor"), Before - G.Army[1].HP, C.Attack - Full * .8f * .8f, .001f);
    StepTo(Release + 200);
    TestFixedEqual(*this, TEXT("Defense restored exactly on expiry"), G.Armor(G.Army[1]), Full);
    Reset(3);
    Add(Mage);
    Add(Mage).SealUntil = 5;
    Add(Guard, 1);
    StepTo(Release + 6);
    TestTrue(TEXT("Second source refreshes one curse without stacking"),
        G.Army[2].Curse.Start > Release && FixedNear(G.Armor(G.Army[2]), Full * .8f));
    Reset(3);
    Add(Mage);
    Add(Guard, 1, 1);
    G.Step();
    G.Army[1].Cell = At + 3;
    Add(Guard, 1, 1);
    StepTo(Release);
    TestTrue(TEXT("Curse resolves on the current occupants of the original hex"),
        !G.Army[1].Curse.Active(G.Tick) && G.Army[2].Curse.Active(G.Tick));
    TestTrue(TEXT("Poison blast unlocks at four stars and king requires promotion"),
        C.CastMode(4, 3) == ECastMode::Unavailable && C.CastMode(4, 4) == ECastMode::Automatic &&
        C.CastMode(6, 4) == ECastMode::Unavailable && Lord.CastMode(6, 4) == ECastMode::Automatic);
    Reset(4);
    Add(Mage);
    StepTo(Release + Rules.CastTicks);
    TestTrue(TEXT("A four-star base caster never summons a king or wastes poison without a target"),
        G.Army.Num() == 1 && G.Army[0].Necromancer.ReadyAt(6) == 0 && G.Army[0].Necromancer.ReadyAt(4) == 0);

    for (int32 Slot : {0, 5})
    {
        Reset(4);
        G.Programs[0].Add(2006).Rules.Add({73, {2}, {}, {}, {}, {{1,Slot}}});
        Add(Mage, 0, 0, true);
        Remains(1);
        Add(Guard, 1, 1);
        G.Step();
        TestEqual(TEXT("Only an explicit raise precedes the ready king"), G.Army[0].SkillSlot, Slot ? 5 : 6);
        TestEqual(TEXT("No reservation for a skipped raise"), G.Fallen[0].ReservedBy, Slot ? G.Army[0].Serial : INDEX_NONE);
    }
    Reset(4);
    G.ReplayRules = EReplayRules::Hand119Building58;
    Add(Mage, 0, 0, true);
    Add(Guard, 1, 1);
    G.Step();
    TestEqual(TEXT("Earlier recordings start with curse"), G.Army[0].SkillSlot, 3);

    for (bool Promoted : {false, true})
    {
        Reset(4);
        Add(Mage, 0, 0, Promoted);
        const FFixed HP = Add(Guard, 1, 1).HP;
        Add(Guard, 1, 2);
        Add(Guard, 1, 3);
        Add(Guard, 1, 1).ShieldUntil = 1000;
        const FFixed AllyHP = Add(Guard, 0, 1).HP;
        const int32 Hit = Release + (Promoted ? Rules.CastTicks : 0);
        G.Step();
        TestEqual(TEXT("King before blast, blast before curse"), G.Army[0].SkillSlot, Promoted ? 6 : 4);
        StepTo(Hit - 1);
        TestTrue(TEXT("One gathering cloud at the locked cell, no early damage or burst"),
            G.Army[0].Necromancer.Cell == At + 1 && G.PoisonBursts.IsEmpty() && G.Army[1].HP == HP);
        StepTo(Hit);
        TestTrue(TEXT("One centered burst for the entire cast, irrespective of the number of victims"),
            G.PoisonBursts.Num() == 1 && G.PoisonBursts[0].Cell == At + 1 && G.PoisonBursts[0].StartMs == Hit * BattleTime::Ms);
        TestTrue(TEXT("1043 hits the nearest enemy hex and its neighbors before curse, never allies or shielded targets"),
            G.Army[0].SkillSlot == 4 && !G.Army[1].Curse.Active(G.Tick) &&
            G.Army[1].Poisoned(G.Tick) && G.Army[2].Poisoned(G.Tick) &&
            !G.Army[3].Poisoned(G.Tick) && !G.Army[4].Poisoned(G.Tick) && !G.Army[5].Poisoned(G.Tick) &&
            G.Army[3].HP == HP && G.Army[4].HP == HP && G.Army[5].HP == AllyHP);
        const FFixed Blast = 2.f * (Promoted ? Lord.KnowledgeAt(4) : C.KnowledgeAt(4));
        const FFixed BlastHit = FMath::Max(FFixed(1), Blast - FFixed::Percent(80) * G.Armor(G.Army[1]));
        TestFixedEqual(*this, TEXT("Twice actual knowledge minus magic defense on center"), HP - G.Army[1].HP, BlastHit, .001f);
        TestFixedEqual(*this, TEXT("Full splash minus magic defense on neighbor"), HP - G.Army[2].HP, BlastHit, .001f);
        TestTrue(TEXT("Poison icon with independent ten-second cooldown and six-second duration"),
            G.BuffIcons(G.Army[1]).Contains(G.Buffs.Find(104)) && G.Army[1].SpellPoison.Until == Hit + 120 &&
            G.Army[0].Necromancer.ReadyAt(4) == Hit - Rules.ReleaseTicks + Rules.BlastCooldown &&
            G.Army[0].Necromancer.ReadyAt(6) == (Promoted ? 1 + Rules.KingCooldown : 0));
        const uint32 Hash = G.StateHash();
        ++G.Army[0].Necromancer.BlastReady;
        TestNotEqual(TEXT("Poison cooldown in replay hash"), G.StateHash(), Hash);
        StepTo(Hit + BattleTime::Hz);
        TestTrue(TEXT("Curse follows while higher skills are cooling down"),
            G.Army[0].SkillSlot == 3 && G.Army[1].Curse.Active(G.Tick));
        TestTrue(TEXT("Cloud clears while poison remains"), G.PoisonBursts.IsEmpty() && G.Army[1].Poisoned(G.Tick));
        // The king now spawns before the blast. Its first plague tick reaches the center only.
        const FFixed Plague = Promoted ? G.Cards[Zombie].AdvancedSpec.Zombie.Damage(HP) : 0;
        TestFixedEqual(*this, TEXT("Poison and the king's infection tick independently"),
            G.Army[1].HP, HP * .92f - BlastHit - Plague, .001f);
        TestFixedEqual(*this, TEXT("Poison alone takes eight percent of max HP outside the aura"),
            G.Army[2].HP, HP * .92f - BlastHit, .001f);
        TestTrue(TEXT("Promotion retains poison and can independently summon a king"),
            G.Army.Num() == (Promoted ? 7 : 6) && G.HasLivingKing(G.Army[0].Serial) == Promoted);
        if (!Promoted)
        {
            G.Army[0].HP = 0;
            StepTo(Hit + 6 * BattleTime::Hz);
            TestFixedEqual(*this, TEXT("Six pulses despite caster removal"), G.Army[0].HP, HP * .52f - BlastHit, .001f);
            TestFalse(TEXT("No lingering status after last pulse"), G.Army[0].Poisoned(G.Tick));
            TestFixedEqual(*this, TEXT("Damage credited to caster card"), G.Reports[0][Mage].Damage, 2 * (BlastHit + HP * .48f), .01f);
        }
    }
    for (bool Interrupted : {false, true})
    {
        Reset(4);
        Add(Mage).Necromancer.CurseReady = 1000;
        Add(Guard, 1, 1);
        G.Step();
        G.Army[1].Cell = At + 3;
        if (Interrupted)
            G.Army[0].Frost.Until = Release + 1;
        StepTo(Release);
        TestTrue(TEXT("Only a completed cast bursts, even on an emptied hex"),
            G.Army[0].Necromancer.Cell == INDEX_NONE && !G.Army[1].Poisoned(G.Tick) &&
            (Interrupted ? G.PoisonBursts.IsEmpty() : G.PoisonBursts.Num() == 1 && G.PoisonBursts[0].Cell == At + 1));
    }
    Reset(4);
    Add(Mage).Necromancer.CurseReady = 1000;
    Add(Mage).Necromancer.CurseReady = 1000;
    G.Army[1].SealUntil = 6;
    const FFixed Max = Add(Guard, 1, 1).HP;
    G.Tiles[At + 1].Terrain = 101;
    StepTo(1 + BattleTime::Hz);
    const FFixed DoubleBlast = FMath::Max(FFixed(1), 2 * C.KnowledgeAt(4) - FFixed::Percent(80) * G.Armor(G.Army[2]));
    TestTrue(TEXT("Two casters and a swamp share buff 104 and keep the original pulse time"),
        G.Army[2].SpellPoison.Owner.Serial == G.Army[1].Serial &&
        FixedNear(G.Army[2].HP, Max * .92f - 2 * DoubleBlast, .001f) && G.BuffIcons(G.Army[2]).Num() == 1);

    // 1043 direct blast obeys magic damage multipliers and armor, while buff 104 % MaxHP DOT stays fixed.
    {
        const int32 Garg = Find(2004), Ghost = Find(2003);
        if (Garg < 0 || Ghost < 0) return false;
        Reset(4);
        Add(Mage).Necromancer.CurseReady = 1000;
        const FFixed GargHP = (Add(Garg, 1, 1, true).HP = 500);
        const FFixed GhostHP = (Add(Ghost, 1, 1).HP = 500);
        Add(Guard, 1, 1).HP = 1000;
        const auto SavedGuardDef = G.Cards[Guard].Defense;
        G.Cards[Guard].Defense = 200;
        const FFixed TankHP = G.Army[3].HP;
        const FFixed TankMax = G.MaxHP(G.Army[3]);
        const FFixed RawBlast = 2 * C.KnowledgeAt(4);
        const FFixed GargExpected = FMath::Max(FFixed(1), RawBlast * FFixed::Percent(50) - FFixed::Percent(80) * G.Armor(G.Army[1]));
        const FFixed GhostExpected = FMath::Min(GhostHP, RawBlast * 2);
        StepTo(Release);
        TestFixedEqual(*this, TEXT("1043 direct blast respects obsidian stone skin and magic defense"), GargHP - G.Army[1].HP, GargExpected, .001f);
        TestFixedEqual(*this, TEXT("1043 direct blast deals 2x non-physical damage to ghost"), GhostHP - G.Army[2].HP, GhostExpected, .001f);
        TestFixedEqual(*this, TEXT("1043 direct blast hits min-1 floor against high armor"), TankHP - G.Army[3].HP, 1.f, .001f);
        StepTo(Release + BattleTime::Hz);
        TestFixedEqual(*this, TEXT("Buff 104 percentage poison tick stays fixed and ignores armor"),
            TankHP - 1.f - G.Army[3].HP, TankMax * FFixed::Percent(8), .001f);
        G.Cards[Guard].Defense = SavedGuardDef;
    }

    Reset(4);
    const int32 A = Add(Mage, 0, 0, true).Serial;
    const int32 B = Add(Mage, 0, 0, true).Serial;
    Add(Zombie, 0, 0, true);
    StepTo(Release);
    if (!TestTrue(TEXT("Two lords each own a separate king, unrelated kings do not count"),
        G.Fallen.IsEmpty() && G.Army.Num() == 5 && G.HasLivingKing(A) && G.HasLivingKing(B) &&
        G.Army.Last().Card == Zombie && G.Army.Last().Form == EUnitForm::Advanced && G.Army.Last().Home < 0 &&
        G.MaxHP(G.Army.Last()) == G.Cards[Zombie].AdvancedSpec.MaxHP(4) &&
        G.Army[0].Necromancer.ReadyAt(4) == 0 && G.Army[0].Necromancer.ReadyAt(6) == 1001))
        return false;
    const uint32 KingHash = G.StateHash();
    G.Army[3].KingSummoner = INDEX_NONE;
    TestNotEqual(TEXT("King ownership in replay hash"), G.StateHash(), KingHash);
    G.Army[3].KingSummoner = A;
    G.Army[3].HP = 0;
    StepTo(1000);
    TestTrue(TEXT("Dead king does not bypass cooldown"), !G.HasLivingKing(A) && G.HasLivingKing(B) && G.Army.Num() == 4);
    StepTo(1001 + Rules.CastTicks);
    TestTrue(TEXT("Only the lord who lost a king recasts after cooldown, even after army compaction"),
        G.Army.Num() == 5 && G.HasLivingKing(A) && G.HasLivingKing(B) && G.Army.Last().KingSummoner == A &&
        G.Army[0].Necromancer.KingReady > G.Tick && G.Army[1].Necromancer.KingReady == 1001);
    G.Army[3].HP = 0;
    StepTo(G.Tick + Rules.CastTicks);
    TestTrue(TEXT("A late loss frees that caster's slot without restarting the cooldown"),
        G.Army.Num() == 5 && G.Army.Last().KingSummoner == B && G.HasLivingKing(A) && G.HasLivingKing(B));
    FBattle Server;
    if (!Server.Load(false)) return false;
    TestTrue(TEXT("Headless skills"), Server.Cards[Mage].AdvancedSpec.Necromancer.Promoted &&
        Server.Cards[Mage].Necromancer.Duration == 200 && Server.Cards[Mage].KnowledgeAt(2) == C.KnowledgeAt(2) &&
        Server.Cards[Mage].Necromancer.PoisonTicks == 120 && Server.Cards[Mage].Necromancer.BlastMultiplier == 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZNecromancerVisual, "ZGame.Landscape.Necromancer.Effects",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZNecromancerVisual::RunTest(const FString&)
{
    const auto P = FVector::ZeroVector;
    for (bool Mobile : {false, true})
    {
        FSurface Ink, Glow;
        const FNecromancerPaint FX{Ink, Glow, FVector::RightVector, FVector::UpVector, Mobile};
        FX.Passives(P, 0, 350);
        FX.Channel(P, P, P, 5, FNecromancerRules::ReleaseTicks * BattleTime::Ms);
        FX.Curse(P, 10000, 0);
        FX.Summon(P, 900, true);
        FSurface Mist;
        const FAtlasRect Smoke{0, {0,0}, {256,256}, {1./256,1./256}};
        FX.PoisonBlast(P, FPoisonBurst::LifetimeMs, .3f, Mist, Smoke);
        TestTrue(TEXT("Smoke expires completely"), Mist.P.IsEmpty());
        FImpact Bolt{0, 1, 2, 10, false};
        Bolt.Projectile = EAttackProjectile::SoulBolt;
        Bolt.DelayMs = 320 + Bolt.FlightMs();
        FX.Bolt(P, P, false, Bolt, Bolt.LaunchMs() - FX.ChargeMs - 1);
        FX.Bolt(P, P, false, Bolt, Bolt.ContactMs() + FX.BurstMs);
        TestTrue(TEXT("No dormant or expired particles"), Ink.P.IsEmpty() && Glow.P.IsEmpty());
        FX.Passives(P, 1, 350);
        const int32 Heart = Ink.P.Num();
        FX.Passives(P, 2, 350);
        TestTrue(TEXT("Knowledge adds a gem to the heart"), Heart > 0 && Ink.P.Num() > Heart * 2);
        for (bool Flip : {false, true})
            for (int32 Ms : {250, 320, 355, 410, 519, 520, 670})
            {
                const int32 First = Ink.Colors.Num();
                FX.Bolt(P, FVector(0, Flip ? -120 : 120, 40), Flip, Bolt, Ms);
                bool Green = false;
                for (int32 I = First; I < Ink.Colors.Num(); ++I)
                {
                    const auto& Tint = Ink.Colors[I];
                    Green |= Tint.G > .65f && Tint.G > Tint.R * 2 && Tint.G > Tint.B * 2;
                }
                TestTrue(TEXT("Green fire from the palm through the impact"), Green);
            }
        Bolt.SourceForm = EUnitForm::Advanced;
        for (bool Flip : {false, true})
        {
            FSurface Paint, Light;
            const FNecromancerPaint Lord{Paint, Light, FVector::RightVector, FVector::UpVector, Mobile};
            const auto Target = FVector(0, Flip ? -120 : 120, 40);
            Lord.Bolt(P, Target, Flip, Bolt, 254);
            TestTrue(TEXT("No fire before the staff swings forward"), Paint.P.IsEmpty());
            Lord.Bolt(P, Target, Flip, Bolt, 320);
            TestTrue(TEXT("The flame starts at the mirrored skull, above the book hand"),
                !Light.P.IsEmpty() && FMath::IsNearlyEqual(Light.P[0].Y, Flip ? -43.65 : 43.65, .1) &&
                FMath::IsNearlyEqual(Light.P[0].Z, 35.89, .1));
            for (int32 Ms : {400, 520})
            {
                const int32 First = Paint.Colors.Num();
                Lord.Bolt(P, Target, Flip, Bolt, Ms);
                bool Purple = false, Yellow = false;
                for (int32 I = First; I < Paint.Colors.Num(); ++I)
                {
                    const auto& Tint = Paint.Colors[I];
                    Purple |= Tint.B > .7f && Tint.G < .2f;
                    Yellow |= Tint.R > .8f && Tint.G > .9f && Tint.B < .6f;
                }
                TestTrue(TEXT("Violet edge and yellow-green core in flight and on impact"), Purple && Yellow);
            }
        }
        const int32 Dormant = Ink.P.Num();
        FX.LordCast(P, false, 4, 3, 260, {});
        FX.LordCast(P, true, 18, 4, 950, {});
        TestEqual(TEXT("No cast on cancellation or after fade"), Ink.P.Num(), Dormant);
        for (int32 Slot : {3, 4, 5, 6})
        {
            const int32 Count = Ink.P.Num();
            FX.Channel(P, P + FVector::RightVector * 8, FVector(100, 20, 3), Slot, 300);
            TestTrue(TEXT("Channel during windup"), Ink.P.Num() > Count);
            const int32 Start = Ink.P.Num();
            FX.LordCast(P, true, 5, Slot, 300, FVector(0, -120, 10));
            const int32 Peak = Ink.P.Num();
            FX.LordCast(P, true, 9, Slot, 500, {});
            TestTrue(TEXT("Lord's seal persists through release without a target"), Peak > Start && Ink.P.Num() > Peak);
        }
        const int32 BeforeBlast = Ink.P.Num();
        FX.PoisonBlast(P, -130, .3f, Mist, Smoke);
        TestTrue(TEXT("Compact cloud forms before the pressure wave"), !Mist.P.IsEmpty() && Ink.P.Num() == BeforeBlast &&
            !Mist.P.ContainsByPredicate([](const FVector& V) { return FMath::Abs(V.Y) > 54; }));
        FX.PoisonBlast(P, 140, .3f, Mist, Smoke);
        TestTrue(TEXT("At release the vapor billows outward to neighboring hexes"),
            Ink.P.Num() > BeforeBlast && Mist.P.ContainsByPredicate([](const FVector& V) { return FMath::Abs(V.Y) > 90; }));
        const int32 Before = Ink.P.Num();
        FX.Summon(P, 310, false);
        const int32 Ring = Ink.P.Num() - Before;
        FX.Summon(P, 310, true);
        TestTrue(TEXT("Only the king has a crown"), Ring > 0 && Ink.P.Num() > Before + Ring * 2);
        const int32 After = Ink.P.Num();
        FX.Curse(P, 6000, 4000);
        TestTrue(TEXT("Defense icon persists during curse"), Ink.P.Num() > After);
        for (const auto* Layer : {&Ink, &Glow, &Mist})
            TestTrue(TEXT("Valid effects geometry"), Layer->P.Num() == Layer->Colors.Num() && !Layer->Indices.IsEmpty() &&
                !Layer->P.ContainsByPredicate([](const FVector& V) { return V.ContainsNaN(); }) &&
                !Layer->Indices.ContainsByPredicate([&](int32 I) { return !Layer->P.IsValidIndex(I); }));
    }
    return true;
}
#endif
