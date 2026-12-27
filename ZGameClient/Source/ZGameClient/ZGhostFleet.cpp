#include "ZBattle.h"

namespace ZGame
{
bool FGhostFleetRules::Load(const FRow& Row)
{
    const FRow* Object = nullptr;
    if (!Row->TryGetObjectField(TEXT("ghostFleet"), Object)) return false;
    const auto& R = **Object;
    const auto Number = [&](const TCHAR* Key) { return FFixed(R.GetNumberField(Key)); };
    const auto Seconds = [&](const TCHAR* Key) { return BattleTime::FromSeconds(Number(Key)); };
    Ram = Number(TEXT("ram"));
    RamCD = Seconds(TEXT("ramCD"));
    RamRange = R.GetIntegerField(TEXT("ramRange"));
    RamRadius = R.GetIntegerField(TEXT("ramRadius"));
    // Older replay snapshots used a short approach and a single-cell broadside.
    if (R.HasField(TEXT("ramStun")))
    {
        const int32 Stun = Seconds(TEXT("ramStun")), Voyage = Seconds(TEXT("sailTime"));
        const int32 Splash = R.GetIntegerField(TEXT("shellRadius"));
        if (Stun < 0 || Stun > BattleTime::Limit || Voyage <= 0 || Voyage > MAX_uint8 ||
            Splash < 0 || Splash > 64) return false;
        RamStun = uint16(Stun);
        SailTicks = uint8(Voyage);
        ShellRadius = uint8(Splash);
    }
    Cap1 = R.GetIntegerField(TEXT("cap1"));
    XP = R.GetIntegerField(TEXT("xp"));
    PerStar = R.GetIntegerField(TEXT("perStar"));
    PerRank = R.GetIntegerField(TEXT("perRank"));
    Range = R.GetIntegerField(TEXT("range"));
    TideRange = R.GetIntegerField(TEXT("tideRange"));
    TideRadius = R.GetIntegerField(TEXT("tideRadius"));
    Tide = Number(TEXT("tide"));
    TideCD = Seconds(TEXT("tideCD"));
    Cap3 = R.GetIntegerField(TEXT("cap3"));
    AuraLevel = R.GetIntegerField(TEXT("auraLevel"));
    StarBonus = Number(TEXT("starBonus")) / 100;
    RankBonus = Number(TEXT("rankBonus")) / 100;
    Cap4 = R.GetIntegerField(TEXT("cap4"));
    ReviveLevel = R.GetIntegerField(TEXT("reviveLevel"));
    ReviveCD = Seconds(TEXT("reviveCD"));
    Cap5 = R.GetIntegerField(TEXT("cap5"));
    Rays = R.GetIntegerField(TEXT("rays"));
    Laser = Number(TEXT("laser"));
    Duration = Seconds(TEXT("duration"));
    Charge = Seconds(TEXT("charge"));
    Cooldown = Seconds(TEXT("cooldown"));
    const auto& Table = R.GetArrayField(TEXT("levels"));
    if (Table.Num() != UE_ARRAY_COUNT(Levels) || Cap1 < 1 || Cap1 > Cap3 || Cap3 > Cap4 || Cap4 > Cap5 ||
        Cap5 > Table.Num() || Rays < 1 || Rays > 6 || FMath::Min3(Charge, Duration, Cooldown) <= 0 ||
        FMath::Min3(ReviveCD, RamCD, TideCD) <= 0) return false;
    for (int32 I = 0; I < Table.Num(); ++I)
    {
        const auto& L = *Table[I]->AsObject();
        auto& V = Levels[I];
        V.XP = L.GetIntegerField(TEXT("xp"));
        V.HP = L.GetNumberField(TEXT("hp"));
        V.Attack = L.GetNumberField(TEXT("atk"));
        V.Defense = L.GetNumberField(TEXT("armor"));
        V.Rate = L.GetNumberField(TEXT("rate"));
        V.Crit = FFixed(L.GetNumberField(TEXT("crit"))) / 100;
        V.PowerShare = FFixed(L.GetNumberField(TEXT("powerShare"))) / 100;
        V.SpeedShare = FFixed(L.GetNumberField(TEXT("speedShare"))) / 100;
        if (V.HP <= 0 || V.Rate <= 0 || (I + 1 < Cap5 && V.XP <= 0)) return false;
    }
    return true;
}

bool FBattle::TryCaptainCast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& Body = Card.Spec(U.Form);
    if (!Body.Fleet || U.Sealed(Tick) || U.Recovery > 0 || U.CastingUntil > Tick || U.OnTower()) return false;
    const auto& R = *Body.Fleet;
    for (int32 Slot : {5, 2})
    {
        const bool Ram = Slot == 5;
        int32& ReadyAtTick = Ram ? U.RamReady : U.TideReady;
        if (Tick < ReadyAtTick || !Body.AllowsCast(Slot, U.Stars(Card), Order)) continue;
        const int32 Range = Ram ? R.RamRange : R.TideRange;
        int32 Cell = INDEX_NONE, Nearest = Range + 1;
        for (const auto& Enemy : Army)
        {
            if (Enemy.Side == U.Side || Enemy.HP <= 0 || Enemy.Invincible(Tick)) continue;
            if (Ram && Tiles[Enemy.Cell].Site != ESite::Empty) continue;
            const int32 D = Distance(U.Cell, Enemy.Cell);
            if (D < Nearest || (D == Nearest && Enemy.Cell < Cell))
            {
                Cell = Enemy.Cell;
                Nearest = D;
            }
        }
        if (Cell < 0) continue;
        const int32 CD = Ram ? R.RamCD : R.TideCD;
        if (BlockedByContract(U, Slot, CD, ReadyAtTick)) return true;
        ReadyAtTick = StartCooldown(U, Slot, CD);
        U.AimCell = U.FleetTarget = Cell;
        U.PlaySkill(Slot, Tick);
        // Simulation uses the same timings without artwork (server, replay and sandbox).
        U.FleetRelease = Tick + (Ram ? int32(R.SailTicks) : FMath::DivideAndRoundUp(350, BattleTime::Ms));
        U.CastingUntil = FMath::Max(U.FleetRelease + 1, Tick + FMath::DivideAndRoundUp(1080, BattleTime::Ms));
        return true;
    }
    return false;
}

// Tile selection and the area of a hit are different decisions. Measure the latter from
// the tile centre to each current foot point, including the boundary, with no square corners.
static bool InFleetCircle(const FBattle& G, const FSoldier& Unit, int32 Cell, int32 Radius)
{
    const FIntPoint D = G.FeetXY(Unit) - G.CenterXY(Cell);
    const int64 R = int64(Radius) * FBattle::GridScale;
    return int64(D.X)*D.X + int64(D.Y)*D.Y <= R*R;
}

void FBattle::ReleaseFleet(FSoldier& U)
{
    const int32 Cell = U.FleetTarget, Slot = U.SkillSlot;
    U.FleetRelease = U.FleetTarget = INDEX_NONE;
    const auto& Card = Cards[U.Card];
    const auto& Body = Card.Spec(U.Form);
    if (!Body.Fleet || !Tiles.IsValidIndex(Cell) || (Slot != 5 && Slot != 2) || U.HP <= 0) return;
    const auto& R = *Body.Fleet;
    const bool Ram = Slot == 5;
    const int32 Radius = Ram ? R.RamRadius : R.TideRadius, Stars = U.Stars(Card);
    const FFixed Damage = Body.KnowledgeAt(Stars) * (Ram ? R.Ram : R.Tide);
    const FMageSource Source{U.Serial, U.Side, U.Card, U.Cell, U.Form};
    // From stays unset for the transient zero-star hull. A surviving ship owns the impact cell.
    FleetCues.Add({Tick, INDEX_NONE, Cell, Slot, U.Side, Radius});
    // Use the original footprint for the whole cast. Relocating a soldier changes tile occupancy.
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& V = Army[I];
        if (V.Side == U.Side || V.HP <= 0 || V.Invincible(Tick)) continue;
        if (Ram ? !InFleetCircle(*this,V,Cell,Radius) : Distance(V.Cell,Cell) > Radius) continue;
        if (!Ram && V.Cell != Cell)
        {
            FIntPoint Landing;
            if (!RTS() || FindFoot(Cell, Cards[V.Card].Spec(V.Form), Landing, I))
                Relocate(V, Cell);
        }
        const auto Hit = Strike(I, Damage, Ram ? FFixed(1) : FFixed::Percent(80), nullptr, false, U.Cell, false, &Source,
                                EMageHit::None, Ram ? EDamageKind::Physical : EDamageKind::Magic);
        if (Ram && R.RamStun && V.HP > 0 && !Hit.Revived)
        {
            V.Frost.StunUntil = FMath::Max(V.Frost.StunUntil, Tick + R.RamStun);
            V.InterruptCharge();
            V.Walking = false;
        }
    }
    const bool Advanced = U.Form == EUnitForm::Advanced ||
        (U.Form == EUnitForm::Standard && U.Side == 0 && Card.Advanced);
    const int32 Cap = R.Cap(Stars, Advanced);
    if (!Ram || !Cap) return;

    // Do not replace a building erected during the voyage. The hull never snaps to a different tile.
    const int32 Cannon = TowerRoot(2);
    auto& T = Tiles[Cell];
    if (Cannon < 0 || T.Site != ESite::Empty) return;
    FleetCues.Last().From = Cell;
    CreateSite(U.Side, Cell, ESite::Tower, Cannon, true);
    T.TowerState = {};
    T.TowerState.GMPlaced = true;
    auto& S = T.TowerState.Ship;
    S.Owner = U.Serial;
    S.Card = U.Card;
    S.Stars = Stars;
    S.Advanced = Advanced;
    S.Cap = Cap;
    T.Level = 1;
    T.HP = T.MaxHP = R.Levels[0].HP;
    RefreshShip(T);
    T.Cooldown = S.Rate * .35;
    // Only the centre is solid. Clear its footprint after resolving the entire circle.
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        auto& V = Army[I];
        if (V.HP <= 0 || V.OnTower() || Distance(Cell,V.Cell) > 1) continue;
        const auto& Spec = Cards[V.Card].Spec(V.Form);
        if (V.Cell == Cell)
        {
            const int32 Ahead = Cell + (T.Side ? -1 : 1);
            FIntPoint Point;
            if (Tiles.IsValidIndex(Ahead) && Ahead / Cols == Cell / Cols && Tiles[Ahead].Site == ESite::Empty &&
                (!RTS() ? Tiles[Ahead].CanStand(V.Side, Spec.Flying) : FindFoot(Ahead, Spec, Point, I)))
            {
                Relocate(V, Ahead);
                continue;
            }
            if (!RTS())
            {
                for (int32 To : T.Adjacent)
                    if (Tiles[To].CanStand(V.Side, Spec.Flying)) { Relocate(V, To); break; }
                continue;
            }
        }
        if (RTS() && !FreeFoot(FeetXY(V), BodyRadius(V), Spec.Flying, I, false)) ResetFoot(V);
    }
}

bool FBattle::ShipAura(const FTile& T) const
{
    return T.Ship() && T.HP > 0 && T.TowerState.Ship.Stars >= 3 && T.Level >= ShipRules(T).AuraLevel;
}
bool FBattle::ShipRevives(const FTile& T) const
{
    return T.Ship() && T.HP > 0 && T.TowerState.Ship.Stars >= 4 && T.Level >= ShipRules(T).ReviveLevel;
}
bool FBattle::Gunship(const FTile& T) const
{
    return T.Ship() && T.TowerState.Ship.Advanced && T.Level >= ShipRules(T).Cap5;
}

void FBattle::RefreshShip(FTile& T)
{
    auto& S = T.TowerState.Ship;
    const auto& R = ShipRules(T);
    const auto& L = R.Levels[T.Level - 1];
    if (const auto* Owner = Soldier(S.Owner); Owner && Owner->HP > 0 && Owner->Side == T.Side && Owner->Card == S.Card)
    {
        S.CaptainPower = EffectiveAttack(*Owner);
        S.CaptainRate = AttackRate(*Owner) / Cards[S.Card].Spec(Owner->Form).Interval;
    }
    S.Attack = L.Attack + S.CaptainPower * L.PowerShare;
    S.RateFactor = FMath::Max(FFixed(.05), 1 + (S.CaptainRate - 1) * L.SpeedShare);
    S.Rate = L.Rate * S.RateFactor;
    if (ShipRevives(T) && S.ReviveAt == 0) S.ReviveAt = Tick + R.ReviveCD;
    if (Gunship(T) && S.Phase == ETowerPhase::Idle)
    {
        S.Phase = ETowerPhase::Charging;
        S.PhaseAt = Tick;
    }
}

bool FBattle::ClaimSoul(const FSoldier& Dead)
{
    if (Dead.Raised() || Dead.Oni.Clone() || Dead.Consumed || Dead.Side == NeutralSide) return false;
    int32 At = INDEX_NONE, Best = MAX_int32;
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const auto& T = Tiles[I];
        if (!T.Ship() || T.HP <= 0 || (T.Level == T.TowerState.Ship.Cap && !ShipRevives(T))) continue;
        const int32 D = Distance(Dead.Cell, I);
        if (D < Best) { Best = D; At = I; }
    }
    if (At < 0) return false;
    auto& T = Tiles[At];
    auto& S = T.TowerState.Ship;
    const auto& R = ShipRules(T);
    const auto& Victim = Cards[Dead.Card];
    const int32 Stars = Dead.Stars(Victim);
    if (S.Stars >= 4) S.Souls.Add({Dead.Card, Stars, Dead.Form});
    if (T.Level < S.Cap)
        S.XP += R.XP + R.PerStar * Stars + R.PerRank * FMath::Max(0, Victim.Rank - 1);
    while (T.Level < S.Cap && S.XP >= R.Levels[T.Level - 1].XP)
    {
        S.XP -= R.Levels[T.Level - 1].XP;
        ++T.Level;
        const FFixed NewHP = R.Levels[T.Level - 1].HP;
        T.HP = FMath::Clamp(T.HP + NewHP - T.MaxHP, FFixed(1), NewHP);
        T.MaxHP = NewHP;
        RefreshShip(T);
    }
    if (T.Level == S.Cap) S.XP = 0;
    return true;
}

FFixed FBattle::ShipBonus(const FSoldier& Ally, const FSoldier& Target) const
{
    if (Ally.Side == Target.Side || Ally.Side == NeutralSide) return 0;
    const auto& A = Cards[Ally.Card];
    const auto& B = Cards[Target.Card];
    const int32 Stars = FMath::Max(0, Ally.Stars(A) - Target.Stars(B));
    const int32 Ranks = FMath::Max(0, A.Rank - B.Rank);
    if (!Stars && !Ranks) return 0;
    for (int32 Cell = 0; Cell < Tiles.Num(); ++Cell)
    {
        const auto& T = Tiles[Cell];
        if (T.Side == Ally.Side && ShipAura(T) &&
            (!RevisedSkillAreas() || Distance(Ally.Cell, Cell) <= SkillRadius(TEXT("3086"), 2)))
        {
            const auto& R = ShipRules(T);
            return Stars * R.StarBonus + Ranks * R.RankBonus;
        }
    }
    return 0;
}

static FIntPoint FleetDirection(int32 I)
{
    static const FIntPoint Directions[] = {{-1,0},{1,0},{-1,-1},{1,1},{-1,1},{1,-1}};
    return Directions[I];
}

int32 FBattle::ShipRayEnd(int32 From, int32 Direction) const
{
    const FIntPoint D = FleetDirection(Direction);
    FIntPoint P(From % Cols, From / Cols);
    while (P.X + D.X >= 0 && P.X + D.X < Cols && P.Y + D.Y >= 0 && P.Y + D.Y < Rows) P += D;
    return P.Y * Cols + P.X;
}

void FBattle::FireShipLaser(int32 Cell)
{
    const auto& T = Tiles[Cell];
    const auto& R = ShipRules(T);
    const FFixed Power = T.TowerState.Ship.Attack * R.Laser;
    for (int32 J = 0; J < R.Rays; ++J)
    {
        const int32 End = ShipRayEnd(Cell, J);
        const auto D = FleetDirection(J);
        for (int32 I = Cell; I != End;)
        {
            I += D.Y * Cols + D.X;
            auto& Target = Tiles[I];
            if (Target.IsEnemySkillBuilding(T.Side))
            {
                FImpact Event{Tick, Cell, I, DamageBuilding(Target, Power, EDamageKind::Physical), false};
                Event.Tower = true;
                Impact(Event, nullptr);
            }
            for (int32 Index : Target.Occupants)
                if (Army[Index].Side == 1 - T.Side)
                    Strike(Index, Power, 1, nullptr, false, Cell, false, nullptr, EMageHit::None,
                           EDamageKind::Physical, 0, 3024);
        }
    }
}

void FBattle::TickShip(int32 Cell)
{
    auto& T = Tiles[Cell];
    auto& S = T.TowerState.Ship;
    const auto& R = ShipRules(T);
    RefreshShip(T);
    if (ShipRevives(T) && Tick >= S.ReviveAt && !S.Souls.IsEmpty())
    {
        const FShipSoul Soul = S.Souls[0];
        for (int32 At : T.Adjacent)
        {
            FIntPoint Point;
            if (Tiles[At].Site != ESite::Empty || !FindFoot(At, Cards[Soul.Card].Spec(Soul.Form), Point)) continue;
            Place(T.Side, At, Soul.Card, INDEX_NONE, Soul.Form, Soul.Stars);
            auto& V = Army.Last();
            V.RaisedAt = Tick;
            V.HP = MaxHP(V); // Race-dependent modifiers now use the undead roster.
            OnRevived(V);
            V.RevealHealth(Tick);
            S.Souls.RemoveAt(0, 1, EAllowShrinking::No);
            S.ReviveAt = Tick + R.ReviveCD;
            break;
        }
    }
    if (Gunship(T))
    {
        const int32 Age = Tick - S.PhaseAt;
        if (S.Phase == ETowerPhase::Charging && Age > 0 && (S.ChargeWork += S.RateFactor) >= R.Charge)
        {
            S.Phase = ETowerPhase::Firing;
            S.PhaseAt = Tick;
            S.ChargeWork = 0;
        }
        if (S.Phase == ETowerPhase::Firing)
        {
            const int32 Elapsed = Tick - S.PhaseAt;
            if (Elapsed >= R.Duration) { S.Phase = ETowerPhase::Cooling; S.PhaseAt = Tick; }
            else if (Elapsed % BattleTime::Hz == 0) FireShipLaser(Cell);
        }
        else if (S.Phase == ETowerPhase::Cooling && Age >= R.Cooldown)
        {
            S.Phase = ETowerPhase::Charging;
            S.PhaseAt = Tick;
        }
    }
    // Randomize over occupied cells, not soldiers. Each eligible cell has equal weight.
    T.Cooldown -= S.Rate * BattleTime::FixedStep;
    if (T.Cooldown > 0) return;
    TArray<int32, TInlineAllocator<16>> Targets;
    for (const auto& V : Army)
        if (V.Side != T.Side && V.HP > 0 && !V.Invincible(Tick) && Distance(Cell, V.Cell) <= R.Range &&
            !Cards[V.Card].Spec(V.Form).Ghost.ImmunePhysical)
            Targets.AddUnique(V.Cell);
    if (Targets.IsEmpty()) { T.Cooldown = 0; return; }
    const int32 At = Targets[BattleRandom::Range(Random, 0, Targets.Num() - 1)];
    const bool Crit = RollSkill(T.Side, R.Levels[T.Level - 1].Crit);
    auto& Shot = TowerCues.Add_GetRef({Tick * BattleTime::Ms, 210, 0, Cell, At, INDEX_NONE, T.Side});
    const int32 Delay = Shot.FlightMs();
    // Use the same circular test for shells, independently of the target acquisition range.
    for (int32 I = 0; I < Army.Num(); ++I)
        if (Army[I].Side != T.Side && Army[I].HP > 0 && InFleetCircle(*this,Army[I],At,R.ShellRadius))
            Strike(I, S.Attack * (Crit ? 2 : 1), 1, nullptr, Crit, Cell, false, nullptr,
                   EMageHit::None, EDamageKind::Physical, Delay, 0);
    T.Cooldown = FMath::Max(FFixed(0), T.Cooldown + 1);
}
} // namespace ZGame
