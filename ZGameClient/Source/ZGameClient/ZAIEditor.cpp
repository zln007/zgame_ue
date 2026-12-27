#include "ZAIEditor.h"
#include "ZBattleHUD.h"
#include "ZLandscapeUI.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Fonts/CompositeFont.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"

namespace ZGame
{
int32 FAIEditor::RuleLimit()
{
    int32 Limit = 0;
    if (GConfig)
        GConfig->GetInt(TEXT("ZGame.AI"), TEXT("MaxRules"), Limit, GGameIni);
    return Limit >= 1 && Limit <= FAIProgram::MaxRules ? Limit : 8;
}

FAIRef* FAIEditor::Selected()
{
    if (!Draft.Rules.IsValidIndex(Rule))
        return nullptr;
    auto& R = Draft.Rules[Rule];
    switch (Block)
    {
    case EAIBlock::Trigger: return &R.Trigger;
    case EAIBlock::Modifier: return &R.Modifier;
    case EAIBlock::Target: return &R.Target;
    case EAIBlock::Condition: return R.Conditions.IsValidIndex(Socket) ? &R.Conditions[Socket] : nullptr;
    case EAIBlock::Action: return R.Actions.IsValidIndex(Socket) ? &R.Actions[Socket] : nullptr;
    }
    return nullptr;
}

void FAIEditor::Load(const FAIProgram& Program, FString Title, int32 ChipIndex, int32 CustomIndex)
{
    Draft = Program;
    // Adjacent conditions in the workbook imply AND. The editor always shows the connector.
    for (auto& R : Draft.Rules)
        for (int32 I = R.Conditions.Num() - 1; I > 0; --I)
            if (!R.Conditions[I].Join() && !R.Conditions[I-1].Join())
                R.Conditions.Insert(FAIRef{FAIRef::And}, I);
    Rule = Socket = Page = Group = 0;
    Chip = ChipIndex;
    TemplateIndex = CustomIndex;
    PendingTemplate = INDEX_NONE;
    Open = true;
    Dirty = Help = false;
    // Editing detaches the rules from their source. The draft keeps its own title.
    Name = MoveTemp(Title);
    Folded = Highlight = false;
    Reveal = true;
    Choose(EAIBlock::Condition, Draft.Rules.IsEmpty() ? 0 : Draft.Rules[0].Conditions.Num());
    Highlight = false;
}

void FAIEditor::ForgetTemplate(int32 Index, bool Removed)
{
    // Undo restores the draft, never a link to another entry now occupying this slot.
    auto Update = [=](int32& Source)
    {
        if (Source == Index)
            Source = INDEX_NONE;
        else if (Removed && Source > Index)
            --Source;
    };
    Update(TemplateIndex);
    for (auto* History : {&Undo, &Redo})
        for (auto& State : *History)
            Update(State.TemplateIndex);
}

void FAIEditor::ForgetCommand(const FString& Command, bool DeleteRules)
{
    // The library has already been saved. Undoing an unrelated draft edit must not revive a deleted name.
    for (auto* History : {&Undo, &Redo})
        for (auto& State : *History)
            if (State.Program.RemoveCommand(Command, DeleteRules))
            {
                State.Rule = FMath::Min(State.Rule, State.Program.Rules.Num() - 1);
                State.Dirty |= State.Chip < 0;
            }
    if (Draft.RemoveCommand(Command, DeleteRules))
    {
        Rule = FMath::Min(Rule, Draft.Rules.Num() - 1);
        Dirty |= Chip < 0;
        Reveal = true;
    }
    CommandOptions.Remove(Command);
    PendingCommand = INDEX_NONE;
    Panel = EAIPanel::Commands;
    Page = 0;
}

FAIEditState FAIEditor::Snapshot() const
{
    return {Draft, Rule, Chip, TemplateIndex, Dirty, Name};
}

void FAIEditor::Remember(FAIEditState Previous)
{
    if (Undo.Num() == 50)
        Undo.RemoveAt(0);
    Undo.Add(MoveTemp(Previous));
    Redo.Reset();
}

void FAIEditor::Restore(bool Forward)
{
    auto& From = Forward ? Redo : Undo;
    if (From.IsEmpty())
        return;
    (Forward ? Undo : Redo).Add(Snapshot());
    FAIEditState State = From.Pop();
    Draft = MoveTemp(State.Program);
    Name = MoveTemp(State.Name);
    Chip = State.Chip;
    TemplateIndex = State.TemplateIndex;
    Dirty = State.Dirty;
    Rule = State.Rule;
    Choose(Block, Block == EAIBlock::Condition ? Draft.Rules[Rule].Conditions.Num() : 0);
    Highlight = Folded = false;
    Reveal = true;
}

TArray<FAISection> FAIEditor::Sections(const FAICatalog& Catalog) const
{
    const auto& Table = Catalog.Table(Block);
    TArray<FAISection> Out;
    for (const auto& Pair : Table.Rows)
    {
        if (TowerKind && !Catalog.TowerTarget(Pair.Key))
            continue;
        const auto& Row = Pair.Value;
        const int32 Sub = Row.Subgroup && Table.Groups.Contains(Row.Subgroup) ? Row.Subgroup : 0;
        if ((Group && Group != Row.Group) || (Subgroup && Subgroup != Sub))
            continue;
        if (!Query.IsEmpty() && !Row.Name.Contains(Query) && !Row.Tip.Contains(Query) &&
            !(Pair.Key == FAIRef::And && FString(TEXT("并且")).Contains(Query)) &&
            !(Pair.Key == FAIRef::Or && FString(TEXT("或者")).Contains(Query)) &&
            !(Sub && Table.Groups.FindRef(Sub).Contains(Query)) &&
            !Table.Groups.FindRef(Row.Group).Contains(Query) && !Label(Catalog,Block,FAIRef{Pair.Key}).Contains(Query))
            continue;
        auto* Section = Out.FindByPredicate([&](const FAISection& Item)
            { return Item.Group == Row.Group && Item.Subgroup == Sub; });
        if (!Section)
            Section = &Out.Add_GetRef(FAISection{Row.Group, Sub, {}});
        Section->Ids.Add(Pair.Key);
    }
    Out.Sort([](const FAISection& A, const FAISection& B)
        { return A.Group == B.Group ? A.Subgroup < B.Subgroup : A.Group < B.Group; });
    for (auto& Item : Out)
        Item.Ids.Sort();
    return Out;
}

void FAIEditor::Choose(EAIBlock Kind, int32 Slot)
{
    if (Block != Kind || Group || Subgroup || !Query.IsEmpty())
        ResetGrid = true;
    Group = Subgroup = Page = 0;
    Query.Reset();
    Block = Kind;
    Socket = Slot;
    Highlight = true;
    Panel = EAIPanel::Blocks;
}

void FAIEditor::Edit(EAIEdit Op, int32 Value, const FAICatalog& Catalog)
{
    using E = EAIEdit;
    using B = EAIBlock;
    auto& Rules = Draft.Rules;
    if (!Rules.IsValidIndex(Rule))
        return;
    if (Op == E::Help)
    {
        Help = true;
        HelpTopic = Value;
        return;
    }
    Help = false;
    if (Op == E::Page) { Page = FMath::Max(0, Value); return; }
    if (Op == E::Undo || Op == E::Redo) { Restore(Op == E::Redo); return; }
    if (Op == E::Filter) { Panel = EAIPanel::Filter; FilterSub = Value != 0; return; }
    if (Op == E::Group || Op == E::Subgroup)
    {
        if (Op == E::Group) { Group = Value; Subgroup = 0; }
        else Subgroup = Value;
        Panel = EAIPanel::Blocks;
        ResetGrid = true;
        return;
    }
    if (Op == E::ResetSearch) { Query.Reset(); ResetGrid = true; return; }
    if (Op == E::ConfirmRemove)
    {
        PendingRule = Value;
        Panel = EAIPanel::Remove;
        return;
    }
    if (Op == E::Select || Op == E::Fold)
    {
        Folded = !Folded && (Op == E::Fold || Rule == Value);
        if (Op == E::Select && Rules.IsValidIndex(Value))
            Rule = Value;
        Reveal = !Folded;
        Highlight = false;
        Socket = Block == B::Condition ? Rules[Rule].Conditions.Num() : 0;
        return;
    }
    auto& R = Rules[Rule];
    if (Op == E::Tab)
    {
        Choose(B(Value), B(Value) == B::Condition ? R.Conditions.Num() : 0);
        Highlight = false;
        ResetGrid = true;
        return;
    }
    if (Op == E::Socket || Op == E::Pick || Op == E::ClearSlot)
    {
        const int32 Code = Value % 128;
        const B Kind = B(Code / 16);
        if (Op == E::Socket)
        {
            Choose(Kind, Code % 16);
            if (!Selected()) { ResetGrid = true; }
            return;
        }
        if (Kind != Block)
            Choose(Kind, Code % 16);
        Socket = Code % 16;
        if (Op == E::ClearSlot)
            Op = E::Clear;
        else if (Kind == B::Modifier && R.Modifier.Id == FAIRef::Command)
        {
            Op = E::Install;
            Value = FAIRef::Command;
        }
        else { Param = Value / 128; Page = 0; Panel = EAIPanel::Params; return; }
    }
    auto* Ref = Selected();
    if (Op == E::Install && Block == B::Modifier && Value == FAIRef::Command)
    {
        // Keep names on the rules themselves. Cancelling the picker preserves the previous modifier.
        CommandOptions.Reset();
        Draft.AppendCommands(CommandOptions);
        for (const auto& Entry : Library.Chips) Entry.Program.AppendCommands(CommandOptions);
        for (const auto& Entry : Library.Templates) Entry.Program.AppendCommands(CommandOptions);
        Panel = EAIPanel::Commands;
        Page = 0;
        return;
    }
    if (Op == E::Param && Ref)
    {
        Param = Value;
        Page = 0;
        Panel = EAIPanel::Params;
        return;
    }
    FAIEditState Before = Snapshot();
    const bool WasFolded = Folded;
    if (Op == E::BindCommand)
    {
        if (Block != B::Modifier || !CommandOptions.IsValidIndex(Value) ||
            !FAIRule::ValidCommandName(CommandOptions[Value]))
            return;
        R.Modifier = {FAIRef::Command};
        R.CommandName = CommandOptions[Value];
        Panel = EAIPanel::Blocks;
        Page = 0;
    }
    else if (Op == E::Install && Block == B::Condition && FAIRef{Value}.Join())
    {
        if (R.Conditions.Num() < 3)
            return;
        const int32 At = Socket > 0 && Socket < R.Conditions.Num() ? Socket-1 : R.Conditions.Num()-2;
        R.Conditions[At].Id = Value;
    }
    else if (Op == E::Install)
    {
        const auto* Row = Catalog.Table(Block).Rows.Find(Value);
        if (!Row || FAIRef{Value}.Join())
            return;
        if (!Ref && Block == B::Condition && R.Conditions.Num() < 9)
        {
            if (!R.Conditions.IsEmpty())
                R.Conditions.Add({FAIRef::And});
            Socket = R.Conditions.AddDefaulted();
            Ref = Selected();
        }
        if (!Ref && Block == B::Action && R.Actions.Num() < 4)
        {
            Socket = R.Actions.AddDefaulted();
            Ref = Selected();
        }
        if (!Ref)
            return;
        if (Ref->Id != Value)
            *Ref = {Value};
        Page = 0;
        Param = 0;
        Panel = Row->Params.Num() ? EAIPanel::Params : EAIPanel::Blocks;
    }
    else if (Op == E::Value && Ref)
    {
        const auto& Params = Catalog.Table(Block).Rows.FindChecked(Ref->Id).Params;
        if (!Params.IsValidIndex(Param) || !Params[Param].Options.Contains(Value))
            return;
        (Param ? Ref->B : Ref->A) = Value;
        if (++Param >= Params.Num() || (Param == 1 && Ref->B != INDEX_NONE))
            Panel = EAIPanel::Blocks;
    }
    else if (Op == E::Clear && Ref)
    {
        if (Block == B::Condition)
        {
            const int32 Start = Socket ? Socket - 1 : 0;
            R.Conditions.RemoveAt(Start, R.Conditions.Num() > 1 ? 2 : 1);
            Socket = 0;
        }
        else if (Block == B::Action && R.Actions.Num() > 1)
        {
            R.Actions.RemoveAt(Socket);
            Socket = 0;
        }
        else if (Block == B::Target || Block == B::Modifier || Block == B::Trigger || Block == B::Action)
            *Ref = {};
        else
            return;
        Panel = EAIPanel::Blocks;
    }
    else if (Op == E::Join && R.Conditions.IsValidIndex(Value) && R.Conditions[Value].Join())
    {
        auto& Id = R.Conditions[Value].Id;
        Id = Id == FAIRef::And ? FAIRef::Or : FAIRef::And;
    }
    else if (Op == E::MoveAction)
    {
        const int32 From = Value/2;
        const int32 To = From + (Value%2 ? 1 : -1);
        if (!R.Actions.IsValidIndex(From) || !R.Actions.IsValidIndex(To))
            return;
        R.Actions.Swap(From,To);
    }
    else
    {
        if (Op == E::Add && !RulesFull())
        {
            Rule = Rules.AddDefaulted();
            Rules[Rule].Actions.Add({3});
            Rules[Rule].Target = {9};
            Choose(B::Trigger,0);
        }
        else if (Op == E::CopyRule && !RulesFull() && Rules.IsValidIndex(Value))
        {
            // Read from the snapshot so insertion cannot invalidate the source.
            Rule = Rules.Insert(Before.Program.Rules[Value], Value + 1);
        }
        else if (Op == E::Remove && Rules.Num() > 1 && Rules.IsValidIndex(Value))
        {
            Rules.RemoveAt(Value);
            Rule = FMath::Min(Rule - (Value < Rule ? 1 : 0), Rules.Num() - 1);
        }
        else if (Op == E::Up || Op == E::Down || Op == E::MoveTo)
        {
            const int32 From = Op == E::MoveTo ? Value / FAIProgram::MaxRules : Value;
            const int32 To = Op == E::MoveTo ? Value % FAIProgram::MaxRules : From + (Op == E::Up ? -1 : 1);
            if (!Rules.IsValidIndex(From) || !Rules.IsValidIndex(To) || From == To)
                return;
            auto Moved = MoveTemp(Rules[From]);
            Rules.RemoveAt(From);
            Rules.Insert(MoveTemp(Moved),To);
            if (Rule == From) Rule = To;
            else if (From < Rule && To >= Rule) --Rule;
            else if (From > Rule && To <= Rule) ++Rule;
        }
        else return;
        Panel = EAIPanel::Blocks;
        Reveal = true;
    }
    if ((Op == E::Install || Op == E::Clear) && Block == B::Modifier)
        R.CommandName.Reset();
    Remember(MoveTemp(Before));
    if (Op == E::Add || Op == E::CopyRule || Op == E::Install || Op == E::BindCommand)
        Folded = false;
    Reveal |= WasFolded != Folded;
    Highlight = Op == E::Add;
    if (Panel != EAIPanel::Params)
        Socket = Block == B::Condition ? Rules[Rule].Conditions.Num() : 0;
    Chip = -1;
    TemplateIndex = -1;
    Dirty = true;
    Draft.TemplateId = 0;
    for (int32 I = 0; I < Rules.Num(); ++I)
        Rules[I].Id = I + 1;
    // Required sockets may be empty while editing. Keep every card's status local
    // even if normal program validation would stop at the first missing field.
    for (auto& Line : Rules)
    {
        FAIProgram Check;
        Check.Rules.Add(Line);
        Line.Complete = Catalog.Validate(Check) && Check.Rules[0].Complete;
    }
}

FString FAIEditor::ParamLabel(const FAICatalog& Catalog, EAIBlock Type, const FAIRef& R, int32 P, int32 Value) const
{
    if (Value < 0)
        return TEXT("待填");
    const auto* Row = Catalog.Table(Type).Rows.Find(R.Id);
    if (Row && Row->Params.IsValidIndex(P))
        if (const auto* EnumLabel = Catalog.Names[Row->Params[P].Kind].Find(Value))
            return *EnumLabel;
    const int32 Id = R.Id;
    if (!P && ((Type == EAIBlock::Condition && ((Id >= 21 && Id <= 24) || Id == 27 || Id == 28)) ||
        (Type == EAIBlock::Action && Id <= 2)))
    {
        if (Value == 0) return TEXT("任意技能");
        if (Value == 5) return TEXT("特性");
        if (Value == 6) return TEXT("高阶特性");
        return FString::Printf(TEXT("技能%d"), Value);
    }
    if (Type == EAIBlock::Action && Id >= 5)
    {
        static const TCHAR* Dir[] = {TEXT(""), TEXT("左上"), TEXT("左"), TEXT("左下"), TEXT("右上"), TEXT("右"), TEXT("右下")};
        static const TCHAR* Site[] = {TEXT(""), TEXT("任何"), TEXT("基地"), TEXT("金矿"), TEXT("防御塔"), TEXT("兵营")};
        if (Id == 5 && Value < 7) return Dir[Value];
        if ((Id == 6 || Id == 8 || Id == 9 || Id == 15 || Id == 16) && Value < 6) return Site[Value];
        return Value == 1 ? TEXT("任何") : Value == 2 ? TEXT("我方") : TEXT("敌方");
    }
    return FString::FromInt(Value);
}

FString FAIEditor::Label(const FAICatalog& Catalog, EAIBlock Type, const FAIRef& R) const
{
    const auto* Row = Catalog.Table(Type).Rows.Find(R.Id);
    if (!Row)
        return TEXT("添加");
    FString Caption = Row->Name;
    for (int32 I = 0; I < Row->Params.Num(); ++I)
    {
        const auto Value = ParamLabel(Catalog, Type, R, I, I ? R.B : R.A);
        Caption.ReplaceInline(*FString::Printf(TEXT("{%d}"), I + 1), *Value);
        if (I == 0)
            for (const TCHAR* Token : {TEXT("{}"),TEXT("{c}"),TEXT("{f}")})
                Caption.ReplaceInline(Token, *Value);
    }
    Caption.ReplaceInline(TEXT("技能技能"), TEXT("技能"));
    Caption.ReplaceInline(TEXT("技能任意技能"), TEXT("任意技能"));
    return Caption;
}

FString FAIEditor::TowerLabel(const FAICatalog& Catalog, const FAIRef& Ref) const
{
    FString Title = Label(Catalog, EAIBlock::Target, Ref);
    Title.RemoveFromStart(TEXT("选择可选目标"));
    Title.RemoveFromStart(TEXT("选择"));
    if (Ref.Id != 2) Title.RemoveFromEnd(TEXT("的目标"));
    Title.ReplaceInline(TEXT("大于等于"), TEXT("≥"));
    Title.ReplaceInline(TEXT("待填"), TEXT("…"));
    return Title;
}

FString FAIEditor::ShortAITitle(FString Name)
{
    int32 Cut;
    if (Name.FindChar(TEXT('：'), Cut) || Name.FindChar(TEXT('，'), Cut))
        Name.LeftInline(Cut);
    return Name;
}

FString FAIEditor::Title(const FBattle& G, int32 Card) const
{
    const auto Id = Library.Equipped.FindRef(G.Cards[Card].Id);
    for (const auto& E : Library.Chips)
        if (Id == E.Id)
            return E.Id.StartsWith(TEXT("unit-")) ? E.Name : E.DisplayName();
    return ShortAITitle(G.AI.Titles.FindRef(G.AI.Default(G.Cards[Card].JobId).TemplateId));
}
}

namespace
{
const FEditableTextBoxStyle& AIRuleInputStyle()
{
    static const FEditableTextBoxStyle Style = []
    {
        auto Result = FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
        const auto Face = MakeShared<FCompositeFont>(FName(TEXT("Bold")),
            FPaths::ProjectContentDir() / TEXT("B/fonts/lobby-sc.ttf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
        const auto Ink = FLinearColor::FromSRGBColor(FColor(75,43,24));
        const auto Paper = FLinearColor::FromSRGBColor(FColor(255,235,185));
        FSlateRoundedBoxBrush Field(Paper, 8.f, Ink, 2.f);
        FSlateRoundedBoxBrush Focus(Paper, 8.f, FLinearColor::FromSRGBColor(FColor(246,166,42)), 3.f);
        Result.SetFont(FSlateFontInfo(Face,14)).SetForegroundColor(Ink).SetFocusedForegroundColor(Ink)
              .SetBackgroundColor(FLinearColor::White).SetBackgroundImageNormal(Field)
              .SetBackgroundImageHovered(Focus).SetBackgroundImageFocused(Focus);
        return Result;
    }();
    return Style;
}

FString AIPath() { return FPaths::ProjectSavedDir() / TEXT("zcds.ai.library.v1.json"); }
}
void AZBattleHUD::RestoreAI()
{
    FString Data;
    if (!FFileHelper::LoadFileToString(Data, *AIPath()))
        return;
    if (AIEditor.Library.Decode(Game.AI, Data))
        AIEditor.Library.Apply(Game);
    else
        Message(TEXT("AI 存档无法读取，已使用职业默认规则"));
}

void AZBattleHUD::CloseAINameInput()
{
    if (!AINameOverlay)
        return;
    if (auto* Viewport = GetWorld()->GetGameViewport())
        Viewport->RemoveViewportWidgetContent(AINameOverlay.ToSharedRef());
    AINameInput.Reset();
    AINameOverlay.Reset();
}

bool AZBattleHUD::SaveAI(ZGame::FAILibrary&& Copy)
{
    if (!Preview)
    {
        const auto File = AIPath();
        const auto Temp = File + TEXT(".tmp");
        if (!FFileHelper::SaveStringToFile(Copy.Encode(Game.AI), *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
            || !IFileManager::Get().Move(*File, *Temp, true))
        {
            Message(TEXT("AI 存档写入失败，原方案未变"));
            return false;
        }
    }
    AIEditor.Library = MoveTemp(Copy);
    return true;
}

void AZBattleHUD::EditAI(ZGame::EAIEdit Op, int32 Index)
{
    using namespace ZGame;
    using E = EAIEdit;
    using P = EAIPanel;
    auto& UI = AIEditor;
    auto& Lib = UI.Library;
    if (Op == E::OpenTower && !UI.Open && Pane == 2 && Game.TowerRoot(Index) != INDEX_NONE)
    {
        ClearTip();
        NoticeTime = 0;
        UI.Open = true;
        UI.TowerKind = Index;
        const auto* Custom = Lib.TowerTargets.Find(Index);
        UI.TowerDraft = Custom ? *Custom : FAIRef{Game.Towers[Game.TowerRoot(Index)]->GetIntegerField(TEXT("seek"))};
        UI.Choose(EAIBlock::Target, 0);
        return;
    }
    if (UI.TowerKind)
    {
        // Towers have one target reference, never a rule chain or a unit template.
        auto Close = [&] { UI.TowerKind = 0; UI.Open = false; };
        if (Op == E::Back || Op == E::Dismiss)
            Close();
        else if (Op == E::Install && Game.AI.TowerTarget(Index))
        {
            if (Index != UI.TowerDraft.Id)
                UI.TowerDraft = {Index};
        }
        else if (Op == E::Value)
        {
            const FAIRef Target{UI.TowerDraft.Id, Index};
            if (Game.AI.ValidTowerTarget(Target))
                UI.TowerDraft = Target;
        }
        else if (Op == E::Equip || Op == E::Default)
        {
            FAILibrary Copy = Lib;
            if (Op == E::Default)
                Copy.TowerTargets.Remove(UI.TowerKind);
            else if (Game.AI.ValidTowerTarget(UI.TowerDraft))
                Copy.TowerTargets.Add(UI.TowerKind, UI.TowerDraft);
            else
                return Message(TEXT("请先选好目标和参数"));
            if (!SaveAI(MoveTemp(Copy))) return;
            Lib.Apply(Game);
            Close();
            Message(Op == E::Default ? TEXT("已恢复默认目标") : TEXT("已装备防御塔 AI"));
        }
        return;
    }
    if (!Game.Cards.IsValidIndex(Inspect)) return;
    const auto& C = Game.Cards[Inspect];
    if (Op == E::Open)
    {
        ClearTip();
        const int32 Chip = Lib.Chips.IndexOfByPredicate([&](const FAIEntry& Item)
            { return Item.Id == Lib.Equipped.FindRef(C.Id); });
        UI.Load(Game.ProgramFor(0, Inspect), UI.Title(Game, Inspect), Chip);
        UI.Undo.Reset();
        UI.Redo.Reset();
        AIGrid.Offset = AIChain.Offset = 0;
        return;
    }
    if (!UI.Open)
        return;
    if (UI.Panel == P::Rename || UI.Panel == P::NameCommand)
    {
        const bool NamingCommand = UI.Panel == P::NameCommand;
        if (Op == E::SaveName && AINameInput)
        {
            const FString Value = AINameInput->GetText().ToString().TrimStartAndEnd();
            if (NamingCommand)
            {
                if (!FAIRule::ValidCommandName(Value))
                {
                    Message(TEXT("请输入 1 到 8 个字的指令名"));
                    FSlateApplication::Get().SetKeyboardFocus(AINameInput);
                    return;
                }
                UI.Edit(E::BindCommand, UI.CommandOptions.AddUnique(Value), Game.AI);
            }
            else if (Value != UI.Name)
            {
                if (Value.IsEmpty() || Value.Len() > 12)
                {
                    Message(Value.IsEmpty() ? TEXT("请输入 AI 名称") : TEXT("AI 名称最多 12 个字"));
                    FSlateApplication::Get().SetKeyboardFocus(AINameInput);
                    return;
                }
                UI.Remember(UI.Snapshot());
                UI.Name = Value;
                UI.Chip = INDEX_NONE;
                UI.Dirty = true;
            }
        }
        CloseAINameInput();
        NoticeTime = 0;
        UI.Panel = NamingCommand && Op != E::SaveName ? P::Commands : P::Blocks;
        return;
    }
    if (Op == E::ConfirmBack)
    {
        UI.Open = false;
        return;
    }
    if (Op == E::Back || Op == E::Dismiss)
    {
        if (UI.Help)
            UI.Help = false;
        else if (UI.Panel == P::DeleteCommand)
        {
            UI.Panel = P::Commands;
            UI.PendingCommand = INDEX_NONE;
            return;
        }
        else if (UI.Panel == P::Overwrite || UI.Panel == P::DeleteTemplate)
        {
            UI.Panel = UI.Panel == P::Overwrite ? P::Save : P::Library;
            UI.PendingTemplate = INDEX_NONE;
        }
        else if (UI.Panel != P::Blocks)
        {
            UI.Sandbox.Reset();
            UI.Panel = P::Blocks;
        }
        else if (Op == E::Back)
        {
            if (UI.Dirty)
                UI.Panel = P::Leave;
            else
                UI.Open = false;
        }
        UI.Page = 0;
        return;
    }
    if (Op == E::AskDeleteCommand && UI.Panel == P::Commands && UI.CommandOptions.IsValidIndex(Index))
    {
        UI.PendingCommand = Index;
        UI.Panel = P::DeleteCommand;
        return;
    }
    if (Op == E::ConfirmDeleteCommand && UI.Panel == P::DeleteCommand && UI.CommandOptions.IsValidIndex(UI.PendingCommand))
    {
        const FString Name = UI.CommandOptions[UI.PendingCommand];
        const bool DeleteRules = Index == 1;
        FAILibrary Copy = Lib;
        bool Changed = false;
        for (auto* Entries : {&Copy.Chips, &Copy.Templates})
            for (auto& Entry : *Entries)
                Changed |= Entry.Program.RemoveCommand(Name, DeleteRules);
        if (Changed)
        {
            if (!SaveAI(MoveTemp(Copy))) return;
            Lib.Apply(Game);
        }
        UI.ForgetCommand(Name, DeleteRules);
        return;
    }
    if (Op == E::Rename || (Op == E::NewCommand && UI.Panel == P::Commands))
    {
        auto* Viewport = GetWorld()->GetGameViewport();
        if (!Viewport)
            return;
        NoticeTime = 0;
        const bool NamingCommand = Op == E::NewCommand;
        UI.Panel = NamingCommand ? P::NameCommand : P::Rename;
        // Only the text field takes Slate input. The HUD owns Save and swallows outside clicks.
        AINameOverlay = SNew(SScaleBox).Stretch(EStretch::ScaleToFit).Visibility(EVisibility::SelfHitTestInvisible)
        [
            SNew(SBox).WidthOverride(1334).HeightOverride(750).Visibility(EVisibility::SelfHitTestInvisible)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(398).HeightOverride(46)
                [
                    SAssignNew(AINameInput, SEditableTextBox)
                    .Text(NamingCommand ? FText::GetEmpty() : FText::FromString(UI.Name))
                    .HintText(FText::FromString(NamingCommand ? TEXT("例如 冲锋、集结，最多 8 个字") : TEXT("最多 12 个字")))
                    .Style(&AIRuleInputStyle())
                    .SelectAllTextWhenFocused(true)
                    .ClearKeyboardFocusOnCommit(false)
                    .OnKeyDownHandler_Lambda([Weak = TWeakObjectPtr<AZBattleHUD>(this)](const FGeometry&, const FKeyEvent& Event)
                    {
                        if (Event.GetKey() != EKeys::Escape || !Weak.IsValid())
                            return FReply::Unhandled();
                        Weak->EditAI(E::Dismiss, 0);
                        return FReply::Handled();
                    })
                ]
            ]
        ];
        Viewport->AddViewportWidgetContent(AINameOverlay.ToSharedRef(), 10);
        FSlateApplication::Get().SetKeyboardFocus(AINameInput);
        return;
    }
    if (Op == E::Search)
    {
        const auto& Geo = Interface->GetCachedGeometry();
        const auto Local = (Origin + Pointer * Ratio) * (Geo.GetLocalSize().X / Screen.X);
        const auto At = Geo.LocalToAbsolute(Local) - FVector2D(155,0);
        TSharedPtr<SEditableTextBox> Input;
        const auto Popup = SNew(SBox).WidthOverride(310).HeightOverride(48)
        [
            SAssignNew(Input,SEditableTextBox)
            .Style(&AIRuleInputStyle())
            .HintText(FText::FromString(TEXT("搜索指令")))
            .Text(FText::FromString(UI.Query))
            .SelectAllTextWhenFocused(true)
            .OnTextChanged_Lambda([Weak = TWeakObjectPtr<AZBattleHUD>(this)](const FText& Text)
            {
                if (Weak.IsValid())
                {
                    Weak->AIEditor.Query = Text.ToString().TrimStartAndEnd();
                    Weak->AIEditor.ResetGrid = true;
                }
            })
            .OnTextCommitted_Lambda([](const FText&, ETextCommit::Type How)
            {
                if (How == ETextCommit::OnEnter)
                    FSlateApplication::Get().DismissAllMenus();
            })
        ];
        FSlateApplication::Get().PushMenu(Interface->TakeWidget(), FWidgetPath(), Popup, At,
            FPopupTransitionEffect(FPopupTransitionEffect::TypeInPopup), true);
        FSlateApplication::Get().SetKeyboardFocus(Input);
        return;
    }
    if (UI.Sandbox)
    {
        if (Op == E::ToggleCommand)
            UI.Sandbox->ToggleCommand(0, Index);
        else if (Op == E::Pause)
            UI.Paused = !UI.Paused;
        else if (Op == E::Next)
        {
            UI.Paused = true;
            UI.Advance();
        }
        else if (Op == E::Scenario || Op == E::Restart)
            UI.Simulate(Game, Inspect, Op == E::Restart ? UI.Preset : Index);
        return;
    }
    if ((Op == E::Sandbox || Op == E::Save || Op == E::Equip) &&
        UI.Draft.Rules.ContainsByPredicate([](const FAIRule& R)
        {
            return !R.Trigger.Id || R.Actions.IsEmpty() || !R.Actions[0].Id;
        }))
        return Message(TEXT("请先补全触发和行为"));
    if (Op == E::Sandbox)
    {
        AITemplates.Offset = 0;
        if (!UI.Simulate(Game, Inspect, UI.Preset))
            Message(TEXT("沙盘配置加载失败"));
        return;
    }
    if (Op == E::Library || Op == E::Save)
    {
        NoticeTime = 0;
        UI.Panel = Op == E::Save ? P::Save : P::Library;
        AITemplates.Offset = 0;
        UI.PendingTemplate = INDEX_NONE;
        UI.Help = false;
        return;
    }
    if (Op == E::Load || Op == E::LoadTemplate || Op == E::LoadLegacy)
    {
        if (UI.Panel != P::Library)
            return;
        auto Before = UI.Snapshot();
        if (Op == E::Load && Game.AI.Templates.Contains(Index))
            UI.Load(Game.AI.Templates.FindChecked(Index), UI.ShortAITitle(Game.AI.Titles.FindRef(Index)));
        else if (Op == E::LoadTemplate && Lib.Templates.IsValidIndex(Index))
            UI.Load(Lib.Templates[Index].Program, Lib.Templates[Index].Name, INDEX_NONE, Index);
        else if (Op == E::LoadLegacy && Lib.Chips.IsValidIndex(Index) && !Lib.Chips[Index].Id.StartsWith(TEXT("unit-")))
            UI.Load(Lib.Chips[Index].Program, Lib.Chips[Index].DisplayName(), Index);
        else return;
        UI.Remember(MoveTemp(Before));
        UI.ResetGrid = true;
        AIChain.Offset = 0;
        return;
    }
    if (Op == E::AskOverwrite || Op == E::AskDeleteTemplate)
    {
        const bool Overwrite = Op == E::AskOverwrite;
        if (UI.Panel != (Overwrite ? P::Save : P::Library) || !Lib.Templates.IsValidIndex(Index))
            return;
        UI.PendingTemplate = Index;
        UI.Panel = Overwrite ? P::Overwrite : P::DeleteTemplate;
        return;
    }
    if (Op == E::ConfirmTemplate)
    {
        if ((UI.Panel != P::Overwrite && UI.Panel != P::DeleteTemplate) || !Lib.Templates.IsValidIndex(UI.PendingTemplate))
            return;
        Index = UI.PendingTemplate;
    }
    else if (Op == E::NewTemplate)
    {
        if (UI.Panel != P::Save)
            return;
        Index = Lib.Templates.Num();
    }
    else if (Op != E::Equip && Op != E::Default)
    {
        if ((Op == E::Add || Op == E::CopyRule) && UI.RulesFull())
            return Message(FString::Printf(TEXT("最多 %d 条规则"), UI.RuleLimit()));
        if (Op == E::Install && UI.Block == EAIBlock::Condition)
        {
            const auto& Conditions = UI.Draft.Rules[UI.Rule].Conditions;
            if (FAIRef{Index}.Join() && Conditions.Num() < 3)
                return Message(TEXT("请先添加两个条件"));
            if (!FAIRef{Index}.Join() && UI.Socket == Conditions.Num() && Conditions.Num() >= 9)
                return Message(TEXT("已有 5 个条件，请点选要替换的条件"));
        }
        if (Op == E::Install && UI.Folded)
            UI.Reveal = true;
        if (Op == E::Fold && !UI.Folded)
            AIChain.Offset = 0;
        UI.Edit(Op, Index, Game.AI);
        return;
    }
    FAILibrary Copy = Lib;
    const bool Delete = Op == E::ConfirmTemplate && UI.Panel == P::DeleteTemplate;
    const bool SaveOnly = Op == E::NewTemplate || (Op == E::ConfirmTemplate && UI.Panel == P::Overwrite);
    if (Delete)
        Copy.Templates.RemoveAt(Index);
    else if (Op == E::Default)
        Copy.Equipped.Remove(C.Id);
    else if (!SaveOnly && Copy.Chips.IsValidIndex(UI.Chip))
        Copy.Equipped.Add(C.Id, Copy.Chips[UI.Chip].Id);
    else
    {
        auto& Entries = SaveOnly ? Copy.Templates : Copy.Chips;
        // Keep v1 storage compatible. Reapplying an edit replaces only this unit's
        // private program, leaving shared legacy entries and templates intact.
        const FString UnitKey = FString::Printf(TEXT("unit-%d"), C.Id);
        if (!SaveOnly)
        {
            Index = Entries.IndexOfByPredicate([&](const FAIEntry& Entry) { return Entry.Id == UnitKey; });
            if (Index == INDEX_NONE)
                Index = Entries.Num();
        }
        if (!Game.AI.Validate(UI.Draft) || UI.Draft.Rules.IsEmpty())
        {
            Message(TEXT("请检查触发、条件和行为"));
            return;
        }
        if (Index == Entries.Num() && Index < (SaveOnly ? FAILibrary::MaxTemplates : 50))
        {
            auto& Item = Entries.AddDefaulted_GetRef();
            Item.Id = SaveOnly ? FString::Printf(TEXT("t%d"), ++Copy.Sequence) : UnitKey;
        }
        else if (!Entries.IsValidIndex(Index))
        {
            Message(SaveOnly ? TEXT("模板已满，请选择要替换的位置") : TEXT("AI 存档已满，未更改当前方案"));
            return;
        }
        Entries[Index].Name = UI.Name;
        Entries[Index].Program = UI.Draft;
        Entries[Index].Program.TemplateId = 0;
        for (int32 I = 0; I < Entries[Index].Program.Rules.Num(); ++I)
            Entries[Index].Program.Rules[I].Id = I + 1;
        if (!SaveOnly)
            Copy.Equipped.Add(C.Id, Entries[Index].Id);
    }
    if (!SaveAI(MoveTemp(Copy)))
        return;
    if (Op == E::ConfirmTemplate)
    {
        UI.ForgetTemplate(Index, Delete);
        UI.PendingTemplate = INDEX_NONE;
    }
    if (Delete)
    {
        UI.Panel = P::Library;
        return;
    }
    UI.Open = SaveOnly;
    if (SaveOnly)
        UI.Load(Lib.Templates[Index].Program, Lib.Templates[Index].Name, INDEX_NONE, Index);
    else
        Lib.Apply(Game);
    UI.Panel = P::Blocks;
    UI.Page = 0;
    Message(SaveOnly ? TEXT("已保存为模板") :
            Op == E::Default ? TEXT("已恢复职业默认 AI") : TEXT("已保存并应用 AI"));
}
