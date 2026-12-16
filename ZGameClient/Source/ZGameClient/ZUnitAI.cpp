#include "ZUnitAI.h"
#include "ZBattle.h"

namespace ZGame
{
namespace
{
using Kind = EAITarget;
using Intent = EAIIntent;
constexpr float Eps = 1.e-6f;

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

float HP(const FBattle& G, const FAITarget& T, bool Percent = false)
{
    if (T.Kind == Kind::Unit)
    {
        const auto& V = G.Army[T.Index];
        return Percent ? 100.f * V.HP / G.MaxHP(V) : V.HP;
    }
    const auto& Tile = G.Tiles[T.Cell];
    return Percent ? 100.f * Tile.HP / Tile.MaxHP : Tile.HP;
}

bool Debuff(const FSoldier& U, int32 Id, int32 Now)
{
    switch (Id)
    {
    case 101: return U.Burn.Active(Now) || !U.SpellBurns.IsEmpty();
    case 102: return U.Frost.Frozen(Now);
    case 104: return U.Poison.Active(Now);
    case 105: return U.Infection.Active(Now);
    case 107: return U.Diseased(Now);
    case 108: return U.Frost.OnIce() || U.Frost.Chilled(Now);
    case 119: return U.Bats.Active(Now);
    case 118: return U.Sealed(Now);
    default: return false;
    }
}
}

// Resolve replacements and unlocks before checking the flag. Unknown skills cannot
// become automatic merely because there is no entry for them in the AI catalog.
ECastMode FUnitSpec::CastMode(int32 Slot, int32 Stars) const
{
    if (Slot < 1 || Slot > 6 || (Slot <= 4 && Slot > Stars))
        return ECastMode::Unavailable;
    auto Native = [](bool Active) { return Active ? ECastMode::AI : ECastMode::Automatic; };
    if (Slot == Vampire.Slot || (Slot == 6 && Vampire.Revive > 0))
        return ECastMode::Automatic;
    if ((Slot == 5 && Gargoyle.Duration) || Slot == Ghost.SealSlot)
        return ECastMode::AI;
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
    T.Distance = (G.UnitPosition(U) - FVector(Tile.Cube)).GetAbsMax();
    return T.Kind == Kind::Cell || (T.Kind == Kind::Building && Tile.Site != ESite::Empty &&
           Tile.BuiltTick == T.Id && Tile.HP > 0 && Tile.Side != U.Side);
}

void FUnitBrain::Scan()
{
    if (Scanned)
        return;
    Scanned = true;
    const float Range = FMath::Max(1.f, G.AttackRange(U));
    const FVector Position = G.UnitPosition(U);
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const auto& T = G.Army[I];
        if (T.Side == U.Side || T.HP <= 0 || T.Invincible(G.Tick) || G.Distance(U.Cell, T.Cell) > Range + 2)
            continue;
        const float D = (Position - G.UnitPosition(T)).GetAbsMax();
        if (D <= Range + Eps)
            Enemies.Add({Kind::Unit, T.Serial, T.Cell, I, D});
    }
    for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
    {
        const auto& T = G.Tiles[Cell];
        if (T.Site == ESite::Empty || T.Side == U.Side || T.HP <= 0)
            continue;
        const float D = (Position - FVector(T.Cube)).GetAbsMax();
        if (D <= Range + Eps)
            Enemies.Add({Kind::Building, T.BuiltTick, Cell, -1, D});
    }
    Enemies.Sort(Nearer);
}

bool FUnitBrain::Condition(const FAIRef& R)
{
    const int32 Id = R.Id;
    const auto& Card = G.Cards[U.Card];
    const float Life = 100.f * U.HP / G.MaxHP(U);
    auto& T = State.Selected;
    auto Gain = [&](const FSoldier& V)
    {
        return (G.Tick >= 0 && G.Tick < G.HasteEnd(V.Side)) || V.Ward.Active(G.Tick) || V.Invincible(G.Tick) || V.Angel.Sword(G.Tick) ||
               V.Mage.Marks(G.Tick) > 0 || G.ArcaneAura(V) > 0;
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
    case 9: return Card.RaceId == R.A;
    case 10: return Valid(T) && T.Kind == Kind::Unit && G.Cards[G.Army[T.Index].Card].RaceId == R.A;
    case 11: return Debuff(U, R.A, G.Tick);
    case 12: return Valid(T) && T.Kind == Kind::Unit && Debuff(G.Army[T.Index], R.A, G.Tick);
    case 13: return Gain(U);
    case 14: return Valid(T) && T.Kind == Kind::Unit && Gain(G.Army[T.Index]);
    case 25: case 26:
        Scan();
        return Id == 25 ? Enemies.Num() < R.A : Enemies.Num() >= R.A;
    case 29: return Valid(T);
    default: break;
    }
    if (Id >= 15 && Id <= 20)
    {
        int32 Count = 0;
        for (const auto& V : G.Army)
            if (&V != &U && V.HP > 0 && (V.Side != U.Side) == (Id <= 17) && G.Distance(U.Cell, V.Cell) <= R.A)
                ++Count;
        return Id % 3 == 0 ? Count < R.B : Id % 3 == 1 ? Count == 0 : Count > R.B;
    }
    Gather();
    for (const auto& S : Abilities)
    {
        if (R.A && R.A != S.Slot)
            continue;
        const int32 Remaining = FMath::Max(0, S.ReadyAt - G.Tick);
        const bool Ready = !U.Sealed(G.Tick) && !Remaining && S.TargetCount() > 0 && (R.A || S.DefaultReady);
        const float Percent = S.Cooldown > 0 ? 100.f * Remaining / S.Cooldown : 0.f;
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
        if (Id < 10 || (Id % 2 ? Card.RaceId : Card.JobId) == R.A)
            return true;
    }
    return false;
}

FAITarget FUnitBrain::Pick(const FAIRef& R, const FAIAbility* Skill, bool Attack)
{
    auto Random = [&](int32 Count) { return G.UnitRandom.RandRange(0, Count - 1); };
    if (R.Id >= 12)
    {
        auto Eligible = [&](int32 Cell)
        {
            return Cell >= 0 && (!Skill || Skill->Cells.Contains(Cell) || Skill->Eligible.ContainsByPredicate([&](int32 I) { return G.Army[I].Cell == Cell; }));
        };
        const int32 Range = Skill ? int32(Skill->Range) : FMath::Max(1, int32(G.AttackRange(U)));
        if (R.Id == 13 || R.Id == 16)
        {
            const int32 Cell = R.Id == 13 ? State.SelectedCell : U.Cell;
            return Eligible(Cell) ? FAITarget{Kind::Cell, -1, Cell} : FAITarget{};
        }
        TArray<int32, TInlineAllocator<24>> Options;
        for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
        {
            const int32 D = G.Distance(U.Cell, Cell);
            if ((!Skill && D > Range) || !Eligible(Cell) || (R.Id == 14 && D != 1))
                continue;
            if (R.Id >= 17 && !G.Tiles[Cell].Occupants.ContainsByPredicate([&](int32 I)
                { const auto& V = G.Army[I]; return &V != &U && V.HP > 0 && (V.Side == U.Side || !V.Invincible(G.Tick)) &&
                    (!Attack || G.CanAttack(U, V)) &&
                    (V.Side != U.Side) == (R.Id <= 18); }))
                continue;
            Options.Add(Cell);
        }
        if (Options.IsEmpty())
            return {};
        Options.Sort([&](int32 A, int32 B)
        {
            const int32 D = G.Distance(U.Cell, A) - G.Distance(U.Cell, B);
            return D ? (R.Id == 15 || R.Id == 18 || R.Id == 20 ? D > 0 : D < 0) : (U.Side ? A > B : A < B);
        });
        if (R.Id == 15)
        {
            const int32 Far = G.Distance(U.Cell, Options[0]);
            Options.RemoveAll([&](int32 Cell) { return G.Distance(U.Cell, Cell) < Far; });
        }
        return {Kind::Cell, -1, Options[R.Id <= 15 ? Random(Options.Num()) : 0]};
    }
    if (R.Id == 2 || !R.Id)
    {
        auto T = State.Selected;
        if (!Valid(T) || (Skill && (T.Kind != Kind::Unit || !Skill->Eligible.Contains(T.Index))))
            return {};
        return T;
    }
    FPool Candidates;
    if (Skill)
    {
        for (const int32 I : Skill->Eligible)
            Candidates.Add(UnitTarget(G, U, I));
        Candidates.Sort(Nearer);
    }
    else if (Attack)
    {
        // Keep the full scan for count conditions. Only the attack selector filters immunity.
        Scan();
        for (const auto& T : Enemies)
            if (T.Kind != Kind::Unit || G.CanAttack(U, G.Army[T.Index]))
                Candidates.Add(T);
    }
    else
        Scan();
    const auto& Pool = Skill || Attack ? Candidates : Enemies;
    if (Pool.IsEmpty())
        return {};
    if (R.Id == 1)
        return Pool[Random(Pool.Num())];
    FAITarget Best;
    for (const auto& T : Pool)
    {
        if (R.Id == 3 || R.Id == 4 || R.Id == 8)
        {
            if (Best.Kind == Kind::None || (R.Id == 8 ? T.Distance > Best.Distance :
                R.Id == 3 ? HP(G, T) < HP(G, Best) : HP(G, T) > HP(G, Best)))
                Best = T;
        }
        else if (R.Id == 9 || (R.Id == 5 && HP(G, T, true) >= 100) || (R.Id == 6 && HP(G, T, true) < R.A) ||
                 (R.Id == 7 && HP(G, T, true) >= R.A) ||
                 (R.Id == 10 && T.Kind == Kind::Unit && G.Cards[G.Army[T.Index].Card].JobId == R.A) ||
                 (R.Id == 11 && T.Kind == Kind::Unit && G.Cards[G.Army[T.Index].Card].RaceId == R.A))
            return T;
    }
    return Best;
}

bool FUnitBrain::Approach(FAIOrder& Order)
{
    auto& T = Order.Target;
    if (!Valid(T))
        return false;
    const auto* Other = T.Kind == Kind::Unit ? &G.Army[T.Index] : nullptr;
    if (Other && !G.CanAttack(U, *Other))
        return false;
    const float Range = G.AttackRange(U);
    const float Reach = Other ? Range : FMath::Max(1.f, Range);
    const bool Stand = G.Tiles[U.Cell].Site == ESite::Empty;
    Order.Step = INDEX_NONE;
    Order.Wait = false;
    if (U.Next >= 0)
    {
        // Only a ranged attacker may plant its feet between centers.
        if (Range <= 0 || !Stand || T.Distance > Reach + Eps)
            Order.Step = U.Next;
        return true;
    }
    const int32 Goal = Other ? G.EngageCell(*Other) : T.Cell;
    const bool Close = T.Distance <= Reach + Eps || (Other && Other->HoldEdge && Range <= 0 && U.Cell == Goal);
    if (Other && Other->Next == U.Cell && !Other->HoldEdge)
    {
        Order.Wait = !Close;
        return true;
    }
    if (Stand && Close)
        return true;
    if (Reach <= 0 && (G.Tiles[Goal].Site != ESite::Empty || G.Tiles[Goal].Count[U.Side] >= 5))
        return false;
    Order.Step = G.Route(U, Goal, Reach, false);
    return Order.Step >= 0 || Close;
}

FAIOrder FUnitBrain::Resolve(const FAIRule& Rule, const FAIRef& A)
{
    if (A.Id >= 5)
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
        if (U.Sealed(G.Tick))
            return {};
        Gather();
        for (const auto& S : Abilities)
        {
            if ((A.A ? A.A != S.Slot : !S.DefaultReady) || S.ReadyAt > G.Tick || !S.TargetCount())
                continue;
            FAITarget T;
            if (Rule.Target.Id)
            {
                T = Pick(Rule.Target, &S);
                if (T.Kind == Kind::None)
                    continue;
                if (T.Kind == Kind::Unit)
                    State.Selected = T;
                if (S.Cell || T.Kind == Kind::Cell)
                {
                    State.SelectedCell = T.Cell;
                    T = {Kind::Cell, -1, T.Cell};
                }
            }
            return {Intent::Cast, T, S.Slot};
        }
        return {};
    }
    auto T = Rule.Target.Id || A.Id == 3 ? Pick(Rule.Target, nullptr, A.Id == 3) : FAITarget{};
    if (Rule.Target.Id && T.Kind == Kind::None)
        return {};
    const int32 SelectedCell = T.Kind == Kind::Cell ? T.Cell : -1;
    FAIOrder Out;
    if (A.Id == 3)
    {
        if (SelectedCell >= 0)
        {
            T = {};
            for (int32 I : G.Tiles[SelectedCell].Occupants)
            {
                const auto& V = G.Army[I];
                if (!G.CanAttack(U, V))
                    continue;
                const auto Candidate = UnitTarget(G, U, I);
                if (T.Kind == Kind::None || Nearer(Candidate, T))
                    T = Candidate;
            }
            if (T.Kind == Kind::None)
                T = {Kind::Building, G.Tiles[SelectedCell].BuiltTick, SelectedCell};
        }
        Out = {Intent::Attack, T};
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
    const float Range = G.AttackRange(U);
    if (U.Next >= 0 && Range <= 0)
        return {};
    FPool Pool;
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const auto& V = G.Army[I];
        if (!G.CanAttack(U, V))
            continue;
        const auto T = UnitTarget(G, U, I);
        if (T.Distance <= FMath::Max(2.f, Range) + Eps)
            Pool.Add(T);
    }
    for (int32 Cell = 0; Cell < G.Tiles.Num(); ++Cell)
    {
        const auto& Tile = G.Tiles[Cell];
        if (Tile.Site != ESite::Empty && Tile.Side != U.Side && Tile.HP > 0)
            Pool.Add({Kind::Building, Tile.BuiltTick, Cell, -1, float((G.UnitPosition(U) - FVector(Tile.Cube)).GetAbsMax())});
    }
    Pool.Sort([&](const FAITarget& A, const FAITarget& B)
    {
        auto Rank = [&](const FAITarget& T)
        {
            if (T.Kind == Kind::Unit)
                return T.Distance <= 2 + Eps ? 0 : 2;
            return T.Distance <= FMath::Max(1.f, Range) + Eps ? 1 : 3;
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

FAIOrder FUnitBrain::Record(int32 Index, const FAIOrder& Order)
{
    ++State.Decisions;
    State.Current = Index;
    State.LastRule = Index < 0 ? 0 : Program.Rules[Index].Id;
    State.Last = Index < 0 ? Intent::Default : Order.Kind;
    return Order;
}

FAIOrder FUnitBrain::Decide(bool IsDead)
{
    Dead = IsDead;
    int32 Start = 0, From = 0;
    if (!Dead && Program.Rules.IsValidIndex(State.Locked))
    {
        const int32 Index = State.Locked;
        const auto& Rule = Program.Rules[Index];
        auto Order = State.Order;
        bool Keep = (State.Until < 0 || G.Tick < State.Until) &&
                    (Order.Target.Kind == Kind::None || Valid(Order.Target));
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
        }
        if (Keep && Order.Kind == Intent::Cast && U.Sealed(G.Tick))
            Keep = false;
        if (Keep && Order.Kind == Intent::Cast)
        {
            Gather();
            const auto* Ready = Abilities.FindByPredicate([&](const FAIAbility& S)
            {
                const int32 Want = Rule.Actions[State.Action].A;
                return (Want ? Want == S.Slot : S.DefaultReady) && S.ReadyAt <= G.Tick && S.TargetCount() > 0;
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
            return Record(Index, Order);
        State.Locked = INDEX_NONE;
    }
    for (int32 I = Start; I < Program.Rules.Num(); ++I)
    {
        const auto& Rule = Program.Rules[I];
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
            const auto Order = Resolve(Rule, Rule.Actions[J]);
            if (Order.Kind == Intent::Default)
                continue;
            const auto& Mod = Rule.Modifier;
            if (!Dead && Mod.Id && Mod.Id != 3)
            {
                State.Locked = I;
                State.Action = J;
                State.Order = Order;
                State.Left = Mod.Id == 4 ? Mod.A : -1;
                State.Until = Mod.Id == 2 ? G.Tick + Mod.A * BattleTime::Hz : -1;
            }
            return Record(I, Order);
        }
    }
    return Dead ? FAIOrder{} : Record(-1, Fallback());
}

void FUnitBrain::Run()
{
    const bool Choose = State.NextDecision < 0 || G.Tick >= State.NextDecision;
    FAIOrder Action;
    if (Choose)
    {
        State.NextDecision = G.Tick + BattleTime::DecisionPeriod;
        Action = Decide();
        State.Plan = Action;
    }
    else
    {
        Action = State.Plan;
        // Recheck range, reservation and serial after movement, deaths or a change of allegiance.
        // No target picking, rule evaluation or new AI random roll on the intermediate step.
        if (Action.Kind == Intent::Attack && !Approach(Action))
            Action = {};
        if (Action.Kind == Intent::Move && !G.Tiles.IsValidIndex(Action.Target.Cell))
            Action = {};
    }
    const EAIOutcome Result = G.Execute(U, Action, Choose);
    // A continuing move/attack can land on either step. A hold counts once per decision.
    if (Choose || ((Action.Kind == Intent::Move || Action.Kind == Intent::Attack) && Result != EAIOutcome::None))
        Report(Result);
    if (Action.Kind == Intent::Cast || Result == EAIOutcome::Invalid || Result == EAIOutcome::Arrived ||
        Result == EAIOutcome::Cast || (State.Locked < 0 && Program.Rules.IsValidIndex(State.Current) &&
        Program.Rules[State.Current].Modifier.Id && Result == EAIOutcome::Attacked))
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
    const auto& Card = G.Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    const int32 Stars = Card.BattleStars(U.RosterSide(), U.Form);
    const bool CanStart = Dead || ((U.Next < 0 || U.HoldEdge) && !G.MovementLocked(U));
    auto Active = [&](int32 Slot) { return C.CastMode(Slot, Stars) == ECastMode::AI; };
    if (C.Gargoyle.Duration && Active(5))
    {
        auto& S = Abilities.Add_GetRef({5, U.StoneReady, C.Gargoyle.Cooldown, 0, false});
        S.DefaultReady = U.HP * 100 < G.MaxHP(U) * C.Gargoyle.Trigger;
        if (!Dead && G.CanLand(U))
            S.Eligible.Add(int32(&U - G.Army.GetData()));
        return;
    }
    if (C.Ghost.SealSlot && Active(C.Ghost.SealSlot))
    {
        auto& S = Abilities.Add_GetRef({C.Ghost.SealSlot, U.SealReady, C.Ghost.Cooldown, C.Range, false});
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
            U.Next >= 0 && U.ChargeTicks >= 0 && !C.Charged(U.ChargeTicks) && C.Charged(U.ChargeTicks + 1) &&
            G.MoveRate(U) > 0 && C.Speed > 0;
        if (Ready)
            S.Eligible.Add(int32(&U - G.Army.GetData()));
        return;
    }
    for (const auto& Spell : C.Angel.Spells)
    {
        if (!Active(Spell.Slot))
            continue;
        auto& S = Abilities.Add_GetRef({Spell.Slot, U.Angel.ReadyAt[Spell.Slot], Spell.Cooldown, Spell.Range,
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
        Abilities.Add({C.Mage.TeleportSlot, U.Mage.TeleportReady, C.Mage.TeleportCD, 255.f, false});
    if (Active(FFireballRules::Slot))
        Abilities.Add({FFireballRules::Slot, U.Fireball.ReadyAt, C.Fireball.Cooldown, C.Fireball.Range, true});
    // Preserve the native mage's longest-ready tie order for "any skill".
    Abilities.StableSort([](const FAIAbility& A, const FAIAbility& B) { return A.ReadyAt < B.ReadyAt; });
    if (!CanStart)
        return;
    bool Blizzard = false;
    for (int32 I = 0; I < G.Army.Num(); ++I)
    {
        const auto& V = G.Army[I];
        if (V.HP <= 0 || (V.Side != U.Side && V.Invincible(G.Tick)))
            continue;
        const int32 D = G.Distance(U.Cell, V.Cell);
        if (Storm == ECastMode::Automatic && U.BlizzardReady <= G.Tick && V.Side != U.Side && D <= C.Blizzard.Range)
            Blizzard = true;
        for (auto& S : Abilities)
            if (S.Slot == C.Mage.TeleportSlot ? G.TeleportLanding(U, V) >= 0 : V.Side != U.Side && D <= S.Range)
                S.Eligible.Add(I);
    }
    if (Blizzard && !Dead)
        for (auto& S : Abilities)
            S.DefaultReady = S.ReadyAt < U.BlizzardReady;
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
    Source.Form = U.Form;
    Source.PossessedAt = U.PossessedAt;
    const auto& C = G.Cards[U.Card].Spec(U.Form);
    if (C.Ghost.SealSlot)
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
