// Included by ZHand.cpp inside ZGame. Gate selection and the actual drop use the same fixed-grid rules.
bool FBattle::IsPortal(int32 Side, int32 Cell) const
{
    if (!HandMode || !RTS() || !Tiles.IsValidIndex(Cell)) return false;
    const auto& T = Tiles[Cell];
    return T.Site == ESite::Tower && T.Side == Side && T.HP > 0 && !T.Garrisoned() &&
           TowerStats[T.Tower].Portal() && !TowerBuilding(T);
}

int32 FBattle::PortalSlots(int32 Side, int32 Cell) const
{
    if (!IsPortal(Side, Cell)) return 0;
    const auto& T = Tiles[Cell];
    if (T.TowerState.ReadyAt[0] > Tick) return 0;
    return FMath::Max(0, TowerStats[T.Tower].PortalCapacity() - T.TowerState.PortalUsed);
}

static void PortalArrival(FBattle& Game, int32 Gate, int32 To, int32 Skill)
{
    const auto& T = Game.Tiles[Gate];
    Game.TowerCues.Add({Game.Tick * BattleTime::Ms, Game.Towers[T.Tower]->GetIntegerField(TEXT("id")),
                         Skill, Gate, To, Game.Army.Last().Serial, T.Side});
}

void FBattle::SpendPortal(int32 Gate, int32 Count)
{
    auto& T = Tiles[Gate];
    const auto& Stats = TowerStats[T.Tower];
    if (Count + T.TowerState.PortalUsed >= Stats.PortalCapacity())
    {
        T.TowerState.PortalUsed = 0;
        T.TowerState.ReadyAt[0] = Tick + Stats.Trait.Ticks(2);
    }
    else T.TowerState.PortalUsed += Count;
}

bool FBattle::PortalLanding(int32 Gate, int32 Cell, const FHandCard& Card, int32 At) const
{
    const auto& T = Tiles[Cell];
    if (T.Terrain || T.Site != ESite::Empty || Distance(Gate, Cell) > TowerStats[Tiles[Gate].Tower].PortalRadius() ||
        DropLocked(Cell, At)) return false;
    FIntPoint Foot;
    return FindFoot(Cell, Cards[Card.Card].Spec(Card.Advanced() ? EUnitForm::Advanced : EUnitForm::Base), Foot);
}

void FBattle::DeployHandTroop(int32 Side, const FHandCard& Card, int32 Cell, int32 At)
{
    Place(Side, Cell, Card.Card, INDEX_NONE, Card.Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
          FMath::Min(4, Card.Level));
    if (HasSet(Side, Equipment::SoulFerry)) Army.Last().Gear.Direct = true;
    if (Hands[Side].FreeTroop(Tick)) --Hands[Side].FreeCount;
    for (auto& R : RuleEffects)
        if (R.Side == Side && R.PendingNote())
        {
            R.First = Card.Level;
            R.End = At + R.Value;
        }
}

int32 FBattle::TowerByToken(int32 Side, int32 Token) const
{
    if (Token <= 0) return INDEX_NONE;
    return Tiles.IndexOfByPredicate([&](const FTile& T)
    {
        return T.Side == Side && T.Site == ESite::Tower && T.HP > 0 && T.TowerState.SaleToken == Token;
    });
}

bool FBattle::BeaconTarget(int32 Side, int32 Gate, int32 From, int32 To, int32 At) const
{
    if (!IsPortal(Side, Gate) || !Tiles.IsValidIndex(From) || Gate == From) return false;
    const auto& Stats = TowerStats[Tiles[Gate].Tower];
    const auto* Skill = Stats.Skill(3082);
    const auto& T = Tiles[From];
    if (!Skill || PortalSlots(Side, Gate) < int32(Skill->Param[0]) || T.Site != ESite::Tower ||
        T.Side != Side || T.HP <= 0 || T.Garrisoned() || TowerBuilding(T)) return false;
    if (To == INDEX_NONE) return true; // Source selection
    return Tiles.IsValidIndex(To) && Tiles[To].InitialSide == 1 - Side && !Tiles[To].Terrain &&
           Tiles[To].Site == ESite::Empty && Distance(Gate, To) <= Stats.PortalRadius() &&
           !DropLocked(To, At) && SiteClear(To);
}

FString FBattle::BeaconMove(int32 Side, int32 GateToken, int32 TowerToken, int32 To, int32 At)
{
    if (Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前无法传送");
    const int32 Gate = TowerByToken(Side, GateToken), From = TowerByToken(Side, TowerToken);
    if (To < 0 || !BeaconTarget(Side, Gate, From, To, At)) return TEXT("信标名额不足或目标已变化");
    MoveSite(From, To);
    TowerCues.Add({Tick * BattleTime::Ms, 642, 3082, From, To, INDEX_NONE, Side});
    TowerCues.Add({Tick * BattleTime::Ms, 642, 3082, Gate, Gate, INDEX_NONE, Side});
    SpendPortal(Gate, int32(TowerStats[Tiles[Gate].Tower].Skill(3082)->Param[0]));
    return {};
}

FString FBattle::PortalBatch(int32 Side, int32 GateToken, int32 Mask, int32 NextToken, int32 At)
{
    if (Tick < 0 || Winner != -2 || (Side != 0 && Side != 1)) return TEXT("当前无法传送");
    const int32 Gate = TowerByToken(Side, GateToken);
    const int32 Slots = PortalSlots(Side, Gate);
    if (!Slots || !TowerStats[Tiles[Gate].Tower].Skill(3081)) return TEXT("次元之门不可用");
    auto& Hand = Hands[Side];
    // No slot can be redealt without advancing NextToken. Reject stale orders, including automated merges.
    if (Mask <= 0 || Mask >= (1 << HandConfig.TroopCapacity) || Hand.NextToken != NextToken)
        return TEXT("手牌已变化，请重新选择");
    TArray<int32, TInlineAllocator<HandRules::MaxCards>> Picks, Cells;
    int32 Total = 0, Free = Hand.FreeTroop(Tick) ? Hand.FreeCount : 0;
    for (int32 I = 0; I < HandConfig.TroopCapacity; ++I)
    {
        if (!(Mask & (1 << I))) continue;
        const auto& Card = Hand.Slots[I];
        if (!Card.IsTroop() || !Card.Revealed(Tick) || !IsPlayerCard(Card.Card) || !HandRules::Drawn(Card.Token))
            return TEXT("请选择有效兵牌");
        Picks.Add(I);
        if (Free > 0) --Free;
        else Total += HandConfig.Cost[Cards[Card.Card].Rank - 1];
    }
    if (Picks.Num() > Slots) return TEXT("传送名额不足");
    if (Total > Gold[Side]) return TEXT("金币不足");

    // Reserve physical footprints on a private board. No cards, RNG or costs change if any landing fails.
    auto Plan = MakeUnique<FBattle>(*this);
    FRandomStream Stream = Hand.Random;
    TArray<int32> Options;
    for (int32 I : Picks)
    {
        const auto& Card = Hand.Slots[I];
        Options.Reset();
        for (int32 Cell = 0; Cell < Tiles.Num(); ++Cell)
            if (Plan->PortalLanding(Gate, Cell, Card, At)) Options.Add(Cell);
        if (!Options.Num()) return TEXT("次元之门附近空间不足");
        const int32 Cell = Options[BattleRandom::Range(Stream, 0, Options.Num() - 1)];
        Cells.Add(Cell);
        Plan->Place(Side, Cell, Card.Card, INDEX_NONE, Card.Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
                    FMath::Min(4, Card.Level));
    }
    Hand.Random = Stream;
    Gold[Side] -= Total;
    SpendPortal(Gate, Picks.Num());
    for (int32 I = 0; I < Picks.Num(); ++I)
    {
        DeployHandTroop(Side, Hand.Slots[Picks[I]], Cells[I], At);
        PortalArrival(*this, Gate, Cells[I], 3081);
    }
    // Reserve all paid troops first. A mirror must use an additional available slot.
    for (int32 I = 0; I < Picks.Num(); ++I)
    {
        auto& Card = Hand.Slots[Picks[I]];
        if (RollMirror(Side) && PortalSlots(Side, Gate))
        {
            auto Legal = [&](int32 Cell) { return PortalLanding(Gate, Cell, Card, At); };
            const int32* Extra = Legal(Cells[I]) ? &Cells[I] : Tiles[Cells[I]].Adjacent.FindByPredicate(Legal);
            if (Extra)
            {
                Place(Side, *Extra, Card.Card, INDEX_NONE, Card.Advanced() ? EUnitForm::Advanced : EUnitForm::Base,
                      FMath::Min(4, Card.Level));
                PortalArrival(*this, Gate, *Extra, 3081);
                SpendPortal(Gate, 1);
                Hand.MirroredAt = Tick;
            }
        }
        Card = {};
    }
    return {};
}
