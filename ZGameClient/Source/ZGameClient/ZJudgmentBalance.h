#pragma once

#include "ZGroundStamp.h"

namespace ZGame
{
// The stand is painted into the seal. The crossbar pivots and each pan hangs straight down.
struct FJudgmentBalance
{
    TArray<FGroundStamp, TInlineAllocator<5>> Parts;
    FJudgmentBalance(const FAtlasRect& Sheet, FVector Floor, double Diameter, float Angle, float Power, float Flash)
    {
        // Tools/judgment_seal.cjs uses 1024 design units, an 86% stand and .96 pixels per moving unit.
        const double Unit = Diameter * .86 / 1024;
        const FVector Right = FVector::RightVector * Unit, Down = -FVector::ForwardVector * Unit;
        const FVector Pivot = Floor - Down * 122;
        const FVector Arm = Right * FMath::Cos(Angle) + Down * FMath::Sin(Angle);
        const FVector Normal = Down * FMath::Cos(Angle) - Right * FMath::Sin(Angle);
        const float Alpha = .79f * Power;
        Parts.Add({Sheet.Part(0, 896, 512, 128), Pivot, Arm * (512 / .96), Normal * (128 / .96), Alpha});
        for (int32 Side : {-1, 1})
        {
            const auto Hook = Pivot + Arm * (Side * 220) + Normal * 29;
            const auto Pan = Hook + Down * 93;
            Parts.Add({Sheet.Part(Side < 0 ? 512 : 704, 896, 192, 272), Pan, Right * (192 / .96), Down * (272 / .96),
                       FMath::Min(1.f, Alpha + .44f * Flash)});
            if (Flash > 0)
                Parts.Add({Sheet.Part(0, 1024, 144, 144), Pan + Down * 36, Right * 150, Down * 150, Flash});
        }
    }

    void Draw(FSurface& Ink, FVector Tile, const FVector (&Corners)[6]) const
    {
        for (const auto& Part : Parts) Part.Draw(Ink, Tile, Corners);
    }
};
}
