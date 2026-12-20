#include "ZBattleHUD.h"
#include "ZTable.h"
#include "GameFramework/PlayerController.h"

using namespace ZGame;

void AZBattleHUD::OpenMatchClock()
{
    HasReplay = FPaths::FileExists(FMatchTape::LastPath());
    Match = MakeShared<FMatchWorld>(Game);
    Match->World = GetWorld();
    Match->Handle = FWorldDelegates::OnWorldPreActorTick.AddSP(Match.ToSharedRef(), &FMatchWorld::Tick);
    Match->OnFrame = [this](const FBattle& State, TConstArrayView<FMatchCommand>, uint32)
    {
        if (InBattle && Match->Running && IsValid(Table))
            Table->AdvanceMarch(State);
    };
    Match->OnResult = [this](const FMatchCommand& C, const FString& Result) { OrderResult(C, Result); };

    const TCHAR* Args = FCommandLine::Get();
    if (FParse::Param(Args, TEXT("ZReplay")))
    {
        StartReplay();
        return;
    }
    FString Address;
    int32 Port = 0;
    const bool Host = FParse::Value(Args, TEXT("ZHost="), Port);
    if (!Host && !FParse::Value(Args, TEXT("ZJoin="), Address))
        return;
    const auto Link = MakeShared<FMatchLink>();
    bool Open = false;
    if (Host)
    {
        int32 Seed = FMath::Rand(), Map = Game.Maps[MapIndex]->GetIntegerField(TEXT("id"));
        FParse::Value(Args, TEXT("ZMap="), Map);
        FParse::Value(Args, TEXT("ZSeed="), Seed);
        Open = Link->Listen(Port, Map, Seed, FParse::Param(Args, TEXT("ZNetAuto")),
                            FParse::Param(Args, TEXT("ZLoopback")));
    }
    else
    {
        FString IP, Number;
        Open = Address.Split(TEXT(":"), &IP, &Number) && LexTryParseString(Port, *Number) && Link->Join(IP, Port);
    }
    if (!Open)
    {
        Message(TEXT("无法连接对战，请检查地址和端口"));
        return;
    }
    LobbyMap = MapIndex;
    LobbyState = MakeShared<FBattle>(Game);
    Match->Link = Link;
    UE_LOG(LogTemp, Display, TEXT("ZGame direct %s port=%d"), Host ? TEXT("listening") : TEXT("connecting"), Port);
}

void AZBattleHUD::StartReplay()
{
    FMatchTape Tape;
    if (!Tape.Load(FMatchTape::LastPath(), Game))
    {
        UE_LOG(LogTemp, Warning, TEXT("ZGame replay missing, invalid or incompatible"));
        Message(TEXT("回放不存在、已损坏或规则版本不同"));
        return;
    }
    LobbyMap = MapIndex;
    LobbyState = MakeShared<FBattle>(Game);
    if (!Match->Replay(Game, MoveTemp(Tape)))
    {
        LeaveMatch();
        Message(TEXT("回放阵容或配置不匹配"));
        return;
    }
    ShowBattle();
}

void AZBattleHUD::LeaveMatch()
{
    Match->Running = Match->Playback = false;
    Match->Link.Reset();
    Match->Error.Reset();
    if (LobbyState)
    {
        Game = MoveTemp(*LobbyState);
        LobbyState.Reset();
        MapIndex = LobbyMap;
    }
    Game.ClearNeutralUnits();
    InBattle = Paused = false;
    ResetSelection(BattleLobby);
    if (IsValid(Table))
    {
        Table->UnitAudio.Stop();
        Table->SetActorHiddenInGame(true);
    }
    PlayerOwner->SetViewTarget(PlayerOwner);
}

void AZBattleHUD::SendOrder(FMatchInput Input)
{
    if (!InBattle || Watching() || Paused || Game.Winner != -2) return;
    if (Online())
        Match->Link->Input(Game, *Match, Input);
    else
        Match->Submit(Game, 0, Input);
}

void AZBattleHUD::ObserveMatch(float Seconds)
{
#if WITH_DEV_AUTOMATION_TESTS
    // Screenshot fixtures deliberately override the timeline and may advance or reset Tick by hand.
    if (Match->Manual && InBattle)
    {
        Match->Rate = Paused || GMPausesMatch() ? 0 : Speed;
        Match->SetTestTime(Accumulator);
        Match->Pump(Seconds);
    }
#endif
    if (!Match->Error.IsEmpty())
    {
        const FString Reason = Match->Error;
        UE_LOG(LogTemp, Warning, TEXT("ZGame match stopped: %s"), *Reason);
        LeaveMatch();
        Message(Reason);
        return;
    }
    if (!InBattle && Online() && Match->Link->Ready())
        ShowBattle();
    if (!InBattle) return;
    Accumulator = Match->RenderTime();
    if (Game.Winner == -2 || ResultShownAt >= 0) return;
    ResultShownAt = Clock;
    // A release from the last battle frame must not activate a result button.
    CancelPointer();
    NoticeTime = 0;
    Match->Running = false;
    UE_LOG(LogTemp, Display, TEXT("ZGame match completed tick=%d winner=%d hash=%08x side=%d replay=%d"),
           Game.Tick, Game.Winner, Game.StateHash(), MySide(), int32(Watching()));
    if (!Preview && !Watching() && !Game.GMUsed)
    {
        if (!Online())
        {
            ++Games;
            Wins += Game.Winner == 0;
            Save();
        }
        // Avoid two writers when both peers share a machine. The host keeps the full two-sided tape.
        if (MySide() == 0)
        {
            if (Match->Tape.Save(FMatchTape::LastPath()))
                HasReplay = true;
            else
                Message(TEXT("回放保存失败"));
        }
    }
    if (GMPanel != EZGMPanel::Closed)
        HandleGM(EZAction::ToggleGM, 0);
}
