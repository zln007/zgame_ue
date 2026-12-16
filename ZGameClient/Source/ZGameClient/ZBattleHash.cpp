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
    TArray<TSharedPtr<FJsonValue>> Units;
    for (const auto& Unit : Root->GetArrayField(TEXT("units")))
    {
        auto Row = MakeShared<FJsonObject>();
        Row->Values = Unit->AsObject()->Values;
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
    void Add(float N)
    {
        uint32 Bits;
        FMemory::Memcpy(&Bits, &N, sizeof(Bits));
        Add(Bits);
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
    H(ConfigHash, MapId, Tick, Winner, NextSerial, Random.GetCurrentSeed(), UnitRandom.GetCurrentSeed(),
      MeteorRandom.GetCurrentSeed(), Auto, RedAuto, Haste, RedHaste, BlueSlow, Slow);
    for (int32 I = 0; I < 3; ++I)
        H(Uses[I], Ready[I], RedUses[I], RedReady[I]);
    for (const auto& C : Cards)
        H(C.Id, C.Stars, C.Advanced);
    for (int32 Side : {0,1})
    {
        H(Castle[Side], Gold[Side], Kills[Side]);
        H.List(Deck[Side]);
        for (const auto& R : Reports[Side])
            H(R.Damage, R.Taken);
    }
    H(Tiles.Num());
    for (const auto& T : Tiles)
    {
        H(T.Side, T.Terrain, T.Marker, T.Site, T.Card, T.Tower, T.Level, T.Income, T.HP, T.MaxHP, T.Timer,
          T.Cooldown, T.BuiltTick, T.Ruin, T.Count[0], T.Count[1]);
        H.List(T.Occupants);
    }
    H(Army.Num());
    for (const auto& U : Army)
    {
        H(U.Serial, U.Side, U.Card, U.Form, U.Cell, U.Home, U.Next, U.Progress, U.HoldEdge, U.HP, U.Cooldown,
          U.Recovery, U.ChargeTicks, U.ShieldUntil, U.Ward.Amount, U.Ward.Maximum, U.Ward.Until,
          U.Burn.NextHit, U.Burn.Until, U.Poison.NextHit, U.Poison.Until, U.DiseaseUntil, U.DiseaseMul);
        H(U.StoneStart, U.StoneUntil, U.StoneReady);
        H(U.SwarmReady, U.CastingUntil, U.ReviveReady, U.Bats.Start, U.Bats.Next, U.Bats.Until, U.Bats.Damage);
        H.Source(U.Bats.Owner);
        H(U.SealReady, U.SealUntil, U.PossessedAt);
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
            H(B.NextHit, B.Until);
        }
        H(U.Monk.Slot, U.Monk.Start, U.Angel.Slot, U.Angel.Start, U.Angel.Cell, U.Angel.Target, U.Angel.SwordUntil);
        H.List(U.Monk.Targets);
        for (int32 T : U.Monk.ReadyAt) H(T);
        for (int32 T : U.Angel.ReadyAt) H(T);
        const auto& S = U.AI;
        H(S.Born, S.Decisions, S.LastRule, S.Current, S.SelectedCell, S.Last, S.Revived, S.Fired,
          S.Locked, S.Action, S.Until, S.Left, S.Order.Kind, S.Order.Slot, S.Order.Step, S.Order.Wait);
        H.Target(S.Selected);
        H.Target(S.Order.Target);
        H(S.NextDecision, S.Plan.Kind, S.Plan.Slot, S.Plan.Step, S.Plan.Wait);
        H.Target(S.Plan.Target);
        H.List(S.Cooldowns);
    }
    H(Fallen.Num());
    for (const auto& F : Fallen) H(F.Side, F.Card, F.Cell, F.Home, F.Form, F.ReservedBy, F.PossessedAt);
    H.List(PendingRevives);
    for (const auto& B : Blizzards)
    {
        if (B.Stopped != INDEX_NONE) continue;
        H(1, B.Source, B.Cell, B.Release, B.End, B.Hits.Num());
        TArray<int32> Keys;
        B.Hits.GetKeys(Keys);
        Keys.Sort();
        for (int32 Key : Keys) H(Key, B.Hits.FindChecked(Key));
    }
    for (const auto& V : Volleys) { H(2, V.Center, V.Next, V.Launched); H.Source(V.Owner); }
    for (const auto& F : Fireballs)
        if (F.Contact > Tick) { H(3, F.TargetCell, F.Launch, F.Contact); H.Source(F.Owner); }
    for (const auto& M : Meteors)
        if (M.Contact > Tick) { H(4, M.Cell, M.Launch, M.Contact); H.Source(M.Owner); }
    for (const auto& F : HolyFields) { H(5, F.Cell, F.Start, F.End); H.Source(F.Owner); }
    return H.Value;
}
}
