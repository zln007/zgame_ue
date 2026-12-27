#include "ZMatch.h"

namespace ZGame
{
bool FMatchInput::Valid(const FBattle& Game, int32 TileCount) const
{
    switch (Op)
    {
    case EMatchOp::PlayCard:
        return B >= 0 && B < TileCount && (HandRules::Drawn(A) ||
            Game.TowerRoot(HandRules::TowerKind(A)) != INDEX_NONE);
    case EMatchOp::MergeCards: return HandRules::Drawn(A) && HandRules::Drawn(B) && A != B;
    case EMatchOp::UseSpecial: return HandRules::Drawn(A) && (!B || (HandRules::Drawn(B) && A != B));
    case EMatchOp::AimSpecial: return HandRules::Drawn(A) && B >= 0;
    case EMatchOp::PairSpecial: return HandRules::Drawn(A) && FirstTarget() != SecondTarget();
    case EMatchOp::DiscardSpecial: return HandRules::Drawn(A) && B == 0;
    case EMatchOp::Recruit: return A == 0 && B == 0;
    case EMatchOp::ChooseChest: return HandRules::Drawn(A) && B >= 0 && B < HandRules::ChestChoices;
    case EMatchOp::Build: return A >= 0 && A < TileCount && Game.Towers.IsValidIndex(B);
    case EMatchOp::PortalBatch: return A > 0 && PortalMask() && HandRules::Drawn(PortalGeneration());
    case EMatchOp::BeaconMove: return A >= 0 && A < TileCount && FirstTarget() && SecondTarget() && FirstTarget() != SecondTarget();
    case EMatchOp::SellTower: return A >= 0 && A < TileCount && B > 0;
    case EMatchOp::Upgrade:
        return A >= 0 && A < TileCount && B >= 0 && (B == 0 || Game.TowerRoutes.ContainsByPredicate(
            [this](const FTowerRoute& Route) { return B <= Route.Branches.Num(); }));
    case EMatchOp::Cast: return Game.Skills.IsValidIndex(A) && (!B || (!A && B > 0 && B <= TileCount));
    case EMatchOp::Auto: return (A == 0 || A == 1) && !B;
    case EMatchOp::ToggleCommand: return A >= 0 && A < PreviousDeckLimits.Size * FAIProgram::MaxRules && !B;
    default: return false;
    }
}

void FMatchSetup::Capture(const FBattle& Game, int32 SeedValue)
{
    *this = {};
    ReplayRules = Game.ReplayRules;
    HandMode = Game.HandMode;
    Config = Game.MatchHash(HandMode);
    MapId = Game.MapId;
    Seed = SeedValue;
    for (int32 Side : {0, 1})
    {
        Auto[Side] = Game.Automatic(Side);
        if (HandMode)
        {
            CastleRaces[Side] = Game.CastleRaces[Side];
            Loadouts[Side] = Game.Loadouts[Side];
            TowerSets[Side] = Game.TowerSets[Side];
        }
        for (int32 Id : Game.Deck[Side])
            Deck[Side].Add(Game.Cards[Id].Id);
        Programs[Side] = Game.Programs[Side];
        TowerTargets[Side] = Game.TowerTargets[Side];
    }
    for (const auto& C : MakeConstArrayView(Game.Cards).Left(Game.PlayerCardCount))
        Levels.Add({C.Id, C.Stars, C.Advanced});
}

bool FMatchSetup::ValidChoices(const FBattle& Game) const
{
    for (int32 Side : {0, 1})
    {
        if (!Game.ValidTowerTargets(TowerTargets[Side])) return false;
        if (!HandMode) continue;
        if (!CastleTraits::Valid(CastleRaces[Side]) || !Loadouts[Side].Valid()) return false;
        for (int32 Id : Loadouts[Side].Ids)
            if (Id >= Game.HandConfig.EquipmentCount) return false;
        // Recorded before tower affinity was enforced. Never apply this exception to a new match.
        if (!(Legacy() ? Game.ValidTowers(TowerSets[Side]) : Game.ValidTowers(TowerSets[Side], CastleRaces[Side])))
            return false;
    }
    return true;
}

bool FMatchSetup::Apply(FBattle& Game) const
{
    const int32 Index = Game.Maps.IndexOfByPredicate([&](const FRow& R) { return R->GetIntegerField(TEXT("id")) == MapId; });
    if (Config != Game.MatchHash(HandMode) || Index < 0 || Levels.Num() != Game.PlayerCardCount || !ValidChoices(Game))
        return false;
    TArray<int32> Slots[2];
    TMap<int32, FAIProgram> Verified[2];
    for (int32 Side : {0, 1})
    {
        for (int32 Id : Deck[Side])
            Slots[Side].Add(Game.Cards.IndexOfByPredicate([Id](const FCard& C) { return C.Id == Id; }));
        if (!Game.ValidDeck(Slots[Side], ReplayRules)) return false;
        Verified[Side] = Programs[Side];
        for (auto& Entry : Verified[Side])
            if (!Game.AI.Validate(Entry.Value))
                return false;
    }
    for (int32 I = 0; I < Levels.Num(); ++I)
    {
        const auto& L = Levels[I];
        if (Game.Cards[I].Id != L.Id || L.Stars < 1 || L.Stars > 4 || (L.Advanced && L.Stars != 4))
            return false;
    }
    for (int32 I = 0; I < Levels.Num(); ++I)
    {
        Game.Cards[I].Stars = Levels[I].Stars;
        Game.Cards[I].Advanced = Levels[I].Advanced;
    }
    for (int32 Side : {0, 1})
    {
        Game.Deck[Side] = MoveTemp(Slots[Side]);
        Game.CastleRaces[Side] = CastleRaces[Side];
        Game.Loadouts[Side] = Loadouts[Side];
        Game.TowerSets[Side] = TowerSets[Side];
        Game.Programs[Side] = MoveTemp(Verified[Side]);
        Game.TowerTargets[Side] = TowerTargets[Side];
    }
    Game.Start(Index, Seed, HandMode, ReplayRules);
    Game.Auto = Auto[0];
    Game.RedAuto = Auto[1];
    return true;
}

void FMatchSession::Begin(const FBattle& Game, int32 Seed)
{
    EndPlayback();
    Tape = {};
    Tape.Sources = Game.Sources;
    Tape.Setup.Capture(Game, Seed);
    Debt = 0;
    Error.Reset();
    Playback = false;
    FrameBegin = Cursor = Counts[0] = Counts[1] = 0;
}

bool FMatchSession::Replay(FBattle& Game, FMatchTape&& Source)
{
    TUniquePtr<FBattle> Restored;
    if (Source.Hashes.IsEmpty() || !Source.Resolve(Game, Restored, Game.WithArtLoaded) ||
        !Source.Setup.Apply(Restored ? *Restored : Game))
        return false;
    if (Restored) Game = MoveTemp(*Restored);
    Begin(Game, Source.Setup.Seed);
    Tape = MoveTemp(Source);
    Playback = true;
    Remember(Game);
    return true;
}

void FMatchSession::EndPlayback()
{
    Playback = false;
    Goal.Reset();
    Checkpoints.Reset();
}

void FMatchSession::Remember(const FBattle& Game)
{
    // Keep the opening state and a bounded cache. Source data and JSON are immutable and shared.
    if (!Playback || (Game.Tick != -BattleTime::Countdown && Game.Tick % (5 * BattleTime::Hz))) return;
    if (Checkpoints.ContainsByPredicate([&](const FCheckpoint& C){ return C.State->Tick == Game.Tick; })) return;
    if (Checkpoints.Num() >= 8) Checkpoints.RemoveAt(1, 1, EAllowShrinking::No);
    Checkpoints.Add({Cursor, MakeShared<FBattle>(Game)});
}

bool FMatchSession::Seek(FBattle& Game, int32 Target)
{
    if (!Playback || !Error.IsEmpty() || Checkpoints.IsEmpty()) return false;
    Target = FMath::Clamp(Target, -BattleTime::Countdown, LastTick());
    const FCheckpoint* Best = nullptr;
    for (const auto& C : Checkpoints)
        if (C.State->Tick <= Target && (!Best || C.State->Tick > Best->State->Tick)) Best = &C;
    if (!Best) return false;
    if (Target < Game.Tick || Best->State->Tick > Game.Tick)
    {
        Game = *Best->State;
        FrameBegin = Cursor = Best->Cursor;
    }
    Debt = 0;
    Goal.Reset();
    if (Game.Tick != Target) Goal = Target;
    return true;
}

bool FMatchSession::Submit(const FBattle& Game, int32 Side, FMatchInput Input)
{
    if (Playback || !Error.IsEmpty() || Game.Winner != -2 || (Side != 0 && Side != 1) ||
        (Input.Op == EMatchOp::ToggleCommand && !Game.Commands[Side].IsValidIndex(Input.A)) ||
        !Input.AllowedInMode(Game.HandMode) ||
        Counts[Side] >= CommandsPerSide || !Input.Valid(Game, Game.Tiles.Num()))
        return false;
    ++Counts[Side];
    Tape.Inputs.Add({Game.Tick + 1, Side, Tape.Inputs.Num() - FrameBegin, Input});
    return true;
}

void FMatchSession::Flush(FBattle& Game)
{
    while (Cursor < Tape.Inputs.Num() && Tape.Inputs[Cursor].Tick == Game.Tick + 1)
    {
        const FMatchCommand C = Tape.Inputs[Cursor++];
        const int32 A = C.Input.A, B = C.Input.B;
        FString Result;
        switch (C.Input.Op)
        {
        case EMatchOp::PlayCard: Result = Game.PlayCard(C.Side, A, B, C.Tick); break;
        case EMatchOp::MergeCards: Result = Game.MergeCards(C.Side, A, B); break;
        case EMatchOp::UseSpecial: Result = Game.UseSpecial(C.Side, A, B, C.Tick); break;
        case EMatchOp::AimSpecial: Result = Game.AimSpecial(C.Side, A, B, INDEX_NONE, C.Tick); break;
        case EMatchOp::PairSpecial:
            Result = Game.AimSpecial(C.Side, A, C.Input.FirstTarget(), C.Input.SecondTarget(), C.Tick);
            break;
        case EMatchOp::DiscardSpecial: Result = Game.DiscardSpecial(C.Side, A); break;
        case EMatchOp::Recruit: Result = Game.Recruit(C.Side); break;
        case EMatchOp::ChooseChest: Result = Game.ChooseChest(C.Side, A, B, C.Tick); break;
        case EMatchOp::Build: Result = Game.Build(C.Side, A, B); break;
        case EMatchOp::Upgrade: Result = Game.Upgrade(C.Side, A, B); break;
        case EMatchOp::PortalBatch:
            Result = Game.PortalBatch(C.Side, A, C.Input.PortalMask(), C.Input.PortalGeneration(), C.Tick);
            break;
        case EMatchOp::BeaconMove:
            Result = Game.BeaconMove(C.Side, C.Input.FirstTarget(), C.Input.SecondTarget(), A, C.Tick);
            break;
        case EMatchOp::SellTower: Result = Game.SellTower(C.Side, A, B); break;
        case EMatchOp::Cast: Result = Game.Cast(A, C.Side, B - 1); break;
        case EMatchOp::Auto: (C.Side ? Game.RedAuto : Game.Auto) = A != 0; break;
        case EMatchOp::ToggleCommand: Game.ToggleCommand(C.Side, A); break;
        }
        if (OnResult && !Playback)
            OnResult(C, Result);
    }
}

bool FMatchSession::Fail(int32 Tick)
{
    Error = FString::Printf(TEXT("战斗数据不一致  ·  第 %d 帧"), Tick);
    return false;
}

bool FMatchSession::Commit(FBattle& Game, const uint32* Expected)
{
    Flush(Game);
    Game.Step();
    const uint32 Hash = Game.StateHash();
    if (Expected && Hash != *Expected)
    {
        UE_LOG(LogTemp, Warning, TEXT("Frame divergence map=%d seed=%d tick=%d expected=%08x actual=%08x"),
               Tape.Setup.MapId, Tape.Setup.Seed, Game.Tick, *Expected, Hash);
        return Fail(Game.Tick);
    }
    if (Playback)
    {
        if ((Game.Winner != -2) != (Game.Tick + BattleTime::Countdown == Tape.Hashes.Num()) ||
            (Game.Winner != -2 && (Cursor != Tape.Inputs.Num() ||
             (Tape.Winner != -2 && Game.Winner != Tape.Winner))))
            return Fail(Game.Tick);
    }
    else
    {
        Tape.Hashes.Add(Hash);
        Tape.Winner = Game.Winner;
    }
    if (Playback) Remember(Game);
    if (OnFrame && !Seeking())
        OnFrame(Game, MakeArrayView(Tape.Inputs).Slice(FrameBegin, Cursor - FrameBegin), Hash);
    FrameBegin = Cursor;
    Counts[0] = Counts[1] = 0;
    return true;
}

bool FMatchSession::Step(FBattle& Game)
{
    if (!Error.IsEmpty() || Game.Winner != -2)
        return false;
    const int32 Frame = Game.Tick + BattleTime::Countdown;
    if (Playback && !Tape.Hashes.IsValidIndex(Frame))
        return Fail(Game.Tick + 1);
    return Commit(Game, Playback ? &Tape.Hashes[Frame] : nullptr);
}

bool FMatchSession::Receive(FBattle& Game, int32 Tick, TConstArrayView<FMatchCommand> Commands, uint32 Hash)
{
    if (Tick != Game.Tick + 1 || Game.Winner != -2 || Playback || !Error.IsEmpty() ||
        FrameBegin != Tape.Inputs.Num() || Commands.Num() > CommandsPerSide * 2)
        return Fail(Tick);
    for (int32 I = 0; I < Commands.Num(); ++I)
    {
        const auto& C = Commands[I];
        if (C.Tick != Tick || C.Sequence != I || !Submit(Game, C.Side, C.Input))
            return Fail(Tick);
    }
    return Commit(Game, &Hash);
}

void FMatchSession::Advance(FBattle& Game, double Seconds, double Speed)
{
    if (Seeking())
    {
        // Check every replayed frame, even on a paused seek. Wall time only budgets work for this render.
        const double Stop = FPlatformTime::Seconds() + .006;
        do
        {
            if (!Step(Game) || Game.Tick >= Goal.GetValue())
            {
                Goal.Reset();
                break;
            }
        } while (FPlatformTime::Seconds() < Stop);
        return;
    }
    if (Seconds <= 0 || Speed <= 0 || !FMath::IsFinite(Seconds * Speed) || !Error.IsEmpty())
        return;
    Debt += Seconds * Speed;
    // Bound CPU time per pump, not elapsed time. Carry the entire unpaid balance across hitches.
    for (int32 Budget = 8; Budget && Debt + 1.e-8 >= StepSeconds; --Budget)
    {
        if (!Step(Game) || Game.Winner != -2)
        {
            Debt = 0;
            break;
        }
        Debt = FMath::Max(0., Debt - StepSeconds);
    }
}
}
