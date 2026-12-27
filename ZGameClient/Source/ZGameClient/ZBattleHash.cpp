#include "ZBattle.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
// Keep the ordered gameplay tables and AI source. Portraits, action clips, currency and
// account progress are presentation or match setup and can differ on the playback machine.
uint32 FBattle::RulesHash(const FRow& Root, uint32 AIHash)
{
    FRow Rules = MakeShared<FJsonObject>();
    for (const TCHAR* Key : {TEXT("maps"), TEXT("skills"), TEXT("terrain"), TEXT("castle"),
        TEXT("mines"), TEXT("towers"), TEXT("BUILD_MARKER_WEIGHTS"), TEXT("BUILD_MARKER_COST"),
        TEXT("BUILD_DRAW_WEIGHTS")})
        Rules->SetField(Key, Root->TryGetField(Key));
    if (Root->HasField(TEXT("targetRadius"))) Rules->SetField(TEXT("targetRadius"), Root->TryGetField(TEXT("targetRadius")));
    if (Root->HasField(TEXT("skillRadii"))) Rules->SetField(TEXT("skillRadii"), Root->TryGetField(TEXT("skillRadii")));
    TArray<TSharedPtr<FJsonValue>> Units;
    auto Combatants = Root->GetArrayField(TEXT("units"));
    if (Root->HasField(TEXT("neutralUnits"))) Combatants.Append(Root->GetArrayField(TEXT("neutralUnits")));
    for (const auto& Unit : Combatants)
    {
        auto Row = MakeShared<FJsonObject>();
        Row->Values = Unit->AsObject()->Values;
        if (Row->HasField(TEXT("neutral")))
        {
            TArray<TSharedPtr<FJsonValue>> Ids;
            for (const auto& Trait : Row->GetArrayField(TEXT("traits")))
                Ids.Add(Trait->AsObject()->TryGetField(TEXT("id")));
            Row->SetArrayField(TEXT("traitIds"), Ids);
        }
        for (const TCHAR* Key : {TEXT("advPortrait"), TEXT("art"), TEXT("dir"), TEXT("sprite"), TEXT("body"),
            TEXT("advBody"), TEXT("scale"), TEXT("advScale"), TEXT("offsets"), TEXT("clips"), TEXT("idleLayout"),
            TEXT("footRatio"), TEXT("advFootRatio"), TEXT("skillClips"), TEXT("impactMs"), TEXT("stars"),
            TEXT("advanced"), TEXT("shards"), TEXT("advMats"), TEXT("advCost"), TEXT("costs"), TEXT("bio"),
            TEXT("ghostSockets"), TEXT("traits"), TEXT("starSkills"), TEXT("traitText"), TEXT("advText")})
            Row->RemoveField(Key);
        Units.Add(MakeShared<FJsonValueObject>(Row));
    }
    Rules->SetArrayField(TEXT("units"), Units);
    FString Text;
    FJsonSerializer::Serialize(Rules.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    FTCHARToUTF8 Bytes(*Text);
    return FCrc::MemCrc32(Bytes.Get(), Bytes.Length(), AIHash);
}

namespace
{
// Hash numeric values explicitly. Never include structure padding, object addresses or container capacity.
struct FStateDigest
{
    uint32 Value = 2166136261u;
    template<typename T> void Add(T N) { Value = (Value ^ uint32(N)) * 16777619u; }
    void Add(float) = delete;
    void Add(double) = delete;
    void Add(FFixed N)
    {
        const uint64 Bits = uint64(N.Raw());
        Add(uint32(Bits));
        Add(uint32(Bits >> 32));
    }
    template<typename... T> void operator()(T... V) { (Add(V), ...); }
    void List(const TArray<int32>& Items)
    {
        Add(Items.Num());
        for (int32 I : Items)
            Add(I);
    }
    void Source(const FMageSource& S) { (*this)(S.Serial, S.Side, S.Card, S.Cell, S.Form); }
    void Target(const FAITarget& T) { (*this)(T.Kind, T.Id, T.Cell, T.Index, T.Distance); }
};
}

uint32 FBattle::StateHash() const
{
    FStateDigest H;
    H(MatchHash(HandMode), MapId, Tick, Winner, NextSerial, NextTowerToken, Random.GetCurrentSeed(), UnitRandom.GetCurrentSeed(),
      MeteorRandom.GetCurrentSeed(), Auto, RedAuto, Haste, RedHaste, BlueSlow, Slow);
    if (HandMode) H.List(SpecialPool);
    if (!ScaleTrials.IsEmpty())
    {
        H(0x5343414c, ScaleTrials.Num());
        for (const auto& Trial : ScaleTrials)
        {
            H(Trial.Caster, Trial.Release, Trial.Targets[0], Trial.Targets[1]);
            H.List(Trial.Judged);
        }
    }
    for (int32 I = 0; I < 3; ++I)
        H(Uses[I], Ready[I], RedUses[I], RedReady[I]);
    for (const auto& C : Cards)
        H(C.Id, C.Stars, C.Advanced);
    for (int32 Side : {0,1})
    {
        H(Castle[Side], Gold[Side], Kills[Side]);
        H.List(Deck[Side]);
        if (!LegacyReplay())
        {
            // Roster order is stable. Program maps can have different insertion orders on disk.
            auto Ref = [&](const FAIRef& R) { H(R.Id, R.A, R.B); };
            H(Programs[Side].Num());
            for (int32 I = 0; I < PlayerCardCount; ++I)
                if (const auto* P = Programs[Side].Find(Cards[I].Id))
                {
                    H(Cards[I].Id, P->TemplateId, P->Rules.Num());
                    for (const auto& R : P->Rules)
                    {
                        H(R.Id, R.Conditions.Num(), R.Actions.Num());
                        Ref(R.Trigger);
                        Ref(R.Modifier);
                        if (R.Modifier.Id == FAIRef::Command)
                        {
                            const FTCHARToUTF8 Name(*R.CommandName);
                            H(FCrc::MemCrc32(Name.Get(), Name.Length()), ActiveCommands[Side].Contains(R.CommandName));
                        }
                        Ref(R.Target);
                        for (const auto& C : R.Conditions) Ref(C);
                        for (const auto& A : R.Actions) Ref(A);
                    }
                }
        }
        for (const auto& Route : TowerRoutes)
            if (const auto* Ref = TowerTargets[Side].Find(Route.Kind))
                H(Route.Kind, Ref->Id, Ref->A, Ref->B);
        if (HandMode)
        {
            for (int32 Id : Loadouts[Side].Ids) H(Id);
            if (Loadouts[Side].HasGMRanks())
                for (int32 Rank : Loadouts[Side].GMRanks) H(Rank);
            for (int32 Kind : TowerSets[Side].Kinds) H(Kind);
            const auto& Hand = Hands[Side];
            H(CastleRaces[Side], Hand.NextCastleCamp);
            for (int32 Credits : Hand.TowerCredits) H(Credits);
            H(Hand.SpecialElapsed, Hand.SpecialRandom.GetCurrentSeed());
            H(Hand.NextToken, Hand.Elapsed, Hand.RecruitReady, Hand.Random.GetCurrentSeed(), Hand.Debt, Hand.HalfGold,
              Hand.GoldRushEnd, Hand.FortuneEnd, Hand.FreeCount, Hand.FreeEnd, Hand.Doubles, Hand.Gifts.Num());
            if (Hand.LegacyArmyDefense) H(ESpecialEffect::LegacyHeavyArmor, Hand.LegacyArmyDefense);
            for (const auto& C : Hand.Gifts) H(C.Card, C.Level, C.Special);
            H(RecentLosses[Side].Num());
            for (const auto& F : RecentLosses[Side]) H(F.Card, F.Cell, F.Form, F.HandStars, F.Serial);
            for (const auto& C : Hand.Slots) H(C.Token, C.Card, C.Level, C.Special);
            for (const auto& C : Hand.Slots) if (C.NoMirror) H(0x5245504c, C.Token);
            for (int32 I = 0; I < Hand.Gifts.Num(); ++I) if (Hand.Gifts[I].NoMirror) H(0x47494654, I);
            H(Hand.Mines());
            for (const auto& C : Hand.MineCards) H(C.Token);
        }
        for (const auto& R : Reports[Side])
            H(R.Damage, R.Taken);
    }
    // Preserve historical digests exactly when neither side carries the new equipment.
    bool GearRules = false;
    if (HandMode)
        for (const auto& Kit : Loadouts)
            for (int32 Id : Kit.Ids)
                GearRules |= Id >= int32(Equipment::EEffect::SoulFlute);
    H(Tiles.Num());
    for (const auto& T : Tiles)
    {
        H(T.Side, T.Terrain, T.Marker, T.Site, T.Card, T.Tower, T.Level, T.Income, T.HP, T.MaxHP, T.Timer,
          T.Cooldown, T.BuiltTick, T.Ruin, T.Count[0], T.Count[1]);
        if (!LegacyReplay()) H(T.InitialSide);
        if (T.Count[NeutralSide]) H(NeutralSide, T.Count[NeutralSide]);
        if (GearRules) H(T.SpellDropReady[0], T.SpellDropReady[1]);
        if (T.Site == ESite::Tower && T.TowerFocus.Kind != EAITarget::None)
            H(T.TowerFocus.Kind, T.TowerFocus.Id, T.TowerFocus.Cell);
        if (T.Site == ESite::Tower)
        {
            const auto& State = T.TowerState;
            if (State.PortalUsed) H(State.PortalUsed);
            H(State.SpentGold, State.SaleToken, State.Souls, State.ReadyAt[0], State.ReadyAt[1],
              State.LaserStart, State.LaserAdvance, State.AttackSpeed.Percent, State.AttackSpeed.Until);
        }
        if (T.Ship())
        {
            const auto& S = T.TowerState.Ship;
            H(S.Owner, S.Card, S.Stars, S.Advanced, S.Cap, S.XP, S.ReviveAt, S.CaptainPower, S.CaptainRate,
              S.Attack, S.Rate, S.RateFactor, S.Phase, S.PhaseAt, S.ChargeWork, S.Souls.Num());
            for (const auto& Soul : S.Souls) H(Soul.Card, Soul.Stars, Soul.Form);
        }
        if (T.TowerState.GMPlaced) H(T.TowerState.GMPlaced);
        if (T.Garrisoned()) H(T.TowerState.GuardSerial);
        if (T.TemporaryCamp()) H(T.CampRule, T.CampStars, T.CampRefreshedUntil);
        H.List(T.Occupants);
    }
    H(Army.Num());
    for (const auto& U : Army)
    {
        if (HandMode) H(U.HandStars, U.RallyEnd, U.RallyPercent);
        if (GearRules)
        {
            const auto& E = U.Gear;
            if (E.HelmUntil) H(E.HelmUntil);
            H(E.Direct, E.FuseUsed, E.SoulUntil, E.FluteUntil, E.ContractUntil);
            if (!LegacyContract()) H(E.SpellDropPending);
            else H(E.LegacyContractImmunityUntil());
            H(E.WaxUntil, E.WaxSlow, E.SpearHits, E.MuramasaUntil);
            if (E.SoulUntil) H(E.Soul.Serial, E.Soul.Side, E.Soul.Card, E.Soul.Home, E.Soul.Form,
                               E.Soul.HandStars, E.Soul.PossessedAt, E.Soul.ReservedBy);
            H(E.Charge.Serial, E.Charge.Card, E.Charge.Side, E.Charge.Stars, E.Charge.Form, E.Charge.Attack);
            for (const auto* W : {&E.Guard, &E.Feather, &E.Earring, &E.Entry})
                H(W->Amount, W->Maximum, W->Until);
        }
        if (U.OnTower()) H(U.TowerBonus);
        if (U.LeavingCamp) H(U.LeavingCamp, U.AI.Born);
        if (FlankMovement(ReplayRules) && U.Flank.Target!=INDEX_NONE)
            H(U.Flank.Target,U.Flank.Until,U.Flank.Anchor.X,U.Flank.Anchor.Y,U.Flank.Corner.X,U.Flank.Corner.Y,U.Flank.Blocked);
        if (RTS()) H(U.Feet.X, U.Feet.Y, U.FeetCell, U.PathGoal, U.PathUntil, U.Waypoint.X, U.Waypoint.Y);
        H(U.Serial, U.Side, U.Card, U.Form, U.Cell, U.Home, U.Next, U.Progress, U.HoldEdge, U.HP, U.Cooldown,
          U.Recovery, U.ChargeTicks, U.ShieldUntil, U.Ward.Amount, U.Ward.Maximum, U.Ward.Until,
          U.Burn.NextHit, U.Burn.Until, U.Poison.NextHit, U.Poison.Until, U.DiseaseUntil, U.DiseaseMul);
        H(U.StoneStart, U.StoneUntil, U.StoneReady);
        if (Cards[U.Card].Fleet) H(U.RamReady, U.TideReady, U.FleetRelease, U.FleetTarget);
        if (U.Frost.StunUntil > 0) H(U.Frost.StunUntil);
        const auto& D = U.TowerDebuffs;
        H(D.RootUntil, D.FrogUntil, D.FrogMove, D.SlowUntil, D.SlowMul, D.AgeUntil, D.AgeMul);
        if (D.AgeUntil > 0) H(D.AgeAttackMul);
        H.List(D.AgeEnds);
        for (int32 Slot = 1; Slot <= 6; ++Slot)
            if (U.CastDuration[Slot]) H(Slot, U.CastDuration[Slot]);
        if (U.GuardUntil || U.GuardReady)
            H(U.GuardUntil, U.GuardReady);
        if (U.Curse.Active(Tick))
            H(U.Curse.Until, U.Curse.DefenseDown);
        if (U.Raised()) H(U.RaisedAt, U.ExpiresAt, U.HandStars);
        if (U.Side == NeutralSide) H(U.ExpiresAt, U.VoidBody);
        if (U.Fear.Active(Tick))
        {
            H(U.Fear.Until, U.Fear.Chance);
            if (HandMode) H(U.Fear.SourceSide);
        }
        if (Cards[U.Card].Knight.Enabled())
        {
            const auto& K = U.Knight;
            H(K.ArmyReady, K.FearReady, K.PactReady, K.Cell, K.Victim, U.SkillSlot, K.Pacts.Num());
            for (const auto& Stack : K.Pacts) H(Stack.Until, Stack.Attack);
        }
        if (Cards[U.Card].Necromancer.Enabled())
            H(U.Necromancer.RaiseReady, U.Necromancer.CurseReady, U.Necromancer.BlastReady, U.Necromancer.KingReady,
              U.Necromancer.Cell, U.SkillSlot);
        if (U.KingSummoner != INDEX_NONE)
            H(U.KingSummoner);
        if (U.SpellPoison.Active(Tick))
        {
            H.Source(U.SpellPoison.Owner);
            H(U.SpellPoison.NextHit, U.SpellPoison.Until);
        }
        H(U.SwarmReady, U.CastingUntil, U.ReviveReady, U.Bats.Start, U.Bats.Next, U.Bats.Until, U.Bats.Damage);
        H.Source(U.Bats.Owner);
        if (TypedSkillDamage() && U.Bats.Active(Tick)) H(U.Bats.Owner.Kind);
        H(U.SealReady, U.SealUntil, U.PossessedAt);
        if (Cards[U.Card].Oni.Enabled())
            H(U.Oni.BlinkReady, U.Oni.MaskReady, U.Oni.MaskUntil, U.Oni.Hits, U.Oni.Owner, U.Oni.Attack,
              U.Oni.SplitReady, U.Oni.CloneUntil, U.Oni.BladeReady, U.Oni.BladeUntil);
        if (Cards[U.Card].GhostTamer.Enabled())
        {
            const auto& GT = U.GhostTamer;
            H(GT.Souls, GT.JobCounts[1], GT.JobCounts[2], GT.JobCounts[3], GT.JobCounts[4], GT.JobCounts[5],
              GT.EnhanceBonus, GT.PulseAt, GT.BlinkReady, GT.DomainReady);
        }
        if (U.BlocksHeal(Tick)) H(U.NoHealUntil);
        if (U.Yomi.Stacks)
        {
            H.Source(U.Yomi.Owner);
            if (TypedSkillDamage()) H(U.Yomi.Owner.Kind);
            H(U.Yomi.Stacks, U.Yomi.Next, U.Yomi.Until, U.Yomi.Damage, U.Yomi.CurseTicks);
        }
        const auto& F = U.Frost;
        H(F.Entered, F.Left, F.NextFreeze, F.FrozenAt, F.Until, F.ChillUntil, F.ChillMove, F.ChillAttack);
        H.Source(U.Infection.Owner);
        H(U.Infection.Start, U.Infection.NextHit, U.Infection.Until, U.Infection.AuraAt,
          U.Bomber.RunTicks, U.Bomber.DecayAt, U.Bomber.BlastAt, U.BlizzardCell, U.BlizzardReady,
          U.Fireball.Cell, U.Fireball.Start, U.Fireball.ReadyAt, U.Mage.Slot, U.Mage.Start, U.Mage.Cell,
          U.Mage.Target, U.Mage.MeteorReady, U.Mage.TeleportReady, U.Mage.Stacks, U.Mage.Until);
        H(U.SpellBurns.Num());
        for (const auto& B : U.SpellBurns)
        {
            H.Source(B.Owner);
            H(B.NextHit, B.Until, B.TowerPower);
        }
        H(U.Monk.Slot, U.Monk.Start, U.Angel.Slot, U.Angel.Start, U.Angel.Cell, U.Angel.Target, U.Angel.SwordUntil);
        H.List(U.Monk.Targets);
        for (int32 T : U.Monk.ReadyAt) H(T);
        for (int32 T : U.Angel.ReadyAt) H(T);
        const auto& S = U.AI;
        if (S.RallyCell != INDEX_NONE) H(S.RallyCell);
        H(S.Born, S.Decisions, S.LastRule, S.Current, S.SelectedCell, S.Last, S.Revived, S.Fired,
          S.Locked, S.Action, S.Until, S.Left, S.Order.Kind, S.Order.Slot, S.Order.Step, S.Order.Wait, S.Order.Focused);
        H.Target(S.Selected);
        H.Target(S.Order.Target);
        H(S.NextDecision, S.Plan.Kind, S.Plan.Slot, S.Plan.Step, S.Plan.Wait, S.Plan.Focused);
        H.Target(S.Plan.Target);
        H.List(S.Cooldowns);
    }
    if (!GhostDomains.IsEmpty())
    {
        H(0x47444f4d, GhostDomains.Num());
        for (const auto& D : GhostDomains)
            H(D.Caster, D.Side, D.Cell, D.Radius, D.Start, D.End, D.SlowFraction, D.HealReduceFraction);
    }
    for (const auto& Banner : ArmyBanners)
        H(8, Banner.Owner.Caster, Banner.Owner.Side, Banner.Owner.Card, Banner.Owner.Form, Banner.Owner.Cell, Banner.End);
    H(Fallen.Num());
    for (const auto& F : Fallen) H(F.Side, F.Card, F.Cell, F.Home, F.Form, F.ReservedBy, F.PossessedAt);
    if (HandMode)
    {
        for (const auto& F : Fallen) H(F.HandStars, F.Serial);
        if (GearRules) for (const auto& F : Fallen) H(F.Direct);
        if (HasSet(0, Equipment::DawnHymn) || HasSet(1, Equipment::DawnHymn))
            for (const auto& F : Fallen) H(F.FallenAt);
        if (!RuleEffects.IsEmpty())
        {
            H(0x52554c45, RuleEffects.Num());
            for (const auto& R : RuleEffects) H(R.Effect, R.Side, R.End, R.First, R.Second, R.Value, R.Claimed);
        }
        H(HandZones.Num());
        for (const auto& Field : HandZones) H(Field.Effect, Field.Side, Field.Cell, Field.Start, Field.End, Field.Power);
    }
    H.List(PendingRevives);
    for (const auto& B : Blizzards)
    {
        if (B.Stopped != INDEX_NONE) continue;
        H(1, B.Source, B.Cell, B.Release, B.End, B.Hits.Num());
        if (TypedSkillDamage()) H(B.Kind);
        TArray<int32> Keys;
        B.Hits.GetKeys(Keys);
        Keys.Sort();
        for (int32 Key : Keys) H(Key, B.Hits.FindChecked(Key));
    }
    for (const auto& V : Volleys) { H(2, V.Center, V.Next, V.Launched); H.Source(V.Owner); }
    for (const auto& F : Fireballs)
        if (F.Contact > Tick) { H(3, F.TargetCell, F.Launch, F.Contact); H.Source(F.Owner); }
    for (const auto& M : Meteors)
        if (M.Contact > Tick)
        {
            H(4, M.Cell, M.Launch, M.Contact);
            H.Source(M.Owner);
            if (M.BombDamage) H(6, M.BombDamage);
            if (M.FrostPower > 0) H(9, M.FrostPower);
        }
    for (const auto& F : HolyFields) { H(5, F.Cell, F.Start, F.End); H.Source(F.Owner); if (TypedSkillDamage()) H(F.Owner.Kind); }
    for (const auto& F : MortarFires) H(7, F.Source, F.Side, F.Cell, F.Start, F.End, F.Power);
    return H.Value;
}
}
