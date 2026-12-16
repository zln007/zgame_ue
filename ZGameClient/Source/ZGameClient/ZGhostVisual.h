#pragma once
#include "ZBoardSurface.h"

namespace ZGame
{
struct FGhostPaint
{
    FSurface& Ink;
    FSurface& Glow;
    FVector X, Y;
    int32 NowMs;
    bool Mobile;

    void Shot(FVector Body, FVector Target, float Size, bool Flip, const FUnitSpec& Art,
              const FImpact& E, bool SourceAlive) const;
    void Link(FVector Source, FVector Target, float Size, const FSpiritLink& Event) const;
    static constexpr int32 ArrivalMs = 480;
    float PossessionFlash(int32 Serial, TConstArrayView<FSpiritLink> Links) const;
    void Possession(FVector Source, FVector Target, float Size, int32 Age) const;
    void Veil(FVector Center, float Size, bool Advanced, int32 Serial) const;
};
}
