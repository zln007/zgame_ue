#pragma once

#include "ZBattle.h"

struct FArtRegion;

namespace ZGame
{
struct FMeleeView
{
    const TMap<FString, FArtRegion>* Art = nullptr;
    float UnitScale = 1, Column = 112, DepthScale = .284f;
};

// One approach per engagement. All translations are relative to the reserved formation foot.
struct FMeleeStance
{
    FVector Start = FVector::ZeroVector, Goal = FVector::ZeroVector;
    int32 StartMs = 0, DurationMs = 0, ClockMs = 0;
    bool Frozen = false;
    int32 StrikeTick = INDEX_NONE, Target = INDEX_NONE, Cell = INDEX_NONE;
    FVector2D Wall = FVector2D::ZeroVector; // Contact relative to the foundation, in world units.
    FVector Offset(int32 NowMs) const;
    void MoveTo(FVector Shift, int32 AtMs, int32 TimeMs, float Speed);
};

// Heights are in design pixels above the ground, independent of atlas density.
struct FRunHeights
{
    TArray<float> Lift;
    void Measure(const TArray<FVector2D>& BodyAndFoot);
    float Offset(float Phase, int32 Index, const TArray<int32>& Ends) const;
};

// The ready pose is visual only. Extending ActionTrack would lock pathfinding for two seconds.
struct FAngelStance
{
    static constexpr int32 LandDurationMs = 140, RiseDurationMs = 280;
    int32 LandMs = 0, RiseMs = INDEX_NONE;
    void Advance(int32 ClockMs, int32 AttackMs, int32 DurationMs, bool Interrupted);
    float Drop(int32 ClockMs) const;
    float GroundFraction(int32 ClockMs) const { return FMath::SmoothStep(0.f, 1.f, Drop(ClockMs)); }
    bool Ready(int32 ClockMs) const { return RiseMs != INDEX_NONE && ClockMs < RiseMs; }
};

// View state only. The simulation still owns each cell, reservation and arrival tick.
struct FMarchPose
{
    int32 Serial = INDEX_NONE, From = INDEX_NONE, To = INDEX_NONE;
    int32 Slot = INDEX_NONE, Destination = INDEX_NONE;
    float Begin = 0, End = 0, FormScale = 1.f;
    FVector BeginFoot = FVector::ZeroVector, EndFoot = FVector::ZeroVector;
    bool Free = false, FreeMoving = false;
    float SimProgress = 0; // Actual edge progress, before smoothing the rendered step.
    bool Mirrored = false, AttackMirrored = false;
    float Phase = 0, Cycles = 0;
    // Signed horizontal travel in artwork units. Zero for poses without a hoof contact track.
    float HoofStride = 0;
    static constexpr int32 GatheredPose = 4; // Both rider clips lift all four hooves on pose 5.
    float HoofOffset(float RunPhase, int32 Index, const TArray<int32>& Ends) const;
    FAngelStance Angel;
    FMeleeStance Melee;
    int32 BlinkTick = INDEX_NONE;
    FVector BlinkFrom = FVector::ZeroVector;
    // A camp arrival leaves a short-lived mark at the first planted foot.
    static constexpr int32 SpawnDurationMs = 540;
    int32 SpawnTick = INDEX_NONE;
    FVector SpawnPoint = FVector::ZeroVector;
    int32 SpawnAgeMs(int32 NowMs) const { return SpawnTick == INDEX_NONE ? MAX_int32 : NowMs - SpawnTick * BattleTime::Ms; }
    float RunPhase(float Alpha) const { return FMath::Frac(Phase + Cycles * Alpha); }
    bool Holding = false;
    bool CampEdge = false; // Includes the final interpolated frame on the first leg.
    float LegProgress(float Alpha) const { return FMath::Lerp(Begin, End, Alpha); }
    bool OnEdge() const { return To != INDEX_NONE; }
    bool Moving() const { return Free ? FreeMoving : OnEdge() && !Holding; }
    static FVector StandingOffset(int32 Side, int32 Slot);
    static FVector FreePoint(const FBattle& G, const TArray<FVector>& Centers, int32 Cell, FIntPoint Foot);
    FVector Foot(const TArray<FVector>& Centers, const FSoldier& Unit, float Alpha, bool Flying) const;
    bool FinishStride(const TArray<FVector>& Centers, const FSoldier& Unit, bool Flying, int32 ElapsedMs,
                      FVector& OutFoot, float& OutPhase) const;
    // Keep the original single-unit size, including when sharing or reserving a cell.
    static constexpr float BaseSize = 1.18f;
    float Size() const { return BaseSize * FormScale; }
};

struct FBomberVisual
{
    static int32 BurstFrame(const FUnitSpec& Spec, int32 ElapsedMs, bool EffectsOnly);
    static float Trail(const FBomberRules& Rules, int32 Stars, int32 RunTicks, float Alpha);
};

struct FMarch
{
    void Reset();
    void Advance(const FBattle& G, const TArray<FVector>& Centers, FMeleeView View = {});
    bool Precedes(int32 NextTick) const { return Tick + 1 == NextTick; }
    const FMarchPose& operator[](int32 I) const { return Poses[I]; }
    const FMarchPose* Find(int32 Serial) const
    {
        const auto* I = BySerial.Find(Serial);
        return I ? &Poses[*I] : nullptr;
    }
    static constexpr int32 CannonFadeMs = 500;
    const FVector* CannonLanding(const FTowerCue& Cue) const
    {
        return CannonFeet.Find(FIntPoint(Cue.Target, Cue.StartMs + Cue.FlightMs()));
    }

  private:
    void Engage(const FBattle& G, const TArray<FVector>& Centers, FMeleeView View);
    int32 Tick = INDEX_NONE;
    TArray<FMarchPose> Poses, Previous;
    TMap<int32, int32> BySerial;
    TMap<FIntPoint, FVector> CannonFeet; // Target serial and contact time, shared by simultaneous hits.
    TArray<uint16> Slots;
};
}
