#pragma once

#include "CoreMinimal.h"
#include "ZBattleFixed.h"

namespace ZGame::BattleTime
{
inline constexpr int32 Hz = 20;
inline constexpr int32 AIHz = 10;
inline constexpr int32 DecisionPeriod = Hz / AIHz;
inline constexpr int32 Ms = 1000 / Hz;
inline constexpr double Step = 1. / Hz;
static_assert(FFixed::Scale % Hz == 0);
inline constexpr FFixed FixedStep = FFixed::FromRaw(FFixed::Scale / Hz);
inline constexpr float Seconds = float(Step);
inline constexpr int32 Countdown = 3 * Hz;
inline constexpr int32 Limit = 180 * Hz;
inline constexpr int32 FirstFrame = 1 - Countdown;
inline constexpr int32 MaxSteps = Countdown + Limit;
static_assert(1000 % Hz == 0 && Hz % AIHz == 0 && Hz % 10 == 0);

// Landscape.json fields ending in "Ticks" are exported in tenths of a second.
// This is also the time base of legacy art review fixtures and -ZTicks.
constexpr int32 FromTenths(int32 N) { return N * (Hz / 10); }
inline int32 FromSeconds(FFixed Value) { return (Value * Hz).Ceil(); }
}
