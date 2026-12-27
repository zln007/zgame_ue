#pragma once
#include "ZBattle.h"

namespace ZGame
{
// A frame contains the ordered inputs applied immediately before Step advances to its tick.
enum class EMatchOp : uint8 { Build, Upgrade, Cast, Auto, PlayCard, MergeCards, UseSpecial, ChooseChest,
                              AimSpecial, PairSpecial, DiscardSpecial, Recruit, SellTower, ToggleCommand, PortalBatch, BeaconMove };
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
    // Batch packs the slot mask and deal generation. Beacon packs two stable tower tokens.
    static FMatchInput Batch(int32 Gate, int32 Mask, int32 NextToken)
    {
        return {EMatchOp::PortalBatch, Gate, Mask | (NextToken << HandRules::MaxCards)};
    }
    static FMatchInput Beacon(int32 Gate, int32 Tower, int32 Dest)
    {
        return {EMatchOp::BeaconMove, Dest, int32(uint32(Gate) | (uint32(Tower) << 16))};
    }
    int32 PortalMask() const { return B & ((1 << HandRules::MaxCards) - 1); }
    int32 PortalGeneration() const { return uint32(B) >> HandRules::MaxCards; }
    int32 FirstTarget() const { return B & 0xffff; }
    int32 SecondTarget() const { return uint32(B) >> 16; }
    bool AllowedInMode(bool HandMode) const
    {
        if (HandMode) return Op != EMatchOp::Build && (Op != EMatchOp::Cast || A == 0);
        if (Op == EMatchOp::Cast) return B == 0;
        return Op != EMatchOp::PlayCard && Op != EMatchOp::MergeCards && Op != EMatchOp::UseSpecial &&
               Op != EMatchOp::ChooseChest && Op != EMatchOp::PairSpecial && Op != EMatchOp::AimSpecial &&
               Op != EMatchOp::DiscardSpecial && Op != EMatchOp::Recruit &&
               Op != EMatchOp::PortalBatch && Op != EMatchOp::BeaconMove;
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
    // Hand matches carry both castles and run their economic and camp traits.
    // Four decimal places, integer random draws and two words per fixed value in the frame digest.
    // Revival is scoped to a single strike. New digests cover territorial origins and AI overrides.
    // 1054 requires a ground-moving warrior or assassin in both modes.
    // Rule cards add delayed resolutions, paired soldier targets and deployment restrictions.
    // Mask reduces Split's cooldown. Armor now grants defense as well as the entry ward.
    // Yomi Bracers modify attack once, including the power snapshot used by Yomi fire.
    // Judgment now selects the lowest and highest HP ratios from a single pool.
    // Horn and Frost use cooldowns only. Reviving with Angel Robe grants Holy Shield.
    // Life Link targets one cell. Paired serials are chosen by the simulation.
    // Ordered, one-way formation transfer and unrestricted castle proximity for Lockdown.
    // Special cards can permanently change neutral terrain and territory.
    // Heavy Armor is a ranked passive equipment card.
    // Royal Workshop charges 80% for new permanent towers and mines.
    // Courage Bow boosts all archer damage, including hits on buildings.
    // Both modes allow smaller decks. Hand battles check troop ranks from highest to lowest.
    // Undead Court banners recruit within two hexes for ten seconds.
    // Both modes choose the highest unlocked, usable skill for an unspecified cast.
    // Unspecified casts skip skills explicitly assigned to earlier rules.
    // Named AI commands are toggled by deck-order index before the next simulation step.
    // Eight deployment slots, with up to two epics and two legendaries.
    // Commanded marches re-evaluate at cell centers and can turn back to intercept a passing unit.
    // A directed cast reserves its slot for all later "any" actions, including across command switches.
    // Pikeman 3073 reduces damage taken from cavalry by its exported multiplier.
    // Card-built temporary camps wait for construction before spawning and counting down.
    // Unit skills without an explicit damage exception use the caster's damage type and target defense.
    // Merging at one star below breakthrough counts every star on the second card as overflow.
    // 3074 collects souls on undead deaths and executes low-health enemy undead.
    // Hand 133 adds portal deployment, batch selection and beacon relocation.
    // Both modes now anticipate allied traffic when choosing a local step.
    // Bombers require uninterrupted travel and hit each soldier once at detonation.
    // Circular skill areas, ranged pact, death targeting and local ship aura.
    // Astrologers prefer soldiers and towers for the centre and each random meteor landing.
    // Ground bombers must reach the foundation before starting their windup.
    static constexpr uint32 BuildingVersion = 76, HandVersion = 139;
    static constexpr uint32 RulesVersion = HandRules::Enabled ? HandVersion : BuildingVersion;
    bool HandMode = false;
    EReplayRules ReplayRules = EReplayRules::Current;
    bool Legacy() const { return ReplayRules == EReplayRules::Hand98Building55; }
    uint32 Config = 0;
    int32 MapId = 0, Seed = 0;
    bool Auto[2] = {false, true};
    ECastleRace CastleRaces[2] = {ECastleRace::Human, ECastleRace::Human};
    Equipment::FLoadout Loadouts[2];
    FTowerLoadout TowerSets[2];
    TArray<int32> Deck[2]; // stable card ids
    TMap<int32, FAIProgram> Programs[2];
    TMap<int32, FAIRef> TowerTargets[2];
    struct FLevel { int32 Id, Stars; bool Advanced; };
    TArray<FLevel> Levels;
    void Capture(const FBattle& Game, int32 SeedValue);
    bool ValidChoices(const FBattle& Game) const;
    bool Apply(FBattle& Game) const;
};

struct FReplayEntry
{
    FString Path;
    FDateTime Date;
    int32 MapId = 0, Winner = -2, Frames = 0;
    uint32 Version = 0;
    bool Supported = false, HandMode = false, Online = false;
};

struct FMatchTape
{
    TSharedPtr<const FBattleSources> Sources;
    int32 Winner = -2;
    bool Online = false;
    FMatchSetup Setup;
    TArray<FMatchCommand> Inputs;
    TArray<uint32> Hashes;
    bool Save(const FString& Path) const;
    bool Load(const FString& Path, const FBattle& Game);
    static FString LastPath();
    static TArray<FReplayEntry> History(const FString& Folder);
    bool SaveHistory(const FString& Folder) const;
    bool Resolve(const FBattle& Game, TUniquePtr<FBattle>& Replacement, bool WithArt) const;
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
    int32 LastTick() const { return Tape.Hashes.Num() - BattleTime::Countdown; }
    bool Seek(FBattle& Game, int32 Target);
    bool Seeking() const { return Goal.IsSet(); }
    int32 DisplayTick(const FBattle& Game) const { return Goal.Get(Game.Tick); }
    void EndPlayback();
    bool Step(FBattle& Game);
    bool Receive(FBattle& Game, int32 Tick, TConstArrayView<FMatchCommand> Commands, uint32 Hash);
    void Advance(FBattle& Game, double Seconds, double Speed = 1.);
    float Fraction() const { return float(FMath::Clamp(Debt, 0., StepSeconds)); }
#if WITH_DEV_AUTOMATION_TESTS
    void ApplyTestInputs(FBattle& Game) { Flush(Game); }
    void SetTestTime(double Time) { Debt = Time; }
#endif
  private:
    struct FCheckpoint
    {
        int32 Cursor;
        TSharedPtr<const FBattle> State;
    };
    TArray<FCheckpoint> Checkpoints;
    TOptional<int32> Goal;
    void Remember(const FBattle& Game);
    double Debt = 0;
    int32 Cursor = 0, FrameBegin = 0;
    int32 Counts[2] = {};
    void Flush(FBattle& Game);
    bool Commit(FBattle& Game, const uint32* Expected);
    bool Fail(int32 Tick);
};
}
