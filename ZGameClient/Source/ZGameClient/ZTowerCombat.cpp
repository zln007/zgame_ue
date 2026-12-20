#include "ZBattle.h"

namespace ZGame
{
namespace
{
struct FLaserCycle
{
    ETowerPhase Phase = ETowerPhase::Idle;
    int32 Duration = 0, Elapsed = 0;
};

FLaserCycle CycleAt(const FBattle& G, int32 Cell)
{
    if (!G.Tiles.IsValidIndex(Cell)) return {};
    const auto& T = G.Tiles[Cell];
    if (T.Site != ESite::Tower || T.HP <= 0 || T.TowerState.LaserStart < 0) return {};
    const auto& Stats = G.TowerStats[T.Tower];
    const auto* Charge = Stats.Skill(3023);
    const auto* Beam = Stats.Skill(3024);
    if (!Charge || !Beam) return {};
    const int32 Warmup = Charge->Ticks(0), Fire = Beam->Ticks(0), Rest = Beam->Ticks(2);
    const int32 Age = (FMath::Max(0, G.Tick - T.TowerState.LaserStart) + T.TowerState.LaserAdvance / 100)
                      % (Warmup + Fire + Rest);
    if (Age < Warmup) return {ETowerPhase::Charging, Warmup, Age};
    if (Age < Warmup + Fire) return {ETowerPhase::Firing, Fire, Age - Warmup};
    return {ETowerPhase::Cooling, Rest, Age - Warmup - Fire};
}

struct FSiteShot
{
    int32 From, To, Delay;
    float Power;
    EDamageKind Kind;
};
using FSiteShots = TArray<FSiteShot, TInlineAllocator<8>>;

bool GrantsSoul(const FSoldier& Unit)
{
    return Unit.Side != NeutralSide && Unit.ExpiresAt < 0 && !Unit.Oni.Clone();
}

bool Cleansable(const FSoldier& Unit, int32 Tick)
{
    return Unit.Infection.Active(Tick) || Unit.Sealed(Tick) || Unit.Bats.Active(Tick) || Unit.Fear.Active(Tick);
}

// Follow removable debuffs in buff.xlsx priority order. Do not erase unrelated statuses.
void CleanseOne(FSoldier& U, int32 Tick)
{
    if (U.Infection.Active(Tick)) U.Infection = {};
    else if (U.Sealed(Tick)) U.ClearSeal();
    else if (U.Bats.Active(Tick)) U.Bats = {};
    else if (U.Fear.Active(Tick)) U.Fear = {};
}
}

bool FTowerStats::Load(const FRow& Row)
{
    const TArray<TSharedPtr<FJsonValue>>* Abilities = nullptr;
    const auto& Ids = Row->GetArrayField(TEXT("skills"));
    const int32 Slots = Row->GetIntegerField(TEXT("level")) == 4 ? 2 : 0;
    if (!Row->TryGetArrayField(TEXT("abilities"), Abilities) || Ids.Num() < Slots || Ids.Num() > 2 ||
        Abilities->Num() != 1 + Slots) return false;
    for (int32 I = 0; I < Abilities->Num(); ++I)
    {
        auto& A = I ? Skills[I - 1] : Trait;
        const auto& Data = (*Abilities)[I]->AsObject();
        const int32 Expected = I ? int32(Ids[I - 1]->AsNumber()) : Row->GetIntegerField(TEXT("trait"));
        if (!Data || !Data->TryGetNumberField(TEXT("id"), A.Id) || A.Id != Expected) return false;
        Data->TryGetNumberField(TEXT("targetJob"), A.TargetJob);
        Data->TryGetNumberField(TEXT("scope"), A.Scope);
        auto Read = [&](const TCHAR* Name, auto& Values)
        {
            const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
            if (!Data->TryGetArrayField(Name, List)) return 0;
            if (List->Num() > int32(UE_ARRAY_COUNT(Values))) return -1;
            for (int32 Index = 0; Index < List->Num(); ++Index)
                if (!(*List)[Index]->TryGetNumber(Values[Index]) || !FMath::IsFinite(Values[Index])) return -1;
            return List->Num();
        };
        const int32 N = Read(TEXT("params"), A.Param), B = Read(TEXT("buffParams"), A.Buff);
        if (N < 0 || B < 0) return false;
        int32 Required = 0, CD = INDEX_NONE;
        switch (A.Id)
        {
            case 3001: case 3065: Required = 1; break;
            case 3002: break;
            case 3003: case 3060: case 3070: case 3011: case 3021: case 3033: case 3063: case 3066: case 3067:
                Required = 2; break;
            case 3071: Required = 1; CD = 0; break;
            case 3012: case 3014: case 3031: case 3032: case 3062: case 3069:
                Required = 2; CD = 1; break;
            case 3034: Required = 3; CD = 1; break;
            case 3013: case 3022: case 3061: case 3064: case 3068:
                Required = 3; CD = 2; break;
            case 3023: Required = 1; break;
            case 3024: Required = 3; break;
            default: return false;
        }
        if (N < Required || ((A.Id == 3068 || A.Id == 3069) && B < 1) ||
            (A.Id == 3063 && A.TargetJob < 1)) return false;
        if (CD != INDEX_NONE)
        {
            A.Cooldown = A.Ticks(CD);
            if (A.Cooldown <= 0) return false;
        }
    }
    if (Trait.Id == 3070 || Trait.Id == 3071) return false;
    if (Skill(3070) || Skill(3071))
        return Trait.Id == 3003 && Skills[0].Id == 3070 && Skills[1].Id == 3071 && Skills[1].Scope == 1 &&
               Skills[0].Param[0] >= 0 && Skills[0].Param[1] >= 0 && Skills[0].Param[1] <= 100 &&
               Row->GetNumberField(TEXT("atk")) == 0 && Row->GetNumberField(TEXT("atkSpeed")) == 0 &&
               Row->GetIntegerField(TEXT("target")) == 2 && Row->GetIntegerField(TEXT("splash")) == 1;
    const auto* Charge = Skill(3023);
    const auto* Beam = Skill(3024);
    return (!Charge && !Beam) || (Charge && Beam && Charge->Ticks(0) > 0 && Beam->Ticks(0) > 0 && Beam->Ticks(2) > 0);
}

ETowerPhase FBattle::LaserPhase(int32 Cell) const { return CycleAt(*this, Cell).Phase; }
int32 FBattle::LaserDuration(int32 Cell) const { return CycleAt(*this, Cell).Duration; }
int32 FBattle::LaserRemaining(int32 Cell) const
{
    const auto Cycle = CycleAt(*this, Cell);
    const int32 Left = Cycle.Duration - Cycle.Elapsed;
    if (Cycle.Phase != ETowerPhase::Charging) return Left;
    const auto& State = Tiles[Cell].TowerState;
    const int32 Bonus = State.AttackSpeed.BonusAt(Tick);
    if (!Bonus) return Left;
    // Predict the actual firing tick, including any normal-speed tail after the buff expires.
    const int32 Work = Left * 100 - State.LaserAdvance % 100;
    const int32 FastTicks = FMath::Min(State.AttackSpeed.Until - Tick, FMath::DivideAndRoundUp(Work, 100 + Bonus));
    return FastTicks + FMath::DivideAndRoundUp(FMath::Max(0, Work - FastTicks * (100 + Bonus)), 100);
}

float FBattle::LaserProgress(int32 Cell, float SubTick) const
{
    const auto Cycle = CycleAt(*this, Cell);
    if (!Cycle.Duration) return 0.f;
    float Elapsed = Cycle.Elapsed + SubTick;
    if (Cycle.Phase == ETowerPhase::Charging)
    {
        const auto& State = Tiles[Cell].TowerState;
        Elapsed += (State.LaserAdvance % 100 + SubTick * State.AttackSpeed.BonusAt(Tick)) * .01f;
    }
    return FMath::Clamp(Elapsed / Cycle.Duration, 0.f, 1.f);
}

int32 FBattle::LaserEndCell(int32 Cell) const
{
    if (!Tiles.IsValidIndex(Cell) || Tiles[Cell].Site != ESite::Tower) return INDEX_NONE;
    const bool Red = Tiles[Cell].Side == 1;
    return Horizontal ? Cell / Cols * Cols + (Red ? 0 : Cols - 1)
                      : Cell % Cols + (Red ? Rows - 1 : 0) * Cols;
}

bool FBattle::LaserCovers(int32 Source, int32 Cell) const
{
    const int32 End = LaserEndCell(Source);
    if (End < 0 || !Tiles.IsValidIndex(Cell) || Source == Cell ||
        !TowerStats[Tiles[Source].Tower].Skill(3024)) return false;
    if (Horizontal ? Source / Cols != Cell / Cols : Source % Cols != Cell % Cols) return false;
    return End > Source ? Cell > Source : Cell < Source;
}

int32 FBattle::TowerAuraRadius(const FTile& Tile) const
{
    if (Tile.Site != ESite::Tower || Tile.Garrisoned() || Tile.HP <= 0) return INDEX_NONE;
    const auto& Trait = TowerStats[Tile.Tower].Trait;
    return Trait.Id == 3003 || Trait.Id == 3060 ? int32(Trait.Param[0]) : INDEX_NONE;
}

FBattle::FAuras FBattle::TowerAuras(const FSoldier& Unit) const
{
    FAuras Bonus;
    if (!Tiles.IsValidIndex(Unit.Cell)) return Bonus;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const auto& T = Tiles[I];
        if (T.Site != ESite::Tower || T.Garrisoned() || T.HP <= 0) continue;
        const auto& Stats = TowerStats[T.Tower];
        if (T.Side != Unit.Side)
        {
            // Gravity is a passive with its own range, independent of the inherited friendly aura.
            const auto* Gravity = Stats.Skill(3070);
            if (Gravity && !Unit.Invincible(Tick) && Distance(I, Unit.Cell) <= Gravity->Param[0])
                Bonus.Gravity = FMath::Max(Bonus.Gravity, Gravity->Param[1] * .01f);
            continue;
        }
        const int32 Radius = TowerAuraRadius(T);
        if (Radius < 0 || Distance(I, Unit.Cell) > Radius) continue;
        const auto& Trait = Stats.Trait;
        const float Value = Trait.Param[1] * .01f;
        if (Trait.Id == 3003 && AttackKind(Unit) == EDamageKind::Magic)
            Bonus.MagicAttack = FMath::Max(Bonus.MagicAttack, Value);
        if (Trait.Id == 3060 && !Unit.OnTower() && !Unit.Oni.Clone())
            Bonus.Defense = FMath::Max(Bonus.Defense, Value);
    }
    return Bonus;
}

void FBattle::GatherTowerSouls(const FSoldier& FallenUnit)
{
    if (!GrantsSoul(FallenUnit)) return;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        if (T.Site != ESite::Tower || T.HP <= 0) continue;
        const auto& Trait = TowerStats[T.Tower].Trait;
        const auto& Row = Towers[T.Tower];
        if (Trait.Id != 3065 || T.TowerState.Souls >= Trait.Param[0] ||
            Distance(I, FallenUnit.Cell) > Row->GetIntegerField(TEXT("range"))) continue;
        ++T.TowerState.Souls;
        TowerCues.Add({FMath::Max(Tick * BattleTime::Ms, FallenUnit.DeathContactMs),
            Row->GetIntegerField(TEXT("id")), 3065, FallenUnit.Cell, I, FallenUnit.Serial, T.Side});
    }
}

void FBattle::TouchMortarFire(FSoldier& U, bool Entered)
{
    if (U.HP <= 0 || U.Invincible(Tick) || (!U.Petrified(Tick) && Cards[U.Card].Spec(U.Form).Flying)) return;
    for (const auto& Fire : MortarFires)
    {
        // Contact occurs on landing and on entry, not on every tick spent inside the fire.
        if (U.Cell != Fire.Cell || U.Side == Fire.Side || !Fire.Active(Tick) || (!Entered && Tick != Fire.Start))
            continue;
        const FMageSource Owner{INDEX_NONE, Fire.Side, INDEX_NONE, Fire.Source, EUnitForm::Standard};
        const int32 Until = Tick + (Fire.End - Fire.Start);
        // Keep the next damage pulse, and keep caster-applied burns independent of the tower.
        if (auto* Burn = U.SpellBurns.FindByPredicate([](const FSpellBurn& B) { return B.Owner.Card == INDEX_NONE; }))
        {
            Burn->Owner = Owner;
            Burn->Until = FMath::Max(Burn->Until, Until);
            Burn->TowerPower = Fire.Power;
        }
        else U.SpellBurns.Add({Owner, Tick + BattleTime::Hz, Until, Fire.Power});
    }
}

// One tower's work for this tick. No pointers into Army survive the tick.
// The deferred building queue preserves simultaneous lethal tower shots.
struct FTowerCombat
{
    FBattle& G;
    const int32 Cell;
    FTile& Site;
    const FRow& Row;
    const FTowerStats& Stats;
    FSiteShots& Shots;
    const int32 Now, Id, Side, Range;
    const bool Ground;
    const float Attack;

    FTowerCombat(FBattle& Game, int32 At, FSiteShots& Out)
        : G(Game), Cell(At), Site(G.Tiles[Cell]), Row(G.Towers[Site.Tower]), Stats(G.TowerStats[Site.Tower]),
          Shots(Out), Now(G.Tick), Id(Row->GetIntegerField(TEXT("id"))), Side(Site.Side),
          Range(Row->GetIntegerField(TEXT("range"))), Ground(Row->GetIntegerField(TEXT("target")) == 1),
          Attack(Row->GetNumberField(TEXT("atk"))) {}

    bool CanHit(const FSoldier& U, bool Physical = false, bool GroundOnly = false) const
    {
        if (U.Side == Side || U.HP <= 0 || U.Invincible(Now)) return false;
        const auto& Body = G.Cards[U.Card].Spec(U.Form);
        return !((Ground || GroundOnly) && Body.Flying) && !(Physical && Body.Ghost.ImmunePhysical);
    }

    int32 Cue(int32 Skill, int32 To, int32 Target = INDEX_NONE) const
    {
        auto& Event = G.TowerCues.Add_GetRef({Now * BattleTime::Ms, Id, Skill, Cell, To,
            Target == INDEX_NONE ? INDEX_NONE : G.Army[Target].Serial, Side});
        if (Id == 241 && (Skill == 0 || Skill == 3022))
        {
            const auto* Fire = Stats.Skill(3021);
            const int32 Start = Now + FMortarFire::FlightTicks(Skill);
            // Repeated fragments still deal individual impact damage, but share one burning patch.
            if (Fire && !G.MortarFires.ContainsByPredicate([&](const FMortarFire& F)
                { return F.Side == Side && F.Cell == To && F.Start == Start; }))
                G.MortarFires.Add({Cell, Side, To, Start, Start + Fire->Ticks(1), Fire->Param[0]});
        }
        return Event.FlightMs();
    }

    float Damage(int32 Index, float Power, EDamageKind Kind, int32 Delay, bool Execute = false,
                 float ArmorScale = 1.f, bool Critical = false) const
    {
        return G.Strike(Index, Power, Kind == EDamageKind::Magic ? .8f : ArmorScale, nullptr, Critical, Cell,
                        Execute, nullptr, EMageHit::None, Kind, Delay, true);
    }

    void Laser() const
    {
        auto& State = Site.TowerState;
        auto Cycle = CycleAt(G, Cell);
        // The normal clock already advanced one tick. Only credit the interval just spent charging.
        // A newly entered charge starts at zero, and surplus charge never shortens a beam or its cooldown.
        const int32 Bonus = State.AttackSpeed.BonusAt(Now - 1);
        if (Bonus && Cycle.Phase == ETowerPhase::Charging && Cycle.Elapsed > 0)
        {
            const int32 Left = (Cycle.Duration - Cycle.Elapsed) * 100 - State.LaserAdvance % 100;
            State.LaserAdvance += FMath::Min(Bonus, Left);
            Cycle = CycleAt(G, Cell);
        }
        if (Cycle.Phase == ETowerPhase::Firing && Cycle.Elapsed == 0)
            State.LaserAdvance -= State.LaserAdvance % 100;
        if (Cycle.Phase == ETowerPhase::Charging && (Cycle.Elapsed == 0 || State.LaserStart == Now - 1))
            Cue(3023, Cell);
        if (Cycle.Phase != ETowerPhase::Firing || Cycle.Elapsed % BattleTime::Hz != 0) return;
        const int32 End = G.LaserEndCell(Cell);
        Cue(3024, End);
        const float Power = Attack * Stats.Skill(3024)->Param[1];
        const int32 Step = (End > Cell ? 1 : -1) * (G.Horizontal ? 1 : G.Cols);
        for (int32 At = Cell + Step; G.LaserCovers(Cell, At); At += Step)
        {
            const auto& T = G.Tiles[At];
            // A castle takes no damage, but does not stop the beam.
            if (T.IsDamageableStructure())
                Shots.Add({Cell, At, 0, Power, EDamageKind::Physical});
            for (int32 J : T.Occupants)
                Damage(J, Power, EDamageKind::Physical, 0);
        }
    }

    void OnHit(FSoldier& U, int32 Delay) const
    {
        auto& D = U.TowerDebuffs;
        for (const auto& A : Stats.Skills)
        {
            const auto& P = A.Param;
            if (A.Id == 3067 && U.HP <= 0 && GrantsSoul(U))
            {
                auto& Souls = Site.TowerState.Souls;
                Souls = FMath::Min(int32(Stats.Trait.Param[0]), Souls + int32(P[0]));
                Site.HP = FMath::Min(Site.MaxHP, Site.HP + Site.MaxHP * P[1] * .01f);
            }
            if (U.HP <= 0 || U.RevivedMs == Now * BattleTime::Ms + Delay) continue;
            if (A.Id == 3011)
            {
                D.SlowUntil = Now + A.Ticks(1);
                D.SlowMul = 1 - P[0] * .01f;
            }
            if (A.Id == 3033)
                U.Curse = {Now, Now + A.Ticks(1), P[0] * .01f};
        }
    }

    void Shoot(TConstArrayView<int32> Hostiles) const
    {
        if ((Site.Cooldown -= BattleTime::Seconds) > .0001f) return;
        EDamageKind Kind = EDamageKind::NonPhysical;
        for (const auto& Type : Row->GetArrayField(TEXT("damageTypes")))
        {
            Kind = DamageKindFromTag(Type->AsNumber());
            if (Kind != EDamageKind::NonPhysical) break;
        }
        const bool Physical = Kind == EDamageKind::Physical;
        const auto Target = G.PickTowerTarget(Cell, Hostiles, Physical, Ground);
        if (Target.Cell == INDEX_NONE) return;
        const int32 Delay = Cue(0, Target.Cell, Target.Index);
        // 0 = a single entity, 1 = its entire hex, 2 = that hex and its neighbours.
        const int32 Splash = Row->GetIntegerField(TEXT("splash"));
        auto Covers = [&](int32 At) { return Splash > 0 && G.Distance(At, Target.Cell) < Splash; };
        const auto* Pierce = Stats.Skill(3063);
        const auto& Trait = Stats.Trait;
        const float Chance = Row->GetNumberField(TEXT("crit")) * .01f;
        const bool Critical = Chance > 0 && Target.Index >= 0 && G.Random.FRand() < Chance;
        for (int32 J = 0; J < G.Army.Num(); ++J)
        {
            auto& U = G.Army[J];
            if ((J != Target.Index && !Covers(U.Cell)) || !CanHit(U, Physical)) continue;
            float Power = Attack * (Critical ? 1.5f : 1.f);
            if (Trait.Id == 3001 && G.Cards[U.Card].JobId == Row->GetIntegerField(TEXT("bonusJob")))
                Power *= Row->GetNumberField(TEXT("bonusMul"));
            if (Pierce && G.Cards[U.Card].JobId == Pierce->TargetJob)
                Power *= 1 + Pierce->Param[1] * .01f;
            if (Damage(J, Power, Kind, Delay, false, Pierce ? 1 - Pierce->Param[0] * .01f : 1.f, Critical) > 0)
                OnHit(U, Delay);
        }
        for (int32 Other : Hostiles)
            if (Other == Target.Cell || Covers(Other))
                Shots.Add({Cell, Other, Delay, Attack, Kind});
        Site.Cooldown = 1. / Row->GetNumberField(TEXT("atkSpeed"));
    }

    bool Support(const FTowerAbility& A) const
    {
        const bool Shield = A.Id == 3061;
        int32 Best = INDEX_NONE;
        float Lowest = MAX_flt;
        for (int32 I = 0; I < G.Army.Num(); ++I)
        {
            const auto& U = G.Army[I];
            if (U.Side != Side || U.HP <= 0 || U.OnTower() || G.Distance(Cell, U.Cell) > Range) continue;
            const float Ratio = U.HP / G.MaxHP(U);
            if (Shield ? U.Ward.Active(Now) :
                ((Ratio >= 1 || U.BlocksHeal(Now)) && !Cleansable(U, Now))) continue;
            if (Ratio < Lowest)
            {
                Best = I;
                Lowest = Ratio;
            }
        }
        if (Best < 0) return false;
        auto& Chosen = G.Army[Best];
        Cue(A.Id, Chosen.Cell, Shield ? Best : INDEX_NONE);
        if (Shield)
            Chosen.Ward = {A.Param[0], A.Param[0], Now + A.Ticks(1)};
        else
            for (int32 I : G.Tiles[Chosen.Cell].Occupants)
            {
                auto& U = G.Army[I];
                if (U.Side != Side || U.HP <= 0 || U.OnTower()) continue;
                CleanseOne(U, Now);
                G.Heal(U, A.Param[0]);
            }
        return true;
    }

    void PierceLine(const FTowerAbility& A, int32 Primary) const
    {
        // Rays pass through the same hex centres, continue behind the first victim,
        // and cannot reach a parallel lane or a unit behind the weapon.
        const auto Origin = Site.Cube;
        const auto Ray = G.Tiles[G.Army[Primary].Cell].Cube - Origin;
        const int32 Len = G.Distance(Cell, G.Army[Primary].Cell);
        TArray<int32, TInlineAllocator<8>> Targets;
        for (int32 I = 0; I < G.Army.Num(); ++I)
        {
            const auto& U = G.Army[I];
            if (!CanHit(U, true)) continue;
            const int32 D = G.Distance(Cell, U.Cell);
            if (D <= Range && (G.Tiles[U.Cell].Cube - Origin) * Len == Ray * D)
                Targets.Add(I);
        }
        Targets.StableSort([&](int32 I, int32 J) {
            return G.Distance(Cell, G.Army[I].Cell) < G.Distance(Cell, G.Army[J].Cell);
        });
        const int32 N = FMath::Min(int32(A.Param[0]), Targets.Num());
        if (N == 0) return;
        const int32 Last = Targets[N - 1];
        const int32 Delay = Cue(A.Id, G.Army[Last].Cell, Last);
        for (int32 J = 0; J < N; ++J)
            Damage(Targets[J], Attack * A.Param[1], EDamageKind::Physical, Delay);
    }

    void Volley(const FTowerAbility& A) const
    {
        Site.TowerState.Souls = 0;
        int32 Next = 0;
        for (int32 Shot = 0; Shot < int32(A.Param[0]); ++Shot)
        {
            bool Found = false;
            for (int32 N = 0; N < G.Army.Num(); ++N)
            {
                const int32 J = Next;
                Next = (Next + 1) % G.Army.Num();
                const auto& U = G.Army[J];
                if (!CanHit(U) || G.Distance(Cell, U.Cell) > Range) continue;
                Damage(J, A.Param[1], EDamageKind::Magic, Cue(A.Id, U.Cell, J));
                Found = true;
                break;
            }
            if (!Found) break;
        }
    }

    bool BlackHole() const
    {
        // Target preferences still apply. Never offer buildings as the centre of this spell.
        const auto Pick = G.PickTowerTarget(Cell, {}, false, Ground);
        if (Pick.Cell == INDEX_NONE) return false;
        Cue(3071, Pick.Cell);
        const int32 Contact = Now * BattleTime::Ms;
        for (int32 Index : G.Tiles[Pick.Cell].Occupants)
        {
            auto& U = G.Army[Index];
            if (U.Cell != Pick.Cell || !CanHit(U)) continue;
            // Instant death uses the normal death triggers, without a damage event or ward absorption.
            U.HP = 0;
            if (G.TryImmortal(U, Contact)) continue;
            if (U.Side != NeutralSide) ++G.Kills[Side];
            G.RecordDeath(U, Contact, true);
        }
        return true;
    }

    bool Cast(const FTowerAbility& A) const
    {
        if (A.Id == 3071) return BlackHole();
        if (A.Id == 3061 || A.Id == 3062) return Support(A);
        auto& Souls = Site.TowerState.Souls;
        const auto& P = A.Param;
        if (A.Id == 3031)
        {
            // A unit-only spell must not break a basic attack's lock on a building.
            const auto Focus = Site.TowerFocus;
            const auto Pick = G.PickTowerTarget(Cell, {}, false, Ground);
            if (Focus.Kind == EAITarget::Building) Site.TowerFocus = Focus;
            if (Pick.Index == INDEX_NONE) return false;
            const bool Execute = G.Cards[G.Army[Pick.Index].Card].Rank <= 2;
            Damage(Pick.Index, Attack * P[0], EDamageKind::Magic, Cue(A.Id, Pick.Cell, Pick.Index), Execute);
            return true;
        }
        if ((A.Id == 3066 && Souls < Stats.Trait.Param[0]) || (A.Id == 3068 && Souls < P[0])) return false;
        const bool Physical = A.Id == 3013 || A.Id == 3014 || A.Id == 3022 || A.Id == 3064;
        const bool GroundOnly = A.Id == 3012 || A.Id == 3069;
        const int32 Radius = A.Id == 3069 ? A.Scope - 1 : Range;
        int32 Best = INDEX_NONE;
        float BestScore = -MAX_flt;
        for (int32 I = 0; I < G.Army.Num(); ++I)
        {
            const auto& U = G.Army[I];
            if (!CanHit(U, Physical, GroundOnly)) continue;
            const int32 D = G.Distance(Cell, U.Cell);
            if (D > Radius || (A.Id == 3034 && G.Cards[U.Card].Rank >= LegendaryRank)) continue;
            const float Score = A.Id == 3013 ? U.HP : -D;
            if (Score > BestScore)
            {
                Best = I;
                BestScore = Score;
            }
        }
        if (Best < 0) return false;
        auto& Target = G.Army[Best];
        const int32 Center = A.Id == 3069 ? Cell : Target.Cell;
        switch (A.Id)
        {
        case 3013:
        {
            const bool Execute = G.Cards[Target.Card].Rank <= 2 && G.RollSkill(Side, P[1] * .01f);
            Damage(Best, Attack * P[0], EDamageKind::Physical, Cue(A.Id, Center, Best), Execute);
            return true;
        }
        case 3022:
        {
            const auto& Ring = G.Tiles[Center].Adjacent;
            for (int32 N = 0; N < int32(P[0]); ++N)
            {
                // Each submunition independently picks an in-bounds hex; repeats and misses are legal.
                const int32 Pick = G.Random.RandRange(0, Ring.Num());
                const int32 At = Pick == Ring.Num() ? Center : Ring[Pick];
                const int32 Delay = Cue(A.Id, At);
                for (int32 J : G.Tiles[At].Occupants)
                    if (CanHit(G.Army[J], true))
                        Damage(J, P[1], EDamageKind::Physical, Delay);
            }
            return true;
        }
        case 3034:
            Cue(A.Id, Center, Best);
            Target.TowerDebuffs.FrogUntil = Now + A.Ticks(0);
            Target.TowerDebuffs.FrogMove = 1 - P[2] * .01f;
            Target.InterruptCharge();
            return true;
        case 3064:
            PierceLine(A, Best);
            return true;
        case 3066:
            Volley(A);
            return true;
        case 3068:
            Souls -= int32(P[0]);
            break;
        }
        const int32 Delay = Cue(A.Id, Center);
        const int32 Reach = FMath::Max(0, A.Scope - 1);
        for (int32 J = 0; J < G.Army.Num(); ++J)
        {
            auto& U = G.Army[J];
            if (!CanHit(U, Physical, GroundOnly) || G.Distance(Center, U.Cell) > Reach) continue;
            auto& D = U.TowerDebuffs;
            switch (A.Id)
            {
            case 3012:
                if (!D.Rooted(Now)) D.RootStart = Now;
                D.RootUntil = FMath::Max(D.RootUntil, Now + A.Ticks(0));
                U.InterruptCharge();
                break;
            case 3014:
                Damage(J, Attack * P[0], EDamageKind::Physical, Delay);
                break;
            case 3032:
            {
                const int32 Until = Now + A.Ticks(0);
                U.SealUntil = FMath::Max(U.SealUntil, Until);
                D.SealFxUntil = Until;
                break;
            }
            case 3068:
                D.AgeEnds.RemoveAll([&](int32 End) { return End <= Now; });
                D.AgeEnds.Add(Now + A.Ticks(1));
                D.AgeUntil = FMath::Max(D.AgeUntil, D.AgeEnds.Last());
                D.AgeMul = 1 - A.Buff[0] * .01f;
                U.HP = FMath::Min(U.HP, G.MaxHP(U));
                U.RevealHealth(Now);
                break;
            case 3069:
                U.Fear = {Now + A.Ticks(0), A.Buff[0] * .01f, Side, Now * BattleTime::Ms};
                break;
            }
        }
        return true;
    }

    void Run(TConstArrayView<int32> Hostiles) const
    {
        if (Stats.Skill(3023))
        {
            Laser();
            return;
        }
        for (int32 Slot : {0,1})
        {
            const auto& A = Stats.Skills[Slot];
            auto& ReadyAt = Site.TowerState.ReadyAt[Slot];
            if ((A.Cooldown > 0 || A.Id == 3066) && Now >= ReadyAt && Cast(A))
                ReadyAt = Now + A.Cooldown;
        }
        if (!Stats.Skill(3071)) Shoot(Hostiles);
    }
};

void FBattle::TickBuildings()
{
    TArray<int32, TInlineAllocator<4>> TowerCells[2];
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const auto& T = Tiles[I];
        if (T.Site == ESite::Tower && T.HP > 0)
            TowerCells[T.Side].Add(I);
    }
    FSiteShots Shots;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        auto& T = Tiles[I];
        if (T.Site == ESite::Empty) continue;
        if (T.Income && ++T.Timer >= FTile::IncomeTicks)
        {
            const bool DoubleMine = HandMode && T.Site == ESite::Mine && Tick < Hands[T.Side].GoldRushEnd;
            T.PaidTick = Tick;
            T.PaidGold = CreditGold(T.Side, T.Income * (DoubleMine ? 2 : 1));
            T.Timer = 0;
        }
        if (T.Site == ESite::Camp) Spawn(I);
        if (T.Site == ESite::Tower && T.HP > 0 && !T.Garrisoned())
            FTowerCombat(*this, I, Shots).Run(TowerCells[1 - T.Side]);
        if (T.Site != ESite::Castle || (T.Cooldown -= BattleTime::Seconds) > .0001f) continue;
        // Castles keep their original nearest-soldier targeting and tie break.
        const auto Row = Data->GetObjectField(TEXT("castle"));
        float Range = Row->GetNumberField(TEXT("range"));
        int32 Enemy = INDEX_NONE;
        for (int32 J = 0; J < Army.Num(); ++J)
        {
            const auto& U = Army[J];
            if (U.Side == T.Side || U.HP <= 0 || U.Invincible(Tick) || Cards[U.Card].Spec(U.Form).Ghost.ImmunePhysical)
                continue;
            const int32 D = Distance(I, U.Cell);
            if (D <= Range)
            {
                Range = D;
                Enemy = J;
            }
        }
        if (Enemy < 0) continue;
        Strike(Enemy, Row->GetNumberField(TEXT("atk")), 1.f, nullptr, false, I, false, nullptr,
               EMageHit::None, EDamageKind::Physical);
        T.Cooldown = Row->GetNumberField(TEXT("interval"));
    }
    for (const auto& Hit : Shots)
    {
        auto& Target = Tiles[Hit.To];
        if (Target.HP <= 0) continue;
        FImpact Event{Tick, Hit.From, Hit.To, DamageBuilding(Target, Hit.Power, Hit.Kind), false};
        Event.DelayMs = Hit.Delay;
        Event.Tower = true;
        Impact(Event, nullptr);
        if (Target.HP <= 0 && Tiles[Hit.From].Side == Target.Side)
            Target.DestroyedByNeutral = true; // Friendly fire cannot award the opponent territory.
    }
}
}
