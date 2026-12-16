#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
// All particles are sampled from battle time. A replay or paused camera never advances a random stream.
struct FFireballPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;

    void Charge(FVector Staff, float T) const;
    void Draw(const FFireballShot& Shot, int32 NowMs, FVector Staff, FVector Cell, float FloorRatio) const;

  private:
    void Ember(FVector P, FVector Axis, FVector Cross, float Alpha, bool Hot) const;
    void Flame(FVector P, FVector Axis, FVector Width, float Phase, float Alpha) const;
    void Burst(FVector P, float Time, float FloorRatio, int32 Seed) const;
};
}
