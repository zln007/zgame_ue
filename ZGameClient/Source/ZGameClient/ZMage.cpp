#include "ZBattle.h"

namespace ZGame
{
bool FMageRules::Load(const FRow& Stats, bool Advanced)
{
    const FRow* Data = nullptr;
    if (!Stats->TryGetObjectField(TEXT("mage"), Data))
        return false;
    const auto& Config = *Data;
    const auto& Mark = Config->GetObjectField(TEXT("marks"));
    AuraSlot = Config->GetIntegerField(TEXT("auraSlot"));
    MarkSlot = Config->GetIntegerField(TEXT("markSlot"));
    Aura = Config->GetNumberField(TEXT("aura"));
    MaxMarks = Mark->GetIntegerField(TEXT("max"));
    PerMark = Mark->GetNumberField(TEXT("perStack"));
    MarkTicks = BattleTime::FromSeconds(Mark->GetNumberField(TEXT("seconds")));
    Fall = BattleTime::FromTenths(Config->GetIntegerField(TEXT("meteorFallTicks")));
    Spacing = BattleTime::FromTenths(Config->GetIntegerField(TEXT("meteorStepTicks")));
    for (const auto& Entry : Config->GetArrayField(TEXT("slots")))
    {
        const auto& Skill = Entry->AsObject();
        const int32 Id = Skill->GetIntegerField(TEXT("id"));
        if (Id != 1056 && Id != 3053)
            continue;
        const auto& Spell = Skill->GetObjectField(TEXT("mage"));
        const int32 Slot = Skill->GetIntegerField(TEXT("slot"));
        const int32 Delay = BattleTime::FromSeconds(Skill->GetNumberField(TEXT("cooldown")));
        if (!Skill->TryGetBoolField(TEXT("active"), Id == 3053 ? TeleportActive : MeteorActive) || Delay <= 0)
            return false;
        if (Id == 3053)
        {
            if (Slot < 1 || Slot > 4 || Spell->GetStringField(TEXT("effect")) != TEXT("teleport"))
                return false;
            TeleportSlot = Slot;
            TeleportCD = Delay;
            continue;
        }
        if (!Advanced || Slot != Meteor || Spell->GetStringField(TEXT("effect")) != TEXT("meteor"))
            return false;
        MeteorCD = Delay;
        Count = Spell->GetIntegerField(TEXT("count"));
        Guaranteed = Spell->GetIntegerField(TEXT("minCenterHits"));
        Damage = Spell->GetNumberField(TEXT("damage"));
        Range = Skill->GetNumberField(TEXT("range"));
        if (Count < 1 || Count > 24 || Guaranteed < 0 || Guaranteed > Count || Damage <= 0 || Range <= 0)
            return false;
    }
    return TeleportCD > 0 && (!Advanced || MeteorCD > 0) && Aura >= 0 && Aura <= 1 && MarkTicks > 0 && MaxMarks > 0 &&
           PerMark > 0 && PerMark * MaxMarks <= 1 && Fall > 0 && Spacing > 0;
}

FBattle::FAuras FBattle::Auras(const FSoldier& Unit) const
{
    return Unit.HP > 0 ? AurasAt(Unit) : FAuras{};
}

FBattle::FAuras FBattle::AurasAt(const FSoldier& Unit) const
{
    const int32 Origin = Unit.Cell, Side = Unit.Side;
    if (!Tiles.IsValidIndex(Origin))
        return {};
    FAuras Bonus = TowerAuras(Unit);
    const int32 ArcaneRadius = int32(SkillRadius(TEXT("1055")));
    const int32 DarkRadius = int32(SkillRadius(TEXT("1071")));
    const int32 BloodRadius = int32(SkillRadius(TEXT("1067")));
    auto Visit = [&](int32 Cell)
    {
        const int32 D = Distance(Origin, Cell);
        for (int32 I : InTarget(Cell))
        {
            const auto& T = Army[I];
            if (T.HP <= 0 || T.Side != Side)
                continue;
            const auto& C = Cards[T.Card];
            const auto& Spec = C.Spec(T.Form);
            const int32 Stars = T.Stars(C);
            if (D <= ArcaneRadius && Spec.Mage.AuraSlot && Stars >= Spec.Mage.AuraSlot)
                Bonus.Arcane = FMath::Max(Bonus.Arcane, Spec.Mage.Aura);
            if (D <= DarkRadius && Spec.Knight.Enabled() && Stars >= Spec.Knight.Aura)
                Bonus.Dark = FMath::Max(Bonus.Dark, Spec.Knight.DarkAura);
            if (D <= BloodRadius && !Unit.OnTower() && Spec.Vampire.GivesAura(Stars))
                Bonus.Blood = FMath::Max(Bonus.Blood, Spec.Vampire.Aura);
        }
    };
    VisitSkillCells(Origin, FMath::Max3(ArcaneRadius, DarkRadius, BloodRadius), Visit);
    return Bonus;
}

int32 FBattle::SkillCooldown(const FSoldier& U, int32 Ticks, int32 Slot) const
{
    const auto& Spec = Cards[U.Card].Spec(U.Form);
    const auto& S = Spec.Mage;
    // Snapshot all reductions before gaining the new mark. Round only the final duration.
    FFixed Scale = (1 - ArcaneAura(U)) * (1 - U.Mage.Marks(Tick) * S.PerMark);
    if (Slot == FOniRules::Split && Spec.Oni.Enabled() && ReplayRules != EReplayRules::Hand102)
        Scale *= 1 - Passive(U.Side, Equipment::EEffect::YomiMask) / 100;
    const auto& GT = Spec.GhostTamer;
    if (GT.Enabled() && U.Stars(Cards[U.Card]) >= GT.LifeSlot && U.GhostTamer.JobCounts[4] > 0)
    {
        const FFixed Reduce = FMath::Min(FFixed::Percent(80),
            (GT.CDReducePercent / 100) * U.GhostTamer.JobCounts[4] * U.GhostTamer.EnhanceMul(U.Stars(Cards[U.Card]), GT));
        Scale *= 1 - Reduce;
    }
    return FMath::Max(0, (Ticks * Scale).Ceil());
}

void FBattle::AddMageMark(FSoldier& U)
{
    const auto& Card = Cards[U.Card];
    const auto& S = Card.Spec(U.Form).Mage;
    if (!S.MarkSlot || U.Stars(Card) < S.MarkSlot)
        return;
    U.Mage.Stacks = FMath::Min(S.MaxMarks, U.Mage.Marks(Tick) + 1);
    U.Mage.Until = Tick + S.MarkTicks;
}

int32 FBattle::TeleportLanding(const FSoldier& Mage, const FSoldier& Ally) const
{
    if (Ally.OnTower() || Ally.HP <= 0 || Mage.Serial == Ally.Serial || Mage.Side != Ally.Side || Ally.Bomber.BlastAt != INDEX_NONE)
        return INDEX_NONE;
    auto Fits = [&](int32 Cell)
    {
        const auto& T = Tiles[Cell];
        return Cell != Ally.Cell && T.Site == ESite::Empty && (RTS() || Cell == Ally.Next || T.Count[Ally.Side] < 5) &&
               (T.Terrain != 102 || Cards[Ally.Card].Spec(Ally.Form).Flying);
    };
    int32 Landing = INDEX_NONE;
    VisitSkillCells(Mage.Cell, int32(SkillRadius(TEXT("3053"))), [&](int32 Cell)
    {
        if (Landing == INDEX_NONE && Fits(Cell)) Landing = Cell;
    });
    return Landing;
}

void FBattle::MageTargets(const FSoldier& U, FAIAbility& Spell) const
{
    const bool Pull = Spell.Slot == Cards[U.Card].Spec(U.Form).Mage.TeleportSlot;
    const bool PhysicalStorm = Spell.Slot == Cards[U.Card].Spec(U.Form).Blizzard.Slot &&
                               TypedSkillDamage() && AttackKind(U) == EDamageKind::Physical;
    for (int32 I = 0; I < Army.Num(); ++I)
    {
        const auto& T = Army[I];
        if (Pull ? TeleportLanding(U, T) >= 0 :
            T.Side != U.Side && T.HP > 0 && !T.Invincible(Tick) &&
            !(PhysicalStorm && Cards[T.Card].Spec(T.Form).Ghost.ImmunePhysical) &&
            (RTS() ? Reach(U,T) : FFixed(Distance(U.Cell, T.Cell))) <= Spell.Range)
            Spell.Eligible.Add(I);
    }
    if (!Pull)
        SkillBuildings(U, Spell);
}

bool FBattle::PreferMeteorTargets(const FSoldier& U, FAIAbility& Spell) const
{
    if (!MeteorPriority() || Spell.Slot != FMageRules::Meteor || !Cards[U.Card].Spec(U.Form).Mage.Count)
        return false;
    const auto Tower = [this](int32 Cell) { return Tiles[Cell].Site == ESite::Tower; };
    if (Spell.Eligible.IsEmpty() && !Spell.Buildings.ContainsByPredicate(Tower))
        return false;
    return Spell.Buildings.RemoveAll([&](int32 Cell) { return !Tower(Cell); }) > 0;
}

bool FBattle::TryMageCast(FSoldier& U, const FAIOrder& Order)
{
    const auto& Card = Cards[U.Card];
    const auto& C = Card.Spec(U.Form);
    auto& Cast = U.Mage;
    if (U.BlizzardCell != INDEX_NONE)
    {
        U.AimCell = U.BlizzardCell;
        return true;
    }
    if (U.Fireball.Cell != INDEX_NONE || Cast.Slot)
    {
        if (Tick < (Cast.Slot ? Cast.Start : U.Fireball.Start) + C.Fireball.CastTicks)
        {
            U.AimCell = Cast.Slot ? Cast.Cell : U.Fireball.Cell;
            return true;
        }
        U.Fireball.Cell = Cast.Cell = Cast.Target = INDEX_NONE;
        Cast.Slot = U.SkillSlot = 0;
        U.Recovery = 0;
    }
    if (U.Sealed(Tick) || (U.Next >= 0 && !U.HoldEdge) || MovementLocked(U))
        return false;

    const bool Directed = Order.Kind == EAIIntent::Cast;
    // Only blizzard has a native automatic trigger. Never inherit an attack/move target.
    const int32 Slot = Directed ? Order.Slot : C.Blizzard.Slot;
    if (Order.Focused || !C.AllowsCast(Slot, U.Stars(Card), Order))
        return false;
    const bool Pull = Slot == C.Mage.TeleportSlot;
    const bool Storm = Slot == C.Blizzard.Slot;
    const bool Fire = Slot == FFireballRules::Slot;
    if (!Storm && !Fire && !Pull && Slot != FMageRules::Meteor)
        return false;
    const int32 ReadyAt = Storm ? U.BlizzardReady : Fire ? U.Fireball.ReadyAt : Pull ? Cast.TeleportReady : Cast.MeteorReady;
    if (Tick < ReadyAt)
        return false;
    const FFixed Range = Storm ? C.Blizzard.Range : Fire ? C.Fireball.Range : C.Mage.Range;
    FAIAbility Options{Slot, ReadyAt, 0, Range, !Pull};
    MageTargets(U, Options);
    const auto Want = Directed ? Order.Target : FAITarget{};
    if (Want.Kind == EAITarget::None)
        PreferMeteorTargets(U, Options);
    int32 Cell = INDEX_NONE, Serial = INDEX_NONE, Score = MIN_int32;
    for (int32 I : Options.Eligible)
    {
        const auto& T = Army[I];
        if (Want.Kind == EAITarget::Building || (Want.Kind == EAITarget::Unit && T.Serial != Want.Id) ||
            (Want.Kind == EAITarget::Cell && T.Cell != Want.Cell))
            continue;
        const int32 D = Distance(U.Cell, T.Cell);
        const int32 Candidate = Pull ? D : -D;
        if (Candidate > Score || (Candidate == Score && T.Serial < Serial))
        {
            Cell = T.Cell;
            Serial = T.Serial;
            Score = Candidate;
        }
    }
    // Keep the unit tie-break. Equidistant buildings follow deterministic tile order.
    for (int32 Site : Options.Buildings)
    {
        if (Want.Kind == EAITarget::Unit || (Want.Kind != EAITarget::None && Site != Want.Cell))
            continue;
        const int32 Candidate = -Distance(U.Cell, Site);
        if (Candidate > Score)
        {
            Cell = Site;
            Serial = INDEX_NONE;
            Score = Candidate;
        }
    }
    if (Cell == INDEX_NONE)
        return false;
    if (Storm)
        return TryBlizzard(U, Cell);
    if (Fire)
        return TryFireball(U, Cell);
    if (BlockedByContract(U, Slot, Pull ? C.Mage.TeleportCD : C.Mage.MeteorCD,
                          Pull ? Cast.TeleportReady : Cast.MeteorReady)) return false;
    U.Recovery = C.Fireball.CastTicks;
    Cast.Start = Tick;
    Cast.Slot = Slot;
    Cast.Cell = U.AimCell = Cell;
    Cast.Target = Serial;
    if (Pull)
        Cast.TeleportReady = StartCooldown(U, Slot, C.Mage.TeleportCD);
    else
        Cast.MeteorReady = StartCooldown(U, Slot, C.Mage.MeteorCD);
    U.PlaySkill(Slot, Tick);
    return true;
}

bool FBattle::ReleaseTeleport(const FSoldier& Mage)
{
    const int32 I = Army.IndexOfByPredicate([&](const FSoldier& T) { return T.Serial == Mage.Mage.Target; });
    if (I == INDEX_NONE)
        return false;
    auto& T = Army[I];
    const int32 Dest = TeleportLanding(Mage, T);
    if (Dest == INDEX_NONE)
        return false;

    Teleports.Add({T.Serial, T.Cell, T.Next, Dest, Tick, T.Progress});
    Relocate(T, Dest);
    return true;
}

void FBattle::Relocate(FSoldier& T, int32 Dest)
{
    const int32 I = int32(&T - Army.GetData());
    Tiles[T.Cell].Occupants.RemoveSingleSwap(I);
    --Tiles[T.Cell].Count[T.Side];
    if (T.Next >= 0)
        --Tiles[T.Next].Count[T.Side];
    T.Cell = Dest;
    T.Next = INDEX_NONE;
    T.HoldEdge = false;
    T.Progress = 0;
    T.TeleportedAt = Tick;
    T.LeavingCamp = false;
    T.InterruptCharge();
    T.Slot = Tiles[Dest].Count[T.Side]++;
    Tiles[Dest].Occupants.Add(I);
    SyncTerrain(T);
    if (RTS()) ResetFoot(T); else Capture(Dest, T.Side);
}

void FBattle::ResolveMageCasts()
{
    Teleports.RemoveAll([this](const FTeleport& A)
    {
        return (Tick - A.Tick) * BattleTime::Ms >= (A.Gate >= 0 ? FTeleport::GateMs : 500);
    });
    Meteors.RemoveAll([this](const FMeteorShot& M) { return (Tick - M.Contact) * BattleTime::Ms >= M.BurstMs; });
    for (auto& U : Army)
    {
        if (!U.Mage.Slot || U.HP <= 0 || U.Frost.Disabled(Tick))
            continue;
        const auto& C = Cards[U.Card].Spec(U.Form);
        if (Tick != U.Mage.Start + C.Fireball.ReleaseTicks)
            continue;
        if (U.Mage.Slot == C.Mage.TeleportSlot)
        {
            if (!ReleaseTeleport(U))
                continue;
        }
        else
            Volleys.Add({{U.Serial, U.Side, U.Card, U.Cell, U.Form}, U.Mage.Cell, Tick});
        AddMageMark(U);
    }
    for (auto& Volley : Volleys)
    {
        if (Volley.Next > Tick)
            continue;
        const auto& Owner = Volley.Owner;
        const auto& Rules = Cards[Owner.Card].Spec(Owner.Form).Mage;
        const FFixed Radius = Volley.Launched < Rules.Guaranteed ? FFixed(0) : SkillRadius(TEXT("1056"));
        TArray<int32, TInlineAllocator<35>> Targets;
        TArray<int32, TInlineAllocator<8>> OtherBuildings;
        for (const auto& T : Army)
            if (T.Side != Owner.Side && T.HP > 0 && !T.Invincible(Tick) &&
                (RevisedSkillAreas() ? CellInCircle(T.Cell, Volley.Center, Radius) : InArea(T,Volley.Center,Radius)))
            {
                if (MeteorPriority()) Targets.AddUnique(T.Cell);
                else Targets.Add(T.Cell);
            }
        if (Cards[Owner.Card].Spec(Owner.Form).CanDamageBuildings(FMageRules::Meteor))
        {
            auto AddSite = [&](int32 N)
            {
                if (!Tiles[N].IsEnemySkillBuilding(Owner.Side)) return;
                if (!MeteorPriority()) Targets.Add(N);
                else if (Tiles[N].Site == ESite::Tower) Targets.AddUnique(N);
                else OtherBuildings.Add(N);
            };
            if (RevisedSkillAreas()) VisitCircleCells(Volley.Center, Radius, AddSite);
            else VisitSkillCells(Volley.Center, Radius.Ceil(), AddSite);
        }
        if (Targets.IsEmpty()) Targets.Append(OtherBuildings);
        const int32 Cell = Targets.IsEmpty() ? Volley.Center : Targets[BattleRandom::Index(MeteorRandom, Targets.Num())];
        Meteors.Add({Owner, Cell, Tick, Tick + Rules.Fall});
        Volley.Next += Rules.Spacing;
        ++Volley.Launched;
    }
    Volleys.RemoveAll([this](const FMeteorVolley& V)
    {
        return V.Launched >= Cards[V.Owner.Card].Spec(V.Owner.Form).Mage.Count;
    });
    // Every projectile has its own fixed cell. Sample all current occupants,
    // even after its caster dies or the original target leaves the area.
    for (const auto& M : Meteors)
    {
        if (Tick != M.Contact)
            continue;
        if (M.BombDamage)
        {
            auto& Tile = Tiles[M.Cell];
            if (Tile.Site == ESite::Castle) continue;
            if (Tile.Site != ESite::Empty && Tile.HP > 0)
            {
                FImpact Hit{Tick, M.Cell, M.Cell, DamageBuilding(Tile, M.BombDamage, EDamageKind::Untyped), false};
                Hit.MageHit = EMageHit::Meteor;
                Impact(Hit, nullptr);
            }
            // This is a fixed hit on all current occupants. Wards, invincibility and death effects still apply.
            for (int32 I : InTarget(M.Cell))
                Strike(I, M.BombDamage, 0, nullptr, false, M.Cell, false, nullptr, EMageHit::Meteor, EDamageKind::Untyped);
            continue;
        }
        const auto& Rules = Cards[M.Owner.Card].Spec(M.Owner.Form).Mage;
        // 1056 deals chaos damage, independent of the mage's basic attack.
        // Hand bombardment and the equipment frost strike retain their own hit rules.
        const FFixed Radius = !M.FrostPower && RevisedSkillAreas() ? SkillRadius(TEXT("1056_hit")) : FFixed(0);
        if (!M.FrostPower)
            VisitCircleCells(M.Cell, Radius, [&](int32 Site)
            {
                StrikeSkillBuilding(M.Owner, FMageRules::Meteor, Site, Rules.Damage, EDamageKind::NonPhysical, EMageHit::Meteor);
            });
        for (int32 I : InTarget(M.Cell, Radius))
            if (Army[I].HP > 0 && Army[I].Side != M.Owner.Side)
                Strike(I, M.FrostPower > 0 ? M.FrostPower : Rules.Damage, 0, nullptr, false, M.Owner.Cell, false,
                       &M.Owner, EMageHit::Meteor, EDamageKind::NonPhysical);
    }
    // Resolve this tick's impacts before aiming the next hand shot. In-flight shots keep their cell.
    for (auto& M : Meteors)
        if (M.BombDamage && M.Cell == INDEX_NONE && M.Launch == Tick)
            M.Cell = PickBombardCell(M.Owner.Side);
}
}
