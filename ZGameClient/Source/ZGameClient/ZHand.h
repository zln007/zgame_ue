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
inline constexpr int32 MaxCards = 15, MaxSpecialPool = 8, Breakthrough = 5, Scale = 10000;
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

// Stable race IDs from property.xlsx, independent of troop selection. Faction towers require the matching castle.
enum class ECastleRace : int32 { Human = 1, Undead = 2 };

namespace CastleTraits
{
// The lobby and saved loadouts use the same ordered set of playable castles.
inline constexpr ECastleRace Races[] = {ECastleRace::Human, ECastleRace::Undead};
inline constexpr bool Valid(ECastleRace Race)
{
    for (const auto Option : Races)
        if (Option == Race) return true;
    return false;
}
inline constexpr int32 BuildPrice(ECastleRace Race, int32 Base, bool LegacyWorkshop = false)
{
    if (Race != ECastleRace::Human) return Base;
    // Round the final price up. Replays through hand rule 113 paid 90%.
    const int32 Percent = LegacyWorkshop ? 90 : 80;
    return int32((int64(Base) * Percent + 99) / 100);
}
inline constexpr int32 SkeletonId = 2001;
inline constexpr int32 CampInterval = 25 * BattleTime::Hz;
inline constexpr int32 RetryWindow = 3 * BattleTime::Hz;
}

struct FHandOdds
{
    int32 Rates[4] = {}; // Per-round percentages, or relative weights for pre-118 recordings.
    int32 LegacyTotal = 0;
    float Percent(int32 Index) const
    {
        if (LegacyTotal) return 100.f * Rates[Index] / LegacyTotal;
        float Chance = Rates[Index];
        for (int32 I = UE_ARRAY_COUNT(Rates) - 1; I > Index; --I)
            Chance *= (100 - Rates[I]) / 100.f;
        return Chance;
    }
};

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
    BlackHole, WhiteHole, SummonNeutral, RefreshBuildings, Fortune,
    // Keep the original link's ordinal in the state digest of archived matches.
    DeathNote, Underdog, BountyFlag, InvertStars, FormationSwap, LegacyLifeLink, Lockdown, SpellPact, LifeLink,
    ChangeTerrain, LegacyHeavyArmor
};

// Delayed effects retain cells or stable soldier serials. A note has no end tick until a troop is played.
struct FHandRuleEffect
{
    ESpecialEffect Effect;
    int32 Side, End, First = INDEX_NONE, Second = INDEX_NONE;
    int32 Value = 0; // Delay or windup ticks, reward, or maximum link distance.
    bool Claimed = false; // A capture unlocked the flag, even if the original owner subsequently reclaims it.
    bool PendingNote() const { return Effect == ESpecialEffect::DeathNote && First == INDEX_NONE; }
    bool IsLink() const { return Effect == ESpecialEffect::LifeLink || Effect == ESpecialEffect::LegacyLifeLink; }
    bool HasLink(int32 Serial) const
    {
        return IsLink() && (First == Serial || Second == Serial);
    }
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
    bool RuleCard() const { return Effect >= ESpecialEffect::DeathNote && Effect <= ESpecialEffect::ChangeTerrain; }
    bool RuleArea() const
    {
        return Effect == ESpecialEffect::Lockdown || Effect == ESpecialEffect::Underdog ||
               Effect == ESpecialEffect::ChangeTerrain;
    }
    bool TargetsUnit() const { return Effect == ESpecialEffect::LegacyLifeLink || Effect == ESpecialEffect::Learn || Effect == ESpecialEffect::Recall; }
    bool TeleportsHome() const { return Effect == ESpecialEffect::BlackHole || Effect == ESpecialEffect::WhiteHole; }
    bool TargetsArea() const { return TeleportsHome() || Effect == ESpecialEffect::Gust || Effect == ESpecialEffect::Totem; }
    bool FriendlyArea() const { return Effect == ESpecialEffect::Totem || Effect == ESpecialEffect::WhiteHole; }
    bool TargetsCell() const
    {
        return RuleArea() || Effect == ESpecialEffect::BountyFlag || Effect == ESpecialEffect::FormationSwap ||
               TargetsArea() || Effect == ESpecialEffect::MoveSite || Effect == ESpecialEffect::Decoy ||
               Effect == ESpecialEffect::SummonNeutral || Effect == ESpecialEffect::LifeLink;
    }
    bool UsesPair() const
    {
        return Effect == ESpecialEffect::Swap || Effect == ESpecialEffect::MoveSite ||
               Effect == ESpecialEffect::LegacyLifeLink || Effect == ESpecialEffect::FormationSwap;
    }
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
    int32 HeavyArmorByRank[Equipment::RankCount] = {};
    int32 FrostGuardTicks = 0, DawnDraw = 0;
    int32 TroopCapacity = 0, Opening = 0, Interval = 0, DrawBonus = 0, CastleBonus = 0;
    int32 FirstSpeedup = 0, SecondSpeedup = 0, SpeedupStep = 0;
    int32 SpecialCount = 0, SpecialCapacity = 0, SpecialInterval = 0, MirrorChance = 0;
    int32 TotalCapacity() const { return TroopCapacity + SpecialCapacity; }
    FBuildQuota TowerQuota, MineQuota;
    int32 TowerBuildTicks = 0;
    TMap<int32, int32> TowerKindLimits; // tower.xlsx kind -> live towers per side
    int32 GuardHP = 0, GuardDefense = 0; // tower.xlsx / 特殊箭塔
    // Hand-mode prices count live mines only. The legacy building mode uses Landscape.json.
    int32 MineCosts[3] = {}, MineUpgradeCost = 0;
    int32 RecruitCost = 0, RecruitUnlock = 0, RecruitCooldown = 0;
    int32 CampBuildTicks = 0;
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
    bool Load(const FString& Text, bool Archive = false);
    int32 EquipmentCount = Equipment::CardCount;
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
    int32 MergeSum(int32 A, int32 B, bool Legacy = false) const
    {
        return A == 0 || B == 0 || (!Legacy && FMath::Max(A, B) >= MergeThreshold - 1) ? A + B + 1 : A + B;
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
    bool NoMirror = false; // A returned rule card cannot recursively mint more mirror copies.
    int32 OathStars = 0; // Presentation only. Aggregate same-frame losses on the affected troop face.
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
    int32 NextToken = 1, Elapsed = 0, SpecialElapsed = 0;
    // One balance per equipped kind. Slots stay fixed throughout a match.
    int32 TowerCredits[HandRules::MaxTowerSlots] = {};
    int32 NextCastleCamp = CastleTraits::CampInterval;
    int32 RecruitReady = 0;
    int32 Debt = 0, HalfGold = 0, GoldRushEnd = 0, FortuneEnd = 0, FreeEnd = 0, FreeCount = 0, Doubles = 0;
    int32 LegacyArmyDefense = 0; // Only for replays with the old hand 112 special card.
    TArray<FHandCard> Gifts; // Only guaranteed rewards wait for an open slot. Refills never queue.
    // The first range holds troops and assembled buildings. Only unspent specials use the second.
    int32 FreeSlot(const FHandConfig& Rules, bool Special = false, int32 Preferred = INDEX_NONE) const
    {
        const int32 Begin = Special ? Rules.TroopCapacity : 0;
        const int32 End = Special ? Rules.TotalCapacity() : Rules.TroopCapacity;
        if (Preferred >= Begin && Preferred < End && Slots[Preferred].Token < 0) return Preferred;
        for (int32 I = Begin; I < End; ++I)
            if (Slots[I].Token < 0) return I;
        return INDEX_NONE;
    }
    int32 PoolCount(const FHandConfig& Rules, bool Special, int32 DisplayTick = MAX_int32) const
    {
        const int32 Begin = Special ? Rules.TroopCapacity : 0;
        const int32 End = Special ? Rules.TotalCapacity() : Rules.TroopCapacity;
        int32 N = 0;
        for (int32 I = Begin; I < End; ++I)
            N += Slots[I].Token > 0 && Slots[I].Revealed(DisplayTick);
        return N;
    }
    void ResetIfFull(const FHandConfig& Rules, bool Special)
    {
        if (FreeSlot(Rules, Special) < 0) (Special ? SpecialElapsed : Elapsed) = 0;
    }
    bool FreeTroop(int32 Tick) const { return FreeCount > 0 && Tick < FreeEnd; }
    FRandomStream Random, SpecialRandom;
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
