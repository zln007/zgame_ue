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
constexpr uint32 Format = 0x5a525001;

// All collections use explicit upper bounds before allocation. Only integer data goes on disk.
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
    uint32 Tag = Format, Rules = FMatchSetup::RulesVersion;
    Ar << Tag << Rules << Setup.Config << Setup.MapId << Setup.Seed;
    if (Tag != Format || Rules != FMatchSetup::RulesVersion || Ar.IsError())
    {
        Ar.SetError();
        return;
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
        Ref(R.Target);
        Items(Ar, R.Conditions, 15, Ref);
        Items(Ar, R.Actions, 4, Ref);
    };
    for (int32 Side : {0, 1})
    {
        Flag(Setup.Auto[Side]);
        Items(Ar, Setup.Deck[Side], 8, [&](int32& Id) { Ar << Id; });
        auto& Programs = Setup.Programs[Side];
        TArray<int32> Keys;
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
            Items(Ar, P.Rules, 32, Rule);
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
    FMemoryReader Reader(Bytes, true);
    FMatchTape Parsed;
    Code(Reader, Parsed);
    uint32 CRC = 0;
    Reader << CRC;
    if (Reader.IsError() || !Reader.AtEnd() || CRC != FCrc::MemCrc32(Bytes.GetData(), Bytes.Num() - 4) ||
        Parsed.Setup.Config != Game.ConfigHash || Parsed.Hashes.IsEmpty())
        return false;
    // The lobby may have no tiles yet, or a previous map with a different size.
    const FRow* Map = Game.Maps.FindByPredicate([&](const FRow& Row)
        { return Row->GetIntegerField(TEXT("id")) == Parsed.Setup.MapId; });
    if (!Map) return false;
    const int32 TileCount = (*Map)->GetIntegerField(TEXT("cols")) * (*Map)->GetIntegerField(TEXT("rows"));
    int32 Last = -BattleTime::Countdown, Seq = 0, Count[2] = {};
    for (const auto& C : Parsed.Inputs)
    {
        if (C.Tick < BattleTime::FirstFrame || C.Tick < Last || C.Tick > Parsed.Hashes.Num() - BattleTime::Countdown ||
            (C.Side != 0 && C.Side != 1) || !C.Input.Valid(Game, TileCount))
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
}
