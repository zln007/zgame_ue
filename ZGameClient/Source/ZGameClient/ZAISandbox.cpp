#include "ZAIEditor.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ZGame
{
// A private battle uses the same decision, movement and skill code. No editor
// preview can advance the live match, spend its RNG or change an equipped chip.
bool FAIEditor::Simulate(const FBattle& G, int32 Card, int32 Index)
{
    if (!Scenarios)
    {
        FString Data;
        if (!FFileHelper::LoadFileToString(Data, *(FPaths::ProjectContentDir() / TEXT("B/config/AiSandbox.json"))) ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Data), Scenarios) || !Scenarios ||
            Scenarios->GetIntegerField(TEXT("format")) != 4)
        {
            Scenarios.Reset();
            return false;
        }
    }
    const auto& Cases = Scenarios->GetArrayField(TEXT("presets"));
    if (!Cases.IsValidIndex(Index) || !G.AI.Validate(Draft))
        return false;
    const auto& Case = Cases[Index]->AsObject();
    const auto* Found = Scenarios->GetArrayField(TEXT("fields")).FindByPredicate([&](const auto& V)
        { return V->AsObject()->GetStringField(TEXT("size")) == Case->GetStringField(TEXT("size")); });
    if (!Found)
        return false;
    const auto& Field = (*Found)->AsObject();
    const auto& Sides = Case->GetArrayField(TEXT("sides"));
    if (Sides.Num() != 2)
        return false;
    auto Copy = MakeShared<FBattle>(G);
    auto& Sim = *Copy;
    Sim.Programs[0].Reset();
    Sim.Programs[1].Reset();
    Sim.Programs[0].Add(G.Cards[Card].Id, Draft);
    Sim.Deck[0] = {Card};
    auto Map = MakeShared<FJsonObject>();
    Map->SetNumberField(TEXT("id"), 0);
    Map->SetBoolField(TEXT("horizontal"), false);
    Map->SetArrayField(TEXT("cells"), {});
    for (const TCHAR* Key : {TEXT("cols"), TEXT("rows")})
    {
        const int32 N = Field->GetIntegerField(Key);
        if (N < 5 || N > 30)
            return false;
        Map->SetNumberField(Key, N);
    }
    for (const FString& Key : {FString(TEXT("player")), FString(TEXT("enemy"))})
    {
        const auto& Base = Field->GetArrayField(Key);
        if (Base.Num() != 2 || Base[0]->AsNumber() < 1 || Base[0]->AsNumber() >= Map->GetIntegerField(TEXT("rows")) - 1 ||
            Base[1]->AsNumber() < 1 || Base[1]->AsNumber() >= Map->GetIntegerField(TEXT("cols")) - 1)
            return false;
        Map->SetNumberField(Key + TEXT("Row"), Base[0]->AsNumber());
        Map->SetNumberField(Key + TEXT("Col"), Base[1]->AsNumber());
    }
    Sim.Maps.Add(Map);
    Sim.Start(Sim.Maps.Num() - 1, 312);
    Sim.Tick = 0;
    Sim.Gold[0] = Sim.Gold[1] = 0;
    for (auto& Tile : Sim.Tiles)
        Tile.Marker = INDEX_NONE;
    const int32 Mid = Sim.Rows / 2;
    for (int32 Side : {0, 1})
    {
        const auto& Setup = Sides[Side]->AsObject();
        const auto* Level = Scenarios->GetArrayField(TEXT("levels")).FindByPredicate([&](const auto& L)
            { return L->AsObject()->GetIntegerField(TEXT("level")) == Setup->GetIntegerField(TEXT("level")); });
        if (!Level)
            return false;
        const auto& L = (*Level)->AsObject();
        const auto& Units = Setup->GetArrayField(TEXT("units"));
        const auto& Jobs = Setup->GetArrayField(TEXT("jobs"));
        TArray<int32> Choices;
        if (Units.ContainsByPredicate([](const auto& X) { return X->AsString() == TEXT("focus"); }))
            Choices.Add(Card);
        for (const auto& Value : Scenarios->GetArrayField(TEXT("units")))
        {
            const auto& Row = Value->AsObject();
            const int32 Id = Row->GetIntegerField(TEXT("id"));
            if (!Units.ContainsByPredicate([&](const auto& X) { return X->AsString() == FString::Printf(TEXT("S%d"), Id); }))
                continue;
            if (!Jobs.ContainsByPredicate([&](const auto& V) { return V->AsNumber() == Row->GetIntegerField(TEXT("job")); }))
                continue;
            FCard Dummy{};
            Dummy.Name = Row->GetStringField(TEXT("name"));
            Dummy.Id = Id;
            Dummy.JobId = Row->GetIntegerField(TEXT("job"));
            Dummy.RaceId = Row->GetIntegerField(TEXT("race"));
            Dummy.Rank = Row->GetIntegerField(TEXT("rank"));
            Dummy.Attack = Row->GetNumberField(TEXT("atk")) * L->GetNumberField(TEXT("atk"));
            Dummy.HP = Row->GetNumberField(TEXT("hp")) * L->GetNumberField(TEXT("hp"));
            Dummy.Defense = Row->GetNumberField(TEXT("def"));
            Dummy.Knowledge = Row->GetIntegerField(TEXT("knowledge"));
            Dummy.Speed = Row->GetNumberField(TEXT("moveSpeed"));
            Dummy.Interval = 1.f / FMath::Max(.01, Row->GetNumberField(TEXT("atkSpeed")));
            Dummy.Crit = Row->GetNumberField(TEXT("crit")) * .01;
            Dummy.Range = Row->GetNumberField(TEXT("range")) - 1;
            Dummy.Spawn = Row->GetNumberField(TEXT("spawnInterval"));
            Dummy.Flying = Dummy.JobId == 7;
            Dummy.Cap = 3;
            Dummy.BuildingHP = G.Cards[0].BuildingHP;
            Choices.Add(Sim.Cards.Add(MoveTemp(Dummy)));
        }
        if (Choices.IsEmpty())
            return false;
        // Sandbox dummies belong to the two simulated teams. Keep the neutral
        // index range after them before placing either camps or soldiers.
        Sim.PlayerCardCount = Sim.Cards.Num();
        for (auto& Reports : Sim.Reports)
            Reports.SetNum(Sim.Cards.Num());
        const int32 Home = Sim.Castle[Side], Col = Home % Sim.Cols;
        auto Front = [&](int32 Cell) { return (Side ? 1 : -1) * (Cell / Sim.Cols - Home / Sim.Cols); };
        auto Tie = [&](int32 A, int32 B) { return Side ? A > B : A < B; };
        TArray<int32> Ring, Spots;
        for (int32 Cell = 0; Cell < Sim.Tiles.Num(); ++Cell)
        {
            if (Cell == Home || (Cell / Sim.Cols < Mid) != bool(Side))
                continue;
            Spots.Add(Cell);
            if (Sim.Distance(Cell, Home) <= 2)
                Ring.Add(Cell);
        }
        Ring.Sort([&](int32 A, int32 B)
        {
            const int32 D = Sim.Distance(A, Home) - Sim.Distance(B, Home);
            const int32 X = FMath::Abs(A % Sim.Cols - Col) - FMath::Abs(B % Sim.Cols - Col);
            if (D || X) return D ? D < 0 : X > 0;
            return Front(A) != Front(B) ? Front(A) < Front(B) : Tie(A,B);
        });
        int32 K = 0;
        for (const auto& V : Setup->GetArrayField(TEXT("buildings")))
        {
            const ESite Site = V->AsString() == TEXT("mine") ? ESite::Mine :
                V->AsString() == TEXT("tower") ? ESite::Tower : ESite::Camp;
            if (!Ring.IsValidIndex(K))
                return false;
            const int32 At = Ring[K++];
            Spots.Remove(At);
            const int32 Tower = Sim.Towers.IndexOfByPredicate([](const FRow& T) { return T->GetIntegerField(TEXT("level")) == 1; });
            if (!Sim.GMBuild(Side, At, Site, Site == ESite::Camp ? Choices[0] : Tower).IsEmpty())
                return false;
        }
        Spots.Sort([&](int32 A, int32 B)
        {
            if ((Front(A) < 0) != (Front(B) < 0)) return Front(A) >= 0;
            const int32 D = Sim.Distance(A, Home) - Sim.Distance(B, Home);
            const int32 X = FMath::Abs(A % Sim.Cols - Col) - FMath::Abs(B % Sim.Cols - Col);
            if (D || X) return D ? D < 0 : X < 0;
            return Front(A) != Front(B) ? Front(A) > Front(B) : Tie(A,B);
        });
        const int32 Count = Setup->GetIntegerField(TEXT("count"));
        if (Count < 1 || Count > Spots.Num())
            return false;
        for (int32 I = 0; I < Count; ++I)
        {
            const bool Featured = !Side && !I;
            const int32 Cell = Spots[I];
            const int32 Pick = Featured ? Card : Choices[(I - (Side ? 0 : 1)) % Choices.Num()];
            if (!Sim.GMSpawn(Side, Cell, Pick, Pick == Card && G.Cards[Card].Advanced).IsEmpty())
                return false;
            if (Featured)
            {
                auto& U = Sim.Army.Last();
                Focus = U.Serial;
                U.HP *= Case->GetNumberField(TEXT("focusHp"));
            }
        }
    }
    Sandbox = Copy;
    Preset = Index;
    Panel = EAIPanel::Sandbox;
    Duration = Field->GetIntegerField(TEXT("duration")) * BattleTime::Hz;
    Clock = 0;
    Paused = false;
    Matches.Init(0, Draft.Rules.Num());
    return true;
}

void FAIEditor::Advance()
{
    if (!Sandbox || Sandbox->Tick >= Duration || Sandbox->Winner != -2)
    {
        Paused = true;
        return;
    }
    const auto* Before = Sandbox->Soldier(Focus);
    const int32 Count = Before ? Before->AI.Decisions : -1;
    Sandbox->Step();
    const auto* Now = Sandbox->Soldier(Focus);
    if (Now && Now->AI.Decisions != Count && Matches.IsValidIndex(Now->AI.Current))
        ++Matches[Now->AI.Current];
    if (Sandbox->Tick >= Duration || Sandbox->Winner != -2 || !Now)
        Paused = true;
}
}
