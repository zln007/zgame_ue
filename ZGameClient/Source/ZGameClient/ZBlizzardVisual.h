#pragma once

#include "ZBattle.h"

namespace ZGame
{
struct FSurface;

// Shared board streams: translucent crystal facets and additive cold light.
struct FBlizzardPaint
{
    FSurface& Ink;
    FSurface& Light;
    FVector Right, Up;
    bool Mobile;

    void Staff(FVector Point, float Scale, int32 ElapsedMs, int32 WindupMs) const;
    void Draw(const FBattle& Battle, const TArray<FVector>& Centers, int32 NowMs) const;

  private:
    void Star(FVector P, float Radius, float Alpha) const;
    void Ice(FVector Tip, FVector Axis, FVector Across, float Alpha) const;
    void Fall(FVector P, float T, float K, float Lean, float Alpha, FRandomStream& R) const;
    void Shatter(FVector P, float Age, float K, bool Major, FRandomStream& R) const;
    void Snow(FVector P, float Time, float Alpha, int32 Count, FRandomStream& R) const;
};
}
