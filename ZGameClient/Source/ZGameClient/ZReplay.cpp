#include "ZMatch.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace ZGame
{
namespace
{
// 3660 frames with both sides at the input cap already require over 2 MiB before setup.
constexpr int32 MaxTapeBytes = 4 * 1024 * 1024;
constexpr uint32 LegacyFormat = 0x5a525002;
constexpr uint32 Format = 0x5a525003;

struct FReplayVersion
{
    EReplayRules Rules;
    uint32 Tag, Hand, Building;
};

constexpr FReplayVersion Versions[] = {
    {EReplayRules::Current, Format, FMatchSetup::HandVersion, FMatchSetup::BuildingVersion},
    {EReplayRules::Hand138Building75, Format, 138, 75}, // Any adjacent enemy building triggered a blast.
    {EReplayRules::Hand137Building74, Format, 137, 74}, // Meteor landings sampled all targets together.
    {EReplayRules::Hand136Building73, Format, 136, 73}, // Before circular skill areas and targeted possession.
    {EReplayRules::Hand135Building72, Format, 135, 72}, // Flanking before the bomber contact fix.
    {EReplayRules::Hand134Building71, Format, 134, 71}, // Prefer stopping behind the fighting rank.
    {EReplayRules::Hand133Building70, Format, 133, 70}, // First-clear steering through contact.
    {EReplayRules::Hand132Building69, Format, 132, 69},
    {EReplayRules::Hand131Building68, Format, 131, 68}, // Last hex-grid matches.
    {EReplayRules::Hand130Building67, Format, 130, 67}, // 3074 only absorbed corpses.
    {EReplayRules::Hand129Building66, Format, 129, 66}, // Before GhostTamer 2013.
    {EReplayRules::Hand128, Format, 128, 66}, // Merges at one star below breakthrough did not refund non-zero companion stars above zero.
    {EReplayRules::Hand127Building65, Format, 127, 65}, // Unit skills without a special tag use fixed/untyped damage.
    {EReplayRules::Hand126, Format, 126, 65}, // Card-built camps started their lifetime and spawning on placement.
    {EReplayRules::Hand126, Format, 125, 64}, // Earlier embedded tables omit cavalryTaken (defaults to 1).
    {EReplayRules::Hand124Building63, Format, 124, 63}, // Command and ordinary rules reserved skills separately.
    {EReplayRules::Hand123Building62, Format, 123, 62}, // Commanded marches could carry the old route across a cell boundary.
    {EReplayRules::Hand122Building61, Format, 122, 61}, // Ten slots and three cards per high rank.
    {EReplayRules::Hand121Building60, Format, 121, 60}, // No player-named trigger modifiers.
    {EReplayRules::Hand120Building59, Format, 120, 59}, // Ranked casts could reuse skills assigned to earlier rules.
    {EReplayRules::Hand119Building58, Format, 119, 58}, // Per-unit cast order and longest-ready mage spells.
    {EReplayRules::Hand118, Format, 118, 58}, // One-hex Undead Court banners lasted eight seconds.
    {EReplayRules::Hand117Building57, Format, 117, 57}, // Fixed decks and one weighted rarity roll.
    {EReplayRules::Hand116, Format, 116, 57}, // Embedded equipment catalog ends at Heavy Armor.
    {EReplayRules::Hand115, Format, 115, 57}, // Permanent towers were operational on placement.
    {EReplayRules::Hand114, Format, 114, 57}, // Courage Bow required another ally at the target.
    {EReplayRules::Hand113, Format, 113, 57}, // Last version with the 90% Royal Workshop price.
    {EReplayRules::Hand113, Format, 112, 57}, // The embedded table retains the former special card.
    {EReplayRules::Hand113, Format, 111, 57}, // No Heavy Armor in the embedded pool.
    // Hand 110 embeds the same rules with a pool that has no terrain cards.
    {EReplayRules::Hand113, Format, 110, 57},
    {EReplayRules::Hand109, Format, 109, 57},
    // The archived hand table selects the timed, manually targeted Life Link.
    {EReplayRules::Hand109, Format, 108, 57},
    {EReplayRules::Hand107, Format, 107, 57},
    {EReplayRules::Hand106, Format, 106, 57},
    {EReplayRules::Hand105, Format, 105, 57},
    // The embedded pre-105 judgment configuration carries its original selection rule.
    {EReplayRules::Hand105, Format, 104, 57},
    {EReplayRules::Hand103, Format, 103, 57},
    {EReplayRules::Hand102, Format, 102, 57},
    {EReplayRules::Hand105, Format, 101, 57},
    // Version 100 embeds its original hand table. Empty rule state preserves its digest.
    {EReplayRules::Hand105, Format, 100, 57},
    {EReplayRules::Hand99Building56, Format, 99, 56},
    {EReplayRules::Hand98Building55, LegacyFormat, 98, 55},
};

const FReplayVersion* FindVersion(uint32 Tag, uint32 Number)
{
    for (const auto& V : Versions)
        if (V.Tag == Tag && (V.Hand == Number || V.Building == Number)) return &V;
    return nullptr;
}

// Bound each field before allocating. No file paths are accepted from the recording.
void Blob(FArchive& Ar, TArray<uint8>& Bytes, int32 Limit)
{
    if (Ar.IsError()) return;
    int32 Size = Bytes.Num();
    Ar << Size;
    if (Ar.IsError() || Size <= 0 || Size > Limit || (Ar.IsLoading() && Size > Ar.TotalSize() - Ar.Tell()))
    {
        Ar.SetError();
        return;
    }
    if (Ar.IsLoading()) Bytes.SetNumUninitialized(Size);
    Ar.Serialize(Bytes.GetData(), Size);
}

void ConfigText(FArchive& Ar, FString& Text, int32 Limit)
{
    TArray<uint8> Bytes;
    if (Ar.IsSaving())
    {
        FTCHARToUTF8 Encoded(*Text);
        Bytes.Append(reinterpret_cast<const uint8*>(Encoded.Get()), Encoded.Length());
    }
    Blob(Ar, Bytes, Limit);
    if (Ar.IsLoading() && !Ar.IsError())
    {
        FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
        Text = FString(Decoded.Length(), Decoded.Get());
    }
}

void ArchiveConfig(FArchive& Ar, FMatchTape& Tape)
{
    if (Ar.IsError()) return;
    if (Ar.IsSaving() && !Tape.Sources) { Ar.SetError(); return; }
    auto S = Ar.IsSaving() ? MakeShared<FBattleSources>(*Tape.Sources) : MakeShared<FBattleSources>();
    ConfigText(Ar, S->Landscape, 1024 * 1024);
    ConfigText(Ar, S->Hand, 256 * 1024);
    ConfigText(Ar, S->Equipment, 256 * 1024);
    Blob(Ar, S->AI, 256 * 1024);
    if (Ar.IsLoading() && !Ar.IsError()) Tape.Sources = S;
}

// All collections use explicit upper bounds before allocation. Numeric fields use explicit integer widths.
template<class T, class F>
void Items(FArchive& Ar, TArray<T>& Values, int32 Max, F Visit)
{
    int32 N = Values.Num();
    Ar << N;
    if (Ar.IsError() || N < 0 || N > Max)
    {
        Ar.SetError();
        return;
    }
    if (Ar.IsLoading())
        Values.SetNum(N);
    for (T& V : Values)
    {
        if (Ar.IsError()) break;
        Visit(V);
    }
}

void Code(FArchive& Ar, FMatchTape& Tape)
{
    auto& Setup = Tape.Setup;
    uint32 Tag = 0, Rules = 0;
    if (Ar.IsSaving())
        for (const auto& V : Versions)
            if (V.Rules == Setup.ReplayRules)
            {
                Tag = V.Tag;
                Rules = Setup.HandMode ? V.Hand : V.Building;
                break;
            }
    Ar << Tag << Rules << Setup.Config << Setup.MapId << Setup.Seed;
    const auto* Version = FindVersion(Tag, Rules);
    if (Ar.IsError() || !Version) { Ar.SetError(); return; }
    Setup.ReplayRules = Version->Rules;
    Setup.HandMode = Rules == Version->Hand;
    int32 Frames = Tape.Hashes.Num();
    if (!Setup.Legacy())
    {
        int32 Online = int32(Tape.Online);
        Ar << Tape.Winner << Frames << Online;
        if (Ar.IsError() || Frames < 1 || Frames > BattleTime::MaxSteps || Tape.Winner < -2 ||
            Tape.Winner > 1 || (Online != 0 && Online != 1))
        {
            Ar.SetError();
            return;
        }
        Tape.Online = Online != 0;
    }
    auto Flag = [&](bool& B)
    {
        uint8 V = B;
        Ar << V;
        if (V > 1) Ar.SetError();
        B = V != 0;
    };
    auto Ref = [&](FAIRef& R) { Ar << R.Id << R.A << R.B; };
    auto Rule = [&](FAIRule& R)
    {
        Ar << R.Id;
        Ref(R.Trigger);
        Ref(R.Modifier);
        if (R.Modifier.Id == FAIRef::Command)
        {
            if (!FBattle::NamedCommands(Setup.ReplayRules)) { Ar.SetError(); return; }
            ConfigText(Ar, R.CommandName, FAIRule::MaxCommandLength * 4);
            if (!FAIRule::ValidCommandName(R.CommandName)) { Ar.SetError(); return; }
        }
        Ref(R.Target);
        Items(Ar, R.Conditions, 15, Ref);
        Items(Ar, R.Actions, 4, Ref);
    };
    for (int32 Side : {0, 1})
    {
        Flag(Setup.Auto[Side]);
        if (Setup.HandMode)
        {
            int32 Race = int32(Setup.CastleRaces[Side]);
            Ar << Race;
            Setup.CastleRaces[Side] = ECastleRace(Race);
            if (!CastleTraits::Valid(Setup.CastleRaces[Side])) Ar.SetError();
            auto& Set = Setup.Loadouts[Side];
            for (int32& Id : Set.Ids) Ar << Id;
            for (int32& Kind : Setup.TowerSets[Side].Kinds) Ar << Kind;
            if (!Set.Valid()) Ar.SetError();
        }
        Items(Ar, Setup.Deck[Side], FBattle::DeckLimits(Setup.ReplayRules).Size, [&](int32& Id) { Ar << Id; });
        auto& Programs = Setup.Programs[Side];
        TArray<int32> Keys;
        auto& Targets = Setup.TowerTargets[Side];
        Targets.GetKeys(Keys);
        Keys.Sort();
        Items(Ar, Keys, 255, [&](int32& Key)
        {
            Ar << Key;
            if (Ar.IsLoading() && Targets.Contains(Key))
            {
                Ar.SetError();
                return;
            }
            Ref(Targets.FindOrAdd(Key));
        });
        Keys.Reset();
        Programs.GetKeys(Keys);
        Keys.Sort();
        Items(Ar, Keys, 128, [&](int32& Key)
        {
            Ar << Key;
            if (Ar.IsLoading() && Programs.Contains(Key))
            {
                Ar.SetError();
                return;
            }
            auto& P = Programs.FindOrAdd(Key);
            Ar << P.TemplateId;
            Items(Ar, P.Rules, FAIProgram::MaxRules, Rule);
        });
    }
    Items(Ar, Setup.Levels, 512, [&](FMatchSetup::FLevel& L)
    {
        Ar << L.Id << L.Stars;
        Flag(L.Advanced);
    });
    Items(Ar, Tape.Hashes, BattleTime::MaxSteps, [&](uint32& H) { Ar << H; });
    Items(Ar, Tape.Inputs, BattleTime::MaxSteps * 2 * FMatchSession::CommandsPerSide, [&](FMatchCommand& C)
    {
        uint8 Op = uint8(C.Input.Op);
        Ar << C.Tick << C.Side << C.Sequence << Op << C.Input.A << C.Input.B;
        C.Input.Op = EMatchOp(Op);
    });
    if (!Setup.Legacy())
    {
        if (Frames != Tape.Hashes.Num()) Ar.SetError();
        ArchiveConfig(Ar, Tape);
    }
}
}

FString FMatchTape::LastPath()
{
    return FPaths::ProjectSavedDir() / TEXT("Replays/Last.zrp");
}

bool FMatchTape::Save(const FString& Path) const
{
    if (Hashes.IsEmpty())
        return false;
    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes, true);
    FMatchTape Copy = *this;
    Code(Writer, Copy);
    if (Writer.IsError() || Bytes.Num() > MaxTapeBytes - 4)
        return false;
    uint32 CRC = FCrc::MemCrc32(Bytes.GetData(), Bytes.Num());
    Writer << CRC;
    auto& Files = IFileManager::Get();
    Files.MakeDirectory(*FPaths::GetPath(Path), true);
    const FString Temp = Path + TEXT(".tmp");
    return FFileHelper::SaveArrayToFile(Bytes, *Temp) && Files.Move(*Path, *Temp, true);
}

bool FMatchTape::Load(const FString& Path, const FBattle& Game)
{
    TArray<uint8> Bytes;
    if (IFileManager::Get().FileSize(*Path) > MaxTapeBytes || !FFileHelper::LoadFileToArray(Bytes, *Path) ||
        Bytes.Num() < 24 || Bytes.Num() > MaxTapeBytes)
        return false;
    const int32 Payload = Bytes.Num() - int32(sizeof(uint32));
    uint32 CRC;
    FMemory::Memcpy(&CRC, Bytes.GetData() + Payload, sizeof(CRC));
    if (CRC != FCrc::MemCrc32(Bytes.GetData(), Payload)) return false;
    Bytes.SetNum(Payload, EAllowShrinking::No);
    FMemoryReader Reader(Bytes, true);
    FMatchTape Parsed;
    Code(Reader, Parsed);
    if (Reader.IsError() || !Reader.AtEnd() || Parsed.Hashes.IsEmpty()) return false;
    TUniquePtr<FBattle> Restored;
    if (!Parsed.Resolve(Game, Restored, false)) return false;
    const auto& Rules = Restored ? *Restored : Game;
    if (!Parsed.Setup.ValidChoices(Rules)) return false;
    // The lobby may have no tiles yet, or a previous map with a different size.
    const FRow* Map = Rules.Maps.FindByPredicate([&](const FRow& Row)
        { return Row->GetIntegerField(TEXT("id")) == Parsed.Setup.MapId; });
    if (!Map) return false;
    const int32 TileCount = (*Map)->GetIntegerField(TEXT("cols")) * (*Map)->GetIntegerField(TEXT("rows"));
    int32 Last = -BattleTime::Countdown, Seq = 0, Count[2] = {};
    TArray<FString> Commands[2];
    for (int32 Side : {0, 1})
        for (int32 Id : Parsed.Setup.Deck[Side])
            if (const auto* Program = Parsed.Setup.Programs[Side].Find(Id))
                Program->AppendCommands(Commands[Side]);
    for (const auto& C : Parsed.Inputs)
    {
        if (C.Tick < BattleTime::FirstFrame || C.Tick < Last || C.Tick > Parsed.Hashes.Num() - BattleTime::Countdown ||
            (C.Side != 0 && C.Side != 1) || !C.Input.Valid(Rules, TileCount) ||
            (C.Input.Op == EMatchOp::ToggleCommand && !Commands[C.Side].IsValidIndex(C.Input.A)) ||
            !C.Input.AllowedInMode(Parsed.Setup.HandMode))
            return false;
        if (Last != C.Tick)
        {
            Last = C.Tick;
            Seq = Count[0] = Count[1] = 0;
        }
        if (C.Sequence != Seq++ || ++Count[C.Side] > FMatchSession::CommandsPerSide)
            return false;
    }
    *this = MoveTemp(Parsed);
    return true;
}

bool FMatchTape::Resolve(const FBattle& Game, TUniquePtr<FBattle>& Replacement, bool WithArt) const
{
    Replacement.Reset();
    if (Setup.Config == Game.MatchHash(Setup.HandMode)) return true;
    auto Try = [&](TSharedPtr<const FBattleSources> Archive)
    {
        if (!Archive) return false;
        auto Candidate = MakeUnique<FBattle>();
        if (!Candidate->LoadSources(Archive, WithArt, true) || Candidate->MatchHash(Setup.HandMode) != Setup.Config)
            return false;
        Replacement = MoveTemp(Candidate);
        return true;
    };
    if (!Setup.Legacy()) return Try(Sources);

    // Format 2 did not embed tables. Only exact, packaged fingerprints may replay.
    const FString Folder = TEXT("B/config/replay/98");
    auto Snapshot = MakeShared<FBattleSources>();
    if (!Snapshot->Read(Folder)) return false;
    if (Try(Snapshot)) return true;
    return Setup.HandMode &&
           FFileHelper::LoadFileToString(Snapshot->Hand, *(FPaths::ProjectContentDir() / Folder / TEXT("Hand18.rules"))) &&
           Try(Snapshot);
}

bool FMatchTape::SaveHistory(const FString& Folder) const
{
    if (Winner == -2 || Hashes.IsEmpty()) return false;
    auto& Files = IFileManager::Get();
    const FString Last = Folder / TEXT("Last.zrp");
    if (Files.FileExists(*Last))
    {
        const FString Dir = Folder / TEXT("History");
        if (!Files.DirectoryExists(*Dir) && !Files.MakeDirectory(*Dir, true)) return false;
        const FString Old = Dir / (Files.GetTimeStamp(*Last).ToString(TEXT("%Y%m%d-%H%M%S")) +
                                    TEXT("-") + FGuid::NewGuid().ToString() + TEXT(".zrp"));
        if (Files.Copy(*Old, *Last, false) != COPY_OK) return false;
        Files.SetTimeStamp(*Old, Files.GetTimeStamp(*Last));
        // Keep the archived copy even if the final replacement fails.
    }
    return Save(Last);
}

TArray<FReplayEntry> FMatchTape::History(const FString& Folder)
{
    auto& Files = IFileManager::Get();
    TArray<FString> Paths;
    Files.FindFiles(Paths, *(Folder / TEXT("History/*.zrp")), true, false);
    for (auto& Path : Paths) Path = Folder / TEXT("History") / Path;
    const FString Last = Folder / TEXT("Last.zrp");
    if (Files.FileExists(*Last)) Paths.Add(Last);
    TArray<FReplayEntry> List;
    const auto LocalOffset = FTimespan::FromMinutes(FMath::RoundToInt(
        (FDateTime::Now() - FDateTime::UtcNow()).GetTotalMinutes()));
    for (const auto& Path : Paths)
    {
        auto& Row = List.AddDefaulted_GetRef();
        Row.Path = Path;
        Row.Date = Files.GetTimeStamp(*Path) + LocalOffset;
        TUniquePtr<FArchive> Reader(Files.CreateFileReader(*Path));
        if (!Reader || Reader->TotalSize() < 32 || Reader->TotalSize() > MaxTapeBytes) continue;
        uint32 Tag = 0, Config = 0;
        int32 Seed = 0;
        *Reader << Tag << Row.Version << Config << Row.MapId << Seed;
        const auto* Version = FindVersion(Tag, Row.Version);
        if (!Version) continue;
        Row.HandMode = Row.Version == Version->Hand;
        if (Tag == Format)
        {
            int32 Online = 0;
            *Reader << Row.Winner << Row.Frames << Online;
            if (Row.Frames < 1 || Row.Frames > BattleTime::MaxSteps || Row.Winner < -1 || Row.Winner > 1)
                continue;
            Row.Online = Online == 1;
        }
        Row.Supported = !Reader->IsError();
    }
    List.Sort([&](const FReplayEntry& A, const FReplayEntry& B)
    {
        if ((A.Path == Last) != (B.Path == Last)) return A.Path == Last;
        return A.Date == B.Date ? A.Path < B.Path : A.Date > B.Date;
    });
    return List;
}
}
