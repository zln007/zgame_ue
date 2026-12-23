#pragma once
#include "CoreMinimal.h"
#include "ZBattleFixed.h"

namespace ZGame
{
// In wire order, as in AiCatalog.ts. Parameters in ZAIR v2 distinguish zero from an empty socket.
enum class EAIBlock : uint8 { Trigger, Modifier, Condition, Target, Action };
struct FAIRef
{
    int32 Id = 0, A = INDEX_NONE, B = INDEX_NONE;
    static constexpr int32 And = 10001, Or = 10002;
    // ai_condition, ai_target and ai_action have separate ID spaces.
    static constexpr int32 CorpsesAtLeast = 30, CorpsesBelow = 31;
    static constexpr int32 TargetIsTower = 32, TargetIsNotTower = 33;
    static constexpr int32 NearestEnemyUnit = 21, NearestEnemyMine = 22, NearestEnemyTower = 23,
                           NearestInvader = 24, EnemyCastle = 25, NearestInRadius = 26;
    static constexpr int32 Reclaim = 21, FocusAttack = 22;
    bool operator==(const FAIRef&) const = default;
    bool Join() const { return Id == And || Id == Or; }
};
struct FAIRule
{
    int32 Id = 0;
    FAIRef Trigger{2}, Modifier;
    TArray<FAIRef> Conditions;
    FAIRef Target;
    TArray<FAIRef> Actions;
    bool Complete = true;
};
struct FAIProgram
{
    int32 TemplateId = 0;
    TArray<FAIRule> Rules;
};
struct FAIParam
{
    uint8 Kind = 0;
    TArray<int32> Options;
};
struct FAIInstruction
{
    FString Name, Tip;
    int32 Group = 0, Subgroup = 0;
    TArray<FAIParam> Params;
};
struct FAITable
{
    TMap<int32, FString> Groups;
    TMap<int32, FAIInstruction> Rows;
    FString Tip;
};
struct FAICatalog
{
    uint32 SourceHash = 0;
    TMap<int32, FString> Names[4]; // 1 job, 2 race, 3 debuff
    FAITable Tables[5];
    TMap<int32, FString> Titles;
    TMap<int32, FAIProgram> Templates;
    const FAITable& Table(EAIBlock Kind) const { return Tables[int32(Kind)]; }
    bool Load();
    bool Decode(TConstArrayView<uint8> Bytes);
    bool ValidateRef(EAIBlock Block, const FAIRef& Ref, bool& Complete) const;
    bool Validate(FAIProgram& Program) const;
    bool TowerTarget(int32 Id) const;
    bool ValidTowerTarget(const FAIRef& Ref) const;
    const FAIProgram& Default(int32 Job) const;
};

enum class EAIIntent : uint8 { Default, Attack, Move, Cast, Hold, Mute };
enum class EAIOutcome : uint8 { None, Attacked, Cast, Stepped, Arrived, Invalid };
enum class EAITarget : uint8 { None, Unit, Building, Cell };
struct FAITarget
{
    EAITarget Kind = EAITarget::None;
    int32 Id = INDEX_NONE, Cell = INDEX_NONE; // Serial for units, construction tick for buildings.
    int32 Index = INDEX_NONE; // Cache only. Validate the serial after compaction.
    FFixed Distance = 0;
};
struct FAIOrder
{
    EAIIntent Kind = EAIIntent::Default;
    FAITarget Target;
    int32 Slot = 0;
    int32 Step = INDEX_NONE; // First step planned by the reachability check.
    bool Wait = false;
    bool Focused = false; // Do not switch to an automatic attack on a passing enemy.
};
struct FAIState
{
    int32 Born = INDEX_NONE, Decisions = 0, LastRule = 0, Current = INDEX_NONE, SelectedCell = INDEX_NONE;
    EAIIntent Last = EAIIntent::Default;
    FAITarget Selected;
    bool Revived = false;
    uint32 Fired = 0;
    TArray<int32> Cooldowns;
    int32 Locked = INDEX_NONE, Action = 0, Until = INDEX_NONE, Left = INDEX_NONE;
    FAIOrder Order;
    // Strategic selection runs at 10 Hz. Carry intent, never an unchecked unit index, to the next step.
    int32 NextDecision = INDEX_NONE;
    FAIOrder Plan;
};
struct FAIAbility
{
    int32 Slot, ReadyAt, Cooldown;
    FFixed Range;
    bool Cell;
    bool DefaultReady = true;
    TArray<int32, TInlineAllocator<4>> Eligible;
    TArray<int32, TInlineAllocator<2>> Buildings; // Cell indices, separate from Army indices.
    // A resurrection target can be an empty cell with no living unit index.
    TArray<int32, TInlineAllocator<4>> Cells;
    int32 TargetCount() const { return Cells.IsEmpty() ? Eligible.Num() + Buildings.Num() : Cells.Num(); }
};
struct FBattle;
struct FSoldier;
struct FUnitBrain
{
    FBattle& G;
    FSoldier& U;
    const FAIProgram& Program;
    FAIState& State;
    FUnitBrain(FBattle& Battle, FSoldier& Soldier);
    FAIOrder Decide(bool Dead = false);
    void Run();
    void Report(EAIOutcome Outcome);
    void OnDeath();

  private:
    bool Gathered = false, Dead = false;
    TArray<FAIAbility, TInlineAllocator<4>> Abilities;
    using FPool = TArray<FAITarget, TInlineAllocator<12>>;
    FPool Enemies;
    bool Scanned = false;
    void Gather();
    void GatherAbilities();
    bool HigherAutomatic(int32 Slot) const;
    bool EligibleCell(const FAIAbility& Skill, int32 Cell) const;
    void Scan();
    bool Valid(FAITarget& T) const;
    bool Matches(const FAIRef& Ref, int32 Cell) const;
    bool Condition(const FAIRef& Ref);
    bool Conditions(const FAIRule& Rule);
    bool Approach(FAIOrder& Order);
    FAIOrder AttackObjective(const FAIRef& Selector, bool Focused);
    FAIOrder Reclaim();
    FAITarget Pick(const FAIRef& Ref, const FAIAbility* Skill = nullptr, bool Attack = false);
    FAIOrder Resolve(const FAIRule& Rule, const FAIRef& Action);
    FAIOrder Fallback();
    FAIOrder Record(int32 Index, const FAIOrder& Order, int32 Action = INDEX_NONE);
};
}
