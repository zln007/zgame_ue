#pragma once

#include "CoreMinimal.h"

enum class EZAction : uint8;
class AActor;
class UAudioComponent;
class USoundWave;

namespace ZGame
{
enum class EUISound : uint8
{
    None,
    Click,
    Confirm,
    Cancel,
    Card,
    StarUp,
    Breakthrough,
    CardDrag,
    CardForm,
    AddCard,
    RemoveCard,
    SwapCard,
    SetDeck,
    Equip,
    EnterGame,
    BattleStart,
    Recruit,
    Build,
    Upgrade,
    SellTower,
    Cast,
    ChooseChest,
    CardMerge,
    Count
};

// Optional UI presentation audio. No sound state affects battle rules or replays.
// Gives the audio device several frames and a brief real-time beat to flush and start
// the button confirm sound before synchronous battle asset loading stalls the game thread.
struct FBattleEntryDelay
{
    static constexpr int32 MinTicks = 4;
    static constexpr double MinDelaySeconds = 0.12;

    int32 Ticks = 0;
    double StartSeconds = 0.0;
    bool Active = false;

    void Begin(double NowSeconds)
    {
        Active = true;
        Ticks = 0;
        StartSeconds = NowSeconds;
    }

    void Reset()
    {
        Active = false;
        Ticks = 0;
        StartSeconds = 0.0;
    }

    bool Advance(double NowSeconds)
    {
        if (!Active)
            return false;
        ++Ticks;
        return Ticks >= MinTicks && (NowSeconds - StartSeconds) >= MinDelaySeconds;
    }
};

class FUIAudio
{
  public:
    static constexpr double DebounceSeconds = 0.030;
    static constexpr int32 MaxVoices = 4;

    void Load();
    bool Play(AActor& Owner, EUISound Cue, double NowSeconds = -1.0);
    void Stop();

    static const TCHAR* AssetName(EUISound Cue);
    static EUISound CueForAction(EZAction Action, int32 Index = 0, bool FromTitle = false);

  private:
    friend class FZUIAudioTest;
    struct FRule
    {
        TStrongObjectPtr<USoundWave> Clip;
        float Gain = 0.f;
    };
    using FRules = TMap<EUISound, FRule>;
    static FRules ReadRules(const FString& Json, TMap<FString, USoundWave*>& Loaded);

    // Stock clips remain available for missing entries and share their original debounce groups.
    static constexpr int32 CueCount = 4;

    bool ShouldDebounce(EUISound Cue, double NowSeconds) const;
    void RecordPlayed(EUISound Cue, double NowSeconds);

    FRules Rules;
    TStrongObjectPtr<USoundWave> Clips[CueCount];
    double LastPlayedSeconds[CueCount] = {-1.0, -1.0, -1.0, -1.0};
    uint32 PitchStep = 0;
    TArray<TWeakObjectPtr<UAudioComponent>> Voices;
};

#if WITH_EDITOR
void ReimportStaleUIAudio(bool bAllowSave = true);
#endif
}
