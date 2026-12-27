#pragma once
#include "ZBattle.h"

namespace ZGame
{
struct FAIEntry
{
    FString Id, Name;
    FAIProgram Program;
    // Preserve the original name in imported v1 saves.
    FString DisplayName() const { return Name.Replace(TEXT("芯片"), TEXT("方案")); }
};
struct FAILibrary
{
    static constexpr int32 MaxTemplates = 20;
    int32 Sequence = 0;
    TArray<FAIEntry> Chips, Templates;
    TMap<int32, FString> Equipped;
    TMap<int32, FAIRef> TowerTargets;
    bool Decode(const FAICatalog& Catalog, const FString& Text);
    FString Encode(const FAICatalog& Catalog) const;
    void Apply(FBattle& Game) const;
};

enum class EAIEdit : uint8
{
    Open, Back, Select, Up, Down, Add, Remove, Socket, Install, Clear, Join, Param, Value, Page,
    Library, Load, Save, Equip, Default, Sandbox, Scenario, Pause, Restart, Next, Help, Group,
    Fold, Tab, Pick, ClearSlot, MoveAction, Grip, MoveTo, Undo, Redo, Filter, Subgroup, Search, ResetSearch,
    ConfirmRemove, Dismiss, Rename, ConfirmBack, SaveName, LoadTemplate, LoadLegacy,
    NewTemplate, AskOverwrite, AskDeleteTemplate, ConfirmTemplate, OpenTower,
    NewCommand, BindCommand, ToggleCommand, AskDeleteCommand, ConfirmDeleteCommand,
    CopyRule
};
enum class EAIPanel : uint8 { Library, Blocks, Params, Save, Sandbox, Filter, Remove, Leave, Rename, Overwrite, DeleteTemplate, Commands, NameCommand, DeleteCommand };
struct FAIEditState
{
    FAIProgram Program;
    int32 Rule, Chip, TemplateIndex;
    bool Dirty;
    FString Name;
};
struct FAISection
{
    int32 Group, Subgroup;
    TArray<int32> Ids;
};
struct FAIEditor
{
    FAILibrary Library;
    bool Open = false, Dirty = false, Help = false;
    int32 TowerKind = 0;
    FAIRef TowerDraft;
    FAIProgram Draft;
    EAIPanel Panel = EAIPanel::Blocks;
    EAIBlock Block = EAIBlock::Condition;
    bool Folded = false, Highlight = false, Reveal = false, ResetGrid = false, FilterSub = false;
    int32 Subgroup = 0, HelpTopic = 0, PendingRule = -1;
    FString Query, Name;
    TArray<FAIEditState> Undo, Redo;
    static int32 RuleLimit();
    bool RulesFull() const { return Draft.Rules.Num() >= RuleLimit(); }
    FAIEditState Snapshot() const;
    void Remember(FAIEditState Previous);
    void Choose(EAIBlock Kind, int32 Slot);
    void Restore(bool Forward);
    TArray<FAISection> Sections(const FAICatalog& Catalog) const;
    TArray<FString> CommandOptions;
    int32 PendingCommand = INDEX_NONE;
    void ForgetCommand(const FString& Command, bool DeleteRules);
    static constexpr int32 SlotKey(EAIBlock Kind, int32 Slot) { return int32(Kind)*16 + Slot; }
    int32 Rule = 0, Socket = 0, Param = 0, Page = 0, Group = 0, Chip = -1, TemplateIndex = -1, PendingTemplate = -1;
    FAIRef* Selected();
    void Load(const FAIProgram& Program, FString Title, int32 ChipIndex = -1, int32 CustomIndex = -1);
    void ForgetTemplate(int32 Index, bool Removed);
    void Edit(EAIEdit Op, int32 Value, const FAICatalog& Catalog);
    FString Label(const FAICatalog& Catalog, EAIBlock Type, const FAIRef& Ref) const;
    FString ParamLabel(const FAICatalog& Catalog, EAIBlock Type, const FAIRef& Ref, int32 P, int32 Value) const;
    FString TowerLabel(const FAICatalog& Catalog, const FAIRef& Ref) const;
    static FString ShortAITitle(FString Name);
    FString Title(const FBattle& G, int32 Card) const;

    FRow Scenarios;
    int32 Preset = 0, Duration = 0, Focus = -1;
    bool Paused = false;
    float Clock = 0;
    TSharedPtr<FBattle> Sandbox;
    TArray<int32> Matches;
    bool Simulate(const FBattle& G, int32 Card, int32 Index);
    void Advance();
};
}
