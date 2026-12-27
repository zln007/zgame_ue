#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
// Shared scene buffers. The camera basis is orthonormal, X points right, Y points up.
struct FMagePaint
{
    FSurface& Ink;
    FSurface& Glow;
    TArray<FSurface>& Pages;
    const FArtRegion& Rock;
    const FArtRegion& Portal;
    const FArtRegion& Circle;
    FVector X, Y;
    bool Mobile;

    void Meteor(const FMeteorShot& Shot, int32 NowMs, FVector Foot, FVector Ground, float Scale,
                float Top, float RightSpace, float BlastRadius = 0.f) const;
    void Cast(FVector Tip, float Scale, float Phase, bool Falling) const;
    void Orb(FVector Source, FVector Target, float Scale, const FImpact& Hit, int32 NowMs) const;
    void Aura(FVector Foot, float Scale, float Time, int32 Serial, bool Source) const;
    void Vortex(FVector Back, FVector Foot, float Scale, float FrontScale,
                int32 Age, int32 Duration, int32 First, int32 Count) const;
    void FormationBurst(FVector Foot, float Scale, int32 Age, bool Arrival) const;
    void SpaceGate(FSurface& Gates, FVector Center, float Scale, int32 Age, bool White, bool Arrival) const;
};
}
