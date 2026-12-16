#pragma once
#include "ZBattle.h"

namespace ZGame
{
// A frame contains the ordered inputs applied immediately before Step advances to its tick.
enum class EMatchOp : uint8 { Build, Upgrade, Cast, Auto };
struct FMatchInput
{
    EMatchOp Op = EMatchOp::Build;
    int32 A = 0, B = 0; // cell and tower/branch, skill index, or explicit auto flag
    bool Valid(const FBattle& Game, int32 TileCount) const;
};
struct FMatchCommand
{
    int32 Tick = 0, Side = 0, Sequence = 0;
    FMatchInput Input;
};

struct FMatchSetup
{
    static constexpr uint32 RulesVersion = 4; // Paid camp upgrades determine the form of future recruits.
    uint32 Config = 0;
    int32 MapId = 0, Seed = 0;
    bool Auto[2] = {false, true};
    TArray<int32> Deck[2]; // stable card ids
    TMap<int32, FAIProgram> Programs[2];
    struct FLevel { int32 Id, Stars; bool Advanced; };
    TArray<FLevel> Levels;
    void Capture(const FBattle& Game, int32 SeedValue);
    bool Apply(FBattle& Game) const;
};

struct FMatchTape
{
    FMatchSetup Setup;
    TArray<FMatchCommand> Inputs;
    TArray<uint32> Hashes;
    bool Save(const FString& Path) const;
    bool Load(const FString& Path, const FBattle& Game);
    static FString LastPath();
};

struct FMatchSession
{
    static constexpr double StepSeconds = BattleTime::Step;
    static constexpr int32 CommandsPerSide = 16;
    FMatchTape Tape;
    FString Error;
    bool Playback = false;
    // Observers may update presentation or forward a sealed frame. Neither is required to simulate.
    TFunction<void(const FBattle&, TConstArrayView<FMatchCommand>, uint32)> OnFrame;
    TFunction<void(const FMatchCommand&, const FString&)> OnResult;

    void Begin(const FBattle& Game, int32 Seed);
    bool Replay(FBattle& Game, FMatchTape&& Source);
    bool Submit(const FBattle& Game, int32 Side, FMatchInput Input);
    bool Step(FBattle& Game);
    bool Receive(FBattle& Game, int32 Tick, TConstArrayView<FMatchCommand> Commands, uint32 Hash);
    void Advance(FBattle& Game, double Seconds, double Speed = 1.);
    float Fraction() const { return float(FMath::Clamp(Debt, 0., StepSeconds)); }
#if WITH_DEV_AUTOMATION_TESTS
    void ApplyTestInputs(FBattle& Game) { Flush(Game); }
    void SetTestTime(double Time) { Debt = Time; }
#endif
  private:
    double Debt = 0;
    int32 Cursor = 0, FrameBegin = 0;
    int32 Counts[2] = {};
    void Flush(FBattle& Game);
    bool Commit(FBattle& Game, const uint32* Expected);
    bool Fail(int32 Tick);
};
}
