#include "ZUnitAI.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"

namespace ZGame
{
namespace
{
struct FRuleReader
{
    TConstArrayView<uint8> Bytes;
    int32 P = 0;
    bool OK = true;
    uint8 Byte()
    {
        if (Bytes.IsValidIndex(P))
            return Bytes[P++];
        OK = false;
        return 0;
    }
    uint16 Short()
    {
        const uint16 Lo = Byte();
        return Lo | (uint16(Byte()) << 8);
    }
    uint32 Word()
    {
        const uint32 Lo = Short();
        return Lo | (uint32(Short()) << 16);
    }
    FString Text()
    {
        const int32 Len = Short();
        if (Len > Bytes.Num() - P)
        {
            OK = false;
            return {};
        }
        if (!Len)
            return {};
        FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + P), Len);
        P += Len;
        return FString(Conv.Length(), Conv.Get());
    }
    void Names(TMap<int32, FString>& Out, bool Wide)
    {
        for (int32 N = Byte(); N && OK; --N)
        {
            const int32 Id = Wide ? Short() : Byte();
            if (Out.Contains(Id))
                OK = false;
            Out.Add(Id, Text());
        }
    }
    FAIRef Ref(EAIBlock Block, const FAICatalog& Catalog)
    {
        FAIRef R{Short()};
        const int32 Count = Byte();
        const auto* Row = Catalog.Table(Block).Rows.Find(R.Id);
        if ((R.Id && !Row) || Count != (Row ? Row->Params.Num() : 0))
            OK = false;
        for (int32 I = 0; I < Count && OK; ++I)
        {
            const uint8 Present = Byte();
            const int32 V = int32(Word());
            if (Present > 1 || (Present && !Row->Params[I].Options.Contains(V)))
                OK = false;
            if (Present)
                (I == 0 ? R.A : R.B) = V;
        }
        return R;
    }
};

int32 Arity(EAIBlock Block, int32 Id)
{
    static constexpr int32 Counts[] = {5, FAIRef::Command, FAIRef::TargetIsNotTower, FAIRef::LowestHPInRadius, FAIRef::ReturnToRally};
    if (Block == EAIBlock::Condition && FAIRef{Id}.Join())
        return 0;
    if (Id < 1 || Id > Counts[int32(Block)])
        return -1;
    switch (Block)
    {
    case EAIBlock::Trigger: return Id == 5;
    case EAIBlock::Modifier: return Id != 1 && Id != FAIRef::Command;
    case EAIBlock::Condition:
        if (Id == 2 || Id == 5 || Id == 13 || Id == 14 || Id == 29 ||
            Id == FAIRef::TargetIsTower || Id == FAIRef::TargetIsNotTower)
            return 0;
        return Id == 15 || Id == 17 || Id == 18 || Id == 20 || Id == 23 || Id == 24 || Id == 27 || Id == 28 ? 2 : 1;
    case EAIBlock::Target: return Id == 6 || Id == 7 || Id == 10 || Id == 11 || FAIRef{Id}.RadiusTarget();
    default:
        if (Id == 3 || Id == 4 || Id == FAIRef::Reclaim || Id == FAIRef::FocusAttack || Id == FAIRef::ReturnToRally)
            return 0;
        return (Id >= 10 && Id <= 13) || Id >= 17 ? 2 : 1;
    }
}

bool ReadCatalog(FRuleReader& R, FAICatalog& C)
{
    using B = EAIBlock;
    if (R.Bytes.Num() < 20 || R.Word() != 0x5249415a)
        return false;
    const uint16 Version = R.Short();
    if ((Version != 2 && Version != 3) || R.Short() != 20 ||
        R.Word() != uint32(R.Bytes.Num()))
        return false;
    const uint32 Count = R.Word();
    if (R.Word() != FCrc::MemCrc32(R.Bytes.GetData() + 20, R.Bytes.Num() - 20))
        return false;
    for (int32 I = 1; I <= 3; ++I)
        R.Names(C.Names[I], I == 3);
    for (int32 I = 0; I < 5; ++I)
    {
        auto& Table = C.Tables[I];
        R.Names(Table.Groups, true);
        for (int32 N = R.Short(); N && R.OK; --N)
        {
            const int32 Id = R.Short();
            if (Table.Rows.Contains(Id))
                return false;
            auto& Row = Table.Rows.Add(Id);
            Row.Name = R.Text();
            Row.Tip = R.Text();
            Row.Group = R.Short();
            Row.Subgroup = R.Short();
            const int32 Params = R.Byte();
            if (Params != Arity(B(I), Id))
                return false;
            for (int32 K = 0; K < Params; ++K)
            {
                auto& Param = Row.Params.AddDefaulted_GetRef();
                Param.Kind = R.Byte();
                for (int32 M = R.Byte(); M && R.OK; --M)
                    Param.Options.Add(int32(R.Word()));
                if (Param.Kind > 3 || Param.Options.IsEmpty())
                    return false;
            }
        }
    }
    auto& Modifiers = C.Tables[int32(B::Modifier)].Rows;
    if (Modifiers.Contains(FAIRef::Command) != (Version == 3))
        return false;
    if (Version == 2)
    {
        // Old recordings embed the four numeric modifiers but may contain player commands.
        auto& Command = Modifiers.Add(FAIRef::Command);
        Command.Name = TEXT("战场指令");
    }
    TMap<int32, FAIRule> Rules;
    if (Count != R.Short())
        return false;
    for (uint32 I = 0; I < Count && R.OK; ++I)
    {
        const int32 Id = R.Short();
        if (!Id || Rules.Contains(Id))
            return false;
        auto& Rule = Rules.Add(Id);
        Rule.Id = Id;
        R.Text();
        Rule.Trigger = R.Ref(B::Trigger, C);
        Rule.Modifier = R.Ref(B::Modifier, C);
        if (Rule.Modifier.Id == FAIRef::Command)
        {
            Rule.CommandName = R.Text();
            if (Version == 2 || !FAIRule::ValidCommandName(Rule.CommandName))
                return false;
        }
        for (int32 N = R.Byte(); N && R.OK; --N)
            Rule.Conditions.Add(R.Ref(B::Condition, C));
        Rule.Target = R.Ref(B::Target, C);
        Rule.Actions.Add(R.Ref(B::Action, C));
        if (!Rule.Trigger.Id || !Rule.Actions[0].Id)
            return false;
    }
    for (int32 N = R.Short(); N && R.OK; --N)
    {
        const int32 Id = R.Short();
        if (!Id || C.Templates.Contains(Id))
            return false;
        C.Titles.Add(Id, R.Text());
        auto& Program = C.Templates.Add(Id);
        Program.TemplateId = Id;
        for (int32 M = R.Byte(); M && R.OK; --M)
        {
            const auto* Rule = Rules.Find(R.Short());
            if (!Rule)
                return false;
            Program.Rules.Add(*Rule);
        }
        if (!C.Validate(Program))
            return false;
    }
    for (auto& Table : C.Tables)
        Table.Tip = R.Text();
    for (int32 Id = 1001; Id <= (Version == 3 ? 1011 : 1010); ++Id)
        if (!C.Templates.Contains(Id))
            return false;
    return R.OK && R.P == R.Bytes.Num();
}
}

bool FAIRule::ValidCommandName(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len() > MaxCommandLength || Name != Name.TrimStartAndEnd())
        return false;
    for (TCHAR C : Name)
        if (C < 32 || C == 127 || C == 0x2028 || C == 0x2029)
            return false;
    return true;
}

void FAIProgram::AppendCommands(TArray<FString>& Out) const
{
    for (const auto& R : Rules)
        if (R.Modifier.Id == FAIRef::Command && !R.CommandName.IsEmpty())
            Out.AddUnique(R.CommandName);
}

bool FAIProgram::RemoveCommand(const FString& Name, bool DeleteRules)
{
    bool Changed = false;
    for (int32 I = Rules.Num() - 1; I >= 0; --I)
    {
        auto& R = Rules[I];
        if (R.Modifier.Id != FAIRef::Command || R.CommandName != Name)
            continue;
        Changed = true;
        if (DeleteRules)
            Rules.RemoveAt(I);
        else
        {
            R.Modifier = {};
            R.CommandName.Reset();
        }
    }
    if (!Changed) return false;
    TemplateId = 0;
    // An empty saved program is invalid. Never turn a removed order into a permanent attack.
    if (Rules.IsEmpty())
        Rules.Add({1, {2}, {}, {}, {}, {{2, 0}}});
    for (int32 I = 0; I < Rules.Num(); ++I)
        Rules[I].Id = I + 1;
    return true;
}

bool FAICatalog::ValidateRef(EAIBlock Block, const FAIRef& Ref, bool& Complete) const
{
    const auto* Row = Table(Block).Rows.Find(Ref.Id);
    if (!Row)
        return false;
    for (int32 I = 0; I < 2; ++I)
    {
        const int32 Value = I ? Ref.B : Ref.A;
        if (Value == INDEX_NONE)
            Complete &= !Row->Params.IsValidIndex(I);
        else if (!Row->Params.IsValidIndex(I) || !Row->Params[I].Options.Contains(Value))
            return false;
    }
    return true;
}

bool FAICatalog::TowerTarget(int32 Id) const
{
    // A tower can fire only at enemy troops and towers. No self, friendly, mine or castle orders.
    return Table(EAIBlock::Target).Rows.Contains(Id) && ((Id >= 1 && Id <= 15) || Id == 17 || Id == 18 ||
        Id == FAIRef::NearestEnemyUnit || Id == FAIRef::NearestEnemyTower || Id == FAIRef::NearestInvader);
}

bool FAICatalog::ValidTowerTarget(const FAIRef& Ref) const
{
    bool Complete = true;
    return TowerTarget(Ref.Id) && ValidateRef(EAIBlock::Target, Ref, Complete) && Complete;
}

bool FAICatalog::Validate(FAIProgram& Program) const
{
    using B = EAIBlock;
    if (Program.Rules.Num() > FAIProgram::MaxRules || (Program.TemplateId && !Templates.Contains(Program.TemplateId)))
        return false;
    for (auto& Rule : Program.Rules)
    {
        Rule.Complete = true;
        if (Rule.Modifier.Id == FAIRef::Command ? !FAIRule::ValidCommandName(Rule.CommandName) : !Rule.CommandName.IsEmpty())
            return false;
        auto Valid = [&](B Kind, const FAIRef& Ref) { return ValidateRef(Kind, Ref, Rule.Complete); };
        if (Rule.Id < 0 || !Valid(B::Trigger, Rule.Trigger) || (Rule.Modifier.Id && !Valid(B::Modifier, Rule.Modifier)) ||
            (Rule.Target.Id && !Valid(B::Target, Rule.Target)) || Rule.Actions.IsEmpty() || Rule.Actions.Num() > 4 ||
            Rule.Conditions.Num() > 15)
            return false;
        bool Join = true;
        for (const auto& Ref : Rule.Conditions)
        {
            if (!Valid(B::Condition, Ref) || (Join && Ref.Join()))
                return false;
            Join = Ref.Join();
        }
        if (Join && !Rule.Conditions.IsEmpty())
            return false;
        for (const auto& Ref : Rule.Actions)
            if (!Valid(B::Action, Ref))
                return false;
    }
    return true;
}

bool FAICatalog::Decode(TConstArrayView<uint8> Bytes)
{
    FRuleReader Reader{Bytes};
    FAICatalog Parsed;
    if (!ReadCatalog(Reader, Parsed))
        return false;
    Parsed.SourceHash = FCrc::MemCrc32(Bytes.GetData(), Bytes.Num());
    *this = MoveTemp(Parsed);
    return true;
}

bool FAICatalog::Load()
{
    TArray<uint8> Bytes;
    const FString Path = FPaths::ProjectContentDir() / TEXT("B/config/AiRules.bin");
    if (FFileHelper::LoadFileToArray(Bytes, *Path) && Decode(Bytes))
        return true;
    UE_LOG(LogTemp, Error, TEXT("Missing or invalid ZAIR catalog: %s"), *Path);
    return false;
}

const FAIProgram& FAICatalog::Default(int32 Job) const
{
    // AiProgram.defaultJobTemplate, indexed by property.xlsx job, never by deck position.
    static constexpr int32 Ids[] = {0, 1002, 1001, 1004, 1005, 1007, 1006, 1003, 1002, 1005};
    static const FAIProgram Empty;
    return Job > 0 && Job < UE_ARRAY_COUNT(Ids) && Templates.Contains(Ids[Job]) ? Templates.FindChecked(Ids[Job]) : Empty;
}
}
