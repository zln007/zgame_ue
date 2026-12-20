#pragma once
#include "ZBattle.h"

namespace ZGame
{
// A frame contains the ordered inputs applied immediately before Step advances to its tick.
enum class EMatchOp : uint8 { Build, Upgrade, Cast, Auto, PlayCard, MergeCards, UseSpecial, ChooseChest,
                              AimSpecial, PairSpecial, DiscardSpecial, Recruit, SellTower };
struct FMatchInput
{
    EMatchOp Op = EMatchOp::Build;
    // UseSpecial targets a troop token (0 if none). ChooseChest carries the chest token and a zero-based choice.
    int32 A = 0, B = 0;
    // The fixed-size wire packet can carry two hand tokens (or two map cells) in one word.
    static FMatchInput Pair(int32 Token, int32 First, int32 Second)
    {
        return {EMatchOp::PairSpecial, Token, int32(uint32(First) | (uint32(Second) << 16))};
    }
    int32 FirstTarget() const { return B & 0xffff; }
    int32 SecondTarget() const { return uint32(B) >> 16; }
    bool AllowedInMode(bool HandMode) const
    {
        if (HandMode) return Op != EMatchOp::Build && (Op != EMatchOp::Cast || A == 0);
        if (Op == EMatchOp::Cast) return B == 0;
        return Op != EMatchOp::PlayCard && Op != EMatchOp::MergeCards && Op != EMatchOp::UseSpecial &&
               Op != EMatchOp::ChooseChest && Op != EMatchOp::PairSpecial && Op != EMatchOp::AimSpecial &&
               Op != EMatchOp::DiscardSpecial && Op != EMatchOp::Recruit;
    }
    bool Valid(const FBattle& Game, int32 TileCount) const;
};
struct FMatchCommand
{
    int32 Tick = 0, Side = 0, Sequence = 0;
    FMatchInput Input;
};

struct FMatchSetup
{
    // Building attack speed advances laser charging only. Both modes hash the earned time.
    // Disintegrate follows tower AI and scales its magic damage with attack.
    // Garrisoned soldiers retain troop attack and attack speed bonuses.
    // Laser pulses only damage the opposing army and its non-castle buildings.
    // SellTower carries the cell and the tower's current sale token. Only actual spending is refundable.
    // Bomber and Deathsworn blasts can target and damage the enemy castle.
    // Sniper AI casts at skill range. Headshot is the only tower critical bonus.
    // Sentry wards and healing scale with tower attack.
    // Hand battles refresh tower credits per kind and cap the total number of live towers.
    // Necromancer cooldowns no longer depend on deck composition in either mode.
    // Soldier AI distinguishes towers from other valid targets.
    static constexpr uint32 BuildingVersion = 54, HandVersion = 94;
    static constexpr uint32 RulesVersion = HandRules::Enabled ? HandVersion : BuildingVersion;
    bool HandMode = false;
    uint32 Config = 0;
    int32 MapId = 0, Seed = 0;
    bool Auto[2] = {false, true};
    Equipment::FLoadout Loadouts[2];
    FTowerLoadout TowerSets[2];
    TArray<int32> Deck[2]; // stable card ids
    TMap<int32, FAIProgram> Programs[2];
    TMap<int32, FAIRef> TowerTargets[2];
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
