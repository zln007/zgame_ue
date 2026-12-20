#pragma once

#include "ZBattle.h"

namespace ZGame::HomeGate
{
// Visual time only. The command has already settled both occupancy and reservations.
inline constexpr int32 ExitStart = 225, ExitEnd = 765;
inline constexpr int32 JumpStart = 415, FlightMs = 345, MaxStagger = 80, LandingMs = 150;
static_assert(JumpStart + FlightMs + MaxStagger + LandingMs <= FTeleport::GateMs);
inline int32 SoldierAge(int32 Age, int32 Serial)
{
    return Age - (Serial * 43 % (MaxStagger + 1));
}
inline float Radius(float Phase, bool Arrival)
{
    return (Arrival ? 82.f : 94.f) * FMath::SmoothStep(0.f, Arrival ? .39f : .54f, Phase) *
           (1 - FMath::SmoothStep(Arrival ? .48f : .62f, 1.f, Phase));
}
}
