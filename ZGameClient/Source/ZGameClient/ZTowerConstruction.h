#pragma once

#include "CoreMinimal.h"

namespace ZGame
{
// Animation and sound share one battle clock. Index zero is the initial backswing.
struct FTowerBuildStroke
{
    int32 Index;
    float Beat, Lift, Elapsed, Opacity;
    float Side() const { return (Index & 1) ? -1.f : 1.f; }
    float HitX() const { return -6 + Side() * 16; }

    static FTowerBuildStroke Sample(float Age, float Progress)
    {
        const float Alpha = 1 - FMath::SmoothStep(.91f, .96f, Progress);
        const float Time = FMath::Max(Age, .30f * Progress) + .16f;
        const int32 Set = FMath::FloorToInt(Time / .94f);
        const float T = Time - Set * .94f;
        if (T < .30f) return {Set * 3, T / .30f, .88f, T, Alpha};
        if (T < .56f) return {Set * 3 + 1, (T - .30f) / .26f, .73f, T - .30f, Alpha};
        return {Set * 3 + 2, (T - .56f) / .38f, 1.03f, T - .56f, Alpha};
    }
};
}
