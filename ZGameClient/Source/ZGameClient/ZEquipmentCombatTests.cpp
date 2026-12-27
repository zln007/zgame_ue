#include "ZMatch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace ZGame
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZEquipmentCombatTest, "ZGame.Landscape.Hand.EquipmentCombat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZEquipmentCombatTest::RunTest(const FString&)
{
    FBattle G;
    if (!G.Load(false)) return false;
    using E = Equipment::EEffect;
    auto Card = [&](int32 Id) { return G.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; }); };
    const int32 Sword = Card(1001), Spear = Card(1002), Bow = Card(1003), Monk = Card(1004);
    auto& H = G.Hands[0];
    int32 Cell = INDEX_NONE;
    auto Start = [&](E First, E Second, int32 Third = INDEX_NONE)
    {
        G.Loadouts[0] = {{0, int32(First), int32(Second), Third}};
        G.Start(G.MapFor(false), 441, true);
        G.Auto = G.RedAuto = false;
        G.Tick = 10;
        Cell = G.Tiles[G.Castle[0]].Adjacent[0];
        G.Tiles[Cell].Terrain = 0;
        H = {};
    };
    auto Place = [&](int32 Side, int32 Id, int32 Stars = 0)
    {
        G.Place(Side, Cell, Card(Id), INDEX_NONE, EUnitForm::Base, Stars);
    };
    auto Cast = [](int32 Slot) { return FAIOrder{EAIIntent::Cast, {}, Slot}; };
    auto Attack = [&](int32 I, int32 J)
    {
        auto& U = G.Army[I];
        U.Cooldown = 0;
        U.Recovery = 0;
        G.Execute(U, {EAIIntent::Attack, {EAITarget::Unit, G.Army[J].Serial, Cell, J}}, true);
    };

    {
        const int32 Id = int32(E::HeavyArmor);
        const auto& Def = Equipment::Cards[Id];
        if (!TestTrue(TEXT("Heavy Armor is a standalone passive, absent from the special pool"),
            Def.SheetId == 52 && Def.Passive && !Def.Active() && !G.HandConfig.EquipmentRules[Id].Set &&
            !G.HandConfig.Specials.ContainsByPredicate([](const FSpecialCard& R) { return R.Name == TEXT("重铠甲"); })))
            return false;
        Start(E::YomiArmor, E::Income);
        Place(0, 2010);
        Place(0, 1003);
        Place(1, 1003);
        const FFixed OniArmor = G.Armor(G.Army[0]), EnemyArmor = G.Armor(G.Army[2]);
        const FFixed Ward = G.Army[0].Gear.Entry.Amount, Before = G.Strike(1, 30).Amount;
        auto& Kit = G.Loadouts[0];
        if (!TestTrue(TEXT("Passive slot only, no duplicate"), !Kit.Equip(0, Id) && Kit.Equip(3, Id) &&
            !Kit.CanReplace(Kit.Ids[2], Id) && Kit.RankAt(3) == 1)) return false;
        for (int32 Rank = 1; Rank <= Equipment::RankCount; ++Rank)
        {
            const int32 Bonus = G.HandConfig.HeavyArmorByRank[Rank - 1];
            TestTrue(TEXT("Preview and combat read matching tier values"), Bonus == 2 * Rank &&
                G.EquipmentText[Id].Ranks[Rank - 1].Passive.Contains(FString::Printf(TEXT("+%d"), Bonus)));
            Kit.SetRank(3, Rank);
            G.Army[1].HP = G.MaxHP(G.Army[1]);
            TestTrue(TEXT("Armor adds to equipment and reduces damage exactly once"),
                G.Armor(G.Army[0]) == OniArmor + Bonus && G.Army[0].Gear.Entry.Amount == Ward &&
                G.Armor(G.Army[2]) == EnemyArmor && G.Strike(1, 30).Amount == Before - Bonus);
        }
        Kit.SetRank(3, 1);
        Place(0, 1008);
        TestTrue(TEXT("New flyers receive the equipped bonus. Neutrals do not"),
            G.Armor(G.Army.Last()) == G.Cards[Card(1008)].Armor(0) + 2 &&
            G.EquippedArmor(G.Cards[Bow], NeutralSide, 0) == G.Cards[Bow].Armor(0));
        Kit.Ids[3] = INDEX_NONE;
        TestTrue(TEXT("Removing the card removes its entire bonus"), G.Armor(G.Army[0]) == OniArmor);
    }

    Start(E::CourageSword, E::CourageBow, int32(E::CourageSpear));
    TestTrue(TEXT("Three passive cards leave Q free"), G.HasSet(0, Equipment::Brotherhood) &&
        G.Loadouts[0].Valid() && !G.HasSet(1, Equipment::Brotherhood));
    H.Slots[0] = {1, Sword, 0};
    H.Slots[1] = {2, Spear, 3};
    H.Slots[2] = {3, Bow, 4};
    H.Slots[3] = {4, Bow, 1};
    H.Slots[4] = {5, Spear, HandRules::Breakthrough};
    H.Slots[5] = {6, Monk, 2};
    H.Slots[6] = {7, Sword, 2, 0, false, 0};
    H.NextToken = 8;
    Place(0, 1001);
    Place(0, 1003);
    Place(1, 1002);
    TestTrue(TEXT("Sword grants a temporary birth ward"), G.Army[0].Gear.Entry.Amount == 40);
    G.Army[1].RaisedAt = 0;
    G.Army[1].ExpiresAt = 200;
    for (int32 I : {0, 1, 2}) G.Strike(I, 5000);
    G.Step();
    TestTrue(TEXT("Two simultaneous allied casualties upgrade all copies and stop at breakthrough"),
        H.Slots[0].Level == 2 && H.Slots[1].Advanced() && H.Slots[2].Advanced() &&
        H.Slots[3].Level == 3 && H.Slots[4].Advanced() && H.Slots[0].OathStars == 2);
    TestTrue(TEXT("Other troops, combined buildings, identity and already promoted cards stay untouched"),
        H.Slots[5].Level == 2 && H.Slots[6].Level == 2 && H.NextToken == 8 && !H.Slots[4].OathStars);
    Place(0, 1002);
    G.Army.Last().ExpiresAt = G.Tick + 1;
    G.Step();
    TestEqual(TEXT("Disappearance is not a death"), H.Slots[0].Level, 2);
    Place(0, 1002);
    G.Strike(G.Army.Num()-1, 5000);
    G.Step();
    TestEqual(TEXT("Pikeman also triggers oath"), H.Slots[0].Level, 3);
    G.Loadouts[0].Ids[3] = INDEX_NONE;
    Place(0, 1001);
    G.Strike(G.Army.Num()-1, 5000);
    G.Step();
    TestEqual(TEXT("Two pieces alone cannot promote"), H.Slots[0].Level, 3);

    Start(E::CourageBow, E::Income);
    {
        const auto& Text = G.EquipmentText[int32(E::CourageBow)];
        TestEqual(TEXT("Bow caption"), Text.Passive, FString(TEXT("弓兵伤害+25%")));
        for (int32 I = 0; I < Equipment::RankCount; ++I)
            TestEqual(TEXT("Bow preview"), Text.Ranks[I].Passive, FString::Printf(TEXT("弓兵伤害提高%d%%。"), 25 + 10 * I));

        const int32 Castle = G.Castle[1];
        auto& Fort = G.Tiles[Castle];
        Cell = Fort.Adjacent[0];
        G.Tiles[Cell].Terrain = 0;
        G.Cards[Bow].Crit = 0;
        G.Place(0, Fort.Adjacent.Last(), Bow, INDEX_NONE, EUnitForm::Base, 0);
        Place(1, 1001);
        const FFixed Power = G.EffectiveAttack(G.Army[0]), Armor = G.Armor(G.Army[1]);
        auto Shot = [&]()
        {
            G.Army[1].HP = 5000;
            Attack(0, 1);
            return 5000 - G.Army[1].HP;
        };
        TestTrue(TEXT("Lone archer gets the full damage bonus without the set"), Shot() == Power * FFixed::Percent(125) - Armor);
        {
            TGuardValue<EReplayRules> Replay(G.ReplayRules, EReplayRules::Hand114);
            TestTrue(TEXT("Rule 114 requires support and keeps the new workshop price"), Shot() == Power - Armor && !G.LegacyWorkshop());
        }
        const FMageSource Owner{G.Army[0].Serial, 0, Bow, G.Army[0].Cell, EUnitForm::Base};
        TestTrue(TEXT("Archer damage credited to a released ability also benefits"),
            G.Strike(1, 20, 0, nullptr, false, Owner.Cell, false, &Owner).Amount == 25);
        G.Loadouts[0].Ids[1] = INDEX_NONE;
        TestTrue(TEXT("Removing Courage Bow restores normal damage"), Shot() == Power - Armor);
        G.Loadouts[0].Ids[1] = int32(E::CourageBow);
        G.Place(0, Cell, Bow, INDEX_NONE, EUnitForm::Advanced, 4);
        {
            TGuardValue<EReplayRules> Replay(G.ReplayRules, EReplayRules::Hand114);
            TestTrue(TEXT("Rule 114 still rewards support"), Shot() == Power * FFixed::Percent(125) - Armor);
        }
        auto& Sniper = G.Army.Last();
        TGuardValue<FFixed> Crit(G.Cards[Bow].AdvancedSpec.Crit, 1);
        const FFixed HP = Fort.HP;
        G.Execute(Sniper, {EAIIntent::Attack, {EAITarget::Building, Fort.BuiltTick, Castle}}, true);
        TestTrue(TEXT("Sniper critical damage against a castle receives the bonus once"),
            HP - Fort.HP == G.EffectiveAttack(Sniper) * FFixed::Percent(150) * FFixed::Percent(125));
    }

    Start(E::CourageSword, E::CourageBow, int32(E::CourageSpear));
    Place(0, 1002); Place(0, 1003); Place(1, 1001); Place(1, 1001);
    G.Army[2].HP = 5000;
    const FFixed BowPower = G.EffectiveAttack(G.Army[1]);
    Attack(1, 2);
    TestTrue(TEXT("An ally at the target does not double the bow bonus"),
        G.Army[2].HP == 5000 - (BowPower * FFixed::Percent(125) - G.Armor(G.Army[2])));
    const FFixed Before = G.Army[3].HP;
    Attack(0, 2); Attack(0, 2);
    TestTrue(TEXT("Sweep waits for third hit"), G.Army[3].HP == Before);
    Attack(0, 2);
    TestTrue(TEXT("Spear sweep hits secondary target once"), G.Army[3].HP < Before && !G.Army[0].Gear.SpearHits);

    Start(E::SoulFlute, E::FeatherRobe);
    H.Slots[0] = {1, Sword, HandRules::Breakthrough};
    H.NextToken = 2;
    if (!TestTrue(TEXT("Direct hand soldier"), G.PlayCard(0, 1, Cell).IsEmpty() && G.Army.Num() == 1)) return false;
    G.Strike(0, 5000);
    G.Step();
    if (!TestTrue(TEXT("Eligible body"), G.Fallen.Num() == 1 && G.Fallen[0].Direct)) return false;
    Place(0, 2006);
    if (!TestTrue(TEXT("Raise a friendly corpse"), G.TryNecromancerCast(G.Army[0], Cast(5)))) return false;
    G.Tick += G.Cards[Card(2006)].Necromancer.ReleaseTicks;
    G.ResolveNecromancers();
    G.SpawnSummons();
    if (!TestTrue(TEXT("Exactly one ferry, no second corpse"), G.Army.Num() == 2 && G.Fallen.IsEmpty() &&
        G.Army[1].Gear.CarryingSoul(G.Tick) && G.MoveRate(G.Army[1]) > 1 && G.Army[1].Shielded(G.Tick))) return false;
    Place(0, 1008); Place(0, 2001); Place(0, 2001);
    if (!TestTrue(TEXT("Angel can reserve the walking grave"), G.TryAngelCast(G.Army[2], Cast(5)))) return false;
    const int32 Caster = G.Army[2].Serial;
    G.ReviveAllies(Caster);
    TestTrue(TEXT("Full cell exchanges bodies without death triggers"), G.Army.Num() == 5 &&
        G.Army.Last().Card == Sword && G.Army.Last().Form == EUnitForm::Advanced &&
        G.Army.Last().HandStars == 4 && !G.Army.Last().Gear.Direct &&
        !G.Army.Last().Gear.Feather.Active(G.Tick) && G.Tiles[Cell].Count[0] == 5);
    const auto RestoredHP = G.Army.Last().HP;
    G.Tick += BattleTime::Hz - 1;
    G.Strike(G.Army.Num() - 1, 5000);
    TestTrue(TEXT("Holy Shield prevents damage until the last protected frame"), G.Army.Last().HP == RestoredHP);
    ++G.Tick;
    G.Strike(G.Army.Num() - 1, 5000);
    TestTrue(TEXT("Holy Shield expires exactly one second after revival"), G.Army.Last().HP <= 0);

    Start(E::FeatherRobe, E::Income);
    Place(0, 1001); Place(1, 1001);
    TestFalse(TEXT("Normal placement grants no Holy Shield"), G.Army[0].Shielded(G.Tick));
    G.OnRevived(G.Army[1]);
    TestFalse(TEXT("Only the equipped side benefits"), G.Army[1].Shielded(G.Tick));
    auto& Robe = G.HandConfig.EquipmentRules[int32(E::FeatherRobe)].Params[0];
    for (int32 I = 1; I <= Equipment::RankCount; ++I)
    {
        const auto& Rank = G.EquipmentText[int32(E::FeatherRobe)].Ranks[I - 1];
        TestTrue(TEXT("Angel Robe previews Holy Shield duration"), Rank.Passive.Contains(TEXT("圣盾")) &&
            Rank.Passive.Contains(FString::Printf(TEXT("%d秒"), I)));
        TestTrue(TEXT("Holy Shield opens invincibility for the selected duration"),
            Rank.PassiveTip.Id == 116 && Rank.PassiveTip.Word == TEXT("圣盾") &&
            Rank.PassiveTip.Detail.Contains(FString::Printf(TEXT("%d秒"), I)));
        Robe = I;
        G.OnRevived(G.Army[0]);
        TestEqual(TEXT("Revival uses the configured duration"), G.Army[0].ShieldUntil, G.Tick + I * BattleTime::Hz);
    }
    Robe = 1;
    G.OnRevived(G.Army[0]);
    TestEqual(TEXT("Longer invulnerability is preserved"), G.Army[0].ShieldUntil, G.Tick + 5 * BattleTime::Hz);

    for (bool Killed : {false, true})
    {
        Start(E::HollowShield, E::DryFuse);
        Place(0, 1001); Place(0, 1005); Place(1, 1003);
        G.Execute(G.Army[0], Cast(5), true);
        TestTrue(TEXT("Guard grants ward"), G.Army[0].Gear.Guard.Amount == 24);
        const auto HP = G.Army[1].HP;
        G.Strike(1, 15, 1, &G.Army[2]);
        TestTrue(TEXT("Fuse absorbs only the first ranged shot"), G.Army[1].HP == HP && G.Army[1].Gear.FuseUsed);
        G.Strike(1, 15, 1, &G.Army[2]);
        TestTrue(TEXT("Second shot deals damage"), G.Army[1].HP < HP);
        G.Army[1].Bomber.BlastAt = G.Tick;
        G.ResolveBlasts();
        TestTrue(TEXT("One charge is carried, no early damage"), G.Army[0].Gear.Charge.Card == Card(1005) &&
            G.Army[1].HP == 0 && G.TerminalAttacks.IsEmpty());
        if (Killed) G.Strike(0, 5000);
        else G.Tick = G.Army[0].GuardUntil;
        G.ResolveBlasts();
        G.ResolveBlasts();
        TestTrue(TEXT("Guard death and expiry each detonate once"), G.TerminalAttacks.Num() == 1 &&
            G.TerminalAttacks[0].Delivered && G.Army[2].HP < G.MaxHP(G.Army[2]));
    }

    auto& Wax = G.HandConfig.EquipmentRules[int32(E::WaxSeal)];
    const auto CurrentWax = Wax;
    TestTrue(TEXT("Wax starts at 15 percent for five seconds"), Wax.Params[0] == 15 && Wax.Params[1] == 5);
    for (int32 Rank = 0; Rank < Equipment::RankCount; ++Rank)
    {
        Start(E::WaxSeal, E::Income);
        const int32 Percent = 15 + 5 * Rank;
        Wax.Params[0] = Percent;
        const auto& Preview = G.EquipmentText[int32(E::WaxSeal)].Ranks[Rank].Passive;
        TestTrue(TEXT("Wax preview scales only the slow"),
            Preview.Contains(FString::Printf(TEXT("%d%%，持续5秒"), Percent)));
        Place(0, 2003, 3); Place(1, 1001);
        auto& Target = G.Army[1];
        const auto Normal = G.MoveRate(Target);
        if (!TestTrue(TEXT("Ordinary seal applies wax"), G.TrySeal(G.Army[0], Cast(3)) && Target.Sealed(G.Tick))) return false;
        G.Tick += 5 * BattleTime::Hz - 1;
        TestTrue(TEXT("Wax still slows movement on frame 99"), G.MoveRate(Target) == Normal * FFixed::Percent(100 - Percent));
        ++G.Tick;
        TestTrue(TEXT("Wax expires on frame 100 without shortening the seal"), G.MoveRate(Target) == Normal && Target.Sealed(G.Tick));
    }
    Wax = CurrentWax;
    Start(E::WaxSeal, E::SpellDrop);
    Place(0, 2003, 3); Place(1, 1001); Place(0, 1003);
    if (!TestTrue(TEXT("Seal becomes a contract"), G.TrySeal(G.Army[0], Cast(3)) &&
        G.Army[1].Gear.Contract(G.Tick) && !G.Army[1].Sealed(G.Tick))) return false;
    TestEqual(TEXT("Wax also lasts five seconds with a contract"), G.Army[1].Gear.WaxUntil, G.Tick + 5 * BattleTime::Hz);
    G.Army[1].GuardReady = G.Tick + 1;
    G.Execute(G.Army[1], Cast(5), true);
    TestTrue(TEXT("Invalid cast cannot discharge contract or trigger earring"),
        G.Army[1].Gear.Contract(G.Tick) && G.Army[1].Gear.SpellDropPending && !G.Army[1].Sealed(G.Tick));
    ++G.Tick;
    TestTrue(TEXT("Contract counts as a cast and triggers the earring without granting guard"),
        G.Execute(G.Army[1], Cast(5), true) == EAIOutcome::Cast && !G.Army[1].Guarding(G.Tick) &&
        G.Army[1].SealUntil == G.Tick + 2 * BattleTime::Hz &&
        G.Army[1].GuardReady == G.Army[1].SealUntil + G.Cards[Sword].RaiseShield.Cooldown &&
        !G.Army[1].Gear.Contract(G.Tick) && !G.Army[1].Gear.SpellDropPending);
    Place(0, 2003, 3);
    TestTrue(TEXT("A second ghost can immediately renew the spent contract on the same target"),
        G.TrySeal(G.Army.Last(), Cast(3)) && G.Army[1].Gear.Contract(G.Tick) &&
        G.Army[1].Gear.ContractUntil == G.Tick + 6 * BattleTime::Hz);
    G.Army[1].ClearSeal();
    G.Tick = G.Army[1].GuardReady;
    G.Army[2].HP = 1;
    G.Execute(G.Army[1], Cast(5), true);
    TestTrue(TEXT("The second ghost rearmed the earring even though its contract was cleansed"),
        G.Army[1].Guarding(G.Tick) && G.Army[1].SealUntil == G.Tick + 2 * BattleTime::Hz &&
        !G.Army[2].Gear.Earring.Active(G.Tick) && !G.Army[0].Gear.Earring.Active(G.Tick));

    Start(E::WaxSeal, E::SpellDrop);
    Place(0, 2003, 3); Place(1, 1007, 4);
    if (!G.TrySeal(G.Army[0], Cast(3))) return false;
    auto& Interrupted = G.Army[1];
    TestTrue(TEXT("An intercepted mage cast grants exactly one mark but no fireball"),
        G.Execute(Interrupted, Cast(FFireballRules::Slot), true) == EAIOutcome::Cast &&
        Interrupted.Mage.Marks(G.Tick) == 1 && Interrupted.Fireball.Cell == INDEX_NONE &&
        Interrupted.Sealed(G.Tick) && G.Fireballs.IsEmpty());

    Start(E::WaxSeal, E::SpellDrop);
    G.ReplayRules = EReplayRules::Hand107;
    Place(0, 2003, 3); Place(1, 1001); Place(0, 2003, 3);
    if (!TestTrue(TEXT("Hand 107 kept five-second wax"), G.TrySeal(G.Army[0], Cast(3)) &&
        G.Army[1].Gear.WaxUntil == G.Tick + 5 * BattleTime::Hz)) return false;
    G.Execute(G.Army[1], Cast(5), true);
    TestFalse(TEXT("Hand 107 did not trigger the earring on interception"), G.Army[1].Sealed(G.Tick));
    G.Tick += 8 * BattleTime::Hz - 1;
    TestFalse(TEXT("Hand 107 recordings still reject a new contract during immunity"), G.TrySeal(G.Army[2], Cast(3)));
    ++G.Tick;
    TestTrue(TEXT("Hand 107 immunity ends at eight seconds"), G.TrySeal(G.Army[2], Cast(3)));

    auto& Earring = G.HandConfig.EquipmentRules[int32(E::SpellDrop)];
    const auto CurrentEarring = Earring;
    const auto& Text = G.EquipmentText[int32(E::SpellDrop)];
    TestTrue(TEXT("Seal earring starts at two seconds"), Text.Name == TEXT("禁咒耳坠") && Earring.Params[0] == 2);
    for (int32 Rank = 0; Rank < Equipment::RankCount; ++Rank)
    {
        Start(E::SpellDrop, E::Income);
        const int32 Wait = 40 + 14 * Rank;
        Earring.Params[0] = Wait * BattleTime::FixedStep;
        TestTrue(TEXT("Preview matches seal length"), Text.Ranks[Rank].Passive.Contains(
            FString::Printf(TEXT("封印%g秒"), double(Earring.Params[0]))));
        Place(1, 1001); Place(1, 1001); Place(0, 2003, 3); Place(0, 2003, 3);
        auto& Guard = G.Army[0];
        if (!G.TrySeal(G.Army[2], Cast(3)) || !G.TrySeal(G.Army[3], Cast(3))) return false;
        G.Tick = Guard.SealUntil;
        const int32 Cooldown = G.SkillCooldown(Guard, G.Cards[Sword].RaiseShield.Cooldown, 5);
        G.Execute(G.Army[1], Cast(5), true);
        TestTrue(TEXT("An unmarked enemy in the same cell incurs no extra delay"),
            G.Army[1].Guarding(G.Tick) && !G.Army[1].Sealed(G.Tick) && G.Army[1].GuardReady == G.Tick + Cooldown);
        G.Execute(Guard, Cast(5), true);
        TestTrue(TEXT("Only the first cast after ghost seal triggers the earring"),
            Guard.Guarding(G.Tick) && Guard.Sealed(G.Tick + Wait - 1) && !Guard.Sealed(G.Tick + Wait) &&
            Guard.GuardReady == G.Tick + Wait + Cooldown && Guard.CastDuration[5] == Cooldown &&
            Guard.CooldownWait(5, Guard.GuardReady - G.Tick) == Wait &&
            Guard.CooldownWait(5, Guard.GuardReady - G.Tick - Wait) == 0);
        G.Tick = Guard.GuardReady - 1;
        G.Execute(Guard, Cast(5), true);
        TestFalse(TEXT("Still cooling on the penultimate frame"), Guard.Guarding(G.Tick) || Guard.Sealed(G.Tick));
        ++G.Tick;
        G.Execute(Guard, Cast(5), true);
        TestTrue(TEXT("Repeated ghost seals do not stack and the earring does not rearm itself"),
            Guard.Guarding(G.Tick) && !Guard.Sealed(G.Tick) && Guard.GuardReady == G.Tick + Cooldown);
    }
    Earring = CurrentEarring;
    Start(E::SpellDrop, E::Income);
    Place(1, 1007, 4); Place(0, 1001); Place(0, 2003, 3);
    auto& Mage = G.Army[0];
    if (!G.TrySeal(G.Army[2], Cast(3))) return false;
    G.Tick = Mage.SealUntil;
    const auto& Fire = G.Cards[Card(1007)].Fireball;
    const int32 FireCD = G.SkillCooldown(Mage, Fire.Cooldown, FFireballRules::Slot);
    Mage.BlizzardReady = G.Tick + 100;
    if (!TestTrue(TEXT("A valid fireball casts through the new seal"), G.TryMageCast(Mage, Cast(FFireballRules::Slot)))) return false;
    TestTrue(TEXT("Arcane aura discounts only fireball, other clocks are unchanged"),
        FireCD < Fire.Cooldown && Mage.Fireball.ReadyAt == G.Tick + 40 + FireCD && Mage.BlizzardReady == G.Tick + 100);
    G.Tick += Fire.ReleaseTicks;
    G.ResolveFireballs();
    TestTrue(TEXT("Seal does not cancel the projectile"), G.Fireballs.Num() == 1 && Mage.Sealed(G.Tick));
    const int32 Ready = Mage.Fireball.ReadyAt;
    Mage.ClearSeal();
    TestTrue(TEXT("Cleanse frees the caster without changing the scheduled cooldown"),
        !Mage.Sealed(G.Tick) && Mage.Fireball.ReadyAt == Ready);
    G.Execute(G.Army[1], Cast(5), true);
    TestTrue(TEXT("Allied casts are unaffected"), !G.Army[1].Sealed(G.Tick) &&
        G.Army[1].GuardReady == G.Tick + G.Cards[Sword].RaiseShield.Cooldown);

    for (const auto Version : {EReplayRules::Hand105, EReplayRules::Hand106})
    {
        Start(E::SpellDrop, E::Income);
        G.ReplayRules = Version;
        Earring.Params[0] = 18;
        Earring.Params[1] = 4;
        Place(0, 1003); Place(1, 1001);
        G.Execute(G.Army[1], Cast(5), true);
        const int32 Seconds = Version == EReplayRules::Hand106 ? 4 : 3;
        TestTrue(TEXT("Historic replays preserve the original shield and no seal"),
            G.Army[0].Gear.Earring.Amount == 18 && G.Army[0].Gear.Earring.Until == G.Tick + Seconds * BattleTime::Hz &&
            !G.Army[1].Sealed(G.Tick) && G.Army[1].GuardReady == G.Tick + G.Cards[Sword].RaiseShield.Cooldown);
    }
    Earring = CurrentEarring;
    Start(E::WaxSeal, E::Income);
    G.ReplayRules = EReplayRules::Hand106;
    Place(0, 2003, 3); Place(1, 1001);
    TestTrue(TEXT("Old recordings keep the two-second wax slow"), G.TrySeal(G.Army[0], Cast(3)) &&
        G.Army[1].Gear.WaxUntil == G.Tick + 2 * BattleTime::Hz);
    for (const bool Advanced : {false, true})
    {
        Start(E::PrayerCup, E::RevivalCrown);
        const int32 Angel = Card(1008);
        const int32 Far = G.Tiles[G.Castle[1]].Adjacent[0];
        G.Tiles[Far].Terrain = 0;
        if (!TestTrue(TEXT("Remote test is outside both spell ranges"), G.Distance(Cell, Far) > 3)) return false;
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        G.Place(0, Cell, Monk, INDEX_NONE, Form, Advanced ? 4 : 0);
        Place(0, 1001);
        G.Place(0, Far, Angel, INDEX_NONE, EUnitForm::Base, 0);
        G.Place(0, Far, Angel, INDEX_NONE, EUnitForm::Advanced, 4);
        G.Place(1, Far, Angel, INDEX_NONE, EUnitForm::Base, 0);
        G.Army[1].HP -= 1;
        for (int32 I : {2,3,4}) G.Army[I].HP = 20;
        auto& Healer = G.Army[0];
        const auto* Heal = G.Cards[Monk].Spec(Form).Monk.Spells.FindByPredicate(
            [](const FMonkSpell& S) { return S.Slot == FMonkSpell::Heal; });
        if (!Heal || !TestTrue(TEXT("Monk or priest can heal"), G.TryMonkCast(Healer, Cast(5)))) return false;
        G.ReleaseMonkCast(Healer);
        const FFixed Full = Heal->Amount + 12;
        TestTrue(TEXT("Even a one-HP primary heal shares the full spell once with both allied forms"),
            G.Army[1].Healed == 1 && G.Army[2].Healed == Full && G.Army[3].Healed == Full && G.Army[4].HealedAt == INDEX_NONE);
        const auto BeforeCurse = G.Army[3].HP;
        G.Army[3].NoHealUntil = G.Tick + 100;
        G.Relocate(G.Army[2], Cell);
        Healer.Monk.Targets.Reset();
        Healer.Monk.Targets.Add(G.Army[2].Serial);
        G.ReleaseMonkCast(Healer);
        TestTrue(TEXT("Primary angel has no second heal and curse blocks sharing"),
            G.Army[2].HP == 20 + 2 * Full && G.Army[3].HP == BeforeCurse);

        Start(E::PrayerCup, E::RevivalCrown);
        G.Tiles[Far].Terrain = 0;
        G.Place(0, Cell, Angel, INDEX_NONE, Form, Advanced ? 4 : 0);
        G.Fallen.Add({0, Sword, Far, INDEX_NONE, EUnitForm::Base});
        G.Fallen.Add({0, Monk, Far, INDEX_NONE, EUnitForm::Base, INDEX_NONE, INDEX_NONE, 2});
        G.Fallen.Add({0, Monk, Far, INDEX_NONE, EUnitForm::Advanced, INDEX_NONE, INDEX_NONE, 4});
        G.Fallen.Add({1, Monk, Far, INDEX_NONE, EUnitForm::Base});
        G.Fallen.Add({0, Monk, Far, INDEX_NONE, EUnitForm::Base, 999});
        if (!Advanced) G.Fallen.Add({0, Bow, Cell, INDEX_NONE, EUnitForm::Base});
        const int32 Slot = Advanced ? FAngelSpell::Mass : FAngelSpell::Revive;
        if (!TestTrue(TEXT("Mass revival can start with only remote priests"),
                G.TryAngelCast(G.Army[0], Advanced ? FAIOrder{} : Cast(Slot)))) return false;
        const auto* Revive = G.Cards[Angel].Spec(Form).Angel.Spells.FindByPredicate(
            [Slot](const FAngelSpell& Spell) { return Spell.Slot == Slot; });
        if (!Revive) return false;
        TestEqual(TEXT("Crown subtracts one second before cooldown modifiers"),
            G.Army[0].Angel.ReadyAt[Slot] - G.Tick, Revive->Cooldown - BattleTime::Hz);
        G.Tick += G.Cards[Angel].Spec(Form).Angel.ReleaseTicks;
        G.ResolveAngels();
        for (int32 Serial : G.PendingRevives) G.ReviveAllies(Serial);
        TestTrue(TEXT("All available priests return, no hostile, reserved or unrelated distant bodies"),
            G.Army.Num() == (Advanced ? 3 : 4) && G.Army[1].Card == Monk && G.Army[2].Card == Monk &&
            G.Army[2].Form == EUnitForm::Advanced && G.Army[1].HandStars == 2 &&
            (Advanced || G.Army.Last().Card == Bow) && G.Fallen.Num() == 3 &&
            G.Fallen[0].Card == Sword && G.Fallen[1].Side == 1 && G.Fallen[2].ReservedBy == 999);
    }
    for (int32 Case = 0; Case < 3; ++Case)
    {
        const int32 Oni = Card(2010);
        G.Loadouts[0] = {{int32(E::Muramasa), int32(E::YomiMask), int32(E::YomiArmor),
                          Case == 2 ? INDEX_NONE : int32(E::YomiBracers)}};
        G.Start(G.MapFor(false), 442, true);
        G.Auto = G.RedAuto = false;
        G.Tick = 10;
        TestTrue(TEXT("No eligible wielder does not spend Q"), !G.Cast(0).IsEmpty() && G.Ready[0] <= G.Tick);
        Cell = G.Tiles.IndexOfByPredicate([Case](const FTile& T)
        {
            return T.Site == ESite::Empty && (Case == 1 ? T.Adjacent.Num() < 6 : T.Adjacent.Num() == 6);
        });
        if (Cell < 0) return false;
        G.Tiles[Cell].Terrain = 0;
        G.Place(0, Cell, Oni, INDEX_NONE, EUnitForm::Advanced, 4);
        if (!TestFalse(TEXT("Full capacity does not fabricate cast targets"), G.TryOniCast(G.Army[0], Cast(6)))) return false;
        Place(1, 1001);
        auto& General = G.Army[0];
        const auto& Rules = G.Cards[Oni].AdvancedSpec.Oni;
        const FFixed BaseAttack = G.EffectiveAttack(General), HP = G.Army[1].HP;
        TestTrue(TEXT("Armor ward and independent defense bonus"), General.Gear.Entry.Amount == 80 &&
            G.Armor(General) == G.Cards[Oni].AdvancedSpec.Armor(4) + 1);
        TestTrue(TEXT("Mask no longer extends Blade"), G.TryOniCast(General, Cast(5)) &&
            General.Oni.BladeUntil == G.Tick + Rules.BladeDuration);
        General.Oni.BlinkReady = G.Tick + 60;
        TestTrue(TEXT("Muramasa refreshes blink and gives temporary haste"), G.Cast(0).IsEmpty() &&
            General.Oni.BlinkReady == G.Tick && G.AttackRate(General) == FFixed::Percent(130) && !G.Cast(0).IsEmpty());
        if (!TestTrue(TEXT("A single real victim allows awakening"), G.TryOniCast(General, Cast(6)))) return false;
        const int32 Expected = Case == 2 ? 1 : Case == 1 ? 10 * (1 + G.Tiles[Cell].Adjacent.Num()) : 70;
        TestEqual(TEXT("Seven cells count as 70, edges only count actual cells, partial set uses real hits"),
                  General.Oni.Stacks(G.Tick), Expected);
        TestTrue(TEXT("Only one actual hit, full bonus applies and no fake kills"),
            G.Army[1].HP == HP - FMath::Max(FFixed(1), G.MaxHP(G.Army[1]) * Rules.MaskDamage - FFixed::Percent(80) * G.Armor(G.Army[1])) &&
            G.Impacts.Num() == 1 &&
            G.EffectiveAttack(General) == BaseAttack * (1 + Expected * Rules.AttackBonus) &&
            G.Army[1].Yomi.Until == G.Tick + Rules.YomiDuration + Expected * Rules.ExtraTicks);
        G.Tick = General.Oni.MaskUntil;
        TestTrue(TEXT("Both buffs expire without changing base stats"), G.EffectiveAttack(General) == BaseAttack &&
            G.AttackRate(General) == 1 && General.Oni.Stacks(G.Tick) == 0);
    }
    // Exercise the actual split cooldown path with and without aura. A surviving clone
    // continues to reserve a summon even after the reduced timer reaches zero.
    for (bool Advanced : {false, true})
    {
        Start(E::YomiMask, E::YomiArmor, int32(E::YomiBracers));
        const int32 Oni = Card(2010);
        const auto Form = Advanced ? EUnitForm::Advanced : EUnitForm::Base;
        G.Place(0, Cell, Oni, INDEX_NONE, Form, 4);
        const auto& Spec = G.Cards[Oni].Spec(Form);
        const int32 StartTick = G.Tick;
        if (!TestTrue(TEXT("Split available"), G.TryOniCast(G.Army[0], Cast(FOniRules::Split)))) return false;
        G.SpawnClones(0);
        const FFixed EquippedPower = Spec.AttackPower(4) * FFixed::Percent(120);
        TestTrue(TEXT("Bracers apply once to the owner and each clone before the clone multiplier"),
            G.EffectiveAttack(G.Army[0]) == EquippedPower &&
            G.EffectiveAttack(G.Army[1]) == EquippedPower * Spec.Oni.CloneAttack &&
            G.EffectiveAttack(G.Army[2]) == EquippedPower * Spec.Oni.CloneAttack);
        const int32 SplitTicks = (Spec.Oni.SplitCD * FFixed::Percent(88)).Ceil();
        TestTrue(TEXT("Mask reduces only split and snapshots the effective cooldown"),
            G.Army.Num() == 3 && G.Army[0].Oni.SplitReady == StartTick + SplitTicks &&
            G.Army[0].CastDuration[FOniRules::Split] == SplitTicks &&
            G.SkillCooldown(G.Army[0], Spec.Oni.BlinkCD, FOniRules::Blink) == Spec.Oni.BlinkCD);
        G.Tick = StartTick + SplitTicks;
        TestTrue(TEXT("Clones keep zero defense, armor persists beyond its shield and live clones prevent a new pair"),
            G.Armor(G.Army[1]) == 0 && G.Armor(G.Army[0]) == Spec.Armor(4) + 1 &&
            !G.Army[0].Gear.Entry.Active(G.Tick) && !G.TryOniCast(G.Army[0], Cast(FOniRules::Split)));

        Start(E::YomiMask, E::YomiArmor, int32(E::YomiBracers));
        G.Place(0, Cell, Oni, INDEX_NONE, Form, 4);
        Place(0, 1007, 2);
        const auto& Body = G.Cards[Oni].Spec(Form);
        const int32 Layered = (Body.Oni.SplitCD * FFixed::Percent(88) * FFixed::Percent(90)).Ceil();
        G.Army[0].Gear.ContractUntil = G.Tick + 30;
        TestTrue(TEXT("Intercepted split gets both mask and aura, no clones"),
            !G.TryOniCast(G.Army[0], Cast(FOniRules::Split)) && G.Army[0].Oni.SplitReady == G.Tick + Layered &&
            G.PendingClones.Y < 0 && G.Armor(G.Army[1]) == G.Cards[Card(1007)].Armor(2));
        const auto* Open = G.Tiles[Cell].Adjacent.FindByPredicate([&](int32 I) { return G.Tiles[I].Site == ESite::Empty; });
        if (!Open) return false;
        const int32 Dest = *Open;
        G.Tiles[Dest].Terrain = 0;
        G.Place(1, Dest, Sword, INDEX_NONE, EUnitForm::Base, 0);
        G.Army[2].HP = 4000;
        const FFixed Damage = Body.AttackPower(4) * FFixed::Percent(120) * Body.Oni.BlinkPower;
        TestTrue(TEXT("Other allies and opponents do not inherit the Oni bracers"),
            G.EffectiveAttack(G.Army[1]) == G.Cards[Card(1007)].AttackPower(2) &&
            G.EffectiveAttack(G.Army[2]) == G.Cards[Sword].AttackPower(0));
        TestTrue(TEXT("Blink receives the attack stat without a second bracer multiplier"),
            G.TryOniCast(G.Army[0], Cast(FOniRules::Blink)) && G.Army[2].HP == 4000 - (Damage - G.Armor(G.Army[2])));
        G.Army[0].Oni.BladeUntil = G.Tick + 10 * BattleTime::Hz;
        G.Army[0].HandStars = 0;
        const FFixed Power = Body.AttackPower(0) * FFixed::Percent(120);
        const FFixed HP = G.Army[2].HP;
        Attack(0, 2);
        const FFixed Lost = HP - G.Army[2].HP + G.Armor(G.Army[2]) * FFixed::Percent(80);
        TestTrue(TEXT("Basic attack and the fire snapshot both read the increased attack stat"),
            (Lost == Power || Lost == Power * FFixed::Percent(150)) &&
            G.Army[2].Yomi.Damage == Power * Body.Oni.AttackPerStack);
    }

    Start(E::YomiMask, E::YomiArmor, int32(E::YomiBracers));
    Place(0, 2010, 4);
    for (const auto V : {EReplayRules::Hand102, EReplayRules::Hand103})
    {
        G.ReplayRules = V;
        TestTrue(TEXT("Historical bracers never increase regular attack"),
            G.EffectiveAttack(G.Army[0]) == G.Cards[Card(2010)].AttackPower(4));
    }
    G.ReplayRules = EReplayRules::Hand102;
    G.HandConfig.EquipmentRules[int32(E::YomiMask)].Params[0] = 2;
    G.HandConfig.EquipmentRules[int32(E::YomiArmor)].Params[1] = 0;
    const auto& OldRules = G.Cards[Card(2010)].Oni;
    TestTrue(TEXT("Hand 102 replays keep the old extension and nominal split cooldown"),
        G.TryOniCast(G.Army[0], Cast(FOniRules::Blade)) &&
        G.Army[0].Oni.BladeUntil == G.Tick + OldRules.BladeDuration + 2 * BattleTime::Hz &&
        G.SkillCooldown(G.Army[0], OldRules.SplitCD, FOniRules::Split) == OldRules.SplitCD);
    return true;
}
}
#endif
