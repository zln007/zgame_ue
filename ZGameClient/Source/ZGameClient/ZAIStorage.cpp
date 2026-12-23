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

bool ParseEntries(const Array& List, const FAICatalog& Catalog, TArray<FAIEntry>& Out)
{
    for (const auto& V : List)
    {
        const FRow* Row = nullptr;
        const Array* Rules = nullptr;
        FAIEntry E;
        if (!V->TryGetObject(Row) || !(*Row)->TryGetStringField(TEXT("id"), E.Id) || E.Id.IsEmpty() ||
            Out.ContainsByPredicate([&](const FAIEntry& Entry) { return E.Id == Entry.Id; }) ||
            !(*Row)->TryGetStringField(TEXT("name"), E.Name) || E.Name.IsEmpty() || E.Name.Len() > 24 ||
            !(*Row)->TryGetArrayField(TEXT("rules"), Rules) || Rules->Num() > 5 || Rules->IsEmpty())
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
    Game.Programs[0].Reset();
    for (const auto& Pair : Equipped)
        if (auto* Entry = Chips.FindByPredicate([&](const FAIEntry& E) { return E.Id == Pair.Value; }))
            Game.Programs[0].Add(Pair.Key, Entry->Program);
}
}
