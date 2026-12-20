#pragma once

#include "CoreMinimal.h"

class AActor;
class UAudioComponent;
class USoundWave;

namespace ZGame
{
struct FBattle;
struct FUnitSpec;
struct FSoldier;
struct FMarchPose;

// Optional presentation tracks. No sound state is stored in the match or replay.
class FUnitAudio
{
  public:
    void Load(const FBattle& Game);
    void Sync(AActor& Owner, const FUnitSpec& Spec, const FSoldier& Unit, const FMarchPose& Pose,
              int32 Track, int32 ClockMs, int32 AttackMs, float Phase, float Rate);
    void EndFrame();
    void Stop();

  private:
    friend class FZUnitAudioTest;
    struct FVoice
    {
        USoundWave* Clip = nullptr;
        TWeakObjectPtr<UAudioComponent> Player;
        int32 Serial = INDEX_NONE;
        int32 PositionMs = 0;
        float Pitch = 0;
        bool Seen = false;
        void Silence();
    };
    FVoice* Claim(USoundWave* Clip, int32 Serial, bool Loop);
    TMap<FString, TMap<int32, TStrongObjectPtr<USoundWave>>> Clips;
    TArray<FVoice> Voices;
};
}
