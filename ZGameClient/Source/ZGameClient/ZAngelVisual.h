#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
struct FAngelPaint
{
    FSurface& Ink;
    FSurface& Glow;
    TArray<FSurface>& Pages;
    const TMap<FString, FArtRegion>& Art;
    FVector X, Y, Look;
    int32 NowMs;

    static void AddArt(TSet<FString>& Names);
    static int32 FieldFrame(int32 Age, int32 Left);
    void Field(FVector Ground, int32 Age, int32 Left, float Radius = 52.f) const;
    void Revive(FVector Ground, int32 Age) const;
    void Shield(FVector Ground, FVector Eye, float Scale, float Lift, int32 Left) const;
    void Charge(FVector Foot, float Scale, float Progress) const;
    void Vitality(FVector Foot, float Scale, float Progress) const;
    void Sword(FVector Foot, FVector Ground, FVector Eye, float Scale, const FUnitSpec& Body, FUnitFrame Frame, bool Flip,
               const FAngelCast& Cast, int32 SwingAge, float WaveScale = -1.f) const;
};
}
