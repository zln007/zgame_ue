#pragma once

#include "ZBoardSurface.h"

namespace ZGame
{
struct FGroundStamp
{
    FAtlasRect Art;
    FVector Center, X, Y;
    float Alpha;

    void Draw(FSurface& Ink, FVector Tile, const FVector (&Corners)[6]) const
    {
        // Intersect the ground hex with the sprite in local coordinates. Animated plates may extend
        // beyond a map edge even when the pivot stays on a valid tile.
        const FVector Delta = Tile - Center;
        const double W = X.Size(), H = Y.Size();
        const FVector2D Mid(Delta.Dot(X) / W, Delta.Dot(Y) / H);
        const double Reach = Corners[0].Size();
        if (FMath::Abs(Mid.X) > W * .5 + Reach || FMath::Abs(Mid.Y) > H * .5 + Reach) return;
        TArray<FVector2D, TInlineAllocator<12>> Polygon, Next;
        for (const auto& C : Corners)
            Polygon.Emplace(.5 + (Mid.X + C.Dot(X) / W) / W, .5 + (Mid.Y + C.Dot(Y) / H) / H);
        for (int32 Axis : {0, 1})
            for (double Limit : {0., 1.})
            {
                Next.Reset();
                auto A = Polygon.Last();
                for (const auto& B : Polygon)
                {
                    const bool InA = Limit == 0 ? A[Axis] >= 0 : A[Axis] <= 1;
                    const bool InB = Limit == 0 ? B[Axis] >= 0 : B[Axis] <= 1;
                    if (InA != InB)
                        Next.Add(FMath::Lerp(A, B, (Limit - A[Axis]) / (B[Axis] - A[Axis])));
                    if (InB) Next.Add(B);
                    A = B;
                }
                if (Next.Num() < 3) return;
                Swap(Polygon, Next);
            }
        const int32 First = Ink.P.Num();
        for (const auto& UV : Polygon)
            Ink.Add(Center + X * (UV.X - .5) + Y * (UV.Y - .5), {1, 1, 1, Alpha}, Art.UV(UV));
        for (int32 I = 1; I + 1 < Polygon.Num(); ++I)
            Ink.Face(First, First + I, First + I + 1);
    }
};
}
