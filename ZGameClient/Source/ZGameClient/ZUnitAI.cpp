#include "ZUnitAI.h"
#include "ZBattle.h"
#include "Algo/Count.h"

namespace ZGame
{
namespace
{
using Kind = EAITarget;
using Intent = EAIIntent;

// Slot 5 is the innate trait, available even at zero stars. Slot 6 is the promotion.
constexpr int32 CastRank(int32 Slot) { return Slot == 5 ? 0 : Slot; }

bool Nearer(const FAITarget& A, const FAITarget& B)
{
    if (A.Distance != B.Distance)
        return A.Distance < B.Distance;
    if (A.Kind != B.Kind)
        return A.Kind == Kind::Unit;
    return A.Id != B.Id ? A.Id < B.Id : A.Cell < B.Cell;
}

FAITarget UnitTarget(const FBattle& G, const FSoldier& Me, int32 Index)
{
    const auto& T = G.Army[Index];
    return {Kind::Unit, T.Serial, T.Cell, Index, G.Reach(Me, T)};
}

FFixed HP(const FBattle& G, const FAITarget& T, bool Percent = false)
{
    if (T.Kind == Kind::Unit)
    {
        const auto& V = G.Army[T.Index];
        return Percent ? 100 * V.HP / G.MaxHP(V) : V.HP;
    }
    const auto& Tile = G.Tiles[T.Cell];
    return Percent ? 100 * Tile.HP / Tile.MaxHP : Tile.HP;
}

bool IsObjective(const FBattle& G, int32 Side, int32 Origin, const FAIRef& Selector, const FAITarget& Target, int32 RallyCell)
{
    const auto& Tile = G.Tiles[Target.Cell];
    if (Selector.RadiusTarget())
    {
        if ((G.RTS() ? Target.Distance : FFixed(G.Distance(Origin, Target.Cell))) > Selector.A)
            return false;
        if (Selector.Id == FAIRef::RallyEnemy &&
            (Target.Kind != Kind::Unit || !G.Tiles.IsValidIndex(RallyCell) || (G.RTS() ? G.ToCell(G.Army[Target.Index],RallyCell) : FFixed(G.Distance(RallyCell, Target.Cell))) > Selector.A))
            return false;
        if (Target.Kind == Kind::Unit)
            return G.Army[Target.Index].Side != Side;
        if (Target.Kind != Kind::Building || Selector.Id == FAIRef::NearestUnitInRadius)
            return false;
        return Selector.Id == FAIRef::NearestInRadiusWithCastle || Selector.Id == FAIRef::LowestHPInRadius
            ? Tile.IsEnemyBuilding(Side) : Tile.IsEnemySkillBuilding(Side);
    }
    // Capture recolors an undefended tile immediately. A contested friendly
    // tile still belongs to us, even when it is beyond the opening border.
    if (Target.Kind == Kind::Unit)
        return Selector.Id == FAIRef::NearestInvader && G.Army[Target.Index].Side != Side &&
               (Tile.InitialSide == Side || Tile.Side == Side);
    if (Target.Kind != Kind::Building || Tile.Side != 1 - Side || Tile.HP <= 0)
        return false;
    switch (Selector.Id)
    {
    case FAIRef::NearestEnemyMine: return Tile.Site == ESite::Mine;
    case FAIRef::NearestEnemyTower: return Tile.Site == ESite::Tower;
    case FAIRef::NearestInvader: return Tile.InitialSide == Side && Tile.Site != ESite::Empty;
    case FAIRef::EnemyCastle: return Tile.Site == ESite::Castle;
    default: return false;
    }
}

// Callers supply only legal candidates, nearest first, with deterministic ties.
FAITarget SelectTarget(const FBattle& G, int32 Side, int32 Origin, const FAIRef& R, TConstArrayView<FAITarget> Pool,
                       const FRandomStream& Random, int32 RallyCell = INDEX_NONE)
{
    if (Pool.IsEmpty())
        return {};
    if (R.Id == 1)
        return Pool[BattleRandom::Range(Random, 0, Pool.Num() - 1)];
    FAITarget Best;
    for (const auto& T : Pool)
    {
        if (R.Id == FAIRef::NearestEnemyUnit && T.Kind == Kind::Unit && G.Army[T.Index].Side != Side)
            return T;
        // Directed casts may only use objectives already admitted by this spell.
        if (R.Id >= FAIRef::NearestEnemyMine && IsObjective(G, Side, Origin, R, T, RallyCell))
        {
            if (R.Id == FAIRef::LowestHPInRadius)
            {
                if (Best.Kind == Kind::None || HP(G, T) < HP(G, Best))
                    Best = T;
                continue;
            }
            if (R.Id != FAIRef::NearestInvader || T.Kind == Kind::Unit)
                return T;
            if (Best.Kind == Kind::None)
                Best = T;
        }
        if (R.Id == 3 || R.Id == 4 || R.Id == 8)
        {
            if (Best.Kind == Kind::None || (R.Id == 8 ? T.Distance > Best.Distance :
                R.Id == 3 ? HP(G, T) < HP(G, Best) : HP(G, T) > HP(G, Best)))
                Best = T;
        }
        else if (R.Id == 9 || (R.Id == 5 && HP(G, T, true) >= 100) || (R.Id == 6 && HP(G, T, true) < R.A) ||
                 (R.Id == 7 && HP(G, T, true) >= R.A) ||
                 (R.Id == 10 && T.Kind == Kind::Unit && G.Cards[G.Army[T.Index].Card].JobId == R.A) ||
                 (R.Id == 11 && T.Kind == Kind::Unit && G.Race(G.Army[T.Index]) == R.A))
            return T;
    }
    return Best;
}

using FCellOptions = TArray<int32, TInlineAllocator<24>>;
FAITarget SelectCell(const FBattle& G, int32 Side, int32 Origin, const FAIRef& R, FCellOptions& Options,
                     const FRandomStream& Random)
{
    if (Options.IsEmpty())
        return {};
    Options.Sort([&](int32 A, int32 B)
    {
        const int32 D = G.Distance(Origin, A) - G.Distance(Origin, B);
        return D ? (R.Id == 15 || R.Id == 18 || R.Id == 20 ? D > 0 : D < 0) : (Side ? A > B : A < B);
    });
    if (R.Id == 15)
    {
        const int32 Far = G.Distance(Origin, Options[0]);
        Options.RemoveAll([&](int32 Cell) { return G.Distance(Origin, Cell) < Far; });
    }
    return {Kind::Cell, -1, Options[R.Id <= 15 ? BattleRandom::Range(Random, 0, Options.Num() - 1) : 0]};
}

bool Debuff(const FBattle& G, const FSoldier& U, int32 Id)
{
    const int32 Now = G.Tick;
    switch (Id)
    {
    case 101: return U.Burn.Active(Now) || !U.SpellBurns.IsEmpty();
    case 102: return U.Frost.Frozen(Now);
    case 104: return U.Poisoned(Now);
    case 105: return U.Infection.Active(Now);
    case 106: return U.TowerDebuffs.Aged(Now);
    case 107: return U.Diseased(Now);
    case 108: return U.Frost.OnIce() || U.Frost.Chilled(Now);
    case 110: return U.BlocksHeal(Now);
    case 111: return U.Yomi.Active(Now);
    case 119: return U.Bats.Active(Now);
    case 118: return U.Sealed(Now) || U.Gear.Contract(Now);
    case 120: return U.Fear.Active(Now) || G.TowerAuras(U).BellFear.FromAura();
    default: return false;
    }
}
}

bool FBattle::ValidTowerTargets(const TMap<int32, FAIRef>& Targets) const
{
    for (const auto& Pair : Targets)
        if (TowerRoot(Pair.Key) == INDEX_NONE || !AI.ValidTowerTarget(Pair.Value))
            return false;
    return true;
}

FAITarget FBattle::PickTowerTarget(int32 Cell, TConstArrayView<int32> HostileTowers, int32 Range, bool Physical, bool GroundOnly)
{
    auto& Site = Tiles[Cell];
    const auto& Row = Towers[Site.Tower];
    TArray<FAITarget, TInlineAllocator<12>> Pool;
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        const auto& U = Army[I];
        if (U.Side == Site.Side || U.HP <= 0 || U.Invincible(Tick))
            continue;
        const auto& Spec = Cards[U.Card].Spec(U.Form);
        if ((Physical && Spec.Ghost.ImmunePhysical) || (GroundOnly && Spec.Flying))
            continue;
        const FFixed D = RTS() ? ToCell(U, Cell) : FFixed(Distance(Cell, U.Cell));
        if (D <= Range)
            Pool.Add({Kind::Unit, U.Serial, U.Cell, I, D});
    }
    for (int32 Other : HostileTowers)
    {
        const FFixed D = RTS() ? FFixed::FromRaw(GroundLength((Cell%Cols-Other%Cols)*GridScale,(Cell/Cols-Other/Cols)*GridScale)) : FFixed(Distance(Cell, Other));
        if (D <= Range)
            Pool.Add({Kind::Building, Tiles[Other].BuiltTick, Other, INDEX_NONE, D});
    }
    if (Pool.IsEmpty())
    {
        Site.TowerFocus = {};
        return {};
    }
    Pool.Sort(Nearer);
    auto Pick = [&](const FAIRef& R) -> FAITarget
    {
        if (R.Id == 2 || R.Id == 13)
        {
            const auto& Old = Site.TowerFocus;
            for (const auto& T : Pool)
                if (R.Id == 13 ? T.Cell == Old.Cell :
                    T.Kind == Old.Kind && T.Id == Old.Id && (T.Kind == Kind::Unit || T.Cell == Old.Cell))
                    return T;
            return {};
        }
        if (R.Id >= 12 && R.Id <= 18)
        {
            // Random cells must be attackable. A crowded cell still gets one vote.
            FCellOptions Options;
            for (const auto& T : Pool)
                if ((R.Id != 14 || T.Distance == 1) && (R.Id < 17 || T.Kind == Kind::Unit))
                    Options.AddUnique(T.Cell);
            const auto Chosen = SelectCell(*this, Site.Side, Cell, R, Options, UnitRandom);
            for (const auto& T : Pool)
                if (T.Cell == Chosen.Cell)
                    return T;
            return {};
        }
        return SelectTarget(*this, Site.Side, Cell, R, Pool, UnitRandom);
    };

    const FAIRef Default{Row->GetIntegerField(TEXT("seek"))};
    const auto* Custom = TowerTargets[Site.Side].Find(Row->GetIntegerField(TEXT("kind")));
    const auto& Preferred = Custom ? *Custom : Default;
    FAITarget Chosen = Pick(Preferred);
    if (Chosen.Kind == Kind::None && Preferred != Default)
        Chosen = Pick(Default);
    // A cannon with no enemy-occupied cell may still exchange fire with an enemy tower.
    if (Chosen.Kind == Kind::None)
        Chosen = Pool[0];
    Site.TowerFocus = Preferred.Id == 2 || Preferred.Id == 13
        ? FAITarget{Chosen.Kind, Chosen.Id, Chosen.Cell} : FAITarget{};
    return Chosen;
}

// Resolve replacements and unlocks before checking the flag. Unknown skills cannot
// become automatic merely because there is no entry for them in the AI catalog.
ECastMode FUnitSpec::CastMode(int32 Slot, int32 Stars) const
{
    if (Slot < 1 || Slot > 6 || (Slot <= 4 && Slot > Stars))
        return ECastMode::Unavailable;
    auto Native = [](bool Active) { return Active ? ECastMode::AI : ECastMode::Automatic; };
    if (Knight.Enabled())
    {
        // 1044 modifies the trait in place. Both forms cast army on slot 5.
        if (Slot == Knight.Army || Slot == Knight.Fear)
            return ECastMode::AI;
        if (Slot == Knight.Pact)
            return ECastMode::Automatic;
    }
    if (Necromancer.Enabled())
    {
        if (Slot == FNecromancerRules::Raise)
            return ECastMode::AI;
        if (Slot == FNecromancerRules::Curse || Slot == FNecromancerRules::Blast ||
            (Slot == FNecromancerRules::King && Necromancer.Promoted))
            return ECastMode::Automatic;
    }
    if (Slot == Vampire.Slot || (Slot == 6 && Vampire.Revive > 0))
        return ECastMode::Automatic;
    if ((Slot == FRaiseShieldRules::Slot && RaiseShield.Enabled()) ||
        (Slot == 5 && Gargoyle.Duration) || Slot == Ghost.SealSlot ||
        (Slot == FGhostRules::PossessSlot && Ghost.PossessRank && Ghost.PossessRange) ||
        (Oni.Enabled() && (Slot == FOniRules::Blade || Slot == FOniRules::Blink || Slot == FOniRules::Split ||
                           (Slot == FOniRules::Mask && Oni.MaskDuration))))
        return ECastMode::AI;
    if (Fleet && (Slot == 5 || Slot == 2))
        return ECastMode::Automatic;
    if (GhostTamer.Enabled())
    {
        if (Slot == GhostTamer.BlinkSlot)
            return Native(GhostTamer.BlinkActive);
        if (Slot == FGhostTamerRules::Domain && GhostTamer.HasDomain())
            return Native(GhostTamer.DomainActive);
    }
    if (Fireball.Enabled())
    {
        if (Slot == Blizzard.Slot)
            return Native(Blizzard.Active);
        if ((Slot == FFireballRules::Slot && Fireball.Active) ||
            (Slot == FMageRules::Meteor && Mage.Count && Mage.MeteorActive) ||
            (Slot == Mage.TeleportSlot && Mage.TeleportActive))
            return ECastMode::AI;
    }
    for (const auto& S : Monk.Spells)
        if (S.Slot == Slot)
            return Native(S.Active);
    for (const auto& S : Angel.Spells)
        if (S.Slot == Slot && S.Unlocked(Stars))
            return Native(S.Active);
    if (Bomber.Enabled())
    {
        if (Slot == Bomber.LiveSlot(Stars))
            return Native(Slot == FBomberRules::Upgrade ? Bomber.UpgradeActive : Bomber.BlastActive);
        if (Slot == FBomberRules::OnDeath && Bomber.DeathBlast)
            return Native(Bomber.DeathBlastActive);
    }
    if (ChargeMs && Slot == Cavalry.Slot)
        return Native(Cavalry.Active);
    return ECastMode::Unavailable;
}

bool FUnitSpec::AllowsCast(int32 Slot, int32 Stars, const FAIOrder& Order) const
{
    const ECastMode Mode = CastMode(Slot, Stars);
    // Action 1:0 is resolved to a concrete, eligible slot by the brain before execution.
    if (Order.Kind == EAIIntent::Cast)
        return Mode == ECastMode::AI && Order.Slot == Slot;
    return Mode == ECastMode::Automatic &&
           !(Order.Kind == EAIIntent::Mute && (!Order.Slot || Order.Slot == Slot));
}

FUnitBrain::FUnitBrain(FBattle& Battle, FSoldier& Soldier)
    : G(Battle), U(Soldier), Program(G.ProgramFor(U.Side, U.Card)), State(U.AI)
{
    if (State.Born < 0)
        State.Born = G.Tick;
}

bool FUnitBrain::Valid(FAITarget& T) const
{
    if (T.Kind == Kind::Unit)
    {
        if (!G.Army.IsValidIndex(T.Index) || G.Army[T.Index].Serial != T.Id)
            T.Index = G.Army.IndexOfByPredicate([&](const FSoldier& V) { return V.Serial == T.Id; });
        if (T.Index < 0 || G.Army[T.Index].HP <= 0 ||
            (G.Army[T.Index].Side != U.Side && G.Army[T.Index].Invincible(G.Tick)))
            return false;
        T = UnitTarget(G, U, T.Index);
        return true;
    }
    if (!G.Tiles.IsValidIndex(T.Cell))
        return false;
    const auto& Tile = G.Tiles[T.Cell];
    T.Distance = G.ToCell(U,T.Cell);
    return T.Kind == Kind::Cell || (T.Kind == Kind::Building && !G.Cards[U.Card].ReapSoul && Tile.Site != ESite::Empty &&
           Tile.BuiltTick == T.Id && Tile.HP > 0 && Tile.Side != U.Side);
}

void FUnitBrain::Scan()
{
    if (Scanned)
        return;
    Scanned = true;
    const FFixed Range = FMath::Max(FFixed(1), G.AttackRange(U));
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const auto& T = G.Army[I];
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(G.Tick) || G.Distance(U.Cell, T.Cell) > Range + 2)
            continue;
        const FFixed D = G.Reach(U, T);
        if (D <= Range)
            Enemies.Add({Kind::Unit, T.Serial, T.Cell, I, D});
    }
    for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
    {
        const auto& T = G.Tiles[Cell];
        if (T.Site == ESite::Empty || T.Side == U.Side || T.HP <= 0)
            continue;
        const FFixed D = G.ToCell(U,Cell);
        if (D <= Range)
            Enemies.Add({Kind::Building, T.BuiltTick, Cell, -1, D});
    }
    Enemies.Sort(Nearer);
}

bool FUnitBrain::Condition(const FAIRef& R)
{
    const int32 Id = R.Id;
    const auto& Card = G.Cards[U.Card];
    const FFixed Life = 100 * U.HP / G.MaxHP(U);
    auto& T = State.Selected;
    auto Gain = [&](const FSoldier& V)
    {
        const auto Buffs = G.Auras(V);
        return (G.Tick >= 0 && G.Tick < G.HasteEnd(V.Side)) || V.WardFraction(G.Tick) > 0 || V.Invincible(G.Tick) || V.Angel.Sword(G.Tick) ||
               V.Guarding(G.Tick) || V.Oni.BladeActive(G.Tick) || V.Oni.Stacks(G.Tick) || V.GhostTamer.Souls > 0 || V.Mage.Marks(G.Tick) > 0 || Buffs.Arcane > 0 ||
               Buffs.AttackMultiplier() > 1 || Buffs.Defense > 0 || Buffs.Blood > 0 || V.Knight.Bonus(G.Tick) > 0 ||
               G.FortuneTicks(V.Side) > 0;
    };
    switch (Id)
    {
    case 1: return !Dead && Life < R.A;
    case 2: return Dead;
    case 3: return !Dead && Life >= R.A;
    case 4: return Valid(T) && HP(G, T, true) < R.A;
    case 5: return T.Kind != Kind::None && !Valid(T);
    case 6: return Valid(T) && HP(G, T, true) >= R.A;
    case 7: return Card.JobId == R.A;
    case 8: return Valid(T) && T.Kind == Kind::Unit && G.Cards[G.Army[T.Index].Card].JobId == R.A;
    case 9: return G.Race(U) == R.A;
    case 10: return Valid(T) && T.Kind == Kind::Unit && G.Race(G.Army[T.Index]) == R.A;
    case 11: return Debuff(G, U, R.A);
    case 12: return Valid(T) && T.Kind == Kind::Unit && Debuff(G, G.Army[T.Index], R.A);
    case 13: return Gain(U);
    case 14: return Valid(T) && T.Kind == Kind::Unit && Gain(G.Army[T.Index]);
    case 25: case 26:
        Scan();
        return Id == 25 ? Enemies.Num() < R.A : Enemies.Num() >= R.A;
    case 29: return Valid(T);
    case FAIRef::TargetIsTower:
    case FAIRef::TargetIsNotTower:
    {
        if ((T.Kind != Kind::Unit && T.Kind != Kind::Building) || !Valid(T))
            return false;
        const bool IsTower = T.Kind == Kind::Building && G.Tiles[T.Cell].Site == ESite::Tower;
        return Id == FAIRef::TargetIsTower ? IsTower : !IsTower;
    }
    case FAIRef::CorpsesAtLeast:
    case FAIRef::CorpsesBelow:
    {
        // Reservations restrict revival, but the remains still exist until consumed.
        const int32 Count = Algo::CountIf(G.Fallen, [&](const FFallenUnit& F)
            { return G.Distance(U.Cell, F.Cell) <= 1; });
        return Id == FAIRef::CorpsesAtLeast ? Count >= R.A : Count < R.A;
    }
    default: break;
    }
    if (Id >= 15 && Id <= 20)
    {
        int32 Count = 0;
        for (const auto& V : G.Army)
            if (&V != &U && V.HP > 0 && !V.VoidBody && (V.Side != U.Side) == (Id <= 17) && (G.RTS() ? G.Reach(U,V) : FFixed(G.Distance(U.Cell, V.Cell))) <= R.A)
                ++Count;
        return Id % 3 == 0 ? Count < R.B : Id % 3 == 1 ? Count == 0 : Count > R.B;
    }
    Gather();
    for (const auto& S : Abilities)
    {
        if (R.A && R.A != S.Slot)
            continue;
        const int32 Remaining = FMath::Max(0, S.ReadyAt - G.Tick);
        const bool Ready = !U.Sealed(G.Tick) && !U.TowerDebuffs.Frog(G.Tick) &&
                           !Remaining && S.TargetCount() > 0 && (R.A || S.DefaultReady);
        const int32 Duration = U.CastDuration[S.Slot] > 0 ? U.CastDuration[S.Slot] : S.Cooldown;
        const FFixed Percent = Duration > 0 ? FMath::Min(FFixed(100), FFixed(100) * Remaining / Duration) : 0;
        if ((Id == 21 && Ready) || (Id == 22 && !Ready) || (Id == 23 && Percent >= R.B) ||
            (Id == 24 && Percent < R.B) || (Id == 27 && S.TargetCount() < R.B) ||
            (Id == 28 && S.TargetCount() >= R.B))
            return true;
    }
    return false;
}

bool FUnitBrain::Conditions(const FAIRule& Rule)
{
    bool All = true;
    for (const auto& R : Rule.Conditions)
    {
        if (R.Id == FAIRef::Or)
        {
            if (All)
                return true;
            All = true;
        }
        else if (All && R.Id != FAIRef::And)
            All = Condition(R);
    }
    return All;
}

bool FUnitBrain::Matches(const FAIRef& R, int32 Cell) const
{
    const auto& T = G.Tiles[Cell];
    if (R.Id == FAIRef::ReturnToRally)
        return Cell == State.RallyCell;
    if (R.Id == FAIRef::Reclaim)
        return T.InitialSide == U.Side && (T.Side == 1 - U.Side ||
            T.Occupants.ContainsByPredicate([&](int32 I)
            { return G.Army[I].Side == 1 - U.Side && G.Army[I].HP > 0; }));
    auto Typed = [&](int32 Side)
    {
        const ESite Types[] = {ESite::Empty, ESite::Empty, ESite::Castle, ESite::Mine, ESite::Tower, ESite::Camp};
        return T.Side == Side && (R.A == 1 || (R.A >= 2 && R.A <= 5 && T.Site == Types[R.A] && T.HP > 0));
    };
    const int32 Id = R.Id >= 14 ? R.Id - 7 : R.Id;
    if (Id == 6 || Id == 8)
        return Typed(Id == 6 ? 1 - U.Side : U.Side);
    const int32 Filter = Id == 7 ? R.A : R.B;
    if (Id == 9 ? !Typed(U.Side) : Filter != 1 && T.Side != (Filter == 2 ? U.Side : 1 - U.Side))
        return false;
    for (int32 I : T.Occupants)
    {
        const auto& V = G.Army[I];
        if (&V == &U || V.HP <= 0 || (V.Side != U.Side && V.Invincible(G.Tick)) || (V.Side == U.Side) != (Id >= 12))
            continue;
        const auto& Card = G.Cards[V.Card];
        if (Id < 10 || (Id % 2 ? G.Race(V) : Card.JobId) == R.A)
            return true;
    }
    return false;
}

bool FUnitBrain::EligibleCell(const FAIAbility& Skill, int32 Cell) const
{
    return Skill.Cells.Contains(Cell) || Skill.Buildings.Contains(Cell) ||
           Skill.Eligible.ContainsByPredicate([&](int32 I) { return G.InArea(G.Army[I],Cell); });
}

FAITarget FUnitBrain::Pick(const FAIRef& R, const FAIAbility* Skill, bool Attack)
{
    if (R.Id >= 12 && R.Id <= 20)
    {
        auto Eligible = [&](int32 Cell)
        {
            return Cell >= 0 && (!Skill || EligibleCell(*Skill, Cell));
        };
        const int32 Range = Skill ? int32(Skill->Range) : FMath::Max(1, int32(G.AttackRange(U)));
        if (R.Id == 13 || R.Id == 16)
        {
            const int32 Cell = R.Id == 13 ? State.SelectedCell : U.Cell;
            return Eligible(Cell) ? FAITarget{Kind::Cell, -1, Cell} : FAITarget{};
        }
        FCellOptions Options;
        for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
        {
            const int32 D = G.Distance(U.Cell, Cell);
            if ((!Skill && D > Range) || !Eligible(Cell) || (R.Id == 14 && D != 1))
                continue;
            if (R.Id >= 17 && !(R.Id <= 18 && Skill && Skill->Buildings.Contains(Cell)) &&
                !G.InTarget(Cell).ContainsByPredicate([&](int32 I)
                { const auto& V = G.Army[I]; return &V != &U && V.HP > 0 && (V.Side == U.Side || !V.Invincible(G.Tick)) &&
                    (!Attack || G.CanBasicAttack(U, V)) &&
                    (V.Side != U.Side) == (R.Id <= 18); }))
                continue;
            Options.Add(Cell);
        }
        return SelectCell(G, U.Side, U.Cell, R, Options, G.UnitRandom);
    }
    if (R.Id == 2 || !R.Id)
    {
        auto T = State.Selected;
        if (!Valid(T) || (Skill && !(T.Kind == Kind::Unit && Skill->Eligible.Contains(T.Index)) &&
            !(T.Kind == Kind::Building && Skill->Buildings.Contains(T.Cell))))
            return {};
        return T;
    }
    FPool Candidates;
    if (Skill)
    {
        for (const int32 I : Skill->Eligible)
            Candidates.Add(UnitTarget(G, U, I));
        for (const int32 Cell : Skill->Buildings)
        {
            const auto& Tile = G.Tiles[Cell];
            Candidates.Add({Kind::Building, Tile.BuiltTick, Cell, -1, G.ToCell(U,Cell)});
        }
        if (!G.RTS() && R.RadiusTarget())
            for (auto& T : Candidates)
                T.Distance = G.Distance(U.Cell, T.Cell);
        Candidates.Sort(Nearer);
    }
    else if (Attack)
    {
        // Keep the full scan for count conditions. Only the attack selector filters immunity.
        Scan();
        for (const auto& T : Enemies)
            if (T.Kind != Kind::Unit || G.CanBasicAttack(U, G.Army[T.Index]))
                Candidates.Add(T);
    }
    else
        Scan();
    const auto& Pool = Skill || Attack ? Candidates : Enemies;
    return SelectTarget(G, U.Side, U.Cell, R, Pool, G.UnitRandom, State.RallyCell);
}

bool FUnitBrain::Approach(FAIOrder& Order)
{
    auto& T = Order.Target;
    if (!Valid(T))
        return false;
    const auto* Other = T.Kind == Kind::Unit ? &G.Army[T.Index] : nullptr;
    if (Other && !G.CanBasicAttack(U, *Other))
        return false;
    const FFixed Range = G.AttackRange(U);
    const FFixed Reach = Other ? Range : FMath::Max(FFixed(1), Range);
    const bool Stand = G.Tiles[U.Cell].Site == ESite::Empty;
    Order.Step = INDEX_NONE;
    Order.Wait = false;
    if (G.RTS())
    {
        // Melee makes contact at the bodies, ranged weapons use centre distance.
        const int32 Radius = G.BodyRadius(U);
        bool Close = T.Distance <= Range;
        if (Other)
            Close |= T.Distance.Raw() <= Radius + G.BodyRadius(*Other) + 800;
        else if (T.Kind == Kind::Building && G.RequiresBuildingContact(U))
            Close = G.TouchesBuilding(U, T.Cell);
        else
        {
            const auto D = G.FeetXY(U) - G.CenterXY(T.Cell);
            Close |= GroundLength(FMath::Max(0,FMath::Abs(D.X)-G.GridScale/2),
                                  FMath::Max(0,FMath::Abs(D.Y)-G.GridScale/2)) <= Radius + 800;
        }
        if (!Close) Order.Step = T.Cell;
        return Close || !U.OnTower();
    }
    if (U.Next >= 0)
    {
        // Only a ranged attacker may plant its feet between centers.
        if (Range <= 0 || !Stand || T.Distance > Reach)
            Order.Step = U.Next;
        return true;
    }
    const int32 Goal = Other ? G.EngageCell(*Other) : T.Cell;
    const bool Close = T.Distance <= Reach || (Other && Other->HoldEdge && Range <= 0 && U.Cell == Goal);
    if (U.OnTower()) return Close; // Never reserve a route, even when following a locked target.
    if (Other && Other->Next == U.Cell && !Other->HoldEdge)
    {
        Order.Wait = !Close;
        return true;
    }
    if (Stand && Close)
        return true;
    if (Other && Range <= 0)
    {
        // On a triangle, chasing each other's departure cells can repeat forever.
        // Meet at the reserved endpoint when it is one legal step away.
        const bool Flying = G.Cards[U.Card].Spec(U.Form).Flying;
        if (!Other->HoldEdge && Other->Next >= 0 && G.Distance(U.Cell, Other->Next) == 1 &&
            G.Tiles[Other->Next].CanStand(U.Side, Flying))
        {
            Order.Step = Other->Next;
            return true;
        }
        if (!G.Tiles[Goal].CanStand(U.Side, Flying))
            return false;
    }
    Order.Step = G.Route(U, Goal, Reach, false);
    return Order.Step >= 0 || Close;
}

FAIOrder FUnitBrain::AttackObjective(const FAIRef& Selector, bool Focused)
{
    FPool Targets;
    const bool ByCell = Selector.RadiusTarget();
    if (Selector.Id == FAIRef::NearestInvader || ByCell)
        for (int32 I = 0; I < G.Army.Num(); ++I)
        {
            const auto& V = G.Army[I];
            FAITarget T{Kind::Unit, V.Serial, V.Cell, I};
            if (G.RTS()) T.Distance = G.Reach(U,V);
            if (G.CanBasicAttack(U, V) && IsObjective(G, U.Side, U.Cell, Selector, T, State.RallyCell))
            {
                if (!G.RTS()) T.Distance = ByCell ? G.Distance(U.Cell, V.Cell) : G.Reach(U, V);
                Targets.Add(T);
            }
        }
    for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
    {
        const auto& Tile = G.Tiles[Cell];
        if (Tile.Site == ESite::Empty)
            continue;
        FAITarget T{Kind::Building, Tile.BuiltTick, Cell};
        if (G.RTS()) T.Distance = G.ToCell(U,Cell);
        if (IsObjective(G, U.Side, U.Cell, Selector, T, State.RallyCell))
        {
            if (!G.RTS()) T.Distance = ByCell ? G.Distance(U.Cell, Cell) : G.ToCell(U,Cell);
            Targets.Add(T);
        }
    }
    Targets.Sort([&](const FAITarget& A, const FAITarget& B)
    {
        // Radius filtering precedes ranking. Equal life keeps the usual distance and stable tie breaks.
        if (Selector.Id == FAIRef::LowestHPInRadius)
        {
            const FFixed LifeA = HP(G, A), LifeB = HP(G, B);
            if (LifeA != LifeB)
                return LifeA < LifeB;
        }
        if (ByCell && A.Distance != B.Distance)
            return A.Distance < B.Distance;
        if (A.Kind != B.Kind)
            return A.Kind == Kind::Unit;
        if (A.Kind == Kind::Unit)
            return Nearer(A, B);
        if (A.Distance != B.Distance)
            return A.Distance < B.Distance;
        return U.Side ? A.Cell > B.Cell : A.Cell < B.Cell;
    });
    for (const auto& Target : Targets)
    {
        FAIOrder Order{Intent::Attack, Target};
        Order.Focused = Focused;
        if (Approach(Order))
        {
            State.Selected = Order.Target;
            return Order;
        }
    }
    return {};
}

FAIOrder FUnitBrain::Reclaim()
{
    if (G.RTS()) return AttackObjective({FAIRef::NearestInvader}, false);
    TArray<int32, TInlineAllocator<12>> Lost;
    for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
        if (Matches({FAIRef::Reclaim}, Cell))
            Lost.Add(Cell);
    Lost.Sort([&](int32 A, int32 B)
    {
        const int32 D = G.Distance(U.Cell, A) - G.Distance(U.Cell, B);
        return D ? D < 0 : (U.Side ? A > B : A < B);
    });
    for (const int32 Cell : Lost)
    {
        FAIOrder Order{Intent::Move, {Kind::Cell, INDEX_NONE, Cell}};
        if (U.Next >= 0 || U.Cell == Cell)
            return Order;
        const int32 Range = G.Tiles[Cell].Site == ESite::Empty ? 0 : 1;
        if (Range && G.Distance(U.Cell, Cell) == 1 && G.Tiles[U.Cell].Site == ESite::Empty)
            return Order;
        Order.Step = G.Route(U, Cell, Range, false);
        if (Order.Step >= 0)
            return Order;
    }
    // A full approach or a temporarily protected occupier does not mean
    // home is safe. Use normal partial movement until a route opens.
    return Lost.IsEmpty() ? FAIOrder{} : FAIOrder{Intent::Move, {Kind::Cell, INDEX_NONE, Lost[0]}};
}

bool FUnitBrain::MatchesCast(const FAIAbility& Skill, int32 Want, int32 RuleIndex) const
{
    if (Skill.ReadyAt > G.Tick || !Skill.TargetCount())
        return false;
    if (Want)
        return Want == Skill.Slot;
    if (!Skill.DefaultReady)
        return false;

    // Reserve by configured row order, independent of command switches, failed triggers and locks.
    // Only read the declared actions here. A closed command must never evaluate or consume its trigger.
    if (FBattle::ReservedSkills(G.ReplayRules))
        for (int32 I = 0; I < RuleIndex; ++I)
        {
            const auto& Earlier = Program.Rules[I];
            if (!Earlier.Complete || !Earlier.Actions.Contains(FAIRef{1, Skill.Slot}))
                continue;
            if (!FBattle::CrossCommandReservation(G.ReplayRules))
            {
                // Historical recordings reserved only within the same active command or normal pass.
                const bool Command = Earlier.Modifier.Id == FAIRef::Command;
                if (Command != (Program.Rules[RuleIndex].Modifier.Id == FAIRef::Command) ||
                    (Command && !G.ActiveCommands[U.Side].Contains(Earlier.CommandName)))
                    continue;
            }
            return false;
        }
    return true;
}

FAIOrder FUnitBrain::Resolve(int32 RuleIndex, const FAIRef& A)
{
    const auto& Rule = Program.Rules[RuleIndex];
    const bool Focused = A.Id == FAIRef::FocusAttack;
    const bool Attack = A.Id == 3 || Focused;
    if (A.Id == FAIRef::ReturnToRally)
    {
        if (!G.Tiles.IsValidIndex(State.RallyCell))
            return {};
        if (U.OnTower() || (U.Cell == State.RallyCell && U.Next < 0))
            return {Intent::Hold};
        return {Intent::Move, {Kind::Cell, INDEX_NONE, State.RallyCell}};
    }
    if (U.OnTower() && (A.Id == FAIRef::Reclaim || (A.Id >= 5 && !Focused))) return {};
    if (A.Id == FAIRef::Reclaim)
        return Reclaim();
    if (A.Id >= 5 && !Focused)
    {
        int32 Dest = INDEX_NONE;
        if (A.Id == 5)
        {
            static const FIntPoint Directions[] = {{0,0},{0,-1},{-1,0},{-1,1},{1,-1},{1,0},{0,1}};
            const auto D = Directions[U.Side ? 7 - A.A : A.A];
            for (int32 N : G.Tiles[U.Cell].Adjacent)
            {
                const FIntVector Diff = G.Tiles[N].Cube - G.Tiles[U.Cell].Cube;
                if (Diff.X == D.X && Diff.Y == D.Y && G.Tiles[N].Site == ESite::Empty)
                    Dest = N;
            }
        }
        else
        {
            int32 Best = -1;
            for (int32 I = 0; I < G.Tiles.Num(); ++I)
            {
                const int32 Cell = U.Side ? G.Tiles.Num() - 1 - I : I;
                if (!Matches(A, Cell))
                    continue;
                const int32 D = G.Distance(U.Cell, Cell);
                if (Dest < 0 || (A.Id >= 14 ? D > Best : D < Best))
                {
                    Dest = Cell;
                    Best = D;
                }
            }
        }
        return Dest < 0 ? FAIOrder{} : FAIOrder{Intent::Move, {Kind::Cell, -1, Dest}};
    }
    if (A.Id == 1)
    {
        if (U.Sealed(G.Tick) || U.TowerDebuffs.Frog(G.Tick))
            return {};
        Gather();
        for (const auto& S : Abilities)
        {
            if (!MatchesCast(S, A.A, RuleIndex))
                continue;
            FAITarget T;
            if (Rule.Target.Id)
            {
                // Keep condition counts intact and honour selectors that explicitly require a mine.
                if (S.Slot == FMageRules::Meteor && !S.Buildings.IsEmpty())
                {
                    FAIAbility Preferred = S;
                    if (G.PreferMeteorTargets(U, Preferred))
                        T = Pick(Rule.Target, &Preferred);
                }
                if (T.Kind == Kind::None)
                    T = Pick(Rule.Target, &S);
                if (T.Kind == Kind::None)
                    continue;
                if (T.Kind == Kind::Unit || T.Kind == Kind::Building)
                    State.Selected = T;
                if (S.Cell || T.Kind == Kind::Cell)
                {
                    const auto& Knight = G.Cards[U.Card].Spec(U.Form).Knight;
                    if (G.RevisedSkillAreas() && S.Slot == Knight.Fear && !S.Range)
                        T.Cell = U.Cell;
                    State.SelectedCell = T.Cell;
                    T = {Kind::Cell, -1, T.Cell};
                }
            }
            return {Intent::Cast, T, S.Slot};
        }
        return {};
    }
    if (Attack && Rule.Target.Id >= FAIRef::NearestEnemyMine)
        return AttackObjective(Rule.Target, Focused);
    auto T = Rule.Target.Id || Attack ? Pick(Rule.Target, nullptr, Attack) : FAITarget{};
    if (Rule.Target.Id && T.Kind == Kind::None)
        return {};
    const int32 SelectedCell = T.Kind == Kind::Cell ? T.Cell : -1;
    FAIOrder Out;
    if (Attack)
    {
        if (SelectedCell >= 0)
        {
            T = {};
            for (int32 I : G.InTarget(SelectedCell))
            {
                const auto& V = G.Army[I];
                if (!G.CanBasicAttack(U, V))
                    continue;
                const auto Candidate = UnitTarget(G, U, I);
                if (T.Kind == Kind::None || Nearer(Candidate, T))
                    T = Candidate;
            }
            if (T.Kind == Kind::None)
                T = {Kind::Building, G.Tiles[SelectedCell].BuiltTick, SelectedCell};
        }
        Out = {Intent::Attack, T};
        Out.Focused = Focused;
        if (!Approach(Out))
            return {};
    }
    else
        Out = {A.Id == 4 ? Intent::Hold : Intent::Mute, {}, A.A};
    if (T.Kind == Kind::Unit || T.Kind == Kind::Building)
        State.Selected = T;
    if (SelectedCell >= 0)
        State.SelectedCell = SelectedCell;
    return Out;
}

FAIOrder FUnitBrain::Fallback()
{
    const FFixed Range = G.AttackRange(U);
    if (U.Next >= 0 && Range <= 0)
        return {};
    FPool Pool;
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const auto& V = G.Army[I];
        if (!G.CanBasicAttack(U, V))
            continue;
        const auto T = UnitTarget(G, U, I);
        if (U.Side == NeutralSide || T.Distance <= FMath::Max(FFixed(2), Range))
            Pool.Add(T);
    }
    // Harvest only pursues soldiers. An empty pool leaves the reaper idle.
    if (!G.Cards[U.Card].ReapSoul)
        for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
        {
            const auto& Tile = G.Tiles[Cell];
            if (U.Side == NeutralSide && Cell == U.Home) continue;
            if (Tile.Site != ESite::Empty && Tile.Side != U.Side && Tile.HP > 0)
                Pool.Add({Kind::Building, Tile.BuiltTick, Cell, -1, G.ToCell(U,Cell)});
        }
    Pool.Sort([&](const FAITarget& A, const FAITarget& B)
    {
        // Neutrals hunt the closest eligible target across both armies.
        if (U.Side == NeutralSide) return Nearer(A, B);
        auto Rank = [&](const FAITarget& T)
        {
            if (T.Kind == Kind::Unit)
                return T.Distance <= 2 ? 0 : 2;
            return T.Distance <= FMath::Max(FFixed(1), Range) ? 1 : 3;
        };
        return Rank(A) != Rank(B) ? Rank(A) < Rank(B) : Nearer(A, B);
    });
    for (const auto& T : Pool)
    {
        FAIOrder Order{Intent::Attack, T};
        if (Approach(Order) && (U.Next < 0 || Order.Step < 0))
            return Order;
    }
    return {};
}

FAIOrder FUnitBrain::Record(int32 Index, const FAIOrder& Order, int32 Action)
{
    ++State.Decisions;
    State.Current = Index;
    State.LastRule = Index < 0 ? 0 : Program.Rules[Index].Id;
    // Resolve the winning action first. Condition 21:0 does not make a directed cast "any".
    // Native casts cannot take an AI-selected target. Leave their trigger to Execute.
    if (!Dead && G.RankedSkills() && Order.Kind == Intent::Cast && Action >= 0 &&
        !Program.Rules[Index].Actions[Action].A && !Program.Rules[Index].Target.Id && HigherAutomatic(Order.Slot))
    {
        State.Last = Intent::Default;
        return {};
    }
    State.Last = Index < 0 ? Intent::Default : Order.Kind;
    return Order;
}

FAIOrder FUnitBrain::Decide(bool IsDead)
{
    Dead = IsDead;
    if (U.Side == NeutralSide) return Dead ? FAIOrder{} : Record(INDEX_NONE, Fallback());
    // Capture the post even when the unit is deployed with charge already enabled.
    // Leave unrelated programs (including older recordings) byte-for-byte unchanged in the digest.
    if (!Dead && !State.Decisions && Program.Rules.ContainsByPredicate([](const FAIRule& R)
        { return R.Target.Id == FAIRef::RallyEnemy || R.Actions.Contains(FAIRef{FAIRef::ReturnToRally}); }))
        State.RallyCell = U.Cell;
    // Only a successful command can interrupt a continuing rule. An unavailable one leaves its lock intact.
    if (!G.ActiveCommands[U.Side].IsEmpty())
        if (auto Order = TryRules(true))
            return *Order;
    int32 Start = 0, From = 0;
    if (!Dead && Program.Rules.IsValidIndex(State.Locked))
    {
        const int32 Index = State.Locked;
        const auto& Rule = Program.Rules[Index];
        auto Order = State.Order;
        bool Keep = (State.Until < 0 || G.Tick < State.Until) &&
                    (Order.Target.Kind == Kind::None || Valid(Order.Target));
        if (Keep && Order.Kind == Intent::Attack && Rule.Target.Id >= FAIRef::NearestEnemyMine)
            Keep = IsObjective(G, U.Side, U.Cell, Rule.Target, Order.Target, State.RallyCell);
        if (Keep && Order.Kind == Intent::Attack && !Approach(Order))
        {
            // A blocked attack resumes at the next socket, without restarting the trigger.
            Keep = false;
            Start = Index;
            From = State.Action + 1;
        }
        if (Keep && Order.Kind == Intent::Move)
        {
            const auto& Action = Rule.Actions[State.Action];
            Keep = Action.Id == 5 || Matches(Action, Order.Target.Cell);
            Order.Step = INDEX_NONE; // A cached first step is only valid on the planning tick.
        }
        if (Keep && Order.Kind == Intent::Cast && (U.Sealed(G.Tick) || U.TowerDebuffs.Frog(G.Tick)))
            Keep = false;
        if (Keep && Order.Kind == Intent::Cast)
        {
            Gather();
            const auto* Ready = Abilities.FindByPredicate([&](const FAIAbility& S)
            {
                const int32 Want = Rule.Actions[State.Action].A;
                if (!MatchesCast(S, Want, Index))
                    return false;
                // A repeating "any" may change spells, but must keep the rule's locked target.
                const auto& T = Order.Target;
                if (Want || !G.RankedSkills() || T.Kind == Kind::None)
                    return true;
                if (T.Kind == Kind::Cell)
                    return EligibleCell(S, T.Cell);
                return T.Kind == Kind::Unit ? S.Eligible.Contains(T.Index) : S.Buildings.Contains(T.Cell);
            });
            if (!Ready)
                Order = {Intent::Hold};
            else
                Order.Slot = Ready->Slot;
        }
        if (Keep && (State.Order.Kind == Intent::Hold || State.Order.Kind == Intent::Mute) &&
            State.Until < 0 && State.Left < 0)
            Keep = Conditions(Rule);
        if (Keep)
            return Record(Index, Order, State.Action);
        State.Locked = INDEX_NONE;
    }
    if (auto Order = TryRules(false, Start, From))
        return *Order;
    // The default program has no death row. An explicit death cast keeps its own conditions and selector.
    if (Dead && G.RevisedSkillAreas() && G.Cards[U.Card].Spec(U.Form).Ghost.PossessRank &&
        !U.Sealed(G.Tick) && !U.TowerDebuffs.Frog(G.Tick) &&
        !Program.Rules.ContainsByPredicate([](const FAIRule& Rule)
        {
            return Rule.Complete && Rule.Trigger.Id == 3 && Rule.Actions.ContainsByPredicate([](const FAIRef& Action)
                { return Action.Id == 1 && (!Action.A || Action.A == FGhostRules::PossessSlot); });
        }))
        return {Intent::Cast, {}, FGhostRules::PossessSlot};
    return Dead ? FAIOrder{} : Record(-1, Fallback());
}

TOptional<FAIOrder> FUnitBrain::TryRules(bool Commands, int32 Start, int32 From)
{
    for (int32 I = Start; I < Program.Rules.Num(); ++I)
    {
        const auto& Rule = Program.Rules[I];
        // A closed switch must not consume a one-shot trigger or enter the ordinary pass.
        if ((Rule.Modifier.Id == FAIRef::Command) != Commands ||
            (Commands && !G.ActiveCommands[U.Side].Contains(Rule.CommandName)))
            continue;
        const auto& Trigger = Rule.Trigger;
        if (!Rule.Complete || (Trigger.Id == 3) != Dead)
            continue;
        const int32 First = I == Start ? From : 0;
        if (!First)
        {
            if ((Trigger.Id == 1 && (State.Decisions || State.Revived)) || (Trigger.Id == 4 && State.Decisions))
                continue;
            if (Trigger.Id == 5)
            {
                const uint32 Mask = 1u << I;
                if ((State.Fired & Mask) || G.Tick - State.Born < Trigger.A * BattleTime::Hz)
                    continue;
                State.Fired |= Mask;
            }
            if ((State.Cooldowns.IsValidIndex(I) && State.Cooldowns[I] > G.Tick) || !Conditions(Rule))
                continue;
        }
        for (int32 J = First; J < Rule.Actions.Num(); ++J)
        {
            if (Dead && Rule.Actions[J].Id != 1)
                continue;
            const auto Order = Resolve(I, Rule.Actions[J]);
            if (Order.Kind == Intent::Default)
                continue;
            const auto& Mod = Rule.Modifier;
            if (Commands)
                State.Locked = INDEX_NONE;
            else if (!Dead && Mod.Id && Mod.Id != 3)
            {
                State.Locked = I;
                State.Action = J;
                State.Order = Order;
                State.Left = Mod.Id == 4 ? Mod.A : -1;
                State.Until = Mod.Id == 2 ? G.Tick + Mod.A * BattleTime::Hz : -1;
            }
            return Record(I, Order, J);
        }
    }
    return {};
}

void FUnitBrain::Run()
{
    const bool Choose = State.NextDecision < 0 || G.Tick >= State.NextDecision;
    FAIOrder Action;
    if (Choose)
    {
        State.NextDecision = G.Tick + BattleTime::DecisionPeriod;
        Action = Decide();
    }
    else
    {
        Action = State.Plan;
        // Recheck range, reservation and serial after movement, deaths or a change of allegiance.
        // No target picking, rule evaluation or new AI random roll on the intermediate step.
        if (Action.Kind == Intent::Attack && !Approach(Action))
            Action = Action.Focused ? FAIOrder{Intent::Mute} : FAIOrder{};
        if (Action.Kind == Intent::Move)
        {
            Action.Step = INDEX_NONE;
            if (!G.Tiles.IsValidIndex(Action.Target.Cell))
                Action = {};
        }
    }
    const bool Command = FBattle::CommandInterception(G.ReplayRules) && Program.Rules.IsValidIndex(State.Current) &&
        Program.Rules[State.Current].Modifier.Id == FAIRef::Command;
    // An automatic melee pursuit may switch to an exposed enemy. Respect
    // focus fire, command locks, custom selectors and the original leash.
    if (Choose && FBattle::FlankMovement(G.ReplayRules) && !Command && !Action.Focused && State.Locked<0 &&
        Action.Kind==Intent::Attack && Action.Step>=0 && Action.Target.Kind==Kind::Unit &&
        Action.Target.Distance<=2 && G.AttackRange(U)<=0 && !G.Cards[U.Card].Spec(U.Form).Bomber.Enabled() && !G.MovementLocked(U))
    {
        const auto Selector=Program.Rules.IsValidIndex(State.Current) ? Program.Rules[State.Current].Target : FAIRef{};
        const bool Automatic=!Selector.Id || Selector.Id==FAIRef::NearestEnemyUnit ||
            Selector.Id==FAIRef::NearestInvader || (Selector.RadiusTarget() && Selector.Id!=FAIRef::LowestHPInRadius);
        if (Automatic && !G.HasMeleeOpening(U,G.Army[Action.Target.Index]))
        {
            FAITarget Best;
            for (int32 I=0; I<G.Army.Num(); ++I)
            {
                if (I==Action.Target.Index || !G.CanBasicAttack(U,G.Army[I])) continue;
                const auto T=UnitTarget(G,U,I);
                if (T.Distance>2 || (Best.Kind!=Kind::None && !Nearer(T,Best))) continue;
                if ((Selector.RadiusTarget() || Selector.Id==FAIRef::NearestInvader) &&
                    !IsObjective(G,U.Side,U.Cell,Selector,T,State.RallyCell)) continue;
                if (G.HasMeleeOpening(U,G.Army[I])) Best=T;
            }
            if (Best.Kind!=Kind::None)
            {
                FAIOrder Alternate{Intent::Attack,Best};
                if (Approach(Alternate))
                {
                    Action=Alternate;
                    if (State.Current>=0) State.Selected=Action.Target;
                }
            }
        }
    }
    if (Command && U.Next >= 0 && Action.Kind == Intent::Attack && Action.Target.Kind == Kind::Unit &&
        Action.Step == U.Next && G.Tiles[U.Cell].Site == ESite::Empty)
    {
        // Divert from a previous order before the reserved step carries us out of interception range.
        // Do not reverse a deliberate detour toward this same enemy, or split a meeting at the next cell.
        const auto& Selector = Program.Rules[State.Current].Target;
        const auto& Other = G.Army[Action.Target.Index];
        const bool Diverting = State.Plan.Step == U.Cell || State.Plan.Target.Kind != Kind::Unit ||
            State.Plan.Target.Id != Other.Serial;
        if (Diverting && Selector.Id == FAIRef::NearestUnitInRadius && Other.Next != U.Next &&
            G.Distance(U.Cell, Other.Cell) <= Selector.A && G.Distance(U.Next, Other.Cell) > Selector.A)
            Action.Step = U.Cell;
    }
    if (Choose)
        State.Plan = Action;
    const EAIOutcome Result = G.Execute(U, Action, Choose);
    // A cached attack on a castle must not reserve another leg before higher-priority commands
    // have seen the new cell. Only the next decision is rescheduled, never a second action this tick.
    if (Command && Result == EAIOutcome::Stepped)
    {
        State.Plan = {};
        State.NextDecision = INDEX_NONE;
    }
    // A continuing move/attack can land on either step. A hold counts once per decision.
    if (Choose || ((Action.Kind == Intent::Move || Action.Kind == Intent::Attack) && Result != EAIOutcome::None))
        Report(Result);
    if (Action.Kind == Intent::Cast || Result == EAIOutcome::Invalid || Result == EAIOutcome::Arrived ||
        Result == EAIOutcome::Cast || (State.Locked < 0 && Program.Rules.IsValidIndex(State.Current) &&
        Program.Rules[State.Current].Modifier.Id && Program.Rules[State.Current].Modifier.Id != FAIRef::Command &&
        Result == EAIOutcome::Attacked))
        State.Plan = {};
}

void FUnitBrain::Report(EAIOutcome Result)
{
    using E = EAIOutcome;
    if (State.Current < 0)
        return;
    const auto& Mod = Program.Rules[State.Current].Modifier;
    const bool Effective = State.Last == Intent::Hold || State.Last == Intent::Mute ||
        Result == E::Attacked || Result == E::Cast || Result == E::Arrived;
    if (Mod.Id == 3 && Effective)
    {
        State.Cooldowns.SetNumZeroed(Program.Rules.Num());
        State.Cooldowns[State.Current] = G.Tick + Mod.A * BattleTime::Hz;
    }
    if (State.Locked == State.Current &&
        (Result == E::Invalid || (Mod.Id == 1 && (Result == E::Arrived || Result == E::Cast)) ||
         (State.Left > 0 && (Effective || Result == E::Stepped) && --State.Left <= 0)))
        State.Locked = INDEX_NONE;
}
}

namespace ZGame
{
void FUnitBrain::Gather()
{
    if (Gathered)
        return;
    Gathered = true;
    GatherAbilities();
    if (G.RankedSkills() && Abilities.Num() > 1)
        Abilities.Sort([](const FAIAbility& A, const FAIAbility& B) { return CastRank(A.Slot) > CastRank(B.Slot); });
}

bool FUnitBrain::HigherAutomatic(int32 Slot) const
{
    if (Slot == 6)
        return false;
    const auto& Card = G.Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const int32 Stars = U.Stars(Card);
    auto Higher = [&](int32 Other, int32 ReadyAt)
    {
        return CastRank(Other) > CastRank(Slot) && ReadyAt <= G.Tick && C.CastMode(Other, Stars) == ECastMode::Automatic;
    };
    if (C.Necromancer.Enabled())
    {
        int32 Cell;
        return CastRank(G.NecromancerAutoSlot(U, {}, Cell)) > CastRank(Slot);
    }
    if (C.Knight.Enabled() && Higher(C.Knight.Pact, U.Knight.PactReady))
    {
        FAIAbility Pact{C.Knight.Pact, 0, 0, 0, false};
        G.KnightTargets(U, Pact);
        return Pact.TargetCount() > 0;
    }
    if (C.Fireball.Enabled() && Higher(C.Blizzard.Slot, U.BlizzardReady))
    {
        FAIAbility Storm{C.Blizzard.Slot, 0, 0, C.Blizzard.Range, true};
        G.MageTargets(U, Storm);
        return Storm.TargetCount() > 0;
    }
    for (const auto& Spell : C.Angel.Spells)
        if (Higher(Spell.Slot, U.Angel.ReadyAt[Spell.Slot]))
        {
            FAIAbility Options{Spell.Slot, 0, 0, Spell.Range, Spell.Resurrection() || Spell.Slot == FAngelSpell::Light};
            G.AngelTargets(U, Spell, Options);
            if (Options.TargetCount())
                return true;
        }
    for (const auto& Spell : C.Monk.Spells)
        if (Higher(Spell.Slot, U.Monk.Ready(Spell.Slot)) &&
            G.Army.ContainsByPredicate([&](const FSoldier& T) { return G.MonkTarget(U, T, Spell); }))
            return true;
    return false;
}

void FUnitBrain::GatherAbilities()
{
    const auto& Card = G.Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const int32 Stars = U.Stars(Card);
    const bool CanStart = Dead || ((U.Next < 0 || U.HoldEdge) && !G.MovementLocked(U));
    auto Active = [&](int32 Slot) { return C.CastMode(Slot, Stars) == ECastMode::AI; };
    if (C.Knight.Enabled())
    {
        const auto& R = C.Knight;
        for (int32 Slot : {R.Army, R.Fear})
        {
            if (!Active(Slot)) continue;
            auto& S = Abilities.Add_GetRef({Slot, U.Knight.ReadyAt(R, Slot),
                Slot == R.Army ? R.ArmyCD : R.FearCD, C.Range, true});
            if (CanStart)
                G.KnightTargets(U, S);
        }
        return;
    }
    if (C.Necromancer.Enabled())
    {
        constexpr int32 Slot = FNecromancerRules::Raise;
        auto& S = Abilities.Add_GetRef({Slot, U.Necromancer.RaiseReady,
            C.Necromancer.RaiseCooldown, C.Necromancer.Range, true});
        if (CanStart)
            G.RaiseTargets(U, S);
        return;
    }
    if (C.Oni.Enabled() && !Dead)
    {
        // Keep the original registration order for older replays.
        const int32 Self = int32(&U - G.Army.GetData());
        if (Active(FOniRules::Blade))
        {
            auto& S = Abilities.Add_GetRef({FOniRules::Blade, U.Oni.BladeReady, C.Oni.BladeCD, 0, false});
            if (!U.Oni.BladeActive(G.Tick) && CanStart)
                S.Eligible.Add(Self);
        }
        if (Active(FOniRules::Blink))
        {
            auto& S = Abilities.Add_GetRef({FOniRules::Blink, U.Oni.BlinkReady, C.Oni.BlinkCD, C.Oni.BlinkRange, true});
            if (!G.MovementLocked(U))
                for (int32 I = 0; I < G.Army.Num(); ++I)
                    if (G.BlinkTarget(U, G.Army[I]))
                    {
                        S.Eligible.Add(I);
                        S.Cells.AddUnique(G.Army[I].Cell);
                    }
        }
        if (!U.Oni.Clone() && Active(FOniRules::Mask))
        {
            auto& S = Abilities.Add_GetRef({FOniRules::Mask, U.Oni.MaskReady, C.Oni.MaskCD, 0, false});
            S.DefaultReady = false;
            if (CanStart)
            {
                const auto Targets = G.MaskTargets(U);
                S.DefaultReady = Targets.ContainsByPredicate([&](int32 I) { return G.Army[I].Side != U.Side; });
                if (!Targets.IsEmpty())
                    S.Eligible.Add(Self);
            }
        }
        if (!U.Oni.Clone() && Active(FOniRules::Split))
        {
            auto& S = Abilities.Add_GetRef({FOniRules::Split, U.Oni.SplitReady, C.Oni.SplitCD, 0, false});
            if (CanStart && G.CloneCells(U).Y >= 0)
                S.Eligible.Add(Self);
        }
        return;
    }
    if (C.GhostTamer.Enabled() && !Dead)
    {
        const auto& R = C.GhostTamer;
        const int32 Self = int32(&U - G.Army.GetData());
        if (Active(R.BlinkSlot))
        {
            auto& S = Abilities.Add_GetRef({R.BlinkSlot, U.GhostTamer.BlinkReady, R.BlinkCD, R.BlinkRange, true});
            if (!G.MovementLocked(U))
                for (int32 I = 0; I < G.Army.Num(); ++I)
                    if (G.GhostTamerBlinkTarget(U, G.Army[I]))
                    {
                        S.Eligible.Add(I);
                        S.Cells.AddUnique(G.Army[I].Cell);
                    }
        }
        if (R.HasDomain() && Active(FGhostTamerRules::Domain))
        {
            auto& S = Abilities.Add_GetRef({FGhostTamerRules::Domain, U.GhostTamer.DomainReady, R.DomainCD, 0, false});
            S.DefaultReady = false;
            if (CanStart)
            {
                const int32 Radius = G.GhostDomainRadius(U);
                S.Eligible.Add(Self);
                S.DefaultReady = G.Army.ContainsByPredicate([&](const FSoldier& T)
                {
                    return T.Side != U.Side && T.HP > 0 && !T.Invincible(G.Tick) &&
                           G.Distance(U.Cell, T.Cell) <= Radius;
                });
            }
        }
        return;
    }
    if (C.RaiseShield.Enabled() && !Dead)
    {
        auto& S = Abilities.Add_GetRef({FRaiseShieldRules::Slot, U.GuardReady, C.RaiseShield.Cooldown, 0, false});
        if (U.CanRaiseShield(G.Tick))
            S.Eligible.Add(int32(&U - G.Army.GetData()));
        return;
    }
    if (C.Gargoyle.Duration && Active(5))
    {
        auto& S = Abilities.Add_GetRef({5, U.StoneReady, C.Gargoyle.Cooldown, 0, false});
        S.DefaultReady = U.HP * 100 < G.MaxHP(U) * C.Gargoyle.Trigger;
        if (!Dead && G.CanLand(U))
            S.Eligible.Add(int32(&U - G.Army.GetData()));
        return;
    }
    if (Dead && G.RevisedSkillAreas() && C.Ghost.PossessRank && Active(FGhostRules::PossessSlot))
    {
        auto& S = Abilities.Add_GetRef({FGhostRules::PossessSlot, 0, 0, C.Ghost.PossessRange, false});
        for (int32 I = 0; I < G.Army.Num(); ++I)
            if (G.PossessionTarget(U, G.Army[I]))
                S.Eligible.Add(I);
    }
    if (C.Ghost.SealSlot && Active(C.Ghost.SealSlot))
    {
        const FFixed Range = G.RevisedSkillAreas() ? FFixed(C.Ghost.SealRange) : G.AttackRange(U);
        auto& S = Abilities.Add_GetRef({C.Ghost.SealSlot, U.SealReady, C.Ghost.Cooldown, Range, false});
        if (CanStart)
            for (int32 I = 0; I < G.Army.Num(); ++I)
                if (G.SealTarget(U, G.Army[I]))
                    S.Eligible.Add(I);
        return;
    }
    if (C.Bomber.Enabled() || C.ChargeMs)
    {
        const int32 Slot = C.Bomber.Enabled() ? (Dead ? FBomberRules::OnDeath : C.Bomber.LiveSlot(Stars)) : C.Cavalry.Slot;
        if (!Active(Slot) || (Dead && !C.Bomber.Enabled()))
            return;
        auto& S = Abilities.Add_GetRef({Slot, 0, 0, 0, false});
        const bool Ready = C.Bomber.Enabled() ? Dead || (U.Next < 0 && G.BlastTarget(U) >= 0) :
            (U.Next >= 0 || (G.RTS() && U.PathGoal >= 0)) && U.ChargeTicks >= 0 && !C.Charged(U.ChargeTicks) && C.Charged(U.ChargeTicks + 1) &&
            G.MoveRate(U) > 0 && C.Speed > 0;
        if (Ready)
            S.Eligible.Add(int32(&U - G.Army.GetData()));
        return;
    }
    for (const auto& Spell : C.Angel.Spells)
    {
        if (!Active(Spell.Slot))
            continue;
        auto& S = Abilities.Add_GetRef({Spell.Slot, U.Angel.ReadyAt[Spell.Slot], G.AngelCooldown(U, Spell), Spell.Range,
                                       Spell.Resurrection() || Spell.Slot == FAngelSpell::Light});
        if (CanStart && (Dead || U.Next < 0))
            G.AngelTargets(U, Spell, S);
    }
    for (const auto& Spell : C.Monk.Spells)
    {
        if (!Active(Spell.Slot))
            continue;
        auto& S = Abilities.Add_GetRef({Spell.Slot, U.Monk.Ready(Spell.Slot), Spell.Cooldown, Spell.Range, false});
        if (CanStart)
            for (int32 I = 0; I < G.Army.Num(); ++I)
                if (G.MonkTarget(U, G.Army[I], Spell))
                    S.Eligible.Add(I);
    }
    if (!C.Fireball.Enabled())
        return;
    // A channel needs a living caster. Only automatic blizzard competes with
    // the AI's "any" priority when it is outside the AI ability list.
    const auto Storm = C.CastMode(C.Blizzard.Slot, Stars);
    if (!Dead && Storm == ECastMode::AI)
        Abilities.Add({C.Blizzard.Slot, U.BlizzardReady, C.Blizzard.Cooldown, C.Blizzard.Range, true});
    if (Active(FMageRules::Meteor))
        Abilities.Add({FMageRules::Meteor, U.Mage.MeteorReady, C.Mage.MeteorCD, C.Mage.Range, true});
    if (Active(C.Mage.TeleportSlot))
        Abilities.Add({C.Mage.TeleportSlot, U.Mage.TeleportReady, C.Mage.TeleportCD, 255, false});
    if (Active(FFireballRules::Slot))
        Abilities.Add({FFireballRules::Slot, U.Fireball.ReadyAt, C.Fireball.Cooldown, C.Fireball.Range, true});
    if (!G.RankedSkills())
        Abilities.StableSort([](const FAIAbility& A, const FAIAbility& B) { return A.ReadyAt < B.ReadyAt; });
    if (!CanStart)
        return;
    for (auto& S : Abilities)
        G.MageTargets(U, S);
    if (!G.RankedSkills() && !Dead && Storm == ECastMode::Automatic && U.BlizzardReady <= G.Tick)
    {
        FAIAbility AutoStorm{C.Blizzard.Slot, 0, 0, C.Blizzard.Range, true};
        G.MageTargets(U, AutoStorm);
        if (AutoStorm.TargetCount())
            for (auto& S : Abilities)
                S.DefaultReady = S.ReadyAt < U.BlizzardReady;
    }
}
}

namespace ZGame
{
void FUnitBrain::OnDeath()
{
    const auto Order = Decide(true);
    if (Order.Kind != EAIIntent::Cast)
        return;
    // A death trigger has no living sprite for a windup. Reuse the skill's own
    // target validation and release effects, without resuming an interrupted cast.
    FSoldier Source{U.Side, U.Card, U.Cell, U.Home, 0};
    Source.Serial = U.Serial;
    Source.Gear.ContractUntil = U.Gear.ContractUntil;
    Source.Form = U.Form;
    Source.PossessedAt = U.PossessedAt;
    const auto& C = G.Cards[U.Card].Spec(U.Form);
    if (C.Knight.Enabled())
    {
        Source.HandStars = U.HandStars;
        G.TryKnightCast(Source, Order);
    }
    else if (C.Necromancer.Enabled())
        G.TryNecromancerCast(Source, Order);
    else if (C.Ghost.PossessRank && Order.Slot == FGhostRules::PossessSlot)
        G.Possess(U, Order.Target);
    else if (C.Ghost.SealSlot)
        G.TrySeal(Source, Order);
    else if (C.Angel.Enabled() && G.TryAngelCast(Source, Order))
        G.ReleaseAngelCast(Source);
    else if (C.Id == 1004 && G.TryMonkCast(Source, Order))
        G.ReleaseMonkCast(Source);
    else if (C.Fireball.Enabled() && G.TryMageCast(Source, Order))
    {
        const FMageSource Owner{U.Serial,U.Side,U.Card,U.Cell,U.Form};
        if (Order.Slot == C.Mage.TeleportSlot)
            G.ReleaseTeleport(Source);
        else if (Order.Slot == FMageRules::Meteor)
            G.Volleys.Add({Owner, Source.Mage.Cell, G.Tick + 1});
        else if (Order.Slot == FFireballRules::Slot)
            G.Fireballs.Add({Owner, Source.Fireball.Cell, G.Tick, G.Tick + C.Fireball.FlightTicks});
    }
}
}
