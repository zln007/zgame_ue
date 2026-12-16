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
    return TeleportCD > 0 && (!Advanced || MeteorCD > 0) && Aura >= 0 && MarkTicks > 0 && MaxMarks > 0 &&
           PerMark > 0 && PerMark * MaxMarks <= 1 && Fall > 0 && Spacing > 0;
}

float FBattle::ArcaneAura(const FSoldier& Unit) const
{
    if (Unit.HP <= 0 || !Tiles.IsValidIndex(Unit.Cell))
        return 0;
    float Bonus = 0;
    auto Visit = [&](int32 Cell)
    {
        for (int32 I : Tiles[Cell].Occupants)
        {
            const auto& T = Army[I];
            if (T.HP <= 0 || T.Side != Unit.Side)
                continue;
            const auto& C = Cards[T.Card];
            const auto& Magic = C.Spec(T.Form).Mage;
            if (Magic.AuraSlot && C.BattleStars(T.RosterSide(), T.Form) >= Magic.AuraSlot)
                Bonus = FMath::Max(Bonus, Magic.Aura);
        }
    };
    Visit(Unit.Cell);
    for (int32 Cell : Tiles[Unit.Cell].Adjacent)
        Visit(Cell);
    return Bonus;
}

int32 FBattle::MageCooldown(const FSoldier& U, int32 Ticks) const
{
    const auto& S = Cards[U.Card].Spec(U.Form).Mage;
    return FMath::CeilToInt(Ticks * (1.f - U.Mage.Marks(Tick) * S.PerMark) - .0001f);
}

void FBattle::AddMageMark(FSoldier& U)
{
    const auto& Card = Cards[U.Card];
    const auto& S = Card.Spec(U.Form).Mage;
    if (!S.MarkSlot || Card.BattleStars(U.RosterSide(), U.Form) < S.MarkSlot)
        return;
    U.Mage.Stacks = FMath::Min(S.MaxMarks, U.Mage.Marks(Tick) + 1);
    U.Mage.Until = Tick + S.MarkTicks;
}

int32 FBattle::TeleportLanding(const FSoldier& Mage, const FSoldier& Ally) const
{
    if (Ally.HP <= 0 || Mage.Serial == Ally.Serial || Mage.Side != Ally.Side || Ally.Bomber.BlastAt != INDEX_NONE)
        return INDEX_NONE;
    auto Fits = [&](int32 Cell)
    {
        const auto& T = Tiles[Cell];
        return Cell != Ally.Cell && T.Site == ESite::Empty && (Cell == Ally.Next || T.Count[Ally.Side] < 5) &&
               (T.Terrain != 102 || Cards[Ally.Card].Spec(Ally.Form).Flying);
    };
    if (Fits(Mage.Cell))
        return Mage.Cell;
    for (int32 Adj : Tiles[Mage.Cell].Adjacent)
        if (Fits(Adj))
            return Adj;
    return INDEX_NONE;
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
    if (!C.AllowsCast(Slot, Card.BattleStars(U.RosterSide(), U.Form), Order))
        return false;
    if (Slot == C.Blizzard.Slot)
        return TryBlizzard(U, Directed ? Order.Target.Cell : INDEX_NONE);
    if (Slot == FFireballRules::Slot)
        return TryFireball(U, Order.Target.Cell);
    if (Slot != C.Mage.TeleportSlot && Slot != FMageRules::Meteor)
        return false;

    const bool Pull = Slot == C.Mage.TeleportSlot;
    if (Tick < (Pull ? Cast.TeleportReady : Cast.MeteorReady))
        return false;
    const FSoldier* Best = nullptr;
    int32 Score = MIN_int32;
    for (const auto& T : Army)
    {
        if (T.HP <= 0 || (T.Side == U.Side) != Pull || (!Pull && T.Invincible(Tick)) ||
            (Order.Target.Kind == EAITarget::Unit && T.Serial != Order.Target.Id) ||
            (Order.Target.Kind == EAITarget::Cell && T.Cell != Order.Target.Cell))
            continue;
        const int32 D = Distance(U.Cell, T.Cell);
        if (Pull ? TeleportLanding(U, T) == INDEX_NONE : D > C.Mage.Range)
            continue;
        const int32 Candidate = Pull ? D : -D;
        if (!Best || Candidate > Score || (Candidate == Score && T.Serial < Best->Serial))
        {
            Best = &T;
            Score = Candidate;
        }
    }
    if (!Best)
        return false;
    U.Recovery = C.Fireball.CastTicks;
    Cast.Start = Tick;
    Cast.Slot = Slot;
    Cast.Cell = U.AimCell = Best->Cell;
    Cast.Target = Best->Serial;
    if (Pull)
        Cast.TeleportReady = Tick + MageCooldown(U, C.Mage.TeleportCD);
    else
        Cast.MeteorReady = Tick + MageCooldown(U, C.Mage.MeteorCD);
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
    Tiles[T.Cell].Occupants.RemoveSingleSwap(I);
    --Tiles[T.Cell].Count[T.Side];
    if (T.Next >= 0)
        --Tiles[T.Next].Count[T.Side];
    T.Cell = Dest;
    T.Next = INDEX_NONE;
    T.HoldEdge = false;
    T.Progress = 0;
    T.TeleportedAt = Tick;
    T.InterruptCharge();
    T.Slot = Tiles[Dest].Count[T.Side]++;
    Tiles[Dest].Occupants.Add(I);
    SyncTerrain(T);
    Capture(Dest, T.Side);
    return true;
}

void FBattle::ResolveMageCasts()
{
    Teleports.RemoveAll([this](const FTeleport& A) { return Tick >= A.Tick + BattleTime::FromTenths(5); });
    Meteors.RemoveAll([this](const FMeteorShot& M) { return (Tick - M.Contact) * BattleTime::Ms >= M.BurstMs; });
    for (auto& U : Army)
    {
        if (!U.Mage.Slot || U.HP <= 0 || U.Frost.Frozen(Tick))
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
        const int32 Radius = Volley.Launched < Rules.Guaranteed ? 0 : 1;
        TArray<int32, TInlineAllocator<35>> Targets;
        for (const auto& T : Army)
            if (T.Side != Owner.Side && T.HP > 0 && !T.Invincible(Tick) && Distance(T.Cell, Volley.Center) <= Radius)
                Targets.Add(T.Cell);
        const int32 Cell = Targets.IsEmpty() ? Volley.Center : Targets[MeteorRandom.RandHelper(Targets.Num())];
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
        const auto& Rules = Cards[M.Owner.Card].Spec(M.Owner.Form).Mage;
        for (int32 I : Tiles[M.Cell].Occupants)
            if (Army[I].HP > 0 && Army[I].Side != M.Owner.Side)
                Strike(I, Rules.Damage, 0, nullptr, false, M.Owner.Cell, false, &M.Owner, EMageHit::Meteor, EDamageKind::Magic);
    }
}
}
