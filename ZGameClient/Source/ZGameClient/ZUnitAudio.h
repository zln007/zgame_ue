#pragma once

#include "CoreMinimal.h"

class AActor;
class USoundWave;

namespace ZGame
{
struct FBattle;
struct FBlizzard;
struct FCard;
struct FFireballShot;
struct FHitVisual;
struct FImpact;
struct FMeteorShot;
struct FTerminalAttack;
struct FTile;
struct FUnitDeath;
struct FUnitSpec;
struct FSoldier;
struct FMarchPose;
struct FUnitMixer;

// Optional presentation tracks. No sound state is stored in the match or replay.
class FUnitAudio
{
  public:
    FUnitAudio();
    ~FUnitAudio();
    void Load(const FBattle& Game);
    bool BeginFrame(const AActor& Owner, float Rate, float Zoom, int32 SelectedSerial);
    // UV is relative to the playable field, excluding the HUD. Silent units still count towards crowding.
    void Submit(const FUnitSpec& Spec, const FSoldier& Unit, int32 Stars, const FMarchPose& Pose,
                int32 Track, int32 ClockMs, int32 AttackMs, float Phase, FVector2D UV);
    void SubmitHit(const FCard& Card, const FSoldier& Unit, const FHitVisual& Hit, FVector2D UV);
    void SubmitDeploy(const FSoldier& Unit, int32 AgeMs, FVector2D UV);
    void SubmitCampSpawn(const FSoldier& Unit, int32 AgeMs, FVector2D UV);
    void SubmitDeployVoice(const FUnitSpec& Spec, const FSoldier& Unit, int32 AgeMs, FVector2D UV);
    // CompletionAge starts at the ground burst. Instant placements have no separate completion.
    void SubmitTower(const FTile& Site, float Age, float Progress, FVector2D UV,
                     float CompletionAge = -1.f, float UpgradeAge = -1.f);
    void SubmitCamp(const FTile& Site, int32 Cell, float Age, float Progress, FVector2D UV,
                    float CompletionAge = -1.f);
    void SubmitMine(const FTile& Site, int32 Cell, float Age, float UpgradeAge, FVector2D UV);
    void SubmitFireball(const FFireballShot& Shot, int32 NowMs, FVector2D UV);
    void SubmitMeteor(const FMeteorShot& Shot, int32 NowMs, FVector2D UV);
    void SubmitBuildingHit(int32 Cell, const FHitVisual& Hit, FVector2D UV);
    void SubmitBuildingHit(int32 Cell, const FHitVisual& Hit, FVector2D UV, bool IsCastle);
    void SubmitBuildingDestroy(int32 Cell, float CollapseAge, int32 CollapseKey, FVector2D UV, bool IsCastle = false);
    void SubmitBlizzard(const FBlizzard& Storm, int32 NowMs, FVector2D UV);
    void SubmitCavalryCharge(const FUnitSpec& Spec, const FSoldier& Unit, int32 ClockMs, FVector2D UV);
    void SubmitBomberExplosion(const FTerminalAttack& Event, int32 NowMs, FVector2D UV);
    void SubmitHeal(const FSoldier& Unit, int32 NowMs, FVector2D UV);
    void SubmitShield(const FSoldier& Unit, int32 NowMs, FVector2D UV);
    void SubmitPriestSmite(const FImpact& Impact, int32 NowMs, FVector2D UV);
    void SubmitShatter(const FUnitDeath& Death, int32 AgeMs, FVector2D UV);
    void EndFrame(AActor& Owner);
    void Stop();

  private:
    friend class FZUnitAudioTest;
    void SubmitBuildingUpgrade(const FTile& Site, int32 Serial, float UpgradeAge, FVector2D UV, bool IsTower);
    void SubmitConstructionAudio(int32 Serial, int32 BuiltTick, float Age, float Progress,
                                 FVector2D UV, float CompletionAge);
    TMap<FString, TMap<int32, TStrongObjectPtr<USoundWave>>> Clips;
    TUniquePtr<FUnitMixer> Mixer;
};
}
