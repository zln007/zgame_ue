#include "ZAIEditor.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
namespace
{
using Block = EAIBlock;
using Json = TSharedPtr<FJsonValue>;
using Array = TArray<Json>;

bool ParseRef(const Json& Value, Block Kind, const FAICatalog& Catalog, FAIRef& Ref)
{
    if (!Value || Value->IsNull())
    {
        Ref = {};
        return Kind == Block::Modifier || Kind == Block::Target;
    }
    const FRow* Obj = nullptr;
    const Array* Params = nullptr;
    if (!Value->TryGetObject(Obj) || !(*Obj)->TryGetNumberField(TEXT("id"), Ref.Id) ||
        !(*Obj)->TryGetArrayField(TEXT("params"), Params))
        return false;
    const auto* Row = Catalog.Table(Kind).Rows.Find(Ref.Id);
    if (!Row || Params->Num() != Row->Params.Num() || Ref.Join())
        return false;
    for (int32 I = 0; I < Params->Num(); ++I)
    {
        const auto& V = (*Params)[I];
        if (!V->IsNull() && !V->TryGetNumber(I ? Ref.B : Ref.A))
            return false;
    }
    return true;
}

// V1 saves expanded rules without system IDs. Match both the old name and
// the entire rule chain so an edited or renamed plan stays untouched.
void UpgradePreset(const FAICatalog& Catalog, FAIEntry& Entry)
{
    auto& Rules = Entry.Program.Rules;
    if (Rules.Num() != 3 && Rules.Num() != 4)
        return;
    auto IsOriginal = [](const FAIRule& R, FAIRef Condition, FAIRef Target, FAIRef Action)
    {
        return R.Trigger == FAIRef{2} && !R.Modifier.Id && R.Target == Target &&
            R.Actions.Num() == 1 && R.Actions[0] == Action &&
            (Condition.Id ? R.Conditions.Num() == 1 && R.Conditions[0] == Condition : R.Conditions.IsEmpty());
    };
    if (!IsOriginal(Rules[0], {21,0}, {}, {1,0}) || !IsOriginal(Rules.Last(), {}, {9}, {3}))
        return;
    auto Named = [&](const FString& Title)
    {
        return Entry.Name == Title || Entry.Name == FAIEditor::ShortAITitle(Title);
    };
    int32 Preset = 0;
    if (Rules.Num() == 3)
    {
        if (Named(TEXT("回防被入侵的己方格子，攻击最近的目标")) && IsOriginal(Rules[1], {25,1}, {}, {9,1}))
            Preset = 1006;
        else if (Named(TEXT("直取敌方基地，沿途攻击最近的目标")) && IsOriginal(Rules[1], {25,1}, {}, {6,2}))
            Preset = 1002;
        else if (Named(TEXT("抢占敌方领地，沿途攻击最近的目标")) && IsOriginal(Rules[1], {25,1}, {}, {6,1}))
            Preset = 1003;
    }
    else if (Named(TEXT("突袭敌方金矿，沿途攻击最近的敌兵")) &&
             IsOriginal(Rules[1], {}, {FAIRef::NearestEnemyUnit}, {3}) &&
             IsOriginal(Rules[2], {}, {FAIRef::NearestEnemyMine}, {3}))
        Preset = 1004;
    if (!Preset)
        return;
    Rules = Catalog.Templates.FindChecked(Preset).Rules;
    for (int32 I = 0; I < Rules.Num(); ++I)
        Rules[I].Id = I + 1;
}

bool ParseEntries(const Array& List, const FAICatalog& Catalog, TArray<FAIEntry>& Out)
{
    for (const auto& V : List)
    {
        const FRow* Row = nullptr;
        const Array* Rules = nullptr;
        FAIEntry E;
        // Lowering the editor limit must not invalidate an existing library.
        if (!V->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("id"), E.Id) || E.Id.IsEmpty() ||
            Out.ContainsByPredicate([&](const FAIEntry& Entry) { return E.Id == Entry.Id; }) ||
            !(*Row)->TryGetStringField(TEXT("name"), E.Name) || E.Name.IsEmpty() || E.Name.Len() > 24 ||
            !(*Row)->TryGetArrayField(TEXT("rules"), Rules) || Rules->Num() > FAIProgram::MaxRules || Rules->IsEmpty())
            return false;
        for (const auto& Item : *Rules)
        {
            const FRow* Line = nullptr;
            const Array* Conds = nullptr;
            const Array* Links = nullptr;
            const Array* Actions = nullptr;
            auto& R = E.Program.Rules.AddDefaulted_GetRef();
            R.Id = E.Program.Rules.Num();
            if (!Item->TryGetObject(Line) ||
                !ParseRef((*Line)->TryGetField(TEXT("trigger")), Block::Trigger, Catalog, R.Trigger) ||
                !ParseRef((*Line)->TryGetField(TEXT("modifier")), Block::Modifier, Catalog, R.Modifier) ||
                !ParseRef((*Line)->TryGetField(TEXT("target")), Block::Target, Catalog, R.Target) ||
                !(*Line)->TryGetArrayField(TEXT("conds"), Conds) || Conds->Num() > 5 ||
                !(*Line)->TryGetArrayField(TEXT("actions"), Actions) || Actions->Num() > 4 ||
                !(*Line)->TryGetArrayField(TEXT("links"), Links) || Links->Num() != FMath::Max(0, Conds->Num() - 1))
                return false;
            if (R.Modifier.Id == FAIRef::Command && !(*Line)->TryGetStringField(TEXT("command"), R.CommandName))
                return false;
            for (int32 I = 0; I < Conds->Num(); ++I)
            {
                if (I)
                {
                    auto& Link = R.Conditions.AddDefaulted_GetRef();
                    if (!(*Links)[I - 1]->TryGetNumber(Link.Id) || !Link.Join())
                        return false;
                }
                if (!ParseRef((*Conds)[I], Block::Condition, Catalog, R.Conditions.AddDefaulted_GetRef()))
                    return false;
            }
            for (const auto& A : *Actions)
                if (!ParseRef(A, Block::Action, Catalog, R.Actions.AddDefaulted_GetRef()))
                    return false;
        }
        UpgradePreset(Catalog, E);
        if (!Catalog.Validate(E.Program))
            return false;
        Out.Add(MoveTemp(E));
    }
    return true;
}
}

bool FAILibrary::Decode(const FAICatalog& Catalog, const FString& Text)
{
    FRow Root;
    int32 Version = 0;
    const Array* T = nullptr;
    const Array* C = nullptr;
    const FRow* Equip = nullptr;
    FAILibrary Parsed;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root ||
        !Root->TryGetNumberField(TEXT("version"), Version) || Version != 1 ||
        !Root->TryGetNumberField(TEXT("seq"), Parsed.Sequence) || Parsed.Sequence < 0 || Parsed.Sequence >= MAX_int32 - 1000 ||
        !Root->TryGetArrayField(TEXT("templates"), T) || T->Num() > MaxTemplates ||
        !Root->TryGetArrayField(TEXT("chips"), C) || C->Num() > 50 ||
        !Root->TryGetObjectField(TEXT("equip"), Equip) || !ParseEntries(*C, Catalog, Parsed.Chips) ||
        !ParseEntries(*T, Catalog, Parsed.Templates))
        return false;
    for (const auto& Pair : (*Equip)->Values)
    {
        FString Id;
        if (!FString(*Pair.Key).IsNumeric() || !Pair.Value->TryGetString(Id) ||
            !Parsed.Chips.ContainsByPredicate([&](const FAIEntry& Entry) { return Id == Entry.Id; }))
            return false;
        Parsed.Equipped.Add(FCString::Atoi(*Pair.Key), Id);
    }
    // Optional in v1. Discard obsolete or incomplete tower selectors independently of unit programs.
    const FRow* Targets;
    if (Root->TryGetObjectField(TEXT("towerTargets"), Targets))
        for (const auto& Pair : (*Targets)->Values)
        {
            int32 Kind;
            FAIRef Ref;
            if (LexTryParseString(Kind, *Pair.Key) && Kind > 0 && Kind <= 255 &&
                ParseRef(Pair.Value, Block::Target, Catalog, Ref) && Catalog.ValidTowerTarget(Ref))
                Parsed.TowerTargets.Add(Kind, Ref);
        }
    *this = MoveTemp(Parsed);
    return true;
}

FString FAILibrary::Encode(const FAICatalog& Catalog) const
{
    FString Text;
    auto W = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
    auto Ref = [&](Block Type, const FAIRef& R)
    {
        if (!R.Id)
        {
            W->WriteNull();
            return;
        }
        W->WriteObjectStart();
        W->WriteValue(TEXT("id"), R.Id);
        W->WriteArrayStart(TEXT("params"));
        for (int32 I = 0; I < Catalog.Table(Type).Rows.FindChecked(R.Id).Params.Num(); ++I)
        {
            const int32 Value = I ? R.B : R.A;
            if (Value == INDEX_NONE)
                W->WriteNull();
            else
                W->WriteValue(Value);
        }
        W->WriteArrayEnd();
        W->WriteObjectEnd();
    };
    auto Entries = [&](const TCHAR* Key, const TArray<FAIEntry>& EntriesToSave)
    {
        W->WriteArrayStart(Key);
        for (const auto& E : EntriesToSave)
        {
            W->WriteObjectStart();
            W->WriteValue(TEXT("id"), E.Id);
            W->WriteValue(TEXT("name"), E.Name);
            W->WriteArrayStart(TEXT("rules"));
            for (const auto& R : E.Program.Rules)
            {
                W->WriteObjectStart();
                W->WriteIdentifierPrefix(TEXT("trigger"));
                Ref(Block::Trigger, R.Trigger);
                W->WriteIdentifierPrefix(TEXT("modifier"));
                Ref(Block::Modifier, R.Modifier);
                if (R.Modifier.Id == FAIRef::Command)
                    W->WriteValue(TEXT("command"), R.CommandName);
                W->WriteIdentifierPrefix(TEXT("target"));
                Ref(Block::Target, R.Target);
                W->WriteArrayStart(TEXT("conds"));
                for (const auto& X : R.Conditions)
                    if (!X.Join())
                        Ref(Block::Condition, X);
                W->WriteArrayEnd();
                W->WriteArrayStart(TEXT("links"));
                for (int32 I = 1; I < R.Conditions.Num(); ++I)
                    if (!R.Conditions[I].Join())
                        W->WriteValue(R.Conditions[I-1].Join() ? R.Conditions[I-1].Id : FAIRef::And);
                W->WriteArrayEnd();
                W->WriteArrayStart(TEXT("actions"));
                for (const auto& X : R.Actions)
                    Ref(Block::Action, X);
                W->WriteArrayEnd();
                W->WriteObjectEnd();
            }
            W->WriteArrayEnd();
            W->WriteObjectEnd();
        }
        W->WriteArrayEnd();
    };
    W->WriteObjectStart();
    W->WriteValue(TEXT("version"), 1);
    W->WriteValue(TEXT("seq"), Sequence);
    Entries(TEXT("templates"), Templates);
    Entries(TEXT("chips"), Chips);
    if (!TowerTargets.IsEmpty())
    {
        W->WriteObjectStart(TEXT("towerTargets"));
        for (const auto& Pair : TowerTargets)
        {
            W->WriteIdentifierPrefix(FString::FromInt(Pair.Key));
            Ref(Block::Target, Pair.Value);
        }
        W->WriteObjectEnd();
    }
    W->WriteObjectStart(TEXT("equip"));
    for (const auto& Pair : Equipped)
        W->WriteValue(FString::FromInt(Pair.Key), Pair.Value);
    W->WriteObjectEnd();
    W->WriteObjectEnd();
    W->Close();
    return Text;
}

void FAILibrary::Apply(FBattle& Game) const
{
    Game.TowerTargets[0].Reset();
    for (const auto& Pair : TowerTargets)
        if (Game.TowerRoot(Pair.Key) != INDEX_NONE && Game.AI.ValidTowerTarget(Pair.Value))
            Game.TowerTargets[0].Add(Pair.Key, Pair.Value);
    Game.Programs[0].Reset();
    for (const auto& Pair : Equipped)
        if (auto* Entry = Chips.FindByPredicate([&](const FAIEntry& E) { return E.Id == Pair.Value; }))
            Game.Programs[0].Add(Pair.Key, Entry->Program);
}
}
