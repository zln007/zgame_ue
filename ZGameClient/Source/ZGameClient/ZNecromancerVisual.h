#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
struct FNecromancerPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    bool Mobile;

    static constexpr int32 ChargeMs = 90, BurstMs = 260;
    void Bolt(FVector Foot, FVector Target, bool Flip, const FImpact& Shot, int32 NowMs) const;
    void Passives(FVector Foot, int32 Stars, int32 Age) const;
    void Channel(FVector Staff, FVector Palm, FVector To, int32 Slot, int32 Age) const;
    void LordCast(FVector Foot, bool Flip, int32 Pose, int32 Slot, int32 Age, TOptional<FVector> Target) const;
    void Summon(FVector Foot, int32 Age, bool King) const;
    void PoisonBlast(FVector Center, int32 Age, float Foreshortening, FSurface& Mist, const FAtlasRect& Smoke) const;
    void Curse(FVector Center, int32 Age, int32 Left) const;
};
}
