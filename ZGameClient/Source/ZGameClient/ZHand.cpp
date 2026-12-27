#include "ZHand.h"
#include "ZBattle.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
bool FHandConfig::Load()
{
    FString Text;
    return FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("B/config/Hand.rules"))) && Load(Text);
}

bool FHandConfig::Load(const FString& Text, bool Archive)
{
    FRow Root;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root) return false;
    using FValues = TArray<TSharedPtr<FJsonValue>>;
    auto Read = [](const FValues& Values, auto& Out, int32 Max)
    {
        if (Values.Num() != int32(UE_ARRAY_COUNT(Out))) return false;
        for (int32 I = 0; I < Values.Num(); ++I)
        {
            double V;
            if (!Values[I]->TryGetNumber(V) || V < 0 || V > Max || V != int32(V)) return false;
            Out[I] = int32(V);
        }
        return true;
    };
    const FValues *Ranks = nullptr, *Costs = nullptr, *Rows = nullptr, *Captured = nullptr, *Pool = nullptr;
    const FValues *Prices = nullptr, *KindLimits = nullptr;
    auto ReadTime = [&](const TCHAR* Key, int32& Ticks, int32 MinMs)
    {
        int32 Ms = 0;
        if (!Root->TryGetNumberField(Key, Ms) || Ms < MinMs || Ms > 180000 || Ms % BattleTime::Ms)
            return false;
        Ticks = Ms / BattleTime::Ms;
        return true;
    };
    auto ReadQuota = [&](const TCHAR* Key, FBuildQuota& Quota)
    {
        const FRow* Row = nullptr;
        double Opening, Ms, Limit;
        if (!Root->TryGetObjectField(Key, Row) ||
            !(*Row)->TryGetNumberField(TEXT("limit"), Limit) || Limit < 1 || Limit > 255 || Limit != int32(Limit) ||
            !(*Row)->TryGetNumberField(TEXT("opening"), Opening) || Opening < 0 || Opening > Limit || Opening != int32(Opening) ||
            !(*Row)->TryGetNumberField(TEXT("intervalMs"), Ms) || Ms < BattleTime::Ms || Ms > 180000 ||
            Ms != int32(Ms) || int32(Ms) % BattleTime::Ms) return false;
        Quota = {int32(Opening), int32(Ms) / BattleTime::Ms, int32(Limit)};
        return true;
    };
    // Pre-116 recordings embed a hand table without a construction delay.
    if (Archive && !Root->HasField(TEXT("towerBuildMs"))) TowerBuildTicks = 0;
    else if (!ReadTime(TEXT("towerBuildMs"), TowerBuildTicks, 0)) return false;
    // Pre-127 recordings embed a hand table without a camp construction delay.
    if (Archive && !Root->HasField(TEXT("campBuildMs"))) CampBuildTicks = 0;
    else if (!ReadTime(TEXT("campBuildMs"), CampBuildTicks, 0)) return false;
    int32 Base = 0;
    double RefundRate = 0;
    if (!Root->TryGetNumberField(TEXT("troopCapacity"), TroopCapacity) || TroopCapacity < 2 ||
        TroopCapacity >= HandRules::MaxCards ||
        !Root->TryGetNumberField(TEXT("specialCapacity"), SpecialCapacity) || SpecialCapacity < 1 ||
        SpecialCapacity > HandRules::MaxCards - TroopCapacity ||
        !Root->TryGetNumberField(TEXT("opening"), Opening) || Opening < 1 || Opening > TroopCapacity ||
        !ReadTime(TEXT("baseMs"), Base, BattleTime::Ms) || !ReadTime(TEXT("bonusMs"), DrawBonus, 0) ||
        !ReadTime(TEXT("frostGuardMs"), FrostGuardTicks, BattleTime::Ms) ||
        !Root->TryGetNumberField(TEXT("dawnDraw"), DawnDraw) || DawnDraw <= 0 ||
        !ReadTime(TEXT("firstSpeedupMs"), FirstSpeedup, BattleTime::Ms) ||
        !ReadTime(TEXT("secondSpeedupMs"), SecondSpeedup, BattleTime::Ms) || SecondSpeedup <= FirstSpeedup ||
        !ReadTime(TEXT("speedupStepMs"), SpeedupStep, 0) || DrawBonus + 2 * SpeedupStep >= Base ||
        !Root->TryGetArrayField(TEXT("mineCosts"), Prices) || !Read(*Prices, MineCosts, 9999) ||
        !MineCosts[0] || MineCosts[0] > MineCosts[1] || MineCosts[1] > MineCosts[2] ||
        !Root->TryGetNumberField(TEXT("mineUpgradeCost"), MineUpgradeCost) || MineUpgradeCost <= 0 || MineUpgradeCost > 9999 ||
        !Root->TryGetNumberField(TEXT("recruitCost"), RecruitCost) || RecruitCost <= 0 || RecruitCost > 9999 ||
        !ReadTime(TEXT("recruitUnlockMs"), RecruitUnlock, BattleTime::Ms) || RecruitUnlock >= BattleTime::Limit ||
        !ReadTime(TEXT("recruitCooldownMs"), RecruitCooldown, BattleTime::Ms) ||
        !Root->TryGetArrayField(TEXT("specials"), Pool) ||
        !Root->TryGetNumberField(TEXT("specialCount"), SpecialCount) || SpecialCount < 0 ||
        SpecialCount > HandRules::MaxSpecialPool || SpecialCount > Pool->Num() ||
        !ReadTime(TEXT("specialIntervalMs"), SpecialInterval, BattleTime::Ms) ||
        !Root->TryGetNumberField(TEXT("mirrorChance"), MirrorChance) || MirrorChance < 0 ||
        MirrorChance > HandRules::Scale ||
        !ReadQuota(TEXT("towerQuota"), TowerQuota) || !ReadQuota(TEXT("mineQuota"), MineQuota) ||
        !Root->TryGetArrayField(TEXT("towerKindLimits"), KindLimits) || KindLimits->IsEmpty() ||
        !Root->TryGetNumberField(TEXT("castleBonus"), CastleBonus) || CastleBonus < 0 || CastleBonus > 1000 ||
        !Root->TryGetNumberField(TEXT("mergeThreshold"), MergeThreshold) || MergeThreshold < 2 || MergeThreshold > 5 ||
        !Root->TryGetNumberField(TEXT("overflowGoldPerStar"), RefundRate) ||
        RefundRate < 0 || RefundRate > 9999 || RefundRate != int32(RefundRate) ||
        !Root->TryGetNumberField(TEXT("initialGold"), InitialGold) || InitialGold < 0 || InitialGold > 100000 ||
        !Root->TryGetArrayField(TEXT("capturedTowerKinds"), Captured) ||
        !Root->TryGetArrayField(TEXT("rarity"), Ranks) || !Read(*Ranks, Rarity, Archive ? 100000 : 100) ||
        !Root->TryGetArrayField(TEXT("cost"), Costs) || !Read(*Costs, Cost, 9999) ||
        !Root->TryGetArrayField(TEXT("starOdds"), Rows) || Rows->Num() != 5) return false;
    const FRow* Guard = nullptr;
    if (!Root->TryGetObjectField(TEXT("guardTower"), Guard) ||
        !(*Guard)->TryGetNumberField(TEXT("hp"), GuardHP) || !FMath::IsWithinInclusive(GuardHP, 1, 100000) ||
        !(*Guard)->TryGetNumberField(TEXT("defense"), GuardDefense) || !FMath::IsWithinInclusive(GuardDefense, 0, 9999))
        return false;
    const FRow* EquipmentData = nullptr;
    if (!Root->TryGetObjectField(TEXT("equipment"), EquipmentData)) return false;
    // Embedded hand tables through 101 end at March Boots, through 112 at Yomi Bracers.
    EquipmentCount = Equipment::CardCount;
    if (Archive && !(*EquipmentData)->HasField(TEXT("53"))) EquipmentCount = int32(Equipment::EEffect::SoulHelm);
    if (Archive && !(*EquipmentData)->HasField(TEXT("52"))) EquipmentCount = int32(Equipment::EEffect::HeavyArmor);
    if (Archive && !(*EquipmentData)->HasField(TEXT("19"))) EquipmentCount = int32(Equipment::EEffect::SoulFlute);
    for (int32 Id = 0; Id < EquipmentCount; ++Id)
    {
        if (!Equipment::IsCard(Id)) continue;
        const FRow* Row = nullptr;
        const FValues* Params = nullptr;
        auto& Rule = EquipmentRules[Id];
        Rule = {};
        if (!(*EquipmentData)->TryGetObjectField(FString::FromInt(Equipment::Cards[Id].SheetId), Row) ||
            !(*Row)->TryGetNumberField(TEXT("set"), Rule.Set) || !(*Row)->TryGetArrayField(TEXT("params"), Params) ||
            Params->Num() > 4) return false;
        for (int32 I = 0; I < Params->Num(); ++I)
        {
            double Value;
            if (!(*Params)[I]->TryGetNumber(Value) || Value < 0 || Value > 100000) return false;
            Rule.Params[I] = Value;
        }
        const int32 Sheet = Equipment::Cards[Id].SheetId;
        if (Sheet >= 53)
        {
            const int32 Count = Sheet == 53 || Sheet == 54 || Sheet == 59 ? 2 : 1;
            if (Rule.Set != Equipment::UndeadCourt + (Sheet - 53) / 3 || Params->Num() != Count) return false;
        }
        // Earlier recordings only exported growth for equipment 53–61.
        if (!Archive || Sheet >= 53 || (*Row)->HasField(TEXT("growth")))
        {
            const FValues* Growth = nullptr;
            if (!(*Row)->TryGetArrayField(TEXT("growth"), Growth) || Growth->Num() != Params->Num()) return false;
            for (int32 I = 0; I < Growth->Num(); ++I)
            {
                double Step;
                if (!(*Growth)[I]->TryGetNumber(Step) || FMath::Abs(Step) > 100000) return false;
                Rule.Growth[I] = Step;
                const auto Last = Rule.At(I, Equipment::RankCount);
                if (Last < 0 || Last > 100000 ||
                    (Sheet == 54 && (Last <= 0 || Last > 100 || Rule.Params[I] <= 0 || Rule.Params[I] > 100))) return false;
            }
        }
        if (Id == int32(Equipment::EEffect::HeavyArmor))
        {
            const FValues* Defense = nullptr;
            if (Rule.Set || Params->Num() != 1 || !(*Row)->TryGetArrayField(TEXT("defenseByRank"), Defense) ||
                !Read(*Defense, HeavyArmorByRank, 100000) || HeavyArmorByRank[0] != Rule.Params[0]) return false;
            for (int32 Value : HeavyArmorByRank) if (Value <= 0) return false;
        }
    }
    Specials.Reset();
    for (const auto& Value : *Pool)
    {
        const FRow* Row = nullptr;
        FSpecialCard Card;
        FString Action;
        if (!Value->TryGetObject(Row) || !Row->IsValid() ||
            !(*Row)->TryGetNumberField(TEXT("id"), Card.Id) || Card.Id <= 0 ||
            (!Specials.IsEmpty() && Card.Id <= Specials.Last().Id) ||
            !(*Row)->TryGetStringField(TEXT("name"), Card.Name) || Card.Name.IsEmpty() ||
            !(*Row)->TryGetStringField(TEXT("action"), Action) ||
            !(*Row)->TryGetNumberField(TEXT("weight"), Card.Weight) || Card.Weight < 1 || Card.Weight > HandRules::Scale ||
            !(*Row)->TryGetNumberField(TEXT("mask"), Card.TargetMask) || Card.TargetMask < 0 || Card.TargetMask > 15 ||
            !(*Row)->TryGetNumberField(TEXT("rank"), Card.ResultRank) || Card.ResultRank < 0 || Card.ResultRank > 4 ||
            !(*Row)->TryGetBoolField(TEXT("all"), Card.All)) return false;
        if (Action == TEXT("star")) Card.Effect = ESpecialEffect::Star;
        else if (Action == TEXT("summon")) Card.Effect = ESpecialEffect::Summon;
        else if (Action == TEXT("convert")) Card.Effect = ESpecialEffect::Convert;
        else if (Action == TEXT("copy")) Card.Effect = ESpecialEffect::Copy;
        else if (Action == TEXT("chest")) Card.Effect = ESpecialEffect::Chest;
        else if (Action == TEXT("camp"))
        {
            Card.Effect = ESpecialEffect::Camp;
            (*Row)->TryGetBoolField(TEXT("anyTroop"), Card.AnyTroop);
            if (Card.AnyTroop && Card.TargetMask != 15) return false;
        }
        else if (Action == TEXT("bombard"))
        {
            Card.Effect = ESpecialEffect::Bombard;
            if (!(*Row)->TryGetNumberField(TEXT("shots"), Card.Shots) || Card.Shots < 1 || Card.Shots > 100 ||
                !(*Row)->TryGetNumberField(TEXT("damage"), Card.Damage) || Card.Damage < 1 || Card.Damage > 100000)
                return false;
        }
        else if (Action == TEXT("freeze"))
        {
            Card.Effect = ESpecialEffect::Freeze;
            int32 Ms = 0;
            if (!(*Row)->TryGetNumberField(TEXT("freezeMs"), Ms) || Ms < BattleTime::Ms ||
                Ms > 180000 || Ms % BattleTime::Ms) return false;
            Card.FreezeTicks = Ms / BattleTime::Ms;
        }
        else
        {
            using E = ESpecialEffect;
            static const TMap<FString, E> Tactics = {
                {TEXT("Swap"), E::Swap}, {TEXT("Alchemy"), E::Alchemy}, {TEXT("Pawn"), E::Pawn},
                {TEXT("AllIn"), E::AllIn}, {TEXT("Learn"), E::Learn}, {TEXT("MoveSite"), E::MoveSite},
                {TEXT("Market"), E::Market}, {TEXT("EmptyHand"), E::EmptyHand}, {TEXT("Dice"), E::Dice},
                {TEXT("Shuffle"), E::Shuffle}, {TEXT("Sacrifice"), E::Sacrifice}, {TEXT("Wild"), E::Wild},
                {TEXT("Loan"), E::Loan}, {TEXT("GoldRush"), E::GoldRush}, {TEXT("FreePlay"), E::FreePlay},
                {TEXT("Recall"), E::Recall}, {TEXT("Gust"), E::Gust}, {TEXT("Decoy"), E::Decoy},
                {TEXT("LastStand"), E::LastStand}, {TEXT("Wheel"), E::Wheel}, {TEXT("Return"), E::Return},
                {TEXT("Double"), E::Double}, {TEXT("Mobilize"), E::Mobilize}, {TEXT("Totem"), E::Totem},
                {TEXT("BlackHole"), E::BlackHole}, {TEXT("WhiteHole"), E::WhiteHole},
                {TEXT("SummonNeutral"), E::SummonNeutral}, {TEXT("RefreshBuildings"), E::RefreshBuildings},
                {TEXT("Fortune"), E::Fortune}, {TEXT("ArrowTower"), E::ArrowTower},
                {TEXT("DeathNote"), E::DeathNote}, {TEXT("Underdog"), E::Underdog},
                {TEXT("BountyFlag"), E::BountyFlag}, {TEXT("InvertStars"), E::InvertStars},
                {TEXT("FormationSwap"), E::FormationSwap}, {TEXT("LifeLink"), E::LifeLink},
                {TEXT("Lockdown"), E::Lockdown}, {TEXT("SpellPact"), E::SpellPact},
                {TEXT("ChangeTerrain"), E::ChangeTerrain},
                {TEXT("HeavyArmor"), E::LegacyHeavyArmor},
            };
            const auto* Effect = Tactics.Find(Action);
            const FValues* Args = nullptr;
            if (!Effect || Card.All || Card.ResultRank || !(*Row)->TryGetArrayField(TEXT("params"), Args) ||
                !Read(*Args, Card.Params, *Effect == E::SummonNeutral ? 65535 : 9999) ||
                !(*Row)->TryGetStringField(TEXT("note"), Card.Note) ||
                !(*Row)->TryGetStringField(TEXT("label"), Card.Label) ||
                !(*Row)->TryGetStringField(TEXT("detail"), Card.Detail)) return false;
            Card.Effect = *Effect;
            if (*Effect == E::LegacyHeavyArmor && (!Archive || Card.Params[0] < 1 || Card.Params[0] > 999 ||
                Card.Params[1] < 1 || Card.Params[1] % Card.Params[0] || Card.Params[2])) return false;
            if (Card.Effect == E::ChangeTerrain)
            {
                const int32 Ground = Card.Params[0];
                if ((Ground != 101 && Ground != 103 && Ground != 104) || Card.Params[1] || Card.Params[2])
                    return false;
                Card.Icon = FString::Printf(TEXT("card_hd/icons/skill_terrain%d"), Ground);
            }
            else if (Card.RuleCard())
            {
                const int32 A = Card.Params[0], B = Card.Params[1], C = Card.Params[2];
                // Pre-110 swaps also stored maximum range and castle exclusion radius.
                const bool LegacySwap = Archive && *Effect == E::FormationSwap && B > 0;
                // Pre-109 tapes embed [seconds, distance]. Live links only have a distance.
                if (Archive && *Effect == E::LifeLink && B > 0) Card.Effect = E::LegacyLifeLink;
                if ((*Effect == E::InvertStars ? A != 0 : A < 1 || A > (Card.Effect == E::LifeLink ? 99 : 180)) ||
                    (*Effect == E::BountyFlag ? B < 1 : (LegacySwap || Card.Effect == E::LegacyLifeLink) ? B < 1 || B > 99 : B != 0) ||
                    (LegacySwap ? C < 1 || C > 99 : C != 0)) return false;
            }
            if (*Effect == E::Fortune && (Card.Params[0] < 1 || Card.Params[0] > 180 ||
                Card.Params[1] || Card.Params[2])) return false;
            if (*Effect == E::ArrowTower && (Card.Params[0] < 1 || Card.Params[0] > 99 ||
                Card.Params[1] || Card.Params[2])) return false;
            const bool Troop = *Effect == E::ArrowTower || *Effect == E::Swap || *Effect == E::Alchemy || *Effect == E::Dice ||
                *Effect == E::Sacrifice || *Effect == E::Wild || *Effect == E::Pawn;
            if (Card.TargetMask != (Troop ? 15 : 0)) return false;
            if (*Effect != E::ArrowTower && Card.Icon.IsEmpty()) Card.Icon = TEXT("card_hd/icons/skill_") + Action.ToLower();
            Specials.Add(MoveTemp(Card));
            continue;
        }
        const bool Summon = Card.Effect == ESpecialEffect::Summon;
        if ((Card.TargetMask == 0) != (Summon || Card.OnField() || Card.Effect == ESpecialEffect::Chest) ||
            (Card.All && Card.Effect != ESpecialEffect::Star) ||
            (Card.ResultRank > 0) != (Summon || Card.Effect == ESpecialEffect::Convert)) return false;
        Specials.Add(MoveTemp(Card));
    }
    TowerKindLimits.Reset();
    for (const auto& Entry : *KindLimits)
    {
        const FValues* Pair = nullptr;
        int32 Values[2];
        if (!Entry->TryGetArray(Pair) || !Read(*Pair, Values, 255) || !Values[0] || !Values[1] ||
            Values[1] < TowerQuota.Opening || TowerKindLimits.Contains(Values[0])) return false;
        TowerKindLimits.Add(Values[0], Values[1]);
    }
    CapturedTowerKinds.Reset();
    for (const auto& Entry : *Captured)
    {
        double Kind;
        if (!Entry->TryGetNumber(Kind) || Kind < 1 || Kind > 255 || Kind != int32(Kind)) return false;
        CapturedTowerKinds.Add(int32(Kind));
    }
    for (int32 I = 0; I < Rows->Num(); ++I)
    {
        const FValues* Row = nullptr;
        if (!(*Rows)[I]->TryGetArray(Row) || !Read(*Row, StarOdds[I], HandRules::Scale)) return false;
        int32 Total = 0;
        for (int32 P : StarOdds[I]) Total += P;
        if (Total != HandRules::Scale) return false;
    }
    OverflowGoldPerStar = int32(RefundRate);
    Interval = Base - DrawBonus;
    Hash = FCrc::StrCrc32(*Text);
    return Archive ? Rarity[0] + Rarity[1] + Rarity[2] + Rarity[3] > 0 : Rarity[CommonRank - 1] == 100;
}

// Keep translated text outside the battle configuration hash. Resolve numbers once per load.
bool FBattle::LoadEquipmentText(const TArray<FRow>& UnitRows)
{
    FRow Root;
    if (!Sources || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Sources->Equipment), Root) || !Root)
        return false;
    const FRow *Labels = nullptr, *Sets = nullptr;
    if (!Root->TryGetObjectField(TEXT("cards"), Labels) || !Root->TryGetObjectField(TEXT("sets"), Sets)) return false;
    TMap<int32, FRow> Units;
    for (const auto& Unit : UnitRows)
        Units.Add(Unit->GetIntegerField(TEXT("id")), Unit);
    EquipmentBuffs.Reset();
    for (int32 Id = 0; Id < HandConfig.EquipmentCount; ++Id)
    {
        if (!Equipment::IsCard(Id)) continue;
        const auto& Def = Equipment::Cards[Id];
        const FRow* Row = nullptr;
        auto& Copy = EquipmentText[Id];
        const TArray<TSharedPtr<FJsonValue>>* Ranks = nullptr;
        if (!(*Labels)->TryGetObjectField(FString::FromInt(Def.SheetId), Row) ||
            !(*Row)->TryGetStringField(TEXT("name"), Copy.Name) || Copy.Name.IsEmpty() ||
            !(*Row)->TryGetStringField(TEXT("active"), Copy.Active) || Copy.Active.IsEmpty() == Def.Active() ||
            !(*Row)->TryGetStringField(TEXT("passive"), Copy.Passive) || Copy.Passive.IsEmpty() == Def.Passive ||
            !(*Row)->TryGetArrayField(TEXT("ranks"), Ranks) || Ranks->Num() != Equipment::RankCount) return false;
        // Old recordings have no bindings. Both forms share a single career ID.
        Copy.BoundUnitIds.Reset();
        Copy.ExclusiveLabel.Reset();
        if ((*Row)->HasField(TEXT("boundUnitIds")))
        {
            const TArray<TSharedPtr<FJsonValue>>* Bound = nullptr;
            if (!(*Row)->TryGetArrayField(TEXT("boundUnitIds"), Bound)) return false;
            TArray<FString> Names;
            for (const auto& Value : *Bound)
            {
                int32 UnitId;
                if (!Value->TryGetNumber(UnitId) || Copy.BoundUnitIds.Contains(UnitId)) return false;
                const FRow* Unit = Units.Find(UnitId);
                if (!Unit) return false;
                Copy.BoundUnitIds.Add(UnitId);
                Names.Add((*Unit)->GetStringField(TEXT("name")));
                if (Bound->Num() == 1)
                {
                    FString Advanced;
                    if ((*Unit)->TryGetStringField(TEXT("advName"), Advanced) && !Advanced.IsEmpty())
                        Names.AddUnique(Advanced);
                }
            }
            if (!Names.IsEmpty())
                Copy.ExclusiveLabel = FString::Join(Names, TEXT("、")) + TEXT("专属");
        }
        for (int32 I = 0; I < Ranks->Num(); ++I)
        {
            auto& Rank = Copy.Ranks[I];
            if (!(*Ranks)[I]->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("active"), Rank.Active) ||
                !(*Row)->TryGetStringField(TEXT("passive"), Rank.Passive) ||
                Rank.Active.IsEmpty() == Def.Active() || Rank.Passive.IsEmpty() == Def.Passive) return false;
            Rank.ActiveSummary.Reset();
            Rank.PassiveSummary.Reset();
            (*Row)->TryGetStringField(TEXT("activeSummary"), Rank.ActiveSummary);
            (*Row)->TryGetStringField(TEXT("passiveSummary"), Rank.PassiveSummary);
            auto& Tip = Rank.PassiveTip;
            Tip = {};
            if ((*Row)->HasField(TEXT("passiveTip")))
            {
                const FRow* Link = nullptr;
                if (!(*Row)->TryGetObjectField(TEXT("passiveTip"), Link) ||
                    !(*Link)->TryGetNumberField(TEXT("id"), Tip.Id) || Tip.Id <= 0 ||
                    !(*Link)->TryGetStringField(TEXT("word"), Tip.Word) || Tip.Word.IsEmpty() ||
                    !Rank.Passive.Contains(Tip.Word) ||
                    !(*Link)->TryGetStringField(TEXT("detail"), Tip.Detail) || Tip.Detail.IsEmpty()) return false;
            }
        }
        if (const int32 Set = HandConfig.EquipmentRules[Id].Set)
        {
            auto& Buff = EquipmentBuffs.FindOrAdd(Set);
            if (Buff.Members.IsEmpty() &&
                (!(*Sets)->TryGetObjectField(FString::FromInt(Set), Row) ||
                 !(*Row)->TryGetStringField(TEXT("name"), Buff.Name) || Buff.Name.IsEmpty() ||
                 !(*Row)->TryGetStringField(TEXT("detail"), Buff.Detail) || Buff.Detail.IsEmpty())) return false;
            Buff.Members.Add(Id);
        }
    }
    return true;
}

void FBattle::BrotherhoodLoss(const FSoldier& Unit)
{
    if (!HasSet(Unit.Side, Equipment::Brotherhood)) return;
    auto IsBrother = [this](int32 Card)
    {
        const int32 Id = Cards[Card].Id;
        return Id == 1001 || Id == 1002 || Id == 1003;
    };
    if (!IsBrother(Unit.Card)) return;
    auto& Hand = Hands[Unit.Side];
    for (auto& C : Hand.Slots)
    {
        if (C.Token <= 0 || !C.IsTroop() || C.Advanced() || !IsBrother(C.Card)) continue;
        // Upgrade the held deal in place, including duplicates. It is neither a new draw nor a merge.
        C.Level = HandConfig.MergeLevel(C.Level + 1);
        C.OathStars = C.ArrivalTick == Tick ? C.OathStars + 1 : 1;
        C.ArrivalTick = FMath::Max(C.ArrivalTick, Tick);
        C.FromMerge = true;
        C.RefundGold = 0;
    }
}

FHandOdds FBattle::HandOdds(int32 Side) const
{
    FHandOdds Odds;
    for (int32 Id : Deck[Side])
    {
        const int32 Rank = Cards[Id].Rank - 1;
        Odds.Rates[Rank] = HandConfig.Rarity[Rank];
    }
    if (FlexibleDeck(ReplayRules))
    {
        // Every playable deck has a common. Missing higher ranks take no roll.
        Odds.Rates[CommonRank - 1] = 100;
        return Odds;
    }
    for (int32 W : Odds.Rates) Odds.LegacyTotal += W;
    if (!Odds.LegacyTotal)
    {
        // A custom deck may contain only ranks with a zero configured weight.
        for (int32 Id : Deck[Side]) ++Odds.Rates[Cards[Id].Rank - 1];
        Odds.LegacyTotal = Deck[Side].Num();
    }
    return Odds;
}

int32 FBattle::SpecialWeight() const
{
    int32 Total = 0;
    for (int32 I : SpecialPool) Total += HandConfig.Specials[I].Weight;
    return Total;
}

int32 FBattle::SpecialAtRoll(int32 Roll) const
{
    for (int32 I : SpecialPool)
        if ((Roll -= HandConfig.Specials[I].Weight) <= 0) return I;
    return INDEX_NONE;
}

int32 FBattle::BuiltMines(int32 Side) const
{
    int32 Count = 0;
    for (const auto& T : Tiles)
        Count += T.Side == Side && T.Site == ESite::Mine && T.HP > 0;
    return Count;
}

int32 FBattle::MineRoom(int32 Side) const
{
    // Only regular grants need room. All awarded tokens, including pending reveals, count here.
    return FMath::Max(0, HandConfig.MineQuota.Limit - Hands[Side].Mines() - BuiltMines(Side));
}

void FBattle::RefreshBuildQuotas(int32 Side)
{
    // Step runs only on positive battle ticks. Missed grants at capacity are never banked.
    auto& Hand = Hands[Side];
    // Only standing towers use the global cap. Unspent credits belong to their own kind.
    if (Tick % HandConfig.TowerQuota.Interval == 0)
    {
        for (int32 Slot = 0; Slot < HandRules::MaxTowerSlots; ++Slot)
        {
            const int32 Kind = TowerSets[Side].Kinds[Slot];
            if (!Kind) continue;
            const auto Status = TowerStatus(Side, Kind);
            if (Hand.TowerCredits[Slot] + Status.KindCount < Status.KindLimit)
                ++Hand.TowerCredits[Slot];
        }
    }
    if (Tick % HandConfig.MineQuota.Interval == 0 && MineRoom(Side) > 0)
        Hand.AddMine(Tick);
}

void FBattle::RefillHand(int32 Side)
{
    auto& Hand = Hands[Side];
    if (Hand.FreeSlot(HandConfig) >= 0 && ++Hand.Elapsed >= DrawInterval(Side))
    {
        Hand.Elapsed = 0;
        DrawTroop(Side);
    }
    // Both clocks may expire on the same tick. A full range consumes no time or random rolls.
    if (!SpecialPool.IsEmpty() && Hand.FreeSlot(HandConfig, true) >= 0 &&
        ++Hand.SpecialElapsed >= HandConfig.SpecialInterval)
    {
        Hand.SpecialElapsed = 0;
        const int32 Kind = SpecialAtRoll(BattleRandom::Range(Hand.SpecialRandom, 1, SpecialWeight()));
        GrantReward(Side, {INDEX_NONE, INDEX_NONE, 0, Tick, false, Kind});
    }
}

void FBattle::DrawTroop(int32 Side)
{
    auto& Hand = Hands[Side];
    if (Hand.FreeSlot(HandConfig) < 0) return;
    const int32 Card = RollTroop(Side);
    const int32 Level = HandConfig.DrawLevel(Cards[Card].DrawTier(Side), BattleRandom::Range(Hand.Random, 1, HandRules::Scale));
    GrantReward(Side, {INDEX_NONE, Card, Level, Tick});
}

FString FBattle::Recruit(int32 Side)
{
    if (!HandMode || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能招募");
    if (Tick < HandConfig.RecruitUnlock)
        return FString::Printf(TEXT("开战 %g 秒后可招募兵牌，出兵另付费"), HandConfig.RecruitUnlock * BattleTime::Step);
    auto& Hand = Hands[Side];
    if (Tick < Hand.RecruitReady) return TEXT("紧急招募冷却中");
    if (Hand.FreeSlot(HandConfig) < 0) return TEXT("兵牌已满");
    if (Gold[Side] < HandConfig.RecruitCost) return TEXT("金币不足");
    Gold[Side] -= HandConfig.RecruitCost;
    Hand.RecruitReady = Tick + HandConfig.RecruitCooldown;
    DrawTroop(Side);
    return {};
}

FString FBattle::GMAddHandCard(const FHandCard& Choice)
{
    if (!HandMode || Winner != -2) return TEXT("请在手牌战场使用");
    auto& Hand = Hands[0];
    if (Choice.Level < 0 || Choice.Level > HandRules::Breakthrough ||
        ((Choice.IsSpecial() || Choice.IsMine()) ? Choice.Level != 0 : !IsPlayerCard(Choice.Card)) ||
        (Choice.Special != INDEX_NONE && !HandConfig.Specials.IsValidIndex(Choice.Special)))
        return TEXT("该手牌不可用");
    if (Choice.IsMine())
    {
        if (!MineRoom(0)) return TEXT("金矿额度已满");
        Hand.AddMine(Tick);
        GMUsed = true;
        return {};
    }
    if (Choice.IsBuilding())
    {
        const FHandCard Kit{INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, Choice.Special};
        if (!CanMakeBuilding(Kit, {INDEX_NONE, Choice.Card, Choice.Level})) return TEXT("该兵牌不满足合成条件");
    }
    // A manual grant never consumes a draw roll or replaces an existing token.
    if (GrantReward(0, {INDEX_NONE, Choice.Card, Choice.Level, Tick, false, Choice.Special}) < 0)
        return Choice.IsSpecial() ? TEXT("特殊牌已满") : TEXT("兵牌已满");
    GMUsed = true;
    return {};
}

void FBattle::CreateTemporaryCamp(int32 Side, int32 Cell, int32 Card, int32 Level, int32 Rule)
{
    CreateSite(Side, Cell, ESite::Camp, Card, false);
    auto& Site = Tiles[Cell];
    Site.CampRule = Rule;
    Site.CampStars = FMath::Min(4, Level);
    Site.Level = Level == HandRules::Breakthrough ? 2 : 1;
}

int32 FBattle::CastleCampCell(int32 Side) const
{
    // Prefer the inner ring, then the front of that ring. Scan order breaks ties by cell ID.
    int32 Best = INDEX_NONE, Ring = 3, Front = MAX_int32;
    for (int32 Cell = 0; Cell < Tiles.Num(); ++Cell)
    {
        const auto& T = Tiles[Cell];
        if (T.Side != Side || T.Terrain || T.Site != ESite::Empty || T.Occupied()) continue;
        const int32 Near = Distance(Cell, Castle[Side]);
        if (Near > 2 || Near > Ring) continue;
        const int32 Far = Distance(Cell, Castle[1 - Side]);
        if (Near == Ring && Far >= Front) continue;
        Best = Cell;
        Ring = Near;
        Front = Far;
    }
    return Best;
}

void FBattle::TickCastle(int32 Side)
{
    auto& Next = Hands[Side].NextCastleCamp;
    if (CastleRaces[Side] != ECastleRace::Undead || Tick < Next || Tiles[Castle[Side]].HP <= 0) return;

    // A blocked placement can retry for three seconds without shifting later cycles.
    const int32 Phase = Tick % CastleTraits::CampInterval;
    Next = Tick - Phase + CastleTraits::CampInterval;
    const int32 Cell = CastleCampCell(Side);
    if (Cell == INDEX_NONE)
    {
        if (Phase < CastleTraits::RetryWindow) Next = Tick + BattleTime::Hz;
        return;
    }
    const int32 Card = Cards.IndexOfByPredicate([](const FCard& C) { return C.Id == CastleTraits::SkeletonId; });
    if (!IsPlayerCard(Card)) return;
    // Snapshot the unlocked hand tier, including breakthrough, without drawing or consuming a card.
    CreateTemporaryCamp(Side, Cell, Card, Cards[Card].DrawTier(Side), FTile::CastleCampRule);
}

int32 FBattle::HandCost(int32 Side, int32 Token) const
{
    if (const int32 Kind = HandRules::TowerKind(Token))
    {
        const int32 Root = TowerRoot(Kind);
        if (Root < 0 || TowerSets[Side].Find(Kind) < 0) return INDEX_NONE;
        return CastleTraits::BuildPrice(CastleRaces[Side], Towers[Root]->GetIntegerField(TEXT("price")), LegacyWorkshop());
    }
    const auto* C = Hands[Side].Find(Token);
    if (C && C->IsMine()) return MineBuildPrice(Side, BuiltMines(Side));
    if (C && (C->IsSpecial() || (C->IsBuilding() && !IsPlayerCard(C->Card)) ||
              (C->IsTroop() && Hands[Side].FreeTroop(Tick)))) return 0;
    return C ? HandConfig.Cost[Cards[C->Card].Rank - 1] : INDEX_NONE;
}

FTowerStatus FBattle::TowerStatus(int32 Side, int32 Kind) const
{
    FTowerStatus Status;
    Status.TotalLimit = HandConfig.TowerQuota.Limit;
    Status.KindLimit = HandConfig.TowerKindLimits.FindRef(Kind);
    for (int32 I = 0; I < Tiles.Num(); ++I)
    {
        const auto& T = Tiles[I];
        if (T.Side != Side || T.Site != ESite::Tower || T.Garrisoned() || T.Ship() || T.HP <= 0) continue;
        if (!T.TowerState.GMPlaced) ++Status.TotalCount;
        if (!Kind || Towers[T.Tower]->GetIntegerField(TEXT("kind")) != Kind) continue;
        if (!T.TowerState.GMPlaced) ++Status.KindCount;
        if (T.Level < 4 && Status.UpgradeCell == INDEX_NONE && !TowerBuilding(T))
            Status.UpgradeCell = I;
    }
    const int32 Slot = Kind ? TowerSets[Side].Find(Kind) : INDEX_NONE;
    if (Slot != INDEX_NONE)
        Status.Available = FMath::Max(0, FMath::Min3(Hands[Side].TowerCredits[Slot],
            Status.KindLimit - Status.KindCount, Status.TotalLimit - Status.TotalCount));
    return Status;
}

FString FBattle::TowerLimitMessage(int32 Side, int32 Kind) const
{
    const auto Status = TowerStatus(Side, Kind);
    if (Status.TotalFull()) return FString::Printf(TEXT("防御塔已达总上限（%d 座）"), Status.TotalLimit);
    if (Status.KindFull()) return FString::Printf(TEXT("该塔种已达上限（%d 座）"), Status.KindLimit);
    return FString::Printf(TEXT("该塔种额度不足，%d 秒后补充"), HandConfig.TowerQuota.SecondsUntilNext(Tick));
}

#include "ZPortal.inl"

bool FBattle::CanDrop(int32 Side, int32 Token, int32 Cell, int32 CommandTick) const
{
    int32 Gate, Landing;
    return ResolveDrop(Side, Token, Cell, CommandTick == INDEX_NONE ? Tick : CommandTick, Gate, Landing);
}

bool FBattle::ResolveDrop(int32 Side, int32 Token, int32 Cell, int32 At, int32& Gate, int32& Landing) const
{
    Gate = INDEX_NONE;
    Landing = Cell;
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1) || !Tiles.IsValidIndex(Cell))
        return false;
    const auto& T = Tiles[Cell];
    if (T.Terrain || DropLocked(Cell, At)) return false;
    const bool Home = T.InitialSide == Side;
    if (const int32 Kind = HandRules::TowerKind(Token))
    {
        const int32 Root = TowerRoot(Kind);
        return Root >= 0 && T.Site == ESite::Empty &&
               (Home || (T.InitialSide == 1 - Side && (RTS() ? TowerStats[Root].Portal() :
                T.Side == Side && HandConfig.CapturedTowerKinds.Contains(Kind)))) &&
               SiteClear(Cell) && TowerStatus(Side, Kind).CanBuild();
    }
    const auto* C = Hands[Side].Find(Token);
    if (RTS() && C && C->IsTroop() && IsPlayerCard(C->Card) && (!Home || T.Site != ESite::Empty))
    {
        if (T.Site != ESite::Empty)
        {
            if (!PortalSlots(Side, Cell)) return false;
            Gate = Cell;
            // Clicking the doorway requests the nearest free exit. Never place a body inside a foundation.
            Landing = INDEX_NONE;
            for (int32 I = 0; I < Tiles.Num(); ++I)
                if ((Landing < 0 || Distance(Gate, I) < Distance(Gate, Landing)) && PortalLanding(Gate, I, *C, At))
                    Landing = I;
            return Landing >= 0;
        }
        // Nearest ready gate wins. Tile order breaks ties deterministically.
        for (int32 I = 0; I < Tiles.Num(); ++I)
            if (PortalSlots(Side, I) && Distance(I, Cell) <= TowerStats[Tiles[I].Tower].PortalRadius() &&
                (Gate < 0 || Distance(I, Cell) < Distance(Gate, Cell))) Gate = I;
        return Gate >= 0 && PortalLanding(Gate, Cell, *C, At);
    }
    if (T.Site != ESite::Empty || (!Home && (RTS() || T.Side != Side))) return false;
    // Validate the stored troop before applying the tower bonus, including a promoted or GM-issued card.
    if (C && IsArrowTower(*C) && !CanTargetTroop(HandConfig.Specials[C->Special], {INDEX_NONE, C->Card, C->Level}))
        return false;
    // A mine card already grants a build, including special rewards above the refill cap.
    if (C && (C->IsMine() || C->IsBuilding())) return T.Side == Side && SiteClear(Cell);
    if (!C || !C->IsTroop() || !IsPlayerCard(C->Card)) return false;
    if (!RTS()) return CanSpawn(Side,Cell,C->Card);
    FIntPoint Foot;
    return FindFoot(Cell,Cards[C->Card].Spec(C->Advanced() ? EUnitForm::Advanced : EUnitForm::Base),Foot);
}

bool FBattle::RollMirror(int32 Side)
{
    constexpr auto Mirror = Equipment::EEffect::Mirror;
    const int32 Rank = HandMode ? Loadouts[Side].PassiveRank(Mirror) : 0;
    if (!Rank) return false;
    const auto Bonus = HandConfig.EquipmentRules[int32(Mirror)].Bonus(0, Rank);
    const int32 Chance = HandConfig.MirrorChance + (Bonus * HandRules::Scale / 100).Round();
    return Chance > 0 && BattleRandom::Range(Hands[Side].Random, 1, HandRules::Scale) <= Chance;
}

FString FBattle::PlayCard(int32 Side, int32 Token, int32 Cell, int32 CommandTick)
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能出牌");
    const int32 Price = HandCost(Side, Token);
    if (Price < 0) return TEXT("该卡牌不可用");
    if (Gold[Side] < Price) return TEXT("金币不足");
    const int32 Kind = HandRules::TowerKind(Token);
    if (Kind && !RTS() && Tiles.IsValidIndex(Cell) && Tiles[Cell].Side == Side &&
        Tiles[Cell].InitialSide == 1 - Side && !HandConfig.CapturedTowerKinds.Contains(Kind))
        return TEXT("该塔只能建在己方本土");
    const int32 AtTick = CommandTick == INDEX_NONE ? Tick : CommandTick;
    int32 Gate, Landing;
    if (!ResolveDrop(Side, Token, Cell, AtTick, Gate, Landing))
    {
        if (Tiles.IsValidIndex(Cell) && DropLocked(Cell, AtTick)) return TEXT("封关期间无法在此出兵或建造");
        if (Kind) return TowerStatus(Side, Kind).CanBuild() ? TEXT("请选择可建塔的无人空地") : TowerLimitMessage(Side, Kind);
        const auto* C = Hands[Side].Find(Token);
        if (C && C->IsMine()) return TEXT("金矿需要己方无人空地");
        if (C && IsArrowTower(*C)) return TEXT("箭塔需要己方无人空地");
        if (C && C->IsBuilding()) return TEXT("兵营需要己方无人空地");
        if (RTS()) return TEXT("请选己方空地或可用传送门范围内的空位");
        return TEXT("请选择己方半场的空位");
    }
    Gold[Side] -= Price;
    auto& Hand = Hands[Side];
    const int32 Index = Hand.Index(Token);
    auto Deploy = [&](int32 At)
    {
        if (Kind)
        {
            --Hand.TowerCredits[TowerSets[Side].Find(Kind)];
            return CreateSite(Side, At, ESite::Tower, TowerRoot(Kind), false);
        }
        // CanDrop has resolved the deal. Only mines live outside the numbered slots.
        if (Index == INDEX_NONE)
            return CreateSite(Side, At, ESite::Mine, 0, false);
        const auto& Slot = Hand.Slots[Index];
        if (IsArrowTower(Slot))
        {
            Place(Side, At, Slot.Card, INDEX_NONE, Slot.Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
                  FMath::Min(4, Slot.Level));
            auto& Guard = Army.Last();
            CreateSite(Side, At, ESite::Tower, TowerRoot(1), false, Guard.Serial);
            Guard.TowerBonus = HandConfig.Specials[Slot.Special].Params[0];
            Guard.HP = Tiles[At].HP;
        }
        else if (Slot.IsBuilding())
            CreateTemporaryCamp(Side, At, Slot.Card, Slot.Level, Slot.Special);
        else
            Place(Side, At, Slot.Card, INDEX_NONE, Slot.Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
                  FMath::Min(4, Slot.Level));
    };
    if (Index >= 0 && Hand.Slots[Index].IsTroop())
    {
        DeployHandTroop(Side, Hand.Slots[Index], Landing, AtTick);
        if (Gate >= 0)
        {
            PortalArrival(*this, Gate, Landing, 3080);
            SpendPortal(Gate, 1);
        }
    }
    else Deploy(Cell);
    if (Kind) Tiles[Cell].TowerState.SpentGold = Price;
    // Recheck capacity, reservations and tower quotas after the first deployment, before consuming the token.
    // The spent card is still in the stack here, so it reserves the extra mine's slot.
    const bool Mine = !Kind && Index == INDEX_NONE;
    if (RollMirror(Side) && (!Mine || BuiltMines(Side) + Hand.Mines() <= HandConfig.MineQuota.Limit))
    {
        int32 MirrorGate, MirrorLanding;
        auto Legal = [&](int32 At)
        {
            return ResolveDrop(Side, Token, At, AtTick, MirrorGate, MirrorLanding) && MirrorGate == Gate;
        };
        if (Legal(Landing) || Tiles[Landing].Adjacent.ContainsByPredicate(Legal))
        {
            Deploy(MirrorLanding);
            if (Gate >= 0)
            {
                PortalArrival(*this, Gate, MirrorLanding, 3080);
                SpendPortal(Gate, 1);
            }
            Hand.MirroredAt = Tick;
        }
    }
    if (Index >= 0) Hand.Slots[Index] = {};
    else if (!Kind) Hand.MineCards.RemoveAll([Token](const FHandCard& C) { return C.Token == Token; });
    return {};
}

bool FBattle::CanTargetTroop(const FSpecialCard& Rule, const FHandCard& Troop) const
{
    if (Troop.IsSpecial())
    {
        if (!Rule.AnyTroop || !HandConfig.Specials.IsValidIndex(Troop.Special)) return false;
        const auto& Summon = HandConfig.Specials[Troop.Special];
        return Summon.Effect == ESpecialEffect::SummonNeutral && NeutralUnits.IsValidIndex(Summon.NeutralIndex);
    }
    if (!Troop.IsTroop() || !IsPlayerCard(Troop.Card)) return false;
    if (Rule.Effect == ESpecialEffect::ArrowTower)
    {
        const auto& Card = Cards[Troop.Card];
        const auto& Body = Card.Spec(Troop.Advanced() ? EUnitForm::Advanced : EUnitForm::Base);
        // property.xlsx job 2 is an assassin. Runtime reach omits the unit's own hex.
        return Card.JobId == 2 && Body.AttackRange(FMath::Min(4, Troop.Level)) > 0;
    }
    return (Rule.Effect != ESpecialEffect::Sacrifice || Troop.Level > 0) &&
        (!Troop.Advanced() || Rule.CanTargetAdvanced()) &&
        (Rule.TargetMask & (1 << (Cards[Troop.Card].Rank - 1)));
}

bool FBattle::CanMakeBuilding(const FHandCard& A, const FHandCard& B) const
{
    if (IsBuildingKit(A)) return CanTargetTroop(HandConfig.Specials[A.Special], B);
    return IsBuildingKit(B) && CanTargetTroop(HandConfig.Specials[B.Special], A);
}

FString FBattle::MergeCards(int32 Side, int32 From, int32 To)
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能合成");
    auto& Hand = Hands[Side];
    const int32 A = Hand.Index(From), B = Hand.Index(To);
    if (A < 0 || B < 0) return TEXT("请选择两张手牌");
    auto& Source = Hand.Slots[A];
    auto& Target = Hand.Slots[B];
    if (IsBuildingKit(Source) || IsBuildingKit(Target))
    {
        const bool KitFirst = IsBuildingKit(Source);
        const int32 Kit = KitFirst ? Source.Special : Target.Special;
        if (!CanMakeBuilding(Source, Target))
            return HandConfig.Specials[Kit].Effect == ESpecialEffect::ArrowTower
                ? TEXT("请选择攻击范围大于1的刺客兵牌") : TEXT("请选符合品阶的兵牌合成兵营");
        const auto Troop = KitFirst ? Target : Source;
        // A regular kit replaces its troop in either drag direction. Two specials need a troop slot.
        if (Troop.IsSpecial() && Hand.FreeSlot(HandConfig) < 0) return TEXT("兵牌已满，请先腾出一格");
        Source = {};
        Target = {};
        if (Troop.IsSpecial())
        {
            const int32 Card = PlayerCardCount + HandConfig.Specials[Troop.Special].NeutralIndex;
            RegisterNeutralUnits();
            GrantReward(Side, {INDEX_NONE, Card, HandRules::Breakthrough, Tick, true, Troop.Special}, B);
        }
        else
            GrantReward(Side, {INDEX_NONE, Troop.Card, Troop.Level, Tick, true, Kit}, KitFirst ? B : A);
        return {};
    }
    if (Source.IsBuilding() && Target.IsBuilding()) return TEXT("两张建筑卡不能合成");
    if (!Source.CanMerge(Target)) return TEXT("仅相同兵种的未突破手牌可合成");
    const int32 Sum = HandConfig.MergeSum(Source.Level, Target.Level, LegacyMergeOverflow());
    const int32 Refund = HandConfig.MergeRefund(Sum);
    const int32 Kit = Source.IsBuilding() ? Source.Special : Target.Special;
    Target = {Hand.NextToken++, Target.Card, HandConfig.MergeLevel(Sum), Tick, true, Kit, CreditGold(Side, Refund)};
    Source = {};
    return {};
}

TArray<FHandCard> FBattle::ChestOptions(int32 Side, int32 Token) const
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return {};
    const auto& Hand = Hands[Side];
    const auto* Chest = Hand.Find(Token);
    if (!Chest || !Chest->IsSpecial() || !HandConfig.Specials.IsValidIndex(Chest->Special) ||
        !HandConfig.Specials[Chest->Special].IsChoice() ||
        (!SpecialPool.Contains(Chest->Special) && !(GMUsed && Side == 0))) return {};

    // One entry per kind, independent of rarity, star odds and refill weights.
    TArray<FHandCard> Pool;
    Pool.Reserve(Deck[Side].Num() + SpecialPool.Num());
    for (int32 I : Deck[Side]) Pool.Add({INDEX_NONE, I});
    for (int32 I : SpecialPool)
        if (HandConfig.Specials[I].Effect != HandConfig.Specials[Chest->Special].Effect)
            Pool.Add({INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, I});
    if (Pool.Num() < HandRules::ChestChoices) return {};

    // Reopening, intervening draws and network latency must never reroll a deal. Only the choice is recorded.
    FRandomStream Stream(HashCombine(uint32(Hand.Random.GetInitialSeed()), uint32(Token)));
    for (int32 I = 0; I < HandRules::ChestChoices; ++I)
        Pool.Swap(I, BattleRandom::Range(Stream, I, Pool.Num() - 1));
    Pool.SetNum(HandRules::ChestChoices, EAllowShrinking::No);
    for (auto& C : Pool)
        if (C.IsTroop())
            C.Level = HandConfig.DrawLevel(Cards[C.Card].DrawTier(Side), BattleRandom::Range(Stream, 1, HandRules::Scale));
    return Pool;
}

FString FBattle::ChooseChest(int32 Side, int32 Token, int32 Choice, int32 CommandTick)
{
    const auto Options = ChestOptions(Side, Token);
    if (!Options.IsValidIndex(Choice)) return TEXT("宝箱或选项已失效");
    auto& Hand = Hands[Side];
    const int32 Source = Hand.Index(Token);
    auto& Play = Hand.LastSpecial;
    Play = {Tick, Source, Hand.Slots[Source].Special};
    // Market sends the one unselected index. The other two choices belong to the buyer.
    const bool Market = HandConfig.Specials[Play.Special].Effect == ESpecialEffect::Market;
    const int32 PreviousMirror = Hand.MirroredAt;
    const int32 Plays = SpecialPlays(Side);
    Hand.Slots[Source] = {};
    int32 Preferred = Source;
    for (int32 Pass = 0; Pass < Plays; ++Pass)
    {
        for (int32 I = 0; I < Options.Num(); ++I)
        {
            if (Market && I == Choice)
            {
                GrantReward(1 - Side, Options[I], INDEX_NONE, true);
                continue;
            }
            if (!Market && I != Choice) continue;
            const int32 Slot = GrantReward(Side, Options[I], Preferred, Market || Pass == 0);
            Preferred = INDEX_NONE;
            if (Slot >= 0) Play.Hits |= 1 << Slot;
            else if (Pass == 0) Play.Hits |= 1 << Source; // Guaranteed prize queued.
            else if (!Market && Pass == 1)
                Hand.MirroredAt = PreviousMirror;
        }
    }
    CollectPact(Side, Play.Special, CommandTick == INDEX_NONE ? Tick : CommandTick);
    return {};
}

FString FBattle::UseSpecial(int32 Side, int32 Token, int32 TargetToken, int32 CommandTick)
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能出牌");
    auto& Hand = Hands[Side];
    const int32 Source = Hand.Index(Token);
    if (Source < 0 || !Hand.Slots[Source].IsSpecial() ||
        !HandConfig.Specials.IsValidIndex(Hand.Slots[Source].Special) ||
        (!SpecialPool.Contains(Hand.Slots[Source].Special) && !(GMUsed && Side == 0)))
        return TEXT("该特殊牌不可用");
    const int32 Special = Hand.Slots[Source].Special;
    const auto& Rule = HandConfig.Specials[Special];
    if (Rule.IsChoice()) return TEXT("请先选择奖励");
    if (Rule.Tactic())
    {
        if (Rule.TargetsCell() || Rule.TargetsUnit() || Rule.UsesPair()) return TEXT("请先选择目标");
        return ApplyTactic(Side, Source, TargetToken ? TargetToken : INDEX_NONE, INDEX_NONE,
                           CommandTick == INDEX_NONE ? Tick : CommandTick);
    }
    // Resolve the deal token before spending the special. A stale target must never hit a replacement.
    TArray<int32, TInlineAllocator<HandRules::MaxCards>> Targets;
    if (TargetToken)
    {
        const int32 I = Hand.Index(TargetToken);
        if (!Rule.SelectsTroop() || Rule.BuildingKit() ||
            I < 0 || !CanTargetTroop(Rule, Hand.Slots[I])) return TEXT("目标无效，请重新选择兵牌");
        Targets.Add(I);
    }
    else if (Rule.TargetMask)
    {
        for (int32 I = 0; I < HandConfig.TotalCapacity(); ++I)
        {
            if (!CanTargetTroop(Rule, Hand.Slots[I])) continue;
            if (Rule.BuildingKit()) return TEXT("请先与高亮兵牌合成");
            if (!Rule.All) return TEXT("请选择高亮兵牌");
            Targets.Add(I);
        }
    }
    const bool NeedsSlot = Rule.Effect == ESpecialEffect::Summon ||
        (Rule.Effect == ESpecialEffect::Copy && !Targets.IsEmpty());
    if (NeedsSlot && Hand.FreeSlot(HandConfig) < 0) return TEXT("兵牌已满，请先腾出一格");
    auto& Play = Hand.LastSpecial;
    Play = {Tick, Source, Special};
    // A valid play consumes the card even if the deck or current hand has no eligible target.
    Hand.Slots[Source] = {};
    if (Rule.BuildingKit()) return TEXT("没有符合条件的兵牌，已丢弃") + Rule.Name;
    // Player orders run immediately before Step. Automatic plays already run inside that step.
    const int32 Start = CommandTick == INDEX_NONE ? Tick : CommandTick;
    if (Rule.Effect == ESpecialEffect::Bombard)
    {
        const FMageSource Owner{INDEX_NONE, Side, INDEX_NONE, INDEX_NONE, EUnitForm::Standard};
        if (!Tiles.ContainsByPredicate([](const FTile& T) { return T.Site != ESite::Castle; }))
            return TEXT("没有可轰炸的地块，特殊牌已丢弃");
        for (int32 N = SpecialPlays(Side); N > 0; --N)
            for (int32 I = 0; I < Rule.Shots; ++I)
            {
                const int32 Launch = Start + BattleTime::FromTenths(I);
                const int32 Cell = Launch == Tick ? PickBombardCell(Side) : INDEX_NONE;
                Meteors.Add({Owner, Cell, Launch, Launch + BattleTime::FromTenths(5), Rule.Damage});
            }
        Play.Hits = 1 << Source;
        CollectPact(Side, Special, Start);
        return {};
    }
    if (Rule.Effect == ESpecialEffect::Freeze)
    {
        const auto IsEnemy = [Side](const FSoldier& U) { return !U.OnTower() && U.Side == 1 - Side && U.HP > 0; };
        if (!Army.ContainsByPredicate(IsEnemy))
            return TEXT("战场上没有敌方士兵，特殊牌已丢弃");
        // Two simultaneous refreshes would cancel each other. Chain the second duration on the original targets.
        const int32 End = Start + Rule.FreezeTicks * SpecialPlays(Side);
        for (auto& U : Army)
        {
            if (!IsEnemy(U)) continue;
            auto& Ice = U.Frost;
            if (!Ice.Frozen(Start)) Ice.FrozenAt = Start;
            Ice.Until = FMath::Max(Ice.Until, End);
            Play.Hits = 1 << Source;
        }
        SnowStart = Start;
        SnowEnd = FMath::Max(SnowEnd, End);
        CollectPact(Side, Special, Start);
        return {};
    }
    TArray<int32, TInlineAllocator<DeckSize>> Choices;
    if (Rule.ResultRank)
    {
        for (int32 Id : Deck[Side])
            if (Cards[Id].Rank == Rule.ResultRank) Choices.Add(Id);
        if (Choices.IsEmpty()) return TEXT("出战卡组缺少对应品阶，特殊牌已丢弃");
    }
    auto Deal = [&](int32 Slot, int32 Card, int32 Level)
    {
        Hand.Slots[Slot] = {Hand.NextToken++, Card, Level, Tick, Rule.Effect == ESpecialEffect::Star};
        Play.Hits |= 1 << Slot;
    };
    auto Pick = [&](const auto& List) { return List[BattleRandom::Range(Hand.Random, 0, List.Num() - 1)]; };
    if (Rule.Effect != ESpecialEffect::Summon && Targets.IsEmpty())
        return TEXT("手中没有符合条件的兵牌，特殊牌已丢弃");
    // Only upgrades and the first reforge replace a target in place.
    auto Apply = [&](int32 Output, bool Repeat)
    {
        if (Rule.Effect == ESpecialEffect::Summon)
        {
            const int32 Card = Pick(Choices);
            Deal(Output, Card, HandConfig.DrawLevel(Cards[Card].DrawTier(Side), BattleRandom::Range(Hand.Random, 1, HandRules::Scale)));
            return true;
        }
        bool Applied = false;
        for (int32 I : Targets)
        {
            const auto& C = Hand.Slots[I];
            if (Rule.Effect == ESpecialEffect::Star)
            {
                if (C.Advanced()) continue;
                Deal(I, C.Card, HandConfig.MergeLevel(C.Level + 1));
            }
            else if (Rule.Effect == ESpecialEffect::Convert)
                Deal(Repeat ? Output : I, Pick(Choices), C.Level);
            else
            {
                Play.Source = I; // The copy travels from the chosen troop to a free troop slot.
                Deal(Output, C.Card, C.Level);
            }
            Applied = true;
        }
        return Applied;
    };
    Apply(NeedsSlot ? Hand.FreeSlot(HandConfig) : Source, false);
    const int32 PreviousMirror = Hand.MirroredAt;
    const int32 Plays = SpecialPlays(Side);
    for (int32 N = 1; N < Plays; ++N)
    {
        const int32 Output = NeedsSlot || Rule.Effect == ESpecialEffect::Convert ? Hand.FreeSlot(HandConfig) : Source;
        if (Output < 0 || !Apply(Output, true))
        {
            if (N == 1) Hand.MirroredAt = PreviousMirror;
            break;
        }
    }
    Hand.ResetIfFull(HandConfig, false);
    CollectPact(Side, Special, Start);
    return {};
}

void FBattle::PlayComputerHand(int32 Side)
{
    auto& Hand = Hands[Side];
    const int32 Troops = Hand.PoolCount(HandConfig, false);
    const bool TroopsFull = Troops == HandConfig.TroopCapacity;
    const bool SpecialsFull = Hand.FreeSlot(HandConfig, true) < 0;
    for (const auto& C : Hand.Slots)
    {
        if (!C.IsSpecial()) continue;
        const auto& Rule = HandConfig.Specials[C.Special];
        if (TroopsFull && (Rule.Effect == ESpecialEffect::Summon || Rule.Effect == ESpecialEffect::Copy)) continue;
        if (!TroopsFull && Rule.Effect == ESpecialEffect::SummonNeutral)
        {
            for (const auto& Kit : Hand.Slots)
                if (CanMakeBuilding(Kit, C)) return (void)MergeCards(Side, Kit.Token, C.Token);
        }
        // The shuffled first option gives every reward the same chance under automatic play.
        if (Rule.IsChoice()) return (void)ChooseChest(Side, C.Token, 0);
        if (Rule.Tactic())
        {
            if (AutoTactic(Side, C)) return;
            if (SpecialsFull) return (void)DiscardSpecial(Side, C.Token);
            continue;
        }
        if (Rule.SelectsTroop())
        {
            const FHandCard* Best = nullptr;
            int32 BestLevel = INDEX_NONE;
            for (const auto& T : Hand.Slots)
            {
                if ((TroopsFull && T.IsSpecial()) || !CanTargetTroop(Rule, T)) continue;
                const int32 Level = T.IsSpecial() ? HandRules::Breakthrough : T.Level;
                if (Level <= BestLevel) continue;
                Best = &T;
                BestLevel = Level;
            }
            if (Best)
            {
                if (IsBuildingKit(C)) return (void)MergeCards(Side, C.Token, Best->Token);
                return (void)UseSpecial(Side, C.Token, Best->Token);
            }
            if (!SpecialsFull || (TroopsFull && Rule.BuildingKit())) continue;
        }
        return (void)UseSpecial(Side, C.Token);
    }
    auto BestCell = [&](int32 Token, bool Mine = false)
    {
        int32 Best = INDEX_NONE, Score = MAX_int32;
        for (int32 I = 0; I < Tiles.Num(); ++I)
        {
            if (!CanDrop(Side, Token, I)) continue;
            // Keep mines behind the lines and reinforce the front closest to the opposing castle.
            const int32 Cost = Mine
                ? Distance(I, Castle[Side]) * 10 - Distance(I, Castle[1 - Side])
                : Distance(I, Castle[1 - Side]) * 6 + Tiles[I].Count[Side];
            if (Cost < Score) { Score = Cost; Best = I; }
        }
        return Best;
    };
    // A pending note records the very next deployment. Choose the most advantageous level
    // before merging troops away or waiting for the usual reserve of two cards.
    if (RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R) { return R.Side == Side && R.PendingNote(); }))
    {
        int32 Pick = INDEX_NONE, At = INDEX_NONE, Score = MIN_int32;
        for (const auto& C : Hand.Slots)
        {
            if (!C.IsTroop() || Gold[Side] < HandCost(Side, C.Token)) continue;
            const int32 Cell = BestCell(C.Token);
            if (Cell < 0) continue;
            int32 Gain = -Cards[C.Card].Rank;
            for (const auto& U : Army)
                if (U.Side != NeutralSide && !U.OnTower() && U.HP > 0 && FieldLevel(U) == C.Level)
                    Gain += (U.Side == Side ? -1 : 1) * Cards[U.Card].Rank;
            if (Gain > Score) { Pick = C.Token; At = Cell; Score = Gain; }
        }
        if (Pick >= 0) return (void)PlayCard(Side, Pick, At);
    }
    for (const auto& C : Hand.Slots)
    {
        if (!C.IsBuilding()) continue;
        for (const auto& Troop : Hand.Slots)
            if (Troop.CanMerge(C)) return (void)MergeCards(Side, Troop.Token, C.Token);
        if (Gold[Side] < HandCost(Side, C.Token)) continue;
        const int32 Cell = BestCell(C.Token);
        if (Cell >= 0) return (void)PlayCard(Side, C.Token, Cell);
    }
    // Prioritize the first two, then spend spare gold or build when the regular hand is full.
    if (Hand.Mines())
    {
        const int32 Built = BuiltMines(Side);
        const int32 Price = MineBuildPrice(Side, Built);
        if (Gold[Side] >= Price && (!Built || TroopsFull ||
            (Population(Side) > 0 && (Built < 2 || Gold[Side] >= Price + HandConfig.Cost[0]))))
        {
            const int32 Token = Hand.MineCards[0].Token;
            const int32 Cell = BestCell(Token, true);
            if (Cell >= 0) return (void)PlayCard(Side, Token, Cell);
        }
    }
    for (const auto& A : Hand.Slots)
        for (const auto& B : Hand.Slots)
            if (A.CanMerge(B))
                return (void)MergeCards(Side, A.Token, B.Token);

    // Spend spare gold on the deployed towers, using the same build and upgrade checks as a player.
    if (Population(Side) > 0 && Troops <= 2)
    {
        const int32 Reserve = FMath::Max(HandConfig.Cost[0], HandConfig.Cost[1]);
        for (int32 Kind : TowerSets[Side].Kinds)
        {
            if (!Kind) continue;
            const int32 Token = HandRules::TowerToken(Kind);
            const auto Status = TowerStatus(Side, Kind);
            if (Status.UpgradeCell == INDEX_NONE)
            {
                if (!Status.CanBuild() || Gold[Side] < HandCost(Side, Token) + Reserve) continue;
                const int32 Cell = BestCell(Token);
                if (Cell >= 0) return (void)PlayCard(Side, Token, Cell);
            }
            else
            {
                const auto& T = Tiles[Status.UpgradeCell];
                const int32 Branch = T.Level == 3 ? Side + 1 : 0;
                const int32 Next = NextTower(T.Tower, Branch);
                if (Next >= 0 && Gold[Side] >= Reserve + Towers[Next]->GetIntegerField(TEXT("price")))
                    return (void)Upgrade(Side, Status.UpgradeCell, Branch);
            }
        }
    }
    // Keep two options for the next draw only while the front is manned.
    if (Population(Side) > 0 && !TroopsFull && Troops <= 2 && Tick < BattleTime::Limit - 10 * BattleTime::Hz)
        return;
    const FHandCard* Best = nullptr;
    int32 BestAt = INDEX_NONE;
    for (const auto& C : Hand.Slots)
    {
        if (!C.IsTroop() || (Best && C.Level <= Best->Level) || Gold[Side] < HandCost(Side, C.Token)) continue;
        const int32 Cell = BestCell(C.Token);
        if (Cell < 0) continue;
        Best = &C;
        BestAt = Cell;
    }
    if (Best) PlayCard(Side, Best->Token, BestAt);
}
}
