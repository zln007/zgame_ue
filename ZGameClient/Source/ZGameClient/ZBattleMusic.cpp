#include "ZBattleMusic.h"
#include "ZBattleAudioRules.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWave.h"

namespace ZGame
{
// Keeps FBattleMusic layout unchanged for Live Coding while tracking the active event key per player.
static TMap<const FBattleMusic*, FString> ActiveTracks;

void FBattleMusic::Update(AActor& Owner, bool InProgress, bool Paused)
{
    UpdateTrack(Owner, InProgress ? TEXT("battle_bgm") : nullptr, Paused);
}

void FBattleMusic::UpdateTrack(AActor& Owner, const TCHAR* EventKey, bool Paused)
{
    if (!EventKey || !*EventKey)
    {
        StopMusic();
        return;
    }
    StopResult();
    const FString DesiredKey(EventKey);
    const FString* CurrentKey = ActiveTracks.Find(this);
    if (!CurrentKey || *CurrentKey != DesiredKey)
        StopMusic();
    if (auto* Audio = Player.Get())
    {
        Audio->SetPaused(Paused);
        return;
    }
    // Avoid repeated loads on silent clients or when the optional asset is unavailable.
    if (Paused || Requested)
        return;
    Requested = true;
    ActiveTracks.Add(this, DesiredKey);
    UWorld* World = Owner.GetWorld();
    if (!World || !World->AllowAudioPlayback() || !World->GetAudioDeviceRaw())
        return;

    const auto Rules = LoadBattleAudioRules();
    const auto* Entry = Rules.Find(DesiredKey);
    if (!Entry || Entry->Sound.IsEmpty() || Entry->Volume <= 0.f)
        return;
    auto* Wave = LoadBattleAudioWave(*Entry, true, true);
    if (!Wave)
        return;
    if (auto* Audio = UGameplayStatics::CreateSound2D(&Owner, Wave, Entry->Volume))
    {
        Audio->bIsUISound = (DesiredKey != TEXT("battle_bgm"));
        Audio->bStopWhenOwnerDestroyed = true;
        Audio->Play();
        Player = Audio;
        UE_LOG(LogTemp, Verbose, TEXT("Music started (%s): %s volume=%.3f"), *DesiredKey, *Wave->GetName(), Entry->Volume);
    }
}

void FBattleMusic::PlayResult(AActor& Owner, bool bVictory)
{
    Stop();
    UWorld* World = Owner.GetWorld();
    if (!World || !World->AllowAudioPlayback() || !World->GetAudioDeviceRaw())
        return;

    const FString Key = bVictory ? TEXT("battle_victory") : TEXT("battle_defeat");
    const auto Rules = LoadBattleAudioRules();
    const auto* Entry = Rules.Find(Key);
    if (!Entry || Entry->Sound.IsEmpty() || Entry->Volume <= 0.f)
        return;
    auto* Wave = LoadBattleAudioWave(*Entry, false, true);
    if (!Wave)
        return;
    if (auto* Audio = UGameplayStatics::CreateSound2D(&Owner, Wave, Entry->Volume))
    {
        Audio->bIsUISound = true;
        Audio->bStopWhenOwnerDestroyed = true;
        Audio->Play();
        ResultPlayer = Audio;
        UE_LOG(LogTemp, Verbose, TEXT("Battle result sound started: %s (%s) volume=%.3f"),
               *Wave->GetName(), *Key, Entry->Volume);
    }
}

void FBattleMusic::StopMusic()
{
    if (auto* Audio = Player.Get())
    {
        Audio->Stop();
        UE_LOG(LogTemp, Verbose, TEXT("Battle music stopped"));
    }
    Player.Reset();
    Requested = false;
    ActiveTracks.Remove(this);
}

void FBattleMusic::StopResult()
{
    if (auto* Audio = ResultPlayer.Get())
    {
        Audio->Stop();
        UE_LOG(LogTemp, Verbose, TEXT("Battle result sound stopped"));
    }
    ResultPlayer.Reset();
}

void FBattleMusic::Stop()
{
    StopMusic();
    StopResult();
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZBattleMusicTest, "ZGame.Landscape.BattleMusic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FZBattleMusicTest::RunTest(const FString&)
{
    const auto Rules = LoadBattleAudioRules();
    for (const TCHAR* Key : {TEXT("title_bgm"), TEXT("lobby_bgm"), TEXT("battle_bgm")})
    {
        const auto* Entry = Rules.Find(Key);
        if (!TestNotNull(FString::Printf(TEXT("%s rule present in BattleAudio.rules"), Key), Entry))
            return false;
        if (Entry->Sound.IsEmpty() || Entry->Volume <= 0.f)
            continue;
        auto* Wave = LoadBattleAudioWave(*Entry, true, true);
        if (!TestNotNull(FString::Printf(TEXT("Configured %s SoundWave loaded"), Key), Wave))
            return false;
        TestTrue(FString::Printf(TEXT("%s loop on the audio thread"), Key), Wave->bLooping);
        TestTrue(FString::Printf(TEXT("%s mono or stereo"), Key), Wave->NumChannels >= 1 && Wave->NumChannels <= 2);
        TestTrue(FString::Printf(TEXT("%s positive duration"), Key), Wave->GetDuration() > 0.f);
    }

    for (const TCHAR* Key : {TEXT("battle_victory"), TEXT("battle_defeat")})
    {
        const auto* ResultEntry = Rules.Find(Key);
        if (!TestNotNull(FString::Printf(TEXT("%s rule present in BattleAudio.rules"), Key), ResultEntry))
            return false;
        if (ResultEntry->Sound.IsEmpty() || ResultEntry->Volume <= 0.f)
            continue;
        auto* Wave = LoadBattleAudioWave(*ResultEntry, false, true);
        if (!TestNotNull(FString::Printf(TEXT("Configured %s SoundWave loaded"), Key), Wave))
            return false;
        TestFalse(FString::Printf(TEXT("%s non-looping"), Key), Wave->bLooping);
        TestTrue(FString::Printf(TEXT("%s mono or stereo"), Key), Wave->NumChannels >= 1 && Wave->NumChannels <= 2);
        TestTrue(FString::Printf(TEXT("%s positive duration"), Key), Wave->GetDuration() > 0.f);
    }
    return true;
}
#endif
}
