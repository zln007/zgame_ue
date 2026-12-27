#include "ZBattleHUD.h"
#include "ZTable.h"
#include "GameFramework/PlayerController.h"

using namespace ZGame;

void AZBattleHUD::OpenMatchClock()
{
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
    Link->OnReceipt = [this](int32, int32, const FString& Reason)
    {
        if (!Reason.IsEmpty()) Message(Reason);
    };
    Match->Link = Link;
    UE_LOG(LogTemp, Display, TEXT("ZGame direct %s port=%d"), Host ? TEXT("listening") : TEXT("connecting"), Port);
}

void AZBattleHUD::StartReplay(const FString& Path)
{
    FMatchTape Tape;
    if (!Tape.Load(Path, Game))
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
    ReplayLibrary = ReplayHeld = false;
    Recordings.Reset();
    ShowBattle();
}

void AZBattleHUD::ReplayRate()
{
    if (Watching()) Match->Rate = Paused || ReplayHeld || ScrubTick.IsSet() ? 0.f : Speed;
}

void AZBattleHUD::SeekReplay(int32 Tick)
{
    if (!Watching() || !Match->Seek(Game, Tick)) return;
    CancelPointer();
    ClearTip();
    BattlePopup = EZAction::None;
    Selected = SelectedSoldier = Inspect = Hovered = INDEX_NONE;
    SpecialPoolShownAt = SpecialPoolExitAt = ResultShownAt = -1;
    BattleMusic.Stop();
    Match->Running = true;
    Accumulator = 0;
    Paused = false;
    ReplayRate();
    if (Table) Table->ResetReplayView(Game);
}

void AZBattleHUD::LeaveMatch()
{
    BattleMusic.Stop();
    Match->Running = false;
    Match->EndPlayback();
    ReplayLibrary = ReplayHeld = false;
    ScrubTick.Reset();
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
    const bool Sent = Online() ? Match->Link->Input(Game, *Match, Input) : Match->Submit(Game, 0, Input);
    if (!Sent) Message(TEXT("操作未提交，请稍后重试"));
}

void AZBattleHUD::ObserveMatch(float Seconds)
{
#if WITH_DEV_AUTOMATION_TESTS
    // Screenshot fixtures deliberately override the timeline and may advance or reset Tick by hand.
    if (Match->Manual && InBattle)
    {
        Match->Rate = Paused || ReplayHeld || ScrubTick.IsSet() || GMPausesMatch() ? 0 : Speed;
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
    if (Game.Winner == -2 || ResultShownAt >= 0 || (Online() && !Match->Link->Settled())) return;
    ResultShownAt = Clock;
    if (Game.Winner >= 0)
        BattleMusic.PlayResult(*this, Game.Winner == MySide());
    else
        BattleMusic.Stop();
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
        // Only the host writes a direct match, after the final acknowledgement.
        if (MySide() == 0 && !Match->Tape.SaveHistory(FPaths::GetPath(FMatchTape::LastPath())))
            Message(TEXT("录像保存失败，已保留上一局"));
    }
    if (GMPanel != EZGMPanel::Closed)
        HandleGM(EZAction::ToggleGM, 0);
}
