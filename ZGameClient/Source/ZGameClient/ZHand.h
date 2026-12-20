#pragma once
#include "ZBattleTime.h"
#include "ZEquipment.h"

// Switch the playable ruleset here. Legacy scenarios and saved replays select their own rules.
#ifndef ZGAME_CARD_BATTLE
#define ZGAME_CARD_BATTLE 1
#endif

namespace ZGame
{
namespace HandRules
{
inline constexpr bool Enabled = ZGAME_CARD_BATTLE != 0;
inline constexpr int32 MaxCards = 12, MaxSpecialPool = 8, Breakthrough = 5, Scale = 10000;
inline constexpr int32 ChestChoices = 3;
inline constexpr int32 MaxTowerSlots = 3;
// Even a full-hand upgrade on every draw stays below this range at 20 Hz.
inline constexpr int32 TowerBase = 1 << 16;
inline constexpr int32 TowerToken(int32 Kind) { return TowerBase + Kind; }
inline constexpr int32 TowerKind(int32 Token)
{
    return Token > TowerBase && Token <= TowerBase + 255 ? Token - TowerBase : 0;
}
inline constexpr bool Drawn(int32 Token) { return Token > 0 && Token < TowerBase; }
}

struct FTowerLoadout
{
    // Stable tower.xlsx kinds. A free slot is zero.
    int32 Kinds[HandRules::MaxTowerSlots] = {1, 2, 3};
    int32 Find(int32 Kind) const
    {
        for (int32 I = 0; I < HandRules::MaxTowerSlots; ++I)
            if (Kinds[I] == Kind) return I;
        return INDEX_NONE;
    }
    int32 Count() const
    {
        int32 N = 0;
        for (int32 Kind : Kinds) N += Kind != 0;
        return N;
    }
};

struct FTowerRoute
{
    int32 Kind = 0;
    int32 Base = INDEX_NONE, Second = INDEX_NONE, Third = INDEX_NONE;
    TArray<int32> Branches; // Ordered by the branch digit of the level-four id.
};

struct FBuildQuota
{
    int32 Opening = 0, Interval = 0, Limit = 0;
    int32 SecondsUntilNext(int32 Tick) const
    {
        return FMath::DivideAndRoundUp(Interval - FMath::Max(0, Tick) % Interval, BattleTime::Hz);
    }
};

struct FTowerStatus
{
    int32 TotalCount = 0, TotalLimit = 0, KindCount = 0, KindLimit = 0;
    int32 Available = 0, UpgradeCell = INDEX_NONE;
    bool TotalFull() const { return TotalCount >= TotalLimit; }
    bool KindFull() const { return KindLimit > 0 && KindCount >= KindLimit; }
    bool CanBuild() const { return Available > 0; }
};

enum class ESpecialEffect : uint8
{
    Star, Summon, Convert, Copy, Bombard, Freeze, Camp, Chest, ArrowTower,
    Swap, Alchemy, Pawn, AllIn, Learn, MoveSite, Market, EmptyHand, Dice, Shuffle, Sacrifice, Wild,
    Loan, GoldRush, FreePlay, Recall, Gust, Decoy, LastStand, Wheel, Return, Double, Mobilize, Totem,
    BlackHole, WhiteHole, SummonNeutral, RefreshBuildings, Fortune
};

struct FHandZone
{
    ESpecialEffect Effect;
    int32 Side, Cell, Start, End, Power;
};

struct FSpecialCard
{
    int32 Id = 0, TargetMask = 0, ResultRank = 0;
    int32 Weight = 0, Shots = 0, Damage = 0, FreezeTicks = 0;
    FString Name, Icon, Label, Detail, Note;
    int32 Params[3] = {};
    int32 NeutralIndex = INDEX_NONE; // Resolved from the career id in parameter 1 at load time.
    ESpecialEffect Effect = ESpecialEffect::Star;
    bool All = false;
    bool AnyTroop = false; // Unrestricted camp kit, including troops represented by a summon card.
    bool IsChoice() const { return Effect == ESpecialEffect::Chest || Effect == ESpecialEffect::Market; }
    bool TargetsUnit() const { return Effect == ESpecialEffect::Learn || Effect == ESpecialEffect::Recall; }
    bool TeleportsHome() const { return Effect == ESpecialEffect::BlackHole || Effect == ESpecialEffect::WhiteHole; }
    bool TargetsArea() const { return TeleportsHome() || Effect == ESpecialEffect::Gust || Effect == ESpecialEffect::Totem; }
    bool FriendlyArea() const { return Effect == ESpecialEffect::Totem || Effect == ESpecialEffect::WhiteHole; }
    bool TargetsCell() const
    {
        return TargetsArea() || Effect == ESpecialEffect::MoveSite || Effect == ESpecialEffect::Decoy ||
               Effect == ESpecialEffect::SummonNeutral;
    }
    bool UsesPair() const { return Effect == ESpecialEffect::Swap || Effect == ESpecialEffect::MoveSite; }
    bool BuildingKit() const { return Effect == ESpecialEffect::Camp || Effect == ESpecialEffect::ArrowTower; }
    bool Tactic() const { return Effect >= ESpecialEffect::Swap; }
    bool SelectsTroop() const { return TargetMask != 0 && !All; }
    bool CanTargetAdvanced() const
    {
        return Effect == ESpecialEffect::Pawn || Effect == ESpecialEffect::Sacrifice ||
               Effect == ESpecialEffect::Copy || Effect == ESpecialEffect::Convert || BuildingKit();
    }
    bool OnField() const { return Effect == ESpecialEffect::Bombard || Effect == ESpecialEffect::Freeze; }
};

struct FHandConfig
{
    Equipment::FRule EquipmentRules[Equipment::CardCount];
    int32 FrostGuardTicks = 0, DawnDraw = 0;
    int32 Capacity = 0, Opening = 0, Interval = 0, DrawBonus = 0, CastleBonus = 0;
    int32 FirstSpeedup = 0, SecondSpeedup = 0, SpeedupStep = 0;
    int32 SpecialCount = 0, SpecialChance = 0, MirrorChance = 0;
    FBuildQuota TowerQuota, MineQuota;
    TMap<int32, int32> TowerKindLimits; // tower.xlsx kind -> live towers per side
    int32 GuardHP = 0, GuardDefense = 0; // tower.xlsx / 特殊箭塔
    // Hand-mode prices count live mines only. The legacy building mode uses Landscape.json.
    int32 MineCosts[3] = {}, MineUpgradeCost = 0;
    int32 RecruitCost = 0, RecruitUnlock = 0, RecruitCooldown = 0;
    int32 MineCost(int32 Built) const
    {
        return MineCosts[FMath::Min(Built, int32(UE_ARRAY_COUNT(MineCosts)) - 1)];
    }
    TArray<FSpecialCard> Specials;
    int32 InitialGold = 0, MergeThreshold = 0, OverflowGoldPerStar = 0;
    int32 Rarity[4] = {}, Cost[4] = {};
    TSet<int32> CapturedTowerKinds;
    // Rows are permanent progression (1–4 and breakthrough). Columns include zero stars.
    int32 StarOdds[5][6] = {};
    uint32 Hash = 0;
    bool Load();
    // Global battle ticks advance even when a full hand pauses its own draw timer.
    int32 DrawReduction(int32 Tick) const
    {
        if (Tick < FirstSpeedup) return 0;
        return Tick < SecondSpeedup ? SpeedupStep : 2 * SpeedupStep;
    }
    int32 DrawLevel(int32 Tier, int32 Roll) const
    {
        for (int32 I = 0; I <= HandRules::Breakthrough; ++I)
            if ((Roll -= StarOdds[Tier - 1][I]) <= 0) return I;
        return HandRules::Breakthrough;
    }
    static int32 MergeSum(int32 A, int32 B)
    {
        return A == 0 || B == 0 ? A + B + 1 : A + B;
    }
    int32 MergeLevel(int32 Sum) const { return Sum >= MergeThreshold ? HandRules::Breakthrough : Sum; }
    int32 MergeRefund(int32 Sum) const { return FMath::Max(0, Sum - MergeThreshold) * OverflowGoldPerStar; }
};

struct FHandCard
{
    // Mines share a dedicated position, with a distinct token for each use.
    static constexpr int32 MineId = -2;
    // Orders reference a unique deal, never a slot that may have refilled during a drag.
    int32 Token = INDEX_NONE, Card = INDEX_NONE, Level = 0;
    // Presentation only. Wheel rewards are dealt immediately but their face and hit region appear later.
    int32 ArrivalTick = INDEX_NONE;
    bool Revealed(int32 Tick) const { return ArrivalTick <= 0 || ArrivalTick <= Tick; }
    bool FromMerge = false;
    // Combined buildings keep their kit rule, or the summon rule for a neutral camp.
    int32 Special = INDEX_NONE;
    int32 RefundGold = 0; // Presentation only. The balance is credited when this card is created.
    bool IsMine() const { return Card == MineId && Special == INDEX_NONE; }
    bool IsSpecial() const { return Special != INDEX_NONE && Card == INDEX_NONE; }
    bool IsBuilding() const { return Special != INDEX_NONE && Card >= 0; }
    bool IsTroop() const { return Special == INDEX_NONE && Card >= 0; }
    bool Advanced() const { return Level == HandRules::Breakthrough; }
    bool CanMerge(const FHandCard& Other) const
    {
        // One matching troop can level a combined building in either drag direction.
        return HandRules::Drawn(Token) && HandRules::Drawn(Other.Token) && Token != Other.Token &&
               Card == Other.Card && (IsTroop() || Other.IsTroop()) && !Advanced() && !Other.Advanced();
    }
};

// Presentation only. A zero hit mask means the played special was discarded.
struct FSpecialPlay
{
    int32 Tick = INDEX_NONE, Source = INDEX_NONE, Special = INDEX_NONE, Hits = 0;
};

// Presentation only. Keep the resolved prizes after another special replaces LastSpecial.
// A doubled play spins all its prizes together. Separate casts take turns on the same HUD.
enum class EWheelPrize : uint8 { Gold, Breakthrough, Specials, Mines, Count };

struct FWheelSpin
{
    // The last rebound ends at 1.59 s. Each bonus wheel starts one combat tick later.
    static constexpr int32 RevealDelay = BattleTime::FromTenths(16);
    static constexpr int32 Duration = BattleTime::FromTenths(27);
    int32 LaneStart(int32 Lane) const { return Start + Lane; }
    int32 RevealTick(int32 Lane) const { return LaneStart(Lane) + RevealDelay; }
    struct FResult
    {
        EWheelPrize Prize;
        int32 Value; // Net gold, troop index, or number of cards.
        TArray<FHandCard> Cards; // Snapshot includes overflow and survives later hand changes.
    };
    int32 Start, Source, Special;
    TArray<FResult, TInlineAllocator<3>> Results;
};

struct FBattleHand
{
    FHandCard Slots[HandRules::MaxCards];
    TArray<FHandCard> MineCards; // Separate from capacity. Each wheel prize retains its own reveal tick.
    FSpecialPlay LastSpecial;
    TArray<FWheelSpin> WheelSpins;
    int32 NextToken = 1, Elapsed = 0;
    // One balance per equipped kind. Slots stay fixed throughout a match.
    int32 TowerCredits[HandRules::MaxTowerSlots] = {};
    int32 RecruitReady = 0;
    int32 Debt = 0, HalfGold = 0, GoldRushEnd = 0, FortuneEnd = 0, FreeEnd = 0, FreeCount = 0, Doubles = 0;
    TArray<FHandCard> Gifts; // Only guaranteed rewards wait for an open slot. Refills never queue.
    int32 FreeSlot() const
    {
        for (int32 I = 0; I < HandRules::MaxCards; ++I)
            if (Slots[I].Token < 0) return I;
        return INDEX_NONE;
    }
    bool FreeTroop(int32 Tick) const { return FreeCount > 0 && Tick < FreeEnd; }
    FRandomStream Random;
    int32 MirroredAt = INDEX_NONE; // Presentation only.
    void AddMine(int32 ArrivalTick)
    {
        MineCards.Add(FHandCard{NextToken++, FHandCard::MineId, 0, ArrivalTick});
    }
    int32 Mines(int32 DisplayTick = MAX_int32) const
    {
        if (DisplayTick == MAX_int32) return MineCards.Num();
        int32 N = 0;
        for (const auto& C : MineCards) N += C.Revealed(DisplayTick);
        return N;
    }
    int32 Count(int32 DisplayTick = MAX_int32) const
    {
        int32 N = 0;
        for (const auto& C : Slots) N += C.Token > 0 && C.Revealed(DisplayTick);
        return N;
    }
    int32 Index(int32 Token) const
    {
        if (HandRules::Drawn(Token))
            for (int32 I = 0; I < HandRules::MaxCards; ++I)
                if (Slots[I].Token == Token) return I;
        return INDEX_NONE;
    }
    const FHandCard* Find(int32 Token) const
    {
        const int32 I = Index(Token);
        if (I != INDEX_NONE) return &Slots[I];
        return MineCards.FindByPredicate([Token](const FHandCard& C) { return C.Token == Token; });
    }
};
}
