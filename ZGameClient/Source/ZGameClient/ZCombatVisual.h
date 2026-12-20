#pragma once

#include "ZBattle.h"

namespace ZGame
{
struct FFrostVisual
{
    float Chill = 0, Ice = 0, Front = 0, Back = 0;
    static FFrostVisual Sample(const FUnitFrost& State, int32 Tick, int32 SubMs);
    FLinearColor BodyTint() const;
};

// Three overlapping cues on the simulation clock. Only the bow can glow before release.
struct FPierceVisual
{
    float Bow = 0, Trail = 0, Burst = 0;
    bool Active() const { return Bow > 0 || Trail > 0 || Burst > 0; }
    static FPierceVisual Sample(const FImpact& Shot, int32 NowMs);
};

// Remaining fraction of the small, unit-only holy light flash.
float HolyBoltBurst(const FImpact& Shot, int32 NowMs);

// One reaction per target. An exchange can have several attackers and different contact frames.
struct FHitVisual
{
    static constexpr int32 DurationMs = 280, Limit = 24;
    int32 AgeMs = MAX_int32;
    const FImpact* Event = nullptr;
    float Pending = 0;
    bool Critical = false;

    void Observe(const FImpact& E, int32 NowMs);
    float Flash() const;
    float Recoil() const;
    int32 HoldMs() const { return AgeMs < 35 ? AgeMs : 0; }
    float BuildingShake() const;
};

struct FGraveVisual
{
    static constexpr int32 DurationMs = 20000;
    float Remaining = 0, Opacity = 0;
    static FGraveVisual Sample(const FFallenUnit& Fallen, int32 NowMs);
};

struct FDeathShard
{
    FIntRect Crop;
    FVector2D Travel;
    float Radians, Brightness, Opacity;
    // Index is the position on screen. A mirrored soldier samples its columns in reverse order.
    bool Sample(int32 Serial, int32 Index, FIntPoint Pixels, bool Mirrored, int32 AgeMs);
};
}
