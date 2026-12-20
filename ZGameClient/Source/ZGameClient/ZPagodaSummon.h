#pragma once

#include "CoreMinimal.h"
#include "ZExitPace.h"

namespace ZGame
{
// The timed descent ends at the foot of the stairs, before the first march step.
struct FPagodaSummon
{
    static constexpr int32 DurationMs = 960;
    static constexpr int32 LandMs = FCampMarch::ContactMs(2010);

    float Rise = 1, Descent = 1, Beam = 0, Dissolve = 1;
    static FPagodaSummon Sample(int32 AgeMs)
    {
        if (AgeMs < 0 || AgeMs >= DurationMs)
            return {};
        const auto Ramp = [AgeMs](float From, float To) { return FMath::SmoothStep(From, To, float(AgeMs)); };
        return {Ramp(115, 354), Ramp(442, LandMs), Ramp(35, 175) * (1 - Ramp(218, 777)), Ramp(358, 860)};
    }
};
}
