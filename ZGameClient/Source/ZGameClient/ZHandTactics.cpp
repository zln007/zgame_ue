#include "ZBattle.h"

namespace ZGame
{
// Mobilize and Hourglass affect completed card-built camps, including neutral summons.
static bool CanBoostCamp(const FBattle& Game, const FTile& T, int32 Side)
{
    return T.Side == Side && T.TemporaryCamp() && !T.CastleCamp() && T.HP > 0 && !Game.CampBuilding(T);
}

// Use the normal rarity curve when a card explicitly draws troops, without a mine/special roll.
int32 FBattle::RollTroop(int32 Side)
{
    auto& Stream = Hands[Side].Random;
    const auto Odds = HandOdds(Side);
    int32 Rank = CommonRank;
    if (Odds.LegacyTotal)
    {
        int32 Pick = BattleRandom::Range(Stream, 1, Odds.LegacyTotal);
        while (Rank < LegendaryRank && (Pick -= Odds.Rates[Rank - 1]) > 0) ++Rank;
    }
    else
    {
        for (int32 R = LegendaryRank; R > CommonRank; --R)
        {
            const int32 Chance = Odds.Rates[R - 1];
            if (Chance && BattleRandom::Index(Stream, 100) < Chance)
            {
                Rank = R;
                break;
            }
        }
    }
    TArray<int32, TInlineAllocator<DeckSize>> Choices;
    for (int32 Id : Deck[Side])
        if (Cards[Id].Rank == Rank) Choices.Add(Id);
    return Choices[BattleRandom::Index(Stream, Choices.Num())];
}

int32 FBattle::GrantReward(int32 Side, FHandCard Item, int32 Preferred, bool QueueOverflow)
{
    auto& Hand = Hands[Side];
    const int32 Slot = Hand.FreeSlot(HandConfig, Item.IsSpecial(), Preferred);
    if (Slot < 0)
    {
        if (QueueOverflow) Hand.Gifts.Add(Item);
        return INDEX_NONE;
    }
    Item.Token = Hand.NextToken++;
    // A queued prize can find a slot either before or after its wheel comes to rest.
    Item.ArrivalTick = FMath::Max(Tick, Item.ArrivalTick);
    Hand.Slots[Slot] = Item;
    Hand.ResetIfFull(HandConfig, Item.IsSpecial());
    return Slot;
}

int32 FBattle::CreditGold(int32 Side, int32 Amount)
{
    auto& Hand = Hands[Side];
    if (HandMode && Hand.Debt > 0)
    {
        // Carry half a coin across separate income sources, including odd-valued mines.
        const int32 Total = Amount + Hand.HalfGold;
        const int32 Repay = FMath::Min(Hand.Debt, Total / 2);
        Hand.Debt -= Repay;
        Hand.HalfGold = Hand.Debt > 0 ? Total % 2 : 0;
        Amount -= Repay;
    }
    Gold[Side] += Amount;
    return Amount;
}

int32 FBattle::SpecialPlays(int32 Side, bool CanMirror)
{
    auto& Hand = Hands[Side];
    const bool Bonus = Hand.Doubles > 0;
    if (Bonus) --Hand.Doubles;
    const bool Mirror = CanMirror && RollMirror(Side);
    if (Mirror) Hand.MirroredAt = Tick;
    return 1 + int32(Bonus) + int32(Mirror);
}

FString FBattle::DiscardSpecial(int32 Side, int32 Token)
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能弃牌");
    auto& Hand = Hands[Side];
    const int32 Slot = Hand.Index(Token);
    if (Slot < 0 || !Hand.Slots[Slot].IsSpecial() || !HandConfig.Specials[Hand.Slots[Slot].Special].Tactic())
        return TEXT("该特殊牌不可用");
    Hand.LastSpecial = {Tick, Slot, Hand.Slots[Slot].Special};
    Hand.Slots[Slot] = {};
    return TEXT("特殊牌已丢弃");
}

FString FBattle::AimSpecial(int32 Side, int32 Token, int32 Target, int32 Other, int32 CommandTick)
{
    if (!HandMode || Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前不能出牌");
    const auto& Hand = Hands[Side];
    const int32 Slot = Hand.Index(Token);
    if (Slot < 0 || !Hand.Slots[Slot].IsSpecial()) return TEXT("该特殊牌不可用");
    const int32 Index = Hand.Slots[Slot].Special;
    if (!HandConfig.Specials.IsValidIndex(Index) || (!SpecialPool.Contains(Index) && !(GMUsed && Side == 0)))
        return TEXT("该特殊牌不可用");
    const auto& Rule = HandConfig.Specials[Index];
    if ((!Rule.TargetsUnit() && !Rule.TargetsCell() && !Rule.UsesPair()) ||
        Rule.UsesPair() != (Other != INDEX_NONE) || Target < 0)
        return TEXT("请重新选择目标");
    return ApplyTactic(Side, Slot, Target, Other, CommandTick == INDEX_NONE ? Tick : CommandTick);
}

FString FBattle::ApplyTactic(int32 Side, int32 Source, int32 Target, int32 Other, int32 Start)
{
    using E = ESpecialEffect;
    auto& Hand = Hands[Side];
    const int32 Index = Hand.Slots[Source].Special;
    const auto& Rule = HandConfig.Specials[Index];
    const E Effect = Rule.Effect;
    const int32 A = Rule.Params[0], B = Rule.Params[1], C = Rule.Params[2];
    const int32 First = Rule.SelectsTroop() ? Hand.Index(Target) : INDEX_NONE;
    const int32 Second = Effect == E::Swap ? Hand.Index(Other) : INDEX_NONE;
    const auto* Unit = Rule.TargetsUnit() ? Soldier(Target) : nullptr;
    // Validate every target before consuming the source or advancing either random stream.
    if (Rule.SelectsTroop() && (First < 0 || !CanTargetTroop(Rule, Hand.Slots[First])))
    {
        if (Target == INDEX_NONE)
        {
            for (const auto& Slot : Hand.Slots)
                if (CanTargetTroop(Rule, Slot)) return TEXT("请先选择兵牌");
            return DiscardSpecial(Side, Hand.Slots[Source].Token);
        }
        return TEXT("兵牌已失效");
    }
    if (Effect == E::Swap && (Second < 0 || First == Second || !CanTargetTroop(Rule, Hand.Slots[Second])))
        return TEXT("请选择两张不同的未突破兵牌");
    if (Effect == E::LegacyLifeLink && (!Unit || !CanLinkLegacy(*Unit, Other))) return TEXT("请选择同格敌我士兵各一名");
    FLinkCandidates Pool;
    if (Effect == E::LifeLink)
    {
        Pool = LinkCandidates(Target);
        if (!Pool.Valid()) return TEXT("请选择敌我双方都有可连接士兵的格子");
    }
    else if (Rule.RuleCard() && Rule.TargetsCell() && !CanRuleCell(Side, Rule, Target, Other))
        return TEXT("请选择高亮的合法地块");
    if ((Effect == E::DeathNote || Effect == E::SpellPact) && RuleEffects.ContainsByPredicate([&](const FHandRuleEffect& R)
        { return R.Side == Side && R.Effect == Effect && (R.PendingNote() || (R.End > Start && Effect == E::SpellPact)); }))
        return TEXT("已有同名效果等待触发");
    if (Rule.TargetsUnit() && (!Unit || !CanAimUnit(Side, Effect, *Unit))) return TEXT("目标士兵已失效");
    if (Rule.TargetsCell() && !Tiles.IsValidIndex(Target)) return TEXT("请选择战场格子");
    if (Effect == E::MoveSite && !CanMoveSite(Side, Target, Other)) return TEXT("请选择己方建筑和合法空地");
    if (Effect == E::Decoy && (Tiles[Target].Site != ESite::Empty || Tiles[Target].Terrain ||
        Tiles[Target].Occupied() ||
        HandZones.ContainsByPredicate([&](const FHandZone& Z) { return Z.Cell == Target && Z.Effect == E::Decoy; })))
        return TEXT("木偶需要无人空地");
    if (Effect == E::SummonNeutral && !CanSummonNeutral(Side, Rule, Target))
        return TEXT("请选择己方半场的无建筑地块");
    if (!Rule.TargetsUnit() && !Rule.TargetsCell() && !Rule.SelectsTroop() && Target != INDEX_NONE)
        return TEXT("这张牌不需要目标");
    if (Effect == E::LegacyHeavyArmor && Hand.LegacyArmyDefense >= B)
        return TEXT("全军防御已达上限，可弃牌");

    const auto Rally = [&](const FSoldier& U) { return U.Side == Side && U.HP > 0 && U.HP * 100 < MaxHP(U) * A; };
    const auto Camp = [this, Side](const FTile& T) { return CanBoostCamp(*this, T, Side); };
    TArray<int32, TInlineAllocator<HandRules::MaxCards>> Troops;
    for (int32 I = 0; I < HandConfig.TroopCapacity; ++I)
        if (Hand.Slots[I].IsTroop() && I != First && (Effect != E::Sacrifice || !Hand.Slots[I].Advanced()))
            Troops.Add(I);
    if (Effect == E::Sacrifice && Troops.IsEmpty()) return TEXT("需要另一张未突破兵牌接收星级");
    if (Effect == E::InvertStars && !Troops.ContainsByPredicate([&](int32 I)
        { return !Hand.Slots[I].Advanced() && Hand.Slots[I].Level != 2; }))
        return TEXT("没有可翻转的兵牌");
    if ((Effect == E::Shuffle && Troops.IsEmpty()) ||
        (Effect == E::LastStand && !Army.ContainsByPredicate(Rally)) ||
        ((Effect == E::Mobilize || Effect == E::RefreshBuildings) && !Tiles.ContainsByPredicate(Camp)) ||
        (Effect == E::Return && !ReturnFallen(Side, Rule, Start, true)))
        return DiscardSpecial(Side, Hand.Slots[Source].Token);

    // Resolve while the targets and their reservations are current. No move means
    // no charge, mirror roll or double spent, even if the last target just left.
    if (Rule.TeleportsHome() && !TeleportHome(Side, Target, Rule.FriendlyArea(), Start))
        return Effect == E::WhiteHole ? TEXT("范围内没有可传回的我军") : TEXT("范围内没有可传回的敌军");

    const bool NoMirror = Hand.Slots[Source].NoMirror;
    auto& Play = Hand.LastSpecial;
    Play = {Tick, Source, Index, 1 << Source};
    Hand.Slots[Source] = {};
    CollectPact(Side, Index, Start);
    if (Effect == E::Double)
    {
        ++Hand.Doubles;
        if (RollMirror(Side)) { ++Hand.Doubles; Hand.MirroredAt = Tick; }
        return {};
    }
    const int32 Plays = SpecialPlays(Side, Effect != E::Wild && !NoMirror);
    auto& Stream = Hand.Random;
    int32 Preferred = Source;
    auto Grant = [&](FHandCard Item)
    {
        const int32 At = GrantReward(Side, Item, Preferred, true);
        Preferred = INDEX_NONE;
        if (At >= 0) Play.Hits |= 1 << At;
    };
    auto DrawTroops = [&](int32 Count)
    {
        for (int32 N = 0; N < Count; ++N)
        {
            const int32 Card = RollTroop(Side);
            Grant({INDEX_NONE, Card, HandConfig.DrawLevel(Cards[Card].DrawTier(Side), BattleRandom::Range(Stream, 1, HandRules::Scale))});
        }
    };
    auto Replace = [&](int32 Slot, int32 Card, int32 Level, int32 Refund = 0)
    {
        Hand.Slots[Slot] = {Hand.NextToken++, Card, Level, Tick, true, INDEX_NONE, Refund};
        Play.Hits |= 1 << Slot;
    };
    // A swap, move or teleport has already displaced its targets. Choose fresh targets for repeats.
    if (Rule.RuleCard() || Rule.UsesPair() || Rule.TeleportsHome())
        for (int32 N = 1; N < Plays; ++N)
        {
            FHandCard Repeat{INDEX_NONE, INDEX_NONE, 0, 0, false, Index};
            Repeat.NoMirror = Rule.RuleCard();
            Grant(Repeat);
        }
    switch (Effect)
    {
    case E::ChangeTerrain:
    {
        const auto Cells = TerrainTargets(Target, A);
        // Neutral ground cannot pay a bounty, even if the flag was claimed earlier.
        RuleEffects.RemoveAll([&](const FHandRuleEffect& R)
            { return R.Effect == E::BountyFlag && Cells.Contains(R.First); });
        for (int32 Cell : Cells)
        {
            auto& T = Tiles[Cell];
            T.Terrain = A;
            T.TerrainCastTick = Start;
            T.TerrainCastCenter = Target;
            // Alternate plain ice and crystal clusters without drawing from the battle RNG.
            T.Variant = A == 104 ? (Cell + Cell / Cols) % 2 : 0;
            T.Side = T.Marker = INDEX_NONE;
            T.Ruin = T.CampExpired = false;
            // Keep reservations and positions intact. A repaint is not a new mortar-fire entry.
            for (int32 Id : T.Occupants)
                if (Army[Id].HP > 0) SyncTerrain(Army[Id], false);
        }
        break;
    }
    case E::DeathNote:
        RuleEffects.Add({Effect, Side, INDEX_NONE, INDEX_NONE, INDEX_NONE, A * BattleTime::Hz});
        break;
    case E::InvertStars:
        for (int32 I : Troops)
        {
            const auto& Item = Hand.Slots[I];
            if (!Item.Advanced() && Item.Level != 2)
                Replace(I, Item.Card, 4 - Item.Level);
        }
        break;
    case E::LifeLink:
    {
        const auto Pick = [&](int32 Team)
        {
            const auto& Options = Pool.Indices[Team];
            return Army[Options[BattleRandom::Index(Stream, Options.Num())]].Serial;
        };
        const int32 Ally = Pick(Side);
        const int32 Enemy = Pick(1 - Side);
        RuleEffects.Add({Effect, Side, MAX_int32, Ally, Enemy, A});
        break;
    }
    case E::SpellPact:
    case E::Underdog:
    case E::Lockdown:
    case E::BountyFlag:
    case E::LegacyLifeLink:
    case E::FormationSwap:
    {
        const int32 Duration = A * BattleTime::Hz;
        const int32 Value = Effect == E::FormationSwap && !LegacyRuleTargets() ? Duration : B;
        RuleEffects.Add({Effect, Side, Start + Duration, Target, Other, Value});
        break;
    }
    case E::SummonNeutral:
        // Each copy has its own lifetime. A full landing can spill over to a legal neighbor.
        for (int32 N = 0; N < Plays; ++N)
        {
            int32 Cell = Target;
            if (!CanSummonNeutral(Side, Rule, Cell))
            {
                const int32* Next = Tiles[Target].Adjacent.FindByPredicate(
                    [&](int32 At) { return CanSummonNeutral(Side, Rule, At); });
                if (!Next) break;
                Cell = *Next;
            }
            Place(NeutralSide, Cell, PlayerCardCount + Rule.NeutralIndex, INDEX_NONE, EUnitForm::Advanced, 4);
            Army.Last().ExpiresAt = Start + B * BattleTime::Hz;
            if (NeutralUnits[Rule.NeutralIndex].Judgment.Enabled()) Army.Last().AI.Born = Start;
        }
        break;
    case E::BlackHole:
    case E::WhiteHole:
        break; // Already moved above.
    case E::Swap:
    {
        const auto X = Hand.Slots[First], Y = Hand.Slots[Second];
        Replace(First, X.Card, Y.Level);
        Replace(Second, Y.Card, X.Level);
        break;
    }
    case E::Alchemy:
    {
        const auto Original = Hand.Slots[First];
        TArray<int32, TInlineAllocator<DeckSize>> Choices;
        for (int32 Id : Deck[Side]) if (Id != Original.Card) Choices.Add(Id);
        const int32 Level = HandConfig.MergeLevel(Original.Level + A);
        Replace(First, Choices[BattleRandom::Index(Stream, Choices.Num())], Level);
        for (int32 N = 1; N < Plays; ++N)
            Grant({INDEX_NONE, Choices[BattleRandom::Index(Stream, Choices.Num())], Level});
        break;
    }
    case E::Pawn:
    {
        const auto& Item = Hand.Slots[First];
        CreditGold(Side, (HandConfig.Cost[Cards[Item.Card].Rank - 1] + A * FMath::Min(4, Item.Level)) * Plays);
        Hand.Slots[First] = {};
        break;
    }
    case E::AllIn:
    {
        const int32 Sold = Hand.Count();
        for (auto& Item : Hand.Slots) Item = {};
        CreditGold(Side, Sold * A * Plays);
        DrawTroops(B * Plays);
        break;
    }
    case E::Learn:
    case E::Recall:
    {
        const int32 Level = Effect == E::Learn ? A :
            (Unit->Form == EUnitForm::Advanced ? HandRules::Breakthrough : Unit->Stars(Cards[Unit->Card]));
        const int32 Card = Unit->Card;
        if (Effect == E::Recall)
        {
            // Recall is not a death. Release pending corpse claims and both movement reservations.
            for (auto& F : Fallen) if (F.ReservedBy == Target) F.ReservedBy = INDEX_NONE;
            PendingRevives.Remove(Target);
            BreakLink(*Unit);
            Army.RemoveAt(int32(Unit - Army.GetData()), 1, EAllowShrinking::No);
            IndexArmy();
        }
        for (int32 N = 0; N < Plays; ++N) Grant({INDEX_NONE, Card, Level});
        break;
    }
    case E::MoveSite:
        MoveSite(Target, Other);
        break;
    case E::EmptyHand:
        DrawTroops((Hand.Count() == 0 ? A : 1) * Plays);
        break;
    case E::Dice:
    {
        const auto Item = Hand.Slots[First];
        int32 Level = Item.Level;
        for (int32 N = 0; N < Plays && Level < HandRules::Breakthrough; ++N)
            Level = BattleRandom::Range(Stream, 1, 100) <= A ? HandConfig.MergeLevel(Level + B) : FMath::Max(0, Level - C);
        Replace(First, Item.Card, Level);
        break;
    }
    case E::Shuffle:
        for (int32 N = 0; N < Plays; ++N)
            for (int32 I : Troops) Replace(I, RollTroop(Side), Hand.Slots[I].Level);
        break;
    case E::Sacrifice:
    {
        const int32 Stars = FMath::Min(4, Hand.Slots[First].Level) * Plays;
        Hand.Slots[First] = {};
        for (int32 N = 0; N < Stars && !Troops.IsEmpty(); ++N)
        {
            const int32 Pick = BattleRandom::Index(Stream, Troops.Num()), I = Troops[Pick];
            const auto Item = Hand.Slots[I];
            Replace(I, Item.Card, HandConfig.MergeLevel(Item.Level + 1));
            if (Hand.Slots[I].Advanced()) Troops.RemoveAtSwap(Pick);
        }
        break;
    }
    case E::Wild:
    {
        const auto Item = Hand.Slots[First];
        int32 Level = Item.Level, Refund = 0;
        for (int32 N = 0; N < Plays && Level < HandRules::Breakthrough; ++N)
        {
            const int32 Sum = HandConfig.MergeSum(Level, A, LegacyMergeOverflow());
            Level = HandConfig.MergeLevel(Sum);
            Refund += HandConfig.MergeRefund(Sum);
        }
        Replace(First, Item.Card, Level, CreditGold(Side, Refund));
        break;
    }
    case E::Loan:
        Gold[Side] += A * Plays;
        Hand.Debt += B * Plays;
        break;
    case E::LegacyHeavyArmor:
        Hand.LegacyArmyDefense = FMath::Min(B, Hand.LegacyArmyDefense + A * Plays);
        break;
    case E::GoldRush:
        Hand.GoldRushEnd = FMath::Max(Hand.GoldRushEnd, Start) + A * BattleTime::Hz * Plays;
        break;
    case E::Fortune:
        Hand.FortuneEnd = FMath::Max(Hand.FortuneEnd, Start) + A * BattleTime::Hz * Plays;
        break;
    case E::FreePlay:
        Hand.FreeCount = (Hand.FreeTroop(Start) ? Hand.FreeCount : 0) + A * Plays;
        Hand.FreeEnd = Start + B * BattleTime::Hz;
        break;
    case E::Gust:
        for (int32 N = 0; N < Plays; ++N) PushEnemies(Side, Target);
        break;
    case E::Decoy:
        HandZones.Add({Effect, Side, Target, Start, Start + A * BattleTime::Hz * Plays, B});
        break;
    case E::LastStand:
        for (auto& U : Army)
            if (Rally(U))
            {
                U.RallyEnd = FMath::Max(Start, U.RallyEnd) + B * BattleTime::Hz * Plays;
                U.RallyPercent = C;
                if (!U.OnTower()) U.ShieldUntil = FMath::Max(U.ShieldUntil, U.RallyEnd);
            }
        break;
    case E::Wheel:
    {
        const int32 ShowAt = Hand.WheelSpins.IsEmpty() ? Tick :
            FMath::Max(Tick, Hand.WheelSpins.Last().Start + FWheelSpin::Duration);
        auto& Spin = Hand.WheelSpins.AddDefaulted_GetRef();
        Spin.Start = ShowAt;
        Spin.Source = Source;
        Spin.Special = Index;
        for (int32 N = 0; N < Plays; ++N)
        {
            // Record the actual roll once. Rendering must never advance the hand's random stream.
            auto& Result = Spin.Results.AddDefaulted_GetRef();
            Result.Prize = EWheelPrize(BattleRandom::Index(Stream, int32(EWheelPrize::Count)));
            auto Award = [&](FHandCard Item)
            {
                Item.ArrivalTick = Spin.RevealTick(N);
                Result.Cards.Add(Item);
                if (Item.IsMine()) Hand.AddMine(Item.ArrivalTick);
                else Grant(Item);
            };
            switch (Result.Prize)
            {
            case EWheelPrize::Gold:
                Result.Value = CreditGold(Side, A);
                break;
            case EWheelPrize::Breakthrough:
            {
                const int32 Card = RollTroop(Side);
                Result.Value = Card;
                Award({INDEX_NONE, Card, HandRules::Breakthrough});
                break;
            }
            case EWheelPrize::Specials:
                Result.Value = B;
                for (int32 J = 0; J < B; ++J)
                {
                    const int32 Special = SpecialPool.IsEmpty() ? BattleRandom::Index(Stream, HandConfig.Specials.Num()) :
                        SpecialPool[BattleRandom::Index(Stream, SpecialPool.Num())];
                    Award({INDEX_NONE, INDEX_NONE, 0, INDEX_NONE, false, Special});
                }
                break;
            case EWheelPrize::Mines:
                // Special rewards can exceed the timed supply cap, even on repeated spins.
                Result.Value = C;
                for (int32 J = 0; J < C; ++J) Award({INDEX_NONE, FHandCard::MineId});
                break;
            case EWheelPrize::Count:
                checkNoEntry();
                break;
            }
        }
        break;
    }
    case E::Return:
    {
        // A casualty can only be consumed once. Chain the extra lifetime just like a repeated freeze.
        auto Extended = Rule;
        Extended.Params[2] *= Plays;
        ReturnFallen(Side, Extended, Start, false);
        break;
    }
    case E::Mobilize:
        for (int32 I = 0; I < Tiles.Num(); ++I)
            if (Camp(Tiles[I]))
                for (int32 N = 0; N < A * Plays; ++N) Spawn(I, true);
        break;
    case E::RefreshBuildings:
        for (auto& T : Tiles)
        {
            if (!Camp(T)) continue;
            const auto& Spec = Cards[T.Card].Spec(T.CampForm());
            // Restore a full lifetime without shortening an earlier bonus. Each repeat adds one more.
            T.CampRefreshedUntil = FMath::Max(CampEnd(T, Spec), Start + Spec.CampDuration)
                                  + (Plays - 1) * Spec.CampDuration;
        }
        break;
    case E::Totem:
        HandZones.Add({Effect, Side, Target, Start, Start + B * BattleTime::Hz * Plays, A});
        break;
    default:
        checkNoEntry();
        break;
    }
    return {};
}

// Select targets from the same legal set as the HUD, including off-deck soldiers.
bool FBattle::AutoTactic(int32 Side, const FHandCard& C)
{
    using E = ESpecialEffect;
    const auto& Hand = Hands[Side];
    const auto& Rule = HandConfig.Specials[C.Special];
    const int32 Token = C.Token;
    const auto Effect = Rule.Effect;
    const bool Full = Hand.FreeSlot(HandConfig, true) < 0;
    if (Rule.RuleCard()) return AutoRuleCard(Side, C, Full);
    if (Effect == E::LegacyHeavyArmor && Hand.LegacyArmyDefense >= Rule.Params[1])
    {
        DiscardSpecial(Side, Token);
        return true;
    }
    if (Rule.SelectsTroop())
    {
        const FHandCard *First = nullptr, *Second = nullptr;
        const bool Cheap = Effect == E::Pawn || Effect == E::Sacrifice || Effect == E::Alchemy;
        for (const auto& Slot : Hand.Slots)
        {
            if (!CanTargetTroop(Rule, Slot)) continue;
            if (!First || (Cheap ? Cards[Slot.Card].Rank < Cards[First->Card].Rank : Slot.Level > First->Level))
                First = &Slot;
        }
        if (!First) return false;
        if (Effect == E::Swap || Effect == E::Sacrifice)
        {
            for (const auto& Slot : Hand.Slots)
                if (Slot.IsTroop() && !Slot.Advanced() && Slot.Token != First->Token &&
                    (!Second || Cards[Slot.Card].Rank > Cards[Second->Card].Rank)) Second = &Slot;
            if (!Second) return false;
            if (Effect == E::Swap)
            {
                if (!Full && (First->Level == Second->Level || Cards[First->Card].Rank >= Cards[Second->Card].Rank))
                    return false;
                return AimSpecial(Side, Token, First->Token, Second->Token).IsEmpty();
            }
        }
        return UseSpecial(Side, Token, First->Token).IsEmpty();
    }
    if (Effect == E::SummonNeutral)
    {
        int32 Best = INDEX_NONE, Score = 0;
        for (int32 Cell = 0; Cell < Tiles.Num(); ++Cell)
        {
            if (!CanSummonNeutral(Side, Rule, Cell)) continue;
            const auto& Judge = NeutralUnits[Rule.NeutralIndex].Judgment;
            if (Judge.Enabled())
            {
                if (!Judge.ReplayGap)
                {
                    const auto Pair = JudgmentExtremes(Cell, Judge);
                    if (!Pair.Key || !Pair.Value || Pair.Key->Side != Side) continue;
                    // Prefer taking health from the enemy. Same-army exchanges are legal too.
                    const int32 Priority = Pair.Value->Side == Side ? 1 : 2;
                    if (Priority > Score) { Best = Cell; Score = Priority; }
                    continue;
                }
                // Historical automatic placement is part of the recorded simulation.
                FFixed Ally = 1, Foe = 0;
                for (const auto& U : Army)
                {
                    if (U.Side == NeutralSide || U.HP <= 0 || U.Invincible(Tick) || U.BlocksHeal(Tick) ||
                        Distance(U.Cell, Cell) > Judge.Radius) continue;
                    if (U.Side == Side) Ally = FMath::Min(Ally, U.HP / MaxHP(U));
                    else Foe = FMath::Max(Foe, U.HP / MaxHP(U));
                }
                const int32 Gain = int32((Foe - Ally).Raw());
                if (Gain >= FFixed::Percent(Judge.ReplayGap).Raw() && Gain > Score) { Best = Cell; Score = Gain; }
                continue;
            }
            int32 Value = Distance(Cell, Castle[Side]) - Distance(Cell, Castle[1 - Side]);
            for (const auto& U : Army)
                if (U.Side != NeutralSide && U.HP > 0 && !U.Invincible(Tick))
                    Value += (U.Side == Side ? -1 : 1) * FMath::Max(0, 3 - Distance(Cell, U.Cell));
            if (Best < 0 || Value > Score) { Best = Cell; Score = Value; }
        }
        return Best >= 0 && AimSpecial(Side, Token, Best).IsEmpty();
    }
    if (Rule.TeleportsHome())
    {
        // Aim at the whole cluster, including an empty center between groups.
        // Recall wounded allies, or drive the most advanced enemies back.
        TArray<int32> Scores;
        Scores.SetNumZeroed(Tiles.Num());
        for (const auto& U : Army)
        {
            if (U.OnTower() || U.HP <= 0 || U.Side == NeutralSide || (U.Side == Side) != Rule.FriendlyArea()) continue;
            const int32 D = Distance(U.Cell, Castle[U.Side]);
            if (D <= 1 || (Rule.FriendlyArea() && U.HP > MaxHP(U) * FFixed::Percent(35))) continue;
            Scores[U.Cell] += D;
            for (int32 N : Tiles[U.Cell].Adjacent) Scores[N] += D;
        }
        int32 Best = INDEX_NONE;
        for (int32 I = 0; I < Scores.Num(); ++I)
            if (Scores[I] && (Best < 0 || Scores[I] > Scores[Best])) Best = I;
        return Best >= 0 && AimSpecial(Side, Token, Best).IsEmpty();
    }
    if (Rule.TargetsUnit() || Effect == E::Gust || Effect == E::Totem || Effect == E::Decoy)
    {
        const FSoldier* Best = nullptr;
        for (const auto& U : Army)
        {
            if (U.HP <= 0 || U.Side == NeutralSide || (Rule.TargetsUnit() ? !CanAimUnit(Side, Effect, U) :
                (Effect == E::Totem) != (U.Side == Side))) continue;
            if (U.OnTower()) continue;
            if ((Effect == E::Recall || Effect == E::Totem) && U.HP >= MaxHP(U) * FFixed::Percent(80)) continue;
            if (!Best || U.HP / MaxHP(U) < Best->HP / MaxHP(*Best)) Best = &U;
        }
        if (!Best) return false;
        if (Effect == E::Decoy)
        {
            for (int32 At : Tiles[Best->Cell].Adjacent)
                if (AimSpecial(Side, Token, At).IsEmpty()) return true;
            return false;
        }
        return AimSpecial(Side, Token, Rule.TargetsUnit() ? Best->Serial : Best->Cell).IsEmpty();
    }
    if (Effect == E::MoveSite)
    {
        for (int32 I = 0; I < Tiles.Num(); ++I)
        {
            if (!CanMoveSite(Side, I, INDEX_NONE)) continue;
            const int32 Goal = Castle[Tiles[I].Site == ESite::Mine ? Side : 1 - Side];
            int32 Best = I;
            for (int32 At = 0; At < Tiles.Num(); ++At)
                if (CanMoveSite(Side, I, At) && Distance(At, Goal) < Distance(Best, Goal)) Best = At;
            if (Best != I) return AimSpecial(Side, Token, I, Best).IsEmpty();
        }
        return false;
    }
    if (!Full)
    {
        if (Effect == E::AllIn && (Hand.Count() < 4 || Gold[Side] >= HandConfig.Cost[0])) return false;
        if (Effect == E::EmptyHand && Hand.Count() > 1) return false;
        if (Effect == E::GoldRush && !BuiltMines(Side)) return false;
        if (Effect == E::Fortune && !Army.ContainsByPredicate([&](const FSoldier& U)
        {
            if (U.HP <= 0) return false;
            if (TowerAuras(U).FearOn(U, Tick).SourceSide == Side) return true;
            if (U.Side != Side && U.Side != NeutralSide) return false;
            const auto& Card = Cards[U.Card];
            const auto& Spec = Card.Spec(U.Form);
            const int32 Stars = U.Stars(Card);
            return Card.ReapSoul || Spec.PierceChance > 0 || (Spec.Oni.Enabled() && Stars >= FOniRules::Cleave) ||
                   (Spec.Knight.Enabled() && Stars >= Spec.Knight.Fear);
        })) return false;
        if (Effect == E::Return && !ReturnFallen(Side, Rule, Tick, true)) return false;
        if (Effect == E::Mobilize && !Tiles.ContainsByPredicate([&](const FTile& T)
            { return CanBoostCamp(*this, T, Side); })) return false;
        if (Effect == E::RefreshBuildings && !Tiles.ContainsByPredicate([&](const FTile& T)
        {
            if (!CanBoostCamp(*this, T, Side)) return false;
            const auto& Spec = Cards[T.Card].Spec(T.CampForm());
            return CampEnd(T, Spec) - Tick <= Spec.SpawnTicks();
        })) return false;
        if (Effect == E::LastStand && !Army.ContainsByPredicate([&](const FSoldier& U)
            { return U.Side == Side && U.HP > 0 && U.HP * 100 < MaxHP(U) * Rule.Params[0]; })) return false;
    }
    UseSpecial(Side, Token);
    return true;
}
}
